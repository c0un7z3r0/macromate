#include <cstdint>

#include "led_mode_command.hpp"

#include "shared_functions.hpp"
#include "device_structs.hpp"
#include "devices.hpp"

void LedModeCommand::setup(CLI::App& parent)
{
    command_ = parent.add_subcommand(
        "led",
        "Program LED"
    );

    // Первое имя без дефиса становится первым позиционным параметром, второе - вторым...
    command_->add_option("layer", layer_, "Layer number")->required();
    command_->add_option("mode", mode_, "Led mode")->required();
    command_->add_option("color", color_, "Led color");

    command_->add_option(
        "-v,--vid",
        vid_,
        "Vendor ID"
    );

    command_->add_option(
        "-p,--pid",
        pid_,
        "Product ID"
    );

    command_->add_option("--path", path_, "Exact HIDAPI interface path");
    command_->add_option("--serial", serial_, "Device serial number (UTF-8)");
}

bool LedModeCommand::selected() const
{
    return command_ != nullptr && *command_;
}

int LedModeCommand::execute()
{
    LOG_D("Инициализировано конфигурирование LED для слоя {}. Режим: \"{}\", цвет: \"{}\".", layer_, mode_, color_);

    uint16_t vid = get_id(vid_);
    uint16_t pid = get_id(pid_);

    uint8_t layer;
    try {
        size_t parsed = 0;
        const int value = std::stoi(layer_, &parsed);
        if (parsed != layer_.size() || value < 1 || value > 255) {
            throw std::runtime_error("Недопустимый номер слоя.");
        }
        layer = static_cast<uint8_t>(value);
    } catch (const std::exception& e) {
        LOG_E("Слой не указан либо указан неверно. Дальнейшая работа невозможна.");
        return -1;
    }

    LedMode mode = try_parse_enum_from_string<LedMode>(mode_, LedMode::Off, [](std::string print_me) {
        LOG_D("Режим не указан либо невалиден: '{}'. Будет выбран 'off'", print_me);
    });

    LedColor color = try_parse_enum_from_string<LedColor>(color_, LedColor::Cyan, [](std::string print_me) {
        LOG_D("Цвет не указан либо невалиден: '{}'. Будет выбран 'cyan'", print_me);
    });

    return program_led(vid, pid, layer, mode, color, path_, serial_);
}
