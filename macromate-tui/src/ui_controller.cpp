#include "ui_controller.hpp"
#include "background_operation.hpp"
#include "devices.hpp"
#include "logger.hpp"

#include <exception>
#include <filesystem>
#include <format>
#include "config_write_policy.hpp"
#include <utility>

namespace macromate::tui {

namespace {
struct UiJobResult {
    OperationResult operation;
    std::optional<std::map<DeviceInfo, std::string>> devices;
};

std::string target_label(const UiState& state) {
    return std::format("{} ({:04x}:{:04x})", state.descriptor->name,
        state.device->vendor_id, state.device->product_id);
}

template<class Value, std::size_t N>
std::string_view option_label(const std::array<LedOption<Value>, N>& options, Value value) {
    for (const auto& option : options) if (option.value == value) return option.label;
    return "Unknown";
}
} // namespace

struct UiController::Impl {
    explicit Impl(std::function<void()> callback) : notify(std::move(callback)) {}

    using Work = std::function<UiJobResult(const ProgressCallback&)>;

    void request_confirmation(UiState& state, ConfirmationInfo info, Work work) {
        pending = std::move(work);
        state.confirmation = std::move(info);
        state.navigation.open_confirmation();
        state.set_status("Confirm or cancel the operation.");
    }

    void start(UiState& state, Work work) {
        if (job.running()) return;
        try {
            job.start(std::move(work), notify);
        } catch (const std::exception& e) {
            state.set_status(std::string("Failed to start operation: ") + e.what(), StatusKind::Error);
            LOG_E("{}", state.status);
        }
    }

