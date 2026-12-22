#include <gtest/gtest.h>

#include <algorithm>
#include <deque>
#include <stdexcept>
#include <vector>

#include "base_device.hpp"
#include "device_proto_884x.hpp"
#include "device_proto_8890.hpp"
#include "shared_functions.hpp"

namespace {
struct HidExchange {
    bool connected = true;
    std::vector<DevicePacket> sent;
    std::deque<std::vector<uint8_t>> replies;
    // -1 means no failure; otherwise return the specified result on send.
    int fail_on_send = -1;
    int write_result = -1;
    bool read_error = false;
};

class FakeTransport {
public:
    explicit FakeTransport(HidExchange& exchange) : exchange(exchange) {}

    bool connected() const { return exchange.connected; }
    std::string info() const { return "fake HID"; }

    int send(const uint8_t* data, uint8_t size) {
        DevicePacket packet{};
        std::copy_n(data, size, packet.begin());
        exchange.sent.push_back(packet);
        if (static_cast<int>(exchange.sent.size()) == exchange.fail_on_send) {
            return exchange.write_result;
        }
        return size;
    }

    int receive(uint8_t* data) {
        if (exchange.replies.empty()) {
            return exchange.read_error ? -1 : 0;
        }
        auto reply = std::move(exchange.replies.front());
        exchange.replies.pop_front();
        std::copy(reply.begin(), reply.end(), data);
        return static_cast<int>(reply.size());
    }

private:
    HidExchange& exchange;
};

using Fake8840 = Device<Protocol_8840, FakeTransport>;
using Fake8842 = Device<Protocol_8842, FakeTransport>;

template<uint8_t Count>
struct LimitedReadProtocol : Protocol_8840 {
    static constexpr DeviceCapabilities capabilities = [] {
        auto caps = Protocol_8840::capabilities;
        caps.max_layers = Count;
        return caps;
    }();
};

template<uint8_t Count>
using LimitedReadDevice = Device<LimitedReadProtocol<Count>, FakeTransport>;
using Fake8890 = Device<Protocol_8890, FakeTransport>;

KeyConfigObject keyboard_macro(size_t size) {
    KeyConfigObject result{};
    result.key_id = 1;
    result.success = true;
    result.keys.assign(size, KeyConfigSubObject{
        .type = KeyConfigSubObjectType::KEYBOARD,
        .keyboard = 0x04
    });
    return result;
}

std::vector<uint8_t> key_reply(uint8_t layer = 1, uint8_t key = 1) {
    std::vector<uint8_t> reply(65);
    reply[0] = 0x03;
    reply[1] = 0xfa;
    reply[2] = key;
    reply[3] = layer;
    reply[4] = 0x01;
    reply[10] = 0x01;
    reply[12] = 0x04;
    return reply;
}

DeviceConfig config_with_buttons(size_t count, const std::string& value) {
    DeviceConfig config{};
    config.device_type.num_keys = static_cast<int>(count);
    config.num_layers = 1;
    config.layers.resize(1);
    config.layers[0].buttons.values.assign(count, value);
    return config;
}
} // namespace

// P0-01: an all-zero fixed-size array is not an absent command.
TEST(CriticalPackets, OptionalCommandsRepresentAbsence) {
    DeviceType type{};
    EXPECT_FALSE(Protocol_8840::make_start_led_packet(1));
    EXPECT_FALSE(Protocol_8842::make_start_key_bind_packet(1));
    EXPECT_TRUE(Protocol_8840::make_device_type_packet());
    EXPECT_FALSE(Protocol_8890::make_device_type_packet());
    EXPECT_FALSE(Protocol_8890::make_read_config_packet(type, 1));
    EXPECT_TRUE(Protocol_8890::make_start_led_packet(1));
    EXPECT_TRUE(Protocol_8890::make_start_key_bind_packet(1));
}

TEST(CriticalPackets, Led8840SkipsStartBut8890SendsIt) {
    HidExchange first;
    Fake8840 device(std::in_place, first);
    device.program_led(1, LedMode::Backlight, LedColor::Red);
    ASSERT_EQ(first.sent.size(), 2);
    EXPECT_EQ(first.sent[0], Protocol_8840::make_set_led_packet(1, LedMode::Backlight, LedColor::Red));
    EXPECT_EQ(first.sent[1], Protocol_8840::make_end_led_packet());

    HidExchange second;
    Fake8890 device2(std::in_place, second);
    device2.program_led(1, LedMode::Backlight, LedColor::Red);
    ASSERT_EQ(second.sent.size(), 3);
    EXPECT_EQ(second.sent[0], *Protocol_8890::make_start_led_packet(1));
}

TEST(CriticalPackets, Keys8840SkipStart) {
    HidExchange exchange;
    Fake8840 device(std::in_place, exchange);
    KeyConfigLayers keys{{keyboard_macro(1)}};
    device.program_keys(keys);
    ASSERT_EQ(exchange.sent.size(), 4);
    EXPECT_EQ(exchange.sent.front()[0], 0x03);
    EXPECT_EQ(exchange.sent.front()[1], 0xfe);
    EXPECT_EQ(exchange.sent.front()[2], 1);
    EXPECT_EQ(exchange.sent.back()[1], 0xaa);
}

TEST(CriticalPackets, Unsupported8890ReadDoesNotSendAnything) {
    HidExchange exchange;
    Fake8890 device(std::in_place, exchange);
    EXPECT_THROW(device.fetch_device_config(), std::runtime_error);
    EXPECT_TRUE(exchange.sent.empty());
}

