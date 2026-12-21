#pragma once

#include <charconv>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

#include "logger.hpp"

static uint16_t get_id(const std::string& hex_str) {
    if (hex_str.empty()) {
        return 0; // ID не указан: автоматический выбор.
    }

    std::string_view digits(hex_str);
    if (digits.starts_with("0x") || digits.starts_with("0X")) {
        digits.remove_prefix(2);
    }
    uint16_t id = 0;
    const auto [end, error] = std::from_chars(
        digits.data(), digits.data() + digits.size(), id, 16);
    if (error != std::errc{} || end != digits.data() + digits.size()) {
        throw std::runtime_error("Некорректный VID/PID: " + hex_str);
    }
    return id;
}
