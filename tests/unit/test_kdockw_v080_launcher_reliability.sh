#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Krema Contributors
#
# Deterministic tests for the diagnostic session-state and backup helpers.
# Destructive scenarios use only a temporary fixture, never the owner's
# production configuration or an installed KDockW binary.
set -euo pipefail

repo_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd -P)"
source "${repo_root}/tools/lib/kdockw-diagnostic-session.sh"

test_root="$(mktemp -d "${TMPDIR:-/tmp}/kdockw-launcher-test.XXXXXX")"
trap 'rm -rf -- "$test_root"' EXIT
export KDOCKW_DIAGNOSTIC_SESSION_ROOT="${test_root}/shared-session"
kdockw_session_init "$repo_root" || { echo "cannot initialize session helpers" >&2; exit 1; }

fail() { echo "FAIL: $*" >&2; exit 1; }
assert_eq() { [[ "$1" == "$2" ]] || fail "expected '$2', got '$1' ($3)"; }

# Versioned state round-trip, including spaces, '=' and an empty value.
state_file="${test_root}/state/active-session"
kdockw_state_write "$state_file" \
    candidate_binary "/path with space/kdockw" \
    desktop_file "/data/applications/test.desktop" \
    profile "a=b" \
    empty "" || fail "state write"
kdockw_state_read "$state_file" || fail "state read"
assert_eq "$(kdockw_state_get candidate_binary)" "/path with space/kdockw" "binary path"
assert_eq "$(kdockw_state_get profile)" "a=b" "value containing equals"
assert_eq "$(kdockw_state_get empty)" "" "empty value"
assert_eq "$(kdockw_state_get format)" "2" "format version"
if compgen -G "${state_file}.tmp.*" >/dev/null; then
    fail "temporary state file was left behind"
fi

# Overwriting is atomic and replaces the previous contents.
kdockw_state_write "$state_file" candidate_binary "/new/kdockw" || fail "state replace"
kdockw_state_read "$state_file" || fail "state reread"
assert_eq "$(kdockw_state_get candidate_binary)" "/new/kdockw" "replaced value"

# Legacy seven-line state from an older launcher remains restorable.
legacy="${test_root}/legacy-state"
printf '%s\n' "/stage/kdockw" "/data/applications/test.desktop" "/usr/bin/kdockw" \
    "/state/runtime-data" "/state/runtime-cache" "/home/tester/.local/share" \
    "kdockw-v080-diagnostic-release.desktop" >"$legacy"
kdockw_state_read "$legacy" || fail "legacy state read"
assert_eq "$(kdockw_state_get candidate_binary)" "/stage/kdockw" "legacy binary"
assert_eq "$(kdockw_state_get format)" "1" "legacy format"

# Incomplete and malformed state is rejected instead of guessed.
kdockw_state_write "${test_root}/incomplete" candidate_binary "/stage/kdockw" || fail "incomplete write"
kdockw_state_read "${test_root}/incomplete" || fail "incomplete read"
if kdockw_state_require candidate_binary desktop_file 2>/dev/null; then
    fail "incomplete state passed validation"
fi
printf 'not a state file\n' >"${test_root}/malformed"
if kdockw_state_read "${test_root}/malformed"; then
    fail "malformed state was accepted"
fi

# Backup reuse, archive rotation and active-backup protection.
production="${test_root}/production/kdockwrc"
backup="${test_root}/backups/kdockwrc.production"
mkdir -p "$(dirname "$production")"
printf '[General]\nLanguage=ru\n' >"$production"
chmod 0600 "$production"
kdockw_backup_prepare "$production" "$backup" "" || fail "initial backup"
cmp -s "$production" "$backup" || fail "initial backup differs"
kdockw_backup_prepare "$production" "$backup" "" || fail "backup reuse"
[[ "$(find "$KDOCKW_SESSION_ARCHIVE" -name 'kdockwrc.production.*' | wc -l)" -eq 0 ]] \
    || fail "matching backup was archived"

printf '[General]\nLanguage=en\n' >"$production"
kdockw_backup_prepare "$production" "$backup" "" 2>/dev/null || fail "stale backup rotation"
cmp -s "$production" "$backup" || fail "rotated backup does not match production"
archived_backup="$(find "$KDOCKW_SESSION_ARCHIVE" -name 'kdockwrc.production.*' | head -1)"
[[ -n "$archived_backup" ]] || fail "stale backup was not archived"
grep -q 'Language=ru' "$archived_backup" || fail "archived backup did not preserve the old bytes"

printf '[General]\nLanguage=de\n' >"$production"
if kdockw_backup_prepare "$production" "$backup" "$backup"; then
    fail "active backup was overwritten"
else
    [[ $? -eq 2 ]] || fail "active backup returned the wrong status"
fi
cmp -s "$backup" <(printf '[General]\nLanguage=en\n') || fail "active backup contents changed"

if kdockw_backup_prepare "${test_root}/missing-production" "${test_root}/backups/missing" ""; then
    fail "missing production config produced a backup"
fi
if kdockw_state_write "/proc/kdockw-state-test" candidate_binary "/stage/kdockw" 2>/dev/null; then
    fail "unwritable state path was accepted"
fi

# Owned Desktop Entry removal is hash-checked.
desktop="${test_root}/data/applications/test.desktop"
mkdir -p "$(dirname "$desktop")"
printf '[Desktop Entry]\nExec=/stage/kdockw\n' >"$desktop"
sha="$(kdockw_file_sha256 "$desktop")"
kdockw_remove_owned_desktop "$desktop" "$sha" || fail "owned desktop removal"
[[ ! -e "$desktop" ]] || fail "owned desktop entry remains"
printf '[Desktop Entry]\nExec=/stage/other\n' >"$desktop"
if kdockw_remove_owned_desktop "$desktop" "$sha"; then
    fail "changed desktop entry was removed"
