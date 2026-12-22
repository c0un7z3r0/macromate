cmake_minimum_required(VERSION 3.11)
project(Macromate CXX)

# Force C++23
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Find the pkg-config tool to help locate hidapi
find_package(PkgConfig REQUIRED)
find_package(Threads REQUIRED)

# Include CPM boilerplate here
include(cmake/CPM.cmake)

# Search for the hidapi-hidraw implementation (standard on Linux)
pkg_check_modules(HIDAPI REQUIRED IMPORTED_TARGET hidapi-hidraw)

# Add Magic Enum via CPM
CPMAddPackage(
    NAME magic_enum
    GITHUB_REPOSITORY Neargye/magic_enum
    VERSION 0.9.8
)

# Glaze SerDe via CPM
CPMAddPackage(
    NAME glaze
    GITHUB_REPOSITORY stephenberry/glaze
    GIT_TAG v8.3.0
)

# Quill logger via CPM
CPMAddPackage(
    NAME Quill
    GITHUB_REPOSITORY odygrd/quill
    GIT_TAG v13.0.0
    OPTIONS
        "QUILL_ENABLE_INSTALL OFF"
)

# FTXUI via CPM
CPMAddPackage(
    NAME ftxui
    GITHUB_REPOSITORY ArthurSonzogni/FTXUI
    VERSION 7.0.3
    OPTIONS
        "FTXUI_ENABLE_INSTALL OFF"
)

# CLI11 via CPM
CPMAddPackage(
    NAME CLI11
    GITHUB_REPOSITORY CLIUtils/CLI11
    GIT_TAG v2.7.2
)

# GoogleTest via CPM
CPMAddPackage(
    NAME googletest
    GITHUB_REPOSITORY google/googletest
    GIT_TAG v1.18.0
    VERSION 1.18.0
    OPTIONS "INSTALL_GTEST OFF" "gtest_force_shared_crt ON"
)

# Core library containing all project logic (excluding main.cpp)
add_library(macromate_lib STATIC)

target_sources(macromate_lib PRIVATE
    src/device_config_serde.cpp
    src/logger.cpp
    cli_commands/src/read_device_command.cpp
    cli_commands/src/write_device_command.cpp
    cli_commands/src/led_mode_command.cpp
    cli_commands/src/interactive_mode_command.cpp
)

# PUBLIC ensures both macromate and macromate_tests inherit these headers and dependencies
target_include_directories(macromate_lib PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/cli_commands/include
)

target_link_libraries(macromate_lib PUBLIC
    PkgConfig::HIDAPI
    Threads::Threads
    magic_enum::magic_enum
    glaze::glaze
    quill::quill
    ftxui::screen
    ftxui::component
    ftxui::dom
    CLI11::CLI11
)

# Main executable
add_executable(macromate src/main.cpp)
target_link_libraries(macromate PRIVATE macromate_lib)

# Enable testing and define test executable
enable_testing()

add_executable(macromate_tests
    tests/sample_test.cpp
    tests/critical_regression_test.cpp
    tests/config_serde_regression_test.cpp
    tests/config_workflow_regression_test.cpp
    tests/led_settings_regression_test.cpp
    tests/led_component_regression_test.cpp
    tests/read_command_regression_test.cpp
    tests/protocol_wire_regression_test.cpp
    tests/transport_regression_test.cpp
    tests/device_model_regression_test.cpp
)

target_link_libraries(macromate_tests PRIVATE
    macromate_lib
    GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(macromate_tests)

# Collect third-party library licenses into a single notice file
set(THIRD_PARTY_NOTICES_FILE "${CMAKE_BINARY_DIR}/THIRD_PARTY_NOTICES.txt")
file(WRITE "${THIRD_PARTY_NOTICES_FILE}" "THIRD-PARTY SOFTWARE NOTICES AND INFORMATION\n")

set(CPM_PACKAGES
    magic_enum
    glaze
    Quill
    ftxui
    CLI11
)

foreach(pkg IN LISTS CPM_PACKAGES)
    # CPM stores the package source path in <name>_SOURCE_DIR (sometimes uppercase)
    string(TOUPPER "${pkg}" pkg_upper)
    if(DEFINED ${pkg}_SOURCE_DIR)
        set(pkg_src_dir "${${pkg}_SOURCE_DIR}")
    elseif(DEFINED ${pkg_upper}_SOURCE_DIR)
        set(pkg_src_dir "${${pkg_upper}_SOURCE_DIR}")
    else()
        message(WARNING "Source dir for ${pkg} not found")
        continue()
    endif()

    # Locate the license file (accounting for .txt / .md extensions)
    file(GLOB license_files
        "${pkg_src_dir}/LICENSE*"
        "${pkg_src_dir}/COPYING*"
    )

    if(license_files)
        list(GET license_files 0 license_path)
        file(READ "${license_path}" license_content)
        file(APPEND "${THIRD_PARTY_NOTICES_FILE}"
            "\n================================================================================\n"
            "Package: ${pkg}\n"
            "================================================================================\n\n"
            "${license_content}\n"
        )
    else()
        message(WARNING "License file not found for ${pkg} in ${pkg_src_dir}")
    endif()
endforeach()

# Copy the notice file next to the executable after build
add_custom_command(TARGET macromate POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${THIRD_PARTY_NOTICES_FILE}"
        "$<TARGET_FILE_DIR:macromate>/THIRD_PARTY_NOTICES.txt"
    COMMENT "Copying THIRD_PARTY_NOTICES.txt to output directory"
)

#include(GNUInstallDirs)

# Install the main executable
#install(TARGETS macromate
#    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
#)

# Install project documentation and licenses
#install(FILES
#    "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
#    "${THIRD_PARTY_NOTICES_FILE}"
#    DESTINATION ${CMAKE_INSTALL_DOCDIR}
#)
