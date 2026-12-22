#include <cstdint>
#include <algorithm>
#include <filesystem>
#include <format>
#include <map>
#include <memory>
#include <mutex>
#include <vector>
#include <ftxui/component/component.hpp>
#include <ftxui/component/component_options.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/dom/elements.hpp>
#include <string>
#include <optional>

#include "interactive_mode_command.hpp"

#include "device_structs.hpp"
#include "device_registry.hpp"
#include "logger.hpp"
#include "devices.hpp"
#include "background_operation.hpp"
#include "led_settings.hpp"
#include "led_settings_component.hpp"

/// Filter log entries by severity.
static bool should_show_log(quill::LogLevel level, int filter_index) {
    if (filter_index == 1) {
        return level >= quill::LogLevel::Info;
    }
    if (filter_index == 2) {
        return level >= quill::LogLevel::Warning;
    }
    return true;
}

namespace fs = std::filesystem;

/// Build the file-picker list for the current directory.
static std::vector<std::string> get_directory_contents(const fs::path& current_path) {
    std::vector<std::string> entries;

    if (current_path.has_parent_path() && current_path != current_path.root_path()) {
        entries.push_back(".. [Up]");
    }

    try {
        for (const auto& entry : fs::directory_iterator(current_path)) {
            std::string name = entry.path().filename().string();
            if (entry.is_directory()) {
                entries.push_back("[" + name + "]");
            } else {
                entries.push_back(name);
            }
        }
    } catch (const std::exception& e) {
        entries.push_back("Access error: " + std::string(e.what()));
    }

    std::sort(entries.begin(), entries.end());
    return entries;
}

