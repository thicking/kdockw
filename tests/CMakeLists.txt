# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Krema Contributors

find_package(Catch2 3 REQUIRED)
include(Catch)

# ApplicationCatalog tests use KService's real catalog. Seed a private XDG
# data home so the same test applications are available on developer systems
# and in the minimal CI image.
set(KDOCKW_TEST_CATALOG_ROOT "${CMAKE_BINARY_DIR}/tests/application-catalog")
set(KDOCKW_TEST_CATALOG_CONFIG_HOME "${KDOCKW_TEST_CATALOG_ROOT}/config")
set(KDOCKW_TEST_CATALOG_CACHE_HOME "${KDOCKW_TEST_CATALOG_ROOT}/cache")
set(KDOCKW_TEST_CATALOG_DATA_HOME "${KDOCKW_TEST_CATALOG_ROOT}/data")
set(KDOCKW_TEST_CATALOG_DATA_DIRS "/usr/local/share:/usr/share")

# The manual Update Checker launcher has no third-party Python dependencies.
# Register its regression suite when a Python 3 interpreter is available, while
# keeping Python optional for distribution builds that do not run CTest.
find_program(KDOCKW_PYTHON3_EXECUTABLE NAMES python3)
if(KDOCKW_PYTHON3_EXECUTABLE)
    add_test(NAME kdockw_update_checker_launcher_tests
        COMMAND ${KDOCKW_PYTHON3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/unit/test_update_checker_launcher.py
    )
    set_tests_properties(kdockw_update_checker_launcher_tests PROPERTIES LABELS "diagnostic;launcher" TIMEOUT 30)
    add_test(NAME kdockw_core_metadata
        COMMAND ${KDOCKW_PYTHON3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/unit/test_core_metadata.py
    )
    set_tests_properties(kdockw_core_metadata PROPERTIES LABELS "unit;diagnostic" TIMEOUT 15)
    if(KDOCKW_DIAGNOSTIC_BUILD AND KDOCKW_DIAGNOSTIC_VERSION STREQUAL "0.7.0")
        add_test(NAME kdockw_v070_wayland_trace_tools
            COMMAND ${KDOCKW_PYTHON3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/unit/test_kdockw_v070_wayland_trace_tools.py
                ${CMAKE_SOURCE_DIR}/tools/kdockw-v070-wayland-trace-filter.py
        )
        set_tests_properties(kdockw_v070_wayland_trace_tools PROPERTIES LABELS "diagnostic;wayland" TIMEOUT 15)
    endif()
endif()

add_test(NAME kdockw_desktop_entries
    COMMAND ${CMAKE_COMMAND}
        -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
        -DBINARY_DIR=${CMAKE_BINARY_DIR}/src
        -P ${CMAKE_CURRENT_SOURCE_DIR}/check_desktop_entries.cmake
)

add_test(NAME kdockw_config_migration
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/migration-scripts.sh ${CMAKE_SOURCE_DIR}
)
set_tests_properties(kdockw_config_migration PROPERTIES LABELS "migration" TIMEOUT 30)

if(UNIX AND EXISTS "/usr/bin/readelf" AND EXISTS "/usr/bin/true" AND EXISTS "/usr/bin/false")
    add_test(NAME kdockw_stage_build_id
        COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/unit/test_kdockw_stage_build_id.sh
    )
    set_tests_properties(kdockw_stage_build_id PROPERTIES LABELS "diagnostic;launcher" TIMEOUT 10)
endif()

add_test(NAME kdockw_v080_launcher_reliability
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/unit/test_kdockw_v080_launcher_reliability.sh
)
set_tests_properties(kdockw_v080_launcher_reliability PROPERTIES LABELS "launcher" TIMEOUT 30)

if(KDOCKW_DIAGNOSTIC_BUILD)
    add_test(NAME kdockw_diagnostic_config_seed
        COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/unit/test_kdockw_config_seed.sh
    )
    set_tests_properties(kdockw_diagnostic_config_seed PROPERTIES LABELS "diagnostic;launcher" TIMEOUT 10)
    add_test(NAME kdockw_v051_launcher_active_guard
        COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/unit/test_kdockw_v051_launcher_active_guard.sh
    )
    set_tests_properties(kdockw_v051_launcher_active_guard PROPERTIES LABELS "diagnostic;launcher" TIMEOUT 30)
    if(KDOCKW_DIAGNOSTIC_VERSION STREQUAL "0.6.0")
        add_test(NAME kdockw_v060_launcher_active_guard
            COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/unit/test_kdockw_v060_launcher_active_guard.sh
                ${CMAKE_BINARY_DIR}/CMakeCache.txt
        )
        set_tests_properties(kdockw_v060_launcher_active_guard PROPERTIES LABELS "diagnostic;launcher" TIMEOUT 30)
        if(KDOCKW_PYTHON3_EXECUTABLE)
            add_test(NAME kdockw_v060_taskmanager_preflight
                COMMAND ${KDOCKW_PYTHON3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/unit/test_kdockw_v060_taskmanager_preflight.py
            )
            set_tests_properties(kdockw_v060_taskmanager_preflight PROPERTIES LABELS "diagnostic;taskmanager" TIMEOUT 15)
            add_test(NAME kdockw_v060_runtime_observer
                COMMAND ${KDOCKW_PYTHON3_EXECUTABLE}
                    ${CMAKE_CURRENT_SOURCE_DIR}/unit/test_kdockw_v060_runtime_observer.py
            )
            set_tests_properties(kdockw_v060_runtime_observer PROPERTIES LABELS "diagnostic;performance" TIMEOUT 15)
        endif()
    endif()
endif()

if(KDOCKW_DIAGNOSTIC_BUILD)
    # A launcher-marked diagnostic session must fail closed when its explicit
    # config path is missing, rather than reading the production kdockwrc.
    add_test(NAME kdockw_diagnostic_config_required
        COMMAND $<TARGET_FILE:kdockw>
    )
    set_tests_properties(kdockw_diagnostic_config_required PROPERTIES
        ENVIRONMENT_MODIFICATION "KDOCKW_DIAGNOSTIC_SESSION=set:1;KDOCKW_DIAGNOSTIC_CONFIG=unset:;QT_QPA_PLATFORM=set:offscreen;WAYLAND_DISPLAY=unset:;DISPLAY=unset:"
        WILL_FAIL TRUE
        TIMEOUT 20
    )
endif()

add_test(NAME kdockw_version_metadata
    COMMAND ${CMAKE_COMMAND}
        -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
        -DKDOCKW_VERSION=${KDOCKW_VERSION}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/check_version_metadata.cmake
)
add_test(NAME kdockw_version_mapping
    COMMAND ${CMAKE_COMMAND}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/check_version_mapping.cmake
)
add_test(NAME kdockw_version_metadata_stable
    COMMAND ${CMAKE_COMMAND}
        -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
        -DFIXTURE_DIR=${CMAKE_CURRENT_BINARY_DIR}/stable-version-fixture
        -P ${CMAKE_CURRENT_SOURCE_DIR}/check_stable_version_fixture.cmake
)
add_test(NAME kdockw_distro_source_version
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/distro/test-source-version.sh
)
set_tests_properties(kdockw_distro_source_version PROPERTIES TIMEOUT 10)

# CLI contract (issue #59): `kdockw --version` prints "kdockw <version>" and
# `kdockw --help`/`--author`/`--license` their text, exiting 0 without a
# display or a running instance. These run headless (display env unset), like
# a package build's smoke check.
add_test(NAME kdockw_cli_version
    COMMAND $<TARGET_FILE:kdockw> --version
)
add_test(NAME kdockw_cli_help
    COMMAND $<TARGET_FILE:kdockw> --help
)
add_test(NAME kdockw_cli_author
    COMMAND $<TARGET_FILE:kdockw> --author
)
add_test(NAME kdockw_cli_author_attribution
    COMMAND ${CMAKE_COMMAND}
        -DEXECUTABLE=$<TARGET_FILE:kdockw>
        -P ${CMAKE_CURRENT_SOURCE_DIR}/check_cli_author.cmake
)
add_test(NAME kdockw_cli_license
    COMMAND $<TARGET_FILE:kdockw> --license
)
set_tests_properties(kdockw_cli_version kdockw_cli_help kdockw_cli_author kdockw_cli_author_attribution kdockw_cli_license
    PROPERTIES
        ENVIRONMENT_MODIFICATION "WAYLAND_DISPLAY=unset:;DISPLAY=unset:;QT_QPA_PLATFORM=unset:;XDG_RUNTIME_DIR=set:/tmp/kdockw-cli-test-runtime"
        TIMEOUT 60
)
set_tests_properties(kdockw_cli_version PROPERTIES
    PASS_REGULAR_EXPRESSION "^kdockw ${KDOCKW_DISPLAY_VERSION}"
)
set_tests_properties(kdockw_cli_help PROPERTIES
    PASS_REGULAR_EXPRESSION "KDE Dock for Wayland"
)
set_tests_properties(kdockw_cli_author PROPERTIES
    PASS_REGULAR_EXPRESSION "thicking"
)
set_tests_properties(kdockw_cli_license PROPERTIES
    PASS_REGULAR_EXPRESSION "GNU GENERAL PUBLIC LICENSE"
)

# In a private session (issue #59):
# - `kdockw --version` while the dock is already running must print the
#   version before KDBusService's single-instance check forwards it away; the
#   first instance is started with a Qt option (-platform wayland), which must
#   still be accepted, so this also covers launching the real dock.
# - An unknown option must fail with "Unknown option". It is checked after
#   QApplication has consumed Qt's own options, so it needs a display: headless
#   it aborts in QApplication like any GUI launch.
# - The running dock's desktop file name is com.thicking.kdockw, unless the
#   advertised --desktopfile option overrides it.
find_program(KWIN_WAYLAND_EXECUTABLE kwin_wayland)
find_program(DBUS_RUN_SESSION_EXECUTABLE dbus-run-session)
if(KWIN_WAYLAND_EXECUTABLE AND DBUS_RUN_SESSION_EXECUTABLE)
    add_test(NAME kdockw_cli_version_while_running
        COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} -- ${CMAKE_SOURCE_DIR}/tests/run-with-kwin.sh
            ${CMAKE_CURRENT_SOURCE_DIR}/version-while-running.sh $<TARGET_FILE:kdockw> "kdockw ${KDOCKW_DISPLAY_VERSION}"
    )
    add_test(NAME kdockw_cli_unknown_option
        COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} -- ${CMAKE_SOURCE_DIR}/tests/run-with-kwin.sh
            ${CMAKE_CURRENT_SOURCE_DIR}/cli-unknown-option.sh $<TARGET_FILE:kdockw>
    )
    add_test(NAME kdockw_cli_desktopfile_default
        COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} -- ${CMAKE_SOURCE_DIR}/tests/run-with-kwin.sh
            ${CMAKE_CURRENT_SOURCE_DIR}/desktop-file-name.sh $<TARGET_FILE:kdockw> com.thicking.kdockw
    )
    add_test(NAME kdockw_cli_desktopfile_option
        COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} -- ${CMAKE_SOURCE_DIR}/tests/run-with-kwin.sh
            ${CMAKE_CURRENT_SOURCE_DIR}/desktop-file-name.sh $<TARGET_FILE:kdockw> org.example.Test
            --desktopfile org.example.Test
    )
    set_tests_properties(kdockw_cli_version_while_running kdockw_cli_unknown_option
        kdockw_cli_desktopfile_default kdockw_cli_desktopfile_option
        PROPERTIES TIMEOUT 120)
endif()

add_subdirectory(unit)
add_subdirectory(integration)
add_subdirectory(kwin)
add_subdirectory(qml)

add_test(NAME kdockw_install_brand_assets
    COMMAND ${CMAKE_COMMAND}
        -DBINARY_DIR=${CMAKE_BINARY_DIR}
        -DSTAGE_DIR=${CMAKE_BINARY_DIR}/tests/install-brand-check
        -P ${CMAKE_CURRENT_SOURCE_DIR}/check_install_brand_assets.cmake
)
set_tests_properties(kdockw_install_brand_assets PROPERTIES TIMEOUT 120)

if(KDOCKW_E2E_TESTS)
    add_subdirectory(appium)
endif()
