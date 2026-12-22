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

// Перечисление для типов сабтокенов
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

// Структура, хранящая результат классификации сабтокенов
struct KeyConfigSubObject {
    KeyConfigSubObjectType type = KeyConfigSubObjectType::UNKNOWN_TYPE;
    uint8_t keyboard = 0;    // Если клавиатура - тут клавиша
    uint16_t multimedia = 0; // Или тут
    uint8_t modifier = 0;    // Модификатор Ctrl, Alt, итд
    uint8_t click_codes = 0; // В случае событий drag и click - здесь клавиши
    int num1 = 0;            // Для координат drag, move и значения wheel
    int num2 = 0;            // Для второй координаты drag и move

    int merge(KeyConfigSubObject& merge_with) {
        uint8_t type_switch = 0;
        type_switch += (type > KeyConfigSubObjectType::MODIFIER) ? 1 : 0;
        type_switch += (merge_with.type > KeyConfigSubObjectType::MODIFIER) ? 1 : 0;
        // Оба - не модификаторы
        if (type_switch > 1) {
            LOG_D("Мерж невозможен, субтокены несовместимы: {} и {}", magic_enum::enum_name(type), magic_enum::enum_name(merge_with.type));
            return 1;
        }
        // Один - модификатор, второй - нет
        if (type_switch == 1) {
            // Модификаторы мержим в любом случае
            modifier |= merge_with.modifier;
            // Далее, если у другого сабтокена более высокий "приоритет"
            if (merge_with.type > KeyConfigSubObjectType::MODIFIER) {
                type = merge_with.type;
                keyboard = merge_with.keyboard;
                multimedia = merge_with.multimedia;
                click_codes = merge_with.click_codes;
                num1 = merge_with.num1;
                num2 = merge_with.num2;
            }
            // В противном случае - у нашего более высокий
        } else {
            // Случай, когда оба сабтокена - модификаторы или пустые
            // Мержим модификаторы
            modifier |= merge_with.modifier;
            // А других вариантов нет
            if (modifier > 0) {
                type = KeyConfigSubObjectType::MODIFIER;
            } else {
                LOG_D("Мерж невозможен, оба субтокена пустые");
                return 1;
            }
        }

        return 0;
    }
};

using KeyConfigSubObjectVector = std::vector<KeyConfigSubObject>;

// Структура, хранящая токены и величину задержки нажатия клавиш
struct KeyConfigObject {
    uint8_t key_id = 0;
    bool success = false;
    int delay = 0; // 0 по умолчанию, если delay отсутствует
    KeyConfigSubObjectVector keys;
};

using KeyConfigLayer = std::vector<KeyConfigObject>;

using KeyConfigLayers = std::vector<KeyConfigLayer>;

inline bool is_keyboard_action(KeyConfigSubObjectType type) {
    return type == KeyConfigSubObjectType::KEYBOARD || type == KeyConfigSubObjectType::MODIFIER;
}

// Общие проверки перед записью в поля HID-пакета, в том числе при
// прямом вызове кодировщика без текстового парсера.
inline void validate_key_config(const KeyConfigObject& object, uint8_t layer,
                                const DeviceCapabilities& capabilities) {
    if (!capabilities.write_config) {
        throw std::runtime_error("Запись конфигурации не поддерживается устройством.");
    }
    if (layer == 0 || layer > capabilities.max_layers || object.key_id == 0) {
        throw std::runtime_error("Недопустимый номер слоя или клавиши.");
    }
    if (object.keys.empty() || object.keys.size() > capabilities.max_macro_length) {
        throw std::runtime_error("Недопустимая длина последовательности макроса.");
    }
    if (object.delay < 0 || object.delay > std::numeric_limits<uint16_t>::max()) {
        throw std::runtime_error("Задержка макроса должна быть в диапазоне 0..65535 мс.");
    }
    if (object.delay != 0 && !capabilities.macro_delay) {
        throw std::runtime_error("Запись задержки макроса не поддерживается устройством.");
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
                throw std::runtime_error("Клавиатурные макросы не поддерживаются устройством.");
            }
            break;
        case KeyConfigSubObjectType::MULTIMEDIA:
            if (!capabilities.multimedia) {
                throw std::runtime_error("Мультимедийные команды не поддерживаются устройством.");
            }
            break;
        case KeyConfigSubObjectType::CLICK:
            if (!capabilities.mouse) {
                throw std::runtime_error("Команды мыши не поддерживаются устройством.");
            }
            break;
        case KeyConfigSubObjectType::MOVE:
        case KeyConfigSubObjectType::DRAG:
            if (!fits_byte(key.num2)) {
                throw std::runtime_error("Координата мыши выходит за пределы int8_t.");
            }
            [[fallthrough]];
        case KeyConfigSubObjectType::WHEEL:
            if (!capabilities.mouse) {
                throw std::runtime_error("Команды мыши не поддерживаются устройством.");
            }
            if (!fits_byte(key.num1)) {
                throw std::runtime_error("Значение мыши выходит за пределы int8_t.");
            }
            break;
        default:
            throw std::runtime_error("Неизвестный тип команды макроса.");
        }
    }
}


