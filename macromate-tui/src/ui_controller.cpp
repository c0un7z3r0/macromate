#include "ui_controller.hpp"
#include "background_operation.hpp"
#include "devices.hpp"
#include "logger.hpp"

#include <exception>
#include <utility>

namespace macromate::tui {

namespace {
struct UiJobResult {
    OperationResult operation;
    std::optional<std::map<DeviceInfo, std::string>> devices;
};
} // namespace

struct UiController::Impl {
    explicit Impl(std::function<void()> callback) : notify(std::move(callback)) {}

    void start(UiState& state, std::function<UiJobResult(const ProgressCallback&)> work) {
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
};

UiController::UiController(std::function<void()> notify, logging::Verbosity verbosity)
    : state(verbosity), impl_(std::make_unique<Impl>(std::move(notify))) {}
UiController::~UiController() = default;

bool UiController::busy() const noexcept { return impl_->job.running(); }
OperationProgress UiController::progress() const { return impl_->job.progress(); }

void UiController::choose_device() {
    if (busy() || is_picker(state.navigation.page())) return;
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
    if (busy() || is_picker(state.navigation.page())) return;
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
    if (busy() || !state.can_read()) return;
    LOG_D("Configuration read requested.");
    impl_->start(state, [device = *state.device, file = state.file](const ProgressCallback& progress) {
        return UiJobResult{read_device_config_result(device.vendor_id, device.product_id,
            file, device.path, device.serial_number, progress), std::nullopt};
    });
}

void UiController::write() {
    if (busy() || !state.can_write()) return;
    LOG_D("Configuration write requested.");
    impl_->start(state, [device = *state.device, file = state.file](const ProgressCallback& progress) {
        return UiJobResult{write_device_config_result(device.vendor_id, device.product_id,
            file, device.path, device.serial_number, progress), std::nullopt};
    });
}

void UiController::program_led() {
    if (busy() || !state.can_program_led()) return;
    try {
        const auto layer = state.led.layer_for_index(state.led_layer);
        const auto mode = state.led.mode();
        const auto color = state.led.color_for_programming();
        if (!state.led.mode_enabled(mode)) {
            throw std::runtime_error("Selected LED mode is not supported.");
        }
        impl_->start(state, [device = *state.device, layer, mode, color](const ProgressCallback& progress) {
            return UiJobResult{program_led_result(device.vendor_id, device.product_id,
                layer, mode, color, device.path, device.serial_number, progress), std::nullopt};
        });
    } catch (const std::exception& e) {
        state.set_status(e.what(), StatusKind::Error);
        LOG_E("{}", state.status);
    }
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
