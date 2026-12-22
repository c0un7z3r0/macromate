#pragma once

#include <CLI/CLI.hpp>
#include "log_options.hpp"

/// Options for the standalone TUI application.
struct TuiOptions {
    bool fullscreen = false;
    bool verbose = false;
    bool trace = false;

    void setup(CLI::App& app) {
        app.add_flag("-f,--fullscreen", fullscreen, "Fullscreen interactive session");
        app.add_flag("--verbose", verbose, "Enable debug logging");
        app.add_flag("--trace", trace, "Enable trace logging, including complete HID reports");
    }

    auto verbosity() const noexcept {
        return macromate::logging::select_verbosity(verbose, trace);
    }
};
