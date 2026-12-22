#include <gtest/gtest.h>

#include <array>
#include <string>
#include <type_traits>
#include <vector>

#include "device_transport.hpp"

namespace {
struct FakeHidApi {
    struct Info {
        uint16_t vendor_id;
        uint16_t product_id;
        const char* path;
        const wchar_t* serial_number;
        int interface_number;
        uint16_t usage_page;
        uint16_t usage;
        Info* next;
    };
    struct Handle {};

    inline static int init_calls = 0;
    inline static int exit_calls = 0;
    inline static int close_calls = 0;
    inline static int free_calls = 0;
    inline static bool fail_init = false;
    inline static bool fail_open = false;
    inline static int write_result = 65;
    inline static int read_result = 0;
    inline static std::string opened_path;
    inline static std::vector<std::string> events;
    inline static Handle handle;
    inline static Info second{0x1189, 0x8840, "hid-b", L"", 2, 0xff00, 1, nullptr};
    inline static Info first{0x1189, 0x8840, "hid-a", L"", 1, 0xff00, 1, &second};
    inline static Info third{0x1189, 0x8890, "hid-c", L"serial-c", 1, 0xff00, 1, nullptr};

    static void reset() {
        init_calls = exit_calls = close_calls = free_calls = 0;
        fail_init = fail_open = false;
        write_result = 65;
        read_result = 0;
        opened_path.clear();
        events.clear();
    }
    static int init() {
        ++init_calls;
        events.push_back("init");
        return fail_init ? -1 : 0;
    }
    static int exit() noexcept {
        ++exit_calls;
        events.push_back("exit");
        return 0;
    }
    static Info* enumerate(uint16_t vid, uint16_t pid) {
        if (vid == 0x1189 && pid == 0x8840) return &first;
        if (vid == 0x1189 && pid == 0x8890) return &third;
        return nullptr;
    }
    static void free_enumeration(Info*) noexcept { ++free_calls; }
    static Handle* open_path(const char* path) {
        opened_path = path;
        events.push_back("open");
        return fail_open ? nullptr : &handle;
    }
    static void close(Handle*) noexcept {
        ++close_calls;
        events.push_back("close");
    }
    static int write(Handle*, const uint8_t*, size_t) { return write_result; }
    static int read_timeout(Handle*, uint8_t*, size_t, int) { return read_result; }
};

using TestTransport = BasicTransport<FakeHidApi>;

DeviceInfo example_device() {
    return DeviceInfo{.vendor_id = 0x1189, .product_id = 0x8840,
                      .path = "hid-b", .interface_number = 2};
}

static_assert(!std::is_copy_constructible_v<Transport>);
static_assert(!std::is_copy_assignable_v<Transport>);
static_assert(!std::is_move_constructible_v<Transport>);
} // namespace

// P1-04: reference-counted library lifetime and unique ownership.
TEST(TransportRegression, EnumerationDoesNotShutDownAnOpenHandle) {
    FakeHidApi::reset();
    {
        TestTransport first(example_device());
        EXPECT_EQ(FakeHidApi::init_calls, 1);
        {
            TestTransport second(example_device());
            auto devices = TestTransport::enumerate_acceptable_devices();
            ASSERT_TRUE(devices);
            EXPECT_EQ(devices->size(), 3);
            EXPECT_EQ(FakeHidApi::free_calls, 2);
            EXPECT_EQ(FakeHidApi::init_calls, 1);
            EXPECT_EQ(FakeHidApi::exit_calls, 0);
        }
        EXPECT_EQ(FakeHidApi::close_calls, 1);
        EXPECT_EQ(FakeHidApi::exit_calls, 0);
        EXPECT_TRUE(first.connected());
    }
    EXPECT_EQ(FakeHidApi::close_calls, 2);
    EXPECT_EQ(FakeHidApi::exit_calls, 1);
    ASSERT_EQ(FakeHidApi::events.size(), 6);
    EXPECT_EQ(FakeHidApi::events[4], "close");
    EXPECT_EQ(FakeHidApi::events[5], "exit");
}

TEST(TransportRegression, FailedInitializationDoesNotCallExitOrClose) {
    FakeHidApi::reset();
    FakeHidApi::fail_init = true;
    EXPECT_THROW((void)TestTransport{example_device()}, HidInitError);
    const auto result = TestTransport::enumerate_acceptable_devices();
    EXPECT_FALSE(result);
    EXPECT_EQ(FakeHidApi::init_calls, 2);
    EXPECT_EQ(FakeHidApi::exit_calls, 0);
    EXPECT_EQ(FakeHidApi::close_calls, 0);
    EXPECT_TRUE(FakeHidApi::opened_path.empty());
}

