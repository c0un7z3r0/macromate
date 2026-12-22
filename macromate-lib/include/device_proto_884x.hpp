#pragma once

#include <cstdint>
#include <stddef.h>
#include <string>
#include <cstring>
#include <algorithm>
#include <span>

#include "base_device_proto.hpp"
#include "device_config_structs.hpp"
#include "device_layout.hpp"
#include "device_registry.hpp"
#include "device_config_values_parser.hpp"
#include "device_structs.hpp"
#include "logger.hpp"

/// Codec for the 8840 protocol (65-byte output reports).
/// Keyboard bindings store up to 18 modifier/usage pairs at byte 11.
/// Macro delay is a 16-bit big-endian value at bytes 5–6.
class Protocol_8840 : protected BaseDeviceProto {
    public:
        static constexpr const auto& descriptor = device_descriptor(DeviceModel::P8840);
        static constexpr const auto& capabilities = descriptor.capabilities;
        static constexpr uint8_t max_layers = capabilities.max_layers;
        static constexpr size_t max_macro_length = capabilities.max_macro_length;
        // HIDAPI includes report ID at offset 0. No leading reset pair in
        // the 884x keyboard record: 18 pairs occupy offsets 11..46.
        static constexpr size_t keyboard_count_offset = 10;
        static constexpr size_t keyboard_payload_offset = 11;
        static constexpr size_t keyboard_pair_size = 2;
        static constexpr size_t keyboard_payload_end =
            keyboard_payload_offset + keyboard_pair_size * max_macro_length;
        static_assert(keyboard_payload_end <= Transport::packet_max_size);
        static_assert(keyboard_payload_end <= 1 + 50); // within the documented 50-byte record + report ID
        static_assert(Transport::packet_max_size <= Transport::response_max_size);
        static constexpr uint16_t vendor_id = descriptor.vendor_id;
        static constexpr uint16_t product_id = descriptor.product_id;

        /// Verified command prefix; the 65-byte HID report is zero-padded.
        static constexpr uint8_t device_type[] = { 0x03, 0xfb, 0xfb, 0xfb };

        /// Verified command prefix; the 65-byte HID report is zero-padded.
        static constexpr uint8_t read_config[] = { 0x03, 0xfa, 0x00, 0x00, 0x00 };

        static constexpr uint8_t set_led[] = {
            // 0x03, 0xfe, 0xb0, layer[1..3], 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, code
            0x03, 0xfe, 0xb0, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00
        };

        static constexpr uint8_t end_led[] = {
            0x03, 0xfd, 0xfe, 0xff
        };

        static constexpr uint8_t key_bind[] = {
            // keyboard:    0x03, 0xfe, key_id, layer[1..3], type of expansion(1), delay_hi, delay_lo, 0x00, 0x00, 0x00, length of expansion, [modifiers, code], ...
            // media:       0x03, 0xfe, key_id, layer[1..3], type of expansion(2), delay_hi, delay_lo, 0x00, 0x00, 0x00, 0x00,                low,        high
            // mouse move:  0x03, 0xfe, key_id, layer[1..3], type of expansion(3), delay_hi, delay_lo, 0x00, 0x00, 0x00, 0x05,                modifiers,  0x00,                x,                     y
            // mouse drag:  0x03, 0xfe, key_id, layer[1..3], type of expansion(3), delay_hi, delay_lo, 0x00, 0x00, 0x00, 0x05,                modifiers,  buttons,             x,                     y
            // mouse click: 0x03, 0xfe, key_id, layer[1..3], type of expansion(3), delay_hi, delay_lo, 0x00, 0x00, 0x00, 0x01,                modifiers,  buttons
            // mouse wheel: 0x03, 0xfe, key_id, layer[1..3], type of expansion(3), delay_hi, delay_lo, 0x00, 0x00, 0x00, 0x03,                modifiers,  0x00,                0x00,                  0x00, wheel delta
            0x03, 0xfe, 0x00, 0x00, 0x00
        };

        static constexpr uint8_t end_key_bind_sequence_1_3[] = {
            0x03, 0xaa, 0xaa
        };

