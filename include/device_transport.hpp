#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <tuple>
#include <expected>
#include <array>
#include <vector>
#include <sstream>
#include <format>

#include <hidapi/hidapi.h>

#include "logger.hpp"

struct VIDPID {
    uint16_t vendor_id;
    uint16_t product_id;
};

struct DeviceInfo {
    uint16_t vendor_id;
    uint16_t product_id;
    std::string serial_number;

    bool operator<(const DeviceInfo& other) const {
        // Сравниваем сначала по VID, а затем по PID и серйнику
        return std::tie(vendor_id, product_id, serial_number) <
               std::tie(other.vendor_id, other.product_id, other.serial_number);
    }
};

constexpr std::array<VIDPID, 3> acceptale_ids = {
    VIDPID { .vendor_id = 0x1189, .product_id = 0x8840 },
    VIDPID { .vendor_id = 0x1189, .product_id = 0x8842 },
    VIDPID { .vendor_id = 0x1189, .product_id = 0x8890 }
};

class Transport {
public:
    Transport(uint16_t vendor_id, uint16_t product_id, char* serial_number = nullptr) {
        open(vendor_id, product_id, serial_number);
    }

    ~Transport() {
        close();
    }

    // Перечисление с возможными кодами ошибок
    enum class TransportError : uint8_t {
        HidapiInitError = 0,
        UnknownError = 255
    };

    static std::expected<std::map<DeviceInfo, std::string>, TransportError> enumerate_acceptable_devices(uint16_t vendor_id = 0, uint16_t product_id = 0) {
        std::map<DeviceInfo, std::string> filtered_devices;
        // Инициализация библиотеки HIDAPI
        if (hid_init() < 0) {
            LOG_E("Ошибка инициализации HIDAPI при опросе доступных устройств.");
            return std::unexpected(TransportError::HidapiInitError);
        }

        // Если VID&PID установлены, опрашиваем только устройства с подобными идентификаторами
        // В противном случае, опрашиваем все допустимые комбинации идентификаторов
        if (vendor_id && product_id) {
            enumerate(vendor_id, product_id, filtered_devices);
        } else {
            for (auto id : acceptale_ids) {
                enumerate(id.vendor_id, id.product_id, filtered_devices);
            }
        }

        hid_exit();

        return filtered_devices;
    }

    bool connected() {
        return handle != nullptr;
    }

    int send(const uint8_t* data, const uint8_t size)  {
        if (!connected()) {
            LOG_E("Устройство {} не подключено.", info());
            return -1;
        }
        if (size == 0) {
            LOG_W("Нет данных для отправки.");
            return 0;
        }
        int bytes_written = hid_write(handle, data, size);
        if (bytes_written < 0) {
            LOG_E("Не удалось записать данные на устройство {}.", info());
            close();
        }
        return bytes_written;
    }

    int receive(uint8_t* data) {
        if (!connected()) {
            LOG_E("Устройство {} не подключено.", info());
            return -1;
        }
        LOG_D("Ожидание данных (неблокирующее чтение)...");

        // Длительность таймаута в миллисекундах
        int timeout_ms = 50;

        // hid_read_timeout блокируется до тех пор, пока устройство не отправит отчёт или пока не истечет время таймаута
        int bytes_read = hid_read_timeout(handle, data, response_max_size, timeout_ms);

        if (bytes_read < 0) {
            LOG_E("Ошибка чтения данных из устройства {}.", info());
            close();
        } else {
            LOG_D("Прочитано байт: {}:", bytes_read);
            if (bytes_read > 0) {
                std::stringstream ss("");
                for (int i = 0; i < bytes_read; ++i) {
                    ss << std::format("{:02x}", static_cast<int>(data[i])) << " ";
                }
                LOG_D("Данные: {}", ss.str().c_str());
            }
        }
        return bytes_read;
    }

    static std::string info(uint16_t vid, uint16_t pid) {
        return std::format("VID={:#04x} PID={:#04x}", vid, pid);
    }

    std::string info() {
        return std::format("VID={:#04x} PID={:#04x}", vendor_id, product_id);
    }

    static constexpr uint8_t response_max_size = 72;
    static constexpr uint8_t packet_max_size = 65;

private:
    bool validate() {
        if (vendor_id == 0x1189) {
            switch (product_id) {
                case 0x8840:
                case 0x8842:
                case 0x8890:
                    return true;
            }
        }
        return false;
    }

