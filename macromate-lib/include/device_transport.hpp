#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <format>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include <hidapi/hidapi.h>

#include "logger.hpp"
#include "device_registry.hpp"

/// Identity of one HID interface, including its exact path and serial number.
struct DeviceInfo {
    uint16_t vendor_id{};
    uint16_t product_id{};
    std::string serial_number;
    std::string path;                // HIDAPI path, not a filesystem canonical path
    int interface_number{-1};
    uint16_t usage_page{};
    uint16_t usage{};

    bool operator<(const DeviceInfo& other) const {
        return std::tie(vendor_id, product_id, path) <
               std::tie(other.vendor_id, other.product_id, other.path);
    }
};

using DeviceList = std::map<DeviceInfo, std::string>;

// Never choose an arbitrary device/interface when several match.
/// Select a unique matching HID interface; reject missing and ambiguous matches.
inline DeviceInfo select_hid_device(const DeviceList& devices, uint16_t vid = 0,
                                    uint16_t pid = 0, std::string_view path = {},
                                    std::string_view serial = {}) {
    const DeviceInfo* selected = nullptr;
    std::string candidates;
    size_t count = 0;
    for (const auto& [device, description] : devices) {
        if (!supported_device(device.vendor_id, device.product_id) ||
            device.path.empty() ||
            (vid && device.vendor_id != vid) ||
            (pid && device.product_id != pid) ||
            (!path.empty() && device.path != path) ||
            (!serial.empty() && device.serial_number != serial)) {
            continue;
        }
        selected = &device;
        ++count;
        candidates += "\n  " + description;
    }
    if (count == 0) {
        throw std::runtime_error("No matching HID interface found.");
    }
    if (count != 1) {
        throw std::runtime_error("Multiple HID interfaces found. Specify --path:" + candidates);
    }
    return *selected;
}

// Minimal API adapter; a fake API can be injected by unit tests.
/// Production HIDAPI adapter; replaceable with a fake implementation in tests.
struct NativeHidApi {
    using Handle = hid_device;
    using Info = hid_device_info;

    static int init() { return hid_init(); }
    static int exit() noexcept { return hid_exit(); }
    static Info* enumerate(uint16_t vid, uint16_t pid) { return hid_enumerate(vid, pid); }
    static void free_enumeration(Info* info) noexcept { hid_free_enumeration(info); }
    static Handle* open_path(const char* path) { return hid_open_path(path); }
    static void close(Handle* handle) noexcept { hid_close(handle); }
    static int write(Handle* handle, const uint8_t* data, size_t size) {
        return hid_write(handle, data, size);
    }
    static int read_timeout(Handle* handle, uint8_t* data, size_t size, int timeout) {
        return hid_read_timeout(handle, data, size, timeout);
    }
};

/// HIDAPI initialization failure.
class HidInitError : public std::runtime_error {
public:
    HidInitError() : std::runtime_error("Failed to initialize HIDAPI.") {}
};

// HIDAPI has library-wide init/exit. Enumeration and open handles hold
// independent leases, so enumerating cannot shut down an active connection.
template <typename Api>
class HidContext {
public:
    HidContext() {
        std::lock_guard lock(mutex);
        if (users == 0 && Api::init() != 0) {
            throw HidInitError();
        }
        ++users;
    }

    ~HidContext() noexcept {
        std::lock_guard lock(mutex);
        if (--users == 0) {
            Api::exit();
        }
    }

    HidContext(const HidContext&) = delete;
    HidContext& operator=(const HidContext&) = delete;
    HidContext(HidContext&&) = delete;
    HidContext& operator=(HidContext&&) = delete;

private:
    inline static std::mutex mutex;
    inline static size_t users = 0;
};

// Convert HIDAPI display strings to UTF-8 without changing global locale.
// Supports both UTF-16 wchar_t (Windows) and UTF-32 wchar_t (Linux/macOS).
inline std::string hid_wide_to_utf8(const wchar_t* text) {
    if (!text) {
        return {};
    }
    std::string result;
    for (size_t i = 0; text[i] != 0; ++i) {
        uint32_t cp = static_cast<uint32_t>(text[i]);
        if constexpr (sizeof(wchar_t) == 2) {
            if (cp >= 0xd800 && cp <= 0xdbff) {
                const auto next = static_cast<uint32_t>(text[i + 1]);
                if (next >= 0xdc00 && next <= 0xdfff) {
                    cp = 0x10000 + ((cp - 0xd800) << 10) + next - 0xdc00;
                    ++i;
                }
            }
        }
        if (cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) {
            cp = 0xfffd;
        }
        auto byte = [&](uint32_t value) { result.push_back(static_cast<char>(value)); };
        if (cp < 0x80) {
            byte(cp);
        } else if (cp < 0x800) {
            byte(0xc0 | (cp >> 6));
            byte(0x80 | (cp & 0x3f));
        } else if (cp < 0x10000) {
            byte(0xe0 | (cp >> 12));
            byte(0x80 | ((cp >> 6) & 0x3f));
            byte(0x80 | (cp & 0x3f));
        } else {
            byte(0xf0 | (cp >> 18));
            byte(0x80 | ((cp >> 12) & 0x3f));
            byte(0x80 | ((cp >> 6) & 0x3f));
            byte(0x80 | (cp & 0x3f));
        }
    }
    return result;
}

template <typename Api = NativeHidApi>
/// RAII transport for one opened HID interface; owns a shared HIDAPI lease.
class BasicTransport {
public:
    enum class TransportError : uint8_t {
        HidapiInitError = 0,
        UnknownError = 255
    };

