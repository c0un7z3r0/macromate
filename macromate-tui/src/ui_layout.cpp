#include "ui_views.hpp"
#include "logger.hpp"
#include "macromate/version.hpp"

#include <algorithm>
#include <array>
#include <format>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace macromate::tui {
namespace {

constexpr std::array tabs{Page::Configuration, Page::Led, Page::Logs};

std::string tab_label(Page page, bool compact) {
    switch (page) {
        case Page::Configuration: return compact ? "Config" : "Configuration";
        case Page::Led: return compact ? "LEDs" : "LED settings";
        default: return "Logs";
    }
}

std::string device_label(const UiState& state) {
    if (!state.has_device()) return "Not selected";
    return std::format("{} ({:04x}:{:04x})", state.descriptor->name,
        state.device->vendor_id, state.device->product_id);
}

/// Keep callbacks and focus order alive as long as the frame's components.
struct WorkspaceData {
    std::array<View, 6> views;
    ftxui::Components tab_buttons;
    ftxui::Component choose_device, choose_file, exit;
    std::optional<Page> last_page;

    ftxui::Components focus_order(Page page) const {
        if (page == Page::Confirmation) {
            return views[static_cast<std::size_t>(page)].tab_order;
        }
        ftxui::Components order{choose_device, choose_file};
        order.insert(order.end(), tab_buttons.begin(), tab_buttons.end());
        const auto& local = views[static_cast<std::size_t>(page)].tab_order;
        order.insert(order.end(), local.begin(), local.end());
        order.push_back(exit);
        return order;
    }

    void update_focus(Page page) {
        if (last_page == page) return;
        last_page = page;
        const auto& view = views[static_cast<std::size_t>(page)];
        if (view.on_enter) view.on_enter();
        // Logs prefer the scroll target; other views start with the first
        // available control, including the header if nothing is available.
        if (view.initial_focus && view.initial_focus->Focusable()) {
            view.initial_focus->TakeFocus();
            return;
        }
        for (const auto& control : view.tab_order) {
            if (control->Focusable()) {
                control->TakeFocus();
                return;
            }
        }
        if (choose_device->Focusable()) choose_device->TakeFocus();
    }
};

} // namespace

