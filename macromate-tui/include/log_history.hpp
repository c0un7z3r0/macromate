#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <quill/core/LogLevel.h>

/// One log entry and its strictly increasing sequence number.
struct LogEntry {
    std::uint64_t sequence;
    std::string text;
    quill::LogLevel level;
};

struct LogSnapshot {
    std::uint64_t revision;
    std::vector<LogEntry> entries;
};

/// Thread-safe bounded log history shared by the backend and the UI.
class LogHistory {
public:
    static constexpr std::size_t capacity = 500;

    void append(std::string_view text, quill::LogLevel level) {
        std::lock_guard lock(mutex_);
        entries_.push_back({revision_ + 1, std::string(text), level});
        ++revision_;
        if (entries_.size() > capacity) entries_.pop_front();
    }

    /// Lightweight update check for the terminal refresh worker.
    [[nodiscard]] std::uint64_t revision() const {
        std::lock_guard lock(mutex_);
        return revision_;
    }

    /// Copy the history only if it has changed since the caller's last snapshot.
    [[nodiscard]] std::optional<LogSnapshot> snapshot_after(std::uint64_t revision) const {
        std::lock_guard lock(mutex_);
        if (revision == revision_) return std::nullopt;
        return LogSnapshot{revision_, {entries_.begin(), entries_.end()}};
    }

private:
    mutable std::mutex mutex_;
    std::deque<LogEntry> entries_;
    std::uint64_t revision_ = 0;
};