    std::function<void()> notify;
    BackgroundOperation<UiJobResult> job;
    Work pending;
};

UiController::UiController(std::function<void()> notify, logging::Verbosity verbosity)
    : state(verbosity), impl_(std::make_unique<Impl>(std::move(notify))) {}
UiController::~UiController() = default;

bool UiController::busy() const noexcept { return impl_->job.running(); }
OperationProgress UiController::progress() const { return impl_->job.progress(); }

void UiController::choose_device() {
    if (busy() || is_modal(state.navigation.page())) return;
    LOG_D("Device selection requested.");
    impl_->start(state, [](const ProgressCallback& progress) {
        report_progress(progress, "Finding devices");
        std::map<DeviceInfo, std::string> devices;
        auto result = run_device_operation("Device enumeration failed", "Device search complete.", [&] {
            devices = DeviceFactory::enumerate_devices();
        });
        if (result.ok && devices.empty()) result.message = "No supported devices found.";
        return UiJobResult{result, result.ok ? std::optional{std::move(devices)} : std::nullopt};
    });
}

void UiController::choose_file() {
    if (busy() || is_modal(state.navigation.page())) return;
    state.navigation.open_picker(Page::File);
    state.set_status("Select a configuration file.");
    LOG_D("Configuration file selection requested.");
}

void UiController::select_device() {
    if (busy() || state.navigation.page() != Page::Devices) return;
    if (state.device_index < 0 || static_cast<std::size_t>(state.device_index) >= state.devices.size()) {
        state.set_status("No HID interface selected.", StatusKind::Error);
        return;
    }
    if (!state.select_device(state.devices[state.device_index])) {
        state.set_status("Unknown device model.", StatusKind::Error);
        return;
    }
    state.navigation.close_picker();
    state.set_status("Selected device " + std::string(state.descriptor->name) + ".", StatusKind::Success);
    if (!state.descriptor->capabilities.read_config) {
        state.status += " Configuration reading is not supported.";
    }
    LOG_D("Selected device {}.", state.device->path);
}

void UiController::select_file(std::string path) {
    if (busy() || state.navigation.page() != Page::File || path.empty()) return;
    state.file = std::move(path);
    state.navigation.close_picker();
    state.set_status("Selected configuration file.", StatusKind::Success);
    LOG_D("Selected file: {}", state.file);
}

void UiController::cancel_picker() {
    if (busy() || !is_picker(state.navigation.page())) return;
    state.navigation.close_picker();
    state.set_status("Ready.");
}

void UiController::read() {
    if (busy() || is_modal(state.navigation.page()) || !state.can_read()) return;
    LOG_D("Configuration read requested.");
    try {
        namespace fs = std::filesystem;
        // Capture an absolute path so the confirmation and worker use the same
        // destination even if a relative path was supplied.
        const auto file = fs::absolute(state.file).string();
        std::error_code ec;
        const auto previous = fs::symlink_status(file, ec);
        if (ec && ec != std::errc::no_such_file_or_directory) {
            throw fs::filesystem_error("Failed to inspect configuration file", file, ec);
        }
        const bool replacing = fs::exists(previous);
        if (replacing && !fs::is_regular_file(previous)) {
            throw std::runtime_error("Configuration destination must be a regular file.");
        }
        const auto policy = replacing ? ConfigWritePolicy::ReplaceExisting : ConfigWritePolicy::CreateNew;
        auto work = [device = *state.device, file, policy](const ProgressCallback& progress) {
            return UiJobResult{read_device_config_result(device.vendor_id, device.product_id,
                file, device.path, device.serial_number, progress, policy), std::nullopt};
        };
        if (replacing) {
            impl_->request_confirmation(state, {"Overwrite configuration file?", target_label(state), state.device->path,
                file, "The existing file will be replaced.", "Overwrite"}, std::move(work));
        } else {
            impl_->start(state, std::move(work));
        }
    } catch (const std::exception& e) {
        state.set_status(e.what(), StatusKind::Error);
        LOG_E("{}", state.status);
    }
}

void UiController::write() {
    if (busy() || is_modal(state.navigation.page()) || !state.can_write()) return;
    LOG_D("Configuration write requested.");
    try {
        const auto file = std::filesystem::absolute(state.file).string();
        impl_->request_confirmation(state, {"Write configuration to device?", target_label(state), state.device->path,
            file, "Device bindings may be replaced.", "Write"},
            [device = *state.device, file](const ProgressCallback& progress) {
                return UiJobResult{write_device_config_result(device.vendor_id, device.product_id,
                    file, device.path, device.serial_number, progress), std::nullopt};
            });
    } catch (const std::exception& e) {
        state.set_status(e.what(), StatusKind::Error);
        LOG_E("{}", state.status);
    }
}

void UiController::program_led() {
    if (busy() || is_modal(state.navigation.page()) || !state.can_program_led()) return;
    try {
        const auto layer = state.led.layer_for_index(state.led_layer);
        const auto mode = state.led.mode();
        const auto color = state.led.color_for_programming();
        if (!state.led.mode_enabled(mode)) {
            throw std::runtime_error("Selected LED mode is not supported.");
        }
        auto detail = std::format("Layer: {} | Mode: {}", layer, option_label(led_mode_options, mode));
        if (state.led.color_enabled(color)) {
            detail += " | Color: " + std::string(option_label(led_color_options, color));
        }
        impl_->request_confirmation(state, {"Program LEDs?", target_label(state), state.device->path,
            {}, std::move(detail), "Program LEDs"},
            [device = *state.device, layer, mode, color](const ProgressCallback& progress) {
                return UiJobResult{program_led_result(device.vendor_id, device.product_id,
                    layer, mode, color, device.path, device.serial_number, progress), std::nullopt};
            });
    } catch (const std::exception& e) {
        state.set_status(e.what(), StatusKind::Error);
        LOG_E("{}", state.status);
    }
}

void UiController::confirm() {
    if (busy() || state.navigation.page() != Page::Confirmation || !impl_->pending) return;
    auto work = std::exchange(impl_->pending, {});
    state.confirmation.reset();
    state.navigation.close_confirmation();
    state.set_status("Starting confirmed operation.");
    LOG_D("Pending operation confirmed.");
    impl_->start(state, std::move(work));
}

void UiController::cancel_confirmation() {
    if (busy() || state.navigation.page() != Page::Confirmation) return;
    impl_->pending = {};
    state.confirmation.reset();
    state.navigation.close_confirmation();
    state.set_status("Operation cancelled.");
    LOG_D("Pending operation cancelled.");
}

void UiController::poll() {
    if (!busy()) return;
    try {
        if (auto result = impl_->job.take_ready()) {
            state.set_status(result->operation.message,
                result->operation.ok ? StatusKind::Success : StatusKind::Error);
            if (result->devices) {
                state.devices.clear();
                state.device_names.clear();
                state.device_index = 0;
                for (const auto& [device, description] : *result->devices) {
                    state.devices.push_back(device);
                    state.device_names.push_back(single_line(description));
                }
                state.navigation.open_picker(Page::Devices);
            }
        }
    } catch (const std::exception& e) {
        state.set_status(std::string("Background operation failed: ") + e.what(), StatusKind::Error);
        LOG_E("{}", state.status);
    }
}

} // namespace macromate::tui
