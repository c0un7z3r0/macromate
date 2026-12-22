#pragma once

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <format>
#include <string>
#include <regex>
#include <sstream>
#include <vector>
#include <utility>

#include "device_config_structs.hpp"
#include "device_layout.hpp"
#include "device_config_validation.hpp"
#include "device_registry.hpp"
#include "device_structs.hpp"
#include "logger.hpp"
#include "magic_enum/magic_enum.hpp"

/// Types of macro subtokens.
enum class KeyConfigSubObjectType : uint8_t {
    UNKNOWN_TYPE,
    MODIFIER,
    DRAG,
    MOVE,
    CLICK,
    WHEEL,
    MULTIMEDIA,
    KEYBOARD
};

/// Classified macro subtoken.
struct KeyConfigSubObject {
    KeyConfigSubObjectType type = KeyConfigSubObjectType::UNKNOWN_TYPE;
    uint8_t keyboard = 0;    // Keyboard usage code
    uint16_t multimedia = 0; // Consumer usage code
    uint8_t modifier = 0;    // Keyboard modifier mask
    uint8_t click_codes = 0; // Mouse button mask for click and drag
    int num1 = 0;            // X coordinate or wheel delta
    int num2 = 0;            // Y coordinate for drag and move

    /// Merge compatible chord subtokens; return nonzero for incompatible input.
    int merge(KeyConfigSubObject& merge_with) {
        uint8_t type_switch = 0;
        type_switch += (type > KeyConfigSubObjectType::MODIFIER) ? 1 : 0;
        type_switch += (merge_with.type > KeyConfigSubObjectType::MODIFIER) ? 1 : 0;
        // Two non-modifier actions cannot form one chord.
        if (type_switch > 1) {
            LOG_D("Cannot merge incompatible subtokens: {} and {}", magic_enum::enum_name(type), magic_enum::enum_name(merge_with.type));
            return 1;
        }
        // Merge a modifier with a non-modifier action.
        if (type_switch == 1) {
            // Combine modifier masks.
            modifier |= merge_with.modifier;
            // Copy the non-modifier action when it comes from the other subtoken.
            if (merge_with.type > KeyConfigSubObjectType::MODIFIER) {
                type = merge_with.type;
                keyboard = merge_with.keyboard;
                multimedia = merge_with.multimedia;
                click_codes = merge_with.click_codes;
                num1 = merge_with.num1;
                num2 = merge_with.num2;
            }
            // Otherwise keep the existing action.
        } else {
            // Both subtokens are modifiers or empty.
            // Combine modifier masks.
            modifier |= merge_with.modifier;
            // A modifier-only chord is valid.
            if (modifier > 0) {
                type = KeyConfigSubObjectType::MODIFIER;
            } else {
                LOG_D("Cannot merge two empty subtokens");
                return 1;
            }
        }

        return 0;
    }
};

using KeyConfigSubObjectVector = std::vector<KeyConfigSubObject>;

/// Parsed binding and inter-step delay.
struct KeyConfigObject {
    uint8_t key_id = 0;
    bool success = false;
    int delay = 0; // Zero when no delay is specified
    KeyConfigSubObjectVector keys;
};

using KeyConfigLayer = std::vector<KeyConfigObject>;

using KeyConfigLayers = std::vector<KeyConfigLayer>;

inline bool is_keyboard_action(KeyConfigSubObjectType type) {
    return type == KeyConfigSubObjectType::KEYBOARD || type == KeyConfigSubObjectType::MODIFIER;
}

/// Validate HID field ranges, including direct calls to the encoder
/// that bypass the text parser.
inline void validate_key_config(const KeyConfigObject& object, uint8_t layer,
                                const DeviceCapabilities& capabilities) {
    if (!capabilities.write_config) {
        throw std::runtime_error("Configuration writing is not supported by this device.");
    }
    if (layer == 0 || layer > capabilities.max_layers || object.key_id == 0) {
        throw std::runtime_error("Invalid layer or key ID.");
    }
    if (object.keys.empty() || object.keys.size() > capabilities.max_macro_length) {
        throw std::runtime_error("Invalid macro sequence length.");
    }
    if (object.delay < 0 || object.delay > std::numeric_limits<uint16_t>::max()) {
        throw std::runtime_error("Macro delay must be in the range 0..65535 ms.");
    }
    if (object.delay != 0 && !capabilities.macro_delay) {
        throw std::runtime_error("Macro delay is not supported by this device.");
    }
    const auto fits_byte = [](int value) {
        return value >= std::numeric_limits<int8_t>::min() &&
               value <= std::numeric_limits<int8_t>::max();
    };
    for (const auto& key : object.keys) {
        switch (key.type) {
        case KeyConfigSubObjectType::MODIFIER:
        case KeyConfigSubObjectType::KEYBOARD:
            if (!capabilities.keyboard) {
                throw std::runtime_error("Keyboard macros are not supported by this device.");
            }
            break;
        case KeyConfigSubObjectType::MULTIMEDIA:
            if (!capabilities.multimedia) {
                throw std::runtime_error("Multimedia commands are not supported by this device.");
            }
            break;
        case KeyConfigSubObjectType::CLICK:
            if (!capabilities.mouse) {
                throw std::runtime_error("Mouse commands are not supported by this device.");
            }
            break;
        case KeyConfigSubObjectType::MOVE:
        case KeyConfigSubObjectType::DRAG:
            if (!fits_byte(key.num2)) {
                throw std::runtime_error("Mouse coordinate is outside the int8_t range.");
            }
            [[fallthrough]];
        case KeyConfigSubObjectType::WHEEL:
            if (!capabilities.mouse) {
                throw std::runtime_error("Mouse commands are not supported by this device.");
            }
            if (!fits_byte(key.num1)) {
                throw std::runtime_error("Mouse value is outside the int8_t range.");
            }
            break;
        default:
            throw std::runtime_error("Unknown macro action type.");
        }
    }
}


