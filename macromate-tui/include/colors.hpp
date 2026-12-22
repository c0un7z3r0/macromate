#pragma once

#include "quill/core/LogLevel.h"

#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/color.hpp>

/// Select a color based on the log level.
static ftxui::Decorator get_ftxui_log_color(quill::LogLevel level) {
    using namespace ftxui;
    switch (level) {
        case quill::LogLevel::Backtrace:
            return color(Color::Magenta);
        case quill::LogLevel::Critical:
            return color(Color::Black) | bgcolor(Color::Red) | bold;
        case quill::LogLevel::Error:
            return color(Color::Red) | bold;
        case quill::LogLevel::Warning:
            return color(Color::Yellow) | bold;
        case quill::LogLevel::Notice:
            return color(Color::White) | bold;
        case quill::LogLevel::Info:
            return color(Color::Green);
        case quill::LogLevel::Debug:
        case quill::LogLevel::TraceL1:
        case quill::LogLevel::TraceL2:
        case quill::LogLevel::TraceL3:
        default:
            return color(Color::GrayDark);
    }
}

