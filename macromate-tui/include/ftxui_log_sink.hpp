#pragma once

#include <memory>
#include <utility>
#include <quill/sinks/Sink.h>
#include "log_history.hpp"

/// Quill backend sink. It never directly accesses UI components.
class FtxuiLogSink final : public quill::Sink {
public:
    explicit FtxuiLogSink(std::shared_ptr<LogHistory> history)
        : history_(std::move(history)) {}

    void write_log(quill::MacroMetadata const*,
                   uint64_t,
                   std::string_view,
                   std::string_view,
                   std::string const&,
                   std::string_view,
                   quill::LogLevel log_level,
                   std::string_view,
                   std::string_view,
                   std::vector<std::pair<std::string, std::string>> const*,
                   std::string_view,
                   std::string_view log_statement) override {
        history_->append(log_statement, log_level);
    }

    void flush_sink() noexcept override {}
    void run_periodic_tasks() noexcept override {}

private:
    std::shared_ptr<LogHistory> history_;
};
