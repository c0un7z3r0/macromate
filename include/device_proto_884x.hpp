#pragma once

#include <cstdint>
#include <stddef.h>
#include <string>
#include <cstring>
#include <algorithm>

#include "base_device_proto.hpp"
#include "device_config_structs.hpp"
#include "device_config_values_parser.hpp"
#include "device_structs.hpp"
#include "logger.hpp"

class Protocol_8840 : BaseDeviceProto {
    public:
        static constexpr uint8_t max_layers = 3;
        static constexpr uint16_t vendor_id = 0x1189;
        static constexpr uint16_t product_id = 0x8840;

        static constexpr uint8_t device_type[] = {
            0x03, 0xfb, 0xfb, 0xfb, 0x02, 0x06, 0x2c, 0xd0, 0x80, 0x00, 0xdc, 0xcf, 0x80, 0x00,
            0xcc, 0xd2, 0x21, 0x01, 0xe0, 0xcf, 0x80, 0x00, 0x2c, 0xd0, 0x80, 0x00, 0x00, 0x00,
            0x00, 0x00, 0xd0, 0x0d, 0x48, 0x00, 0xfc, 0xcf, 0x80, 0x00, 0xc0, 0x61, 0xbc, 0x06,
            0x38, 0xd0, 0x80, 0x00, 0x70, 0xf5, 0x1e, 0x62, 0x98, 0xda, 0x11, 0x62, 0x0c, 0x80,
            0x00, 0x00, 0x48, 0x09, 0x00, 0x06, 0xff, 0xff, 0xff,
        };

        static constexpr uint8_t read_config[] = {
            // 0x03, 0xfa, keys(2), encoders(3), layer(4)
            0x03, 0xfa, 0x00, 0x00, 0x00, 0x06, 0x00, 0xcc, 0x80, 0x00, 0xc0, 0xcc, 0x80,
            0x00, 0x7c, 0xf2, 0x02, 0x69, 0x00, 0x00, 0x00, 0x00, 0x4d, 0x00, 0x14, 0x06, 0xc0,
            0xcc, 0x80, 0x00, 0x49, 0x01, 0x00, 0x00, 0x06, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0xb0, 0xcc, 0x80, 0x00, 0x40, 0xcd, 0x80, 0x00, 0x88, 0x05, 0x00, 0x06, 0xc0,
            0x0a, 0x10, 0x06, 0xe0, 0xcc, 0x80, 0x00, 0xc7, 0xb6, 0x48,
        };

        static constexpr uint8_t set_led[] = {
            // 0x03, 0xfe, 0xb0, layer[1..3], 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, code
            0x03, 0xfe, 0xb0, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00
        };

        static constexpr uint8_t end_led[] = {
            0x03, 0xfd, 0xfe, 0xff
        };

        static constexpr uint8_t key_bind[] = {
            // keyboard:    0x03, 0xfe, key_id, layer[1..3], type of expansion(1), 0x00, 0x00, 0x00, 0x00, 0x00, length of expansion, [modifiers, code], ...
            // media:       0x03, 0xfe, key_id, layer[1..3], type of expansion(2), 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,                low,        high
            // mouse move:  0x03, 0xfe, key_id, layer[1..3], type of expansion(3), 0x00, 0x00, 0x00, 0x00, 0x00, 0x05,                modifiers,  0x00,                x,                     y
            // mouse drag:  0x03, 0xfe, key_id, layer[1..3], type of expansion(3), 0x00, 0x00, 0x00, 0x00, 0x00, 0x05,                modifiers,  buttons,             x,                     y
            // mouse click: 0x03, 0xfe, key_id, layer[1..3], type of expansion(3), 0x00, 0x00, 0x00, 0x00, 0x00, 0x01,                modifiers,  buttons
            // mouse wheel: 0x03, 0xfe, key_id, layer[1..3], type of expansion(3), 0x00, 0x00, 0x00, 0x00, 0x00, 0x03,                modifiers,  0x00,                0x00,                  0x00, wheel delta
            0x03, 0xfe, 0x00, 0x00, 0x00
        };

        static constexpr uint8_t end_key_bind_sequence_1_3[] = {
            0x03, 0xaa, 0xaa
        };

        static constexpr uint8_t end_key_bind_sequence_2[] = {
            0x03, 0xfd, 0xfe, 0xff
        };

        static OptionalDevicePacket make_device_type_packet() {
            return get_packet(device_type);
        }

        static void parse_device_type_response(const uint8_t* response, DeviceType& device_type) {
            device_type.num_keys = response[2];
            device_type.num_encoders = response[3];
            LOG_D("Разбор типа устройства: клавиши {} энкодеры {}", device_type.num_keys, device_type.num_encoders);
        }

