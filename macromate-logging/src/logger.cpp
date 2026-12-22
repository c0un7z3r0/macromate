#include "logger.hpp"

#include <atomic>
#include <cstdio>
#include <stdexcept>
#include <utility>
#include <quill/Backend.h>
#include <quill/Frontend.h>
#include <quill/sinks/RotatingFileSink.h>

namespace macromate::logging {
namespace {
std::atomic<quill::Logger*> current_logger{nullptr};
std::atomic<bool> trace_enabled{false};
}

quill::Logger* active_logger() noexcept {
    return current_logger.load(std::memory_order_acquire);
}

bool trace_logging_enabled() noexcept {
    return trace_enabled.load(std::memory_order_relaxed);
}

LoggerSession::LoggerSession(std::string file_name, Verbosity verbosity,
                             std::vector<std::shared_ptr<quill::Sink>> extra_sinks) {
    if (active_logger()) {
        throw std::logic_error("A logging session is already active.");
    }
    quill::BackendOptions backend_options;
    backend_options.check_printable_char = {};
    quill::Backend::start(backend_options);
    try {
        quill::RotatingFileSinkConfig cfg;
        cfg.set_open_mode('a');
        cfg.set_rotation_max_file_size(10'485'760);
        cfg.set_max_backup_files(5);
        cfg.set_rotation_time_daily("23:30");
        cfg.set_rotation_naming_scheme(quill::RotatingFileSinkConfig::RotationNamingScheme::DateAndTime);
        extra_sinks.insert(extra_sinks.begin(),
            quill::Frontend::create_or_get_sink<quill::RotatingFileSink>(file_name, cfg));

        quill::PatternFormatterOptions format_options;
        format_options.format_pattern = "%(time) %(short_source_location:<35) %(log_level_short_code) %(message)";
        format_options.timestamp_pattern = "%Y-%m-%d %H:%M:%S.%Qms";

        logger_ = quill::Frontend::create_or_get_logger("macromate", std::move(extra_sinks), format_options);
        logger_->set_log_level(verbosity == Verbosity::Trace ? quill::LogLevel::TraceL3
                             : verbosity == Verbosity::Verbose ? quill::LogLevel::Debug
                             : quill::LogLevel::Info);
        trace_enabled.store(verbosity == Verbosity::Trace, std::memory_order_relaxed);
        current_logger.store(logger_, std::memory_order_release);
    } catch (...) {
        quill::Backend::stop();
        throw;
    }
}

LoggerSession::~LoggerSession() noexcept {
    current_logger.store(nullptr, std::memory_order_release);
    trace_enabled.store(false, std::memory_order_relaxed);
    try {
        if (logger_) {
            logger_->flush_log();
            quill::Frontend::remove_logger_blocking(logger_);
        }
    } catch (...) {
        std::fputs("Failed to flush or remove the MacroMate logger.\n", stderr);
    }
    try {
        quill::Backend::stop();
    } catch (...) {
        std::fputs("Failed to stop the MacroMate logging backend.\n", stderr);
    }
}
} // namespace macromate::logging