TEST(TransportRegression, FailedOpenReleasesExactlyOneLease) {
    FakeHidApi::reset();
    FakeHidApi::fail_open = true;
    EXPECT_THROW((void)TestTransport{example_device()}, std::runtime_error);
    EXPECT_EQ(FakeHidApi::init_calls, 1);
    EXPECT_EQ(FakeHidApi::exit_calls, 1);
    EXPECT_EQ(FakeHidApi::close_calls, 0);
}

TEST(TransportRegression, IoErrorsReleaseHandleAndLeaseOnlyOnce) {
    for (bool read : {false, true}) {
        FakeHidApi::reset();
        {
            TestTransport transport(example_device());
            std::array<uint8_t, TestTransport::response_max_size> data{};
            if (read) {
                FakeHidApi::read_result = -1;
                EXPECT_EQ(transport.receive(data.data()), -1);
            } else {
                FakeHidApi::write_result = -1;
                EXPECT_EQ(transport.send(data.data(), TestTransport::packet_max_size), -1);
            }
            EXPECT_FALSE(transport.connected());
            EXPECT_EQ(FakeHidApi::close_calls, 1);
            EXPECT_EQ(FakeHidApi::exit_calls, 1);
        }
        EXPECT_EQ(FakeHidApi::close_calls, 1);
        EXPECT_EQ(FakeHidApi::exit_calls, 1);
    }
}

TEST(TransportRegression, InvalidDeviceDoesNotInitializeHidapi) {
    FakeHidApi::reset();
    auto unsupported = example_device();
    unsupported.product_id = 0xffff;
    EXPECT_THROW((void)TestTransport{unsupported}, std::runtime_error);
    auto no_path = example_device();
    no_path.path.clear();
    EXPECT_THROW((void)TestTransport{no_path}, std::runtime_error);
    EXPECT_EQ(FakeHidApi::init_calls, 0);
}

// P1-05: selection is based on HID paths, not a VID/PID/SN tuple.
TEST(TransportRegression, SameVidPidAndSerialRetainDistinctInterfaces) {
    FakeHidApi::reset();
    auto devices = TestTransport::enumerate_acceptable_devices(0x1189, 0x8840);
    ASSERT_TRUE(devices);
    ASSERT_EQ(devices->size(), 2);
    EXPECT_THROW(select_hid_device(*devices, 0x1189, 0x8840), std::runtime_error);
    auto selected = select_hid_device(*devices, 0x1189, 0x8840, "hid-b");
    EXPECT_EQ(selected.path, "hid-b");
    EXPECT_EQ(selected.interface_number, 2);
    {
        TestTransport transport(selected);
        EXPECT_EQ(FakeHidApi::opened_path, "hid-b");
    }
    EXPECT_THROW(TestTransport::resolve_device(0x1189, 0x8840, "missing"), std::runtime_error);
    EXPECT_THROW(TestTransport::resolve_device(0x1189, 0x8890, "hid-b"), std::runtime_error);
}

TEST(TransportRegression, MissingPathDoesNotFallBackAndIdFiltersAreRespected) {
    FakeHidApi::reset();
    auto only_pid = TestTransport::enumerate_acceptable_devices(0, 0x8890);
    ASSERT_TRUE(only_pid);
    ASSERT_EQ(only_pid->size(), 1);
    EXPECT_EQ(select_hid_device(*only_pid).path, "hid-c");
    auto unsupported = TestTransport::enumerate_acceptable_devices(0xffff, 0);
    ASSERT_TRUE(unsupported);
    EXPECT_TRUE(unsupported->empty());

    EXPECT_EQ(TestTransport::resolve_device(0, 0, {}, "serial-c").path, "hid-c");
    EXPECT_THROW(TestTransport::resolve_device(0, 0, "hid-c", "different"), std::runtime_error);
    EXPECT_THROW(TestTransport::resolve_device(0, 0, "now-absent"), std::runtime_error);
    EXPECT_TRUE(FakeHidApi::opened_path.empty());
}

TEST(TransportRegression, Utf8ConversionDoesNotRequireProcessLocale) {
    EXPECT_EQ(hid_wide_to_utf8(nullptr), "");
    EXPECT_EQ(hid_wide_to_utf8(L"\u4e2d\U0001f600"), "\xe4\xb8\xad\xf0\x9f\x98\x80");
}

TEST(TransportRegression, TraceDumpUsesAllReportBytes) {
    std::array<uint8_t, 65> report{};
    report.front() = 0x0a;
    report.back() = 0xff;
    const auto dump = TestTransport::format_report(report.data(), report.size());
    EXPECT_EQ(dump.size(), report.size() * 3 - 1);
    EXPECT_EQ(dump.substr(0, 5), "0a 00");
    EXPECT_EQ(dump.substr(dump.size() - 2), "ff");
    EXPECT_TRUE(TestTransport::format_report(report.data(), 0).empty());
}
