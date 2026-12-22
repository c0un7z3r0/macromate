#pragma once

#include <cstdint>
#include <stddef.h>
#include <string>
#include <span>
#include <algorithm>

#include "base_device_proto.hpp"
#include "device_config_structs.hpp"
#include "device_registry.hpp"
#include "device_config_values_parser.hpp"
#include "device_structs.hpp"

/// Codec for the 8890 protocol. Configuration reading is not supported.
/// A keyboard sequence begins with a separate zero-modifier/zero-usage
/// reset report at index 0, followed by up to five user steps.
class Protocol_8890 : BaseDeviceProto {
    public:
        static constexpr const auto& descriptor = device_descriptor(DeviceModel::P8890);
        static constexpr const auto& capabilities = descriptor.capabilities;
        static constexpr uint8_t max_layers = capabilities.max_layers;
        static constexpr size_t max_macro_length = capabilities.max_macro_length;
        static constexpr uint16_t vendor_id = descriptor.vendor_id;
        static constexpr uint16_t product_id = descriptor.product_id;

        static constexpr uint8_t start_led[] = {
            // 0x03, 0xa1, layer
            0x03, 0xa1, 0x00
        };

        static constexpr uint8_t set_led[] = {
            // 0x03, 0xb0, 0x18, mode
            0x03, 0xb0, 0x18, 0x00
        };

        static constexpr uint8_t end_led[] = {
            0x03, 0xaa, 0xa1
        };

        static constexpr uint8_t start_key_bind[] = {
            // 0x03, 0xfe, layer, 0x01, 0x01
            0x03, 0xfe, 0x00, 0x01, 0x01
        };

        static constexpr uint8_t key_bind[] = {
            // keyboard:    0x03, key_id, (layer[1..3] << 4) | type of expansion(1), length of expansion, num in expansion list, modifiers, code
            // media:       0x03, key_id, (layer[1..3] << 4) | type of expansion(2), low,                 high
            // mouse move:  0x03, key_id, (layer[1..3] << 4) | type of expansion(3), 0x00,                x,                     y,         0x00,        modifiers
            // mouse drag:  0x03, key_id, (layer[1..3] << 4) | type of expansion(3), buttons,             x,                     y,         0x00,        modifiers
            // mouse click: 0x03, key_id, (layer[1..3] << 4) | type of expansion(3), buttons,             0x00,                  0x00,      0x00,        modifiers
            // mouse wheel: 0x03, key_id, (layer[1..3] << 4) | type of expansion(3), 0x00,                0x00,                  0x00,      wheel delta, modifiers
            0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
        };

        static constexpr uint8_t end_key_bind[] = {
            0x03, 0xaa, 0xaa
        };

        /// No layout query is available for this protocol.
        static OptionalDevicePacket make_device_type_packet() {
            // Configuration readback is not supported by this protocol.
            return std::nullopt;
        }

        /// Unsupported operation; throws std::runtime_error.
        static void parse_device_type_response(std::span<const uint8_t>, DeviceType&) {
            throw std::runtime_error("Configuration readback is not supported by the 8890 protocol.");
        }

        /// No configuration read report is available.
        static OptionalDevicePacket make_read_config_packet(DeviceType& device_type, uint8_t layer) {
            // Configuration readback is not supported by this protocol.
            return std::nullopt;
        }

        /// Unsupported operation; throws std::runtime_error.
        static DecodedKeyMapping decode_read_config_response(std::span<const uint8_t>) {
            throw std::runtime_error("Configuration readback is not supported by the 8890 protocol.");
        }

        /// Unsupported operation; throws std::runtime_error.
        static void parse_read_config_response(const uint8_t*, size_t, std::string&) {
            throw std::runtime_error("Configuration readback is not supported by the 8890 protocol.");
        }

        /// Build the LED start report for a one-based layer.
        static OptionalDevicePacket make_start_led_packet(uint8_t layer) {
            auto packet = get_packet(start_led);
            packet[2] = layer;
            return packet;
        }

        /// Encode the native LED mode; the 8890 does not accept a color field.
        static DevicePacket make_set_led_packet(uint8_t layer, LedMode mode, LedColor color) {
            uint8_t mode_byte = static_cast<uint8_t>(mode);
            if (mode_byte > capabilities.max_native_led_mode) {
                mode_byte = capabilities.max_native_led_mode;
            }
            auto packet = get_packet(set_led);
            packet[3] = mode_byte;
            return packet;
        }

        /// Build the LED completion report.
        static DevicePacket make_end_led_packet() {
            return get_packet(end_led);
        }

        /// Build the binding start report for the layer.
        static OptionalDevicePacket make_start_key_bind_packet(uint8_t layer) {
            auto packet = get_packet(start_key_bind);
            packet[2] = layer;
            return packet;
        }

