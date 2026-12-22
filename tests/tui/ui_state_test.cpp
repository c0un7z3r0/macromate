#include <gtest/gtest.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include "file_browser.hpp"
#include "log_view_state.hpp"
#include "ui_state.hpp"
#include "ui_controller.hpp"

using namespace macromate::tui;

TEST(TuiLayout, CompactAndFullscreenUseAvailableSpace) {
    const auto compact = layout_for({44, 21}, false, Page::Led);
    EXPECT_FALSE(compact.too_small);
    EXPECT_TRUE(compact.compact);
    EXPECT_EQ(compact.body_width(), 42);
    EXPECT_EQ(compact.body_height(), 11);
    EXPECT_TRUE(layout_for({43, 21}, true, Page::Led).too_small);
    EXPECT_TRUE(layout_for({80, 20}, true, Page::Configuration).too_small);
    const auto wide = layout_for({140, 50}, true, Page::Configuration);
    EXPECT_TRUE(wide.roomy);
    EXPECT_EQ(wide.width, 140);
    EXPECT_EQ(wide.height, 50);
    const auto normal = layout_for({140, 50}, false, Page::Configuration);
    EXPECT_EQ(normal.width, 112);
    EXPECT_EQ(normal.height, 24);
    EXPECT_EQ(layout_for({140, 50}, false, Page::Logs).height, 50);
    EXPECT_EQ(layout_for({80, 42}, false, Page::File).body_height(), 32);
}

TEST(TuiLayout, LongPathRetainsFilenameAndUtf8Boundaries) {
    const auto path = fit_path("/home/user/very/long/configuration/config.toml", 20);
    EXPECT_TRUE(path.starts_with("..."));
    EXPECT_TRUE(path.ends_with("config.toml"));
    EXPECT_TRUE(path.size() <= 20);
    EXPECT_EQ(fit_path("abc", 3), "abc");
    EXPECT_EQ(fit_end("ab\nc", 5), "ab c");
    EXPECT_EQ(fit_end("aéz", 3), "...");
    EXPECT_EQ(fit_path("abcé", 4), "...");
    EXPECT_EQ(fit_path("abc", 0), "");
}

TEST(TuiNavigation, PickerReturnsToPreviouslySelectedTab) {
    Navigation nav;
    nav.select_tab(Page::Led);
    nav.open_picker(Page::Devices);
    EXPECT_EQ(nav.page(), Page::Devices);
    EXPECT_EQ(nav.workspace, Page::Led);
    nav.open_picker(Page::File); // Nested pickers cannot replace the return target.
    EXPECT_EQ(nav.page(), Page::Devices);
    nav.close_picker();
    EXPECT_EQ(nav.page(), Page::Led);
    nav.select_tab(Page::Logs);
    nav.open_picker(Page::File);
    nav.close_picker();
    EXPECT_EQ(nav.page(), Page::Logs);
}

TEST(TuiState, DeviceCapabilitiesAndExactIdentityDriveControls) {
    UiState state;
    EXPECT_FALSE(state.can_read());
    EXPECT_FALSE(state.can_program_led());
    EXPECT_FALSE(state.led.mode_enabled(LedMode::Backlight));
    state.file = "/tmp/config.toml";
    DeviceInfo first{.vendor_id = 0x1189, .product_id = 0x8842, .serial_number = "first",
                     .path = "hid-first", .interface_number = 2};
    ASSERT_TRUE(state.select_device(first));
    EXPECT_TRUE(state.can_read());
    EXPECT_TRUE(state.can_write());
    EXPECT_TRUE(state.can_program_led());
    EXPECT_EQ(state.device->path, "hid-first");
    EXPECT_EQ(state.device->serial_number, "first");
    EXPECT_TRUE(state.led.select_mode(LedMode::Backlight));
    EXPECT_TRUE(state.led.select_color(LedColor::Purple));

    DeviceInfo second{.vendor_id = 0x1189, .product_id = 0x8890, .serial_number = "second",
                      .path = "hid-second", .interface_number = 1};
    ASSERT_TRUE(state.select_device(second));
    EXPECT_FALSE(state.can_read());
    EXPECT_TRUE(state.can_write());
    EXPECT_EQ(state.device->path, "hid-second");
    EXPECT_FALSE(state.led.color_enabled(LedColor::Purple));
    EXPECT_FALSE(state.led.mode_enabled(LedMode::Press));
    EXPECT_EQ(state.led.color(), LedColor::Purple);
    EXPECT_FALSE(state.select_device(DeviceInfo{.vendor_id = 1, .product_id = 2}));
    EXPECT_EQ(state.device->path, "hid-second");
}

