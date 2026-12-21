#pragma once

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <utility>
#include <vector>

#include "base_device_proto.hpp"
#include "device_config_structs.hpp"
#include "device_config_values_parser.hpp"
#include "device_structs.hpp"
#include "device_transport.hpp"
#include "logger.hpp"

// Операции завершаются исключением при ошибке; частичный результат
// чтения не возвращается вызывающему коду.
class IDevice {
public:
    virtual ~IDevice() = default;

    virtual DeviceConfig fetch_device_config() = 0;
    virtual void program_led(uint8_t layer, LedMode mode, LedColor color) = 0;
    virtual void program_keys(KeyConfigLayers& config_keys) = 0;
};

template <typename Protocol, typename TransportType = Transport>
class Device : public IDevice {
public:
    Device(char* serial_number = nullptr) :
        transport(Protocol::vendor_id, Protocol::product_id, serial_number) {}

    // Позволяет тестировать последовательности команд без HID-устройства.
    template <typename... Args>
    explicit Device(std::in_place_t, Args&&... args) :
        transport(std::forward<Args>(args)...) {}

    DeviceConfig fetch_device_config() override {
        require_connected();
        DeviceConfig config{};
        LOG_I("Чтение информации об устройстве {}.", transport.info());
        fetch_device_type(config.device_type);

        // Протоколы описывают слои 1..3. Счётчик не должен переполняться.
        for (size_t layer = 1; layer <= Protocol::max_layers; ++layer) {
            if (!fetch_device_layer(static_cast<uint8_t>(layer), config)) {
                if (layer == 1) {
                    throw std::runtime_error("Не получена конфигурация первого слоя.");
                }
                break;
            }
        }
        config.num_layers = static_cast<int>(config.layers.size());
        LOG_I("Информация об устройстве {} прочитана.", transport.info());
        return config;
    }

    void program_led(uint8_t layer, LedMode mode, LedColor color) override {
        require_connected();
        validate_layer(layer);
        send_optional(Protocol::make_start_led_packet(layer));
        send_packet(Protocol::make_set_led_packet(layer, mode, color));
        send_packet(Protocol::make_end_led_packet());
    }

    void program_keys(KeyConfigLayers& config_layers) override {
        require_connected();
        if (config_layers.empty() || config_layers.size() > Protocol::max_layers) {
            throw std::runtime_error("Недопустимое количество слоёв конфигурации.");
        }

        // Все пакеты (включая команды завершения) формируются до первой
        // HID-записи. Некорректный макрос не приведёт к частичной записи.
        std::vector<DevicePacket> packets;
        bool has_bindings = false;
        for (size_t idx = 0; idx < config_layers.size(); ++idx) {
            const auto layer = static_cast<uint8_t>(idx + 1);
            auto& keys = config_layers[idx];
            if (keys.empty()) {
                continue;
            }

            if (auto start = Protocol::make_start_key_bind_packet(layer)) {
                packets.push_back(*start);
            }
            for (auto& key : keys) {
                auto commands = Protocol::make_key_bind_packet(key, layer);
                if (commands.empty()) {
                    throw std::runtime_error("Не удалось сформировать пакет назначения клавиши.");
                }
                has_bindings = true;
                packets.insert(packets.end(), commands.begin(), commands.end());
            }
            auto end = Protocol::make_end_key_bind_packets();
            packets.insert(packets.end(), end.begin(), end.end());
        }
        if (!has_bindings) {
            throw std::runtime_error("Нет назначений для программирования.");
        }
        for (const auto& packet : packets) {
            send_packet(packet);
        }
    }

private:
    void require_connected() {
        if (!transport.connected()) {
            throw std::runtime_error("Устройство не подключено: " + transport.info());
        }
    }

    static void validate_layer(uint8_t layer) {
        if (layer == 0 || layer > Protocol::max_layers) {
            throw std::runtime_error("Недопустимый номер слоя.");
        }
    }

    void send_packet(const DevicePacket& packet) {
        require_connected();
        const int sent = transport.send(packet.data(), packet.size());
        if (sent < 0) {
            throw std::runtime_error("Ошибка записи HID-отчёта.");
        }
        if (sent != static_cast<int>(packet.size())) {
            throw std::runtime_error("Неполная запись HID-отчёта.");
        }
    }

    void send_optional(const OptionalDevicePacket& packet) {
        if (packet) {
            send_packet(*packet);
        }
    }

    int receive(uint8_t* response) {
        const int size = transport.receive(response);
        if (size < 0 || size > Transport::response_max_size) {
            throw std::runtime_error("Ошибка чтения HID-отчёта.");
        }
        return size;
    }

    void fetch_device_type(DeviceType& device_type) {
        auto command = Protocol::make_device_type_packet();
        if (!command) {
            throw std::runtime_error("Чтение конфигурации не поддерживается этим протоколом.");
        }
        send_packet(*command);

        uint8_t response[Transport::response_max_size]{};
        if (receive(response) < 4) {
            throw std::runtime_error("Не получен полный ответ о типе устройства.");
        }
        Protocol::parse_device_type_response(response, device_type);
        const int count = device_type.num_keys + 3 * device_type.num_encoders;
        if (count <= 0 || count > 255) {
            throw std::runtime_error("Недопустимое количество назначений устройства.");
        }
    }

    // false: устройство не прислало назначений для слоя (существующая
    // эвристика обнаружения конца списка слоёв); ошибки не маскируются.
    bool fetch_device_layer(uint8_t layer, DeviceConfig& config) {
        auto command = Protocol::make_read_config_packet(config.device_type, layer);
        if (!command) {
            throw std::runtime_error("Чтение конфигурации не поддерживается этим протоколом.");
        }
        send_packet(*command);

        const auto expected = static_cast<size_t>(
            config.device_type.num_keys + 3 * config.device_type.num_encoders);
        std::vector<std::string> keys;
        keys.reserve(expected);
        uint8_t response[Transport::response_max_size]{};
        while (const int size = receive(response)) {
            if (keys.size() >= expected) {
                throw std::runtime_error("Получено слишком много назначений слоя.");
            }
            std::string value;
            Protocol::parse_read_config_response(response, size, value);
            keys.push_back(std::move(value));
        }
        if (keys.empty()) {
            return false;
        }
        if (keys.size() != expected) {
            throw std::runtime_error("Получена неполная конфигурация слоя.");
        }

        Layer result{};
        const auto num_keys = static_cast<size_t>(config.device_type.num_keys);
        for (size_t i = 0; i < num_keys; ++i) {
            result.buttons.values.push_back(std::move(keys[i]));
        }
        for (size_t i = num_keys; i < keys.size(); i += 3) {
            result.knobs.push_back(Knob{
                .ccw = std::move(keys[i]),
                .press = std::move(keys[i + 1]),
                .cw = std::move(keys[i + 2])
            });
        }
        if (config.device_type.num_keys == 12 && config.device_type.num_encoders == 4) {
            // Порядок ответа 4,1,2,3 преобразуется в логический 1,2,3,4.
            std::rotate(result.knobs.begin(), result.knobs.begin() + 1, result.knobs.end());
        }
        config.layers.push_back(std::move(result));
        return true;
    }

    TransportType transport;
};
