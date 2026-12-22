#pragma once

#include <CLI/CLI.hpp>

/// Launch the interactive terminal interface.
class InteractiveModeCommand {
public:
    /// Register the command and its options.
    void setup(CLI::App& parent);
    /// Execute the selected command and return its exit status.
    int execute();

    /// Return whether CLI11 parsed this subcommand.
    bool selected() const;

private:
    bool fullscreen_ = false;
    
    CLI::App* command_ = nullptr;
};
