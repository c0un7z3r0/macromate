#include <gtest/gtest.h>
#include "shared_functions.hpp"

TEST(CriticalErrors, VidPidRejectsGarbageInsteadOfSelectingAutomatically) {
    EXPECT_EQ(get_id(""), 0);
    EXPECT_EQ(get_id("0x1189"), 0x1189);
    EXPECT_EQ(get_id("8890"), 0x8890);
    EXPECT_THROW(get_id("1189xyz"), std::runtime_error);
    EXPECT_THROW(get_id("10000"), std::runtime_error);
    EXPECT_THROW(get_id("0x"), std::runtime_error);
}

TEST(ConfigDiagnostics, RejectsMalformedLayerNumbers) {
    EXPECT_EQ(parse_layer_number("1"), 1);
    EXPECT_EQ(parse_layer_number("3"), 3);
    for (const auto* bad : {"", "0", "4", "-1", "1x", " 1", "1 ", "9999999999999"}) {
        EXPECT_THROW(parse_layer_number(bad), std::runtime_error);
    }
}

