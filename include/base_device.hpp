#pragma once

#include <cstdint>

#include "device_config_structs.hpp"
#include "device_config_values_parser.hpp"
#include "device_structs.hpp"
#include "device_transport.hpp"
#include "logger.hpp"

class IDevice {
public:
    virtual ~IDevice() = default;

    virtual DeviceConfig fetch_device_config() = 0;

    virtual void program_led(uint8_t layer, LedMode mode, LedColor color) = 0;

    virtual void program_keys(KeyConfigLayers& config_keys) = 0;
};

template <typename Protocol>
class Device : public IDevice {
public:
    Device(char* serial_number = nullptr) :
        transport(Protocol::vendor_id, Protocol::product_id, serial_number) {}

    DeviceConfig fetch_device_config() {
        DeviceConfig config{};
        LOG_I("Чтение информации об устройстве {}.", transport.info());
        if (!transport.connected()) {
            LOG_E("Невозможно выполнить команду опроса типа устройства, так как подключение к устройству неактивно.");
        } else {
            fetch_device_type(config.device_type);
            config.num_layers = 255; // Временное значение, которое будет изменено при опросе устройства
            for (uint8_t layer_num = 1; layer_num <= config.num_layers; layer_num++) {
                LOG_D("Чтение конфигурации слоя {}", static_cast<int>(layer_num));
                fetch_device_layer(layer_num, config);
            }
            LOG_I("Информация об устройстве {} прочитана.", transport.info());
            LOG_I("Количество клавиш: {}; количество энкодеров: {}.", config.device_type.num_keys, config.device_type.num_encoders);
        }
        return config;
    }

    void program_led(uint8_t layer, LedMode mode, LedColor color) {
        auto start_command = Protocol::make_start_led_packet(layer);

        if (start_command.empty()) {
            LOG_D("Команда начала транзакции конфигурирования LED не будет выполнена для устройства {}.", transport.info());
        } else {
            int res = transport.send(start_command.data(), start_command.size());

            if (res < 0) {
                LOG_E("Невозможно выполнить команду начала транзакции конфигурирования LED, так как подключение к устройству было неожиданно закрыто.");
                return;
            }
    
            if (res == 0) {
                LOG_W("В результате выполнения команды начала транзакции конфигурирования LED на устройство было отправлено 0 байт. Возможно, устройство занято.");
                return;
            }
        }

        auto set_command = Protocol::make_set_led_packet(layer, mode, color);

        if (set_command.empty()) {
            LOG_D("Команда конфигурирования LED не будет выполнена для устройства {}.", transport.info());
        } else {
            int res = transport.send(set_command.data(), set_command.size());

            if (res < 0) {
                LOG_E("Невозможно выполнить команду конфигурирования LED, так как подключение к устройству было неожиданно закрыто.");
                return;
            }
    
            if (res == 0) {
                LOG_W("В результате выполнения команды конфигурирования LED на устройство было отправлено 0 байт. Возможно, устройство занято.");
                return;
            }
        }

        auto end_command = Protocol::make_end_led_packet();

        if (end_command.empty()) {
            LOG_D("Команда завершения транзакции конфигурирования LED не будет выполнена для устройства {}.", transport.info());
        } else {
            int res = transport.send(end_command.data(), end_command.size());

            if (res < 0) {
                LOG_E("Невозможно выполнить команду завершения транзакции конфигурирования LED, так как подключение к устройству было неожиданно закрыто.");
                return;
            }
    
            if (res == 0) {
                LOG_W("В результате выполнения команды завершения транзакции конфигурирования LED на устройство было отправлено 0 байт. Возможно, устройство занято.");
                return;
            }
        }
    }

