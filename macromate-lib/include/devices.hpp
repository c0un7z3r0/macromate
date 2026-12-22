#pragma once

#include <cstdint>
#include <exception>
#include <memory>
#include <optional>
#include <utility>
#include <stdexcept>

#include "base_device.hpp"
#include "device_registry.hpp"
#include "device_proto_884x.hpp"
#include "device_proto_8890.hpp"
#include "device_config_serde.hpp"
#include "device_config_values_parser.hpp"
#include "device_transport.hpp"
#include "logger.hpp"

using Device_8840 = Device<Protocol_8840>;
using Device_8842 = Device<Protocol_8842>;
using Device_8890 = Device<Protocol_8890>;

/// Construct the matching protocol implementation for the selected HID interface.
class DeviceFactory {
public:
    /// Create a device for an exact, supported interface.
    static std::unique_ptr<IDevice> create(const DeviceInfo& device) {
        const auto* descriptor = find_device_descriptor(device.vendor_id, device.product_id);
        if (descriptor) {
            switch (descriptor->model) {
                case DeviceModel::P8840:
                    return std::make_unique<Device_8840>(device);
                case DeviceModel::P8842:
                    return std::make_unique<Device_8842>(device);
                case DeviceModel::P8890:
                    return std::make_unique<Device_8890>(device);
            }
        }
        throw std::runtime_error("Unsupported device.");
    }

    /// Resolve the interface again and open it without falling back on ambiguity.
    static std::unique_ptr<IDevice> enumerate_and_create(uint16_t vid, uint16_t pid,
            std::string_view path = {}, std::string_view serial = {}) {
        // Re-enumeration validates the explicit path against the requested IDs.
        // On disappearance or ambiguity there is no fallback to another path.
        auto device = Transport::resolve_device(vid, pid, path, serial);
        return create(device);
    }

    /// Resolve and create a device by VID/PID with optional serial selection.
    static std::unique_ptr<IDevice> create(uint16_t vid, uint16_t pid,
                                          const char* serial_number = nullptr) {
        return enumerate_and_create(vid, pid, {}, serial_number ? serial_number : "");
    }

    /// List supported HID interfaces for display and selection.
    static std::map<DeviceInfo, std::string> enumerate_devices() {
        auto result = Transport::enumerate_acceptable_devices();
        if (result.has_value()) {
            return result.value();
        }
        throw std::runtime_error("HIDAPI initialization failed");
    }
};

/// A single result for CLI exit status and TUI feedback.
struct OperationResult {
    bool ok;
    std::string message;

    int exit_code() const noexcept { return ok ? 0 : -1; }
};

template<class Work>
/// Run an operation, returning a uniform status and English diagnostic message.
OperationResult run_device_operation(std::string_view operation, std::string_view success, Work&& work) {
    try {
        std::forward<Work>(work)();
        LOG_I("{}", success);
        return {true, std::string(success)};
    } catch (const std::exception& e) {
        auto message = std::string(operation) + ": " + e.what();
        LOG_E("{}", message);
        return {false, std::move(message)};
    }
}

/// Read every supported layer and atomically save the configuration.
inline OperationResult read_device_config_result(uint16_t vid, uint16_t pid, const std::string& file_name,
    std::string_view path = {}, std::string_view serial = {},
    const ProgressCallback& progress = {},
    ConfigWritePolicy policy = ConfigWritePolicy::ReplaceExisting) {
    return run_device_operation("Configuration read failed", "Configuration read successfully.", [&] {
        report_progress(progress, "Finding device");
        auto device = DeviceFactory::enumerate_and_create(vid, pid, path, serial);
        auto config = device->fetch_device_config(progress);
        report_progress(progress, "Saving configuration");
        DeviceConfigSerDe(file_name).serialize_device_config(config, policy);
    });
}

/// Load and validate a configuration before programming its bindings.
inline OperationResult write_device_config_result(uint16_t vid, uint16_t pid, const std::string& file_name,
    std::string_view path = {}, std::string_view serial = {}, const ProgressCallback& progress = {}) {
    return run_device_operation("Configuration write failed", "Configuration written successfully.", [&] {
        report_progress(progress, "Validating configuration file");
        DeviceConfig config{};
        DeviceConfigSerDe(file_name).deserialize_device_config(config);
        auto keys = DeviceConfigValuesParser::instance().parse_config(config);
        report_progress(progress, "Finding device");
        auto device = DeviceFactory::enumerate_and_create(vid, pid, path, serial);
        device->program_keys(keys, progress);
    });
}

/// Program the requested LED settings and report the operation result.
inline OperationResult program_led_result(uint16_t vid, uint16_t pid, uint8_t layer, LedMode mode,
    LedColor color, std::string_view path = {}, std::string_view serial = {},
    const ProgressCallback& progress = {}) {
    return run_device_operation("LED programming failed", "LED programmed successfully.", [&] {
        report_progress(progress, "Finding device");
        auto device = DeviceFactory::enumerate_and_create(vid, pid, path, serial);
        // Keep the existing protocol mappings; surface unsupported choices in the log.
        if (static_cast<uint8_t>(mode) > device->capabilities().max_native_led_mode) {
            LOG_W("LED mode is not supported natively; using Shock.");
        }
        device->program_led(layer, mode, color, progress);
    });
}

/// CLI wrapper returning the read operation exit status.
inline int read_device_config(uint16_t vid, uint16_t pid, const std::string& file_name,
    std::string_view path = {}, std::string_view serial = {}) {
    return read_device_config_result(vid, pid, file_name, path, serial).exit_code();
}

/// CLI wrapper returning the write operation exit status.
inline int write_device_config(uint16_t vid, uint16_t pid, const std::string& file_name,
    std::string_view path = {}, std::string_view serial = {}) {
    return write_device_config_result(vid, pid, file_name, path, serial).exit_code();
}

/// CLI wrapper returning the LED operation exit status.
inline int program_led(uint16_t vid, uint16_t pid, uint8_t layer, LedMode mode, LedColor color,
    std::string_view path = {}, std::string_view serial = {}) {
    return program_led_result(vid, pid, layer, mode, color, path, serial).exit_code();
}
