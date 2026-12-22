#pragma once

#include <stdexcept>
#include <string>

#include "device_layout.hpp"
#include "device_registry.hpp"

/// Configs retain the existing file format. Empty strings are explicit
/// placeholders for controls that should not be changed, not omitted slots.
inline DeviceLayout validate_config_shape(const DeviceConfig& config) {
    const auto layout = DeviceLayout::from_device_type(config.device_type);
    if (!layout.assignment_count()) {
        throw std::runtime_error("Configuration contains no buttons or encoders.");
    }
    if (config.num_layers <= 0 ||
        static_cast<size_t>(config.num_layers) != config.layers.size() ||
        config.layers.size() > max_supported_layers()) {
        throw std::runtime_error("num_layers does not match the supported layer count.");
    }
    for (size_t i = 0; i < config.layers.size(); ++i) {
        const auto& layer = config.layers[i];
        if (layer.buttons.values.size() != layout.button_count() ||
            layer.knobs.size() != layout.encoder_count()) {
            throw std::runtime_error("Layer " + std::to_string(i + 1) +
                ": button or encoder count does not match device_type.");
        }
    }
    return layout;
}
