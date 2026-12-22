#include "ui_views.hpp"

#include <string>

namespace macromate::tui {
namespace {
std::string yes_no(bool value) { return value ? "Yes" : "No"; }
}

View configuration_view(UiController& controller) {
    using namespace ftxui;
    auto read = action_button("Read from device", [&] { controller.read(); },
        [&] { return !controller.busy() && controller.state.navigation.page() == Page::Configuration && controller.state.can_read(); });
    auto write = action_button("Write to device", [&] { controller.write(); },
        [&] { return !controller.busy() && controller.state.navigation.page() == Page::Configuration && controller.state.can_write(); });
    auto actions = Container::Vertical({read, write});

    auto component = Renderer(actions, [&, read, write] {
        const auto& state = controller.state;
        std::string hint;
        if (!state.has_device()) hint = "Select a device.";
        else if (state.file.empty()) hint = "Select a configuration file.";
        else if (!state.descriptor->capabilities.read_config) hint = "Read is not supported.";

        auto action_panel = vbox({
            text("Configuration") | bold,
            separator(),
            hbox({read->Render(), filler()}),
            hbox({write->Render(), filler()}),
            text(fit_end(hint, state.layout.compact ? state.layout.body_width() : 28)) | dim,
        });

        const auto* caps = state.has_device() ? &state.descriptor->capabilities : nullptr;
        Elements capability_rows;
        capability_rows.push_back(text("Device capabilities") | bold);
        if (!caps) {
            capability_rows.push_back(text("No device selected.") | dim);
        } else if (state.layout.compact) {
            capability_rows.push_back(text("Layers: " + std::to_string(caps->max_layers) +
                "    Max macro: " + std::to_string(caps->max_macro_length)));
            capability_rows.push_back(text("Read: " + yes_no(caps->read_config) +
                "  Delay: " + yes_no(caps->macro_delay) + "  Colors: " + yes_no(caps->led_color)));
        } else {
            capability_rows.push_back(separator());
            auto row = [&](std::string name, std::string value) {
                capability_rows.push_back(hbox({
                    text(std::move(name)) | size(WIDTH, EQUAL, 20),
                    text(std::move(value)),
                }));
            };
            row("Layers:", std::to_string(caps->max_layers));
            row("Max macro length:", std::to_string(caps->max_macro_length));
            row("Config reading:", yes_no(caps->read_config));
            row("Macro delay:", yes_no(caps->macro_delay));
            row("LED colors:", yes_no(caps->led_color));
        }

        auto capability_panel = vbox(std::move(capability_rows));
        if (state.layout.compact) {
            return vbox({action_panel, separator(), capability_panel, filler()});
        }
        const int action_width = state.layout.roomy ? 34 : 29;
        return hbox({
            vbox({action_panel, filler()}) | size(WIDTH, EQUAL, action_width),
            separator(),
            vbox({capability_panel, filler()}) | flex,
        });
    });
    return {component, {read, write}};
}

} // namespace macromate::tui