    void open(const uint16_t vendor_id, const uint16_t product_id, const char* serial_number = nullptr) {
        this->vendor_id = vendor_id;
        this->product_id = product_id;
        this->handle = nullptr;

        if (!validate()) {
            LOG_E("Недопустимые VID/PID.");
            return;
        }

        // Инициализация библиотеки HIDAPI
        if (hid_init() < 0) {
            LOG_F("Не удалось инициализировать HIDAPI.");
            return;
        }

        // Открытие устройства
        if (serial_number) {
            std::wstring sn = charToWString(serial_number);
            handle = hid_open(vendor_id, product_id, sn.c_str());
        } else {
            handle = hid_open(vendor_id, product_id, nullptr);
        }
        if (!handle) {
            LOG_E("Не удалось открыть устройство {}. Проверьте VID/PID или права доступа (sudo).", info());
            hid_exit();
            return;
        }

        LOG_I("Успешное подключение к устройству {}.", info());
    }

    static void enumerate(uint16_t vid, uint16_t pid, std::map<DeviceInfo, std::string>& filtered_devices) {
        struct hid_device_info *devs, *cur_dev;

        // Получение списка всех HID-устройств
        // Если передать (0, 0), функция вернет абсолютно все устройства.
        // Можно указать конкретные (vendor_id, product_id) для фильтрации.
        devs = hid_enumerate(vid, pid);
        cur_dev = devs;
        
        if (devs) {
            // Обход списка устройств
            while (cur_dev) {
                LOG_D("Устройство обнаружено:");
                LOG_D("  {}", info(cur_dev->vendor_id, cur_dev->product_id));
                LOG_D("  Путь: {}", cur_dev->path);
                
                // Вывод строк (они хранятся в формате wchar_t)
                std::string serial_number = wcharToString(cur_dev->serial_number);
                std::string manufacturer_string = wcharToString(cur_dev->manufacturer_string);
                std::string product_string = wcharToString(cur_dev->product_string);
                LOG_D("  Серийник: {}", serial_number);
                LOG_D("  Производитель: {}", manufacturer_string);
                LOG_D("  Продукт: {}", product_string);
                
                LOG_D("  Интерфейс: {}", cur_dev->interface_number);
                LOG_D("-----------------------------------------\n");

                std::string device_description = info(cur_dev->vendor_id, cur_dev->product_id) + " SN=" + serial_number;

                filtered_devices.insert(std::make_pair(DeviceInfo { .vendor_id = cur_dev->vendor_id,
                    .product_id = cur_dev->product_id,
                    .serial_number =  serial_number}, device_description));
                
                cur_dev = cur_dev->next;
            }

            // Освобождение памяти, выделенной под список устройств
            hid_free_enumeration(devs);
        } else {
            LOG_I("HID-устройства не найдены по маске {}.", info(vid, pid));
        }
    }

    void close() {
        // Закрытие дескриптора и освобождение ресурсов
        if (handle) {
            hid_close(handle);
            handle = nullptr;
        }
        hid_exit();
        LOG_I("Успешное отключение от устройства {}.", info());
    }

    static std::string wcharToString(const wchar_t* wide_str) {
        if (!wide_str) {
            return "";
        }
        // Устанавливаем локаль в значение по умолчанию для системы, чтобы корректно обрабатывать локальные кодировки.
        std::setlocale(LC_CTYPE, ""); 
    
        std::mbstate_t state = std::mbstate_t();
        
        // Рассчитываем требуемый размер целевого буфера.
        size_t len = std::wcsrtombs(nullptr, &wide_str, 0, &state);
        if (len == static_cast<size_t>(-1)) {
            return ""; // Ошибка преобразования (обнаружен недопустимый символ)
        }
    
        // Выделяем буфер и выполняем преобразование
        std::vector<char> buffer(len + 1);
        std::wcsrtombs(buffer.data(), &wide_str, buffer.size(), &state);
    
        return std::string(buffer.data());
    }

    static std::wstring charToWString(const char* c_str) {
        if (!c_str) return L"";
    
        // 1. Determine the required size for the wide string buffer
        size_t new_size = std::mbstowcs(nullptr, c_str, 0) + 1;
        if (new_size == 0) return L""; // Conversion error
    
        // 2. Allocate a buffer inside a temporary std::wstring
        std::wstring wstr(new_size, L'\0');
    
        // 3. Perform the actual conversion
        std::mbstowcs(&wstr[0], c_str, new_size);
    
        // 4. Trim the trailing null terminator character
        wstr.resize(new_size - 1); 
        
        return wstr;
    }

    uint16_t vendor_id = 0;
    uint16_t product_id = 0;
    hid_device* handle = nullptr;
};