// P0-02: finite layer scan; exact limits before identifier narrowing.
TEST(CriticalCounters, ReadsAtMostThreeLayers) {
    HidExchange exchange;
    exchange.replies.push_back({0x03, 0xfb, 1, 0});
    for (uint8_t layer = 1; layer <= 3; ++layer) {
        exchange.replies.push_back(key_reply(layer));
        exchange.replies.emplace_back(); // End of layer.
    }
    Fake8840 device(std::in_place, exchange);
    const auto config = device.fetch_device_config();
    EXPECT_EQ(config.num_layers, 3);
    ASSERT_EQ(config.layers.size(), 3);
    EXPECT_EQ(exchange.sent.size(), 4);
}

TEST(CriticalCounters, EmptyLaterRequestedLayerIsAnError) {
    HidExchange exchange;
    exchange.replies.push_back({0x03, 0xfb, 1, 0});
    exchange.replies.push_back(key_reply());
    exchange.replies.emplace_back(); // End of first layer.
    // No answer from second layer: absence must not imply a one-layer device.
    Fake8840 device(std::in_place, exchange);
    EXPECT_THROW(device.fetch_device_config(), std::runtime_error);
    EXPECT_EQ(exchange.sent.size(), 3);
}

TEST(CriticalCounters, RejectsOversizedButtonAndKnobCounts) {
    auto valid = config_with_buttons(255, "");
    valid.layers[0].buttons.values.back() = "A";
    auto& parser = DeviceConfigValuesParser::instance();
    const auto parsed = parser.parse_config(valid);
    ASSERT_EQ(parsed[0].size(), 1);
    EXPECT_EQ(parsed[0][0].key_id, 255);

    auto buttons = config_with_buttons(256, "A");
    EXPECT_THROW(parser.parse_config(buttons), std::runtime_error);
    auto knobs = config_with_buttons(253, "");
    knobs.layers[0].knobs.resize(1);
    knobs.device_type.num_encoders = 1; // Total of 256 assignments.
    EXPECT_THROW(parser.parse_config(knobs), std::runtime_error);
    auto too_many_knobs = config_with_buttons(0, "");
    too_many_knobs.layers[0].knobs.resize(256);
    too_many_knobs.device_type.num_encoders = 256;
    EXPECT_THROW(parser.parse_config(too_many_knobs), std::runtime_error);
}

TEST(CriticalCounters, RejectsTooManyLayersBeforeWriting) {
    HidExchange exchange;
    Fake8890 device(std::in_place, exchange);
    KeyConfigLayers layers(256, KeyConfigLayer{keyboard_macro(1)});
    EXPECT_THROW(device.program_keys(layers), std::runtime_error);
    EXPECT_TRUE(exchange.sent.empty());
    EXPECT_THROW(device.program_led(0, LedMode::Off, LedColor::Red), std::runtime_error);
    EXPECT_THROW(device.program_led(4, LedMode::Off, LedColor::Red), std::runtime_error);
    EXPECT_TRUE(exchange.sent.empty());
}

// P0-03: errors terminate the operation, including partial transfers.
TEST(CriticalErrors, DisconnectedDeviceCannotReadOrWrite) {
    HidExchange exchange;
    exchange.connected = false;
    Fake8840 device(std::in_place, exchange);
    KeyConfigLayers keys{{keyboard_macro(1)}};
    EXPECT_THROW(device.fetch_device_config(), std::runtime_error);
    EXPECT_THROW(device.program_keys(keys), std::runtime_error);
    EXPECT_THROW(device.program_led(1, LedMode::Off, LedColor::Red), std::runtime_error);
    EXPECT_TRUE(exchange.sent.empty());
}

TEST(CriticalErrors, HidWriteFailureStopsRemainingCommands) {
    for (int result : {-1, 0, 64}) {
        HidExchange exchange;
        exchange.fail_on_send = 2;
        exchange.write_result = result;
        Fake8890 device(std::in_place, exchange);
        KeyConfigLayers keys{{keyboard_macro(2)}};
        EXPECT_THROW(device.program_keys(keys), std::runtime_error);
        EXPECT_EQ(exchange.sent.size(), 2);
    }
}

TEST(CriticalErrors, InvalidLaterMacroPreventsFirstWrite) {
    HidExchange exchange;
    Fake8840 device(std::in_place, exchange);
    KeyConfigLayers keys{{keyboard_macro(1)}, {keyboard_macro(257)}};
    EXPECT_THROW(device.program_keys(keys), std::runtime_error);
    EXPECT_TRUE(exchange.sent.empty());
}

TEST(CriticalErrors, ReadFailureAbortsInsteadOfScanningMoreLayers) {
    HidExchange exchange;
    exchange.replies.push_back({0x03, 0xfb, 1, 0});
    exchange.read_error = true;
    Fake8840 device(std::in_place, exchange);
    EXPECT_THROW(device.fetch_device_config(), std::runtime_error);
    EXPECT_EQ(exchange.sent.size(), 2);
}

TEST(CriticalErrors, TimeoutOrShortDeviceTypeIsAnError) {
    for (const auto& reply : std::vector<std::vector<uint8_t>>{{}, {0x03, 0xfb, 1}}) {
        HidExchange exchange;
        exchange.replies.push_back(reply);
        Fake8840 device(std::in_place, exchange);
        EXPECT_THROW(device.fetch_device_config(), std::runtime_error);
        EXPECT_EQ(exchange.sent.size(), 1);
    }
}

TEST(CriticalErrors, FirstLayerTimeoutIsAnError) {
    HidExchange exchange;
    exchange.replies.push_back({0x03, 0xfb, 1, 0});
    Fake8840 device(std::in_place, exchange);
    EXPECT_THROW(device.fetch_device_config(), std::runtime_error);
    EXPECT_EQ(exchange.sent.size(), 2);
}

