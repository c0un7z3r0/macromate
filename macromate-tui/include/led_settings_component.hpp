#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <ftxui/component/component_base.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/mouse.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/box.hpp>
#include <ftxui/screen/color.hpp>

/// A radio entry which remains visible when disabled, but cannot take focus
/// or handle keyboard/mouse selection. Multiple columns can share one value.
class LedRadioEntry final : public ftxui::ComponentBase {
public:
    LedRadioEntry(std::string label, std::function<bool()> enabled,
                  std::function<bool()> selected, std::function<void()> select,
                  std::optional<ftxui::Color> swatch = std::nullopt)
        : label_(std::move(label)), enabled_(std::move(enabled)),
          selected_(std::move(selected)), select_(std::move(select)), swatch_(swatch) {}

    bool Focusable() const override {
        return enabled_();
    }

    ftxui::Element OnRender() override {
        using namespace ftxui;
        auto marker = std::string(selected_() ? "◉ " : "○ ");
        Element element;
        if (swatch_) {
            auto square = text("■");
            if (enabled_()) square = square | color(*swatch_);
            element = hbox({text(marker), square, text(" " + label_)});
        } else {
            element = text(marker + label_);
        }
        if (!enabled_()) {
            element = element | dim;
        } else if (Focused()) {
            element = element | inverted | focus;
        }
        return element | reflect(box_);
    }

    bool OnEvent(ftxui::Event event) override {
        using namespace ftxui;
        if (!enabled_()) return false;
        if (event.is_mouse()) {
            const auto mouse = event.mouse();
            if (mouse.button != Mouse::Left || mouse.motion != Mouse::Pressed ||
                !box_.Contain(mouse.x, mouse.y)) {
                return false;
            }
            auto capture = CaptureMouse(event);
            if (!capture) return false;
            TakeFocus();
        } else if (!Focused() ||
                   (event != Event::Return && event != Event::Character(' '))) {
            return false;
        }
        select_();
        return true;
    }

private:
    std::string label_;
    std::function<bool()> enabled_;
    std::function<bool()> selected_;
    std::function<void()> select_;
    std::optional<ftxui::Color> swatch_;
    ftxui::Box box_{};
};

/// Cycle through the complete LED screen focus order, skipping disabled
/// radio entries. Handle Tab here before nested FTXUI containers can wrap
/// focus inside a single column.
inline bool navigate_led_tab(const ftxui::Components& order, ftxui::Event event) {
    using namespace ftxui;
    const bool reverse = event == Event::TabReverse;
    if (event != Event::Tab && !reverse) return false;
    if (order.empty()) return true;

    const size_t count = order.size();
    size_t index = reverse ? 0 : count - 1;
    for (size_t i = 0; i < count; ++i) {
        if (order[i]->Focused()) {
            index = i;
            break;
        }
    }
    for (size_t i = 0; i < count; ++i) {
        index = reverse ? (index + count - 1) % count : (index + 1) % count;
        if (order[index]->Focusable()) {
            order[index]->TakeFocus();
            return true;
        }
    }
    return true;
}

/// Keep an inactive column's remembered focus valid when its available
/// options change, without changing the radio selection.
inline void normalize_led_focus(const ftxui::Components& entries, int& index) {
    if (index >= 0 && static_cast<size_t>(index) < entries.size() && entries[index]->Focusable()) {
        return;
    }
    index = 0;
    for (size_t i = 0; i < entries.size(); ++i) {
        if (entries[i]->Focusable()) {
            index = static_cast<int>(i);
            return;
        }
    }
}

/// Render three columns with a common heading over both color columns.
/// Both headings have a horizontal rule and the mode panel is separated
/// from the palette by a full-height vertical rule.
inline ftxui::Element render_led_option_columns(const ftxui::Component& modes,
                                                const ftxui::Component& left_colors,
                                                const ftxui::Component& right_colors) {
    using namespace ftxui;
    constexpr int mode_width = 16;
    auto mode_panel = vbox({
        text("Mode") | bold | center,
        separator(),
        modes->Render(),
    }) | size(WIDTH, EQUAL, mode_width);
    auto color_panel = vbox({
        text("Color") | bold | center,
        separator(),
        hbox({
            left_colors->Render() | flex,
            right_colors->Render() | flex,
        }),
    }) | flex;
    return hbox({mode_panel, separator(), color_panel});
}
