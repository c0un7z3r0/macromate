#pragma once

#include "logger.hpp"

static uint16_t get_id(std::string& hex_str) {
    if (hex_str.empty()) {
        LOG_D("VID или PID не указан, ничего страшного в целом...");
        return 0;
    }
    uint16_t id = 0;
    std::stringstream ss;
    ss << std::hex << hex_str;
    
    if (ss >> id) {
        LOG_D("ID успешно получен: ", std::format("{:#04x}", id));
    } else {
        LOG_E("Ошибка парсинга строки ввода ID");
    }
    return id;
}