TEST(CriticalErrors, IncompleteOrOversizedLayerIsAnError) {
    for (size_t count : {size_t{1}, size_t{3}}) {
        HidExchange exchange;
        exchange.replies.push_back({0x03, 0xfb, 2, 0});
        for (size_t n = 0; n < count; ++n) {
            exchange.replies.push_back(key_reply(1, static_cast<uint8_t>(n + 1)));
        }
        exchange.replies.emplace_back();
        Fake8840 device(std::in_place, exchange);
        EXPECT_THROW(device.fetch_device_config(), std::runtime_error);
        EXPECT_EQ(exchange.sent.size(), 2);
    }
}

TEST(CriticalErrors, ShortKeyReportIsAnError) {
    HidExchange exchange;
    exchange.replies.push_back({0x03, 0xfb, 1, 0});
    exchange.replies.push_back({0x03, 0xfa, 1, 1});
    Fake8840 device(std::in_place, exchange);
    EXPECT_THROW(device.fetch_device_config(), std::runtime_error);
    EXPECT_EQ(exchange.sent.size(), 2);
}

TEST(CriticalErrors, InvalidNonemptyAssignmentsAreNotSilentlySkipped) {
    auto& parser = DeviceConfigValuesParser::instance();
    for (const char* value : {"@", "ZZZNOTAKEY", "A-ZZZNOTAKEY", "A,", ",", "A,,B"}) {
        auto config = config_with_buttons(1, value);
        EXPECT_THROW(parser.parse_config(config), std::runtime_error);
    }
    auto config = config_with_buttons(1, "A");
    config.layers[0].knobs.push_back(Knob{.ccw = "A", .press = "?", .cw = ""});
    EXPECT_THROW(parser.parse_config(config), std::runtime_error);
}

TEST(CriticalErrors, VidPidRejectsGarbageInsteadOfSelectingAutomatically) {
    EXPECT_EQ(get_id(""), 0);
    EXPECT_EQ(get_id("0x1189"), 0x1189);
    EXPECT_EQ(get_id("8890"), 0x8890);
    EXPECT_THROW(get_id("1189xyz"), std::runtime_error);
    EXPECT_THROW(get_id("10000"), std::runtime_error);
    EXPECT_THROW(get_id("0x"), std::runtime_error);
}

// P0-04: validate the original size, not a truncated byte.
TEST(CriticalMacros, RejectsEmptyAndOverflowing884xMacros) {
    for (size_t length : {0, 19, 20, 256, 257}) {
        auto macro = keyboard_macro(length);
        EXPECT_THROW(Protocol_8840::make_key_bind_packet(macro, 1), std::runtime_error);
        EXPECT_THROW(Protocol_8842::make_key_bind_packet(macro, 1), std::runtime_error);
    }
    for (size_t length : {1, 17, 18}) {
        auto macro = keyboard_macro(length);
        macro.delay = 258;
        DevicePacket expected{0x03, 0xfe, 1, 2, 1, 0x01, 0x02};
        expected[10] = static_cast<uint8_t>(length);
        for (size_t i = 0; i < length; ++i) {
            // Distinct pairs prevent a missing, shifted or duplicated step
            // from passing the byte-for-byte comparison.
            macro.keys[i].modifier = static_cast<uint8_t>(1u << (i % 8));
            macro.keys[i].keyboard = static_cast<uint8_t>(0x04 + i);
            expected[11 + 2 * i] = macro.keys[i].modifier;
            expected[12 + 2 * i] = macro.keys[i].keyboard;
        }
        const auto packets = Protocol_8840::make_key_bind_packet(macro, 2);
        ASSERT_EQ(packets.size(), 1);
        EXPECT_EQ(packets.front().size(), 65);
        EXPECT_EQ(packets.front(), expected); // includes zero-filled bytes after the last pair
        EXPECT_EQ(Protocol_8842::make_key_bind_packet(macro, 2), packets);
    }
}

TEST(CriticalMacros, RejectsEmptyAndOverflowing8890Macros) {
    for (size_t length : {0, 6, 18, 255, 256, 257}) {
        auto macro = keyboard_macro(length);
        EXPECT_THROW(Protocol_8890::make_key_bind_packet(macro, 1), std::runtime_error);
    }
    for (size_t length = 1; length <= 5; ++length) {
        auto macro = keyboard_macro(length);
        for (size_t i = 0; i < length; ++i) {
            macro.keys[i].modifier = static_cast<uint8_t>(1u << i);
            macro.keys[i].keyboard = static_cast<uint8_t>(0x04 + i);
        }
        const auto packets = Protocol_8890::make_key_bind_packet(macro, 3);
        ASSERT_EQ(packets.size(), length + 1);
        // Reset has index 0, not included in the macro length.
        DevicePacket expected{0x03, 1, 0x31, static_cast<uint8_t>(length), 0, 0, 0};
        EXPECT_EQ(packets.front(), expected);
        for (size_t i = 0; i < length; ++i) {
            expected[4] = static_cast<uint8_t>(i + 1);
            expected[5] = macro.keys[i].modifier;
            expected[6] = macro.keys[i].keyboard;
            EXPECT_EQ(packets[i + 1], expected);
        }
    }
}

TEST(MacroLimitRegression, ModifierOnly8890StillGetsReset) {
    auto macro = keyboard_macro(1);
    macro.keys[0] = KeyConfigSubObject{
        .type = KeyConfigSubObjectType::MODIFIER, .modifier = 0x02};
    const auto packets = Protocol_8890::make_key_bind_packet(macro, 1);
    ASSERT_EQ(packets.size(), 2);
    const DevicePacket reset{0x03, 1, 0x11, 1, 0, 0, 0};
    const DevicePacket actual_step{0x03, 1, 0x11, 1, 1, 0x02, 0};
    EXPECT_EQ(packets[0], reset);
    EXPECT_EQ(packets[1], actual_step);
}

