#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <utility>

/// Current stage and completed/total unit counts for a HID operation.
struct OperationProgress {
    std::string stage;
    size_t completed{};
    size_t total{}; // zero = indeterminate stage
};

/// Optional callback receiving progress snapshots.
using ProgressCallback = std::function<void(OperationProgress)>;

/// Progress is observational: a failed UI redraw must not stop HID writes.
inline void report_progress(const ProgressCallback& callback, std::string_view stage,
                            size_t completed = 0, size_t total = 0) noexcept {
    if (!callback) return;
    try {
        callback({std::string(stage), completed, total});
    } catch (...) {
        // Progress callbacks cannot change device operation semantics.
    }
}
