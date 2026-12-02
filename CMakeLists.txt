cmake_minimum_required(VERSION 3.11)
project(Macromate CXX)

# Force C++23
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Find the pkg-config tool to help locate hidapi
find_package(PkgConfig REQUIRED)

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

# Подключаем CLI11 через CPM
CPMAddPackage(
    NAME CLI11
    GITHUB_REPOSITORY CLIUtils/CLI11
    GIT_TAG v2.7.2
)

# Define your executable
add_executable(macromate)

target_sources(macromate PRIVATE
    src/main.cpp
    src/device_config_serde.cpp
    src/logger.cpp
    cli_commands/src/read_device_command.cpp
    cli_commands/src/write_device_command.cpp
    cli_commands/src/led_mode_command.cpp
    cli_commands/src/interactive_mode_command.cpp
)

target_include_directories(macromate PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/cli_commands/include
)

# Link the libs
target_link_libraries(macromate PRIVATE
    PkgConfig::HIDAPI
    magic_enum::magic_enum
    glaze::glaze
    quill::quill
    ftxui::screen
    ftxui::component
    ftxui::dom
    CLI11::CLI11
)
