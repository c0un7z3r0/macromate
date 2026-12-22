#pragma once

#include <algorithm>
#include <cstdint>
#include <format>
#include <stdexcept>
#include <span>
#include <optional>
#include <utility>
#include <vector>

#include "base_device_proto.hpp"
#include "device_config_structs.hpp"
#include "device_layout.hpp"
#include "device_registry.hpp"
#include "device_config_values_parser.hpp"
#include "device_structs.hpp"
#include "device_transport.hpp"
#include "logger.hpp"
#include "operation_progress.hpp"

/// Device operations throw on error; a partial read is never returned.
class IDevice {
public:
    virtual ~IDevice() = default;

    /// Return the protocol capabilities for this device.
    virtual const DeviceCapabilities& capabilities() const noexcept = 0;

    /// Read every supported layer and return a complete configuration.
    /// @param progress Optional callback; reports completed layers.
    /// @throws std::runtime_error On an unsupported operation, invalid report or timeout.
    virtual DeviceConfig fetch_device_config(const ProgressCallback& progress = {}) = 0;
    /// Program the LED mode/color for a one-based layer.
    /// @param layer One-based HID layer.
    /// @param mode Requested LED mode.
    /// @param color Requested LED color.
    /// @param progress Optional packet progress callback.
    virtual void program_led(uint8_t layer, LedMode mode, LedColor color, const ProgressCallback& progress = {}) = 0;
    /// Validate all bindings before sending any HID report.
    /// @throws std::runtime_error On invalid bindings or a transport error.
    virtual void program_keys(KeyConfigLayers& config_keys, const ProgressCallback& progress = {}) = 0;
};

/// Device implementation composed from a protocol codec and an injectable transport.
template <typename Protocol, typename TransportType = Transport>
class Device : public IDevice {
public:
    /// Resolve and open a supported interface, optionally by serial number.
    Device(const char* serial_number = nullptr) :
        transport(Protocol::vendor_id, Protocol::product_id, serial_number) {}

    /// Open the exact HID path after checking that its VID/PID matches Protocol.
    explicit Device(const DeviceInfo& device) :
        transport(checked_device(device)) {}

    /// Inject a transport to test command sequences without a HID device.
    template <typename... Args>
    explicit Device(std::in_place_t, Args&&... args) :
        transport(std::forward<Args>(args)...) {}

    /// @copydoc IDevice::capabilities
    const DeviceCapabilities& capabilities() const noexcept override {
        return Protocol::capabilities;
    }

    /// @copydoc IDevice::fetch_device_config
    DeviceConfig fetch_device_config(const ProgressCallback& progress = {}) override {
        if (!capabilities().read_config) {
            throw std::runtime_error("Configuration reading is not supported by this device.");
        }
        const auto layer_count = static_cast<size_t>(capabilities().max_layers);
        if (layer_count == 0) {
            throw std::runtime_error("Device declares no supported layers.");
        }
        require_connected();
        DeviceConfig config{};
        LOG_I("Reading device {}.", transport.info());
        report_progress(progress, "Detecting device layout");
        fetch_device_type(config.device_type);
        const auto layout = DeviceLayout::from_device_type(config.device_type);
        if (!layout.assignment_count()) {
            throw std::runtime_error("Invalid number of device assignments.");
        }

        // A timeout for any supported layer is an error, not evidence that
        // the layer is absent. Never return an incomplete configuration.
        report_progress(progress, "Reading layers", 0, layer_count);
        for (size_t layer = 1; layer <= layer_count; ++layer) {
            fetch_device_layer(static_cast<uint8_t>(layer), config, layout);
            report_progress(progress, "Reading layers", layer, layer_count);
        }
        config.num_layers = static_cast<int>(config.layers.size());
        LOG_I("Finished reading device {}.", transport.info());
        return config;
    }

    /// @copydoc IDevice::program_led
    void program_led(uint8_t layer, LedMode mode, LedColor color, const ProgressCallback& progress = {}) override {
        if (!capabilities().led) {
            throw std::runtime_error("LED programming is not supported by this device.");
        }
        require_connected();
        validate_layer(layer);
        std::vector<DevicePacket> packets;
        if (auto start = Protocol::make_start_led_packet(layer)) {
            packets.push_back(*start);
        }
        packets.push_back(Protocol::make_set_led_packet(layer, mode, color));
        packets.push_back(Protocol::make_end_led_packet());
        send_packets(packets, "Programming LEDs", progress);
    }

