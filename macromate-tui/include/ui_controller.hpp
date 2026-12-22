#pragma once

#include <functional>
#include <memory>
#include <string>

#include "operation_progress.hpp"
#include "ui_state.hpp"

namespace macromate::tui {

/// Own the single HID worker. Components only call these main-thread methods.
class UiController {
public:
    explicit UiController(std::function<void()> notify,
                          logging::Verbosity verbosity = logging::Verbosity::Normal);
    ~UiController();
    UiController(const UiController&) = delete;
    UiController& operator=(const UiController&) = delete;

    UiState state;

    [[nodiscard]] bool busy() const noexcept;
    [[nodiscard]] OperationProgress progress() const;

    void choose_device();
    void choose_file();
    void select_device();
    void select_file(std::string path);
    void cancel_picker();
    void read();
    void write();
    void program_led();
    /// Start the captured operation once, or discard it without touching HID.
    void confirm();
    void cancel_confirmation();
    void poll();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_; // worker joined before state is destroyed
};

} // namespace macromate::tui
