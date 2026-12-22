#include <gtest/gtest.h>
#include "led_settings.hpp"
#include "device_proto_884x.hpp"
#include "device_proto_8890.hpp"

TEST(LedSettingsRegression, CompletePaletteAndSemanticDefault) {
    LedSettings settings;
    EXPECT_EQ(settings.mode(), LedMode::Off);
    EXPECT_EQ(settings.color(), LedColor::Cyan);
    EXPECT_EQ(settings.layer_for_index(0), 1);
    ASSERT_EQ(led_mode_options.size(), 5);
    ASSERT_EQ(led_color_options.size(), 8);
    EXPECT_EQ(led_color_options[0].value, LedColor::White);
    EXPECT_EQ(led_color_options[3].value, LedColor::Yellow);
    EXPECT_EQ(led_color_options[4].value, LedColor::Green);
    EXPECT_EQ(led_color_options[5].value, LedColor::Cyan);
    EXPECT_EQ(led_color_options[7].value, LedColor::Purple);
}

TEST(LedSettingsRegression, AllowedColorsByModeFor884x) {
    for (const auto model : {DeviceModel::P8840, DeviceModel::P8842}) {
        LedSettings settings;
        settings.set_capabilities(device_descriptor(model).capabilities);
        for (const auto& mode : led_mode_options) {
            EXPECT_TRUE(settings.mode_enabled(mode.value));
            ASSERT_TRUE(settings.select_mode(mode.value));
            for (const auto& color : led_color_options) {
                const bool expected = mode.value != LedMode::Off &&
                    (color.value != LedColor::White || mode.value == LedMode::Backlight);
                EXPECT_EQ(settings.color_enabled(color.value), expected);
                const auto before = settings.color();
                EXPECT_EQ(settings.select_color(color.value), expected);
                EXPECT_EQ(settings.color(), expected ? color.value : before);
            }
        }
    }
}

TEST(LedSettingsRegression, Model8890DisablesColorsAndNonNativeModes) {
    LedSettings settings;
    settings.set_capabilities(capabilities_8890);
    for (const auto& mode : led_mode_options) {
        const bool expected = mode.value == LedMode::Off || mode.value == LedMode::Backlight ||
                              mode.value == LedMode::Shock;
        EXPECT_EQ(settings.mode_enabled(mode.value), expected);
        const auto before = settings.mode();
        EXPECT_EQ(settings.select_mode(mode.value), expected);
        EXPECT_EQ(settings.mode(), expected ? mode.value : before);
        for (const auto& color : led_color_options) {
            EXPECT_FALSE(settings.color_enabled(color.value));
            EXPECT_FALSE(settings.select_color(color.value));
        }
    }
    EXPECT_EQ(settings.color(), LedColor::Cyan);
}

TEST(LedSettingsRegression, RemembersColorAcrossOffAndDeviceSwitch) {
    LedSettings settings;
    ASSERT_TRUE(settings.select_mode(LedMode::Backlight));
    ASSERT_TRUE(settings.select_color(LedColor::Purple));
    ASSERT_TRUE(settings.select_mode(LedMode::Off));
    EXPECT_EQ(settings.color(), LedColor::Purple);
    EXPECT_FALSE(settings.color_enabled(LedColor::Purple));
    settings.set_capabilities(capabilities_8890);
    EXPECT_EQ(settings.color(), LedColor::Purple);
    EXPECT_FALSE(settings.color_enabled(LedColor::Purple));
    settings.set_capabilities(capabilities_884x);
    ASSERT_TRUE(settings.select_mode(LedMode::Backlight));
    EXPECT_EQ(settings.color(), LedColor::Purple);
}

TEST(LedSettingsRegression, WhiteFallbackAndInvalidSelections) {
    LedSettings settings;
    ASSERT_TRUE(settings.select_mode(LedMode::Backlight));
    ASSERT_TRUE(settings.select_color(LedColor::White));
    ASSERT_TRUE(settings.select_mode(LedMode::Off));
    EXPECT_EQ(settings.color(), LedColor::White);
    EXPECT_EQ(settings.color_for_programming(), LedColor::Cyan);
    ASSERT_TRUE(settings.select_mode(LedMode::Backlight));
    EXPECT_EQ(settings.color(), LedColor::White);
    ASSERT_TRUE(settings.select_mode(LedMode::Shock2));
    EXPECT_EQ(settings.color(), LedColor::Cyan);
    settings.set_capabilities(capabilities_8890);
    EXPECT_EQ(settings.mode(), LedMode::Off);
    EXPECT_FALSE(settings.select_mode(static_cast<LedMode>(255)));
    EXPECT_FALSE(settings.select_color(static_cast<LedColor>(255)));
}

TEST(LedSettingsRegression, LayerIndexFollowsCapabilities) {
    LedSettings settings;
    EXPECT_EQ(settings.layer_for_index(2), 3);
    EXPECT_THROW(settings.layer_for_index(-1), std::out_of_range);
    EXPECT_THROW(settings.layer_for_index(3), std::out_of_range);
    auto caps = capabilities_884x;
    caps.max_layers = 1;
    settings.set_capabilities(caps);
    EXPECT_EQ(settings.clamp_layer_index(2), 0);
    EXPECT_EQ(settings.layer_for_index(0), 1);
    EXPECT_THROW(settings.layer_for_index(1), std::out_of_range);
}

TEST(LedSettingsRegression, SelectedColorsUseOriginalProtocolValues) {
    LedSettings settings;
    ASSERT_TRUE(settings.select_mode(LedMode::Backlight));
    ASSERT_TRUE(settings.select_color(LedColor::Purple));
    const auto packet = Protocol_8840::make_set_led_packet(1, settings.mode(), settings.color_for_programming());
    EXPECT_EQ(packet[12], 0x71);
    ASSERT_TRUE(settings.select_color(LedColor::Cyan));
    const auto cyan = Protocol_8842::make_set_led_packet(1, settings.mode(), settings.color_for_programming());
    EXPECT_EQ(cyan[12], 0x51);
}
