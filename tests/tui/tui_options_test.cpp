#include <gtest/gtest.h>
#include "tui_options.hpp"

using macromate::logging::Verbosity;

TEST(TuiOptions, FullscreenAndLoggingFlags) {
    CLI::App app{"MacroMate TUI"};
    TuiOptions options;
    options.setup(app);
    EXPECT_FALSE(options.fullscreen);
    EXPECT_EQ(options.verbosity(), Verbosity::Normal);
    const char* argv[] = {"macromate-tui", "-f", "--verbose", "--trace"};
    ASSERT_NO_THROW(app.parse(4, argv));
    EXPECT_TRUE(options.fullscreen);
    EXPECT_EQ(options.verbosity(), Verbosity::Trace);
}

TEST(TuiOptions, NoInteractiveSubcommand) {
    CLI::App app{"MacroMate TUI"};
    TuiOptions options;
    options.setup(app);
    const char* argv[] = {"macromate-tui", "interactive"};
    EXPECT_THROW(app.parse(2, argv), CLI::ParseError);
}
