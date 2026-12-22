#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string_view>

/// Supported by the current programmer/protocol implementation, not a
/// claim about every firmware revision of a compatible device.
struct DeviceCapabilities {
    bool read_config{};
    bool write_config{};
    bool keyboard{};
    bool multimedia{};
    bool mouse{};
    bool macro_delay{};
    bool led{};
    bool led_color{}; // selectable predefined colors, not arbitrary RGB
    uint8_t max_layers{};
    size_t max_macro_length{}; // user keyboard steps, excluding protocol-only reset
    uint8_t max_native_led_mode{};

    constexpr bool operator==(const DeviceCapabilities&) const = default;
};

/// Supported protocol model identifiers.
enum class DeviceModel {
    P8840,
    P8842,
    P8890
};

/// USB identity and capabilities for one supported model.
struct DeviceDescriptor {
    DeviceModel model;
    uint16_t vendor_id;
    uint16_t product_id;
    std::string_view name;
    DeviceCapabilities capabilities;
};

inline constexpr DeviceCapabilities capabilities_884x{
    .read_config = true,
    .write_config = true,
    .keyboard = true,
    .multimedia = true,
    .mouse = true,
    .macro_delay = true,
    .led = true,
    .led_color = true,
    .max_layers = 3,
    .max_macro_length = 18, // 18 (modifier, code) pairs in one 884x report
    .max_native_led_mode = 4 // LedMode::Press
};

inline constexpr DeviceCapabilities capabilities_8890{
    .read_config = false,
    .write_config = true,
    .keyboard = true,
    .multimedia = true,
    .mouse = true,
    .macro_delay = false,
    .led = true,
    .led_color = false,
    .max_layers = 3,
    .max_macro_length = 5, // five user steps; index 0 is a separate reset report
    .max_native_led_mode = 2 // higher modes are mapped to Shock
};

/// The only production table containing the supported VID/PID pairs.
/// Adding a new model also requires its protocol and a factory dispatch case.
inline constexpr std::array<DeviceDescriptor, 3> device_registry{{
    {DeviceModel::P8840, 0x1189, 0x8840, "8840", capabilities_884x},
    {DeviceModel::P8842, 0x1189, 0x8842, "8842", capabilities_884x},
    {DeviceModel::P8890, 0x1189, 0x8890, "8890", capabilities_8890}
}};

/// Find a descriptor by USB VID/PID, or return nullptr.
constexpr const DeviceDescriptor* find_device_descriptor(uint16_t vid, uint16_t pid) noexcept {
    for (const auto& device : device_registry) {
        if (device.vendor_id == vid && device.product_id == pid) {
            return &device;
        }
    }
    return nullptr;
}

/// Return the descriptor for a model, or throw if unregistered.
constexpr const DeviceDescriptor& device_descriptor(DeviceModel model) {
    for (const auto& device : device_registry) {
        if (device.model == model) {
            return device;
        }
    }
    throw std::invalid_argument("Unknown device model.");
}

/// Check whether a VID/PID pair is registered.
constexpr bool supported_device(uint16_t vid, uint16_t pid) noexcept {
    return find_device_descriptor(vid, pid) != nullptr;
}

/// Return the highest layer count declared by the registered models.
constexpr size_t max_supported_layers() noexcept {
    size_t result = 0;
    for (const auto& device : device_registry) {
        if (device.capabilities.max_layers > result) {
            result = device.capabilities.max_layers;
        }
    }
    return result;
}

/// Catch duplicate identifiers or accidentally inconsistent registrations
/// during compilation rather than selecting the wrong protocol at runtime.
constexpr bool valid_device_registry() noexcept {
    for (size_t i = 0; i < device_registry.size(); ++i) {
        const auto& a = device_registry[i];
        if (!a.vendor_id || !a.product_id || a.name.empty() ||
            !a.capabilities.max_layers || !a.capabilities.max_macro_length ||
            a.capabilities.max_macro_length > 255) {
            return false;
        }
        for (size_t j = i + 1; j < device_registry.size(); ++j) {
            const auto& b = device_registry[j];
            if (a.model == b.model ||
                (a.vendor_id == b.vendor_id && a.product_id == b.product_id)) {
                return false;
            }
        }
    }
    return true;
}

static_assert(valid_device_registry());
