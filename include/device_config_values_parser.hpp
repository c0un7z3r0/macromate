#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <regex>
#include <vector>

#include "device_config_structs.hpp"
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

class DeviceConfigValuesParser {
public:
    static DeviceConfigValuesParser& instance() {
        static DeviceConfigValuesParser instance;
        return instance;
    }

    KeyConfigLayers parse_config(DeviceConfig& device_config) {
        KeyConfigLayers result;
        result.reserve(device_config.layers.size());
        for (auto layer : device_config.layers) {
            KeyConfigLayer result_layer;
            parse_config_layer(layer, result_layer);
            result.emplace_back(result_layer);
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

    // Разделяем клавиши по символу '+'
    std::vector<std::string> split_click_buttons_by_plus(const std::string& sub_string) {
        std::stringstream ss(sub_string);
        std::string token;
        std::vector<std::string> tokens;
    
        while (std::getline(ss, token, '+')) {
            // Пропускаем пустые токены
            if (!token.empty()) {
                tokens.push_back(token);
            }
        }
    
        return tokens;
    }

    // Классификация сабтокена
    int classify_subtoken(const std::string& sub_token, KeyConfigSubObject& merge_result) {
        KeyConfigSubObject result;
        std::smatch match;

        // ^drag\(([a-zA-Z+]+),(-?\d+),(-?\d+)\)$
        std::regex drag_regex(R"(^drag\(([a-zA-Z+]+),(-?\d+),(-?\d+)\)$)");
        // ^move\((-?\d+),(-?\d+)\)$
        std::regex move_regex(R"(^move\((-?\d+),(-?\d+)\)$)");
        // ^click\(([a-zA-Z+]+)\)$
        std::regex click_regex(R"(^click\(([a-zA-Z+]+)\)$)");
        // ^wheel\((-?\d+)\)$
        std::regex wheel_regex(R"(^wheel\((-?\d+)\)$)");
        size_t maybe_multimedia_code = get_enum_as_uint_from_string<MultimediaCode>(sub_token);
        size_t maybe_keyboard_code = get_enum_as_uint_from_string<WellKnownCode>(sub_token);
        size_t maybe_modifier = get_enum_as_uint_from_string<KeyModMask>(sub_token);

        if (std::regex_match(sub_token, match, drag_regex)) {
            // 1. Проверка на DRAG: drag(строка+плюсы, число, число)
            result.type = KeyConfigSubObjectType::DRAG;
            result.click_codes = 0;
            auto sub_elements_of_click = split_click_buttons_by_plus(match[1].str());
            for (auto click : sub_elements_of_click) {
                size_t click_code = get_enum_as_uint_from_string<MouseClickCode>(click);
                if (click_code != ~0UL) {
                    result.click_codes |= static_cast<uint8_t>(click_code);
                }
            }
            result.num1 = std::stoi(match[2].str());
            result.num2 = std::stoi(match[3].str());
        } else if (std::regex_match(sub_token, match, move_regex)) {
            // 2. Проверка на MOVE: move(число, число)
            result.type = KeyConfigSubObjectType::MOVE;
            result.num1 = std::stoi(match[1].str());
            result.num2 = std::stoi(match[2].str());
        } else if (std::regex_match(sub_token, match, click_regex)) {
            // 3. Проверка на CLICK: click(строка+плюсы)
            result.type = KeyConfigSubObjectType::CLICK;
            result.click_codes = 0;
            auto sub_elements_of_click = split_click_buttons_by_plus(match[1].str());
            for (auto click : sub_elements_of_click) {
                size_t click_code = get_enum_as_uint_from_string<MouseClickCode>(click);
                if (click_code != ~0UL) {
                    result.click_codes |= static_cast<uint8_t>(click_code);
                }
            }
        } else if (std::regex_match(sub_token, match, wheel_regex)) {
            // 4. Проверка на WHEEL: wheel(число)
            result.type = KeyConfigSubObjectType::WHEEL;
            result.num1 = std::stoi(match[1].str());
        } else if (maybe_multimedia_code != ~0UL) {
            // 5. Остался только парсинг строки через magic_enum. Пробуем найти тут MultimediaCode
            result.type = KeyConfigSubObjectType::MULTIMEDIA;
            result.multimedia = maybe_multimedia_code;
        } else if (maybe_keyboard_code != ~0UL) {
            // 6. Пробуем найти тут WellKnownCode
            result.type = KeyConfigSubObjectType::KEYBOARD;
            result.keyboard = maybe_keyboard_code;
        } else if (maybe_modifier != ~0UL) {
            // 7. Пробуем найти тут KeyModMask
            result.type = KeyConfigSubObjectType::MODIFIER;
            result.modifier = maybe_modifier;
        } else {
            // 8. Ошибка парсинга
            result.type = KeyConfigSubObjectType::UNKNOWN_TYPE;
        }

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
                bracket_level++;
                current_sub += c;
            } else if (c == ')') {
                bracket_level--;
                current_sub += c;
            } else if (c == '-' && bracket_level == 0) {
                // Нашли разделитель подэлементов (вне скобок)
                if (!current_sub.empty()) {
                    errors += classify_subtoken(current_sub, result);
                    current_sub.clear();
                }
            } else {
                current_sub += c;
            }
        }

        if (!current_sub.empty()) {
            errors += classify_subtoken(current_sub, result);
        }

        if (errors > 0) {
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
                bracket_level++;
                current_token += c;
            } else if (c == ')') {
                bracket_level--;
                current_token += c;
            } else if (c == ',' && bracket_level == 0) {
                // Нашли разделитель токенов (вне скобок)
                if (!current_token.empty()) {
                    result.push_back(parse_token(current_token));
                    current_token.clear();
                }
            } else {
                current_token += c;
            }
        }
        
