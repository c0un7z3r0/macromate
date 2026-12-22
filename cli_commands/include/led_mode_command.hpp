#pragma once

#include <CLI/CLI.hpp>

/// Program LED settings from command-line arguments.
class LedModeCommand {
public:
    /// Register the command and its options.
    void setup(CLI::App& parent);
    /// Execute the selected command and return its exit status.
    int execute();

    /// Return whether CLI11 parsed this subcommand.
    bool selected() const;

private:
    std::string layer_;
    std::string mode_;
    std::string color_;

    std::string vid_;
    std::string pid_;
    std::string path_;
    std::string serial_;

    CLI::App* command_ = nullptr;
};