class DeviceConfigValuesParser {
public:
    static DeviceConfigValuesParser& instance() {
        static DeviceConfigValuesParser instance;
        return instance;
    }

    KeyConfigLayers parse_config(const DeviceConfig& device_config) {
        const auto layout = validate_config_shape(device_config);
        KeyConfigLayers result;
        result.reserve(device_config.layers.size());
        for (size_t i = 0; i < device_config.layers.size(); ++i) {
            try {
                auto& result_layer = result.emplace_back();
                parse_config_layer(device_config.layers[i], layout, result_layer);
            } catch (const std::exception& e) {
                throw std::runtime_error("Слой " + std::to_string(i + 1) + ": " + e.what());
            }
        }
        return result;
    }

private:
    // Синглтон
    DeviceConfigValuesParser() {
        // Здесь нам нечего инициализировать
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
                throw std::runtime_error("Пустая кнопка мыши в комбинации.");
            }
            const auto code = get_enum_as_uint_from_string<MouseClickCode>(part);
            if (code == ~0UL || code == 0 || (code & ~0x07UL)) {
                throw std::runtime_error("Неизвестная кнопка мыши: " + part);
            }
            if (result & code) {
                throw std::runtime_error("Повтор кнопки мыши: " + part);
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
            throw std::runtime_error("Значение мыши должно быть в диапазоне -128..127.");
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
            if (!result.num1 && !result.num2) throw std::runtime_error("Перетаскивание не может быть нулевым.");
        } else if (std::regex_match(sub_token, match, move_regex)) {
            result.type = KeyConfigSubObjectType::MOVE;
            result.num1 = parse_mouse_coordinate(match[1].str());
            result.num2 = parse_mouse_coordinate(match[2].str());
            if (!result.num1 && !result.num2) {
                throw std::runtime_error("Перемещение мыши не может быть нулевым.");
            }
        } else if (std::regex_match(sub_token, match, click_regex)) {
            result.type = KeyConfigSubObjectType::CLICK;
            result.click_codes = parse_mouse_buttons(match[1].str());
        } else if (std::regex_match(sub_token, match, wheel_regex)) {
            result.type = KeyConfigSubObjectType::WHEEL;
            result.num1 = parse_mouse_coordinate(match[1].str());
            if (!result.num1) throw std::runtime_error("Прокрутка не может быть нулевой.");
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

    // Функция разделяет один токен на подэлементы по символу '-', игнорируя '-' внутри круглых скобок и сразу классифицирует сабтокены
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
                // Нашли разделитель подэлементов (вне скобок)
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

    // Умный сплит: делит по запятым, но игнорирует их, если они внутри скобок (). Передает каждый токен дальше на парсинг
    KeyConfigSubObjectVector split_by_comma_with_brackets(const std::string& str) {
        KeyConfigSubObjectVector result;
        std::string current_token;
        int bracket_level = 0;

        for (char c : str) {
            if (c == '(') {
                if (++bracket_level != 1) throw std::runtime_error("Вложенные скобки в макросе.");
                current_token += c;
            } else if (c == ')') {
                if (--bracket_level < 0) throw std::runtime_error("Несогласованные скобки в макросе.");
                current_token += c;
            } else if (c == ',' && bracket_level == 0) {
                // Нашли разделитель токенов (вне скобок)
                if (current_token.empty()) {
                    throw std::runtime_error("Пустой элемент последовательности макроса.");
                }
                result.push_back(parse_token(current_token));
                current_token.clear();
            } else {
                current_token += c;
            }
        }
        
        if (current_token.empty() || bracket_level != 0) {
            throw std::runtime_error("Некорректная последовательность макроса.");
        }
        result.push_back(parse_token(current_token));
        return result;
    }

    // Функция парсит строку конфигурации одной клавиши, извлекает величину задержки и передает строку на разбивку по символу ','
    KeyConfigObject get_config_string_tokens(const std::string& input, bool log_it = false) {
        KeyConfigObject data;
        if (input == clear_binding_token) {
            data.success = true;
            data.keys.push_back({.type = KeyConfigSubObjectType::KEYBOARD});
            return data;
        }

        // Регулярное выражение разрешает: латиницу, цифры, _, -, +, а также круглые скобки и запятые внутри них.
        // [a-zA-Z0-9_+(),-]
        if (input.size() > 4096) throw std::runtime_error("Слишком длинная строка макроса.");
        static const std::regex main_regex(R"(^(?:\{delay\((\d+)\)\})?([a-zA-Z0-9_+(),-]+)$)", std::regex::optimize);
        std::smatch match;

        if (std::regex_match(input, match, main_regex)) {
            // 1. Извлекаем delay
            if (match[1].matched) {
                const auto digits = match[1].str();
                uint16_t delay{};
                const auto [end, error] = std::from_chars(
                    digits.data(), digits.data() + digits.size(), delay, 10);
                if (error != std::errc{} || end != digits.data() + digits.size()) {
                    throw std::runtime_error("Задержка макроса должна быть в диапазоне 0..65535 мс.");
                }
                data.delay = delay;
            } else {
                data.delay = 0;
            }

            // 2. Извлекаем и токенизируем строковую часть
            std::string strings_part = match[2].str();
            data.keys = split_by_comma_with_brackets(strings_part);
            data.success = !data.keys.empty() && std::none_of(
                data.keys.begin(), data.keys.end(),
                [](const auto& key) { return key.type == KeyConfigSubObjectType::UNKNOWN_TYPE; });
        }

        if (log_it) {
            if (data.success) {
                // Логирование и только оно
                LOG_D("Оригинальная строка: {}", input);
                LOG_D(" -> Delay: {} мс", data.delay);
                LOG_D(" -> Токены: ");
                for (size_t i = 0; i < data.keys.size(); ++i) {
                    // Вызываем парсинг подэлементов для текущего токена
                    KeyConfigSubObject& res = data.keys[i];
                    switch (res.type) {
                    case KeyConfigSubObjectType::DRAG:
                        LOG_D(" ->  -> [Токен: DRAG] Кнопки(bin): \"{}\", X: {}, Y: {}; Код модификатора: {}", std::format("{:08b}", res.click_codes), res.num1, res.num2, std::format("{:08b}", res.modifier));
                        break;
                    case KeyConfigSubObjectType::MOVE:
                        LOG_D(" ->  -> [Токен: MOVE] X: {}, Y: {}; Код модификатора: {}", res.num1, res.num2, std::format("{:08b}", res.modifier));
                        break;
                    case KeyConfigSubObjectType::CLICK:
                        LOG_D(" ->  -> [Токен: CLICK] Кнопки(bin): \"{}\"; Код модификатора: {}", std::format("{:08b}", res.click_codes), std::format("{:08b}", res.modifier));
                        break;
                    case KeyConfigSubObjectType::WHEEL:
                        LOG_D(" ->  -> [Токен: WHEEL] Значение: {}; Код модификатора: {}", res.num1, std::format("{:08b}", res.modifier));
                        break;
                    case KeyConfigSubObjectType::MULTIMEDIA:
                        LOG_D(" ->  -> [Токен: MULTIMEDIA] Значение: \"{}\"; Код модификатора: {}", magic_enum::enum_name(static_cast<MultimediaCode>(res.multimedia)), std::format("{:08b}", res.modifier));
                        break;
                    case KeyConfigSubObjectType::KEYBOARD:
                        LOG_D(" ->  -> [Токен: KEYBOARD] Значение: \"{}\"; Код модификатора: {}", magic_enum::enum_name(static_cast<WellKnownCode>(res.keyboard)), std::format("{:08b}", res.modifier));
                        break;
                    case KeyConfigSubObjectType::MODIFIER:
                        LOG_D(" ->  -> [Токен: MODIFICATOR] Код: {}", std::format("{:08b}", res.modifier));
                        break;
                    case KeyConfigSubObjectType::UNKNOWN_TYPE:
                        LOG_D(" ->  -> [Токен: UNKNOWN TOKEN]. Неверный формат сабтокена");
                        break;
                    }
                }
            } else {
                LOG_D(" -> Ошибка: Неверный формат строки!");
            }
        }

        return data;
    }

    void parse_layer_button(const std::string& button, uint8_t key_id, KeyConfigLayer& result) {
        // Пустая строка сохраняет прежнюю семантику: не изменять назначение.
        if (button.empty()) {
            return;
        }
        try {
            auto command = get_config_string_tokens(button);
            if (!command.success) {
                throw std::runtime_error("Некорректный синтаксис макроса.");
            }
            command.key_id = key_id;
            result.push_back(std::move(command));
        } catch (const std::exception& e) {
            throw std::runtime_error("Клавиша " + std::to_string(key_id) + ": " + e.what());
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