else
    [[ $? -eq 2 ]] || fail "changed desktop returned the wrong status"
fi
[[ -e "$desktop" ]] || fail "changed desktop entry was deleted"
if kdockw_remove_owned_desktop "$desktop" ""; then
    fail "desktop entry without ownership hash was removed"
else
    [[ $? -eq 3 ]] || fail "missing hash returned the wrong status"
fi
kdockw_remove_owned_desktop "${test_root}/missing.desktop" "$sha" || fail "missing desktop is not a no-op"

# Git metadata must not require an upstream and must not leak a fatal message.
if command -v git >/dev/null 2>&1; then
    git_fixture="${test_root}/git-fixture"
    mkdir -p "$git_fixture"
    git -C "$git_fixture" init -q
    git -C "$git_fixture" config user.name "Launcher Test"
    git -C "$git_fixture" config user.email "launcher@example.invalid"
    printf 'fixture\n' >"$git_fixture/README"
    git -C "$git_fixture" add README
    git -C "$git_fixture" commit -q -m "fixture"
    git -C "$git_fixture" switch -q -c local-no-upstream
    git_stderr_file="${test_root}/git-stderr"
    kdockw_git_metadata "$git_fixture" 2>"$git_stderr_file"
    [[ ! -s "$git_stderr_file" ]] || fail "git metadata wrote to stderr: $(cat "$git_stderr_file")"
    assert_eq "$KDOCKW_GIT_BRANCH" "local-no-upstream" "branch"
    [[ "$KDOCKW_GIT_COMMIT" =~ ^[0-9a-f]{40}$ ]] || fail "commit SHA was not captured"
    assert_eq "$KDOCKW_GIT_UPSTREAM" "" "missing upstream is allowed"
    assert_eq "$KDOCKW_GIT_WORKTREE" "$(readlink -f "$git_fixture")" "worktree root"

    git -C "$git_fixture" switch -q --detach
    kdockw_git_metadata "$git_fixture"
    assert_eq "$KDOCKW_GIT_BRANCH" "DETACHED" "detached HEAD"
    [[ "$KDOCKW_GIT_COMMIT" =~ ^[0-9a-f]{40}$ ]] || fail "detached commit SHA was not captured"

    git -C "$git_fixture" worktree add -q "${test_root}/git-worktree" -b launcher-worktree
    kdockw_git_metadata "${test_root}/git-worktree"
    assert_eq "$KDOCKW_GIT_BRANCH" "launcher-worktree" "linked worktree branch"
    assert_eq "$KDOCKW_GIT_UPSTREAM" "" "linked worktree has no upstream"
fi

# Concurrent start/restore critical sections are serialized by the lock.
(
    exec 9>"$KDOCKW_SESSION_LOCK"
    flock 9
    sleep 0.5
) &
lock_holder=$!
sleep 0.1
if (
    exec 9>"$KDOCKW_SESSION_LOCK"
    flock -n 9
); then
    kill "$lock_holder" 2>/dev/null || true
    fail "second launcher acquired the session lock"
fi
wait "$lock_holder" || true

# Archived records use unique names even when created in the same instant.
first_record="${test_root}/records/first"
mkdir -p "$(dirname "$first_record")"
printf 'one\n' >"$first_record"
first_archive="$(kdockw_state_archive "$first_record")" || fail "first archive"
printf 'two\n' >"$first_record"
second_archive="$(kdockw_state_archive "$first_record")" || fail "second archive"
[[ "$first_archive" != "$second_archive" ]] || fail "archive names are not unique"
[[ -f "$first_archive" && -f "$second_archive" ]] || fail "archived records are missing"

# A repeated restore with no recorded session is a safe no-op, not the
# misleading "no restore state" failure.
empty_diagnostic="${test_root}/empty-diagnostic"
empty_session="${test_root}/empty-session"
for attempt in 1 2; do
    output="$(KDOCKW_TEST_DIAGNOSTIC_ROOT="$empty_diagnostic" \
        KDOCKW_DIAGNOSTIC_SESSION_ROOT="$empty_session" \
        "${repo_root}/tools/kdockw-v070-dev-stop-and-restore" 2>&1)" \
        || fail "no-state restore attempt $attempt failed: $output"
    [[ "$output" == *"No active KDockW diagnostic session is recorded; nothing to restore."* ]] \
        || fail "no-state restore attempt $attempt printed: $output"
done

# A corrupt record is preserved and reported instead of guessed.
mkdir -p "${empty_diagnostic}/launcher-state"
printf 'this is not a state file\n' >"${empty_diagnostic}/launcher-state/restore-state"
if KDOCKW_TEST_DIAGNOSTIC_ROOT="$empty_diagnostic" \
    KDOCKW_DIAGNOSTIC_SESSION_ROOT="${test_root}/corrupt-session" \
    "${repo_root}/tools/kdockw-v070-dev-stop-and-restore" >"${test_root}/corrupt.out" 2>&1; then
    fail "corrupt restore state was accepted"
fi
grep -q 'unreadable; preserving' "${test_root}/corrupt.out" || fail "corrupt state was not explained"
[[ -f "${empty_diagnostic}/launcher-state/restore-state" ]] || fail "corrupt state was deleted"

echo "Launcher reliability tests passed."