TEST(MacroLimitRegression, NoResetFor8890MediaOrMouse) {
    auto macro = keyboard_macro(1);
    struct Example {
        KeyConfigSubObject action;
        DevicePacket expected;
    };
    const Example examples[] = {
        {{.type = KeyConfigSubObjectType::MULTIMEDIA, .multimedia = 0x0223},
         {0x03, 1, 0x22, 0x23, 0x02}},
        {{.type = KeyConfigSubObjectType::CLICK, .modifier = 0x01, .click_codes = 0x02},
         {0x03, 1, 0x23, 2, 0, 0, 0, 1}},
        {{.type = KeyConfigSubObjectType::MOVE, .modifier = 0x02, .num1 = -7, .num2 = 9},
         {0x03, 1, 0x23, 0, 0xf9, 9, 0, 2}},
        {{.type = KeyConfigSubObjectType::DRAG, .modifier = 0x04, .click_codes = 1, .num1 = 7, .num2 = -9},
         {0x03, 1, 0x23, 1, 7, 0xf7, 0, 4}},
        {{.type = KeyConfigSubObjectType::WHEEL, .modifier = 0x02, .num1 = -1},
         {0x03, 1, 0x23, 0, 0, 0, 0xff, 2}}
    };
    for (const auto& example : examples) {
        macro.keys[0] = example.action;
        const auto packets = Protocol_8890::make_key_bind_packet(macro, 2);
        ASSERT_EQ(packets.size(), 1);
        EXPECT_EQ(packets[0], example.expected);
    }
}

TEST(MacroLimitRegression, RejectsMixedOrMultipleNonKeyboard8890Actions) {
    auto macro = keyboard_macro(2);
    const KeyConfigSubObject media{.type = KeyConfigSubObjectType::MULTIMEDIA, .multimedia = 0x0223};
    macro.keys[1] = media;
    EXPECT_THROW(Protocol_8890::make_key_bind_packet(macro, 1), std::runtime_error);
    std::swap(macro.keys[0], macro.keys[1]);
    EXPECT_THROW(Protocol_8890::make_key_bind_packet(macro, 1), std::runtime_error);
    macro.keys[1] = media;
    EXPECT_THROW(Protocol_8890::make_key_bind_packet(macro, 1), std::runtime_error);
}

TEST(MacroLimitRegression, ResetIsSentPerKeyboardBinding) {
    HidExchange exchange;
    Fake8890 device(std::in_place, exchange);
    auto first = keyboard_macro(5);
    auto second = keyboard_macro(1);
    second.key_id = 2;
    second.keys[0].modifier = 0x01;
    KeyConfigLayers keys{{first, second}};
    device.program_keys(keys);
    ASSERT_EQ(exchange.sent.size(), 10); // start, (reset+5), (reset+1), end
    const DevicePacket start{0x03, 0xfe, 1, 1, 1};
    const DevicePacket reset1{0x03, 1, 0x11, 5, 0, 0, 0};
    const DevicePacket last1{0x03, 1, 0x11, 5, 5, 0, 4};
    const DevicePacket reset2{0x03, 2, 0x11, 1, 0, 0, 0};
    const DevicePacket first2{0x03, 2, 0x11, 1, 1, 1, 4};
    const DevicePacket end{0x03, 0xaa, 0xaa};
    EXPECT_EQ(exchange.sent[0], start);
    EXPECT_EQ(exchange.sent[1], reset1);
    EXPECT_EQ(exchange.sent[6], last1);
    EXPECT_EQ(exchange.sent[7], reset2);
    EXPECT_EQ(exchange.sent[8], first2);
    EXPECT_EQ(exchange.sent[9], end);
}

TEST(MacroLimitRegression, OversizedLaterBindingDoesNotWriteAnything) {
    HidExchange a;
    Fake8840 first(std::in_place, a);
    KeyConfigLayers keys884x{{keyboard_macro(1), keyboard_macro(19)}};
    EXPECT_THROW(first.program_keys(keys884x), std::runtime_error);
    EXPECT_TRUE(a.sent.empty());
    HidExchange b;
    Fake8890 second(std::in_place, b);
    KeyConfigLayers keys8890{{keyboard_macro(1), keyboard_macro(6)}};
    EXPECT_THROW(second.program_keys(keys8890), std::runtime_error);
    EXPECT_TRUE(b.sent.empty());
}

TEST(CriticalMacros, RejectsUnknownAndUnrepresentableActions) {
    auto macro = keyboard_macro(1);
    macro.keys[0].type = KeyConfigSubObjectType::UNKNOWN_TYPE;
    EXPECT_THROW(Protocol_8840::make_key_bind_packet(macro, 1), std::runtime_error);
    EXPECT_THROW(Protocol_8890::make_key_bind_packet(macro, 1), std::runtime_error);
    macro.keys[0].type = KeyConfigSubObjectType::MOVE;
    macro.keys[0].num1 = 128;
    EXPECT_THROW(Protocol_8840::make_key_bind_packet(macro, 1), std::runtime_error);
    EXPECT_THROW(Protocol_8890::make_key_bind_packet(macro, 1), std::runtime_error);
}

