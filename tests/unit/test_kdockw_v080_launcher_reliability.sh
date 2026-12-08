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
source "${repo_root}/tools/lib/kdockw-stable-version.sh"

test_root="$(mktemp -d "${TMPDIR:-/tmp}/kdockw-launcher-test.XXXXXX")"
trap 'rm -rf -- "$test_root"' EXIT
diagnostic_root="${test_root}/diagnostics/v080-dev"
build_dir="${test_root}/build/v080-diagnostic-release"
mkdir -p "$diagnostic_root" "$build_dir"
export KDOCKW_DIAGNOSTIC_SESSION_ROOT="${test_root}/shared-session"
kdockw_session_init "$repo_root" || { echo "cannot initialize session helpers" >&2; exit 1; }

fail() { echo "FAIL: $*" >&2; exit 1; }
assert_eq() { [[ "$1" == "$2" ]] || fail "expected '$2', got '$1' ($3)"; }

# The installed-version probe follows the actual installed binary instead of
# the stale v0.7.2 launcher default. The real launcher still verifies the
# binary path, exact version and restore ownership after this probe.
fake_bin="${test_root}/fake-bin"
mkdir -p "$fake_bin"
cat >"$fake_bin/kdockw" <<'SH'
#!/bin/sh
printf 'kdockw 0.8.0-beta.3\n'
SH
chmod 0755 "$fake_bin/kdockw"
assert_eq "$(PATH="$fake_bin:$PATH" kdockw_detect_installed_version)" "0.8.0-beta.3" "detected installed version"
cat >"$fake_bin/kdockw" <<'SH'
#!/bin/sh
printf 'unexpected output\n'
SH
if PATH="$fake_bin:$PATH" kdockw_detect_installed_version >/dev/null 2>&1; then
    fail "malformed installed version was accepted"
fi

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

# Production config discovery ignores inherited diagnostic paths and trusts
# the user manager or a verified Plasma config home first.
prod_config="${test_root}/prod-config"
diag_config="${diagnostic_root}/profiles/update-checker-review/xdg-config"
home_config="${test_root}/home/.config"
mkdir -p "$prod_config" "$diag_config" "$home_config"
printf '[General]\n' >"$prod_config/kdockwrc"
printf '[General]\n' >"$diag_config/kdockwrc"
printf '[General]\n' >"$home_config/kdockwrc"
resolved="$(kdockw_resolve_production_config_home "$prod_config" "$diag_config" "$diag_config" \
    "$test_root/home" "$diagnostic_root" "$build_dir")"
assert_eq "$resolved" "$prod_config" "manager production config"
resolved="$(kdockw_resolve_production_config_home "$diag_config" "$prod_config" "$diag_config" \
    "$test_root/home" "$diagnostic_root" "$build_dir")"
assert_eq "$resolved" "$prod_config" "verified Plasma config home"
resolved="$(kdockw_resolve_production_config_home "$diag_config" "$diag_config" "$diag_config" \
    "$test_root/home" "$diagnostic_root" "$build_dir")"
assert_eq "$resolved" "$home_config" "home fallback after diagnostic inheritance"
if kdockw_resolve_production_config_home "$diag_config" "$diag_config" "$diag_config" \
    "$test_root/missing-home" "$diagnostic_root" "$build_dir"; then
    fail "diagnostic production config path was accepted"
fi
kdockw_path_is_diagnostic "$diagnostic_root/profiles/update-checker-review" "$diagnostic_root" "$build_dir" \
    || fail "diagnostic root was not recognized"
if kdockw_path_is_diagnostic "$prod_config" "$diagnostic_root" "$build_dir"; then
    fail "production config was classified as diagnostic"
fi

# The candidate must run in the normal user-manager KDE environment. Its
# isolation is explicit: a diagnostic config file and profile-owned state, not
# a process-wide XDG replacement that would leak into launched applications.
launcher="${repo_root}/tools/kdockw-v070-dev-start"
restore="${repo_root}/tools/kdockw-v070-dev-stop-and-restore"
if grep -Eq 'setenv="XDG_(CONFIG|DATA|CACHE|RUNTIME)' "$launcher"; then
    fail "diagnostic launcher still overrides a standard XDG path"
fi
candidate_unit="$(awk '/systemd-run --user --no-block --collect --unit="\$service"/{inside=1} inside{print} /"\$\{candidate_command\[@\]}"/{inside=0}' "$launcher")"
[[ -n "$candidate_unit" ]] || fail "could not inspect the candidate systemd unit"
if grep -q 'XDG_' <<<"$candidate_unit"; then
    fail "candidate systemd unit still overrides a standard XDG path"
fi
if grep -q 'KDOCKW_DIAGNOSTIC_PRODUCTION_ENV_FILE' "$launcher" "$restore"; then
    fail "obsolete production-environment replay is still present"
fi
if grep -q 'production_env_file' "$restore"; then
    fail "restore still replays a recorded environment"
fi
grep -q 'KDOCKW_DIAGNOSTIC_CONFIG=' "$launcher" \
    || fail "diagnostic launcher does not pass an explicit config file"
grep -q -- '--refresh-config' "$launcher" \
    || fail "diagnostic launcher has no explicit profile config refresh"
grep -q 'kdockw_refresh_config_from_production' "$launcher" \
    || fail "diagnostic launcher does not sync profiles from the installed user config"
