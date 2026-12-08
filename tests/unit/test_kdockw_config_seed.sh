#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd -P)"
source "${repo_root}/tools/lib/kdockw-config-seed.sh"

temporary_dir="$(mktemp -d "${TMPDIR:-/tmp}/kdockw-config-seed.XXXXXX")"
trap 'rm -rf -- "$temporary_dir"' EXIT
source_file="${temporary_dir}/production/kdockwrc"
target_file="${temporary_dir}/diagnostic/kdockwrc"
profile_directory="$(kdockw_diagnostic_profile_directory "$temporary_dir" "launcher-review")"
[[ "$profile_directory" == "${temporary_dir}/profiles/launcher-review" ]]
if kdockw_diagnostic_profile_directory "$temporary_dir" "../production" >/dev/null; then
    printf 'Unsafe diagnostic profile name was accepted.\n' >&2
    exit 1
fi
profile_config="${profile_directory}/kdockwrc"
mkdir -p "$(dirname -- "$source_file")"
printf '[General]\nPinnedLaunchers=one.desktop\n' > "$source_file"
chmod 0600 "$source_file"

kdockw_seed_config_if_empty "$target_file" "$source_file"
cmp -s "$source_file" "$target_file"
kdockw_seed_config_if_empty "$profile_config" "$source_file"
cmp -s "$source_file" "$profile_config"
[[ "$(stat -c '%a' "$target_file")" == 600 ]]

printf '[General]\nDockEntries=user-edited\n' > "$target_file"
cp -- "$target_file" "${temporary_dir}/expected"
printf '[General]\nPinnedLaunchers=changed.desktop\n' > "$source_file"
kdockw_seed_config_if_empty "$target_file" "$source_file"
cmp -s "${temporary_dir}/expected" "$target_file"

: > "$target_file"
kdockw_seed_config_if_empty "$target_file" "$source_file"
cmp -s "$source_file" "$target_file"
printf 'Diagnostic config seeding copies absent/empty targets and preserves non-empty profiles.\n'

# Refresh is explicit: it replaces a stale profile with a consistent copy of
# the current production config, archives the old profile, and never writes to
# the production source.
refresh_root="${temporary_dir}/refresh"
refresh_source="${refresh_root}/production/kdockwrc"
refresh_target="${refresh_root}/profile/kdockwrc"
refresh_archive_dir="${refresh_root}/archive"
mkdir -p "$(dirname -- "$refresh_source")" "$(dirname -- "$refresh_target")"
printf '[General]\nPinnedLaunchers=one.desktop,two.desktop\nDockEntries=fresh-order\n' > "$refresh_source"
printf '[General]\nPinnedLaunchers=one.desktop,two.desktop\nDockEntries=fresh-order\n' > "${refresh_root}/expected"
printf '[General]\nPinnedLaunchers=stale.desktop\n' > "$refresh_target"
chmod 0664 "$refresh_target"
chmod 0600 "$refresh_source"
refresh_source_sha="$(sha256sum -- "$refresh_source" | awk '{print $1}')"
refresh_archive="$(kdockw_refresh_config_from_production \
    "$refresh_target" "$refresh_source" "$refresh_archive_dir")"
[[ -n "$refresh_archive" && -f "$refresh_archive" ]] \
    || { printf 'Previous profile config was not archived.\n' >&2; exit 1; }
cmp -s "$refresh_target" "${refresh_root}/expected"
[[ "$(stat -c '%a' "$refresh_target")" == 600 ]]
[[ "$(sha256sum -- "$refresh_source" | awk '{print $1}')" == "$refresh_source_sha" ]]
[[ "$(cat "$refresh_archive")" == *'PinnedLaunchers=stale.desktop'* ]]

refresh_archive="$(kdockw_refresh_config_from_production \
    "$refresh_target" "$refresh_source" "$refresh_archive_dir")"
[[ -z "$refresh_archive" ]] || { printf 'Matching profile was archived unnecessarily.\n' >&2; exit 1; }

printf '[General]\nPinnedLaunchers=three.desktop\nDockEntries=updated-order\n' > "$refresh_source"
refresh_archive="$(kdockw_refresh_config_from_production \
    "$refresh_target" "$refresh_source" "$refresh_archive_dir")"
[[ -n "$refresh_archive" && -f "$refresh_archive" ]] \
    || { printf 'Updated production config did not archive the old profile.\n' >&2; exit 1; }
cmp -s "$refresh_target" "$refresh_source"

ln -s "$refresh_source" "${refresh_root}/linked-profile"
if kdockw_refresh_config_from_production "${refresh_root}/linked-profile" \
        "$refresh_source" "$refresh_archive_dir"; then
    printf 'Symlinked profile config was replaced.\n' >&2
    exit 1
fi
[[ -L "${refresh_root}/linked-profile" ]]
ln -s "$refresh_source" "${refresh_root}/linked-production"
if kdockw_refresh_config_from_production "$refresh_target" \
        "${refresh_root}/linked-production" "$refresh_archive_dir"; then
    printf 'Symlinked production config was accepted.\n' >&2
    exit 1
fi
mkdir -p "${refresh_root}/directory-target"
if kdockw_refresh_config_from_production "${refresh_root}/directory-target" \
        "$refresh_source" "$refresh_archive_dir"; then
    printf 'Directory profile config was accepted.\n' >&2
    exit 1
fi
: > "${refresh_root}/empty-production"
if kdockw_refresh_config_from_production "$refresh_target" \
        "${refresh_root}/empty-production" "$refresh_archive_dir"; then
    printf 'Empty production config was accepted.\n' >&2
    exit 1
fi
printf 'Explicit profile refresh copies production settings, archives the old profile, and refuses unsafe paths.\n'

source_xdg="${temporary_dir}/source-xdg"
target_xdg="${temporary_dir}/target-xdg"
mkdir -p "$source_xdg"
printf '[General]\nColorScheme=TestScheme\n\n[Icons]\nTheme=MacTahoe\n' > "${source_xdg}/kdeglobals"
kdockw_seed_icon_theme_if_missing "$source_xdg" "$target_xdg"
[[ "$(kreadconfig6 --file "${target_xdg}/kdeglobals" --group Icons --key Theme)" == MacTahoe ]]
[[ "$(kreadconfig6 --file "${target_xdg}/kdeglobals" --group General --key ColorScheme)" == '' ]]

kwriteconfig6 --file "${target_xdg}/kdeglobals" --group Icons --key Theme CandidateTheme
printf '[Icons]\nTheme=ChangedProductionTheme\n' > "${source_xdg}/kdeglobals"
kdockw_seed_icon_theme_if_missing "$source_xdg" "$target_xdg"
[[ "$(kreadconfig6 --file "${target_xdg}/kdeglobals" --group Icons --key Theme)" == CandidateTheme ]]

mkdir -p "${temporary_dir}/no-theme-source" "${temporary_dir}/no-theme-target"
printf '[General]\nColorScheme=TestScheme\n' > "${temporary_dir}/no-theme-source/kdeglobals"
kdockw_seed_icon_theme_if_missing "${temporary_dir}/no-theme-source" "${temporary_dir}/no-theme-target"
[[ ! -e "${temporary_dir}/no-theme-target/kdeglobals" ]]
printf 'Isolated diagnostic XDG config inherits only the source icon theme when unset.\n'
