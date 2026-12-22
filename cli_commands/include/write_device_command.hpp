#pragma once

#include <CLI/CLI.hpp>

/// Write configuration bindings to a selected HID device.
class WriteDeviceCommand {
public:
    /// Register the command and its options.
    void setup(CLI::App& parent);
    /// Execute the selected command and return its exit status.
    int execute();

    /// Return whether CLI11 parsed this subcommand.
    bool selected() const;

private:
    std::string file_;
    std::string vid_;
    std::string pid_;
    std::string path_;
    std::string serial_;

    CLI::App* command_ = nullptr;
};
