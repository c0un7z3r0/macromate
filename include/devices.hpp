#pragma once

#include <cstdint>
#include <exception>
#include <memory>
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

class DeviceFactory {
public:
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
        throw std::runtime_error("Неподдерживаемое устройство.");
    }

    static std::unique_ptr<IDevice> enumerate_and_create(uint16_t vid, uint16_t pid,
            std::string_view path = {}, std::string_view serial = {}) {
        // Re-enumeration validates the explicit path against the requested IDs.
        // On disappearance or ambiguity there is no fallback to another path.
        auto device = Transport::resolve_device(vid, pid, path, serial);
        return create(device);
    }

    static std::unique_ptr<IDevice> create(uint16_t vid, uint16_t pid,
                                          const char* serial_number = nullptr) {
        return enumerate_and_create(vid, pid, {}, serial_number ? serial_number : "");
    }

    static std::map<DeviceInfo, std::string> enumerate_devices() {
        auto result = Transport::enumerate_acceptable_devices();
        if (result.has_value()) {
            return result.value();
        }
        throw std::runtime_error("Ошибка при иинициализации HIDAPI");
    }
};

static int read_device_config(uint16_t vid, uint16_t pid, std::string& file_name, std::string_view path = {},
                              std::string_view serial = {}, size_t requested_layers = default_read_layers) {
    try {
        auto devicePtr = DeviceFactory::enumerate_and_create(vid, pid, path, serial);

        DeviceConfig dc = devicePtr->fetch_device_config(requested_layers);

        DeviceConfigSerDe kcsd (file_name);
        kcsd.serialize_device_config(dc);
    } catch (const std::exception& re) {
        LOG_E("Ошибка операции MacroMate: {}", re.what());
        return -1;
    }

    return 0;
}

static int write_device_config(uint16_t vid, uint16_t pid, std::string& file_name, std::string_view path = {},
                              std::string_view serial = {}) {
    try {
        DeviceConfig dc{};

        DeviceConfigSerDe kcsd (file_name);
        kcsd.deserialize_device_config(dc);

        auto parsing_result = DeviceConfigValuesParser::instance().parse_config(dc);
        auto devicePtr = DeviceFactory::enumerate_and_create(vid, pid, path, serial);
        devicePtr->program_keys(parsing_result);
    } catch (const std::exception& re) {
        LOG_E("Ошибка операции MacroMate: {}", re.what());
        return -1;
    }

    return 0;
}

static int program_led(uint16_t vid, uint16_t pid, uint8_t layer, LedMode mode, LedColor color,
                       std::string_view path = {}, std::string_view serial = {}) {
    try {
        auto devicePtr = DeviceFactory::enumerate_and_create(vid, pid, path, serial);

        devicePtr->program_led(layer, mode, color);
    } catch (const std::exception& re) {
        LOG_E("Ошибка операции MacroMate: {}", re.what());
        return -1;
    }

    return 0;
}
