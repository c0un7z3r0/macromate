#pragma once

#include <string>
#include <stdexcept>
#include <utility>

#include <glaze/glaze.hpp>
#include <glaze/yaml.hpp>
#include <glaze/toml.hpp>
#include <glaze/core/context.hpp>

#include "device_config_structs.hpp"
#include "config_write_policy.hpp"

/// Configuration formats selected by filename extension.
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
    
    // Serialize the vector to a JSON array string and return a view of its buffer.
    static constexpr auto to_json = [](const T& s) -> std::string_view {
        auto json = glz::write_json(s.values);
        s.codec_error = !json.has_value();
        s.buffer = json ? std::move(*json) : std::string{};
        return s.buffer;
    };

    // Deserialize the nested JSON array string into the vector.
    static constexpr auto from_json = [](T& s, const std::string& str) {
        s.codec_error = static_cast<bool>(glz::read_json(s.values, str));
    };

    // Use custom serialization for Buttons.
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

/// Serialize and deserialize configurations in JSON, YAML and TOML.
class DeviceConfigSerDe {
    public:
        /// Select a configuration path and infer its format.
        DeviceConfigSerDe(const std::string& config_file);
        ~DeviceConfigSerDe();

        /// Change the configuration path and infer its format.
        void set_config_file(const std::string& config_file);

        /// Validate and atomically save a configuration without replacing a valid file on failure.
        void serialize_device_config(const DeviceConfig& config,
            ConfigWritePolicy policy = ConfigWritePolicy::ReplaceExisting);
        /// Read into a temporary object and validate before replacing the caller’s configuration.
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
