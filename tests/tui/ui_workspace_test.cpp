#include <gtest/gtest.h>
#include <ftxui/component/component.hpp>
#include <ftxui/screen/screen.hpp>

#include <string>

#include "ui_views.hpp"

using namespace macromate::tui;
using namespace ftxui;

namespace {
std::string draw(const Component& ui, TerminalSize terminal) {
    auto screen = Screen::Create(Dimension::Fixed(terminal.columns), Dimension::Fixed(terminal.rows));
    Render(screen, ui->Render());
    return screen.ToString();
}
void expect_text(std::string_view rendered, std::initializer_list<std::string_view> labels) {
    for (const auto label : labels) EXPECT_NE(rendered.find(label), std::string_view::npos);
}
DeviceInfo device_8842() {
    return {.vendor_id = 0x1189, .product_id = 0x8842, .serial_number = "test", .path = "hid-test"};
}
}

TEST(TuiWorkspace, CommonFrameAndCapabilitiesRenderAtStandardSize) {
    UiController controller([] {});
    LogHistory history;
    ASSERT_TRUE(controller.state.select_device(device_8842()));
    controller.state.file = "/home/user/macropad/config.toml";
    TerminalSize terminal{80, 24};
    auto ui = workspace(controller, history, [&] { return terminal; }, true, [] {});
    expect_text(draw(ui, terminal), {"MacroMate", "Device: 8842 (1189:8842)", "config.toml",
        "Configuration", "LED settings", "Logs", "Read from device", "Write to device",
        "Device capabilities", "Max macro length", "18", "Ready.", "Exit"});
}

TEST(TuiWorkspace, AllLedColorsAndActionsFitAtMinimumSize) {
    UiController controller([] {});
    LogHistory history;
    ASSERT_TRUE(controller.state.select_device(device_8842()));
    ASSERT_TRUE(controller.state.led.select_mode(LedMode::Backlight));
    TerminalSize terminal{44, 21};
    auto ui = workspace(controller, history, [&] { return terminal; }, true, [] {});
    draw(ui, terminal);
    EXPECT_TRUE(ui->OnEvent(Event::F2));
    EXPECT_EQ(controller.state.navigation.page(), Page::Led);
    expect_text(draw(ui, terminal), {"Layer:", "Mode", "Color", "Off", "Backlight",
        "Shock 1", "Shock 2", "Press", "White", "Red", "Orange", "Yellow",
        "Green", "Cyan", "Blue", "Purple", "Program LEDs", "Ready.", "Exit"});

    ASSERT_TRUE(controller.state.select_device(DeviceInfo{
        .vendor_id = 0x1189, .product_id = 0x8890, .path = "hid-8890"}));
    expect_text(draw(ui, terminal), {"Mode", "Color", "White", "Yellow", "Green", "Purple",
        "Shock 2", "Press", "Program LEDs"});
}

TEST(TuiWorkspace, ResizeDoesNotLosePageOrDeviceAndPickerReturns) {
    UiController controller([] {});
    LogHistory history;
    ASSERT_TRUE(controller.state.select_device(device_8842()));
    TerminalSize terminal{100, 30};
    auto ui = workspace(controller, history, [&] { return terminal; }, true, [] {});
    draw(ui, terminal);
    EXPECT_TRUE(ui->OnEvent(Event::F3));
    EXPECT_EQ(controller.state.navigation.page(), Page::Logs);
    controller.choose_file();
    expect_text(draw(ui, terminal), {"Select configuration file", "Path:", "Back"});
    EXPECT_TRUE(ui->OnEvent(Event::Escape));
    EXPECT_EQ(controller.state.navigation.page(), Page::Logs);
    terminal = {30, 12};
    EXPECT_NE(draw(ui, terminal).find("Terminal too small"), std::string::npos);
    terminal = {80, 24};
    expect_text(draw(ui, terminal), {"8842", "Filter:", "Follow:", "Logs"});
    EXPECT_EQ(controller.state.navigation.page(), Page::Logs);
    EXPECT_EQ(controller.state.device->path, "hid-test");
}

TEST(TuiWorkspace, LogViewportShowsMoreThanFifteenRowsInTallTerminal) {
    UiController controller([] {});
    LogHistory history;
    for (int i = 0; i < 30; ++i) {
        history.append("log entry " + std::to_string(i), quill::LogLevel::Info);
    }
    TerminalSize terminal{90, 40};
    auto ui = workspace(controller, history, [&] { return terminal; }, true, [] {});
    draw(ui, terminal);
    EXPECT_TRUE(ui->OnEvent(Event::F3));
    const auto rendered = draw(ui, terminal);
    expect_text(rendered, {"log entry 29", "log entry 15", "log entry 5", "Follow:", "Exit"});
}

