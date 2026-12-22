#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>

#include "devices.hpp"

namespace {
class SerDeRegression : public ::testing::Test {
protected:
    void SetUp() override {
        const auto timestamp = std::chrono::steady_clock::now().time_since_epoch().count();
        directory = std::filesystem::temp_directory_path() /
            ("macromate-regression-" + std::to_string(timestamp));
        ASSERT_TRUE(std::filesystem::create_directory(directory));
    }

    void TearDown() override {
        std::error_code error;
        std::filesystem::remove_all(directory, error);
    }

    std::filesystem::path directory;
};
} // namespace

TEST_F(SerDeRegression, MissingFileAndUnsupportedExtensionAreErrors) {
    DeviceConfig config{};
    DeviceConfigSerDe missing((directory / "missing.json").string());
    EXPECT_THROW(missing.deserialize_device_config(config), std::runtime_error);
    DeviceConfigSerDe unknown((directory / "config.unknown").string());
    EXPECT_THROW(unknown.deserialize_device_config(config), std::runtime_error);
    EXPECT_THROW(unknown.serialize_device_config(config), std::runtime_error);
}

TEST_F(SerDeRegression, MalformedFileDoesNotReplaceCallerConfig) {
    const auto path = directory / "bad.json";
    std::ofstream(path) << "{not valid json";
    DeviceConfig config{};
    config.num_layers = 42;
    DeviceConfigSerDe serde(path.string());
    EXPECT_THROW(serde.deserialize_device_config(config), std::runtime_error);
    EXPECT_EQ(config.num_layers, 42);
}

TEST_F(SerDeRegression, MalformedNestedButtonsArrayIsAnError) {
    const auto path = directory / "bad-buttons.json";
    std::ofstream(path) << R"({"device_type":{"num_keys":1,"num_encoders":0},"num_layers":1,"layers":[{"buttons":"invalid json array","knobs":[]}]})";
    DeviceConfig config{};
    DeviceConfigSerDe serde(path.string());
    EXPECT_THROW(serde.deserialize_device_config(config), std::runtime_error);
    EXPECT_TRUE(config.layers.empty());
}

TEST_F(SerDeRegression, UnwritableFileIsAnError) {
    DeviceConfig config{.device_type = {1, 0}, .num_layers = 1,
                        .layers = {{.buttons = {.values = {"A"}}}}};
    DeviceConfigSerDe serde((directory / "absent-parent" / "config.json").string());
    EXPECT_THROW(serde.serialize_device_config(config), std::runtime_error);
}

TEST_F(SerDeRegression, FailedFileReadReturnsNonzeroFromCliHelper) {
    auto path = (directory / "missing.json").string();
    // A missing file fails before we try to open even an explicit device.
    EXPECT_NE(write_device_config(0x1189, 0x8840, path), 0);
}

TEST_F(SerDeRegression, JsonRoundTripPreservesExistingButtonsFormat) {
    auto path = (directory / "config.json").string();
    DeviceConfig config{
        .device_type = {.num_keys = 2, .num_encoders = 0},
        .num_layers = 1,
        .layers = {{.buttons = {.values = {"Ctrl-A", "B"}}}}
    };
    DeviceConfigSerDe serde(path);
    ASSERT_NO_THROW(serde.serialize_device_config(config));
    DeviceConfig decoded{};
    ASSERT_NO_THROW(serde.deserialize_device_config(decoded));
    ASSERT_EQ(decoded.layers.size(), 1);
    EXPECT_EQ(decoded.layers[0].buttons.values, config.layers[0].buttons.values);
}

TEST_F(SerDeRegression, InvalidShapeDoesNotReplaceCallerOrExistingFile) {
    const auto path = directory / "config.json";
    const std::string bad = R"({"device_type":{"num_keys":2,"num_encoders":0},"num_layers":1,"layers":[{"buttons":"[\"A\"]","knobs":[]}]})";
    std::ofstream(path) << bad;
    DeviceConfig config{};
    config.num_layers = 42;
    DeviceConfigSerDe serde(path.string());
    EXPECT_THROW(serde.deserialize_device_config(config), std::runtime_error);
    EXPECT_EQ(config.num_layers, 42);
    EXPECT_THROW(serde.serialize_device_config(config), std::runtime_error);
    std::ifstream input(path);
    const std::string actual{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    EXPECT_EQ(actual, bad);
}

TEST_F(SerDeRegression, ExplicitClearAndSkipRoundTripAcrossFormats) {
    DeviceConfig config{.device_type = {2, 1}, .num_layers = 1,
        .layers = {{.buttons = {.values = {"{clear}", ""}}, .knobs = {{"", "A", "{clear}"}}}}};
    for (const auto* extension : {".json", ".yaml", ".toml"}) {
        auto path = (directory / (std::string("config") + extension)).string();
        DeviceConfigSerDe serde(path);
        ASSERT_NO_THROW(serde.serialize_device_config(config));
        DeviceConfig decoded{};
        ASSERT_NO_THROW(serde.deserialize_device_config(decoded));
        ASSERT_EQ(decoded.layers.size(), 1);
        EXPECT_EQ(decoded.layers.front().buttons.values, config.layers.front().buttons.values);
        ASSERT_EQ(decoded.layers.front().knobs.size(), 1);
        EXPECT_EQ(decoded.layers.front().knobs[0].ccw, "");
        EXPECT_EQ(decoded.layers.front().knobs[0].press, "A");
        EXPECT_EQ(decoded.layers.front().knobs[0].cw, "{clear}");
    }
}
