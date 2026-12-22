add_executable(macromate-tui
    src/main.cpp
    src/interactive_interface.cpp
)
target_include_directories(macromate-tui PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(macromate-tui PRIVATE
    macromate-lib
    CLI11::CLI11
    ftxui::screen
    ftxui::component
    ftxui::dom
)
