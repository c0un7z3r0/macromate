#pragma once

#include <CLI/CLI.hpp>

class LedModeCommand {
public:
    void setup(CLI::App& parent);
    int execute();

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
