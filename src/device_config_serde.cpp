#include <glaze/core/opts.hpp>

#include "device_config_serde.hpp"
#include "logger.hpp"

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
        LOG_E("Невозможно определить тип файла конфигурации.");
        config_file_type = DeviceConfigFileType::Unknown;
    }
}

void DeviceConfigSerDe::serialize_device_config(const DeviceConfig& config) {
    switch (config_file_type) {
    case DeviceConfigFileType::JSON:
        return serialize_json(config);
    case DeviceConfigFileType::YAML:
        return serialize_yaml(config);
    case DeviceConfigFileType::TOML:
        return serialize_toml(config);
    default:
        LOG_E("Невозможно сериализовать файл конфигурации: {}. Неизвестный тип файла.", config_file);
        return;
    }
}

void DeviceConfigSerDe::deserialize_device_config(DeviceConfig& config) {
    switch (config_file_type) {
    case DeviceConfigFileType::JSON:
        return deserialize_json(config);
    case DeviceConfigFileType::YAML:
        return deserialize_yaml(config);
    case DeviceConfigFileType::TOML:
        return deserialize_toml(config);
    default:
        LOG_E("Невозможно десериализовать файл конфигурации: {}. Неизвестный тип файла.", config_file);
        return;
    }
}

void DeviceConfigSerDe::serialize_json(const DeviceConfig& config) {
    std::string json_data;
    auto error = glz::write_file_json(config, config_file, json_data);
    if (error) {
        log_error_ctx(error);
        return;
    }
    LOG_D("JSON: {}", json_data);
}

void DeviceConfigSerDe::serialize_yaml(const DeviceConfig& config) {
    std::string yaml_data;
    auto error = glz::write_file_yaml(config, config_file, yaml_data);
    if (error) {
        log_error_ctx(error);
        return;
    }
    LOG_D("YAML: {}", yaml_data);
}

void DeviceConfigSerDe::serialize_toml(const DeviceConfig& config) {
    std::string toml_data;
    auto error = glz::write_file_toml(config, config_file, toml_data);
    if (error) {
        log_error_ctx(error);
        return;
    }
    LOG_D("TOML: {}", toml_data);
}

void DeviceConfigSerDe::deserialize_json(DeviceConfig& config) {
    std::string json_data;
    auto error = glz::read_file_json(config, config_file, json_data);
    if (error) {
        log_error_ctx(error);
        return;
    }
    LOG_D("JSON: {}", json_data);
}

void DeviceConfigSerDe::deserialize_yaml(DeviceConfig& config) {
    std::string yaml_data;
    auto error = glz::read_file_yaml(config, config_file, yaml_data);
    if (error) {
        log_error_ctx(error);
        return;
    }
    LOG_D("YAML: {}", yaml_data);
}

void DeviceConfigSerDe::deserialize_toml(DeviceConfig& config) {
    std::string toml_data;
    auto error = glz::read_file_toml(config, config_file, toml_data);
    if (error) {
        log_error_ctx(error);
        return;
    }
    LOG_D("TOML: {}", toml_data);
}

void DeviceConfigSerDe::log_error_ctx(glz::error_ctx& ec) {
    LOG_E("Контекст ошибки: Код={} Количество={} Сообщение={}.",
          static_cast<size_t>(ec.ec),
          ec.count,
          ec.custom_error_message);
}
