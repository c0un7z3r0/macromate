#include <chrono>
#include <thread>

#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/screen/terminal.hpp>

#include "interactive_interface.hpp"
#include "ui_views.hpp"
#include "logger.hpp"

/// Run the terminal interface on the main thread.
int run_interactive(bool fullscreen, const LogHistory& history, macromate::logging::Verbosity verbosity) {
    using namespace ftxui;
    using namespace macromate::tui;

    auto screen = fullscreen ? ScreenInteractive::Fullscreen() : ScreenInteractive::TerminalOutput();
    // Workers are joined before screen and logger shutdown.
    UiController controller([&screen] { screen.PostEvent(Event::Custom); }, verbosity);
    auto interface = workspace(controller, history, [] {
        const auto dimensions = Terminal::Size();
        return TerminalSize{static_cast<int>(dimensions.dimx), static_cast<int>(dimensions.dimy)};
    }, fullscreen, screen.ExitLoopClosure());

    // Quill's backend never touches FTXUI. Only post a redraw when the
    // history revision changes, and stop/join this worker before screen teardown.
    std::jthread refresh([&](std::stop_token stop) {
        auto revision = history.revision();
        while (!stop.stop_requested()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            if (stop.stop_requested()) break;
            const auto next = history.revision();
            if (next != revision) {
                revision = next;
                try {
                    screen.PostEvent(Event::Custom);
                } catch (...) {
                    // A missed redraw must not terminate the application.
                }
            }
        }
    });

    screen.Loop(interface);
    refresh.request_stop();
    refresh.join();
    LOG_D("Application exited.");
    return 0;
}
