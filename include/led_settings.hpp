#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>
#include <stdexcept>

#include "device_registry.hpp"
#include "device_structs.hpp"

/// A displayed LED option bound to an explicit protocol enum value.
template<class Value>
struct LedOption {
    Value value;
    std::string_view label;
};

inline constexpr std::array<LedOption<LedMode>, 5> led_mode_options{{
    {LedMode::Off, "Off"},
    {LedMode::Backlight, "Backlight"},
    {LedMode::Shock, "Shock 1"},
    {LedMode::Shock2, "Shock 2"},
    {LedMode::Press, "Press"},
}};

inline constexpr std::array<LedOption<LedColor>, 8> led_color_options{{
    {LedColor::White, "White"},
    {LedColor::Red, "Red"},
    {LedColor::Orange, "Orange"},
    {LedColor::Yellow, "Yellow"},
    {LedColor::Green, "Green"},
    {LedColor::Cyan, "Cyan"},
    {LedColor::Blue, "Blue"},
    {LedColor::Purple, "Purple"},
}};

/// UI state and availability rules, independent of FTXUI and HID transport.
/// Inactive colors remain remembered while Off or on colorless hardware.
class LedSettings {
public:
    /// Update available choices and normalize selections for the new device.
    void set_capabilities(const DeviceCapabilities& capabilities) noexcept {
        capabilities_ = capabilities;
        if (!mode_enabled(mode_)) mode_ = LedMode::Off;
        normalize_color();
    }

    /// Whether a mode can be selected on the current device.
    bool mode_enabled(LedMode mode) const noexcept {
        return capabilities_.led &&
               static_cast<uint8_t>(mode) <= static_cast<uint8_t>(LedMode::Press) &&
               static_cast<uint8_t>(mode) <= capabilities_.max_native_led_mode;
    }

    /// Whether a color can be selected in the current mode.
    bool color_enabled(LedColor color) const noexcept {
        return capabilities_.led && capabilities_.led_color &&
               mode_ != LedMode::Off &&
               static_cast<uint8_t>(color) <= static_cast<uint8_t>(LedColor::Purple) &&
               (color != LedColor::White || mode_ == LedMode::Backlight);
    }

    /// Select a supported mode; replace an incompatible active color by Cyan.
    bool select_mode(LedMode mode) noexcept {
        if (!mode_enabled(mode)) return false;
        mode_ = mode;
        normalize_color();
        return true;
    }

    /// Select one of the eight shared colors; disabled choices do nothing.
    bool select_color(LedColor color) noexcept {
        if (!color_enabled(color)) return false;
        color_ = color;
        return true;
    }

    LedMode mode() const noexcept { return mode_; }
    LedColor color() const noexcept { return color_; }

    /// Keep the remembered color while supplying the existing wire fallback
    /// for White in Off mode. The 8890 encoder ignores the color entirely.
    LedColor color_for_programming() const noexcept {
        return mode_ == LedMode::Off && color_ == LedColor::White ? LedColor::Cyan : color_;
    }

    /// Convert a zero-based Toggle index to a valid one-based HID layer.
    uint8_t layer_for_index(int index) const {
        if (index < 0 || index >= capabilities_.max_layers) {
            throw std::out_of_range("Invalid LED layer selection.");
        }
        return static_cast<uint8_t>(index + 1);
    }

    /// Clamp a previously selected index after switching device models.
    int clamp_layer_index(int index) const noexcept {
        return std::clamp(index, 0, std::max(0, static_cast<int>(capabilities_.max_layers) - 1));
    }

private:
    void normalize_color() noexcept {
        if (capabilities_.led && capabilities_.led_color &&
            mode_ != LedMode::Off && !color_enabled(color_)) {
            color_ = LedColor::Cyan;
        }
    }

    DeviceCapabilities capabilities_ = capabilities_884x;
    LedMode mode_ = LedMode::Off;
    LedColor color_ = LedColor::Cyan;
};