/// Parse the textual configuration grammar and map logical controls to HID IDs.
class DeviceConfigValuesParser {
public:
    /// Return the shared stateless parser.
    static DeviceConfigValuesParser& instance() {
        static DeviceConfigValuesParser instance;
        return instance;
    }

    /// Validate the layout and parse all layers. Empty strings are skipped; {clear} is a binding.
    /// @throws std::runtime_error On malformed input; includes layer and key context.
    KeyConfigLayers parse_config(const DeviceConfig& device_config) {
        const auto layout = validate_config_shape(device_config);
        KeyConfigLayers result;
        result.reserve(device_config.layers.size());
        for (size_t i = 0; i < device_config.layers.size(); ++i) {
            try {
                auto& result_layer = result.emplace_back();
                parse_config_layer(device_config.layers[i], layout, result_layer);
            } catch (const std::exception& e) {
                throw std::runtime_error("Layer " + std::to_string(i + 1) + ": " + e.what());
            }
        }
        return result;
    }

private:
    // Singleton
    DeviceConfigValuesParser() {
        // No initialization is required.
    }

    DeviceConfigValuesParser(const DeviceConfigValuesParser&) = delete;
    DeviceConfigValuesParser& operator=(const DeviceConfigValuesParser&) = delete;

    static uint8_t parse_mouse_buttons(const std::string& value) {
        uint8_t result = 0;
        size_t begin = 0;
        while (true) {
            const size_t end = value.find('+', begin);
            const auto part = value.substr(begin, end - begin);
            if (part.empty()) {
                throw std::runtime_error("Empty mouse button in combination.");
            }
            const auto code = get_enum_as_uint_from_string<MouseClickCode>(part);
            if (code == ~0UL || code == 0 || (code & ~0x07UL)) {
                throw std::runtime_error("Unknown mouse button: " + part);
            }
            if (result & code) {
                throw std::runtime_error("Duplicate mouse button: " + part);
            }
            result |= static_cast<uint8_t>(code);
            if (end == std::string::npos) break;
            begin = end + 1;
        }
        return result;
    }

    static int parse_mouse_coordinate(const std::string& input) {
        int value{};
        const auto [end, ec] = std::from_chars(input.data(), input.data() + input.size(), value);
        if (ec != std::errc{} || end != input.data() + input.size() ||
            value < std::numeric_limits<int8_t>::min() || value > std::numeric_limits<int8_t>::max()) {
            throw std::runtime_error("Mouse value must be in the range -128..127.");
        }
        return value;
    }