/// Run the terminal interface on the main thread. HID operations use one background job.
static int interactive_interface(bool fullscreen = false) {
    using namespace ftxui;

    auto screen = fullscreen ? ScreenInteractive::Fullscreen() : ScreenInteractive::TerminalOutput();

    int active_tab = 0;

    std::string status_message = "Select an action...";

    int device_selected = 0;

    // Keep the exact selection, including its HID path, across operations.
    std::optional<DeviceInfo> selected_device;
    const DeviceDescriptor* selected_descriptor = nullptr;

    std::vector<DeviceInfo> device_infos;
    std::vector<std::string> device_names;

    std::string selected_file_path = "";

    LedSettings led_settings;
    std::vector<std::string> led_layer_choices;
    for (size_t i = 1; i <= max_supported_layers(); ++i) {
        led_layer_choices.push_back(std::to_string(i));
    }
    int led_layer_index = 0;
    int led_column_focus = 0;
    auto led_layer_selector = Toggle(&led_layer_choices, &led_layer_index);

    struct UiJobResult {
        OperationResult operation;
        std::optional<std::map<DeviceInfo, std::string>> devices;
    };

    // Declared after screen: the worker is joined before the screen is destroyed.
    BackgroundOperation<UiJobResult> job;
    auto start_job = [&](auto work) {
        try {
            job.start(std::move(work), [&screen] { screen.PostEvent(Event::Custom); });
        } catch (const std::exception& e) {
            status_message = std::string("Failed to start operation: ") + e.what();
            LOG_E("{}", status_message);
        }
    };
    auto visible_status = [&] {
        if (!job.running()) return status_message;
        const auto progress = job.progress();
        return progress.stage + (progress.total
            ? " " + std::to_string(progress.completed) + "/" + std::to_string(progress.total)
            : "");
    };

    auto btn_choose_dev = Button("Select device", [&] {
        status_message = "Device selection requested.";
        LOG_D("Device selection requested.");
        start_job([](const ProgressCallback& progress) {
            report_progress(progress, "Finding devices");
            std::map<DeviceInfo, std::string> devices;
            auto result = run_device_operation("Device enumeration failed", "Device search complete.", [&] {
                devices = DeviceFactory::enumerate_devices();
            });
            if (result.ok && devices.empty()) result.message = "No supported devices found.";
            return UiJobResult{result, result.ok ? std::optional{std::move(devices)} : std::nullopt};
        });
    });
    auto btn_file = Button("Select config file", [&] {
        active_tab = 2;
        status_message = "Configuration file selection requested.";
        LOG_D("Configuration file selection requested.");
    });
    auto btn_read = Button("Read config", [&] {
        LOG_D("Configuration read requested.");
        if (selected_descriptor && !selected_descriptor->capabilities.read_config) {
            status_message = "Configuration reading is not supported by this device.";
            LOG_W("Configuration reading is not supported by this device.");
            return;
        }
        if (selected_device && !selected_file_path.empty()) {
            start_job([device = *selected_device, file = selected_file_path](const ProgressCallback& progress) {
                return UiJobResult{read_device_config_result(device.vendor_id, device.product_id,
                    file, device.path, device.serial_number, progress), std::nullopt};
            });
        } else {
            if (!selected_device) {
                LOG_W("No device selected.");
                status_message = "Select a device first.";
            } else {
                LOG_W("No configuration file selected.");
                status_message = "Select a configuration file first.";
            }
        }
    });
    auto btn_write = Button("Write config", [&] {
        LOG_D("Configuration write requested.");
        if (selected_descriptor && !selected_descriptor->capabilities.write_config) {
            status_message = "Configuration writing is not supported by this device.";
            LOG_W("Configuration writing is not supported by this device.");
            return;
        }
        if (selected_device && !selected_file_path.empty()) {
            start_job([device = *selected_device, file = selected_file_path](const ProgressCallback& progress) {
                return UiJobResult{write_device_config_result(device.vendor_id, device.product_id,
                    file, device.path, device.serial_number, progress), std::nullopt};
            });
        } else {
            if (!selected_device) {
                LOG_W("No device selected.");
                status_message = "Select a device first.";
            } else {
                LOG_W("No configuration file selected.");
                status_message = "Select a configuration file first.";
            }
        }
    });
    auto btn_led_settings = Button("LED settings", [&] {
        if (!selected_device) {
            status_message = "Select a device first.";
            return;
        }
        if (!selected_descriptor || !selected_descriptor->capabilities.led) {
            status_message = "LED programming is not supported by this device.";
            return;
        }
        led_column_focus = 0;
        active_tab = 3;
        status_message = "Select LED settings.";
        led_layer_selector->TakeFocus();
    });
    auto btn_logs = Button("Logs", [&] {
        active_tab = 4;
        status_message = "Log viewer opened.";
        LOG_D("Log viewer opened.");
    });
    auto btn_exit = Button("Exit", [&] {
        LOG_D("Exit requested.");
        screen.ExitLoopClosure()();
    });

    auto menu_container_device_file = Container::Horizontal({
        btn_choose_dev,
        btn_file,
    });

    auto menu_container_read_write = Container::Horizontal({
        btn_read,
        btn_write,
    });

    auto menu_container = Container::Vertical({
        menu_container_device_file,
        menu_container_read_write,
        btn_led_settings,
        btn_logs,
        btn_exit,
    });

    auto menu_renderer = Renderer(menu_container, [&] {
        return vbox({
            text("MAIN MENU") | bold | color(Color::Blue) | center,
            separator(),
            vbox({
                hbox({
                    btn_choose_dev->Render() | flex,
                    btn_file->Render() | flex,
                }),
                hbox({
                    btn_read->Render() | flex,
                    btn_write->Render() | flex,
                }),
                btn_led_settings->Render(),
                btn_logs->Render(),
                btn_exit->Render(),
            }) | center,
            filler(),
            separator(),
            paragraph(visible_status()) | color(Color::Green) | center,
        }) | border;
    });

    MenuOption devices_option;
    devices_option.on_enter = [&] {
        active_tab = 0;
        status_message = "Select an action...";
        if (device_selected < 0 || static_cast<size_t>(device_selected) >= device_infos.size()) {
            status_message = "No HID interface selected.";
            return;
        }
        const auto& candidate = device_infos[device_selected];
        const auto* descriptor = find_device_descriptor(candidate.vendor_id, candidate.product_id);
        if (!descriptor) {
            status_message = "Unknown device model.";
            return;
        }
        selected_device = candidate;
        selected_descriptor = descriptor;
        const auto& caps = descriptor->capabilities;
        led_settings.set_capabilities(caps);
        led_layer_choices.clear();
        for (size_t i = 1; i <= caps.max_layers; ++i) {
            led_layer_choices.push_back(std::to_string(i));
        }
        led_layer_index = led_settings.clamp_layer_index(led_layer_index);

        status_message = "Selected device " + std::string(descriptor->name) + ".";
        if (!caps.read_config) {
            status_message += " Configuration reading is not supported.";
        }
        LOG_D("Selected device {}.", device_names[device_selected].c_str());
    };

    auto devices_menu = Menu(&device_names, &device_selected, devices_option);
    auto btn_back_devices = Button("Back", [&]() {
        active_tab = 0;
        status_message = "Select an action...";
        LOG_D("Returned to main menu.");
    });

    auto devices_container = Container::Vertical({
        devices_menu,
        btn_back_devices,
    });

    auto devices_renderer = Renderer(devices_container, [&] {
        return vbox({
            text("DEVICES") | bold | color(Color::Blue) | center,
            separator(),

            devices_menu->Render(),
            filler(),
            btn_back_devices->Render() | center,
            separator(),
            paragraph(visible_status()) | color(Color::Green) | center,
        }) | border;
    });

    fs::path current_path = fs::current_path();
    std::vector<std::string> dir_contents_menu_entries = get_directory_contents(current_path);
    int file_selected = 0;
    std::string new_file_name = "";

    MenuOption file_select_option;

    file_select_option.on_enter = [&] {
        if (dir_contents_menu_entries.empty() || file_selected < 0 || static_cast<size_t>(file_selected) >= dir_contents_menu_entries.size()) return;

        std::string chosen = dir_contents_menu_entries[file_selected];

        if (chosen == ".. [Up]") {
            current_path = current_path.parent_path();
            file_selected = 0;
        } else if (chosen.front() == '[' && chosen.back() == ']') {

            std::string dir_name = chosen.substr(1, chosen.size() - 2);
            current_path /= dir_name;
            file_selected = 0;
        } else {

            selected_file_path = (current_path / chosen).string();
            active_tab = 0;
            status_message = std::format("Selected file \"{}\".", chosen);
            LOG_D("{}", status_message);
            return;
        }

        dir_contents_menu_entries = get_directory_contents(current_path);
    };
    auto file_select_menu = Menu(&dir_contents_menu_entries, &file_selected, file_select_option);

    auto select_new_file = [&] {
        if (!new_file_name.empty()) {
            selected_file_path = (current_path / new_file_name).string();
            active_tab = 0;
            status_message = "Selected file: " + selected_file_path;
            LOG_D("{}", status_message);
        }
    };
    InputOption input_option;
    input_option.on_enter = select_new_file;
    auto file_input = Input(&new_file_name, "Enter new file name...", input_option);

    auto create_button = Button("Select", select_new_file);

    auto input_container = Container::Horizontal({file_input, create_button});

    auto file_select_and_create_container = Container::Vertical({file_select_menu, input_container});

    auto btn_back_file_select = Button("Back", [&] {
        active_tab = 0;
        status_message = "Select an action...";
        LOG_D("Returned to main menu.");
    });

    auto file_select_main_container = Container::Vertical({
        file_select_and_create_container,
        btn_back_file_select,
    });

    auto file_select_renderer = Renderer(file_select_main_container, [&] {
        return vbox({
            text(" SELECT CONFIGURATION FILE ") | bold | color(Color::Blue),
            text(" Current path: " + current_path.string()) | dim,
            separator(),

            text(" Existing files and directories:") | bold,
            file_select_menu->Render() | frame | vscroll_indicator | size(HEIGHT, LESS_THAN, 12),
            separator(),

            text(" Or enter a new file name in this directory:") | bold,
            hbox({
                text(" File name: "),
                file_input->Render() | border | flex,
                filler(),
                create_button->Render()
            }),
            filler(),
            btn_back_file_select->Render() | center,
            separator(),
            
            text(" Tab / arrow keys to navigate, Enter to confirm.") | color(Color::Green)
        }) | border;
    });

    // LED settings. Each radio entry has a dynamic focusability predicate.
    Components mode_entries, left_color_entries, right_color_entries;
    for (const auto option : led_mode_options) {
        mode_entries.push_back(std::make_shared<LedRadioEntry>(
            std::string(option.label),
            [&, option] { return led_settings.mode_enabled(option.value); },
            [&, option] { return led_settings.mode() == option.value; },
            [&, option] {
                if (led_settings.select_mode(option.value)) {
                    LOG_D("LED mode selected: {}", option.label);
                }
            }));
    }
    for (size_t index = 0; index < led_color_options.size(); ++index) {
        const auto option = led_color_options[index];
        auto entry = std::make_shared<LedRadioEntry>(
            std::string(option.label),
            [&, option] { return led_settings.color_enabled(option.value); },
            [&, option] { return led_settings.color() == option.value; },
            [&, option] {
                if (led_settings.select_color(option.value)) {
                    LOG_D("LED color selected: {}", option.label);
                }
            });
        // Both columns use the same LedSettings::color() selection.
        (index < 4 ? left_color_entries : right_color_entries).push_back(std::move(entry));
    }

    int mode_focus = 0;
    int left_color_focus = 0;
    int right_color_focus = 0;
    auto mode_column = Container::Vertical(mode_entries, &mode_focus);
    auto left_color_column = Container::Vertical(left_color_entries, &left_color_focus);
    auto right_color_column = Container::Vertical(right_color_entries, &right_color_focus);
    auto led_columns = Container::Horizontal({mode_column, left_color_column, right_color_column}, &led_column_focus);

    auto btn_program_led = Button("Program LEDs", [&] {
        if (!selected_device || !selected_descriptor || !selected_descriptor->capabilities.led) {
            status_message = "Select a device supporting LED programming.";
            LOG_W("{}", status_message);
            return;
        }
        try {
            const auto layer = led_settings.layer_for_index(led_layer_index);
            const auto mode = led_settings.mode();
            const auto color = led_settings.color_for_programming();
            if (!led_settings.mode_enabled(mode)) {
                throw std::runtime_error("Selected LED mode is not supported.");
            }
            // The color is irrelevant to Off and colorless devices. The
            // protocol still receives its existing normal mode/color encoding.
            start_job([device = *selected_device, layer, mode, color](const ProgressCallback& progress) {
                return UiJobResult{program_led_result(device.vendor_id, device.product_id,
                    layer, mode, color, device.path, device.serial_number, progress), std::nullopt};
            });
        } catch (const std::exception& e) {
            status_message = e.what();
            LOG_E("{}", status_message);
        }
    });
    auto btn_back_settings = Button("Back", [&] {
        active_tab = 0;
        status_message = "Select an action.";
    });

    auto led_buttons = Container::Horizontal({btn_program_led, btn_back_settings});
    auto settings_container = Container::Vertical({
        led_layer_selector,
        led_columns,
        led_buttons,
    });

    Components led_focus_order{led_layer_selector};
    for (const auto* entries : {&mode_entries, &left_color_entries, &right_color_entries}) {
        led_focus_order.insert(led_focus_order.end(), entries->begin(), entries->end());
    }
    led_focus_order.push_back(btn_program_led);
    led_focus_order.push_back(btn_back_settings);
    auto settings_navigation = CatchEvent(settings_container, [&](Event event) {
        return navigate_led_tab(led_focus_order, event);
    });

    // Keep headings, all eight colors and all five modes visible regardless
    // of availability. Only the enabled options can receive focus.
    auto settings_renderer = Renderer(settings_navigation, [&] {
        normalize_led_focus(mode_entries, mode_focus);
        normalize_led_focus(left_color_entries, left_color_focus);
        normalize_led_focus(right_color_entries, right_color_focus);
        if (led_column_focus != 0 &&
            !left_color_column->Focusable() && !right_color_column->Focusable()) {
            led_column_focus = 0;
        }
        return vbox({
            text("LED SETTINGS") | bold | color(Color::Yellow) | center,
            separator(),
            hbox({text("Layer: ") | bold, led_layer_selector->Render() | center}),
            separator(),
            render_led_option_columns(mode_column, left_color_column, right_color_column),
            separator(),
            hbox({
                btn_program_led->Render(),
                text("  "),
                btn_back_settings->Render(),
            }) | center,
            filler(),
            separator(),
            paragraph(visible_status()) | color(Color::Green) | center,
        }) | border;
    });

    int selected_filter = 1;
    int last_selected_filter = selected_filter;
    std::vector<std::string> filter_options = {
        " All logs ",
        " Info and above ",
        " Warnings / errors "
    };

    int current_scroll_index = -1;
    bool auto_scroll = true;
    int last_known_size = 0; 

    auto log_filter_selector = Radiobox(&filter_options, &selected_filter);
    auto log_filter_selector_with_event = CatchEvent(log_filter_selector, [&](Event event) {

        if (event.is_mouse() && event.mouse().motion == Mouse::Moved) {
            return false;
        }
        if (selected_filter != last_selected_filter &&
            ((event == Event::Return || event == Event::Character(' ') || event.is_mouse()))) {
            LOG_D("Log filter changed to: {}", filter_options[selected_filter]);
            last_selected_filter = selected_filter;

            current_scroll_index = -1;
            auto_scroll = true;
            last_known_size = 0; 
        }
        return false;
    });

    auto btn_back_logs = Button("Back", [&] {
        active_tab = 0;
        status_message = "Select an action...";
        LOG_D("Returned to main menu.");
    });
    
    auto log_viewer_renderer = Renderer([&] {

        Elements log_elements;

        std::vector<LogEntry> filtered_lines;

        {
            std::lock_guard<std::mutex> lock(_cached_log_statements_mutex);

            for (const auto& entry : _cached_log_statements) {
                if (should_show_log(entry.level, selected_filter)) {
                    filtered_lines.push_back(entry);
                }
            }
        }

        int current_size = (int)filtered_lines.size();
        if (current_size != last_known_size) {
            last_known_size = current_size;
            if (auto_scroll) {
                current_scroll_index = current_size - 1;
            }
        }

        if (!filtered_lines.empty()) {

            for (size_t i = 0; i < current_size; ++i) {
                const auto& entry = filtered_lines[i];
                if (i == current_scroll_index && current_scroll_index != -1) {

                    log_elements.push_back(text(entry.text) | get_ftxui_log_color(entry.level) | focus);
                } else {
                    log_elements.push_back(text(entry.text) | get_ftxui_log_color(entry.level));
                }
            }
        } else {
            log_elements.push_back(text("No log entries match the filter...") | dim);
        }

        return vbox(std::move(log_elements))
               | vscroll_indicator
               | frame
               | size(HEIGHT, LESS_THAN, 15)
               | border;
    });

    auto interactive_log_viewer = CatchEvent(log_viewer_renderer, [&](Event event) {

        if (event.is_mouse()) {
            auto mouse_event = event.mouse();

            if (mouse_event.button == Mouse::WheelUp) {
                auto_scroll = false;
                if (current_scroll_index > 0) current_scroll_index--;
                return true;
            }
            if (mouse_event.button == Mouse::WheelDown) {
                if (current_scroll_index < last_known_size - 1) {
                    current_scroll_index++;
                }
                if (current_scroll_index == last_known_size - 1) {
                    auto_scroll = true;
                }
                return true;
            }
        }

        if (event == Event::ArrowUp) {
            auto_scroll = false;
            if (current_scroll_index > 0) current_scroll_index--;
            return true;
        }
        if (event == Event::ArrowDown) {
            if (current_scroll_index < last_known_size - 1) {
                current_scroll_index++;
            }
            if (current_scroll_index == last_known_size - 1) {
                auto_scroll = true;
            }
            return true;
        }
        if (event == Event::End) {
            auto_scroll = true;
            current_scroll_index = last_known_size - 1;
            return true;
        }

        return false;
    });

    auto logs_container = Container::Vertical({
        log_filter_selector_with_event,
        interactive_log_viewer,
        btn_back_logs,
    });

    auto interactive_log_viewer_renderer = Renderer(logs_container, [&] {

        return vbox({
            text("LOGS") | bold | color(Color::Blue) | center,
            hbox({
                text(" Filter: ") | bold | center,
                log_filter_selector->Render()
            }),
            separator(),
            interactive_log_viewer->Render(),
            separator(),
            btn_back_logs->Render() | center,
            separator(),
            paragraph(visible_status()) | color(Color::Green) | center,
        }) | border;
    });

    auto main_tabs = Container::Tab(
        {menu_renderer, devices_renderer, file_select_renderer, settings_renderer, interactive_log_viewer_renderer}, 
        &active_tab
    );

    auto guarded_tabs = CatchEvent(main_tabs, [&](Event) {
        if (!job.running()) return false;
        try {
            if (auto result = job.take_ready()) {
                status_message = result->operation.message;
                if (result->devices) {
                    device_infos.clear();
                    device_names.clear();
                    device_selected = 0;
                    for (const auto& [info, name] : *result->devices) {
                        device_infos.push_back(info);
                        device_names.push_back(name);
                    }
                    active_tab = 1;
                }
            }
        } catch (const std::exception& e) {
            status_message = std::string("Background operation failed: ") + e.what();
            LOG_E("{}", status_message);
        }
        // Never allow another action (or changing the target) during a HID operation.
        // Custom events trigger a redraw; no interactive control handles them.
        return true;
    });
    screen.Loop(guarded_tabs);

    LOG_D("Application exited.");
    return 0;
}

void InteractiveModeCommand::setup(CLI::App& parent)
{
    command_ = parent.add_subcommand(
        "interactive",
        "Interactive mode"
    );

    command_->add_flag(
        "-f,--fullscreen",
        fullscreen_,
        "Fullscreen interactive session"
    );
}

bool InteractiveModeCommand::selected() const
{
    return command_ != nullptr && *command_;
}

int InteractiveModeCommand::execute()
{
    Settings new_settings = *SettingsManager::instance().get();

    new_settings.interactive = true;
    
    SettingsManager::instance().update(
        std::move(new_settings)
    );

    LOG_D("Interactive mode selected.");

    return interactive_interface(fullscreen_);
}
