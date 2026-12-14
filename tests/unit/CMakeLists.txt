# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Krema Contributors

find_package(Qt6 REQUIRED COMPONENTS Test)

add_executable(kdockw_unit_tests
    main.cpp
    smoke_test.cpp
    test_zoom_calculator.cpp
    test_spring_zoom_controller.cpp
    test_dock_sizing.cpp
    test_surface_geometry.cpp
    test_unlock_recovery_policy.cpp
    test_input_region.cpp
    test_output_order.cpp
    test_background_opacity.cpp
    test_background_effects.cpp
    test_settings_autosave.cpp
    test_application_config.cpp
    test_dock_visibility_geometry.cpp
    test_settings_migration.cpp
    test_dock_entries.cpp
    test_dock_entries_model.cpp
    test_media_artwork.cpp
    test_mpris_backend.cpp
    test_application_launcher.cpp
    test_dock_presentation_model.cpp
    test_folder_stack_model.cpp
    test_downloads_stack_model.cpp
    test_language_setting.cpp
    test_taskiconprovider.cpp
    test_icondiag.cpp
    test_desktop_actions.cpp
    test_dock_context_menu.cpp
    test_trash_state.cpp
    test_about_data.cpp
    test_preview_capture_mode.cpp
    test_release_update_checker.cpp
    test_dock_reservation_controller.cpp
    test_rounded_clip_geometry.cpp
    test_pipewire_clip_tree.cpp
    test_preview_frame_cache.cpp
    test_gpu_selection.cpp
)

# Fedora release packages are built with _GLIBCXX_ASSERTIONS. Keep the unit
# tests sensitive to the same standard-library preconditions.
target_compile_definitions(kdockw_unit_tests PRIVATE
    _GLIBCXX_ASSERTIONS
    KDOCKW_TEST_LOCALE_DIR="${CMAKE_BINARY_DIR}/src/locale"
    KDOCKW_TEST_INSTALL_LOCALE_DIR="${KDE_INSTALL_FULL_LOCALEDIR}"
    KDOCKW_TEST_CATALOG_CONFIG_HOME="${KDOCKW_TEST_CATALOG_CONFIG_HOME}"
    KDOCKW_TEST_CATALOG_CACHE_HOME="${KDOCKW_TEST_CATALOG_CACHE_HOME}"
    KDOCKW_TEST_CATALOG_DATA_HOME="${KDOCKW_TEST_CATALOG_DATA_HOME}"
    KDOCKW_TEST_CATALOG_DATA_DIRS="${KDOCKW_TEST_CATALOG_DATA_DIRS}"
)

target_link_libraries(kdockw_unit_tests PRIVATE
    Catch2::Catch2
    Qt6::Test
    Qt6::Widgets
    kdockw_lib
)

target_include_directories(kdockw_unit_tests PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/tests
)

catch_discover_tests(kdockw_unit_tests
    PROPERTIES
        FIXTURES_REQUIRED application_catalog_cache
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

# Resolve the Panel Inherit popup color from a controlled Plasma theme. The
# fixture has a dark Window background and a light Header background so a
# regression to KColorScheme::Header fails the test.
set(KDOCKW_PLASMA_PANEL_COLOR_TEST_ROOT "${CMAKE_CURRENT_BINARY_DIR}/plasma-panel-color")
file(MAKE_DIRECTORY
    "${KDOCKW_PLASMA_PANEL_COLOR_TEST_ROOT}/config"
    "${KDOCKW_PLASMA_PANEL_COLOR_TEST_ROOT}/data/plasma/desktoptheme/test-panel"
    "${KDOCKW_PLASMA_PANEL_COLOR_TEST_ROOT}/data-dirs"
)
file(WRITE "${KDOCKW_PLASMA_PANEL_COLOR_TEST_ROOT}/config/plasmarc"
    "[Theme]\nname=test-panel\n")
file(WRITE "${KDOCKW_PLASMA_PANEL_COLOR_TEST_ROOT}/data/plasma/desktoptheme/test-panel/colors"
    "[Colors:Window]\nBackgroundNormal=12,34,56\n\n[Colors:Header]\nBackgroundNormal=200,200,200\n")
add_test(NAME kdockw_panel_inherit_theme_color
    COMMAND ${CMAKE_COMMAND} -E env
        "QT_QPA_PLATFORM=offscreen"
        "XDG_CONFIG_HOME=${KDOCKW_PLASMA_PANEL_COLOR_TEST_ROOT}/config"
        "XDG_DATA_HOME=${KDOCKW_PLASMA_PANEL_COLOR_TEST_ROOT}/data"
        "XDG_DATA_DIRS=${KDOCKW_PLASMA_PANEL_COLOR_TEST_ROOT}/data-dirs"
        $<TARGET_FILE:kdockw_unit_tests> --verify-panel-inherit-color "#0c2238"
)
set_tests_properties(kdockw_panel_inherit_theme_color PROPERTIES LABELS "unit;background" TIMEOUT 10)

find_program(DBUS_RUN_SESSION_EXECUTABLE dbus-run-session)
if(DBUS_RUN_SESSION_EXECUTABLE)
    add_test(NAME kdockw_mpris_backend_integration
        COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} -- $<TARGET_FILE:kdockw_unit_tests> "[mpris-integration]"
    )
    set_tests_properties(kdockw_mpris_backend_integration PROPERTIES
        FIXTURES_REQUIRED application_catalog_cache
        TIMEOUT 30
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )
endif()

if(KDOCKW_DIAGNOSTIC_BUILD)
    add_executable(kdockw_diagnostic_environment_tests test_diagnostic_environment.cpp)
    target_link_libraries(kdockw_diagnostic_environment_tests PRIVATE Catch2::Catch2WithMain kdockw_lib Qt6::Core)
    add_test(NAME kdockw_diagnostic_environment_tests COMMAND kdockw_diagnostic_environment_tests)
    set_tests_properties(kdockw_diagnostic_environment_tests PROPERTIES LABELS "diagnostic;launcher" TIMEOUT 10)
endif()