    // Regexes are immutable and compiled once, not for every chord.
    int classify_subtoken(const std::string& sub_token, KeyConfigSubObject& merge_result) {
        KeyConfigSubObject result;
        std::smatch match;
        static const std::regex drag_regex(R"(^drag\(([a-zA-Z+]+),(-?\d+),(-?\d+)\)$)", std::regex::optimize);
        static const std::regex move_regex(R"(^move\((-?\d+),(-?\d+)\)$)", std::regex::optimize);
        static const std::regex click_regex(R"(^click\(([a-zA-Z+]+)\)$)", std::regex::optimize);
        static const std::regex wheel_regex(R"(^wheel\((-?\d+)\)$)", std::regex::optimize);

        if (std::regex_match(sub_token, match, drag_regex)) {
            result.type = KeyConfigSubObjectType::DRAG;
            result.click_codes = parse_mouse_buttons(match[1].str());
            result.num1 = parse_mouse_coordinate(match[2].str());
            result.num2 = parse_mouse_coordinate(match[3].str());
            if (!result.num1 && !result.num2) throw std::runtime_error("Mouse drag must have nonzero displacement.");
        } else if (std::regex_match(sub_token, match, move_regex)) {
            result.type = KeyConfigSubObjectType::MOVE;
            result.num1 = parse_mouse_coordinate(match[1].str());
            result.num2 = parse_mouse_coordinate(match[2].str());
            if (!result.num1 && !result.num2) {
                throw std::runtime_error("Mouse move must have nonzero displacement.");
            }
        } else if (std::regex_match(sub_token, match, click_regex)) {
            result.type = KeyConfigSubObjectType::CLICK;
            result.click_codes = parse_mouse_buttons(match[1].str());
        } else if (std::regex_match(sub_token, match, wheel_regex)) {
            result.type = KeyConfigSubObjectType::WHEEL;
            result.num1 = parse_mouse_coordinate(match[1].str());
            if (!result.num1) throw std::runtime_error("Mouse wheel delta must be nonzero.");
        } else if (const auto code = get_enum_as_uint_from_string<MultimediaCode>(sub_token); code != ~0UL) {
            result.type = KeyConfigSubObjectType::MULTIMEDIA;
            result.multimedia = code;
        } else if (const auto code = get_enum_as_uint_from_string<WellKnownCode>(sub_token); code != ~0UL) {
            result.type = KeyConfigSubObjectType::KEYBOARD;
            result.keyboard = code;
        } else if (const auto code = get_enum_as_uint_from_string<KeyModMask>(sub_token); code != ~0UL) {
            result.type = KeyConfigSubObjectType::MODIFIER;
            result.modifier = code;
        } else {
            return 1;
        }
        // Duplicate modifiers are likely a typo rather than a new action.
        if (result.modifier && (merge_result.modifier & result.modifier)) return 1;
        return merge_result.merge(result);
    }

    // Split a chord on hyphens outside parentheses and classify each subtoken.
    KeyConfigSubObject parse_token(const std::string& token) {
        KeyConfigSubObject result;
        std::string current_sub;
        int bracket_level = 0;
        int errors = 0;

        for (char c : token) {
            if (c == '(') {
                if (++bracket_level != 1) ++errors;
                current_sub += c;
            } else if (c == ')') {
                if (--bracket_level < 0) ++errors;
                current_sub += c;
            } else if (c == '-' && bracket_level == 0) {
                // Subtoken delimiter outside parentheses.
                if (current_sub.empty()) {
                    ++errors;
                } else {
                    errors += classify_subtoken(current_sub, result);
                    current_sub.clear();
                }
            } else {
                current_sub += c;
            }
        }

        if (!current_sub.empty()) {
            errors += classify_subtoken(current_sub, result);
        } else {
            ++errors;
        }

        if (errors > 0 || bracket_level != 0) {
            result.type = KeyConfigSubObjectType::UNKNOWN_TYPE;
        }

        return result;
    }

    // Split on commas outside parentheses; parse each resulting action.
    KeyConfigSubObjectVector split_by_comma_with_brackets(const std::string& str) {
        KeyConfigSubObjectVector result;
        std::string current_token;
        int bracket_level = 0;

        for (char c : str) {
            if (c == '(') {
                if (++bracket_level != 1) throw std::runtime_error("Nested parentheses in macro.");
                current_token += c;
            } else if (c == ')') {
                if (--bracket_level < 0) throw std::runtime_error("Unbalanced parentheses in macro.");
                current_token += c;
            } else if (c == ',' && bracket_level == 0) {
                // Action delimiter outside parentheses.
                if (current_token.empty()) {
                    throw std::runtime_error("Empty action in macro sequence.");
                }
                result.push_back(parse_token(current_token));
                current_token.clear();
            } else {
                current_token += c;
            }
        }
        
        if (current_token.empty() || bracket_level != 0) {
            throw std::runtime_error("Invalid macro sequence.");
        }
        result.push_back(parse_token(current_token));
        return result;
    }