        static OptionalDevicePacket make_read_config_packet(DeviceType& device_type, uint8_t layer) {
            auto packet = get_packet(read_config);
            packet[2] = device_type.num_keys;
            packet[3] = device_type.num_encoders;
            packet[4] = layer;
            if (packet[2] == 12 && packet[3] == 4) {
                packet[2] = 15;
                packet[3] = 3;
            }
            return packet;
        }

        static void parse_read_config_response(const uint8_t* response, size_t size, std::string& key_value) {
            if (size < 65) {
                throw std::runtime_error("Слишком короткий ответ чтения конфигурации.");
            }
            const KeyMappingResponseData* data = reinterpret_cast<const KeyMappingResponseData*>(response);

            KeyMappingWrapper wrapper { data };
            int delay = wrapper.delay();

            LOG_D("Пакет ответа на чтение конфигурации. Слой: {}; номер клавиши: {}; тип клавиши: {}; задержка: {}",
                static_cast<int>(data->layer_num), static_cast<int>(data->key_num),
                magic_enum::enum_name(static_cast<KeyType>(data->key_type)),
                wrapper.delay());

            if (delay > 0) {
                key_value.append("{delay(");
                key_value.append(std::to_string(delay));
                key_value.append(")}");
            }

            switch (static_cast<KeyType>(data->key_type)) {
            case KeyType::WellKnownKey:
                for (auto kmc : wrapper.well_known_key_data()->keys) {
                    if (!kmc.empty()) {
                        kmc.appendTo(key_value);
                        key_value.append(",");
                    }
                }
                break;

            case KeyType::MultimediaKey:
                wrapper.multimedia_key_data()->append_to(key_value);
                key_value.append(",");
                break;

            case KeyType::Mouse:
                wrapper.mouse_data()->append_to(key_value);
                key_value.append(",");
                break;
            }

            if (!key_value.empty() && key_value.back() == ',') {
                key_value.pop_back();
            }
        }

        static OptionalDevicePacket make_start_led_packet(uint8_t layer) {
            // Для 0x884x этот пакет не нужен
            return std::nullopt;
        }

        static DevicePacket make_set_led_packet(uint8_t layer, LedMode mode, LedColor color) {
            // Нативные режимы:
            // 0:off; 1:backlight, 2-3:shocks, 4:press, 5:white backlight
            // Поэтому, вот так:
            uint8_t code;
            if (mode == LedMode::Backlight && color == LedColor::White) {
                code = 5;
            } else {
                if (color == LedColor::White) {
                    LOG_W("Цвет 'white' недопустим для любого режима кроме 'backlight'. Будет выбран 'cyan' как самый визуально близкий.");
                    color = LedColor::Cyan;
                }
                code = (static_cast<uint8_t>(color) << 4) | static_cast<uint8_t>(mode);
            }

            auto packet = get_packet(set_led);
            packet[3] = layer;
            packet[12] = code;
            return packet;
        }

        static DevicePacket make_end_led_packet() {
            return get_packet(end_led);
        }

        static OptionalDevicePacket make_start_key_bind_packet(uint8_t layer) {
            // Для 0x884x этот пакет не нужен
            return std::nullopt;
        }

