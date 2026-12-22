#include <gtest/gtest.h>
#include <filesystem>
#include <format>
#include <fstream>
#include <set>
#include <string>

#include "device_registry.hpp"

TEST(UdevRules, OnlyRegisteredHidrawDevicesReceiveLocalSessionAccess) {
    std::set<std::string> expected;
    for (const auto& device : device_registry) {
        expected.insert(std::format(
            "SUBSYSTEM==\"hidraw\", ATTRS{{idVendor}}==\"{:04x}\", ATTRS{{idProduct}}==\"{:04x}\", TAG+=\"uaccess\"",
            device.vendor_id, device.product_id));
    }
    std::ifstream rules(MACROMATE_UDEV_RULES_FILE);
    ASSERT_TRUE(rules.is_open());
    for (std::string line; std::getline(rules, line);) {
        if (line.empty() || line.starts_with('#')) continue;
        EXPECT_EQ(expected.erase(line), 1u);
    }
    EXPECT_TRUE(expected.empty());
}