    /// @copydoc IDevice::program_keys
    void program_keys(KeyConfigLayers& config_layers, const ProgressCallback& progress = {}) override {
        if (!capabilities().write_config) {
            throw std::runtime_error("Configuration writing is not supported by this device.");
        }
        require_connected();
        if (config_layers.empty() || config_layers.size() > capabilities().max_layers) {
            throw std::runtime_error("Invalid number of configuration layers.");
        }

        // Build every packet, including commit reports, before the first
        // HID write so that an invalid macro cannot cause a partial write.
        report_progress(progress, "Validating bindings");
        std::vector<DevicePacket> packets;
        bool has_bindings = false;
        for (size_t idx = 0; idx < config_layers.size(); ++idx) {
            const auto layer = static_cast<uint8_t>(idx + 1);
            auto& keys = config_layers[idx];
            if (keys.empty()) {
                continue;
            }

            if (auto start = Protocol::make_start_key_bind_packet(layer)) {
                packets.push_back(*start);
            }
            for (auto& key : keys) {
                std::vector<DevicePacket> commands;
                try {
                    commands = Protocol::make_key_bind_packet(key, layer);
                } catch (const std::exception& e) {
                    throw std::runtime_error("Layer " + std::to_string(layer) +
                        ", key " + std::to_string(key.key_id) + ": " + e.what());
                }
                if (commands.empty()) {
                    throw std::runtime_error("Failed to build a key binding packet.");
                }
                has_bindings = true;
                packets.insert(packets.end(), commands.begin(), commands.end());
            }
            auto end = Protocol::make_end_key_bind_packets();
            packets.insert(packets.end(), end.begin(), end.end());
        }
        if (!has_bindings) {
            throw std::runtime_error("No bindings to program.");
        }
        send_packets(packets, "Writing HID packets", progress);
    }

private:
    void send_packets(const std::vector<DevicePacket>& packets, std::string_view stage,
                      const ProgressCallback& progress) {
        report_progress(progress, stage, 0, packets.size());
        for (size_t i = 0; i < packets.size(); ++i) {
            try {
                send_packet(packets[i]);
            } catch (const std::exception& e) {
                throw std::runtime_error("Writing packet " + std::to_string(i + 1) +
                    " of " + std::to_string(packets.size()) +
                    " failed; the device may have been partially modified: " + e.what());
            }
            report_progress(progress, stage, i + 1, packets.size());
        }
    }

    static const DeviceInfo& checked_device(const DeviceInfo& info) {
        if (info.vendor_id != Protocol::descriptor.vendor_id ||
            info.product_id != Protocol::descriptor.product_id) {
            throw std::runtime_error("Device VID/PID does not match the protocol.");
        }
        return info;
    }

    void require_connected() {
        if (!transport.connected()) {
            throw std::runtime_error("Device is not connected: " + transport.info());
        }
    }

    static void validate_layer(uint8_t layer) {
        if (layer == 0 || layer > Protocol::capabilities.max_layers) {
            throw std::runtime_error("Invalid layer number.");
        }
    }

    void send_packet(const DevicePacket& packet) {
        require_connected();
        const int sent = transport.send(packet.data(), packet.size());
        if (sent < 0) {
            throw std::runtime_error("HID report write failed.");
        }
        if (sent != static_cast<int>(packet.size())) {
            throw std::runtime_error("Incomplete HID report write.");
        }
    }

    void send_optional(const OptionalDevicePacket& packet) {
        if (packet) {
            send_packet(*packet);
        }
    }

    int receive(uint8_t* response) {
        const int size = transport.receive(response);
        if (size < 0 || size > Transport::response_max_size) {
            throw std::runtime_error("HID report read failed.");
        }
        return size;
    }

    void fetch_device_type(DeviceType& device_type) {
        auto command = Protocol::make_device_type_packet();
        if (!command) {
            throw std::runtime_error("Configuration reading is not supported by this protocol.");
        }
        send_packet(*command);

        uint8_t response[Transport::response_max_size]{};
        const int size = receive(response);
        Protocol::parse_device_type_response(
            std::span<const uint8_t>(response, static_cast<size_t>(size)), device_type);
    }

    // The device layout determines the expected number of bindings.
    // Reports may arrive with pauses; permit up to
    // three consecutive 50 ms timeouts without resending the request.
    void fetch_device_layer(uint8_t layer, DeviceConfig& config, const DeviceLayout& layout) {
        auto command = Protocol::make_read_config_packet(config.device_type, layer);
        if (!command) {
            throw std::runtime_error("Configuration reading is not supported by this protocol.");
        }
        send_packet(*command);

        const auto expected = layout.assignment_count();
        // A report may arrive out of order. Its key ID is authoritative.
        std::vector<std::optional<std::string>> keys(expected);
        size_t received_keys = 0;
        uint8_t response[Transport::response_max_size]{};
        constexpr size_t max_consecutive_timeouts = 3;
        size_t consecutive_timeouts = 0;
        for (;;) {
            const int size = receive(response);
            if (size == 0) {
                if (received_keys == expected) {
                    // One quiet interval after receiving all bindings helps
                    // detect unexpected reports before reading the next layer.
                    break;
                }
                if (++consecutive_timeouts >= max_consecutive_timeouts) {
                    throw std::runtime_error(std::format(
                        "Layer {} read timed out: received {} of {} bindings.",
                        layer, received_keys, expected));
                }
                continue;
            }
            consecutive_timeouts = 0;
            auto mapping = Protocol::decode_read_config_response(
                std::span<const uint8_t>(response, static_cast<size_t>(size)));
            if (mapping.layer != layer || mapping.key_id == 0 || mapping.key_id > expected) {
                throw std::runtime_error("Response refers to a different layer or key.");
            }
            auto& slot = keys[mapping.key_id - 1];
            if (slot.has_value()) {
                throw std::runtime_error("Duplicate key binding in HID response.");
            }
            slot = mapping.value.empty()
                ? std::string(clear_binding_token)
                : std::move(mapping.value);
            ++received_keys;
        }
        // The loop exits only after receiving every unique expected ID.
        Layer result{};
        for (size_t i = 0; i < layout.button_count(); ++i) {
            result.buttons.values.push_back(std::move(*keys[layout.button_id(i) - 1]));
        }
        for (size_t i = 0; i < layout.encoder_count(); ++i) {
            const auto ids = layout.encoder_ids(i);
            result.knobs.push_back(Knob{
                .ccw = std::move(*keys[ids.ccw - 1]),
                .press = std::move(*keys[ids.press - 1]),
                .cw = std::move(*keys[ids.cw - 1])
            });
        }
        config.layers.push_back(std::move(result));
    }

    TransportType transport;
};
