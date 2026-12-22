#pragma once

#include <algorithm>
#include <cstdint>
#include <format>
#include <stdexcept>
#include <span>
#include <optional>
#include <utility>
#include <vector>

#include "base_device_proto.hpp"
#include "device_config_structs.hpp"
#include "device_layout.hpp"
#include "device_registry.hpp"
#include "device_config_values_parser.hpp"
#include "device_structs.hpp"
#include "device_transport.hpp"
#include "logger.hpp"
#include "operation_progress.hpp"

// Операции завершаются исключением при ошибке; частичный результат
// чтения не возвращается вызывающему коду.
class IDevice {
public:
    virtual ~IDevice() = default;

    virtual const DeviceCapabilities& capabilities() const noexcept = 0;

    virtual DeviceConfig fetch_device_config(size_t requested_layers = default_read_layers, const ProgressCallback& progress = {}) = 0;
    virtual void program_led(uint8_t layer, LedMode mode, LedColor color, const ProgressCallback& progress = {}) = 0;
    virtual void program_keys(KeyConfigLayers& config_keys, const ProgressCallback& progress = {}) = 0;
};

template <typename Protocol, typename TransportType = Transport>
class Device : public IDevice {
public:
    Device(const char* serial_number = nullptr) :
        transport(Protocol::vendor_id, Protocol::product_id, serial_number) {}

    explicit Device(const DeviceInfo& device) :
        transport(checked_device(device)) {}

    // Позволяет тестировать последовательности команд без HID-устройства.
    template <typename... Args>
    explicit Device(std::in_place_t, Args&&... args) :
        transport(std::forward<Args>(args)...) {}

    const DeviceCapabilities& capabilities() const noexcept override {
        return Protocol::capabilities;
    }

    DeviceConfig fetch_device_config(size_t requested_layers = default_read_layers, const ProgressCallback& progress = {}) override {
        if (!capabilities().read_config) {
            throw std::runtime_error("Чтение конфигурации не поддерживается устройством.");
        }
        if (requested_layers == 0 || requested_layers > capabilities().max_layers) {
            throw std::runtime_error("Недопустимое количество слоёв для чтения.");
        }
        require_connected();
        DeviceConfig config{};
        LOG_I("Чтение информации об устройстве {}.", transport.info());
        report_progress(progress, "Определение раскладки");
        fetch_device_type(config.device_type);
        const auto layout = DeviceLayout::from_device_type(config.device_type);
        if (!layout.assignment_count()) {
            throw std::runtime_error("Недопустимое количество назначений устройства.");
        }

        // Таймаут любого запрошенного слоя — ошибка, а не доказательство
        // отсутствия слоя. Частично прочитанный конфиг не возвращается.
        report_progress(progress, "Чтение слоёв", 0, requested_layers);
        for (size_t layer = 1; layer <= requested_layers; ++layer) {
            fetch_device_layer(static_cast<uint8_t>(layer), config, layout);
            report_progress(progress, "Чтение слоёв", layer, requested_layers);
        }
        config.num_layers = static_cast<int>(config.layers.size());
        LOG_I("Информация об устройстве {} прочитана.", transport.info());
        return config;
    }

    void program_led(uint8_t layer, LedMode mode, LedColor color, const ProgressCallback& progress = {}) override {
        if (!capabilities().led) {
            throw std::runtime_error("Управление подсветкой не поддерживается устройством.");
        }
        require_connected();
        validate_layer(layer);
        std::vector<DevicePacket> packets;
        if (auto start = Protocol::make_start_led_packet(layer)) {
            packets.push_back(*start);
        }
        packets.push_back(Protocol::make_set_led_packet(layer, mode, color));
        packets.push_back(Protocol::make_end_led_packet());
        send_packets(packets, "Программирование подсветки", progress);
    }