// P1-01/P1-08: each revision keeps its own builder, but the
// experimental command prefixes now match and the rest of the report is zero.
TEST(ProtocolRegression, CompactRequestsAreZeroPaddedForBothRevisions) {
    DevicePacket expected_type{};
    expected_type[0] = 0x03;
    expected_type[1] = 0xfb;
    expected_type[2] = 0xfb;
    expected_type[3] = 0xfb;

    auto packet8840 = Protocol_8840::make_device_type_packet();
    auto packet8842 = Protocol_8842::make_device_type_packet();
    ASSERT_TRUE(packet8840);
    ASSERT_TRUE(packet8842);
    EXPECT_EQ(*packet8840, expected_type);
    EXPECT_EQ(*packet8842, expected_type);
    EXPECT_EQ(packet8840->size(), 65);

    for (auto layout : {DeviceType{.num_keys = 12, .num_encoders = 4},
                        DeviceType{.num_keys = 4, .num_encoders = 1}}) {
        const auto read8840 = Protocol_8840::make_read_config_packet(layout, 2);
        const auto read8842 = Protocol_8842::make_read_config_packet(layout, 2);
        ASSERT_TRUE(read8840);
        ASSERT_TRUE(read8842);
        DevicePacket expected{};
        expected[0] = 0x03;
        expected[1] = 0xfa;
        expected[2] = layout.num_keys == 12 ? 15 : 4;
        expected[3] = layout.num_encoders == 4 ? 3 : 1;
        expected[4] = 2;
        EXPECT_EQ(*read8840, expected);
        EXPECT_EQ(*read8842, expected);
    }
}
// P1-02: MOVE must keep the movement type length and not become CLICK.
TEST(ProtocolRegression, MouseMoveDoesNotFallThroughToClick) {
    auto macro = keyboard_macro(1);
    macro.keys[0] = KeyConfigSubObject{
        .type = KeyConfigSubObjectType::MOVE, .modifier = 0x02, .num1 = -7, .num2 = 9
    };
    const auto packet = Protocol_8840::make_key_bind_packet(macro, 2).front();
    EXPECT_EQ(packet[4], 0x03);
    EXPECT_EQ(packet[10], 0x05);
    EXPECT_EQ(packet[11], 0x02);
    EXPECT_EQ(packet[12], 0);
    EXPECT_EQ(packet[13], 0xf9);
    EXPECT_EQ(packet[14], 9);
    EXPECT_EQ(Protocol_8842::make_key_bind_packet(macro, 2).front(), packet);

    macro.keys[0] = KeyConfigSubObject{.type = KeyConfigSubObjectType::CLICK, .click_codes = 1};
    const auto click = Protocol_8840::make_key_bind_packet(macro, 1).front();
    EXPECT_EQ(click[10], 0x01);
    EXPECT_EQ(click[12], 1);
}

// P1-03: use a code with a nonzero high byte to catch byte-order mistakes.
TEST(ProtocolRegression, MultimediaEncodingIsExplicitLittleEndian) {
    auto macro = keyboard_macro(1);
    macro.keys[0] = KeyConfigSubObject{
        .type = KeyConfigSubObjectType::MULTIMEDIA, .multimedia = 0x0223
    };
    const auto p8840 = Protocol_8840::make_key_bind_packet(macro, 1).front();
    const auto p8842 = Protocol_8842::make_key_bind_packet(macro, 1).front();
    const auto p8890 = Protocol_8890::make_key_bind_packet(macro, 1).front();
    EXPECT_EQ(p8840[11], 0x23);
    EXPECT_EQ(p8840[12], 0x02);
    EXPECT_EQ(p8842, p8840);
    EXPECT_EQ(p8890[3], 0x23);
    EXPECT_EQ(p8890[4], 0x02);
}

TEST(ProtocolRegression, MultimediaAndDelayDecodingUseWireByteOrder) {
    auto report = key_reply();
    report[4] = 0x02;
    report[5] = 0x01;
    report[6] = 0x02;
    report[11] = 0x23;
    report[12] = 0x02;
    const auto decoded = Protocol_8840::decode_read_config_response(report);
    EXPECT_EQ(decoded.key_id, 1);
    EXPECT_EQ(decoded.layer, 1);
    EXPECT_EQ(decoded.value, "{delay(258)}WebPageHome");
}

TEST(ProtocolRegression, RightWinModifierIsNotLost) {
    auto report = key_reply();
    report[11] = 0x80;
    const auto decoded = Protocol_8840::decode_read_config_response(report);
    EXPECT_EQ(decoded.value, "RWin-A");
}

// P1-06: explicit checks, no packed struct reinterpretation.
TEST(ProtocolRegression, InvalidTypeReplyPreservesCallerValue) {
    DeviceType type{.num_keys = 42, .num_encoders = 2};
    for (const auto& reply : std::vector<std::vector<uint8_t>>{
            {0x02, 0xfb, 1, 0}, {0x03, 0xfa, 1, 0}, {0x03, 0xfb, 0, 0},
            {0x03, 0xfb, 255, 1}, {0x03, 0xfb, 1}}) {
        EXPECT_THROW(Protocol_8840::parse_device_type_response(reply, type), std::runtime_error);
        EXPECT_EQ(type.num_keys, 42);
        EXPECT_EQ(type.num_encoders, 2);
    }
}

TEST(ProtocolRegression, RejectsInvalidMappingHeaderAndType) {
    for (const auto& [offset, value] : std::vector<std::pair<size_t, uint8_t>>{
            {0, 0x01}, {1, 0xfb}, {2, 0}, {3, 0}, {3, 4}, {4, 0xff}}) {
        auto reply = key_reply();
        reply[offset] = value;
        EXPECT_THROW(Protocol_8840::decode_read_config_response(reply), std::runtime_error);
    }
    auto reply = key_reply();
    reply[12] = 0xff;
    EXPECT_THROW(Protocol_8840::decode_read_config_response(reply), std::runtime_error);
    reply = key_reply();
    reply[4] = 2;
    reply[11] = 0xff;
    reply[12] = 0xff;
    EXPECT_THROW(Protocol_8840::decode_read_config_response(reply), std::runtime_error);
}

TEST(ProtocolRegression, EmptyMappingIsNotTheSameAsMissingReport) {
    auto reply = key_reply();
    reply[12] = 0;
    EXPECT_TRUE(Protocol_8840::decode_read_config_response(reply).value.empty());
    reply[4] = 0;
    reply[10] = 0;
    EXPECT_TRUE(Protocol_8840::decode_read_config_response(reply).value.empty());
    reply[12] = 4;  // Type 0 with active action data is invalid.
    EXPECT_THROW(Protocol_8840::decode_read_config_response(reply), std::runtime_error);
}

