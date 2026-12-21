#pragma once

#include <CLI/CLI.hpp>

#include "device_registry.hpp"

class ReadDeviceCommand {
public:
    void setup(CLI::App& parent);
    int execute();

    bool selected() const;

private:
    std::string file_;
    std::string vid_;
    std::string pid_;
    std::string path_;
    std::string serial_;
    int layers_ = static_cast<int>(default_read_layers);

    CLI::App* command_ = nullptr;
};
