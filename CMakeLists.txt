cmake_minimum_required(VERSION 3.21)
project(MacroMate LANGUAGES CXX)

# Force C++23
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Keep executables separate from the component build directories.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

option(MACROMATE_BUILD_CLI "Build the command-line application" ON)
option(MACROMATE_BUILD_TUI "Build the terminal interface" ON)
option(MACROMATE_BUILD_TESTS "Build regression tests" ON)
set(MACROMATE_COMPILE_DEFINITIONS "" CACHE STRING "Semicolon-separated preprocessor definitions for MacroMate targets")
add_library(macromate-build-options INTERFACE)
target_compile_definitions(macromate-build-options INTERFACE ${MACROMATE_COMPILE_DEFINITIONS})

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

if(MACROMATE_BUILD_TUI)
    # FTXUI via CPM
    CPMAddPackage(
        NAME ftxui
        GITHUB_REPOSITORY ArthurSonzogni/FTXUI
        VERSION 7.0.3
        OPTIONS
            "FTXUI_ENABLE_INSTALL OFF"
    )

endif()

if(MACROMATE_BUILD_CLI OR MACROMATE_BUILD_TUI)
    # CLI11 via CPM
    CPMAddPackage(
        NAME CLI11
        GITHUB_REPOSITORY CLIUtils/CLI11
        GIT_TAG v2.7.2
    )

endif()

if(MACROMATE_BUILD_TESTS)
    # GoogleTest via CPM
    CPMAddPackage(
        NAME googletest
        GITHUB_REPOSITORY google/googletest
        GIT_TAG v1.18.0
        VERSION 1.18.0
        OPTIONS "INSTALL_GTEST OFF" "gtest_force_shared_crt ON"
    )

endif()

add_subdirectory(macromate-logging)
add_subdirectory(macromate-lib)
if(MACROMATE_BUILD_CLI)
    add_subdirectory(macromate-cli)
endif()
if(MACROMATE_BUILD_TUI)
    add_subdirectory(macromate-tui)
endif()
if(MACROMATE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# Collect third-party library licenses into a single notice file
file(MAKE_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
set(THIRD_PARTY_NOTICES_FILE "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/THIRD_PARTY_NOTICES.txt")
file(WRITE "${THIRD_PARTY_NOTICES_FILE}" "THIRD-PARTY SOFTWARE NOTICES AND INFORMATION\n")

set(CPM_PACKAGES
    magic_enum
    glaze
    Quill
)

if(MACROMATE_BUILD_TUI)
    list(APPEND CPM_PACKAGES ftxui)
endif()
if(MACROMATE_BUILD_CLI OR MACROMATE_BUILD_TUI)
    list(APPEND CPM_PACKAGES CLI11)
endif()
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

