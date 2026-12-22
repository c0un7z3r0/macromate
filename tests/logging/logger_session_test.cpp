#include <gtest/gtest.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <thread>
#include "logger.hpp"

using namespace macromate::logging;

namespace {
struct TempLogDirectory {
    std::filesystem::path path;
    TempLogDirectory() {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path = std::filesystem::temp_directory_path() / ("macromate-logging-test-" + std::to_string(stamp));
        if (!std::filesystem::create_directory(path)) throw std::runtime_error("Cannot create test directory");
    }
    ~TempLogDirectory() {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
};
}

TEST(LoggerSession, LevelsAndShutdownFlush) {
    TempLogDirectory temp;
    EXPECT_EQ(active_logger(), nullptr);
    EXPECT_FALSE(trace_logging_enabled());
    LOG_I("No active logging session");

    for (auto level : {Verbosity::Normal, Verbosity::Verbose, Verbosity::Trace}) {
        const auto file = temp.path / (std::to_string(static_cast<int>(level)) + ".log");
        {
            LoggerSession session(file.string(), level);
            EXPECT_NE(active_logger(), nullptr);
            EXPECT_EQ(trace_logging_enabled(), level == Verbosity::Trace);
            EXPECT_THROW(LoggerSession nested(file.string(), level), std::logic_error);
            LOG_T("trace-message");
            LOG_D("debug-message");
            LOG_I("info-message");
            LOG_N("notice-message");
            LOG_W("warning-message");
            LOG_E("error-message");
            LOG_F("critical-message");
            std::thread worker([] { LOG_I("worker-final-message"); });
            worker.join();
        }
        EXPECT_EQ(active_logger(), nullptr);
        EXPECT_FALSE(trace_logging_enabled());
        std::ifstream in(file);
        ASSERT_TRUE(in.is_open());
        const std::string contents{std::istreambuf_iterator<char>(in), {}};
        EXPECT_EQ(contents.find("trace-message") != std::string::npos, level == Verbosity::Trace);
        EXPECT_EQ(contents.find("debug-message") != std::string::npos, level != Verbosity::Normal);
        for (auto message : {"info-message", "notice-message", "warning-message", "error-message",
                             "critical-message", "worker-final-message"}) {
            EXPECT_NE(contents.find(message), std::string::npos);
        }
    }
}
