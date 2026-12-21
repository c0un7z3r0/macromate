#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>

#include "device_config_structs.hpp"

struct EncoderKeyIds {
    uint8_t ccw;
    uint8_t press;
    uint8_t cw;
};

// Logical numbering is zero-based in the config vectors. HID key IDs
// are one-based. The 12K4E special layout is defined only here.
class DeviceLayout {
public:
    DeviceLayout(size_t buttons, size_t encoders)
        : buttons_(buttons), encoders_(encoders) {
        constexpr size_t max_id = std::numeric_limits<uint8_t>::max();
        if (buttons > max_id || encoders > (max_id - buttons) / 3) {
            throw std::runtime_error("Слишком много назначений на одном слое.");
        }
    }

    static DeviceLayout from_device_type(const DeviceType& type) {
        if (type.num_keys < 0 || type.num_encoders < 0) {
            throw std::runtime_error("Недопустимая раскладка устройства.");
        }
        return DeviceLayout(static_cast<size_t>(type.num_keys),
                            static_cast<size_t>(type.num_encoders));
    }

    size_t button_count() const noexcept { return buttons_; }
    size_t encoder_count() const noexcept { return encoders_; }
    size_t assignment_count() const noexcept { return buttons_ + 3 * encoders_; }

    uint8_t button_id(size_t index) const {
        if (index >= buttons_) {
            throw std::out_of_range("Некорректный индекс кнопки.");
        }
        return static_cast<uint8_t>(index + 1);
    }

    EncoderKeyIds encoder_ids(size_t logical_index) const {
        if (logical_index >= encoders_) {
            throw std::out_of_range("Некорректный индекс энкодера.");
        }
        const size_t slot = special_12k4e() ? (logical_index + 1) % encoders_ : logical_index;
        const size_t first = buttons_ + 3 * slot + 1;
        return {static_cast<uint8_t>(first), static_cast<uint8_t>(first + 1),
                static_cast<uint8_t>(first + 2)};
    }

    // Keep programming in ascending HID ID order (E4,E1,E2,E3 on 12K4E).
    size_t encoder_index_for_wire_slot(size_t slot) const {
        if (slot >= encoders_) {
            throw std::out_of_range("Некорректный HID-слот энкодера.");
        }
        return special_12k4e() ? (slot + encoders_ - 1) % encoders_ : slot;
    }

    // 884x read request represents the first three directions of E4
    // as buttons. This does not change the actual logical layout.
    DeviceType read_request_type_884x() const noexcept {
        if (special_12k4e()) {
            return {static_cast<int>(buttons_ + 3), static_cast<int>(encoders_ - 1)};
        }
        return {static_cast<int>(buttons_), static_cast<int>(encoders_)};
    }

private:
    bool special_12k4e() const noexcept { return buttons_ == 12 && encoders_ == 4; }

    size_t buttons_;
    size_t encoders_;
};