    void program_keys(KeyConfigLayers& config_layers, const ProgressCallback& progress = {}) override {
        if (!capabilities().write_config) {
            throw std::runtime_error("Запись конфигурации не поддерживается устройством.");
        }
        require_connected();
        if (config_layers.empty() || config_layers.size() > capabilities().max_layers) {
            throw std::runtime_error("Недопустимое количество слоёв конфигурации.");
        }

        // Все пакеты (включая команды завершения) формируются до первой
        // HID-записи. Некорректный макрос не приведёт к частичной записи.
        report_progress(progress, "Проверка назначений");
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
                std::vector<DevicePacket> commands;
                try {
                    commands = Protocol::make_key_bind_packet(key, layer);
                } catch (const std::exception& e) {
                    throw std::runtime_error("Слой " + std::to_string(layer) +
                        ", клавиша " + std::to_string(key.key_id) + ": " + e.what());
                }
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
        send_packets(packets, "Запись HID-пакетов", progress);
    }

private:
    void send_packets(const std::vector<DevicePacket>& packets, std::string_view stage,
                      const ProgressCallback& progress) {
        report_progress(progress, stage, 0, packets.size());
        for (size_t i = 0; i < packets.size(); ++i) {
            try {
                send_packet(packets[i]);
            } catch (const std::exception& e) {
                throw std::runtime_error("Запись пакета " + std::to_string(i + 1) +
                    " из " + std::to_string(packets.size()) +
                    " не завершена; устройство могло быть частично изменено: " + e.what());
            }
            report_progress(progress, stage, i + 1, packets.size());
        }
    }

    static const DeviceInfo& checked_device(const DeviceInfo& info) {
        if (info.vendor_id != Protocol::descriptor.vendor_id ||
            info.product_id != Protocol::descriptor.product_id) {
            throw std::runtime_error("VID/PID устройства не соответствуют протоколу.");
        }
        return info;
    }

    void require_connected() {
        if (!transport.connected()) {
            throw std::runtime_error("Устройство не подключено: " + transport.info());
        }
    }

    static void validate_layer(uint8_t layer) {
        if (layer == 0 || layer > Protocol::capabilities.max_layers) {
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
        const int size = receive(response);
        Protocol::parse_device_type_response(
            std::span<const uint8_t>(response, static_cast<size_t>(size)), device_type);
    }

    // Количество ожидаемых назначений известно из типа устройства.
    // Данные могут поступать с паузами; до полного ответа допускаем
    // три последовательных таймаута по 50 мс без повторной отправки команды.
    void fetch_device_layer(uint8_t layer, DeviceConfig& config, const DeviceLayout& layout) {
        auto command = Protocol::make_read_config_packet(config.device_type, layer);
        if (!command) {
            throw std::runtime_error("Чтение конфигурации не поддерживается этим протоколом.");
        }
        send_packet(*command);

        const auto expected = layout.assignment_count();
        // A report may arrive out of order. Its key ID is authoritative.
        std::vector<std::optional<std::string>> keys(expected);
        size_t received_keys = 0;
        uint8_t response[Transport::response_max_size]{};
        constexpr size_t max_consecutive_timeouts = 3;
        size_t consecutive_timeouts = 0;
        for (;;) {
            const int size = receive(response);
            if (size == 0) {
                if (received_keys == expected) {
                    // Один тихий интервал после полного набора позволяет
                    // обнаружить лишние отчёты до начала следующего слоя.
                    break;
                }
                if (++consecutive_timeouts >= max_consecutive_timeouts) {
                    throw std::runtime_error(std::format(
                        "Таймаут чтения слоя {}: получено {} из {} назначений.",
                        layer, received_keys, expected));
                }
                continue;
            }
            consecutive_timeouts = 0;
            auto mapping = Protocol::decode_read_config_response(
                std::span<const uint8_t>(response, static_cast<size_t>(size)));
            if (mapping.layer != layer || mapping.key_id == 0 || mapping.key_id > expected) {
                throw std::runtime_error("Ответ относится к другому слою или клавише.");
            }
            auto& slot = keys[mapping.key_id - 1];
            if (slot.has_value()) {
                throw std::runtime_error("Повторное назначение клавиши в HID-ответе.");
            }
            slot = mapping.value.empty()
                ? std::string(clear_binding_token)
                : std::move(mapping.value);
            ++received_keys;
        }
        // The loop exits only after receiving every unique expected ID.
        Layer result{};
        for (size_t i = 0; i < layout.button_count(); ++i) {
            result.buttons.values.push_back(std::move(*keys[layout.button_id(i) - 1]));
        }
        for (size_t i = 0; i < layout.encoder_count(); ++i) {
            const auto ids = layout.encoder_ids(i);
            result.knobs.push_back(Knob{
                .ccw = std::move(*keys[ids.ccw - 1]),
                .press = std::move(*keys[ids.press - 1]),
                .cw = std::move(*keys[ids.cw - 1])
            });
        }
        config.layers.push_back(std::move(result));
    }

    TransportType transport;
};