        static constexpr uint8_t end_key_bind_sequence_2[] = {
            0x03, 0xfd, 0xfe, 0xff
        };

        /// Build the device layout query.
        static OptionalDevicePacket make_device_type_packet() {
            return get_packet(device_type);
        }

        /// Decode and validate the device layout before updating the output.
        static void parse_device_type_response(std::span<const uint8_t> response,
                                               DeviceType& device_type) {
            if (response.size() < 4 || response[0] != 0x03 || response[1] != 0xfb) {
                throw std::runtime_error("Invalid HID device type response.");
            }
            const int keys = response[2];
            const int encoders = response[3];
            const DeviceType parsed{.num_keys = keys, .num_encoders = encoders};
            const auto layout = DeviceLayout::from_device_type(parsed);
            if (layout.assignment_count() == 0) {
                throw std::runtime_error("Invalid number of device assignments.");
            }
            device_type = parsed;
            LOG_D("Decoded device layout: {} keys, {} encoders", keys, encoders);
        }

        /// Build a configuration read request for one layer and the wire layout.
        static OptionalDevicePacket make_read_config_packet(DeviceType& device_type, uint8_t layer) {
            return make_read_config_packet_from(read_config, device_type, layer);
        }

        /// Decode one mapping and validate its header, key ID and action fields.
        /// The declared keyboard length is bounded by the 18-pair storage region.
        static DecodedKeyMapping decode_read_config_response(std::span<const uint8_t> response) {
            if (response.size() < Transport::packet_max_size || response[0] != 0x03 || response[1] != 0xfa ||
                response[2] == 0 || response[3] == 0 || response[3] > max_layers) {
                throw std::runtime_error("Invalid HID configuration response.");
            }

            DecodedKeyMapping mapping{.key_id = response[2], .layer = response[3]};
            const auto delay = static_cast<uint16_t>((uint16_t(response[5]) << 8) | response[6]);
            auto& value = mapping.value;

            // Only fields with known meaning are interpreted; reserved bytes
            // and padding are not validated for normal (non-empty) reports.
            switch (static_cast<KeyType>(response[4])) {
            case KeyType::WellKnownKey: {
                // A zero count can denote a single modifier-only binding.
                // Some firmware echoes a count larger than the 18 stored
                // pairs; do not read past the actual keyboard region.
                // With a shorter count the remaining bytes are padding.
                const size_t count = std::clamp<size_t>(response[keyboard_count_offset],
                                                       1, max_macro_length);
                for (size_t idx = keyboard_payload_offset;
                     idx < keyboard_payload_offset + count * keyboard_pair_size;
                     idx += keyboard_pair_size) {
                    KeyModAndCodeData key{response[idx], response[idx + 1]};
                    if (!key.empty()) {
                        if (!value.empty()) value += ',';
                        key.appendTo(value);
                    }
                }
                break;
            }
            case KeyType::MultimediaKey: {
                const auto code = static_cast<uint16_t>(uint16_t(response[11]) |
                                                        (uint16_t(response[12]) << 8));
                if (code != 0) {
                    append_multimedia_key_code_to(value, code);
                }
                break;
            }
            case KeyType::Mouse: {
                MouseData mouse{
                    .key_mod = response[11],
                    .key_code = response[12],
                    .move_x = std::bit_cast<int8_t>(response[13]),
                    .move_y = std::bit_cast<int8_t>(response[14]),
                    .wheel = std::bit_cast<int8_t>(response[15])
                };
                if ((mouse.key_code & ~0x07) ||
                    (mouse.wheel && (mouse.key_code || mouse.move_x || mouse.move_y)) ||
                    (mouse.key_mod && !(mouse.key_code || mouse.move_x || mouse.move_y || mouse.wheel))) {
                    throw std::runtime_error("Invalid mouse binding.");
                }
                mouse.append_to(value);
                break;
            }
            default:
                // Preserve an explicitly empty type-0 assignment only when
                // the known keyboard/action region is empty. Unknown types
                // must never silently become empty strings.
                if (response[4] != 0 || delay != 0 ||
                    !std::all_of(response.begin() + keyboard_count_offset, response.begin() + keyboard_payload_end,
                                 [](uint8_t byte) { return byte == 0; })) {
                    throw std::runtime_error("Unknown HID binding type.");
                }
                break;
            }
            if (delay != 0) {
                if (value.empty()) {
                    throw std::runtime_error("Delay without a key binding.");
                }
                value = "{delay(" + std::to_string(delay) + ")}" + value;
            }
            LOG_D("Configuration packet: layer {}, key {}, type {}, delay {}",
                  mapping.layer, mapping.key_id, response[4], delay);
            return mapping;
        }