        /// Encode a binding; keyboard steps follow a protocol-only index-zero reset.
        static std::vector<DevicePacket> make_key_bind_packet(KeyConfigObject& object, uint8_t layer) {
            // keyboard:    0x03, key_id, (layer[1..3] << 4) | type of expansion(1), length of expansion, num in expansion list, modifiers, code
            // media:       0x03, key_id, (layer[1..3] << 4) | type of expansion(2), low,                 high
            // mouse move:  0x03, key_id, (layer[1..3] << 4) | type of expansion(3), 0x00,                x,                     y,         0x00,        modifiers
            // mouse drag:  0x03, key_id, (layer[1..3] << 4) | type of expansion(3), buttons,             x,                     y,         0x00,        modifiers
            // mouse click: 0x03, key_id, (layer[1..3] << 4) | type of expansion(3), buttons,             0x00,                  0x00,      0x00,        modifiers
            // mouse wheel: 0x03, key_id, (layer[1..3] << 4) | type of expansion(3), 0x00,                0x00,                  0x00,      wheel delta, modifiers
            
            std::vector<DevicePacket> result;
            // Validate user steps before adding the protocol-only reset.
            validate_key_config(object, layer, capabilities);
            const auto count = object.keys.size();
            const bool keyboard = is_keyboard_action(object.keys.front().type);
            // A sequence is a keyboard binding; media/mouse bindings are
            // standalone reports, with no keyboard length/index fields.
            if ((!keyboard && count != 1) ||
                (keyboard && !std::all_of(object.keys.begin(), object.keys.end(),
                    [](const auto& key) { return is_keyboard_action(key.type); }))) {
                throw std::runtime_error("The 8890 protocol does not support this macro sequence.");
            }

            const auto exp_len = static_cast<uint8_t>(count);
            result.reserve(count + (keyboard ? 1 : 0));
            if (keyboard) {
                // Index 0 is a separate initial (0x00, 0x00) report.
                // It is not counted in exp_len, and indices 1..5 are
                // still used for the actual keyboard steps.
                auto reset = get_packet(key_bind);
                reset[1] = object.key_id;
                reset[2] = (layer << 4) | static_cast<uint8_t>(KeyType::WellKnownKey);
                reset[3] = exp_len;
                reset[4] = 0;
                reset[5] = 0;
                reset[6] = 0;
                result.emplace_back(reset);
            }
            size_t exp_num = 1;
            for (auto key : object.keys) {
                auto packet = get_packet(key_bind);
                packet[1] = object.key_id;
                uint8_t exp_type = 0;
                switch (key.type) {
                case KeyConfigSubObjectType::UNKNOWN_TYPE:
                default:
                    continue;
                case KeyConfigSubObjectType::MODIFIER:
                case KeyConfigSubObjectType::KEYBOARD:
                    exp_type = static_cast<uint8_t>(KeyType::WellKnownKey);
                    break;
                case KeyConfigSubObjectType::DRAG:
                case KeyConfigSubObjectType::MOVE:
                case KeyConfigSubObjectType::CLICK:
                case KeyConfigSubObjectType::WHEEL:
                    exp_type = static_cast<uint8_t>(KeyType::Mouse);
                    break;
                case KeyConfigSubObjectType::MULTIMEDIA:
                    exp_type = static_cast<uint8_t>(KeyType::MultimediaKey);
                    break;
                }
                packet[2] = (layer << 4) | exp_type;

                if (exp_type == static_cast<uint8_t>(KeyType::WellKnownKey)) {
                    // keyboard:    0x03, key_id, (layer[1..3] << 4) | type of expansion(1), length of expansion, num in expansion list, modifiers, code
                    packet[3] = exp_len;
                    packet[4] = static_cast<uint8_t>(exp_num);
                    packet[5] = key.modifier;
                    packet[6] = key.keyboard;
                } else if (exp_type == static_cast<uint8_t>(KeyType::MultimediaKey)) {
                    // media:       0x03, key_id, (layer[1..3] << 4) | type of expansion(2), low,                 high
                    packet[3] = static_cast<uint8_t>(key.multimedia & 0xff);
                    packet[4] = static_cast<uint8_t>(key.multimedia >> 8);
                } else {
                    // mouse move:  0x03, key_id, (layer[1..3] << 4) | type of expansion(3), 0x00,                x,                     y,         0x00,        modifiers
                    // mouse drag:  0x03, key_id, (layer[1..3] << 4) | type of expansion(3), buttons,             x,                     y,         0x00,        modifiers
                    // mouse click: 0x03, key_id, (layer[1..3] << 4) | type of expansion(3), buttons,             0x00,                  0x00,      0x00,        modifiers
                    // mouse wheel: 0x03, key_id, (layer[1..3] << 4) | type of expansion(3), 0x00,                0x00,                  0x00,      wheel delta, modifiers
                    if (key.type == KeyConfigSubObjectType::CLICK || key.type == KeyConfigSubObjectType::DRAG) {
                        packet[3] = key.click_codes;
                    }
                    if (key.type == KeyConfigSubObjectType::MOVE || key.type == KeyConfigSubObjectType::DRAG) {
                        packet[4] = static_cast<int8_t>(key.num1);
                        packet[5] = static_cast<int8_t>(key.num2);
                    }
                    if (key.type == KeyConfigSubObjectType::WHEEL) {
                        packet[6] = static_cast<int8_t>(key.num1);
                    }
                    packet[7] = key.modifier;
                }

                result.emplace_back(packet);
                
                exp_num++;
            }
            
            return result;
        }

        /// Build the binding completion sequence.
        static std::vector<DevicePacket> make_end_key_bind_packets() {
            return make_packet_sequence(end_key_bind);
        }
};
