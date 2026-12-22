#pragma once

class LogHistory;

/// Run the terminal interface on the main thread.
int run_interactive(bool fullscreen, const LogHistory& history);
