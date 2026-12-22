#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "log_history.hpp"
#include "log_options.hpp"

namespace macromate::tui {

enum class LogFilter { Trace, Debug, Info, Warning };

/// Offer exactly one more detailed filter, and only when its messages
/// can have been captured by the current logging session.
constexpr std::optional<LogFilter> detailed_log_filter(logging::Verbosity verbosity) noexcept {
    switch (verbosity) {
        case logging::Verbosity::Trace: return LogFilter::Trace;
        case logging::Verbosity::Verbose: return LogFilter::Debug;
        default: return std::nullopt;
    }
}

constexpr std::string_view log_filter_label(LogFilter filter) noexcept {
    switch (filter) {
        case LogFilter::Trace: return "Trace+";
        case LogFilter::Debug: return "Debug+";
        case LogFilter::Info: return "Info+";
        case LogFilter::Warning: return "Warning+";
    }
    return {};
}

constexpr bool matches_log(LogFilter filter, quill::LogLevel level) noexcept {
    switch (filter) {
        case LogFilter::Trace: return level >= quill::LogLevel::TraceL3;
        case LogFilter::Debug: return level >= quill::LogLevel::Debug;
        case LogFilter::Info: return level >= quill::LogLevel::Info;
        case LogFilter::Warning: return level >= quill::LogLevel::Warning;
    }
    return false;
}

/// UI-only cursor, filter and snapshot cache. Sequence numbers preserve the
/// selected entry while a full history evicts its oldest entries.
class LogViewState {
public:
    [[nodiscard]] LogFilter filter() const noexcept { return filter_; }
    [[nodiscard]] bool following() const noexcept { return follow_; }
    [[nodiscard]] int cursor() const noexcept { return cursor_; }
    [[nodiscard]] const std::vector<LogEntry>& entries() const noexcept { return entries_; }

    bool set_filter(LogFilter filter) {
        if (filter_ == filter) return false;
        filter_ = filter;
        filter_changed_ = true;
        follow_ = true;
        return true;
    }

    void refresh(const LogHistory& history) {
        auto snapshot = history.snapshot_after(cached_.revision);
        if (!snapshot && !filter_changed_) return;
        std::optional<std::uint64_t> anchor;
        if (!follow_ && cursor_ >= 0 && static_cast<std::size_t>(cursor_) < entries_.size()) {
            anchor = entries_[cursor_].sequence;
        }
        if (snapshot) cached_ = std::move(*snapshot);
        filter_changed_ = false;
        entries_.clear();
        for (const auto& entry : cached_.entries) {
            if (matches_log(filter_, entry.level)) entries_.push_back(entry);
        }
        if (follow_) {
            cursor_ = last();
        } else if (anchor) {
            const auto it = std::lower_bound(entries_.begin(), entries_.end(), *anchor,
                [](const LogEntry& entry, std::uint64_t sequence) { return entry.sequence < sequence; });
            cursor_ = it == entries_.end() ? last() : static_cast<int>(it - entries_.begin());
        } else {
            cursor_ = entries_.empty() ? -1 : 0;
        }
    }

    void move(int delta) noexcept {
        if (entries_.empty()) return;
        cursor_ = std::clamp(cursor_ + delta, 0, last());
        if (delta < 0) follow_ = false;
        else if (delta > 0) follow_ = cursor_ == last();
    }

    void home() noexcept {
        follow_ = false;
        cursor_ = entries_.empty() ? -1 : 0;
    }

    void end() noexcept {
        follow_ = true;
        cursor_ = last();
    }

    void toggle_follow() noexcept {
        if (follow_) follow_ = false;
        else end();
    }

private:
    [[nodiscard]] int last() const noexcept { return static_cast<int>(entries_.size()) - 1; }

    LogFilter filter_ = LogFilter::Info;
    bool filter_changed_ = false;
    bool follow_ = true;
    int cursor_ = -1;
    LogSnapshot cached_{0, {}};
    std::vector<LogEntry> entries_;
};

} // namespace macromate::tui
