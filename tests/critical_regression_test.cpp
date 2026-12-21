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

TEST(CriticalCounters, EmptyLaterLayerTerminatesScan) {
    HidExchange exchange;
    exchange.replies.push_back({0x03, 0xfb, 1, 0});
    exchange.replies.push_back(key_reply());
    exchange.replies.emplace_back();
    exchange.replies.emplace_back(); // No second layer.
    Fake8840 device(std::in_place, exchange);
    EXPECT_EQ(device.fetch_device_config().num_layers, 1);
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
    knobs.layers[0].knobs.resize(1); // Total of 256 assignments.
    EXPECT_THROW(parser.parse_config(knobs), std::runtime_error);
    auto too_many_knobs = config_with_buttons(0, "");
    too_many_knobs.layers[0].knobs.resize(256);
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
    for (size_t length : {0, 19, 256, 257}) {
        auto macro = keyboard_macro(length);
        EXPECT_THROW(Protocol_8840::make_key_bind_packet(macro, 1), std::runtime_error);
        EXPECT_THROW(Protocol_8842::make_key_bind_packet(macro, 1), std::runtime_error);
    }
    auto macro = keyboard_macro(18);
    const auto packets = Protocol_8840::make_key_bind_packet(macro, 1);
    ASSERT_EQ(packets.size(), 1);
    EXPECT_EQ(packets[0][10], 18);
    EXPECT_EQ(packets[0][46], 0x04);
    EXPECT_EQ(packets[0][47], 0);
}

TEST(CriticalMacros, RejectsEmptyAndOverflowing8890Macros) {
    for (size_t length : {0, 256, 257}) {
        auto macro = keyboard_macro(length);
        EXPECT_THROW(Protocol_8890::make_key_bind_packet(macro, 1), std::runtime_error);
    }
    // This tests the on-wire field width, not the physical firmware limit.
    auto macro = keyboard_macro(255);
    const auto packets = Protocol_8890::make_key_bind_packet(macro, 1);
    ASSERT_EQ(packets.size(), 255);
    EXPECT_EQ(packets.front()[3], 255);
    EXPECT_EQ(packets.back()[4], 255);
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
