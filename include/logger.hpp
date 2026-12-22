#pragma once

#define QUILL_LOW_LATENCY

#include <quill/Backend.h>
#include <quill/Frontend.h>
#include <quill/LogFunctions.h>
#include <quill/LogMacros.h>
#include <quill/sinks/Sink.h>
#include <quill/sinks/ConsoleSink.h>
#include <quill/sinks/RotatingFileSink.h>
#include <quill/core/LogLevel.h>

#ifndef QUILL_LOW_LATENCY
#include "quill/core/SourceLocation.h"
#endif

#include "settings_manager.hpp"
#include "colors.hpp"

/// A log entry and its severity.
struct LogEntry {
    std::string text;
    quill::LogLevel level;
};

/// Thread-safe storage for log entries.
extern std::mutex _cached_log_statements_mutex;
extern std::vector<LogEntry> _cached_log_statements;

/// Quill sink that stores a synchronized, bounded history for the TUI.
class FtxuiLogSink final : public quill::Sink {
public:
    FtxuiLogSink() = default;

    void write_log(quill::MacroMetadata const* /** log metadata **/,
                   uint64_t /** timestamp **/,
                   std::string_view /** thread ID **/,
                   std::string_view /** thread name **/,
                   std::string const& /** process ID **/,
                   std::string_view /** logger name **/,
                   quill::LogLevel log_level,
                   std::string_view /** log level description **/,
                   std::string_view /** short log level code **/,
                   std::vector<std::pair<std::string, std::string>> const* /** named format arguments **/,
                   std::string_view /** log message **/,
                   std::string_view log_statement) override {
        std::lock_guard<std::mutex> lock(_cached_log_statements_mutex);

        _cached_log_statements.push_back({std::string(log_statement), log_level});

        if (_cached_log_statements.size() > 500) {
            _cached_log_statements.erase(_cached_log_statements.begin());
        }
    }

    void flush_sink() noexcept override {}

    void run_periodic_tasks() noexcept override {}
};

#ifndef QUILL_LOW_LATENCY
struct LogMessage {
    const char* format;
    quill::SourceLocation location;

    // Implicit conversion captures the caller's source location.
    // The source location corresponds to the logging call site.
    LogMessage(const char* fmt, quill::SourceLocation loc = quill::SourceLocation::current())
        : format(fmt), location(loc) {}
};
#endif

/// Application-wide Quill logger, configured for either CLI or TUI.
class Logger {
public:
    // Singleton
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    /// Return the shared logger, initialized using the current settings.
    static Logger& instance() {
        static Logger instance(*SettingsManager::instance().get());
        return instance;
    }

#ifdef QUILL_LOW_LATENCY
    /// Access the underlying Quill logger.
    [[nodiscard]] inline quill::Logger* get_logger() const noexcept {
        return _logger;
    }
#else
    template <typename... Args>
    void debug(const LogMessage& fmt, Args&&... args) {
        quill::detail::log(_logger, "", quill::LogLevel::Debug, fmt.format, fmt.location, std::forward<Args>(args)...);
    }

    template <typename... Args>
    void info(const LogMessage& fmt, Args&&... args) {
        quill::detail::log(_logger, "", quill::LogLevel::Info, fmt.format, fmt.location, std::forward<Args>(args)...);
    }

    template <typename... Args>
    void warn(const LogMessage& fmt, Args&&... args) {
        quill::detail::log(_logger, "", quill::LogLevel::Warning, fmt.format, fmt.location, std::forward<Args>(args)...);
    }

    template <typename... Args>
    void error(const LogMessage& fmt, Args&&... args) {
        quill::detail::log(_logger, "", quill::LogLevel::Error, fmt.format, fmt.location, std::forward<Args>(args)...);
    }

