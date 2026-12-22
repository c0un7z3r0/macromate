#pragma once

#include <memory>
#include <string>
#include <vector>

#include <quill/Logger.h>
#include <quill/LogMacros.h>
#include <quill/sinks/Sink.h>

#include "log_options.hpp"

namespace macromate::logging {

/// Own the application logger and backend. Create on the main thread and
/// destroy only after all application workers have stopped.
class LoggerSession {
public:
    LoggerSession(std::string file_name, Verbosity verbosity,
                  std::vector<std::shared_ptr<quill::Sink>> extra_sinks = {});
    ~LoggerSession() noexcept;
    LoggerSession(const LoggerSession&) = delete;
    LoggerSession& operator=(const LoggerSession&) = delete;

private:
    quill::Logger* logger_ = nullptr;
};

/// Return the configured logger, or nullptr when no session is active.
[[nodiscard]] quill::Logger* active_logger() noexcept;

/// Avoid constructing costly packet dumps when trace logging is disabled.
[[nodiscard]] bool trace_logging_enabled() noexcept;

} // namespace macromate::logging

// Permit library use without installing any application logging sinks.
#define MM_LOG_IMPL(macro, ...) do { \
    if (auto* mm_logger = ::macromate::logging::active_logger()) { \
        macro(mm_logger, __VA_ARGS__); \
    } \
} while (false)

#define LOG_T(...) MM_LOG_IMPL(LOG_TRACE_L3, __VA_ARGS__)
#define LOG_D(...) MM_LOG_IMPL(LOG_DEBUG, __VA_ARGS__)
#define LOG_I(...) MM_LOG_IMPL(LOG_INFO, __VA_ARGS__)
#define LOG_N(...) MM_LOG_IMPL(LOG_NOTICE, __VA_ARGS__)
#define LOG_W(...) MM_LOG_IMPL(LOG_WARNING, __VA_ARGS__)
#define LOG_E(...) MM_LOG_IMPL(LOG_ERROR, __VA_ARGS__)
#define LOG_F(...) MM_LOG_IMPL(LOG_CRITICAL, __VA_ARGS__)
