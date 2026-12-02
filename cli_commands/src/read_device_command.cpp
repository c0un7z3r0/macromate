#include <cstdint>

#include "read_device_command.hpp"

#include "shared_functions.hpp"
#include "devices.hpp"

void ReadDeviceCommand::setup(CLI::App& parent) {
    command_ = parent.add_subcommand(
        "read-device",
        "Get device config to file"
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
}

bool ReadDeviceCommand::selected() const {
    return command_ != nullptr && *command_;
}

int ReadDeviceCommand::execute() {
    uint16_t vid = get_id(vid_);
    uint16_t pid = get_id(pid_);

    LOG_D("Чтение конфига устройства в файл: {}.", file_);

    return read_device_config(vid, pid, file_);
}
