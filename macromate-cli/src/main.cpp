#include <CLI/CLI.hpp>
#include <exception>
#include <iostream>

#include <quill/Frontend.h>
#include <quill/sinks/ConsoleSink.h>
#include "logger.hpp"
#include "macromate/version.hpp"
#include "console_log_colors.hpp"
#include "cli_options.hpp"
#include "read_device_command.hpp"
#include "write_device_command.hpp"
#include "led_mode_command.hpp"

int main(int argc, char** argv) {
    CLI::App app{"MacroMate CLI"};
    app.set_version_flag("--version", macromate::version_string);
    CliOptions options;
    options.setup(app);
    ReadDeviceCommand read;
    WriteDeviceCommand write;
    LedModeCommand led;

    read.setup(app);
    write.setup(app);
    led.setup(app);
    CLI11_PARSE(app, argc, argv);

    if (!read.selected() && !write.selected() && !led.selected()) {
        return 0;
    }

    try {
        quill::ConsoleSinkConfig config;
        config.set_colour_mode(quill::ConsoleSinkConfig::ColourMode::Always);
        config.set_colours(get_colors_for_quill());
        auto console = quill::Frontend::create_or_get_sink<quill::ConsoleSink>("macromate_cli_console", config);
        macromate::logging::LoggerSession logging("macromate-cli.log", options.verbosity(), {console});
        try {
            if (read.selected()) return read.execute();
            if (write.selected()) return write.execute();
            if (led.selected()) return led.execute();
        } catch (const std::exception& e) {
            LOG_E("Command execution failed: {}", e.what());
            return -1;
        }
    } catch (const std::exception& e) {
        std::cerr << "Logging initialization failed: " << e.what() << '\n';
        return -1;
    }
    return 0;
}
