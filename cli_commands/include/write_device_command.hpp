#pragma once

#include <CLI/CLI.hpp>

class WriteDeviceCommand {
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

    CLI::App* command_ = nullptr;
};
