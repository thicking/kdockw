#!/usr/bin/env bash

# Seed an isolated diagnostic config only when its target is absent or empty.
kdockw_diagnostic_profile_directory() {
    local root="$1"
    local name="$2"
    [[ "$name" =~ ^[a-z0-9][a-z0-9-]{0,31}$ ]] || return 1
    printf '%s/profiles/%s\n' "${root%/}" "$name"
}

kdockw_seed_config_if_empty() {
    local target="$1"
    local source="$2"
    local temporary

    [[ -f "$source" ]] || return 0
    [[ ! -s "$target" ]] || return 0
    if [[ -e "$target" && ( ! -f "$target" || -L "$target" ) ]]; then
        return 1
    fi

    mkdir -p -- "$(dirname -- "$target")"
    temporary="$(mktemp "${target}.seed.XXXXXX")" || return 1
    if ! cp -p -- "$source" "$temporary"; then
        rm -f -- "$temporary"
        return 1
    fi
    chmod 0600 "$temporary" || {
        rm -f -- "$temporary"
        return 1
    }
    # Never replace a profile that became non-empty while the copy was made.
    if [[ -s "$target" ]]; then
        rm -f -- "$temporary"
        return 0
    fi
    if [[ -e "$target" && ( ! -f "$target" || -L "$target" ) ]]; then
        rm -f -- "$temporary"
        return 1
    fi
    mv -f -- "$temporary" "$target"
}

# Replace an isolated diagnostic config with the current production config.
# The production file is only read; an existing profile config is archived
# before replacement. Prints the archive path when the previous profile was
# preserved, and an empty line when both files already match.
kdockw_refresh_config_from_production() {
    local target="$1"
    local source="$2"
    local archive_dir="$3"
    local temporary="" archive="" source_before source_after

    [[ -s "$source" && ! -L "$source" ]] || return 1
    [[ "$(stat -c '%u' -- "$source" 2>/dev/null || true)" == "$(id -u)" ]] || return 1
    [[ ! -e "$target" || ( -f "$target" && ! -L "$target" ) ]] || return 1
    [[ "$(realpath -m -- "$source")" != "$(realpath -m -- "$target")" ]] || return 1

    if [[ -f "$target" ]] && cmp -s -- "$source" "$target"; then
        chmod 0600 -- "$target" || return 1
        return 0
    fi

    mkdir -p -- "$(dirname -- "$target")" || return 1
    install -d -m 0700 -- "$archive_dir" || return 1
    temporary="$(mktemp "${target}.refresh.XXXXXX")" || return 1
    source_before="$(sha256sum -- "$source" | awk '{print $1}')"
    [[ -n "$source_before" ]] || { rm -f -- "$temporary"; return 1; }
    if ! cp -p -- "$source" "$temporary" || ! cmp -s -- "$source" "$temporary"; then
        rm -f -- "$temporary"
        return 1
    fi
    source_after="$(sha256sum -- "$source" | awk '{print $1}')"
    if [[ -z "$source_after" || "$source_before" != "$source_after" ]]; then
        rm -f -- "$temporary"
        return 1
    fi
    chmod 0600 -- "$temporary" || {
        rm -f -- "$temporary"
        return 1
    }

    if [[ -f "$target" ]]; then
        archive="${archive_dir}/kdockwrc.$(date -u +%Y%m%dT%H%M%S.%N).$$"
        mv -- "$target" "$archive" || {
            rm -f -- "$temporary"
            return 1
        }
    fi
    if ! mv -f -- "$temporary" "$target"; then
        if [[ -n "$archive" && ! -e "$target" ]]; then
            mv -- "$archive" "$target" || true
        fi
        rm -f -- "$temporary"
        return 1
    fi
    [[ -n "$archive" ]] && printf '%s\n' "$archive"
    return 0
}

# Copy only the icon theme selection into an isolated diagnostic profile. The
# profile keeps its own KDockW settings while Qt/KDE resolve icons through the
# user's installed theme. Existing candidate theme choices are never replaced.
kdockw_seed_icon_theme_if_missing() {
    local source_config_home="$1"
    local target_config_home="$2"
    local source_file="${source_config_home%/}/kdeglobals"
    local target_file="${target_config_home%/}/kdeglobals"
    local source_theme target_theme

    [[ -f "$source_file" ]] || return 0
    if [[ -e "$target_file" && ( ! -f "$target_file" || -L "$target_file" ) ]]; then
        return 1
    fi

    source_theme="$(kreadconfig6 --file "$source_file" --group Icons --key Theme 2>/dev/null || true)"
    [[ -n "$source_theme" ]] || return 0
    target_theme="$(kreadconfig6 --file "$target_file" --group Icons --key Theme 2>/dev/null || true)"
    [[ -n "$target_theme" ]] && return 0

    mkdir -p -- "$target_config_home"
    kwriteconfig6 --file "$target_file" --group Icons --key Theme "$source_theme" || return 1
    target_theme="$(kreadconfig6 --file "$target_file" --group Icons --key Theme 2>/dev/null || true)"
    [[ "$target_theme" == "$source_theme" ]]
}
