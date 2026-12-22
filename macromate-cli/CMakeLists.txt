add_executable(macromate-cli
    src/main.cpp
    src/read_device_command.cpp
    src/write_device_command.cpp
    src/led_mode_command.cpp
)
target_include_directories(macromate-cli PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(macromate-cli PRIVATE macromate-lib CLI11::CLI11)
