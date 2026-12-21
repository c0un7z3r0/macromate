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
    // Ошибка вложенного массива должна обнаружиться до записи файла.
    for (const auto& layer : config.layers) {
        if (!glz::write_json(layer.buttons.values)) {
            throw std::runtime_error("Не удалось сериализовать массив кнопок.");
        }
    }
    switch (config_file_type) {
    case DeviceConfigFileType::JSON:
        serialize_json(config);
        break;
    case DeviceConfigFileType::YAML:
        serialize_yaml(config);
        break;
    case DeviceConfigFileType::TOML:
        serialize_toml(config);
        break;
    default:
        throw std::runtime_error("Неизвестный тип файла конфигурации: " + config_file);
    }
    for (const auto& layer : config.layers) {
        if (layer.buttons.codec_error) {
            throw std::runtime_error("Не удалось сериализовать массив кнопок.");
        }
    }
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
        throw std::runtime_error("Неизвестный тип файла конфигурации: " + config_file);
    }
    for (const auto& layer : parsed.layers) {
        if (layer.buttons.codec_error) {
            throw std::runtime_error("Некорректный JSON-массив кнопок.");
        }
    }
    config = std::move(parsed);
}

void DeviceConfigSerDe::serialize_json(const DeviceConfig& config) {
    std::string json_data;
    auto error = glz::write_file_json(config, config_file, json_data);
    if (error) {
        log_error_ctx(error);
        throw std::runtime_error("Ошибка обработки файла конфигурации: " + config_file);
    }
    LOG_D("JSON: {}", json_data);
}

void DeviceConfigSerDe::serialize_yaml(const DeviceConfig& config) {
    std::string yaml_data;
    auto error = glz::write_file_yaml(config, config_file, yaml_data);
    if (error) {
        log_error_ctx(error);
        throw std::runtime_error("Ошибка обработки файла конфигурации: " + config_file);
    }
    LOG_D("YAML: {}", yaml_data);
}

void DeviceConfigSerDe::serialize_toml(const DeviceConfig& config) {
    std::string toml_data;
    auto error = glz::write_file_toml(config, config_file, toml_data);
    if (error) {
        log_error_ctx(error);
        throw std::runtime_error("Ошибка обработки файла конфигурации: " + config_file);
    }
    LOG_D("TOML: {}", toml_data);
}

void DeviceConfigSerDe::deserialize_json(DeviceConfig& config) {
    std::string json_data;
    auto error = glz::read_file_json(config, config_file, json_data);
    if (error) {
        log_error_ctx(error);
        throw std::runtime_error("Ошибка обработки файла конфигурации: " + config_file);
    }
    LOG_D("JSON: {}", json_data);
}

void DeviceConfigSerDe::deserialize_yaml(DeviceConfig& config) {
    std::string yaml_data;
    auto error = glz::read_file_yaml(config, config_file, yaml_data);
    if (error) {
        log_error_ctx(error);
        throw std::runtime_error("Ошибка обработки файла конфигурации: " + config_file);
    }
    LOG_D("YAML: {}", yaml_data);
}

void DeviceConfigSerDe::deserialize_toml(DeviceConfig& config) {
    std::string toml_data;
    auto error = glz::read_file_toml(config, config_file, toml_data);
    if (error) {
        log_error_ctx(error);
        throw std::runtime_error("Ошибка обработки файла конфигурации: " + config_file);
    }
    LOG_D("TOML: {}", toml_data);
}

void DeviceConfigSerDe::log_error_ctx(glz::error_ctx& ec) {
    LOG_E("Контекст ошибки: Код={} Количество={} Сообщение={}.",
          static_cast<size_t>(ec.ec),
          ec.count,
          ec.custom_error_message);
}
