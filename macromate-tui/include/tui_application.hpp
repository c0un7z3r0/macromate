#pragma once

#include "log_options.hpp"

class LogHistory;

/// Run the terminal interface on the main thread.
int run_tui(bool fullscreen, const LogHistory& history, macromate::logging::Verbosity verbosity);
