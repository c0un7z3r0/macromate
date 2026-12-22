#pragma once

#include "ui_components.hpp"
#include "ui_controller.hpp"
#include "log_history.hpp"

namespace macromate::tui {

View configuration_view(UiController& controller);
View confirmation_view(UiController& controller);
View device_view(UiController& controller);
View file_view(UiController& controller);
View led_view(UiController& controller);
View log_view(UiController& controller, const LogHistory& history);

/// Construct the common layout. A supplied terminal-size function permits
/// deterministic rendering and navigation tests without a live terminal.
ftxui::Component workspace(UiController& controller, const LogHistory& history,
    std::function<TerminalSize()> terminal_size, bool fullscreen, std::function<void()> quit);

} // namespace macromate::tui
