#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Krema Contributors
#
# Shared state helpers for the KDockW diagnostic launcher. The active-session
# record lives outside any Git worktree so every launcher copy sees the same
# desktop-wide diagnostic session. Profile and build data stay in the
# worktree-local diagnostics directory.

declare -A KDOCKW_STATE=()

kdockw_session_init() {
    local repo_root="${1:-}"
    KDOCKW_SESSION_ROOT="${KDOCKW_DIAGNOSTIC_SESSION_ROOT:-${XDG_STATE_HOME:-${HOME}/.local/state}/kdockw-diagnostic-session}"
    KDOCKW_SESSION_FILE="${KDOCKW_SESSION_ROOT}/active-session"
    KDOCKW_SESSION_LOCK="${KDOCKW_SESSION_ROOT}/lock"
    KDOCKW_SESSION_ARCHIVE="${KDOCKW_SESSION_ROOT}/archive"
    KDOCKW_SESSION_REPO_ROOT="$repo_root"
    install -d -m 0700 -- "$KDOCKW_SESSION_ROOT" "$KDOCKW_SESSION_ARCHIVE" || return 1
    command -v flock >/dev/null 2>&1 || return 1
    command -v sha256sum >/dev/null 2>&1 || return 1
    return 0
}

# Serialize start/restore critical sections across all worktrees. The lock is
# held on file descriptor 9 for the lifetime of the calling script.
kdockw_session_lock() {
    exec 9>"$KDOCKW_SESSION_LOCK" || return 1
    flock -w 10 9 || return 1
}

