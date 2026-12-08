#!/usr/bin/env bash

# Print the version reported by the installed kdockw binary. The caller still
# verifies the binary path, version and restore ownership through the shared
# launcher; this helper only removes the stale hard-coded v0.7.2 default.
kdockw_detect_installed_version() {
    local binary version
    binary="$(command -v kdockw 2>/dev/null || true)"
    [[ -n "$binary" && -x "$binary" ]] || return 1
    version="$("$binary" --version 2>/dev/null || true)"
    case "$version" in
    kdockw\ *) version="${version#kdockw }" ;;
    *) return 1 ;;
    esac
    [[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+([.-][A-Za-z0-9.-]+)?$ ]] || return 1
    printf '%s\n' "$version"
}
