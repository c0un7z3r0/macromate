#include <CLI/CLI.hpp>
#include <exception>
#include "logger.hpp"

#include "read_device_command.hpp"
#include "write_device_command.hpp"
#include "led_mode_command.hpp"
#include "interactive_mode_command.hpp"

int main(int argc, char** argv)
{
    CLI::App app{"MacroMate"};

    ReadDeviceCommand read;
    WriteDeviceCommand write;
    LedModeCommand status;
    InteractiveModeCommand interactive;

    read.setup(app);
    write.setup(app);
    status.setup(app);
    interactive.setup(app);

    CLI11_PARSE(app, argc, argv);

    try {
        if (read.selected()) {
            return read.execute();
        }

        if (write.selected()) {
            return write.execute();
        }

        if (status.selected()) {
            return status.execute();
        }

        if (interactive.selected()) {
            return interactive.execute();
        }
    } catch (const std::exception& e) {
        LOG_E("Ошибка выполнения команды: {}", e.what());
        return -1;
    }

    return 0;
}
