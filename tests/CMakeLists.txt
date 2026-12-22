include(GoogleTest)

add_executable(macromate_lib_tests
    lib/sample_test.cpp
    lib/critical_regression_test.cpp
    lib/config_serde_regression_test.cpp
    lib/config_workflow_regression_test.cpp
    lib/atomic_create_regression_test.cpp
    lib/udev_rules_test.cpp
    lib/protocol_wire_regression_test.cpp
    lib/transport_regression_test.cpp
    lib/device_model_regression_test.cpp
)
target_link_libraries(macromate_lib_tests PRIVATE macromate-lib GTest::gtest_main)
target_compile_definitions(macromate_lib_tests PRIVATE
    MACROMATE_UDEV_RULES_FILE="${PROJECT_SOURCE_DIR}/udev/70-macromate.rules")
gtest_discover_tests(macromate_lib_tests)

add_executable(macromate_logging_tests
    logging/log_options_test.cpp
    logging/logger_session_test.cpp
)
target_link_libraries(macromate_logging_tests PRIVATE macromate-logging GTest::gtest_main)
gtest_discover_tests(macromate_logging_tests)

if(MACROMATE_BUILD_CLI)
    add_executable(macromate_cli_tests
        cli/read_command_regression_test.cpp
        cli/cli_values_test.cpp
        cli/cli_options_test.cpp
        ../macromate-cli/src/read_device_command.cpp
    )
    target_include_directories(macromate_cli_tests PRIVATE ../macromate-cli/include)
    target_link_libraries(macromate_cli_tests PRIVATE macromate-lib CLI11::CLI11 GTest::gtest_main)
    gtest_discover_tests(macromate_cli_tests)
endif()

if(MACROMATE_BUILD_TUI)
    add_executable(macromate_tui_tests
        tui/led_settings_regression_test.cpp
        tui/led_component_regression_test.cpp
        tui/background_operation_test.cpp
        tui/log_history_test.cpp
        tui/tui_options_test.cpp
        tui/ui_state_test.cpp
        tui/ui_workspace_test.cpp
    )
    target_include_directories(macromate_tui_tests PRIVATE ../macromate-tui/include)
    target_link_libraries(macromate_tui_tests PRIVATE
        macromate-tui-ui CLI11::CLI11 GTest::gtest_main)
    gtest_discover_tests(macromate_tui_tests)
endif()

# --version must succeed without initializing HID, logging or the terminal.
foreach(app IN ITEMS macromate-cli macromate-tui)
    if(TARGET ${app})
        add_test(NAME ${app}.version COMMAND "${CMAKE_COMMAND}"
            "-DPROGRAM=$<TARGET_FILE:${app}>"
            "-DEXPECTED_VERSION=${PROJECT_VERSION}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/version_check.cmake")
    endif()
endforeach()

# Use a private DESTDIR to validate installation without administrator privileges.
add_test(NAME MacroMate.InstallLayout COMMAND "${CMAKE_COMMAND}"
    "-DBUILD_DIR=${CMAKE_BINARY_DIR}"
    "-DSTAGE_DIR=${CMAKE_CURRENT_BINARY_DIR}/install-test"
    "-DBINDIR=${CMAKE_INSTALL_BINDIR}"
    "-DDATADIR=${CMAKE_INSTALL_DATADIR}"
    "-DDOCDIR=${CMAKE_INSTALL_DOCDIR}"
    "-DCLI=${MACROMATE_BUILD_CLI}"
    "-DTUI=${MACROMATE_BUILD_TUI}"
    "-DDOCS=${MACROMATE_BUILD_DOCS}"
    "-DNATIVE_RULES=${MACROMATE_INSTALL_NATIVE_RULES}"
    "-DCONFIG=$<CONFIG>"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/install_check.cmake")