TEST(ProtocolRegression, LayerAssignmentsAreOrderedByKeyId) {
    HidExchange exchange;
    exchange.replies.push_back({0x03, 0xfb, 2, 0});
    auto second = key_reply(1, 2);
    second[12] = 0x05; // B
    exchange.replies.push_back(second);
    exchange.replies.push_back(key_reply(1, 1)); // A
    exchange.replies.emplace_back();
    LimitedReadDevice<1> device(std::in_place, exchange);
    const auto config = device.fetch_device_config();
    ASSERT_EQ(config.layers.size(), 1);
    EXPECT_EQ(config.layers[0].buttons.values, (std::vector<std::string>{"A", "B"}));
}

TEST(ProtocolRegression, LayerRejectsDuplicateWrongLayerAndOutOfRangeIds) {
    for (const auto& bad : {key_reply(1, 1), key_reply(2, 2), key_reply(1, 3)}) {
        HidExchange exchange;
        exchange.replies.push_back({0x03, 0xfb, 2, 0});
        exchange.replies.push_back(key_reply(1, 1));
        exchange.replies.push_back(bad);
        exchange.replies.emplace_back();
        Fake8840 device(std::in_place, exchange);
        EXPECT_THROW(device.fetch_device_config(), std::runtime_error);
        EXPECT_EQ(exchange.sent.size(), 2);
    }
}

TEST(ProtocolRegression, FourEncoderOrderIsPreservedAfterReordering) {
    HidExchange exchange;
    exchange.replies.push_back({0x03, 0xfb, 12, 4});
    for (int id = 24; id >= 1; --id) {
        auto reply = key_reply(1, static_cast<uint8_t>(id));
        reply[12] = static_cast<uint8_t>(3 + id); // A..X
        exchange.replies.push_back(reply);
    }
    exchange.replies.emplace_back();
    LimitedReadDevice<1> device(std::in_place, exchange);
    const auto config = device.fetch_device_config();
    ASSERT_EQ(config.layers.size(), 1);
    const auto& layer = config.layers.front();
    ASSERT_EQ(layer.buttons.values.size(), 12);
    ASSERT_EQ(layer.knobs.size(), 4);
    EXPECT_EQ(layer.buttons.values.front(), "A");
    EXPECT_EQ(layer.buttons.values.back(), "L");
    EXPECT_EQ(layer.knobs[0].ccw, "P");
    EXPECT_EQ(layer.knobs[1].ccw, "S");
    EXPECT_EQ(layer.knobs[2].ccw, "V");
    EXPECT_EQ(layer.knobs[3].ccw, "M");
}

TEST(ProtocolRegression, DecodedClickRemainsAMouseAction) {
    auto report = key_reply();
    report[4] = 3;
    report[12] = 1;
    EXPECT_EQ(Protocol_8840::decode_read_config_response(report).value, "click(Left)");
    report[11] = 1;
    EXPECT_EQ(Protocol_8840::decode_read_config_response(report).value, "Ctrl-click(Left)");
}

// P1-07: Delay is a single 16-bit value for the whole 884x macro.
TEST(DelayRegression, DelayParserAcceptsFullUint16Range) {
    auto& parser = DeviceConfigValuesParser::instance();
    for (int delay : {0, 1, 258, 65535}) {
        auto config = config_with_buttons(1, "{delay(" + std::to_string(delay) + ")}A");
        auto parsed = parser.parse_config(config);
        ASSERT_EQ(parsed.size(), 1);
        ASSERT_EQ(parsed[0].size(), 1);
        EXPECT_EQ(parsed[0][0].delay, delay);
    }
}

TEST(DelayRegression, DelayParserRejectsOverflowAndNegativeValues) {
    auto& parser = DeviceConfigValuesParser::instance();
    for (const char* value : {"{delay(65536)}A", "{delay(999999999999999999999)}A",
                              "{delay(-1)}A"}) {
        auto config = config_with_buttons(1, value);
        EXPECT_THROW(parser.parse_config(config), std::runtime_error);
    }
}

TEST(DelayRegression, Both884xEncodersUseBigEndianDelayField) {
    for (int delay : {0, 1, 258, 65535}) {
        auto macro = keyboard_macro(2);
        macro.delay = delay;
        const auto a = Protocol_8840::make_key_bind_packet(macro, 1).front();
        const auto b = Protocol_8842::make_key_bind_packet(macro, 1).front();
        EXPECT_EQ(a, b);
        EXPECT_EQ(a[5], static_cast<uint8_t>(delay >> 8));
        EXPECT_EQ(a[6], static_cast<uint8_t>(delay & 0xff));
        EXPECT_EQ(a[7], 0);
        EXPECT_EQ(a[10], 2);
        EXPECT_EQ(a[12], 0x04);
    }
}

TEST(DelayRegression, DelayIsPreservedAcrossEquivalentWireLayout) {
    auto report = key_reply();
    report[5] = 0x01;
    report[6] = 0x02;
    auto decoded = Protocol_8840::decode_read_config_response(report);
    EXPECT_EQ(decoded.value, "{delay(258)}A");
    auto config = config_with_buttons(1, decoded.value);
    auto keys = DeviceConfigValuesParser::instance().parse_config(config);
    ASSERT_EQ(keys[0].size(), 1);
    auto packet = Protocol_8840::make_key_bind_packet(keys[0][0], 1).front();
    EXPECT_EQ(packet[5], report[5]);
    EXPECT_EQ(packet[6], report[6]);
    // This verifies the symmetric codec assumption, not the physical firmware.
    packet[1] = 0xfa; // simulate equivalent read report
    EXPECT_EQ(Protocol_8840::decode_read_config_response(packet).value, decoded.value);
}

