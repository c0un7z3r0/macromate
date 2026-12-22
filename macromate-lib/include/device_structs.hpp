#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>
#include <bit>

#include <magic_enum/magic_enum.hpp>

/// Native LED behavior identifiers.
enum class LedMode : uint8_t {
    Off = 0,
    Backlight = 1,
    Shock,
    Shock2,
    Press
};

/// Predefined LED color identifiers, not arbitrary RGB values.
enum class LedColor : uint8_t {
    White = 0,
    Red = 1,
    Orange = 2,
    Yellow = 3,
    Green = 4,
    Cyan = 5,
    Blue = 6,
    Purple = 7
};

template<typename T, typename F>
static T try_parse_enum_from_string(const std::string& to_parse, T default_if_failed, F&& callback_if_failed) {
    auto parsed = magic_enum::enum_cast<T>(to_parse, magic_enum::case_insensitive);

    if (parsed.has_value()) {
        return static_cast<T>(parsed.value());
    }

    if (callback_if_failed) {
        callback_if_failed(to_parse);
    }

    return default_if_failed;
}

template<typename T>
static size_t get_enum_as_uint_from_string(const std::string& to_parse) {
    auto parsed = magic_enum::enum_cast<T>(to_parse, magic_enum::case_insensitive);

    if (parsed.has_value()) {
        return static_cast<size_t>(parsed.value());
    }

    return ~0UL;
}

/// Action type stored in a HID mapping.
enum class KeyType : uint8_t {
    WellKnownKey = 0x01,
    MultimediaKey = 0x02,
    Mouse = 0x03,
};

/// A decoded report, independent of the wire layout and host alignment.
struct DecodedKeyMapping {
    uint8_t key_id{};
    uint8_t layer{};
    std::string value;
};

/// USB keyboard modifier bitmap.
enum class KeyModMask : uint8_t {
    Ctrl   = 0b00000001,
    Shift  = 0b00000010,
    Alt    = 0b00000100,
    Cmd    = 0b00001000,
    RCtrl  = 0b00010000,
    RShift = 0b00100000,
    RAlt   = 0b01000000,
    RWin   = 0b10000000
};

namespace magic_enum::customize {
    template <>
    struct enum_range<KeyModMask> {
        static constexpr std::ptrdiff_t min = static_cast<std::ptrdiff_t>(KeyModMask::Ctrl);
        static constexpr std::ptrdiff_t max = static_cast<std::ptrdiff_t>(KeyModMask::RWin);
    };
}

/// USB HID keyboard usage codes supported by the text grammar.
enum class WellKnownCode : uint8_t {
    A = 0x04,
    B,
    C,
    D,
    E,
    F,
    G,
    H,
    I,
    J,
    K,
    L,
    M,
    N,
    O,
    P,
    Q,
    R,
    S,
    T,
    U,
    V,
    W,
    X,
    Y,
    Z,
    N1,
    N2,
    N3,
    N4,
    N5,
    N6,
    N7,
    N8,
    N9,
    N0,
    Enter,
    Escape,
    Backspace,
    Tab,
    Space,
    Minus,
    Equal,
    LeftBracket,
    RightBracket,
    Backslash,
    NonUSHash,
    Semicolon,
    Quote,
    Grave,
    Comma,
    Dot,
    Slash,
    CapsLock,
    F1,
    F2,
    F3,
    F4,
    F5,
    F6,
    F7,
    F8,
    F9,
    F10,
    F11,
    F12,
    PrintScreen,
    ScrollLock,
    Pause,
    Insert,
    Home,
    PageUp,
    Delete,
    End,
    PageDown,
    Right,
    Left,
    Down,
    Up,
    NumLock,
    NumPadSlash,
    NumPadAsterisk,
    NumPadMinus,
    NumPadPlus,
    NumPadEnter,
    NumPad1,
    NumPad2,
    NumPad3,
    NumPad4,
    NumPad5,
    NumPad6,
    NumPad7,
    NumPad8,
    NumPad9,
    NumPad0,
    NumPadDot,
    NonUSBackslash,
    Application,
    Power,
    NumPadEqual,
    F13,
    F14,
    F15,
    F16,
    F17,
    F18,
    F19,
    F20,
    F21,
    F22,
    F23,
    F24,
};

namespace magic_enum::customize {
    template <>
    struct enum_range<WellKnownCode> {
        static constexpr std::ptrdiff_t min = static_cast<std::ptrdiff_t>(WellKnownCode::A);
        static constexpr std::ptrdiff_t max = static_cast<std::ptrdiff_t>(WellKnownCode::F24);
    };
}

/// USB HID consumer usage codes supported by the text grammar.
enum class MultimediaCode : uint16_t {
    ScreenBrightnessUp = 0x6f,
    ScreenBrightnessDown = 0x70,

    Next = 0xb5,
    Previous = 0xb6,
    Stop = 0xb7,
    Play = 0xcd,

    Mute = 0xe2,
    VolumeUp = 0xe9,
    VolumeDown = 0xea,

    Favorites = 0x182,
    Calculator = 0x192,
    ScreenLock = 0x19e,

    WebPageHome = 0x0223,
    WebPageBack = 0x0224,
    WebPageForward = 0x0225,
};

namespace magic_enum::customize {
    template <>
    struct enum_range<MultimediaCode> {
        static constexpr std::ptrdiff_t min = static_cast<std::ptrdiff_t>(MultimediaCode::ScreenBrightnessUp);
        static constexpr std::ptrdiff_t max = static_cast<std::ptrdiff_t>(MultimediaCode::WebPageForward);
    };
}