    // Extract the optional delay, then parse the comma-separated macro actions.
    KeyConfigObject get_config_string_tokens(const std::string& input, bool log_it = false) {
        KeyConfigObject data;
        if (input == clear_binding_token) {
            data.success = true;
            data.keys.push_back({.type = KeyConfigSubObjectType::KEYBOARD});
            return data;
        }

        // Allowed characters: ASCII letters, digits, underscore, hyphen, plus, parentheses and commas.
        // [a-zA-Z0-9_+(),-]
        if (input.size() > 4096) throw std::runtime_error("Macro string is too long.");
        static const std::regex main_regex(R"(^(?:\{delay\((\d+)\)\})?([a-zA-Z0-9_+(),-]+)$)", std::regex::optimize);
        std::smatch match;

        if (std::regex_match(input, match, main_regex)) {
            // Extract the optional delay.
            if (match[1].matched) {
                const auto digits = match[1].str();
                uint16_t delay{};
                const auto [end, error] = std::from_chars(
                    digits.data(), digits.data() + digits.size(), delay, 10);
                if (error != std::errc{} || end != digits.data() + digits.size()) {
                    throw std::runtime_error("Macro delay must be in the range 0..65535 ms.");
                }
                data.delay = delay;
            } else {
                data.delay = 0;
            }

            // Tokenize the macro body.
            std::string strings_part = match[2].str();
            data.keys = split_by_comma_with_brackets(strings_part);
            data.success = !data.keys.empty() && std::none_of(
                data.keys.begin(), data.keys.end(),
                [](const auto& key) { return key.type == KeyConfigSubObjectType::UNKNOWN_TYPE; });
        }

        if (log_it) {
            if (data.success) {
                // Log the parsed macro.
                LOG_D("Input string: {}", input);
                LOG_D(" -> Delay: {} ms", data.delay);
                LOG_D(" -> Actions: ");
                for (size_t i = 0; i < data.keys.size(); ++i) {
                    // Log each parsed action.
                    KeyConfigSubObject& res = data.keys[i];
                    switch (res.type) {
                    case KeyConfigSubObjectType::DRAG:
                        LOG_D(" ->  -> [Action: DRAG] Buttons (binary): \"{}\", X: {}, Y: {}; Modifier mask: {}", std::format("{:08b}", res.click_codes), res.num1, res.num2, std::format("{:08b}", res.modifier));
                        break;
                    case KeyConfigSubObjectType::MOVE:
                        LOG_D(" ->  -> [Action: MOVE] X: {}, Y: {}; Modifier mask: {}", res.num1, res.num2, std::format("{:08b}", res.modifier));
                        break;
                    case KeyConfigSubObjectType::CLICK:
                        LOG_D(" ->  -> [Action: CLICK] Buttons (binary): \"{}\"; Modifier mask: {}", std::format("{:08b}", res.click_codes), std::format("{:08b}", res.modifier));
                        break;
                    case KeyConfigSubObjectType::WHEEL:
                        LOG_D(" ->  -> [Action: WHEEL] Value: {}; Modifier mask: {}", res.num1, std::format("{:08b}", res.modifier));
                        break;
                    case KeyConfigSubObjectType::MULTIMEDIA:
                        LOG_D(" ->  -> [Action: MULTIMEDIA] Value: \"{}\"; Modifier mask: {}", magic_enum::enum_name(static_cast<MultimediaCode>(res.multimedia)), std::format("{:08b}", res.modifier));
                        break;
                    case KeyConfigSubObjectType::KEYBOARD:
                        LOG_D(" ->  -> [Action: KEYBOARD] Value: \"{}\"; Modifier mask: {}", magic_enum::enum_name(static_cast<WellKnownCode>(res.keyboard)), std::format("{:08b}", res.modifier));
                        break;
                    case KeyConfigSubObjectType::MODIFIER:
                        LOG_D(" ->  -> [Action: MODIFIER] Code: {}", std::format("{:08b}", res.modifier));
                        break;
                    case KeyConfigSubObjectType::UNKNOWN_TYPE:
                        LOG_D(" ->  -> [Action: UNKNOWN ACTION]. Invalid subtoken format");
                        break;
                    }
                }
            } else {
                LOG_D(" -> Error: invalid macro format.");
            }
        }

        return data;
    }

    void parse_layer_button(const std::string& button, uint8_t key_id, KeyConfigLayer& result) {
        // An empty string leaves the existing binding unchanged.
        if (button.empty()) {
            return;
        }
        try {
            auto command = get_config_string_tokens(button);
            if (!command.success) {
                throw std::runtime_error("Invalid macro syntax.");
            }
            command.key_id = key_id;
            result.push_back(std::move(command));
        } catch (const std::exception& e) {
            throw std::runtime_error("Key " + std::to_string(key_id) + ": " + e.what());
        }
    }

    void parse_layer_knob(const Knob& knob, EncoderKeyIds ids, KeyConfigLayer& result) {
        parse_layer_button(knob.ccw, ids.ccw, result);
        parse_layer_button(knob.press, ids.press, result);
        parse_layer_button(knob.cw, ids.cw, result);
    }

    void parse_config_layer(const Layer& layer, const DeviceLayout& layout, KeyConfigLayer& result) {
        for (size_t index = 0; index < layout.button_count(); ++index) {
            parse_layer_button(layer.buttons.values[index], layout.button_id(index), result);
        }
        for (size_t slot = 0; slot < layout.encoder_count(); ++slot) {
            const auto index = layout.encoder_index_for_wire_slot(slot);
            parse_layer_knob(layer.knobs[index], layout.encoder_ids(index), result);
        }
    }
};
