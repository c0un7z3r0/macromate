#pragma once

#include <array>
#include <cstring>
#include <optional>
#include <vector>

#include "device_transport.hpp"

using DevicePacket = std::array<uint8_t, Transport::packet_max_size>;

using OptionalDevicePacket = std::optional<DevicePacket>;

class BaseDeviceProto {
public:
    // Вспомогательная шаблонная функция для создания одного массива
    template <size_t N>
    static DevicePacket get_packet(const uint8_t (&sequence)[N]) {
        // 1. Проверка размера на этапе компиляции
        static_assert(N <= sizeof(DevicePacket), "Sequence size exceeds maximum packet size!");
        
        // 2. Создаем зануленный пакет
        DevicePacket packet{};
        
        // 3. Копируем данные
        std::memcpy(packet.data(), sequence, N);

        return packet;
    }

    // Вспомогательная шаблонная функция для записи одного массива в вектор
    template <size_t N>
    static void append_packet(std::vector<DevicePacket>& vec, const uint8_t (&sequence)[N]) {
        // 1. Проверка размера на этапе компиляции
        static_assert(N <= sizeof(DevicePacket), "Sequence size exceeds maximum packet size!");
        
        // 2. Создаем зануленный пакет прямо в векторе
        vec.emplace_back(DevicePacket{});
        
        // 3. Копируем данные
        std::memcpy(vec.back().data(), sequence, N);
    }

    // Основная функция-фабрика
    template <typename... Args>
    static std::vector<DevicePacket> make_packet_sequence(const Args&... sequences) {
        std::vector<DevicePacket> packets;
        
        // Выделяем память под точное количество аргументов
        packets.reserve(sizeof...(sequences));
        
        // Магия C++17 (Fold Expression): вызывает append_packet для каждого переданного массива
        (append_packet(packets, sequences), ...);
        
        return packets;
    }
};
