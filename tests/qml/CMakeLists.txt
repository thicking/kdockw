# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Krema Contributors
#
# Qt Quick Test component tests for src/qml. The real QML files are loaded
# from the source tree; C++ backends are replaced by mocks (see README.md).
# Run: ctest -R qml --output-on-failure

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS QuickTest)
find_program(KBUILDSYCOCA_EXECUTABLE NAMES kbuildsycoca6 REQUIRED)

add_executable(kdockw_qml_tests
    main.cpp
    ${CMAKE_SOURCE_DIR}/src/utils/springzoomcontroller.cpp
    ${CMAKE_SOURCE_DIR}/src/utils/launcherresizecontroller.cpp
    ${CMAKE_SOURCE_DIR}/src/models/applicationlauncherstate.cpp
    ${CMAKE_SOURCE_DIR}/src/models/applicationcatalog.cpp
    ${CMAKE_SOURCE_DIR}/src/platform/gpuseselection.cpp
    # List the generated KConfigXT header explicitly so AUTOMOC also processes
    # it on CMake/Qt combinations that do not discover generated headers from
    # the generated .cpp include.
    ${CMAKE_BINARY_DIR}/src/kdockw.h
    ${CMAKE_BINARY_DIR}/src/kdockw.cpp
    qmltestmocks.cpp
    qmltestmocks.h
)

target_compile_definitions(kdockw_qml_tests PRIVATE
    KDOCKW_QML_MOCKS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/mocks"
)
if(KDOCKW_DIAGNOSTIC_BUILD)
    target_compile_definitions(kdockw_qml_tests PRIVATE
        KDOCKW_DIAGNOSTIC_LOCALE_DIR="${CMAKE_BINARY_DIR}/src/locale"
    )
endif()

# utils/zoomcalculator.h (header-only) backs the DockView.zoomLayout() mock.
target_include_directories(kdockw_qml_tests PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_BINARY_DIR}/src
)

target_link_libraries(kdockw_qml_tests PRIVATE
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickTest
    KF6::ConfigCore
    KF6::ConfigGui
    KF6::Service
    KF6::KIOGui
    KF6::JobWidgets
    KF6::Notifications
    KF6::I18n
    KF6::I18nQml
)

set(KDOCKW_QML_TEST_FILES
    tst_application_launcher
    tst_application_launcher_integration
    tst_application_launcher_popup_visual
    tst_application_launcher_settings
    tst_application_launcher_popup
    tst_appearance_matrix
    tst_color_swatch_button
    tst_dockitem_zoom
    tst_dockitem_geometry
    tst_dockitem_indicators
    tst_icon_alpha
    tst_badge_color_settings
    tst_icons_page_magnification
    tst_animation_settings
    tst_settings_mini_dock
    tst_panel_style_page
    tst_settings_layout
    tst_reservation_settings
    tst_shadow_settings
    tst_graphics_settings
    tst_rounded_clip
    tst_dock_main
    tst_downloads_stack
    tst_downloads_stack_dock
    tst_downloads_stack_settings
    tst_overflow_stack
    tst_preview_popup
    tst_preview_frame_prefetcher
    tst_preview_border_color
    tst_media_player_widget
    tst_media_player_settings
    tst_preview_size_presets
    tst_tooltip_bounds
)

foreach(test_name IN LISTS KDOCKW_QML_TEST_FILES)
    add_test(NAME qml_${test_name}
        COMMAND kdockw_qml_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/${test_name}.qml
    )
    set_tests_properties(qml_${test_name} PROPERTIES
        LABELS "qml"
        TIMEOUT 120
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=Basic;LANGUAGE=en_US;XDG_CONFIG_HOME=${KDOCKW_TEST_CATALOG_CONFIG_HOME};XDG_CACHE_HOME=${KDOCKW_TEST_CATALOG_CACHE_HOME};XDG_DATA_HOME=${KDOCKW_TEST_CATALOG_DATA_HOME};XDG_DATA_DIRS=${KDOCKW_TEST_CATALOG_DATA_DIRS}"
    )
endforeach()

# The dock main test includes multi-roundtrip media popup hit-testing with
# stationary-pointer dwell on each edge/zoom-style combination. Keep its
# runtime budget separate from the shorter baseline QML tests.
set_tests_properties(qml_tst_dock_main PROPERTIES TIMEOUT 240)