TEST(DelayRegression, DelayFieldDoesNotOverlapMediaAndMousePayload) {
    auto macro = keyboard_macro(1);
    macro.delay = 500;
    macro.keys[0] = KeyConfigSubObject{
        .type = KeyConfigSubObjectType::MULTIMEDIA, .multimedia = 0x0223
    };
    auto media = Protocol_8840::make_key_bind_packet(macro, 1).front();
    EXPECT_EQ(media[5], 0x01);
    EXPECT_EQ(media[6], 0xf4);
    EXPECT_EQ(media[11], 0x23);
    EXPECT_EQ(media[12], 0x02);

    macro.keys[0] = KeyConfigSubObject{.type = KeyConfigSubObjectType::MOVE, .num1 = 7, .num2 = -9};
    auto mouse = Protocol_8840::make_key_bind_packet(macro, 1).front();
    EXPECT_EQ(mouse[5], 0x01);
    EXPECT_EQ(mouse[6], 0xf4);
    EXPECT_EQ(mouse[10], 0x05);
    EXPECT_EQ(mouse[13], 7);
    EXPECT_EQ(mouse[14], 0xf7);
}

TEST(DelayRegression, DirectEncoderRejectsInvalidDelayAndUnsupported8890Delay) {
    auto macro = keyboard_macro(1);
    for (int delay : {-1, 65536}) {
        macro.delay = delay;
        EXPECT_THROW(Protocol_8840::make_key_bind_packet(macro, 1), std::runtime_error);
        EXPECT_THROW(Protocol_8842::make_key_bind_packet(macro, 1), std::runtime_error);
        EXPECT_THROW(Protocol_8890::make_key_bind_packet(macro, 1), std::runtime_error);
    }
    macro.delay = 1;
    EXPECT_THROW(Protocol_8890::make_key_bind_packet(macro, 1), std::runtime_error);
    HidExchange exchange;
    Fake8890 device(std::in_place, exchange);
    KeyConfigLayers keys{{keyboard_macro(1)}, {macro}};
    EXPECT_THROW(device.program_keys(keys), std::runtime_error);
    EXPECT_TRUE(exchange.sent.empty());
}

// The 18th pair is now valid. A shorter declared count or bytes
// beyond the actual 18-pair region must not become extra steps.
TEST(MacroLimitRegression, ReadsEighteenKeyboardPairsAndIgnoresTail) {
    auto macro = keyboard_macro(18);
    macro.keys.back().modifier = 0x80;
    macro.keys.back().keyboard = 0x15; // R
    auto packet = Protocol_8840::make_key_bind_packet(macro, 1).front();
    EXPECT_EQ(packet[45], 0x80);
    EXPECT_EQ(packet[46], 0x15);
    packet[1] = 0xfa; // simulate equivalent read layout
    std::fill(packet.begin() + 47, packet.end(), 0xff);
    std::string expected;
    for (int i = 0; i < 17; ++i) {
        if (i != 0) expected += ',';
        expected += 'A';
    }
    for (const uint8_t count : {18, 19, 255}) {
        packet[10] = count;
        EXPECT_EQ(Protocol_8840::decode_read_config_response(packet).value, expected + ",RWin-R");
        EXPECT_EQ(Protocol_8842::decode_read_config_response(packet).value, expected + ",RWin-R");
    }
    packet[10] = 17;
    packet[45] = 0xff;
    packet[46] = 0xff;
    EXPECT_EQ(Protocol_8840::decode_read_config_response(packet).value, expected);
    EXPECT_EQ(Protocol_8842::decode_read_config_response(packet).value, expected);
}

TEST(MacroLimitRegression, ShortCountDoesNotDecodePadding) {
    auto report = key_reply();
    std::fill(report.begin() + 13, report.end(), 0xff);
    EXPECT_EQ(Protocol_8840::decode_read_config_response(report).value, "A");
    EXPECT_EQ(Protocol_8842::decode_read_config_response(report).value, "A");
}

TEST(MacroLimitRegression, ZeroCountMayBeModifierOnly) {
    auto report = key_reply();
    report[10] = 0;
    report[11] = 0x80;
    report[12] = 0;
    std::fill(report.begin() + 13, report.end(), 0xff);
    EXPECT_EQ(Protocol_8840::decode_read_config_response(report).value, "RWin");
    EXPECT_EQ(Protocol_8842::decode_read_config_response(report).value, "RWin");
    report[11] = 0;
    EXPECT_TRUE(Protocol_8840::decode_read_config_response(report).value.empty());
}

// Read exactly the number of layers advertised by the selected protocol.
template<class ReadDevice>
static void expect_all_supported_layers_read(size_t count) {
    HidExchange exchange;
    exchange.replies.push_back({0x03, 0xfb, 1, 0});
    for (size_t layer = 1; layer <= count; ++layer) {
        exchange.replies.push_back(key_reply(static_cast<uint8_t>(layer)));
        exchange.replies.emplace_back();
    }
    ReadDevice device(std::in_place, exchange);
    std::vector<OperationProgress> progress;
    const auto config = device.fetch_device_config([&](OperationProgress update) {
        progress.push_back(std::move(update));
    });
    EXPECT_EQ(config.num_layers, static_cast<int>(count));
    EXPECT_EQ(config.layers.size(), count);
    ASSERT_EQ(exchange.sent.size(), count + 1);
    for (size_t layer = 1; layer <= count; ++layer) {
        EXPECT_EQ(exchange.sent[layer][4], layer);
    }
    ASSERT_TRUE(!progress.empty());
    EXPECT_EQ(progress.back().completed, count);
    EXPECT_EQ(progress.back().total, count);
}

TEST(LayerReadRegression, ReadsAllSupportedLayersForEach884xModel) {
    expect_all_supported_layers_read<Fake8840>(3);
    expect_all_supported_layers_read<Fake8842>(3);
}

