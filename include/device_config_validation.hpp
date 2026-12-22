#pragma once

#include <stdexcept>
#include <string>

#include "device_layout.hpp"
#include "device_registry.hpp"

// Configs retain the existing file format. Empty strings are explicit
// placeholders for controls that should not be changed, not omitted slots.
inline DeviceLayout validate_config_shape(const DeviceConfig& config) {
    const auto layout = DeviceLayout::from_device_type(config.device_type);
    if (!layout.assignment_count()) {
        throw std::runtime_error("Конфигурация не содержит кнопок или энкодеров.");
    }
    if (config.num_layers <= 0 ||
        static_cast<size_t>(config.num_layers) != config.layers.size() ||
        config.layers.size() > max_supported_layers()) {
        throw std::runtime_error("num_layers не соответствует допустимому количеству слоёв.");
    }
    for (size_t i = 0; i < config.layers.size(); ++i) {
        const auto& layer = config.layers[i];
        if (layer.buttons.values.size() != layout.button_count() ||
            layer.knobs.size() != layout.encoder_count()) {
            throw std::runtime_error("Слой " + std::to_string(i + 1) +
                ": число кнопок или энкодеров не соответствует device_type.");
        }
    }
    return layout;
}