# The production catalog reads the KDE Sycoca database. Keep its cache private
# to this test build and build it before the real-popup visual integration test.
add_test(NAME qml_prepare_application_catalog_cache
    COMMAND ${CMAKE_COMMAND} -E env
        XDG_CONFIG_HOME=${KDOCKW_TEST_CATALOG_CONFIG_HOME}
        XDG_CACHE_HOME=${KDOCKW_TEST_CATALOG_CACHE_HOME}
        XDG_DATA_HOME=${KDOCKW_TEST_CATALOG_DATA_HOME}
        XDG_DATA_DIRS=${KDOCKW_TEST_CATALOG_DATA_DIRS}
        LANGUAGE=en_US
        ${CMAKE_SOURCE_DIR}/tests/prepare_application_catalog_cache.sh
        ${CMAKE_SOURCE_DIR}/tests/fixtures/application-catalog
        ${KBUILDSYCOCA_EXECUTABLE}
)
set_tests_properties(qml_prepare_application_catalog_cache PROPERTIES
    FIXTURES_SETUP application_catalog_cache
    LABELS "qml;setup"
    TIMEOUT 120
)
set_tests_properties(qml_tst_application_launcher_popup_visual PROPERTIES
    FIXTURES_REQUIRED application_catalog_cache
)
set_property(TEST qml_tst_application_launcher_popup_visual APPEND PROPERTY
    ENVIRONMENT "KDOCKW_USE_SYSTEM_THEME_ICONS=1;KDOCKW_TEST_REAL_APPLICATION_CATALOG=1"
)

# Repeat the explicit launcher-control rendering assertion with the KDE
# desktop style used by the live Plasma application and with Qt Fusion. The
# QML suite's default Basic style alone does not exercise either implementation.
foreach(style_variant IN ITEMS kde fusion)
    if(style_variant STREQUAL "kde")
        set(controls_style org.kde.desktop)
    else()
        set(controls_style Fusion)
    endif()
    add_test(NAME qml_launcher_controls_${style_variant}
        COMMAND kdockw_qml_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tst_application_launcher_popup_visual.qml
            ApplicationLauncherPopupVisual::test_explicit_launcher_control_content_is_thematic_and_accessible
    )
    set_tests_properties(qml_launcher_controls_${style_variant} PROPERTIES
        FIXTURES_REQUIRED application_catalog_cache
        LABELS "qml;launcher;style"
        TIMEOUT 120
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=${controls_style};LANGUAGE=en_US;XDG_CONFIG_HOME=${KDOCKW_TEST_CATALOG_CONFIG_HOME};XDG_CACHE_HOME=${KDOCKW_TEST_CATALOG_CACHE_HOME};XDG_DATA_HOME=${KDOCKW_TEST_CATALOG_DATA_HOME};XDG_DATA_DIRS=${KDOCKW_TEST_CATALOG_DATA_DIRS};KDOCKW_USE_SYSTEM_THEME_ICONS=1;KDOCKW_TEST_REAL_APPLICATION_CATALOG=1"
    )
endforeach()

# Isolate the approved close-button state check from unrelated preview tests.
add_test(NAME qml_preview_close_button_states
    COMMAND kdockw_qml_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tst_preview_popup.qml
        PreviewPopup::test_closeButtonUsesApprovedIdleHoverPressedAppearance
)
set_tests_properties(qml_preview_close_button_states PROPERTIES
    LABELS "qml;preview"
    TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=Basic;LANGUAGE=en_US;XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/xdg-config;XDG_CACHE_HOME=${CMAKE_CURRENT_BINARY_DIR}/xdg-cache"
)

