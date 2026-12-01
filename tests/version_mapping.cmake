# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 KDockW contributors

# Map a canonical application version to package-manager forms.
#
# The application and source archive always carry the full SemVer value.
# Debian orders public pre-releases with '~'; RPM uses the numeric core as
# Version and a leading-zero Release so beta/RC sort before the final package.
function(kdockw_version_mapping version out_core out_package_version
         out_debian_upstream out_rpm_release out_is_development out_is_prerelease)
    if(version MATCHES "^([0-9]+\\.[0-9]+\\.[0-9]+)$")
        set(core "${CMAKE_MATCH_1}")
        set(package_version "${core}")
        set(debian_upstream "${core}")
        set(rpm_release "1")
        set(is_development FALSE)
        set(is_prerelease FALSE)
    elseif(version MATCHES "^([0-9]+\\.[0-9]+\\.[0-9]+)-dev$")
        set(core "${CMAKE_MATCH_1}")
        set(package_version "${core}~dev")
        set(debian_upstream "${core}~dev")
        set(rpm_release "1")
        set(is_development TRUE)
        set(is_prerelease FALSE)
    elseif(version MATCHES "^([0-9]+\\.[0-9]+\\.[0-9]+)-(beta|rc)\\.(0|[1-9][0-9]*)$")
        set(core "${CMAKE_MATCH_1}")
        set(stage "${CMAKE_MATCH_2}")
        set(number "${CMAKE_MATCH_3}")
        set(package_version "${core}")
        set(debian_upstream "${core}~${stage}.${number}")
        set(rpm_release "0.1.${stage}.${number}")
        set(is_development TRUE)
        set(is_prerelease TRUE)
    else()
        message(FATAL_ERROR
            "KDOCKW_VERSION must be X.Y.Z, X.Y.Z-beta.N, X.Y.Z-rc.N or X.Y.Z-dev: ${version}")
    endif()

    set(${out_core} "${core}" PARENT_SCOPE)
    set(${out_package_version} "${package_version}" PARENT_SCOPE)
    set(${out_debian_upstream} "${debian_upstream}" PARENT_SCOPE)
    set(${out_rpm_release} "${rpm_release}" PARENT_SCOPE)
    set(${out_is_development} "${is_development}" PARENT_SCOPE)
    set(${out_is_prerelease} "${is_prerelease}" PARENT_SCOPE)
endfunction()
