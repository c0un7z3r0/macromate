#include <gtest/gtest.h>
#include <future>
#include <thread>
#include "background_operation.hpp"

TEST(BackgroundOperation, ReportsProgressAndRejectsConcurrentJob) {
    BackgroundOperation<int> job;
    std::promise<void> release;
    auto gate = release.get_future().share();
    std::promise<void> started;
    auto began = started.get_future();
    auto notify = [] {};
    const auto accepted = job.start([&](const ProgressCallback& report) {
        report_progress(report, "test", 2, 5);
        started.set_value();
        gate.wait();
        return 42;
    }, notify);
    began.wait();
    const auto progress = job.progress();
    const auto duplicate = job.start([](const ProgressCallback&) { return 0; }, notify);
    const auto premature = job.take_ready();
    release.set_value();
    EXPECT_TRUE(accepted);
    EXPECT_TRUE(job.running());
    EXPECT_FALSE(duplicate);
    EXPECT_FALSE(premature);
    EXPECT_EQ(progress.completed, 2);
    EXPECT_EQ(progress.total, 5);
    std::optional<int> result;
    for (int i = 0; i < 1000 && !result; ++i) {
        result = job.take_ready();
        if (!result) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(*result, 42);
    EXPECT_FALSE(job.running());
}

