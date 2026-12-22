#include "ui_views.hpp"

#include <format>
#include <memory>

namespace macromate::tui {

View device_view(UiController& controller) {
    using namespace ftxui;
    auto& state = controller.state;
    auto labels = std::make_shared<std::vector<std::string>>();
    MenuOption options;
    options.on_enter = [&] { controller.select_device(); };
    auto menu = Menu(labels.get(), &state.device_index, options);
    auto select = action_button("Select", [&] { controller.select_device(); }, [&] {
        return !controller.busy() && state.device_index >= 0 &&
            static_cast<std::size_t>(state.device_index) < state.devices.size();
    });
    auto back = action_button("Back", [&] { controller.cancel_picker(); });
    auto buttons = Container::Horizontal({select, back});
    auto container = Container::Vertical({menu, buttons});

    auto refresh_labels = [&, labels] {
        // Leave room for the menu's focus marker and the scroll indicator.
        const auto label_width = std::max(1, state.layout.body_width() - 3);
        labels->clear();
        for (const auto& device : state.devices) {
            const auto prefix = std::format("{:04x}:{:04x} IF={} ", device.vendor_id,
                device.product_id, device.interface_number);
            labels->push_back(prefix + fit_path(device.path, label_width - static_cast<int>(prefix.size())));
        }
    };
    auto component = Renderer(container, [&, labels, menu, select, back, refresh_labels] {
        refresh_labels();
        const int list_height = std::max(1, state.layout.body_height() - 6);
        auto list = labels->empty()
            ? text("No supported devices found.") | dim
            : menu->Render() | vscroll_indicator | yframe;

        std::string serial, path, usage;
        if (state.device_index >= 0 && static_cast<std::size_t>(state.device_index) < state.devices.size()) {
            const auto& device = state.devices[state.device_index];
            serial = "Serial: " + fit_end(device.serial_number.empty() ? "(none)" : device.serial_number,
                                            state.layout.body_width() - 8);
            path = "Path: " + fit_path(device.path, state.layout.body_width() - 6);
            usage = std::format("Usage: {:04x}:{:04x}", device.usage_page, device.usage);
        }

        return vbox({
            text("Select device") | bold | color(Color::Cyan),
            separator(),
            list | size(HEIGHT, EQUAL, list_height),
            text(serial) | dim,
            text(path) | dim,
            text(usage) | dim,
            hbox({select->Render(), text(" "), back->Render(), filler()}),
        });
    });
    return {component, {menu, select, back}, refresh_labels};
}

} // namespace macromate::tui
