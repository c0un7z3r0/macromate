#include <gtest/gtest.h>
#include "cli_options.hpp"
#include "read_device_command.hpp"

using macromate::logging::Verbosity;

TEST(CliOptions, FlagsBeforeAndAfterCommand) {
    const char* argv[] = {"macromate-cli", "--verbose", "read-device", "config.json", "--trace"};
    CLI::App app{"MacroMate CLI"};
    CliOptions options;
    options.setup(app);
    ReadDeviceCommand read;
    read.setup(app);
    ASSERT_NO_THROW(app.parse(5, argv));
    EXPECT_TRUE(read.selected());
    EXPECT_TRUE(options.verbose);
    EXPECT_TRUE(options.trace);
    EXPECT_EQ(options.verbosity(), Verbosity::Trace);
}

TEST(CliOptions, DefaultAndVerbose) {
    CLI::App app{"MacroMate CLI"};
    CliOptions options;
    options.setup(app);
    ReadDeviceCommand read;
    read.setup(app);
    EXPECT_EQ(options.verbosity(), Verbosity::Normal);
    const char* argv[] = {"macromate-cli", "read-device", "config.json", "--verbose"};
    ASSERT_NO_THROW(app.parse(4, argv));
    EXPECT_EQ(options.verbosity(), Verbosity::Verbose);
}
