# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 KDockW contributors

include("${CMAKE_CURRENT_LIST_DIR}/version_mapping.cmake")

function(expect_mapping version core package_version debian_upstream rpm_release
         is_development is_prerelease)
    kdockw_version_mapping("${version}" actual_core actual_package actual_debian
        actual_rpm actual_development actual_prerelease)
    foreach(pair
            "core=${core}|${actual_core}"
            "package=${package_version}|${actual_package}"
            "debian=${debian_upstream}|${actual_debian}"
            "rpm_release=${rpm_release}|${actual_rpm}"
            "development=${is_development}|${actual_development}"
            "prerelease=${is_prerelease}|${actual_prerelease}")
        string(REPLACE "|" ";" fields "${pair}")
        list(GET fields 0 label_value)
        list(GET fields 1 actual)
        string(REPLACE "=" ";" label_value "${label_value}")
        list(GET label_value 0 label)
        list(GET label_value 1 expected)
        if(NOT actual STREQUAL expected)
            message(FATAL_ERROR
                "${version}: ${label} mapping is '${actual}', expected '${expected}'")
        endif()
    endforeach()
endfunction()

expect_mapping("0.8.0-beta.1" "0.8.0" "0.8.0" "0.8.0~beta.1" "0.1.beta.1" TRUE TRUE)
expect_mapping("0.8.0-beta.2" "0.8.0" "0.8.0" "0.8.0~beta.2" "0.1.beta.2" TRUE TRUE)
expect_mapping("0.8.0-beta.10" "0.8.0" "0.8.0" "0.8.0~beta.10" "0.1.beta.10" TRUE TRUE)
expect_mapping("0.8.0-rc.1" "0.8.0" "0.8.0" "0.8.0~rc.1" "0.1.rc.1" TRUE TRUE)
expect_mapping("0.8.0" "0.8.0" "0.8.0" "0.8.0" "1" FALSE FALSE)
expect_mapping("0.8.1-beta.1" "0.8.1" "0.8.1" "0.8.1~beta.1" "0.1.beta.1" TRUE TRUE)
expect_mapping("0.8.0-dev" "0.8.0" "0.8.0~dev" "0.8.0~dev" "1" TRUE FALSE)

message(STATUS "KDockW version mappings are correct")