TEST(TuiFileBrowser, DisplayLabelsNeverDetermineRealFileType) {
    namespace fs = std::filesystem;
    struct TempDirectory {
        fs::path path = fs::temp_directory_path() /
            ("macromate-tui-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        TempDirectory() { fs::create_directory(path); }
        ~TempDirectory() { std::error_code ec; fs::remove_all(path, ec); }
    } temp;

    fs::create_directory(temp.path / "folder");
    std::ofstream(temp.path / "[file]") << "test";
    std::ofstream(temp.path / ".. [Up]") << "test";
    FileBrowser browser(temp.path);
    EXPECT_EQ(browser.entries.size(), 4u);
    EXPECT_TRUE(browser.entries.front().parent);
    for (std::size_t i = 0; i < browser.entries.size(); ++i) {
        const auto& entry = browser.entries[i];
        if (!entry.directory && entry.path.filename() == "[file]") {
            browser.index = static_cast<int>(i);
            break;
        }
    }
    const auto file = browser.activate();
    ASSERT_TRUE(file);
    EXPECT_EQ(*file, temp.path / "[file]");
    EXPECT_FALSE(browser.new_path(""));
    EXPECT_EQ(*browser.new_path("new.toml"), temp.path / "new.toml");
    // Selecting the folder must update the directory without returning a file.
    for (std::size_t i = 0; i < browser.entries.size(); ++i) {
        if (browser.entries[i].path.filename() == "folder") browser.index = static_cast<int>(i);
    }
    EXPECT_FALSE(browser.activate());
    EXPECT_EQ(browser.directory, temp.path / "folder");
}

TEST(TuiLogState, FilterAndFollowBehaveIndependently) {
    LogHistory history;
    LogViewState model;
    history.append("debug", quill::LogLevel::Debug);
    history.append("info", quill::LogLevel::Info);
    history.append("warning", quill::LogLevel::Warning);
    model.refresh(history);
    EXPECT_EQ(model.entries().size(), 2u);
    EXPECT_EQ(model.cursor(), 1);
    EXPECT_TRUE(model.following());
    EXPECT_TRUE(model.set_filter(LogFilter::Debug));
    model.refresh(history);
    EXPECT_EQ(model.entries().size(), 3u);
    model.toggle_follow();
    history.append("new", quill::LogLevel::Info);
    model.refresh(history);
    EXPECT_EQ(model.cursor(), 2);
    EXPECT_FALSE(model.following());
    model.end();
    EXPECT_TRUE(model.following());
    EXPECT_EQ(model.cursor(), 3);
    EXPECT_TRUE(model.set_filter(LogFilter::Warning));
    model.refresh(history);
    ASSERT_EQ(model.entries().size(), 1u);
    EXPECT_EQ(model.entries()[0].text, "warning");
}

TEST(TuiLogState, PausedCursorFollowsSequenceWhenHistoryEvicts) {
    LogHistory history;
    LogViewState model;
    for (std::size_t i = 0; i < LogHistory::capacity; ++i) {
        history.append(std::to_string(i), quill::LogLevel::Info);
    }
    model.refresh(history);
    model.move(-10);
    const auto selected = model.entries()[model.cursor()].sequence;
    EXPECT_FALSE(model.following());
    history.append("new", quill::LogLevel::Info);
    model.refresh(history);
    EXPECT_EQ(history.revision(), LogHistory::capacity + 1);
    EXPECT_EQ(model.entries()[model.cursor()].sequence, selected);
    model.home();
    const auto oldest = model.entries().front().sequence;
    history.append("newer", quill::LogLevel::Info);
    model.refresh(history);
    EXPECT_EQ(model.cursor(), 0);
    EXPECT_EQ(model.entries()[0].sequence, oldest + 1);
}

TEST(TuiController, UnavailableOperationsDoNotStartWorker) {
    UiController controller([] {});
    controller.read();
    controller.write();
    controller.program_led();
    EXPECT_FALSE(controller.busy());
    ASSERT_TRUE(controller.state.select_device(DeviceInfo{
        .vendor_id = 0x1189, .product_id = 0x8890, .path = "hid-8890"}));
    controller.state.file = "/tmp/config.toml";
    controller.read(); // 8890 has no configuration read operation.
    EXPECT_FALSE(controller.busy());
}

TEST(TuiController, PickingAndCancellingPreserveExactSelectionAndReturnTab) {
    UiController controller([] {});
    auto& state = controller.state;
    state.navigation.select_tab(Page::Logs);
    controller.choose_file();
    EXPECT_EQ(state.navigation.page(), Page::File);
    controller.select_file("/tmp/config.toml");
    EXPECT_EQ(state.navigation.page(), Page::Logs);
    EXPECT_EQ(state.file, "/tmp/config.toml");
    controller.choose_file();
    controller.cancel_picker();
    EXPECT_EQ(state.navigation.page(), Page::Logs);
    EXPECT_EQ(state.file, "/tmp/config.toml");

    state.navigation.select_tab(Page::Led);
    state.navigation.open_picker(Page::Devices);
    state.devices = {
        DeviceInfo{.vendor_id = 0x1189, .product_id = 0x8842, .path = "hid-a"},
        DeviceInfo{.vendor_id = 0x1189, .product_id = 0x8842, .path = "hid-b"},
    };
    state.device_index = 1;
    controller.select_device();
    EXPECT_EQ(state.navigation.page(), Page::Led);
    ASSERT_TRUE(state.device);
    EXPECT_EQ(state.device->path, "hid-b");
    EXPECT_FALSE(controller.busy());
}

TEST(TuiLogState, DetailedFilterMatchesLoggingSession) {
    using macromate::logging::Verbosity;
    EXPECT_FALSE(detailed_log_filter(Verbosity::Normal));
    const auto debug = detailed_log_filter(Verbosity::Verbose);
    ASSERT_TRUE(debug);
    EXPECT_EQ(*debug, LogFilter::Debug);
    EXPECT_EQ(log_filter_label(*debug), "Debug+");
    const auto trace = detailed_log_filter(Verbosity::Trace);
    ASSERT_TRUE(trace);
    EXPECT_EQ(*trace, LogFilter::Trace);
    EXPECT_EQ(log_filter_label(*trace), "Trace+");
    EXPECT_FALSE(matches_log(*debug, quill::LogLevel::TraceL1));
    EXPECT_TRUE(matches_log(*debug, quill::LogLevel::Debug));
    EXPECT_TRUE(matches_log(*trace, quill::LogLevel::TraceL3));
    EXPECT_TRUE(matches_log(*trace, quill::LogLevel::TraceL2));
    EXPECT_TRUE(matches_log(*trace, quill::LogLevel::TraceL1));
}

TEST(TuiLogState, TraceAndDebugFiltersHaveDistinctThresholds) {
    LogHistory history;
    history.append("trace", quill::LogLevel::TraceL3);
    history.append("debug", quill::LogLevel::Debug);
    history.append("info", quill::LogLevel::Info);
    history.append("notice", quill::LogLevel::Notice);
    history.append("warning", quill::LogLevel::Warning);
    LogViewState model;
    model.refresh(history);
    EXPECT_EQ(model.entries().size(), 3u);
    EXPECT_TRUE(model.set_filter(LogFilter::Debug));
    model.refresh(history);
    ASSERT_EQ(model.entries().size(), 4u);
    EXPECT_EQ(model.entries().front().text, "debug");
    EXPECT_TRUE(model.set_filter(LogFilter::Trace));
    model.refresh(history);
    ASSERT_EQ(model.entries().size(), 5u);
    EXPECT_EQ(model.entries().front().text, "trace");
    EXPECT_TRUE(model.set_filter(LogFilter::Warning));
    model.refresh(history);
    ASSERT_EQ(model.entries().size(), 1u);
    EXPECT_EQ(model.entries().front().text, "warning");
}