TEST(TuiWorkspace, TabSkipsUnavailableActionsAndCanOpenFilePicker) {
    UiController controller([] {});
    LogHistory history;
    TerminalSize terminal{80, 24};
    auto ui = workspace(controller, history, [&] { return terminal; }, true, [] {});
    draw(ui, terminal); // First focus is Select device when no target is selected.
    EXPECT_TRUE(ui->OnEvent(Event::Tab)); // Select file.
    EXPECT_TRUE(ui->OnEvent(Event::Return));
    EXPECT_EQ(controller.state.navigation.page(), Page::File);
    EXPECT_TRUE(ui->OnEvent(Event::Escape));
    EXPECT_EQ(controller.state.navigation.page(), Page::Configuration);
}

TEST(TuiActionButton, DisabledButtonRemainsVisibleAndCannotActivate) {
    bool enabled = false;
    bool called = false;
    auto button = action_button("Read from device", [&] { called = true; }, [&] { return enabled; });
    EXPECT_FALSE(button->Focusable());
    EXPECT_FALSE(button->OnEvent(Event::Return));
    EXPECT_FALSE(called);
    EXPECT_NE(draw(button, {25, 1}).find("Read from device"), std::string::npos);
    enabled = true;
    EXPECT_TRUE(button->Focusable());
    EXPECT_TRUE(button->OnEvent(Event::Return));
    EXPECT_TRUE(called);
}

TEST(TuiWorkspace, LogFiltersMatchVerbosityAndFitCompactLayout) {
    using macromate::logging::Verbosity;
    for (auto verbosity : {Verbosity::Normal, Verbosity::Verbose, Verbosity::Trace}) {
        UiController controller([] {}, verbosity);
        LogHistory history;
        history.append("trace-record", quill::LogLevel::TraceL3);
        history.append("debug-record", quill::LogLevel::Debug);
        history.append("info-record", quill::LogLevel::Info);
        TerminalSize terminal{44, 21};
        auto ui = workspace(controller, history, [&] { return terminal; }, true, [] {});
        draw(ui, terminal);
        EXPECT_TRUE(ui->OnEvent(Event::F3));
        const auto rendered = draw(ui, terminal);
        expect_text(rendered, {"Info+", "Warn+", "Follow:On", "info-record"});
        EXPECT_EQ(rendered.find("[ All ]"), std::string::npos);
        EXPECT_EQ(rendered.find("Debug+") != std::string::npos, verbosity == Verbosity::Verbose);
        EXPECT_EQ(rendered.find("Trace+") != std::string::npos, verbosity == Verbosity::Trace);
        EXPECT_EQ(rendered.find("debug-record"), std::string::npos);
        EXPECT_EQ(rendered.find("trace-record"), std::string::npos);

        if (verbosity != Verbosity::Normal) {
            // The scroll pane gets initial focus. Reverse Tab traverses
            // Follow, Warning+, Info+, then the detailed filter.
            for (int i = 0; i < 4; ++i) EXPECT_TRUE(ui->OnEvent(Event::TabReverse));
            EXPECT_TRUE(ui->OnEvent(Event::Return));
            const auto detailed = draw(ui, terminal);
            expect_text(detailed, {"debug-record", "info-record"});
            EXPECT_EQ(detailed.find("trace-record") != std::string::npos, verbosity == Verbosity::Trace);
        }
    }
}

TEST(TuiWorkspace, ConfirmationFitsAndEnterDefaultsToCancel) {
    UiController controller([] {});
    LogHistory history;
    ASSERT_TRUE(controller.state.select_device(device_8842()));
    controller.state.file = "/home/user/macropad/config.toml";
    TerminalSize terminal{44, 21};
    bool quit = false;
    auto ui = workspace(controller, history, [&] { return terminal; }, true, [&] { quit = true; });
    draw(ui, terminal);
    controller.write();
    expect_text(draw(ui, terminal), {"Write configuration to device?", "hid-test",
        "config.toml", "Cancel", "Write", "Esc: cancel"});
    EXPECT_TRUE(ui->OnEvent(Event::F2));
    EXPECT_EQ(controller.state.navigation.page(), Page::Confirmation);
    EXPECT_TRUE(ui->OnEvent(Event::Return));
    EXPECT_EQ(controller.state.navigation.page(), Page::Configuration);
    EXPECT_FALSE(controller.state.confirmation);
    EXPECT_FALSE(controller.busy());

    controller.state.navigation.select_tab(Page::Led);
    controller.program_led();
    expect_text(draw(ui, terminal), {"Program LEDs?", "Layer: 1", "Cancel", "Program LEDs"});
    terminal = {30, 12};
    expect_text(draw(ui, terminal), {"Terminal too small", "Esc: cancel"});
    EXPECT_TRUE(ui->OnEvent(Event::Escape));
    EXPECT_EQ(controller.state.navigation.page(), Page::Led);
    EXPECT_FALSE(controller.state.confirmation);
    EXPECT_FALSE(quit);
}