ftxui::Component workspace(UiController& controller, const LogHistory& history,
    std::function<TerminalSize()> terminal_size, bool fullscreen, std::function<void()> quit) {
    using namespace ftxui;
    auto& state = controller.state;
    auto data = std::make_shared<WorkspaceData>();
    auto enabled = [&] { return !controller.busy() && !is_modal(state.navigation.page()); };

    data->choose_device = action_button([&] {
        return state.layout.compact ? "Select" : "Select device";
    }, [&] { controller.choose_device(); }, enabled);
    data->choose_file = action_button([&] {
        return state.layout.compact ? "Select" : "Select file";
    }, [&] { controller.choose_file(); }, enabled);

    for (const auto tab : tabs) {
        data->tab_buttons.push_back(action_button([&, tab] {
            return tab_label(tab, state.layout.compact);
        }, [&, tab] {
            state.navigation.select_tab(tab);
        }, enabled, [&, tab] { return state.navigation.workspace == tab; }));
    }

    data->exit = action_button("Exit", [quit] {
        LOG_D("Exit requested.");
        quit();
    }, [&] { return !controller.busy() && state.navigation.page() != Page::Confirmation; });

    data->views = {configuration_view(controller), led_view(controller),
                   log_view(controller, history), device_view(controller), file_view(controller),
                   confirmation_view(controller)};

    Components pages;
    for (const auto& view : data->views) pages.push_back(view.component);
    auto page_container = Container::Tab(pages, &state.navigation.index);
    auto header_container = Container::Vertical({data->choose_device, data->choose_file});
    auto tab_container = Container::Horizontal(data->tab_buttons);
    auto root = Container::Vertical({header_container, tab_container, page_container, data->exit});

    auto update_layout = [&, terminal_size, fullscreen] {
        state.layout = layout_for(terminal_size(), fullscreen, state.navigation.page());
    };

    auto renderer = Renderer(root, [&, data, page_container, update_layout] {
        update_layout();
        const auto& layout = state.layout;
        if (layout.too_small) {
            return vbox({
                paragraph("Terminal too small.") | center,
                paragraph("Resize to at least 44 x 21.") | center,
                paragraph(controller.busy() ? "Operation in progress." :
                    state.navigation.page() == Page::Confirmation ? "Esc: cancel" : "Esc: exit") | center,
            }) | center | size(WIDTH, EQUAL, layout.width) | size(HEIGHT, EQUAL, layout.height);
        }
        data->update_focus(state.navigation.page());

        const int device_button_width = layout.compact ? 10 : 17;
        const int file_button_width = layout.compact ? 10 : 15;
        const auto device_text = "Device: " + fit_end(device_label(state),
            layout.body_width() - 8 - device_button_width - 1);
        const auto file_text = "Config: " + fit_path(state.file.empty() ? "Not selected" : state.file,
            layout.body_width() - 8 - file_button_width - 1);

        Elements tab_elements;
        for (const auto& button : data->tab_buttons) {
            tab_elements.push_back(button->Render());
            tab_elements.push_back(text(" "));
        }
        if (!layout.compact) tab_elements.push_back(text(" F1 / F2 / F3") | dim);
        tab_elements.push_back(filler());

        const auto progress = controller.busy() ? controller.progress() : OperationProgress{};
        std::string status = controller.busy() ?
            (progress.stage.empty() ? std::string("Working...") : progress.stage) : state.status;
        const bool determinate = controller.busy() && progress.total != 0;
        const auto count = determinate ?
            std::to_string(progress.completed) + "/" + std::to_string(progress.total) : std::string{};
        const int gauge_width = determinate && !layout.compact ? 12 : 0;
        const int count_width = determinate ? static_cast<int>(count.size()) + 1 : 0;
        auto status_color = controller.busy() ? Color::Yellow :
            state.status_kind == StatusKind::Error ? Color::Red :
            state.status_kind == StatusKind::Success ? Color::Green : Color::White;
        Elements status_elements{
            text(fit_end(status, layout.body_width() - 9 - gauge_width - count_width)) | color(status_color),
            filler(),
        };
        if (determinate) {
            status_elements.push_back(text(count + " ") | color(status_color));
            if (gauge_width > 0) {
                const auto fraction = std::clamp(static_cast<float>(progress.completed) /
                    static_cast<float>(progress.total), 0.0f, 1.0f);
                status_elements.push_back(gauge(fraction) | size(WIDTH, EQUAL, gauge_width) | color(status_color));
            }
        }
        status_elements.push_back(text(" "));
        status_elements.push_back(data->exit->Render());

        return vbox({
            text(macromate::version_string) | bold | color(Color::Cyan) | hcenter,
            hbox({text(device_text), filler(), data->choose_device->Render()}),
            hbox({text(file_text), filler(), data->choose_file->Render()}),
            separator(),
            hbox(std::move(tab_elements)),
            separator(),
            page_container->Render() | size(HEIGHT, EQUAL, layout.body_height()),
            separator(),
            hbox(std::move(status_elements)),
        }) | border | size(WIDTH, EQUAL, layout.width) | size(HEIGHT, EQUAL, layout.height);
    });

    return CatchEvent(renderer, [&, data, update_layout, quit](Event event) {
        const bool was_busy = controller.busy();
        controller.poll();
        update_layout();
        // Completion events must not activate the newly displayed controls.
        if (was_busy) return true;
        if (state.layout.too_small) {
            if (event == Event::Escape && !controller.busy()) {
                if (state.navigation.page() == Page::Confirmation) controller.cancel_confirmation();
                else quit();
            }
            return true;
        }
        data->update_focus(state.navigation.page());
        if (state.navigation.page() == Page::Confirmation) {
            if (event == Event::Escape) {
                controller.cancel_confirmation();
                data->update_focus(state.navigation.page());
                return true;
            }
            // Only modal controls can receive focus or actions; tab shortcuts
            // are ignored until the confirmation has been resolved.
            if (event == Event::F1 || event == Event::F2 || event == Event::F3) return true;
        } else if (is_picker(state.navigation.page())) {
            if (event == Event::Escape) {
                controller.cancel_picker();
                data->update_focus(state.navigation.page());
                return true;
            }
        } else {
            for (std::size_t i = 0; i < tabs.size(); ++i) {
                const auto shortcut = i == 0 ? Event::F1 : i == 1 ? Event::F2 : Event::F3;
                if (event == shortcut) {
                    state.navigation.select_tab(tabs[i]);
                    data->update_focus(state.navigation.page());
                    return true;
                }
            }
        }
        return navigate_focus(data->focus_order(state.navigation.page()), event);
    });
}

} // namespace macromate::tui
