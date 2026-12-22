#include <CLI/CLI.hpp>
#include <exception>
#include <iostream>
#include <memory>

#include <quill/Frontend.h>
#include "logger.hpp"
#include "macromate/version.hpp"
#include "ftxui_log_sink.hpp"
#include "interactive_interface.hpp"
#include "tui_options.hpp"

int main(int argc, char** argv) {
    CLI::App app{"MacroMate TUI"};
    app.set_version_flag("--version", macromate::version_string);
    TuiOptions options;
    options.setup(app);
    CLI11_PARSE(app, argc, argv);

    try {
        auto history = std::make_shared<LogHistory>();
        auto sink = quill::Frontend::create_or_get_sink<FtxuiLogSink>("macromate_tui_history", history);
        const auto verbosity = options.verbosity();
        macromate::logging::LoggerSession logging("macromate-tui.log", verbosity, {sink});
        try {
            LOG_D("Interactive mode selected.");
            // The UI's workers are joined before the logging session is destroyed.
            return run_interactive(options.fullscreen, *history, verbosity);
        } catch (const std::exception& e) {
            LOG_E("Interactive session failed: {}", e.what());
            std::cerr << "Interactive session failed: " << e.what() << '\n';
            return -1;
        }
    } catch (const std::exception& e) {
        std::cerr << "Logging initialization failed: " << e.what() << '\n';
        return -1;
    }
}
