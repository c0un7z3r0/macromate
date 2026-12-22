#include "ui_views.hpp"
#include "logger.hpp"
#include "led_settings_component.hpp"

#include <memory>
#include <string>

namespace macromate::tui {
namespace {
ftxui::Color swatch(LedColor value) {
    using ftxui::Color;
    switch (value) {
        case LedColor::White: return Color::White;
        case LedColor::Red: return Color::Red;
        case LedColor::Orange: return Color::RGB(255, 165, 0);
        case LedColor::Yellow: return Color::Yellow;
        case LedColor::Green: return Color::Green;
        case LedColor::Cyan: return Color::Cyan;
        case LedColor::Blue: return Color::Blue;
        case LedColor::Purple: return Color::Magenta;
        default: return Color::White;
    }
}
} // namespace

View led_view(UiController& controller) {
    using namespace ftxui;
    auto& state = controller.state;
    // Keep independent remembered focus positions, with shared LED selections.
    struct FocusState {
        int mode = 0;
        int left = 0;
        int right = 0;
        int column = 0;
    };
    auto indices = std::make_shared<FocusState>();
    Components layers, modes, left, right;
    for (std::size_t index = 0; index < max_supported_layers(); ++index) {
        layers.push_back(action_button(std::to_string(index + 1), [&, index] {
            state.led_layer = static_cast<int>(index);
        }, [&, index] {
            return !controller.busy() && state.navigation.page() == Page::Led && state.can_program_led() &&
                index < state.descriptor->capabilities.max_layers;
        }, [&, index] { return state.led_layer == static_cast<int>(index); }));
    }
    for (const auto option : led_mode_options) {
        modes.push_back(std::make_shared<LedRadioEntry>(
            std::string(option.label),
            [&, option] { return !controller.busy() && state.navigation.page() == Page::Led && state.led.mode_enabled(option.value); },
            [&, option] { return state.led.mode() == option.value; },
            [&, option] {
                if (state.led.select_mode(option.value)) LOG_D("LED mode selected: {}", option.label);
            }));
    }
    for (std::size_t index = 0; index < led_color_options.size(); ++index) {
        const auto option = led_color_options[index];
        auto entry = std::make_shared<LedRadioEntry>(
            std::string(option.label),
            [&, option] { return !controller.busy() && state.navigation.page() == Page::Led && state.led.color_enabled(option.value); },
            [&, option] { return state.led.color() == option.value; },
            [&, option] {
                if (state.led.select_color(option.value)) LOG_D("LED color selected: {}", option.label);
            }, swatch(option.value));
        (index < 4 ? left : right).push_back(std::move(entry));
    }

    auto layer_group = Container::Horizontal(layers);
    // Keep the original Toggle behavior: arrows select an adjacent layer,
    // while Tab merely moves focus around the workspace.
    auto layer_navigation = CatchEvent(layer_group, [&, layers](Event event) {
        if (event != Event::ArrowLeft && event != Event::ArrowRight) return false;
        for (std::size_t i = 0; i < layers.size(); ++i) {
            if (!layers[i]->Focused()) continue;
            const auto next = static_cast<int>(i) + (event == Event::ArrowLeft ? -1 : 1);
            if (next >= 0 && static_cast<std::size_t>(next) < layers.size() && layers[next]->Focusable()) {
                state.led_layer = next;
                layers[next]->TakeFocus();
            }
            return true;
        }
        return false;
    });
    auto mode_column = Container::Vertical(modes, &indices->mode);
    auto left_column = Container::Vertical(left, &indices->left);
    auto right_column = Container::Vertical(right, &indices->right);
    auto columns = Container::Horizontal({mode_column, left_column, right_column}, &indices->column);
    auto program = action_button("Program LEDs", [&] { controller.program_led(); },
        [&] { return !controller.busy() && state.navigation.page() == Page::Led && state.can_program_led(); });
    auto container = Container::Vertical({layer_navigation, columns, program});

    Components focus_order = layers;
    for (const auto* entries : {&modes, &left, &right}) {
        focus_order.insert(focus_order.end(), entries->begin(), entries->end());
    }
    focus_order.push_back(program);
    auto component = Renderer(container, [&, indices, layers, modes, left, right,
                                          mode_column, left_column, right_column, program] {
        normalize_led_focus(modes, indices->mode);
        normalize_led_focus(left, indices->left);
        normalize_led_focus(right, indices->right);
        if (indices->column != 0 && !left_column->Focusable() && !right_column->Focusable()) {
            indices->column = 0;
        }

        Elements layer_elements{text("Layer: ") | bold};
        for (const auto& layer : layers) {
            layer_elements.push_back(layer->Render());
            layer_elements.push_back(text(" "));
        }
        const auto panel_width = std::min(state.layout.body_width(), 60);
        return vbox({
            hbox(std::move(layer_elements)) | hcenter,
            separator(),
            render_led_option_columns(mode_column, left_column, right_column)
                | size(WIDTH, EQUAL, panel_width) | hcenter,
            separator(),
            hbox({filler(), program->Render(), filler()}),
            filler(),
        });
    });
    return {component, std::move(focus_order)};
}

} // namespace macromate::tui