    template <typename... Args>
    void fatal(const LogMessage& fmt, Args&&... args) {
        quill::detail::log(_logger, "", quill::LogLevel::Critical, fmt.format, fmt.location, std::forward<Args>(args)...);
    }
#endif

private:
    // Initialize Quill once for the lifetime of the program.
    Logger(const Settings& config) {
        // Start the logging backend.
        quill::BackendOptions backend_options;
        backend_options.check_printable_char = {};
        quill::Backend::start(backend_options);

        quill::PatternFormatterOptions format_options;
        format_options.format_pattern = "%(time) %(short_source_location:<35) %(log_level_short_code) %(message)";
        format_options.timestamp_pattern = "%Y-%m-%d %H:%M:%S.%Qms";

        // Shared sinks for CLI and TUI.
        // Rotating file sink.
        auto rotating_file_sink = quill::Frontend::create_or_get_sink<quill::RotatingFileSink>(
            "rotating_file_sink_"
            "macromate.log", 
            []() {
                quill::RotatingFileSinkConfig cfg;

                cfg.set_open_mode('a'); // 'a': append, 'w': overwrite
                
                // Rotate files at 10 MiB.
                cfg.set_rotation_max_file_size(10'485'760); 
                
                // Keep up to five rotated log files.
                cfg.set_max_backup_files(5);
                
                // Rotate daily at 23:30.
                cfg.set_rotation_time_daily("23:30");
                
                // Name rotated files by date and time.
                cfg.set_rotation_naming_scheme(quill::RotatingFileSinkConfig::RotationNamingScheme::DateAndTime);
                
                return cfg;
            }());

        // Logger sinks.
        std::vector<std::shared_ptr<quill::Sink>> sinks { std::move(rotating_file_sink) };

        if (!config.interactive) {
            // Console sink.
            auto console_sink = quill::Frontend::create_or_get_sink<quill::ConsoleSink>("console_sink", []() {
                quill::ConsoleSinkConfig config;
                // Enable ANSI colors.
                config.set_colour_mode(quill::ConsoleSinkConfig::ColourMode::Always);
                // Use severity-specific colors.
                config.set_colours(get_colors_for_quill());

                return config;
            }());
            sinks.push_back(std::move(console_sink));
        } else {
            // FTXUI log sink.
            auto ftxui_sink = quill::Frontend::create_or_get_sink<FtxuiLogSink>("ftxui_sink");
            sinks.push_back(std::move(ftxui_sink));
        }

        // Register the main logger.
        _logger = quill::Frontend::create_or_get_logger(
            "root",
            std::move(sinks),
            format_options
        );
        
        // Set the minimum log level.
        _logger->set_log_level(quill::LogLevel::Debug);
    }

    // Flush pending log entries before shutdown.
    ~Logger() = default;

    quill::Logger* _logger{nullptr};

    bool initialized = false;
};

#ifdef QUILL_LOW_LATENCY
#define LOG_D(fmt, ...) LOG_DEBUG(Logger::instance().get_logger(), fmt, ##__VA_ARGS__)
#define LOG_I(fmt, ...) LOG_INFO(Logger::instance().get_logger(), fmt, ##__VA_ARGS__)
#define LOG_W(fmt, ...) LOG_WARNING(Logger::instance().get_logger(), fmt, ##__VA_ARGS__)
#define LOG_E(fmt, ...) LOG_ERROR(Logger::instance().get_logger(), fmt, ##__VA_ARGS__)
#define LOG_F(fmt, ...) LOG_CRITICAL(Logger::instance().get_logger(), fmt, ##__VA_ARGS__)
#else
#define LOG_D(fmt, ...) Logger::instance().debug(LogMessage{fmt}, ##__VA_ARGS__)
#define LOG_I(fmt, ...) Logger::instance().info(LogMessage{fmt}, ##__VA_ARGS__)
#define LOG_W(fmt, ...) Logger::instance().warn(LogMessage{fmt}, ##__VA_ARGS__)
#define LOG_E(fmt, ...) Logger::instance().error(LogMessage{fmt}, ##__VA_ARGS__)
#define LOG_F(fmt, ...) Logger::instance().fatal(LogMessage{fmt}, ##__VA_ARGS__)
#endif
