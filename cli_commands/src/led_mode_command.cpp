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

    const auto layer = parse_layer_number(layer_);
    const auto mode = magic_enum::enum_cast<LedMode>(mode_, magic_enum::case_insensitive);
    if (!mode) {
        throw std::runtime_error("Неизвестный режим подсветки: " + mode_);
    }
    const auto color = color_.empty() ? std::optional<LedColor>{LedColor::Cyan}
        : magic_enum::enum_cast<LedColor>(color_, magic_enum::case_insensitive);
    if (!color) {
        throw std::runtime_error("Неизвестный цвет подсветки: " + color_);
    }

    return program_led(vid, pid, layer, *mode, *color, path_, serial_);
}