        static std::vector<DevicePacket> make_key_bind_packet(KeyConfigObject& object, uint8_t layer) {
            // keyboard:    0x03, 0xfe, key_id, layer[1..3], type of expansion(1), 0x00, 0x00, 0x00, 0x00, 0x00, length of expansion, [modifiers, code], ...
            // media:       0x03, 0xfe, key_id, layer[1..3], type of expansion(2), 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,                low,        high
            // mouse move:  0x03, 0xfe, key_id, layer[1..3], type of expansion(3), 0x00, 0x00, 0x00, 0x00, 0x00, 0x05,                modifiers,  0x00,                x,                     y
            // mouse drag:  0x03, 0xfe, key_id, layer[1..3], type of expansion(3), 0x00, 0x00, 0x00, 0x00, 0x00, 0x05,                modifiers,  buttons,             x,                     y
            // mouse click: 0x03, 0xfe, key_id, layer[1..3], type of expansion(3), 0x00, 0x00, 0x00, 0x00, 0x00, 0x01,                modifiers,  buttons
            // mouse wheel: 0x03, 0xfe, key_id, layer[1..3], type of expansion(3), 0x00, 0x00, 0x00, 0x00, 0x00, 0x03,                modifiers,  0x00,                0x00,                  0x00, wheel delta
            
            std::vector<DevicePacket> result;
            const auto count = object.keys.size();
            // Проверяем исходный размер до сужения до uint8_t.
            validate_key_config(object, layer, max_layers, 18);
            const auto exp_len = static_cast<uint8_t>(count);
            const bool keyboard = is_keyboard_action(object.keys.front().type);
            if ((!keyboard && count != 1) ||
                (keyboard && !std::all_of(object.keys.begin(), object.keys.end(),
                    [](const auto& key) { return is_keyboard_action(key.type); }))) {
                throw std::runtime_error("Протокол 884x не поддерживает такую последовательность макроса.");
            }
            result.reserve(1);
            auto packet = get_packet(key_bind);
            // Базовая инициализация пакета
            const auto& base_key = object.keys.front();
            packet[2] = object.key_id;
            packet[3] = layer;
            switch (base_key.type) {
            case KeyConfigSubObjectType::UNKNOWN_TYPE:
            default:
                break;
            case KeyConfigSubObjectType::MODIFIER:
            case KeyConfigSubObjectType::KEYBOARD:
                packet[4] = static_cast<uint8_t>(KeyType::WellKnownKey);
                packet[10] = exp_len;
                // Далее в цикле ниже...
                break;
            case KeyConfigSubObjectType::DRAG:
                packet[4] = static_cast<uint8_t>(KeyType::Mouse);
                packet[10] = 0x05;
                packet[11] = base_key.modifier;
                packet[12] = base_key.click_codes;
                packet[13] = static_cast<int8_t>(base_key.num1);
                packet[14] = static_cast<int8_t>(base_key.num2);
                break;
            case KeyConfigSubObjectType::MOVE:
                packet[4] = static_cast<uint8_t>(KeyType::Mouse);
                packet[10] = 0x05;
                packet[11] = base_key.modifier;
                packet[13] = static_cast<int8_t>(base_key.num1);
                packet[14] = static_cast<int8_t>(base_key.num2);
            case KeyConfigSubObjectType::CLICK:
                packet[4] = static_cast<uint8_t>(KeyType::Mouse);
                packet[10] = 0x01;
                packet[11] = base_key.modifier;
                packet[12] = base_key.click_codes;
                break;
            case KeyConfigSubObjectType::WHEEL:
                packet[4] = static_cast<uint8_t>(KeyType::Mouse);
                packet[10] = 0x03;
                packet[11] = base_key.modifier;
                packet[15] = static_cast<int8_t>(base_key.num1);
                break;
            case KeyConfigSubObjectType::MULTIMEDIA:
                packet[4] = static_cast<uint8_t>(KeyType::MultimediaKey);
                uint16_t* media_code = reinterpret_cast<uint16_t*>(&packet[11]);
                *media_code = base_key.multimedia;
                break;
            }

            if (packet[4] == static_cast<uint8_t>(KeyType::WellKnownKey)) {
                size_t packet_idx = 11; // С этого номера в рамках пакета начинается запись макроса
                for (auto key : object.keys) {
                    packet[packet_idx] = key.modifier;
                    packet[packet_idx + 1] = key.keyboard;
                    packet_idx += 2;
                }
            }

            result.emplace_back(packet);

            return result;
        }

        static std::vector<DevicePacket> make_end_key_bind_packets() {
            return make_packet_sequence(
                end_key_bind_sequence_1_3, 
                end_key_bind_sequence_2, 
                end_key_bind_sequence_1_3
            );
        }
};

struct Protocol_8842 : Protocol_8840 {
    public:
        static constexpr uint16_t vendor_id = 0x1189;
        static constexpr uint16_t product_id = 0x8842;

        static constexpr uint8_t device_type[] = {
            0x03, 0xfb, 0xfb, 0xfb, 0x1f, 0x02, 0x3c, 0xd0, 0x80, 0x00, 0xec, 0xcf, 0x80, 0x00,
            0xcc, 0xd2, 0x9b, 0x00, 0xf0, 0xcf, 0x80, 0x00, 0x3c, 0xd0, 0x80, 0x00, 0x56, 0x83,
            0xd2, 0x7b, 0xd0, 0x0d, 0x48, 0x00, 0x0c, 0xd0, 0x80, 0x00, 0xa8, 0x3d, 0x34, 0x02,
            0x48, 0xd0, 0x80, 0x00, 0x70, 0xf5, 0x1e, 0x62, 0x98, 0xda, 0x11, 0x62, 0x0c, 0x80,
            0x00, 0x00, 0x00, 0x82, 0x26, 0x02, 0xff, 0xff, 0xff,
        };

        static constexpr uint8_t read_config[] = {
            // 0x03, 0xfa, keys(2), encoders(3), layer(4)
            0x03, 0xfa, 0x00, 0x00, 0x00, 0x02, 0xe0, 0xcb, 0x80, 0x00, 0xa0, 0xcc, 0x80,
            0x00, 0x7c, 0xf2, 0x02, 0x69, 0x00, 0x00, 0x00, 0x00, 0x4d, 0x00, 0x2c, 0x02, 0xa0,
            0xcc, 0x80, 0x00, 0xe8, 0x00, 0x00, 0x00, 0xb9, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x90, 0xcc, 0x80, 0x00, 0x20, 0xcd, 0x80, 0x00, 0xc0, 0x84, 0x26, 0x02, 0xa0,
            0x62, 0x2f, 0x02, 0xc0, 0xcc, 0x80, 0x00, 0xc7, 0xb6, 0xc2,
        };
};
