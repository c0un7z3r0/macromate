#include <cstdint>

#include "write_device_command.hpp"

#include "shared_functions.hpp"
#include "devices.hpp"

void WriteDeviceCommand::setup(CLI::App& parent)
{
    command_ = parent.add_subcommand(
        "write-device",
        "Write device config from file"
    );

    command_->add_option(
        "file",
        file_,
        "Config file"
    )->required();

    command_->add_option(
        "-v,--vid",
        vid_,
        "Vendor ID"
    );

    command_->add_option(
        "-p,--pid",
        pid_,
        "Product ID"
    );

    command_->add_option("--path", path_, "Exact HIDAPI interface path");
    command_->add_option("--serial", serial_, "Device serial number (UTF-8)");
}

bool WriteDeviceCommand::selected() const
{
    return command_ != nullptr && *command_;
}

int WriteDeviceCommand::execute() {
    uint16_t vid = get_id(vid_);
    uint16_t pid = get_id(pid_);

    LOG_D("Writing device configuration from file: {}.", file_);

    return write_device_config(vid, pid, file_, path_, serial_);
}