/// Mouse button bit mask.
enum class MouseClickCode :  uint8_t {
    Left = 0x01,
    Right = 0x02,
    Middle = 0x04,
};

namespace magic_enum::customize {
    template <>
    struct enum_range<MouseClickCode> {
        static constexpr std::ptrdiff_t min = static_cast<std::ptrdiff_t>(MouseClickCode::Left);
        static constexpr std::ptrdiff_t max = static_cast<std::ptrdiff_t>(MouseClickCode::Middle);
    };
}

static void append_key_mod_to(std::string& str, uint8_t key_mod) {
    uint8_t appends = 0;
    for (uint8_t i = 0; i < 8; i++) {
        uint8_t mask = 1 << i;
        if ((key_mod & mask) == mask) {
            if (appends > 0) {
                str.append("-");
            }
            str.append(magic_enum::enum_name(static_cast<KeyModMask>(mask)));
            appends++;
        }
    }
}

static void append_key_code_to(std::string& str, uint8_t key_code) {
    const auto name = magic_enum::enum_name(static_cast<WellKnownCode>(key_code));
    if (name.empty()) {
        throw std::runtime_error("Unknown HID keyboard usage: " + std::to_string(key_code));
    }
    str.append(name);
}

static void append_multimedia_key_code_to(std::string& str, uint16_t key_code) {
    const auto name = magic_enum::enum_name(static_cast<MultimediaCode>(key_code));
    if (name.empty()) {
        throw std::runtime_error("Unknown HID consumer usage: " + std::to_string(key_code));
    }
    str.append(name);
}

static void append_mouse_click_code_to(std::string& str, uint8_t key_code) {
    uint8_t appends = 0;
    for (uint8_t i = 0; i < 3; i++) {
        uint8_t mask = 1 << i;
        if ((key_code & mask) == mask) {
            if (appends > 0) {
                str.append("+");
            }
            str.append(magic_enum::enum_name(static_cast<MouseClickCode>(mask)));
            appends++;
        }
    }
}

static void append_mouse_move_to(std::string& str, int8_t move_x, int8_t move_y) {
    str.append("move(");
    str.append(std::to_string(static_cast<int>(move_x)));
    str.append(",");
    str.append(std::to_string(static_cast<int>(move_y)));
    str.append(")");
}

static void append_mouse_drag_to(std::string &str, uint8_t key_code, int8_t move_x, int8_t move_y) {
    str.append("drag(");
    append_mouse_click_code_to(str, key_code);
    str.append(",");
    str.append(std::to_string(static_cast<int>(move_x)));
    str.append(",");
    str.append(std::to_string(static_cast<int>(move_y)));
    str.append(")");
}

static void append_mouse_wheel_to(std::string& str, int8_t wheel) {
    str.append("wheel(");
    str.append(std::to_string(static_cast<int>(wheel)));
    str.append(")");
}

/// One keyboard modifier/usage pair, independent of wire alignment.
struct KeyModAndCodeData {
    uint8_t key_mod;    // 11
    uint8_t key_code;   // 12

    void appendTo(std::string& str) const {
        if (key_mod && key_code) {
            append_key_mod_to(str, key_mod);
            str.append("-");
            append_key_code_to(str, key_code);
        } else if (key_mod && !key_code) {
            append_key_mod_to(str, key_mod);
        } else if (!key_mod && key_code) {
            append_key_code_to(str, key_code);
        }
    }

    bool empty() {
        return !key_mod && !key_code;
    }
};

/// Decoded mouse action fields.
struct MouseData {
    uint8_t key_mod;    // 11
    uint8_t key_code;   // 12
    int8_t move_x;      // 13
    int8_t move_y;      // 14
    int8_t wheel;       // 15

    void append_to(std::string& str) const {
        if (!key_mod && key_code && !move_x && !move_y && !wheel) {
            // A standalone mouse click must not be interpreted as the
            // keyboard arrow key of the same name when read back.
            str.append("click(");
            append_mouse_click_code_to(str, key_code);
            str.append(")");
        } else if (key_mod && key_code && !move_x && !move_y && !wheel) {
            // Mod+Click
            append_key_mod_to(str, key_mod);
            str.append("-click(");
            append_mouse_click_code_to(str, key_code);
            str.append(")");
        } else if (!key_mod && !key_code && (move_x || move_y) && !wheel) {
            // Move
            append_mouse_move_to(str, move_x, move_y);
        } else if (key_mod && !key_code && (move_x || move_y) && !wheel) {
            // Mod+Move
            append_key_mod_to(str, key_mod);
            str.append("-");
            append_mouse_move_to(str, move_x, move_y);
        } else if (!key_mod && key_code && (move_x || move_y) && !wheel) {
            // Drag
            append_mouse_drag_to(str, key_code, move_x, move_y);
        } else if (key_mod && key_code && (move_x || move_y) && !wheel) {
            // Mod+Drag
            append_key_mod_to(str, key_mod);
            str.append("-");
            append_mouse_drag_to(str, key_code, move_x, move_y);
        } else if (!key_mod && !key_code && !move_x && !move_y && wheel) {
            // Wheel
            append_mouse_wheel_to(str, wheel);
        } else if (key_mod && !key_code && !move_x && !move_y && wheel) {
            // Mod+Wheel
            append_key_mod_to(str, key_mod);
            str.append("-");
            append_mouse_wheel_to(str, wheel);
        }
    }
};
