#pragma once

#include <string>
#include <string_view>
#include <vector>

/// Empty string leaves a binding untouched; this explicit token clears it.
inline constexpr std::string_view clear_binding_token = "{clear}";

/// Configured number of physical buttons and rotary encoders.
struct DeviceType {
    int num_keys{};
    int num_encoders{};
};

/// Button assignments and transient nested JSON codec state.
struct Buttons {
    std::vector<std::string> values;

    // Internal serialization buffer.
    // Mutable because Glaze serializes a const object.
    // Used for compact serialization of the button array.
    mutable std::string buffer{};

    // Nested JSON serialization error; excluded from the file format.
    mutable bool codec_error = false;

    void clear() {
        values.clear();
    }
};

/// Three bindings for a rotary encoder: counterclockwise, press and clockwise.
struct Knob {
    std::string ccw;
    std::string press;
    std::string cw;
};

/// All control assignments for one layer.
struct Layer {
    Buttons buttons;
    std::vector<Knob> knobs;

    void clear() {
        buttons.clear();
        knobs.clear();
    }
};

/// Device layout and ordered configuration layers.
struct DeviceConfig {
    DeviceType device_type{};
    int num_layers{};
    std::vector<Layer> layers;

    void clear() {
        layers.clear();
    }
};
