#include <gtest/gtest.h>
#include "log_options.hpp"

using macromate::logging::select_verbosity;
using macromate::logging::Verbosity;

TEST(LogOptions, TraceTakesPrecedence) {
    EXPECT_EQ(select_verbosity(false, false), Verbosity::Normal);
    EXPECT_EQ(select_verbosity(true, false), Verbosity::Verbose);
    EXPECT_EQ(select_verbosity(false, true), Verbosity::Trace);
    EXPECT_EQ(select_verbosity(true, true), Verbosity::Trace);
}
