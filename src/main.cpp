#include <CLI/CLI.hpp>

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

    return 0;
}
