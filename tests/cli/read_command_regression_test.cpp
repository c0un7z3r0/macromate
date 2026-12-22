#include <gtest/gtest.h>

#include "read_device_command.hpp"

TEST(ReadCommandRegression, LayerCountOptionHasBeenRemoved) {
    CLI::App app{"MacroMate"};
    ReadDeviceCommand read;
    read.setup(app);
    const char* argv[] = {"macromate", "read-device", "config.json", "--layers", "1"};
    EXPECT_THROW(app.parse(5, argv), CLI::ParseError);
}

TEST(ReadCommandRegression, AcceptsReadWithoutLayerCount) {
    CLI::App app{"MacroMate"};
    ReadDeviceCommand read;
    read.setup(app);
    const char* argv[] = {"macromate", "read-device", "config.json"};
    ASSERT_NO_THROW(app.parse(3, argv));
    EXPECT_TRUE(read.selected());
}
