#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/mouse.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/box.hpp>

namespace macromate::tui {

/// A one-row action, optionally disabled or selected. Disabled buttons remain
/// visible but cannot receive keyboard or mouse activation.
class ActionButton final : public ftxui::ComponentBase {
public:
    using Predicate = std::function<bool()>;
    using Label = std::function<std::string()>;

    ActionButton(Label label, std::function<void()> action,
                 Predicate enabled, Predicate selected)
        : label_(std::move(label)), action_(std::move(action)),
          enabled_(std::move(enabled)), selected_(std::move(selected)) {}

    bool Focusable() const override { return enabled_(); }

    ftxui::Element OnRender() override {
        using namespace ftxui;
        auto element = text("[ " + label_() + " ]");
        if (selected_()) element = element | bold | color(Color::Cyan);
        if (!enabled_()) element = element | dim;
        else if (Focused()) element = element | inverted | focus;
        return element | reflect(box_);
    }

    bool OnEvent(ftxui::Event event) override {
        using namespace ftxui;
        if (!enabled_()) return false;
        if (event.is_mouse()) {
            const auto mouse = event.mouse();
            if (mouse.button != Mouse::Left || mouse.motion != Mouse::Pressed ||
                !box_.Contain(mouse.x, mouse.y)) return false;
            auto capture = CaptureMouse(event);
            if (!capture) return false;
            TakeFocus();
        } else if (!Focused() || (event != Event::Return && event != Event::Character(' '))) {
            return false;
        }
        action_();
        return true;
    }

private:
    Label label_;
    std::function<void()> action_;
    Predicate enabled_;
    Predicate selected_;
    ftxui::Box box_{};
};

inline ftxui::Component action_button(ActionButton::Label label, std::function<void()> action,
    ActionButton::Predicate enabled = [] { return true; },
    ActionButton::Predicate selected = [] { return false; }) {
    return std::make_shared<ActionButton>(std::move(label), std::move(action),
        std::move(enabled), std::move(selected));
}

inline ftxui::Component action_button(std::string label, std::function<void()> action,
    ActionButton::Predicate enabled = [] { return true; },
    ActionButton::Predicate selected = [] { return false; }) {
    return action_button([label = std::move(label)] { return label; }, std::move(action),
        std::move(enabled), std::move(selected));
}

/// Use one explicit Tab order across the entire workspace, not a local
/// wrap-around inside nested FTXUI containers.
inline bool navigate_focus(const ftxui::Components& order, ftxui::Event event) {
    using namespace ftxui;
    const bool reverse = event == Event::TabReverse;
    if (event != Event::Tab && !reverse) return false;
    if (order.empty()) return true;
    const auto count = order.size();
    std::size_t index = reverse ? 0 : count - 1;
    for (std::size_t i = 0; i < count; ++i) {
        if (order[i]->Focused()) { index = i; break; }
    }
    for (std::size_t i = 0; i < count; ++i) {
        index = reverse ? (index + count - 1) % count : (index + 1) % count;
        if (order[index]->Focusable()) {
            order[index]->TakeFocus();
            return true;
        }
    }
    return true;
}

struct View {
    ftxui::Component component;
    ftxui::Components tab_order;
    std::function<void()> on_enter = {};
    ftxui::Component initial_focus = {};
};

} // namespace macromate::tui