refresh_test_root="${test_root}/refresh-validation"
mkdir -p "$refresh_test_root/diagnostics" "$refresh_test_root/session"
if output="$(KDOCKW_TEST_DIAGNOSTIC_ROOT="$refresh_test_root/diagnostics" \
        KDOCKW_DIAGNOSTIC_SESSION_ROOT="$refresh_test_root/session" \
        "$launcher" --refresh-config 2>&1)"; then
    fail "profile refresh without --profile was accepted"
fi
[[ "$output" == *"--refresh-config requires an isolated --profile"* ]] \
    || fail "profile refresh without --profile printed: $output"
if output="$(KDOCKW_TEST_DIAGNOSTIC_ROOT="$refresh_test_root/diagnostics" \
        KDOCKW_DIAGNOSTIC_SESSION_ROOT="$refresh_test_root/session" \
        "$launcher" --preflight-only --profile appearance-polish-review --refresh-config 2>&1)"; then
    fail "profile refresh was combined with read-only preflight"
fi
[[ "$output" == *"--refresh-config modifies the profile"* ]] \
    || fail "profile refresh with preflight printed: $output"
grep -q 'KDE environment: inherited from the user manager' "$launcher" \
    || fail "diagnostic launcher does not document the normal KDE environment"
if grep -Eq 'restore_environment_(set|unset)|/usr/bin/env .*stable_binary' "$restore"; then
    fail "restore wraps the stable binary in a diagnostic environment"
fi
grep -q 'systemd-run --user --no-block --collect --unit="$recorded_restore_service"' "$restore" \
    || fail "restore does not start stable through the user manager"

# No diagnostic helper process remains in the build or install tree.
if grep -Rqs 'kdockw-open-url-helper' "${repo_root}/src" "${repo_root}/CMakeLists.txt"; then
    fail "removed OpenUrl helper is still referenced"
fi
if grep -Rqs 'ScopedProduction\|LaunchEnvironment::' "${repo_root}/src"; then
    fail "removed environment guard is still referenced"
fi

# Downloads Stack must never execute a downloaded file implicitly.
downloads_source="${repo_root}/src/models/downloadsstackmodel.cpp"
grep -q 'setRunExecutables(false)' "$downloads_source" \
    || fail "Downloads Stack lost the no-executable guard"
grep -q 'setShowOpenOrExecuteDialog(false)' "$downloads_source" \
    || fail "Downloads Stack lost the no-execute dialog guard"

# Trash has two explicit backends: production KIO and an isolated diagnostic
# store. A diagnostic session must receive both explicit paths, and the
# diagnostic backend must not contain production KIO trash operations.
trash_backend="${repo_root}/src/models/diagnostictrashbackend.cpp"
trash_state="${repo_root}/src/models/trashstate.cpp"
grep -q 'KDOCKW_DIAGNOSTIC_TRASH_FIXTURE_ROOT' "$launcher" "$trash_state" \
    || fail "diagnostic launcher/backend does not use the explicit fixture root"
grep -q 'KDOCKW_DIAGNOSTIC_TRASH_STORE' "$launcher" "$trash_state" \
    || fail "diagnostic launcher/backend does not use the explicit store"
grep -q 'KDOCKW_DIAGNOSTIC_TRASH=1' "$launcher" \
    || fail "diagnostic launcher does not mark the isolated Trash backend"
grep -q 'm_diagnosticBackend' "$trash_state" \
    || fail "TrashState has no diagnostic backend selection"
if grep -qE 'DeleteOrTrashJob|KIO::trash|trash:/' "$trash_backend"; then
    fail "diagnostic Trash backend contains a production KIO trash operation"
fi
grep -q 'DeleteOrTrashJob' "$trash_state" \
    || fail "production Trash path lost the KIO DeleteOrTrashJob"
grep -q 'OpenUrlJob(kTrashUrl' "$trash_state" \
    || fail "production Trash path lost the standard trash:/ open"
grep -q 'KIO::AskUserActionInterface::EmptyTrash' "$trash_state" \
    || fail "production Trash path lost the KIO EmptyTrash action"
grep -q 'KIO::AskUserActionInterface::DefaultConfirmation' "$trash_state" \
    || fail "production Trash path lost KDE's standard confirmation"
[[ -x "${repo_root}/tools/kdockw-v080-trash-fixtures" ]] \
    || fail "diagnostic Trash fixture helper is missing"

# The safe fixture helper creates only profile-local fixture/store paths and
# refuses a profile name that could escape the diagnostic root.
fixture_test_root="${test_root}/trash-fixture-test"
KDOCKW_TEST_DIAGNOSTIC_ROOT="$fixture_test_root" \
    "${repo_root}/tools/kdockw-v080-trash-fixtures" reset --profile trash-test >/dev/null \
    || fail "could not reset safe Trash fixtures"
[[ -f "${fixture_test_root}/profiles/trash-test/trash-fixtures/note.txt" ]] \
    || fail "safe Trash fixture file was not created"
[[ -d "${fixture_test_root}/profiles/trash-test/trash-store/files" ]] \
    || fail "safe Trash store was not created"
if KDOCKW_TEST_DIAGNOSTIC_ROOT="$fixture_test_root" \
    "${repo_root}/tools/kdockw-v080-trash-fixtures" reset --profile ../escape >/dev/null 2>&1; then
    fail "fixture helper accepted an escaping profile name"
fi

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