    static constexpr uint8_t response_max_size = 72;
    static constexpr uint8_t packet_max_size = 65;

    // Legacy VID/PID/SN selection is retained, but is resolved to a unique path.
    BasicTransport(uint16_t vid, uint16_t pid, const char* serial_number = nullptr)
        : BasicTransport(resolve_device(vid, pid, {}, serial_number ? serial_number : "")) {}

    /// Open the exact selected path, never a fallback interface.
    explicit BasicTransport(const DeviceInfo& selected) : device(selected) {
        if (!supported_device(device.vendor_id, device.product_id) || device.path.empty() ||
            device.path.find('\0') != std::string::npos) {
            throw std::runtime_error("Invalid HID interface.");
        }
        context.emplace();
        handle.reset(Api::open_path(device.path.c_str()));
        if (!handle) {
            throw std::runtime_error("Failed to open HID interface: " + device.path);
        }
        LOG_I("Connected to device {}.", info());
    }

    ~BasicTransport() = default;
    BasicTransport(const BasicTransport&) = delete;
    BasicTransport& operator=(const BasicTransport&) = delete;
    BasicTransport(BasicTransport&&) = delete;
    BasicTransport& operator=(BasicTransport&&) = delete;

    /// Enumerate only registered models and matching HID interfaces.
    static std::expected<DeviceList, TransportError> enumerate_acceptable_devices(
        uint16_t vid = 0, uint16_t pid = 0) {
        try {
            HidContext<Api> lease;
            DeviceList devices;
            for (const auto& id : device_registry) {
                if ((!vid || vid == id.vendor_id) && (!pid || pid == id.product_id)) {
                    enumerate(id.vendor_id, id.product_id, devices);
                }
            }
            return devices;
        } catch (const HidInitError&) {
            return std::unexpected(TransportError::HidapiInitError);
        }
    }

    /// Resolve a unique concrete path from the supplied filters.
    static DeviceInfo resolve_device(uint16_t vid = 0, uint16_t pid = 0,
                                     std::string_view path = {}, std::string_view serial = {}) {
        auto devices = enumerate_acceptable_devices(vid, pid);
        if (!devices) {
            throw HidInitError();
        }
        return select_hid_device(*devices, vid, pid, path, serial);
    }

    bool connected() const noexcept { return static_cast<bool>(handle); }

    /// Send a report. A negative return indicates an error.
    int send(const uint8_t* data, size_t size) {
        if (!connected() || !data || size > packet_max_size) {
            return -1;
        }
        if (size == 0) {
            return 0;
        }
        if (macromate::logging::trace_logging_enabled()) {
            LOG_T("Write {} bytes: {}", size, format_report(data, size));
        }
        const int written = Api::write(handle.get(), data, size);
        if (written < 0) {
            close();
        }
        return written;
    }

    // The caller supplies response_max_size bytes, as in the original API.
    /// Read a report into a response_max_size buffer. Zero denotes a timeout.
    int receive(uint8_t* data) {
        if (!connected() || !data) {
            return -1;
        }
        const int received = Api::read_timeout(handle.get(), data, response_max_size, 50);
        if (received < 0 || received > response_max_size) {
            close();
            return -1;
        }
        if (received > 0 && macromate::logging::trace_logging_enabled()) {
            LOG_T("Read {} bytes: {}", received, format_report(data, static_cast<size_t>(received)));
        }
        return received;
    }

    /// Format an entire HID report without truncating or reading past its length.
    static std::string format_report(const uint8_t* data, size_t size) {
        std::string output;
        output.reserve(size * 3);
        constexpr char hex[] = "0123456789abcdef";
        for (size_t i = 0; i < size; ++i) {
            if (i != 0) output += ' ';
            output += hex[data[i] >> 4];
            output += hex[data[i] & 0x0f];
        }
        return output;
    }

    static std::string info(uint16_t vid, uint16_t pid) {
        return std::format("VID={:#06x} PID={:#06x}", vid, pid);
    }

    std::string info() const {
        return info(device.vendor_id, device.product_id) + " path=" + device.path;
    }

private:
    struct HandleDeleter {
        void operator()(typename Api::Handle* value) const noexcept { Api::close(value); }
    };
    struct EnumerationDeleter {
        void operator()(typename Api::Info* value) const noexcept { Api::free_enumeration(value); }
    };

    static void enumerate(uint16_t vid, uint16_t pid, DeviceList& devices) {
        std::unique_ptr<typename Api::Info, EnumerationDeleter> list(Api::enumerate(vid, pid));
        for (auto* entry = list.get(); entry; entry = entry->next) {
            if (!entry->path || !*entry->path ||
                entry->vendor_id != vid || entry->product_id != pid) {
                continue;
            }
            DeviceInfo found{
                .vendor_id = entry->vendor_id,
                .product_id = entry->product_id,
                .serial_number = hid_wide_to_utf8(entry->serial_number),
                .path = entry->path,
                .interface_number = entry->interface_number,
                .usage_page = entry->usage_page,
                .usage = entry->usage
            };
            auto description = std::format("{} SN={} IF={} usage={:#06x}:{:#06x} path={}",
                info(vid, pid), found.serial_number, found.interface_number,
                found.usage_page, found.usage, found.path);
            devices.emplace(std::move(found), std::move(description));
        }
    }

    void close() noexcept {
        // Release the handle before its HIDAPI lease, even after I/O errors.
        handle.reset();
        context.reset();
    }

    DeviceInfo device;
    std::optional<HidContext<Api>> context;
    std::unique_ptr<typename Api::Handle, HandleDeleter> handle;
};

using Transport = BasicTransport<>;
