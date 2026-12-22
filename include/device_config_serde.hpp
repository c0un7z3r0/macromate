#pragma once

#include <string>
#include <stdexcept>
#include <utility>

#include <glaze/glaze.hpp>
#include <glaze/yaml.hpp>
#include <glaze/toml.hpp>
#include <glaze/core/context.hpp>

#include "device_config_structs.hpp"

enum DeviceConfigFileType {
    Unknown, JSON, YAML, TOML
};

template <>
struct glz::meta<DeviceType> {
    using T = DeviceType;
    static constexpr auto value = object(
        "num_keys", &T::num_keys,
        "num_encoders", &T::num_encoders
    );
};

template <>
struct glz::meta<Buttons> {
    using T = Buttons;
    
    // Лямбда для записи: сериализует вектор в JSON-строку [] и возвращает её как представление
    static constexpr auto to_json = [](const T& s) -> std::string_view {
        auto json = glz::write_json(s.values);
        s.codec_error = !json.has_value();
        s.buffer = json ? std::move(*json) : std::string{};
        return s.buffer;
    };

    // Лямбда для чтения: получает строку из файла и преобразует её обратно в вектор
    static constexpr auto from_json = [](T& s, const std::string& str) {
        s.codec_error = static_cast<bool>(glz::read_json(s.values, str));
    };

    // glz::custom указывает Glaze полностью заменить стандартное поведение для Buttons
    static constexpr auto value = glz::custom<from_json, to_json>;
};

template <>
struct glz::meta<Knob> {
    using T = Knob;
    static constexpr auto value = object(
        "ccw", &T::ccw,
        "press", &T::press,
        "cw", &T::cw
    );
};

template <>
struct glz::meta<Layer> {
    using T = Layer;
    static constexpr auto value = object(
        "buttons", &T::buttons,
        "knobs", &T::knobs
    );
};

template <>
struct glz::meta<DeviceConfig> {
    using T = DeviceConfig;
    static constexpr auto value = object(
        "device_type", &T::device_type,
        "num_layers", &T::num_layers,
        "layers", &T::layers
    );
};

class DeviceConfigSerDe {
    public:
        DeviceConfigSerDe(const std::string& config_file);
        ~DeviceConfigSerDe();

        void set_config_file(const std::string& config_file);

        void serialize_device_config(const DeviceConfig& config);
        void deserialize_device_config(DeviceConfig& config);

    private:
        void serialize_json(const DeviceConfig& config, const std::string& output_path);
        void serialize_yaml(const DeviceConfig& config, const std::string& output_path);
        void serialize_toml(const DeviceConfig& config, const std::string& output_path);
        void deserialize_json(DeviceConfig& config);
        void deserialize_yaml(DeviceConfig& config);
        void deserialize_toml(DeviceConfig& config);

        void log_error_ctx(glz::error_ctx& ec);

        std::string config_file { "" };
        DeviceConfigFileType config_file_type = DeviceConfigFileType::Unknown;
};
