#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 KDockW Contributors
#
# Report the environment of a child launched through KIO's real asynchronous
# Wayland activation-token path. The output file is passed by the integration
# test, not through a KDOCKW_* variable that the candidate clears at startup.

set -eu

output="${TEST_FIXTURE_OUTPUT:?missing TEST_FIXTURE_OUTPUT}"
umask 077
{
    printf 'XDG_CONFIG_HOME=%s\n' "${XDG_CONFIG_HOME-}"
    printf 'XDG_DATA_HOME=%s\n' "${XDG_DATA_HOME-}"
    printf 'XDG_CACHE_HOME=%s\n' "${XDG_CACHE_HOME-}"
    printf 'XDG_DATA_DIRS=%s\n' "${XDG_DATA_DIRS-}"
    printf 'XDG_RUNTIME_DIR=%s\n' "${XDG_RUNTIME_DIR-}"
    printf 'KDOCKW_GEOMETRY_TRACE=%s\n' "${KDOCKW_GEOMETRY_TRACE-}"
    printf 'KDOCKW_PREVIEW_CAPTURE_MODE=%s\n' "${KDOCKW_PREVIEW_CAPTURE_MODE-}"
    printf 'KDOCKW_MEDIA_DIAGNOSTICS=%s\n' "${KDOCKW_MEDIA_DIAGNOSTICS-}"
    printf 'XDG_ACTIVATION_TOKEN_PRESENT=%s\n' "$([ -n "${XDG_ACTIVATION_TOKEN-}" ] && printf yes || printf no)"
    printf 'XDG_ACTIVATION_TOKEN_VALUE=%s\n' "${XDG_ACTIVATION_TOKEN-}"
} >"$output"
