#include <gtest/gtest.h>

#include <limits>
#include <stdexcept>

#include "device_layout.hpp"
#include "device_registry.hpp"
#include "device_proto_884x.hpp"
#include "device_proto_8890.hpp"

TEST(DeviceRegistryRegression, LookupAndProtocolsAgree) {
    ASSERT_EQ(device_registry.size(), 3);
    EXPECT_TRUE(valid_device_registry());
    for (const auto& descriptor : device_registry) {
        EXPECT_TRUE(supported_device(descriptor.vendor_id, descriptor.product_id));
        EXPECT_EQ(find_device_descriptor(descriptor.vendor_id, descriptor.product_id), &descriptor);
        EXPECT_EQ(&device_descriptor(descriptor.model), &descriptor);
    }
    EXPECT_EQ(find_device_descriptor(0x1189, 0x8840), &Protocol_8840::descriptor);
    EXPECT_EQ(find_device_descriptor(0x1189, 0x8842), &Protocol_8842::descriptor);
    EXPECT_EQ(find_device_descriptor(0x1189, 0x8890), &Protocol_8890::descriptor);
    EXPECT_FALSE(supported_device(0x1189, 0xffff));
    EXPECT_FALSE(supported_device(0xffff, 0x8840));
    EXPECT_EQ(max_supported_layers(), 3);
    EXPECT_EQ(default_read_layers, 3);
}

TEST(DeviceRegistryRegression, KnownCapabilities) {
    const auto& a = Protocol_8840::capabilities;
    const auto& b = Protocol_8890::capabilities;
    EXPECT_EQ(a, Protocol_8842::capabilities);
    EXPECT_TRUE(a.read_config && a.write_config && a.macro_delay && a.led_color);
    EXPECT_EQ(a.max_macro_length, 17);
    EXPECT_EQ(a.max_native_led_mode, static_cast<uint8_t>(LedMode::Press));
    EXPECT_FALSE(b.read_config || b.macro_delay || b.led_color);
    EXPECT_TRUE(b.write_config);
    EXPECT_EQ(b.max_macro_length, 255);
    EXPECT_EQ(b.max_native_led_mode, static_cast<uint8_t>(LedMode::Shock));
    for (const auto& device : device_registry) {
        const auto& caps = device.capabilities;
        EXPECT_TRUE(caps.keyboard && caps.multimedia && caps.mouse && caps.led);
        EXPECT_EQ(caps.max_layers, 3);
    }
}

TEST(DeviceLayoutRegression, SequentialLayout) {
    const DeviceLayout layout(4, 2);
    EXPECT_EQ(layout.button_count(), 4);
    EXPECT_EQ(layout.encoder_count(), 2);
    EXPECT_EQ(layout.assignment_count(), 10);
    EXPECT_EQ(layout.button_id(0), 1);
    EXPECT_EQ(layout.button_id(3), 4);
    const auto e1 = layout.encoder_ids(0);
    const auto e2 = layout.encoder_ids(1);
    EXPECT_EQ(e1.ccw, 5);
    EXPECT_EQ(e1.press, 6);
    EXPECT_EQ(e1.cw, 7);
    EXPECT_EQ(e2.ccw, 8);
    EXPECT_EQ(e2.press, 9);
    EXPECT_EQ(e2.cw, 10);
    EXPECT_EQ(layout.encoder_index_for_wire_slot(0), 0);
    EXPECT_EQ(layout.encoder_index_for_wire_slot(1), 1);
    const auto type = layout.read_request_type_884x();
    EXPECT_EQ(type.num_keys, 4);
    EXPECT_EQ(type.num_encoders, 2);
}

TEST(DeviceLayoutRegression, FourEncoderLayout) {
    const auto layout = DeviceLayout::from_device_type(DeviceType{12, 4});
    EXPECT_EQ(layout.assignment_count(), 24);
    const uint8_t expected[] = {16, 19, 22, 13};
    for (size_t logical = 0; logical < 4; ++logical) {
        const auto ids = layout.encoder_ids(logical);
        EXPECT_EQ(ids.ccw, expected[logical]);
        EXPECT_EQ(ids.press, expected[logical] + 1);
        EXPECT_EQ(ids.cw, expected[logical] + 2);
    }
    const size_t order[] = {3, 0, 1, 2};
    for (size_t slot = 0; slot < 4; ++slot) {
        EXPECT_EQ(layout.encoder_index_for_wire_slot(slot), order[slot]);
        EXPECT_EQ(layout.encoder_ids(order[slot]).ccw, 13 + 3 * slot);
    }
    const auto type = layout.read_request_type_884x();
    EXPECT_EQ(type.num_keys, 15);
    EXPECT_EQ(type.num_encoders, 3);
}

