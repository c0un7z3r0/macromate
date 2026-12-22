# The internal object target is shared by the standalone TUI and its view
# tests; it does not introduce another distributable library.
add_library(macromate-tui-ui OBJECT
    src/ui_controller.cpp
    src/ui_layout.cpp
    src/views/configuration_view.cpp
    src/views/confirmation_view.cpp
    src/views/device_view.cpp
    src/views/file_view.cpp
    src/views/led_view.cpp
    src/views/log_view.cpp
)
target_include_directories(macromate-tui-ui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(macromate-tui-ui PUBLIC
    macromate-lib
    ftxui::screen
    ftxui::component
    ftxui::dom
)

add_executable(macromate-tui
    src/main.cpp
    src/interactive_interface.cpp
)
target_link_libraries(macromate-tui PRIVATE macromate-tui-ui CLI11::CLI11)