        if (!current_token.empty()) {
            result.push_back(parse_token(current_token));
        }
        return result;
    }

    // Функция парсит строку конфигурации одной клавиши, извлекает величину задержки и передает строку на разбивку по символу ','
    KeyConfigObject get_config_string_tokens(const std::string& input, bool log_it = false) {
        KeyConfigObject data;

        // Регулярное выражение разрешает: латиницу, цифры, _, -, +, а также круглые скобки и запятые внутри них.
        // [a-zA-Z0-9_+(),-]
        std::regex main_regex(R"(^(?:\{delay\((\d+)\)\})?([a-zA-Z0-9_+(),-]+)$)");
        std::smatch match;

        if (std::regex_match(input, match, main_regex)) {
            data.success = true;
            
            // 1. Извлекаем delay
            if (match[1].matched) {
                data.delay = std::stoi(match[1].str());
            } else {
                data.delay = 0;
            }

            // 2. Извлекаем и токенизируем строковую часть
            std::string strings_part = match[2].str();
            data.keys = split_by_comma_with_brackets(strings_part);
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

    void parse_layer_button(std::string button, uint8_t key_id, KeyConfigLayer& result) {
        auto exist_cmd = get_config_string_tokens(button);
        exist_cmd.key_id = key_id;
        if (exist_cmd.success) {
            result.push_back(exist_cmd);
        }
    }

    void parse_layer_knob(Knob& knob, uint8_t key_id, KeyConfigLayer& result) {
        auto exist_ccw_cmd = get_config_string_tokens(knob.ccw);
        exist_ccw_cmd.key_id = key_id;
        auto exist_press_cmd = get_config_string_tokens(knob.press);
        exist_press_cmd.key_id = key_id + 1;
        auto exist_cw_cmd = get_config_string_tokens(knob.cw);
        exist_cw_cmd.key_id = key_id + 2;
        if (exist_ccw_cmd.success && exist_press_cmd.success && exist_cw_cmd.success) {
            result.push_back(exist_ccw_cmd);
            result.push_back(exist_press_cmd);
            result.push_back(exist_cw_cmd);
        }
    }

    void parse_config_layer(Layer& layer, KeyConfigLayer& result) {
        for (uint8_t btn_idx = 0; btn_idx < layer.buttons.values.size(); ++btn_idx) {
            uint8_t key_id = btn_idx + 1;
            auto button = layer.buttons.values[btn_idx];
            parse_layer_button(button, key_id, result);
        }
        if (layer.knobs.size() > 0) {
            if (layer.buttons.values.size() == 12 && layer.knobs.size() == 4) {
                // key_id = 13..15 в случае 12 клавиш
                parse_layer_knob(layer.knobs.back(), layer.buttons.values.size() + 1, result);
                for (uint8_t knob_idx = 0; knob_idx < layer.knobs.size() - 1; ++knob_idx) {
                    uint8_t key_id = knob_idx * 3 + 3 + layer.buttons.values.size() + 1;
                    parse_layer_knob(layer.knobs[knob_idx], key_id, result);
                }
            } else {
                for (uint8_t knob_idx = 0; knob_idx < layer.knobs.size() - 1; ++knob_idx) {
                    uint8_t key_id = knob_idx * 3 + layer.buttons.values.size() + 1;
                    parse_layer_knob(layer.knobs[knob_idx], key_id, result);
                }
            }
        }
    }
};