TEST(DeviceLayoutRegression, ValidatesBeforeNarrowing) {
    EXPECT_EQ(DeviceLayout(255, 0).button_id(254), 255);
    EXPECT_EQ(DeviceLayout(0, 85).encoder_ids(84).cw, 255);
    EXPECT_EQ(DeviceLayout(0, 0).assignment_count(), 0);
    EXPECT_THROW(DeviceLayout(256, 0), std::runtime_error);
    EXPECT_THROW(DeviceLayout(0, 86), std::runtime_error);
    EXPECT_THROW(DeviceLayout(253, 1), std::runtime_error);
    EXPECT_THROW(DeviceLayout(std::numeric_limits<size_t>::max(), 1), std::runtime_error);
    EXPECT_THROW(DeviceLayout(1, std::numeric_limits<size_t>::max()), std::runtime_error);
    EXPECT_THROW(DeviceLayout::from_device_type((DeviceType{-1, 1})), std::runtime_error);
    EXPECT_THROW(DeviceLayout::from_device_type((DeviceType{1, -1})), std::runtime_error);
    EXPECT_THROW(DeviceLayout(4, 1).button_id(4), std::out_of_range);
    EXPECT_THROW(DeviceLayout(4, 1).encoder_ids(1), std::out_of_range);
    EXPECT_THROW(DeviceLayout(4, 1).encoder_index_for_wire_slot(1), std::out_of_range);
}

TEST(DeviceLayoutRegression, ParserWritesFourEncodersInWireOrder) {
    DeviceConfig config{};
    config.device_type = {12, 4};
    config.num_layers = 1;
    auto& layer = config.layers.emplace_back();
    layer.buttons.values.assign(12, "A");
    layer.knobs = {{"B", "C", "D"}, {"E", "F", "G"},
                   {"H", "I", "J"}, {"K", "L", "M"}};
    const auto parsed = DeviceConfigValuesParser::instance().parse_config(config);
    ASSERT_EQ(parsed.size(), 1);
    ASSERT_EQ(parsed.front().size(), 24);
    const uint8_t expected[] = {0x0e, 0x0f, 0x10, 0x05, 0x06, 0x07,
                                0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d};
    for (size_t i = 0; i < parsed.front().size(); ++i) {
        const auto& key = parsed.front()[i];
        EXPECT_EQ(key.key_id, i + 1);
        ASSERT_EQ(key.keys.size(), 1);
        EXPECT_EQ(key.keys.front().keyboard, i < 12 ? 0x04 : expected[i - 12]);
    }
}

TEST(DeviceRegistryRegression, CommonValidatorHonorsCapabilities) {
    auto caps = Protocol_8840::capabilities;
    KeyConfigObject object{};
    object.key_id = 1;
    object.success = true;
    object.keys.emplace_back();
    for (const auto action : {KeyConfigSubObjectType::KEYBOARD, KeyConfigSubObjectType::MODIFIER,
                              KeyConfigSubObjectType::MULTIMEDIA, KeyConfigSubObjectType::CLICK,
                              KeyConfigSubObjectType::MOVE, KeyConfigSubObjectType::DRAG,
                              KeyConfigSubObjectType::WHEEL}) {
        auto limited = caps;
        limited.keyboard = limited.multimedia = limited.mouse = false;
        object.keys.front().type = action;
        validate_key_config(object, 1, caps);
        EXPECT_THROW(validate_key_config(object, 1, limited), std::runtime_error);
    }
    object.keys.front().type = KeyConfigSubObjectType::KEYBOARD;
    object.delay = 1;
    validate_key_config(object, 1, caps);
    EXPECT_THROW(validate_key_config(object, 1, Protocol_8890::capabilities), std::runtime_error);
    object.delay = 0;
    caps.write_config = false;
    EXPECT_THROW(validate_key_config(object, 1, caps), std::runtime_error);
}