        // Compatibility with the existing raw-packet tests/callers.
        /// Compatibility wrapper that returns only the decoded binding text.
        static void parse_read_config_response(const uint8_t* response, size_t size,
                                               std::string& key_value) {
            if (!response) {
                throw std::runtime_error("Null HID response pointer.");
            }
            key_value = decode_read_config_response({response, size}).value;
        }

        protected:
        template <size_t N>
        static DevicePacket make_read_config_packet_from(const uint8_t (&bytes)[N],
                                                         DeviceType& device_type, uint8_t layer) {
            auto packet = get_packet(bytes);
            const auto shape = DeviceLayout::from_device_type(device_type).read_request_type_884x();
            packet[2] = static_cast<uint8_t>(shape.num_keys);
            packet[3] = static_cast<uint8_t>(shape.num_encoders);
            packet[4] = layer;
            return packet;
        }

        public:
        /// No separate LED start packet is required by 884x.
        static OptionalDevicePacket make_start_led_packet(uint8_t layer) {
            // No start report is required for 884x.
            return std::nullopt;
        }

        /// Encode LED mode and color; White Backlight uses the dedicated code 5.
        static DevicePacket make_set_led_packet(uint8_t layer, LedMode mode, LedColor color) {
            // Native LED modes:
            // 0:off; 1:backlight, 2-3:shocks, 4:press, 5:white backlight
            // White backlight uses a dedicated mode code.
            uint8_t code;
            if (mode == LedMode::Backlight && color == LedColor::White) {
                code = 5;
            } else {
                if (color == LedColor::White) {
                    LOG_W("White is only supported in Backlight mode; using Cyan.");
                    color = LedColor::Cyan;
                }
                code = (static_cast<uint8_t>(color) << 4) | static_cast<uint8_t>(mode);
            }

            auto packet = get_packet(set_led);
            packet[3] = layer;
            packet[12] = code;
            return packet;
        }

        /// Build the LED completion report.
        static DevicePacket make_end_led_packet() {
            return get_packet(end_led);
        }

        /// No separate key-binding start packet is required by 884x.
        static OptionalDevicePacket make_start_key_bind_packet(uint8_t layer) {
            // No start report is required for 884x.
            return std::nullopt;
        }

