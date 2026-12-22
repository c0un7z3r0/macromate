add_library(macromate-lib STATIC src/device_config_serde.cpp)
target_include_directories(macromate-lib PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(macromate-lib PUBLIC
    macromate-logging
    macromate-build-options
    PkgConfig::HIDAPI
    Threads::Threads
    magic_enum::magic_enum
    glaze::glaze
)
