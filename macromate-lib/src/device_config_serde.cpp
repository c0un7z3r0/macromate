#include <glaze/core/opts.hpp>

#include "device_config_serde.hpp"
#include "logger.hpp"
#include "atomic_config_file.hpp"
#include "device_config_validation.hpp"

namespace {
std::runtime_error config_file_error(const std::string& path, const glz::error_ctx& error) {
    return std::runtime_error("Failed to process file " + path +
        "; code " + std::to_string(static_cast<size_t>(error.ec)) +
        ", position " + std::to_string(error.count) +
        (error.custom_error_message.empty() ? std::string{} :
            ": " + std::string(error.custom_error_message)));
}
} // namespace

DeviceConfigSerDe::DeviceConfigSerDe(const std::string& config_file) {
    set_config_file(config_file);
}

DeviceConfigSerDe::~DeviceConfigSerDe() {
}

void DeviceConfigSerDe::set_config_file(const std::string& config_file) {
    this->config_file = config_file;

    if (config_file.ends_with(".json")) {
        config_file_type = DeviceConfigFileType::JSON;
    } else if (config_file.ends_with(".yaml")) {
        config_file_type = DeviceConfigFileType::YAML;
    } else if (config_file.ends_with(".toml")) {
        config_file_type = DeviceConfigFileType::TOML;
    } else {
        LOG_E("Cannot determine the configuration file format.");
        config_file_type = DeviceConfigFileType::Unknown;
    }
}

void DeviceConfigSerDe::serialize_device_config(const DeviceConfig& config, ConfigWritePolicy policy) {
    validate_config_shape(config);
    if (config_file_type == DeviceConfigFileType::Unknown) {
        throw std::runtime_error("Unknown configuration file format: " + config_file);
    }
    // Serialize only into the temporary file. Validate nested errors before
    // committing the rename, not after we have overwritten the destination.
    atomic_config_write(config_file, [&](const std::string& temporary) {
        switch (config_file_type) {
        case DeviceConfigFileType::JSON: serialize_json(config, temporary); break;
        case DeviceConfigFileType::YAML: serialize_yaml(config, temporary); break;
        case DeviceConfigFileType::TOML: serialize_toml(config, temporary); break;
        default: throw std::runtime_error("Unknown configuration file format: " + config_file);
        }
        for (const auto& layer : config.layers) {
            if (layer.buttons.codec_error) {
                throw std::runtime_error("Failed to serialize the button array.");
            }
        }
    }, policy);
}

void DeviceConfigSerDe::deserialize_device_config(DeviceConfig& config) {
    DeviceConfig parsed{};
    switch (config_file_type) {
    case DeviceConfigFileType::JSON:
        deserialize_json(parsed);
        break;
    case DeviceConfigFileType::YAML:
        deserialize_yaml(parsed);
        break;
    case DeviceConfigFileType::TOML:
        deserialize_toml(parsed);
        break;
    default:
        throw std::runtime_error("Unknown configuration file format: " + config_file);
    }
    for (const auto& layer : parsed.layers) {
        if (layer.buttons.codec_error) {
            throw std::runtime_error("Invalid JSON button array.");
        }
    }
    validate_config_shape(parsed);
    config = std::move(parsed);
}

void DeviceConfigSerDe::serialize_json(const DeviceConfig& config, const std::string& output_path) {
    std::string json_data;
    auto error = glz::write_file_json(config, output_path, json_data);
    if (error) {
        log_error_ctx(error);
        throw config_file_error(config_file, error);
    }
    LOG_T("JSON: {}", json_data);
}

void DeviceConfigSerDe::serialize_yaml(const DeviceConfig& config, const std::string& output_path) {
    std::string yaml_data;
    auto error = glz::write_file_yaml(config, output_path, yaml_data);
    if (error) {
        log_error_ctx(error);
        throw config_file_error(config_file, error);
    }
    LOG_T("YAML: {}", yaml_data);
}

void DeviceConfigSerDe::serialize_toml(const DeviceConfig& config, const std::string& output_path) {
    std::string toml_data;
    auto error = glz::write_file_toml(config, output_path, toml_data);
    if (error) {
        log_error_ctx(error);
        throw config_file_error(config_file, error);
    }
    LOG_T("TOML: {}", toml_data);
}

void DeviceConfigSerDe::deserialize_json(DeviceConfig& config) {
    std::string json_data;
    auto error = glz::read_file_json(config, config_file, json_data);
    if (error) {
        log_error_ctx(error);
        throw config_file_error(config_file, error);
    }
    LOG_T("JSON: {}", json_data);
}

void DeviceConfigSerDe::deserialize_yaml(DeviceConfig& config) {
    std::string yaml_data;
    auto error = glz::read_file_yaml(config, config_file, yaml_data);
    if (error) {
        log_error_ctx(error);
        throw config_file_error(config_file, error);
    }
    LOG_T("YAML: {}", yaml_data);
}

void DeviceConfigSerDe::deserialize_toml(DeviceConfig& config) {
    std::string toml_data;
    auto error = glz::read_file_toml(config, config_file, toml_data);
    if (error) {
        log_error_ctx(error);
        throw config_file_error(config_file, error);
    }
    LOG_T("TOML: {}", toml_data);
}

void DeviceConfigSerDe::log_error_ctx(glz::error_ctx& ec) {
    LOG_E("Error context: code={}, offset={}, message={}.",
          static_cast<size_t>(ec.ec),
          ec.count,
          ec.custom_error_message);
}