        /// Encode one validated key binding and its optional macro delay.
        static std::vector<DevicePacket> make_key_bind_packet(KeyConfigObject& object, uint8_t layer) {
            // keyboard:    0x03, 0xfe, key_id, layer[1..3], type of expansion(1), delay_hi, delay_lo, 0x00, 0x00, 0x00, length of expansion, [modifiers, code], ...
            // media:       0x03, 0xfe, key_id, layer[1..3], type of expansion(2), delay_hi, delay_lo, 0x00, 0x00, 0x00, 0x00,                low,        high
            // mouse move:  0x03, 0xfe, key_id, layer[1..3], type of expansion(3), delay_hi, delay_lo, 0x00, 0x00, 0x00, 0x05,                modifiers,  0x00,                x,                     y
            // mouse drag:  0x03, 0xfe, key_id, layer[1..3], type of expansion(3), delay_hi, delay_lo, 0x00, 0x00, 0x00, 0x05,                modifiers,  buttons,             x,                     y
            // mouse click: 0x03, 0xfe, key_id, layer[1..3], type of expansion(3), delay_hi, delay_lo, 0x00, 0x00, 0x00, 0x01,                modifiers,  buttons
            // mouse wheel: 0x03, 0xfe, key_id, layer[1..3], type of expansion(3), delay_hi, delay_lo, 0x00, 0x00, 0x00, 0x03,                modifiers,  0x00,                0x00,                  0x00, wheel delta
            
            std::vector<DevicePacket> result;
            const auto count = object.keys.size();
            // Validate the original count before narrowing to uint8_t.
            validate_key_config(object, layer, capabilities);
            const auto exp_len = static_cast<uint8_t>(count);
            const bool keyboard = is_keyboard_action(object.keys.front().type);
            if ((!keyboard && count != 1) ||
                (keyboard && !std::all_of(object.keys.begin(), object.keys.end(),
                    [](const auto& key) { return is_keyboard_action(key.type); }))) {
                throw std::runtime_error("The 884x protocol does not support this macro sequence.");
            }
            result.reserve(1);
            auto packet = get_packet(key_bind);
            // Initialize the common packet fields.
            const auto& base_key = object.keys.front();
            packet[2] = object.key_id;
            packet[3] = layer;
            // Delay uses the same big-endian field (bytes 5..6) as read report 0x03/0xfa.
            const auto delay = static_cast<uint16_t>(object.delay);
            packet[5] = static_cast<uint8_t>(delay >> 8);
            packet[6] = static_cast<uint8_t>(delay & 0xff);
            switch (base_key.type) {
            case KeyConfigSubObjectType::UNKNOWN_TYPE:
            default:
                break;
            case KeyConfigSubObjectType::MODIFIER:
            case KeyConfigSubObjectType::KEYBOARD:
                packet[4] = static_cast<uint8_t>(KeyType::WellKnownKey);
                packet[keyboard_count_offset] = exp_len;
                // The keyboard pairs are written below.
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
                break;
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
                packet[11] = static_cast<uint8_t>(base_key.multimedia & 0xff);
                packet[12] = static_cast<uint8_t>(base_key.multimedia >> 8);
                break;
            }

            if (packet[4] == static_cast<uint8_t>(KeyType::WellKnownKey)) {
                size_t packet_idx = keyboard_payload_offset;
                for (const auto& key : object.keys) {
                    packet[packet_idx] = key.modifier;
                    packet[packet_idx + 1] = key.keyboard;
                    packet_idx += keyboard_pair_size;
                }
                // get_packet() has already zero-filled the unused tail.
            }

            result.emplace_back(packet);

            return result;
        }

        /// Build the binding completion sequence in its required wire order.
        static std::vector<DevicePacket> make_end_key_bind_packets() {
            return make_packet_sequence(
                end_key_bind_sequence_1_3, 
                end_key_bind_sequence_2, 
                end_key_bind_sequence_1_3
            );
        }
};

/// 8842 uses the same validated packet layout with its own device descriptor.
struct Protocol_8842 : Protocol_8840 {
    public:
        static constexpr const auto& descriptor = device_descriptor(DeviceModel::P8842);
        static constexpr const auto& capabilities = descriptor.capabilities;
        // The shared codec may use the base's compile-time limits.
        static_assert(capabilities == Protocol_8840::capabilities);
        static constexpr uint16_t vendor_id = descriptor.vendor_id;
        static constexpr uint16_t product_id = descriptor.product_id;

        /// Verified command prefix; the 65-byte HID report is zero-padded.
        static constexpr uint8_t device_type[] = { 0x03, 0xfb, 0xfb, 0xfb };

        /// Verified command prefix; the 65-byte HID report is zero-padded.
        static constexpr uint8_t read_config[] = { 0x03, 0xfa, 0x00, 0x00, 0x00 };

        /// Build the device layout query.
        static OptionalDevicePacket make_device_type_packet() {
            return get_packet(device_type);
        }

        /// Build a configuration read request for one layer and the wire layout.
        static OptionalDevicePacket make_read_config_packet(DeviceType& device_type, uint8_t layer) {
            return make_read_config_packet_from(read_config, device_type, layer);
        }
};
