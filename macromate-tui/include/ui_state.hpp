#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "device_transport.hpp"
#include "led_settings.hpp"
#include "log_options.hpp"
#include "ui_layout.hpp"

namespace macromate::tui {

enum class StatusKind { Neutral, Success, Error };

/// Display details of the exact pending action, captured before confirmation.
struct ConfirmationInfo {
    std::string title;
    std::string device;
    std::string hid_path;
    std::string path;
    std::string detail;
    std::string action;
};

/// Main-thread-only state shared by the workspace and individual views.
struct UiState {
    const logging::Verbosity log_verbosity;
    Navigation navigation;
    Layout layout = layout_for({80, 24}, false, Page::Configuration);
    std::optional<DeviceInfo> device;
    const DeviceDescriptor* descriptor = nullptr;
    std::string file;
    std::string status = "Ready.";
    StatusKind status_kind = StatusKind::Neutral;
    std::vector<DeviceInfo> devices;
    std::vector<std::string> device_names;
    int device_index = 0;
    LedSettings led;
    int led_layer = 0;
    std::optional<ConfirmationInfo> confirmation;

    explicit UiState(logging::Verbosity verbosity = logging::Verbosity::Normal)
        : log_verbosity(verbosity) { led.set_capabilities({}); }

    [[nodiscard]] bool has_device() const noexcept {
        return device.has_value() && descriptor != nullptr;
    }
    [[nodiscard]] bool can_read() const noexcept {
        return has_device() && !file.empty() && descriptor->capabilities.read_config;
    }
    [[nodiscard]] bool can_write() const noexcept {
        return has_device() && !file.empty() && descriptor->capabilities.write_config;
    }
    [[nodiscard]] bool can_program_led() const noexcept {
        return has_device() && descriptor->capabilities.led;
    }

    void set_status(std::string message, StatusKind kind = StatusKind::Neutral) {
        status = std::move(message);
        status_kind = kind;
    }

    /// Keep the exact HID path and serial; do not resolve merely by VID/PID.
    bool select_device(const DeviceInfo& candidate) {
        const auto* model = find_device_descriptor(candidate.vendor_id, candidate.product_id);
        if (!model) return false;
        device = candidate;
        descriptor = model;
        led.set_capabilities(model->capabilities);
        led_layer = led.clamp_layer_index(led_layer);
        return true;
    }
};

} // namespace macromate::tui
