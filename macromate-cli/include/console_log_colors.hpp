#pragma once
#include <cstdint>
#include <string_view>
#include <quill/sinks/ConsoleSink.h>

/// Select a color based on the log level.
static std::string_view get_quill_log_color(const quill::LogLevel level) {
    switch (level) {
        case quill::LogLevel::Backtrace:
            return quill::ConsoleSinkConfig::Colours::magenta;
        case quill::LogLevel::Critical:
            return quill::ConsoleSinkConfig::Colours::bold_on_red;
        case quill::LogLevel::Error:
            return quill::ConsoleSinkConfig::Colours::red_bold;
        case quill::LogLevel::Warning:
            return quill::ConsoleSinkConfig::Colours::yellow_bold;
        case quill::LogLevel::Notice:
            return quill::ConsoleSinkConfig::Colours::white_bold;
        case quill::LogLevel::Info:
            return quill::ConsoleSinkConfig::Colours::green;
        case quill::LogLevel::Debug:
        case quill::LogLevel::TraceL1:
        case quill::LogLevel::TraceL2:
        case quill::LogLevel::TraceL3:
        default:
            return std::string_view{"\033[90m"}; // Dark gray
    }
}

static quill::ConsoleSinkConfig::Colours get_colors_for_quill() {
    quill::ConsoleSinkConfig::Colours colors;
    constexpr uint8_t trace_l3 = static_cast<uint8_t>(quill::LogLevel::TraceL3);
    constexpr uint8_t none = static_cast<uint8_t>(quill::LogLevel::None);
    for (uint8_t counter = trace_l3; counter < none; ++counter) {
        // Initialize every log level.
        quill::LogLevel log_level = static_cast<quill::LogLevel>(counter);
        colors.assign_colour_to_log_level(log_level, get_quill_log_color(log_level));
    }
    return colors;
}