# Exercise a real translated string from the diagnostic build-local catalog.
if(KDOCKW_DIAGNOSTIC_BUILD)
    add_test(NAME qml_animation_settings_ru
        COMMAND kdockw_qml_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tst_animation_settings_ru.qml
            AnimationSettingsRussian::test_translationCatalogIsLoaded
    )
    set_tests_properties(qml_animation_settings_ru PROPERTIES
        LABELS "qml;localization"
        TIMEOUT 120
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=Basic;LANG=ru_RU.UTF-8;LC_MESSAGES=ru_RU.UTF-8;LANGUAGE=ru;XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/xdg-config;XDG_CACHE_HOME=${CMAKE_CURRENT_BINARY_DIR}/xdg-cache"
    )

    add_test(NAME qml_settings_layout_ru
        COMMAND kdockw_qml_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tst_settings_layout.qml
            SettingsLayout::test_windowGapLabelIsTranslatedInRussian
    )
    set_tests_properties(qml_settings_layout_ru PROPERTIES
        LABELS "qml;localization"
        TIMEOUT 120
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=Basic;LANG=ru_RU.UTF-8;LC_MESSAGES=ru_RU.UTF-8;LANGUAGE=ru;XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/xdg-config;XDG_CACHE_HOME=${CMAKE_CURRENT_BINARY_DIR}/xdg-cache"
    )
endif()

# Tooltip placement is also checked with fractional/high-DPI surface scales.
foreach(tooltip_dpr IN ITEMS 1.25 1.5 2.0)
    string(REPLACE "." "_" tooltip_dpr_suffix "${tooltip_dpr}")
    add_test(NAME qml_tst_tooltip_bounds_dpr_${tooltip_dpr_suffix}
        COMMAND kdockw_qml_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tst_tooltip_bounds.qml
    )
    set_tests_properties(qml_tst_tooltip_bounds_dpr_${tooltip_dpr_suffix} PROPERTIES
        LABELS "qml;tooltip;dpr"
        TIMEOUT 120
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=Basic;LANGUAGE=en_US;QT_SCALE_FACTOR=${tooltip_dpr};XDG_CONFIG_HOME=${KDOCKW_TEST_CATALOG_CONFIG_HOME};XDG_CACHE_HOME=${KDOCKW_TEST_CATALOG_CACHE_HOME};XDG_DATA_HOME=${KDOCKW_TEST_CATALOG_DATA_HOME};XDG_DATA_DIRS=${KDOCKW_TEST_CATALOG_DATA_DIRS}"
    )
endforeach()

# Run the pixel-alpha scene-graph check at fractional and high-DPI window
# scales as well as the regular 1.0 scale covered by the ordinary QML test.
foreach(icon_dpr IN ITEMS 1.25 1.5 2.0)
    string(REPLACE "." "_" icon_dpr_suffix "${icon_dpr}")
    add_test(NAME qml_tst_icon_alpha_dpr_${icon_dpr_suffix}
        COMMAND kdockw_qml_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tst_icon_alpha.qml
    )
    set_tests_properties(qml_tst_icon_alpha_dpr_${icon_dpr_suffix} PROPERTIES
        LABELS "qml"
        TIMEOUT 120
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=Basic;LANGUAGE=en_US;QT_SCALE_FACTOR=${icon_dpr};XDG_CONFIG_HOME=${KDOCKW_TEST_CATALOG_CONFIG_HOME};XDG_CACHE_HOME=${KDOCKW_TEST_CATALOG_CACHE_HOME};XDG_DATA_HOME=${KDOCKW_TEST_CATALOG_DATA_HOME};XDG_DATA_DIRS=${KDOCKW_TEST_CATALOG_DATA_DIRS}"
    )
endforeach()

# The preview card is positioned inside a Wayland layer surface and its input
# region follows the same logical geometry. Exercise its edge placement and
# thumbnail settings under fractional and high-DPI scale factors as well.
foreach(preview_dpr IN ITEMS 1.0 1.25 1.5 2.0)
    string(REPLACE "." "_" preview_dpr_suffix "${preview_dpr}")
    add_test(NAME qml_tst_preview_popup_dpr_${preview_dpr_suffix}
        COMMAND kdockw_qml_tests -input ${CMAKE_CURRENT_SOURCE_DIR}/tst_preview_popup.qml
    )
    set_tests_properties(qml_tst_preview_popup_dpr_${preview_dpr_suffix} PROPERTIES
        LABELS "qml;preview;dpr"
        TIMEOUT 120
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=Basic;LANGUAGE=en_US;QT_SCALE_FACTOR=${preview_dpr};XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/xdg-config;XDG_CACHE_HOME=${CMAKE_CURRENT_BINARY_DIR}/xdg-cache"
    )
endforeach()