    void program_keys(KeyConfigLayers& config_layers) {
        for (size_t idx = 0; idx < config_layers.size(); ++idx) {
            uint8_t layer = idx + 1;
            auto start_key_bind_command = Protocol::make_start_key_bind_packet(layer);

            if (start_key_bind_command.empty()) {
                LOG_D("Команда начала транзакции конфигурирования клавиш не будет выполнена для устройства {}.", transport.info());
            } else {
                int res = transport.send(start_key_bind_command.data(), start_key_bind_command.size());
    
                if (res < 0) {
                    LOG_E("Невозможно выполнить команду начала транзакции конфигурирования клавиш, так как подключение к устройству было неожиданно закрыто.");
                    return;
                }
        
                if (res == 0) {
                    LOG_W("В результате выполнения команды начала транзакции конфигурирования клавиш на устройство было отправлено 0 байт. Возможно, устройство занято.");
                    return;
                }
            }

            auto config_keys = config_layers[idx];
    
            for (auto config_key : config_keys) {
                auto key_bind_commands_vector = Protocol::make_key_bind_packet(config_key, layer);
    
                if (key_bind_commands_vector.empty()) {
                    LOG_D("Команда записи значения клавиши не будет выполнена для устройства {}.", transport.info());
                } else {
                    for (auto command : key_bind_commands_vector) {
                        int res = transport.send(command.data(), command.size());
    
                        if (res < 0) {
                            LOG_E("Невозможно выполнить команду записи значения клавиши, так как подключение к устройству было неожиданно закрыто.");
                            return;
                        }
                
                        if (res == 0) {
                            LOG_W("В результате выполнения команды записи значения клавиши на устройство было отправлено 0 байт. Возможно, устройство занято.");
                            return;
                        }
                    }
                }
            }
    
            auto end_commands_vector = Protocol::make_end_key_bind_packets();
    
            if (end_commands_vector.empty()) {
                LOG_D("Команда завершения транзакции конфигурирования клавиш не будет выполнена для устройства {}.", transport.info());
            } else {
                for (auto command : end_commands_vector) {
                    int res = transport.send(command.data(), command.size());
    
                    if (res < 0) {
                        LOG_E("Невозможно выполнить команду завершения транзакции конфигурирования клавиш, так как подключение к устройству было неожиданно закрыто.");
                        return;
                    }
            
                    if (res == 0) {
                        LOG_W("В результате выполнения команды завершения транзакции конфигурирования клавиш на устройство было отправлено 0 байт. Возможно, устройство занято.");
                        return;
                    }
                }
            }
        }
    }
private:
    void fetch_device_type(DeviceType& device_type) {
        auto device_type_command = Protocol::make_device_type_packet();

        if (device_type_command.empty()) {
            LOG_W("Команда опроса типа устройства не будет выполнена для устройства {}. Возможна она не поддерживается.", transport.info());
        } else {
            int res = transport.send(device_type_command.data(), device_type_command.size());

            if (res < 0) {
                LOG_E("Невозможно выполнить команду опроса типа устройства, так как подключение к устройству было неожиданно закрыто.");
                return;
            }
    
            if (res == 0) {
                LOG_W("В результате выполнения команды опроса типа устройства на устройство было отправлено 0 байт. Возможно, устройство занято.");
                return;
            }

            uint8_t response[Transport::response_max_size];

            res = transport.receive(response);
    
            if (res < 0) {
                LOG_E("Невозможно получить результаты выполнения команды опроса типа устройства, так как подключение к устройству было неожиданно закрыто.");
                return;
            }
    
            if (res == 0) {
                LOG_D("Устройство окончило передачу результатов выполнения команды опроса типа устройства.");
                return;
            }
    
            Protocol::parse_device_type_response(response, device_type);
        }
    }

    void fetch_device_layer(uint8_t layer, DeviceConfig& config) {
        auto read_config_command = Protocol::make_read_config_packet(config.device_type, layer);

        if (read_config_command.empty()) {
            LOG_W("Команда чтения конфигурации не будет выполнена для устройства {}. Возможна она не поддерживается.", transport.info());
        } else {
            int res = transport.send(read_config_command.data(), read_config_command.size());

            if (res < 0) {
                LOG_E("Невозможно выполнить команду чтения конфигурации, так как подключение к устройству было неожиданно закрыто.");
                return;
            }

            if (res == 0) {
                LOG_W("В результате выполнения команды чтения конфигурации на устройство было отправлено 0 байт. Возможно, устройство занято.");
                return;
            }

            uint8_t response[Transport::response_max_size];

            std::vector<std::string> keys;

            do {
                res = transport.receive(response);

                if (res < 0) {
                    LOG_E("Невозможно получить результаты выполнения команды опроса типа устройства, так как подключение к устройству было неожиданно закрыто.");
                    return;
                }

                if (res == 0) {
                    LOG_D("Устройство окончило передачу результатов выполнения команды чтения конфигурации.");
                    break;
                }

                std::string key_value;

                Protocol::parse_read_config_response(response, res, key_value);
                keys.push_back(key_value);
            } while (res > 0);

            if (keys.empty()) {
                config.num_layers = layer - 1;
                LOG_D("На слое {} текущего устройства отсутствуют элементы. В конфигурационном файле количество слоев принудительно изменено на {}.", static_cast<int>(layer), config.num_layers);
                return;
            }

            LOG_D("На слое {} текущего устройства {} элементов.", static_cast<int>(layer), keys.size());

            if (layer > config.layers.size()) {
                config.layers.resize(layer); // Слои в бинарном дампе нумеруются от 1 до 3, поэтому размер 3 корректен для индексов 0, 1 и 2
            }

            for (int key_num = 0; key_num < config.device_type.num_keys; key_num++) {
                std::string& key_value = keys.at(key_num);

                config.layers[layer - 1].buttons.values.push_back(key_value); // Нумерация от 1 до 3, всё верно
            }

            if (config.device_type.num_keys == 12 && config.device_type.num_encoders == 4) {
                // Энкодеры при чтении с устройства идут в порядке: 4-й, 1-й, 2-й, 3-й

                // 4-й
                int key_num = config.device_type.num_keys;
                Knob knob4 { .ccw = keys.at(key_num),
                            .press = keys.at(key_num + 1),
                            .cw = keys.at(key_num + 2) };

                for (int key_num = config.device_type.num_keys + 3; key_num < keys.size(); key_num += 3) {
                    Knob knob { .ccw = keys.at(key_num),
                                .press = keys.at(key_num + 1),
                                .cw = keys.at(key_num + 2) };
                    config.layers[layer - 1].knobs.push_back(knob);
                }

                config.layers[layer - 1].knobs.push_back(knob4);
            } else {
                for (int key_num = config.device_type.num_keys; key_num < keys.size(); key_num += 3) {
                    Knob knob { .ccw = keys.at(key_num),
                                .press = keys.at(key_num + 1),
                                .cw = keys.at(key_num + 2) };
                    config.layers[layer - 1].knobs.push_back(knob);
                }
            }
        }
    }

    Transport transport;
};
