#pragma once

#include <chrono>
#include <future>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

#include "operation_progress.hpp"

// UI owns the job and calls start/take_ready on the UI thread only.
// The worker owns its input snapshot; only progress crosses the mutex.
template<class Result>
class BackgroundOperation {
public:
    BackgroundOperation() = default;
    BackgroundOperation(const BackgroundOperation&) = delete;
    BackgroundOperation& operator=(const BackgroundOperation&) = delete;

    ~BackgroundOperation() {
        if (worker_.joinable()) worker_.join();
    }

    bool running() const noexcept { return future_.valid(); }

    template<class Work, class Notify>
    bool start(Work work, Notify notify) {
        if (running()) return false;
        {
            std::lock_guard lock(mutex_);
            progress_ = {"Подготовка...", 0, 0};
        }
        std::packaged_task<Result()> task(
            [this, work = std::move(work), notify]() mutable {
                return work(ProgressCallback([this, notify](OperationProgress progress) {
                    {
                        std::lock_guard lock(mutex_);
                        progress_ = std::move(progress);
                    }
                    notify();
                }));
            });
        future_ = task.get_future();
        try {
            worker_ = std::jthread([task = std::move(task), notify = std::move(notify)]() mutable {
                task();
                // packaged_task stores the result or exception before notifying.
                try { notify(); } catch (...) {}
            });
        } catch (...) {
            future_ = {};
            throw;
        }
        return true;
    }

    OperationProgress progress() const {
        std::lock_guard lock(mutex_);
        return progress_;
    }

    std::optional<Result> take_ready() {
        if (!running() || future_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            return std::nullopt;
        }
        if (worker_.joinable()) worker_.join();
        return future_.get();
    }

private:
    mutable std::mutex mutex_;
    OperationProgress progress_;
    std::future<Result> future_;
    std::jthread worker_;
};