kdockw_state_write() {
    local file="$1"
    shift
    (($# % 2 == 0)) || return 1
    local directory temporary key value
    directory="$(dirname -- "$file")"
    install -d -m 0700 -- "$directory" || return 1
    temporary="${file}.tmp.$$.$RANDOM"
    (umask 077; printf 'format=2\n' >"$temporary") || return 1
    while (($#)); do
        key="$1"
        value="$2"
        shift 2
        [[ "$key" =~ ^[a-z0-9_]+$ ]] || { rm -f -- "$temporary"; return 1; }
        [[ "$value" != *$'\n'* ]] || { rm -f -- "$temporary"; return 1; }
        printf '%s=%s\n' "$key" "$value" >>"$temporary" || { rm -f -- "$temporary"; return 1; }
    done
    mv -f -- "$temporary" "$file"
}

# Read a versioned key=value state file. A legacy seven-line positional file is
# still accepted so an in-flight session started by an older launcher can be
# restored safely.
kdockw_state_read() {
    local file="$1"
    local line key value
    local -a legacy=()
    KDOCKW_STATE=()
    [[ -f "$file" ]] || return 1
    IFS= read -r line <"$file" || true
    if [[ "$line" =~ ^format=[0-9]+$ ]]; then
        while IFS= read -r line || [[ -n "$line" ]]; do
            [[ -z "$line" || "$line" == \#* ]] && continue
            [[ "$line" == *=* ]] || return 2
            key="${line%%=*}"
            value="${line#*=}"
            [[ "$key" =~ ^[a-z0-9_]+$ ]] || return 2
            KDOCKW_STATE["$key"]="$value"
        done <"$file"
        return 0
    fi

    mapfile -t legacy <"$file"
    ((${#legacy[@]} == 7)) || return 2
    KDOCKW_STATE[candidate_binary]="${legacy[0]}"
    KDOCKW_STATE[desktop_file]="${legacy[1]}"
    KDOCKW_STATE[stable_binary]="${legacy[2]}"
    KDOCKW_STATE[runtime_data_home]="${legacy[3]}"
    KDOCKW_STATE[runtime_cache_home]="${legacy[4]}"
    KDOCKW_STATE[data_home]="${legacy[5]}"
    KDOCKW_STATE[desktop_id]="${legacy[6]}"
    KDOCKW_STATE[format]="1"
    return 0
}

kdockw_state_get() {
    printf '%s' "${KDOCKW_STATE[$1]:-}"
}

kdockw_state_require() {
    local missing=()
    local key
    for key in "$@"; do
        [[ -n "${KDOCKW_STATE[$key]:-}" ]] || missing+=("$key")
    done
    if ((${#missing[@]})); then
        printf 'missing state field(s): %s\n' "${missing[*]}" >&2
        return 1
    fi
    return 0
}

kdockw_state_archive() {
    local file="$1"
    local base destination stamp
    [[ -f "$file" ]] || return 0
    base="$(basename -- "$file")"
    stamp="$(date -u +%Y%m%dT%H%M%S.%N)"
    destination="${KDOCKW_SESSION_ARCHIVE}/${stamp}-${base}"
    [[ ! -e "$destination" ]] || destination="${destination}.$$"
    mv -- "$file" "$destination" || return 1
    printf '%s\n' "$destination"
}

kdockw_file_sha256() {
    sha256sum -- "$1" | awk '{print $1}'
}

# Prepare the production-config safety copy. An existing copy that matches the
# current production file is reused. A differing copy is archived only when the
# caller proved that no active session owns it; active copies are never
# overwritten. Returns 2 when the copy belongs to an active session.
kdockw_backup_prepare() {
    local production="$1"
    local backup="$2"
    local active_backup="${3:-}"
    local archive temporary
    [[ -f "$production" ]] || return 1
    install -d -m 0700 -- "$(dirname -- "$backup")" || return 1

    if [[ -f "$backup" ]]; then
        if cmp -s -- "$production" "$backup"; then
            [[ "$(stat -c '%a:%u:%g' -- "$production")" == "$(stat -c '%a:%u:%g' -- "$backup")" ]] || return 1
            return 0
        fi
        [[ -z "$active_backup" || "$active_backup" != "$backup" ]] || return 2
        archive="${KDOCKW_SESSION_ARCHIVE}/$(basename -- "$backup").$(date -u +%Y%m%dT%H%M%S.%N).$$"
        mv -- "$backup" "$archive" || return 1
        printf 'Archived previous production config backup: %s\n' "$archive" >&2
    fi

    temporary="${backup}.tmp.$$.$RANDOM"
    cp -a -- "$production" "$temporary" || { rm -f -- "$temporary"; return 1; }
    cmp -s -- "$production" "$temporary" || { rm -f -- "$temporary"; return 1; }
    [[ "$(stat -c '%a:%u:%g' -- "$production")" == "$(stat -c '%a:%u:%g' -- "$temporary")" ]] \
        || { rm -f -- "$temporary"; return 1; }
    mv -f -- "$temporary" "$backup" || return 1
    return 0
}

# Remove only the exact Desktop Entry recorded by the launch. Returns 2 if the
# file changed, 3 if no ownership hash is available.
kdockw_remove_owned_desktop() {
    local file="$1"
    local expected_sha="$2"
    local actual_sha
    [[ -e "$file" ]] || return 0
    [[ -n "$expected_sha" ]] || return 3
    actual_sha="$(kdockw_file_sha256 "$file")" || return 1
    [[ "$actual_sha" == "$expected_sha" ]] || return 2
    rm -- "$file"
}

# Capture Git identity without requiring an upstream. Detached HEAD and local
# branches without an upstream are normal, expected states.
kdockw_git_metadata() {
    local root="$1"
    KDOCKW_GIT_COMMIT=""
    KDOCKW_GIT_BRANCH="UNKNOWN"
    KDOCKW_GIT_UPSTREAM=""
    KDOCKW_GIT_WORKTREE=""
    command -v git >/dev/null 2>&1 || return 0
    git -C "$root" rev-parse --is-inside-work-tree >/dev/null 2>&1 || return 0
    KDOCKW_GIT_COMMIT="$(git -C "$root" rev-parse HEAD 2>/dev/null || true)"
    KDOCKW_GIT_BRANCH="$(git -C "$root" symbolic-ref --short -q HEAD 2>/dev/null || true)"
    [[ -n "$KDOCKW_GIT_BRANCH" ]] || KDOCKW_GIT_BRANCH="DETACHED"
    KDOCKW_GIT_UPSTREAM="$(git -C "$root" rev-parse --abbrev-ref --symbolic-full-name '@{u}' 2>/dev/null || true)"
    KDOCKW_GIT_WORKTREE="$(git -C "$root" rev-parse --show-toplevel 2>/dev/null || true)"
    return 0
}

kdockw_path_is_diagnostic() {
    local candidate="$1"
    local diagnostic_root="$2"
    local build_dir="$3"
    local root resolved
    [[ -n "$candidate" && "$candidate" == /* ]] || return 1
    resolved="$(realpath -m -- "$candidate" 2>/dev/null || printf '%s' "$candidate")"
    for root in "$diagnostic_root" "$build_dir"; do
        [[ -n "$root" ]] || continue
        root="$(realpath -m -- "$root" 2>/dev/null || printf '%s' "$root")"
        [[ "$resolved" == "$root" || "$resolved" == "$root"/* ]] && return 0
    done
    return 1
}

# Prefer the user manager, then the launcher-recorded Plasma config home, then
# a non-diagnostic inherited value, then the XDG default. Never accept a path
# under this diagnostic root or build directory.
kdockw_resolve_production_config_home() {
    local manager_config_home="$1"
    local plasma_config_home="$2"
    local inherited_config_home="$3"
    local home="$4"
    local diagnostic_root="$5"
    local build_dir="$6"
    local candidate
    local -a candidates=("$manager_config_home" "$plasma_config_home" "$inherited_config_home" "${home}/.config")
    for candidate in "${candidates[@]}"; do
        [[ -n "$candidate" && "$candidate" == /* ]] || continue
        kdockw_path_is_diagnostic "$candidate" "$diagnostic_root" "$build_dir" && continue
        [[ -f "${candidate}/kdockwrc" ]] || continue
        [[ "$(stat -c '%u' -- "${candidate}/kdockwrc" 2>/dev/null || true)" == "$(id -u)" ]] || continue
        printf '%s\n' "$candidate"
        return 0
    done
    return 1
}

kdockw_write_production_environment() {
    local file="$1"
    local manager_env="$2"
    local diagnostic_root="$3"
    local build_dir="$4"
    local home="${5:-$HOME}"
    local resolved_config_home="${6:-}"
    local resolved_data_home="${7:-}"
    local resolved_cache_home="${8:-}"
    local key value
    local -a keys=(
        XDG_CONFIG_HOME XDG_CONFIG_DIRS
        XDG_DATA_HOME XDG_DATA_DIRS
        XDG_CACHE_HOME XDG_STATE_HOME
        XDG_RUNTIME_DIR
        QT_LOGGING_RULES QT_QUICK_CONTROLS_STYLE QT_MESSAGE_PATTERN
        WAYLAND_DEBUG LD_PRELOAD
    )
    install -d -m 0700 -- "$(dirname -- "$file")" || return 1
    (umask 077; : >"$file") || return 1
    for key in "${keys[@]}"; do
        value="$(sed -n "s/^${key}=//p" <<<"$manager_env")"
        if [[ -z "$value" || "$value" == *"${diagnostic_root}"* || "$value" == *"${build_dir}"* ]] \
                || kdockw_path_is_diagnostic "$value" "$diagnostic_root" "$build_dir"; then
            value=""
        fi
        case "$key" in
            XDG_CONFIG_HOME)
                if [[ -z "$value" && -n "$resolved_config_home" && "$resolved_config_home" != "${home}/.config" ]]; then
                    value="$resolved_config_home"
                fi
                ;;
            XDG_DATA_HOME)
                if [[ -z "$value" && -n "$resolved_data_home" && "$resolved_data_home" != "${home}/.local/share" ]]; then
                    value="$resolved_data_home"
                fi
                ;;
            XDG_CACHE_HOME)
                if [[ -z "$value" && -n "$resolved_cache_home" && "$resolved_cache_home" != "${home}/.cache" ]]; then
                    value="$resolved_cache_home"
                fi
                ;;
        esac
        if [[ -n "$value" ]]; then
            printf '%s=%s\n' "$key" "$value" >>"$file" || return 1
        else
            printf 'unset:%s\n' "$key" >>"$file" || return 1
        fi
    done
    return 0
}