TEST(LayerReadRegression, RespectsSmallerCapabilityCount) {
    expect_all_supported_layers_read<LimitedReadDevice<1>>(1);
    expect_all_supported_layers_read<LimitedReadDevice<2>>(2);
}

TEST(LayerReadRegression, InvalidCapabilityCountFailsBeforeAnyHidCommand) {
    HidExchange exchange;
    LimitedReadDevice<0> device(std::in_place, exchange);
    EXPECT_THROW(device.fetch_device_config(), std::runtime_error);
    EXPECT_TRUE(exchange.sent.empty());
}

TEST(LayerReadRegression, BriefPausesDoNotTruncateLayers) {
    HidExchange exchange;
    exchange.replies.push_back({0x03, 0xfb, 2, 0});
    for (uint8_t layer = 1; layer <= 2; ++layer) {
        exchange.replies.emplace_back();
        exchange.replies.emplace_back(); // Two consecutive timeouts are tolerated.
        exchange.replies.push_back(key_reply(layer, 1));
        exchange.replies.emplace_back();
        exchange.replies.emplace_back(); // Counter must reset after a report.
        exchange.replies.push_back(key_reply(layer, 2));
        exchange.replies.emplace_back();
    }
    LimitedReadDevice<2> device(std::in_place, exchange);
    const auto config = device.fetch_device_config();
    EXPECT_EQ(config.num_layers, 2);
    ASSERT_EQ(config.layers.size(), 2);
    EXPECT_EQ(config.layers[0].buttons.values.size(), 2);
    EXPECT_EQ(config.layers[1].buttons.values.size(), 2);
    EXPECT_EQ(exchange.sent.size(), 3); // Never resend the read request.
}

TEST(LayerReadRegression, ThreeTimeoutsOnLaterLayerStopWithError) {
    HidExchange exchange;
    exchange.replies.push_back({0x03, 0xfb, 1, 0});
    exchange.replies.push_back(key_reply(1));
    exchange.replies.emplace_back();
    exchange.replies.emplace_back();
    exchange.replies.emplace_back();
    exchange.replies.emplace_back();
    exchange.replies.push_back(key_reply(2)); // Too late to be accepted.
    Fake8840 device(std::in_place, exchange);
    EXPECT_THROW(device.fetch_device_config(), std::runtime_error);
    EXPECT_EQ(exchange.sent.size(), 3);
    EXPECT_EQ(exchange.replies.size(), 1);
}

TEST(DeviceCapabilitiesRegression, ExposedThroughInterface) {
    HidExchange exchange;
    Fake8840 first(std::in_place, exchange);
    Fake8890 second(std::in_place, exchange);
    const IDevice& a = first;
    const IDevice& b = second;
    EXPECT_EQ(&a.capabilities(), &Protocol_8840::capabilities);
    EXPECT_EQ(&b.capabilities(), &Protocol_8890::capabilities);
    EXPECT_TRUE(a.capabilities().read_config);
    EXPECT_FALSE(b.capabilities().read_config);
    EXPECT_TRUE(exchange.sent.empty());
}

namespace {
struct NoOperationsProtocol : Protocol_8840 {
    static constexpr DeviceCapabilities capabilities = [] {
        auto result = Protocol_8840::capabilities;
        result.read_config = false;
        result.write_config = false;
        result.led = false;
        return result;
    }();
};
}

TEST(DeviceCapabilitiesRegression, DisabledOperationsDoNotSendHid) {
    HidExchange exchange;
    Device<NoOperationsProtocol, FakeTransport> device(std::in_place, exchange);
    KeyConfigLayers keys{{keyboard_macro(1)}};
    EXPECT_THROW(device.fetch_device_config(), std::runtime_error);
    EXPECT_THROW(device.program_keys(keys), std::runtime_error);
    EXPECT_THROW(device.program_led(1, LedMode::Off, LedColor::White), std::runtime_error);
    EXPECT_TRUE(exchange.sent.empty());
}

TEST(ClearBinding, FullBackupMarksExplicitlyEmptyAssignment) {
    HidExchange exchange;
    exchange.replies.push_back({0x03, 0xfb, 1, 0});
    auto empty = key_reply();
    empty[12] = 0;
    exchange.replies.push_back(empty);
    exchange.replies.emplace_back(); // end of layer
    LimitedReadDevice<1> device(std::in_place, exchange);
    const auto config = device.fetch_device_config();
    ASSERT_EQ(config.layers.size(), 1);
    ASSERT_EQ(config.layers[0].buttons.values.size(), 1);
    EXPECT_EQ(config.layers[0].buttons.values[0], clear_binding_token);
}

TEST(ConfigDiagnostics, PacketFailureReportsPartialWrite) {
    HidExchange exchange;
    exchange.fail_on_send = 2;
    Fake8890 device(std::in_place, exchange);
    KeyConfigLayers layers{{keyboard_macro(1)}};
    std::string error;
    try {
        device.program_keys(layers);
    } catch (const std::runtime_error& e) {
        error = e.what();
    }
    EXPECT_NE(error.find("2 of"), std::string::npos);
    EXPECT_NE(error.find("partially"), std::string::npos);
    EXPECT_EQ(exchange.sent.size(), 2);
}

TEST(ProgressReporting, NotifierFailureDoesNotInterruptWrite) {
    HidExchange exchange;
    Fake8840 device(std::in_place, exchange);
    KeyConfigLayers layers{{keyboard_macro(1)}};
    std::vector<OperationProgress> seen;
    device.program_keys(layers, [&](OperationProgress progress) {
        seen.push_back(std::move(progress));
        throw std::runtime_error("simulated redraw failure");
    });
    ASSERT_TRUE(!seen.empty());
    EXPECT_EQ(seen.back().completed, exchange.sent.size());
    EXPECT_EQ(seen.back().total, exchange.sent.size());
}
