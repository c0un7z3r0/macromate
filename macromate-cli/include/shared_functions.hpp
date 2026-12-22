#pragma once

#include <charconv>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

#include "logger.hpp"
#include "device_registry.hpp"

/// Parse an optional hexadecimal VID/PID; zero requests automatic selection.
static uint16_t get_id(const std::string& hex_str) {
    if (hex_str.empty()) {
        return 0; // No ID specified: automatic selection.
    }

    std::string_view digits(hex_str);
    if (digits.starts_with("0x") || digits.starts_with("0X")) {
        digits.remove_prefix(2);
    }
    uint16_t id = 0;
    const auto [end, error] = std::from_chars(
        digits.data(), digits.data() + digits.size(), id, 16);
    if (error != std::errc{} || end != digits.data() + digits.size()) {
        throw std::runtime_error("Invalid VID/PID: " + hex_str);
    }
    return id;
}


/// Parse a one-based decimal layer number with a strict upper bound.
inline uint8_t parse_layer_number(std::string_view input, size_t max_layers = max_supported_layers()) {
    unsigned int value{};
    const auto [end, ec] = std::from_chars(input.data(), input.data() + input.size(), value);
    if (ec != std::errc{} || end != input.data() + input.size() ||
        value < 1 || value > max_layers || value > 255) {
        throw std::runtime_error("Invalid layer number: " + std::string(input));
    }
    return static_cast<uint8_t>(value);
}
