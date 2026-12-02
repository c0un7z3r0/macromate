#pragma once

#include <CLI/CLI.hpp>

class InteractiveModeCommand {
public:
    void setup(CLI::App& parent);
    int execute();

    bool selected() const;

private:
    bool fullscreen_ = false;
    
    CLI::App* command_ = nullptr;
};
