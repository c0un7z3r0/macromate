#pragma once

#include <string>
#include <string_view>
#include <vector>

// Empty string leaves a binding untouched; this explicit token clears it.
inline constexpr std::string_view clear_binding_token = "{clear}";

struct DeviceType {
    int num_keys{};
    int num_encoders{};
};

struct Buttons {
    std::vector<std::string> values;

    // Внутренний буфер для работы сериализатора
    // Он должен быть mutable, чтобы его можно было изменять в константных методах Glaze
    // Нужен только для компактной сериализации массива кнопок
    mutable std::string buffer{};

    // Ошибка вложенной JSON-сериализации; не входит в формат файла.
    mutable bool codec_error = false;

    void clear() {
        values.clear();
    }
};

struct Knob {
    std::string ccw;
    std::string press;
    std::string cw;
};

struct Layer {
    Buttons buttons;
    std::vector<Knob> knobs;

    void clear() {
        buttons.clear();
        knobs.clear();
    }
};

struct DeviceConfig {
    DeviceType device_type{};
    int num_layers{};
    std::vector<Layer> layers;

    void clear() {
        layers.clear();
    }
};
