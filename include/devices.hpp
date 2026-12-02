#pragma once

#include <cstdint>
#include <stdexcept>

#include "base_device.hpp"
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
    static std::unique_ptr<IDevice> create(uint16_t vid, uint16_t pid, char* serial_number = nullptr) {
        if (vid == 0x1189) {
            switch (pid) {
                case Protocol_8840::product_id:
                    return std::make_unique<Device_8840>(serial_number);

                case Protocol_8842::product_id:
                    return std::make_unique<Device_8842>(serial_number);

                case Protocol_8890::product_id:
                    return std::make_unique<Device_8890>(serial_number);
            }
        }
        throw std::runtime_error("Неподдержииваемое либо отсутствующее устройство");
    }

    static std::unique_ptr<IDevice> enumerate_and_create(uint16_t vid, uint16_t pid) {
        if (!vid || !pid) {
            LOG_I("При подключении не были заданы VID&PID.");
            auto devices = Transport::enumerate_acceptable_devices(vid, pid);
            if (devices.has_value() && devices->size() > 0) {
                auto device = devices.value().begin()->first;
                if (devices->size() > 1) {
                    LOG_W("Подходящих устройств больше одного.");
                }
                LOG_I("Будет выполнено подключение к {} SN:{}.",
                    Transport::info(device.vendor_id, device.product_id), device.serial_number);
                return create(device.vendor_id, device.product_id, device.serial_number.data());
            }
        }
        return create(vid, pid);
    }

    static std::map<DeviceInfo, std::string> enumerate_devices() {
        auto result = Transport::enumerate_acceptable_devices();
        if (result.has_value()) {
            return result.value();
        }
        throw std::runtime_error("Ошибка при иинициализации HIDAPI");
    }
};

static int read_device_config(uint16_t vid, uint16_t pid, std::string& file_name) {
    try {
        auto devicePtr = DeviceFactory::enumerate_and_create(vid, pid);

        DeviceConfig dc = devicePtr->fetch_device_config();

        DeviceConfigSerDe kcsd (file_name);
        kcsd.serialize_device_config(dc);
    } catch (std::runtime_error& re) {
        LOG_E("При подключении к устройству произошла ошибка: {}", re.what());
        return -1;
    }

    return 0;
}

static int write_device_config(uint16_t vid, uint16_t pid, std::string& file_name) {
    try {
        auto devicePtr = DeviceFactory::enumerate_and_create(vid, pid);

        DeviceConfig dc{};

        DeviceConfigSerDe kcsd (file_name);
        kcsd.deserialize_device_config(dc);

        auto parsing_result = DeviceConfigValuesParser::instance().parse_config(dc);
        devicePtr->program_keys(parsing_result);
    } catch (std::runtime_error& re) {
        LOG_E("При подключении к устройству произошла ошибка: {}", re.what());
        return -1;
    }

    return 0;
}

static int program_led(uint16_t vid, uint16_t pid, uint8_t layer, LedMode mode, LedColor color) {
    try {
        auto devicePtr = DeviceFactory::enumerate_and_create(vid, pid);

        devicePtr->program_led(layer, mode, color);
    } catch (std::runtime_error& re) {
        LOG_E("При подключении к устройству произошла ошибка: {}", re.what());
        return -1;
    }

    return 0;
}
