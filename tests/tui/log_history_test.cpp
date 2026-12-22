#include <gtest/gtest.h>
#include <thread>
#include "log_history.hpp"

TEST(LogHistory, BoundedAndVersionedAtCapacity) {
    LogHistory history;
    EXPECT_FALSE(history.snapshot_after(0));
    for (std::size_t i = 0; i < LogHistory::capacity; ++i) {
        history.append(std::to_string(i), quill::LogLevel::Info);
    }
    const auto first = history.snapshot_after(0);
    ASSERT_TRUE(first);
    EXPECT_EQ(first->entries.size(), LogHistory::capacity);
    EXPECT_EQ(first->entries.front().text, "0");
    EXPECT_FALSE(history.snapshot_after(first->revision));
    history.append("new", quill::LogLevel::Warning);
    const auto next = history.snapshot_after(first->revision);
    ASSERT_TRUE(next);
    EXPECT_EQ(next->entries.size(), LogHistory::capacity);
    EXPECT_EQ(next->revision, first->revision + 1);
    EXPECT_EQ(next->entries.front().sequence, first->entries.front().sequence + 1);
    EXPECT_EQ(next->entries.back().text, "new");
    EXPECT_EQ(next->entries.back().level, quill::LogLevel::Warning);
    EXPECT_EQ(first->entries.front().text, "0");
}

TEST(LogHistory, ConcurrentProducersPreserveSequence) {
    LogHistory history;
    auto append = [&] {
        for (int i = 0; i < 400; ++i) history.append("test", quill::LogLevel::Debug);
    };
    std::thread first(append);
    std::thread second(append);
    first.join();
    second.join();
    auto snapshot = history.snapshot_after(0);
    ASSERT_TRUE(snapshot);
    EXPECT_EQ(snapshot->revision, 800u);
    EXPECT_EQ(snapshot->entries.size(), LogHistory::capacity);
    for (std::size_t i = 1; i < snapshot->entries.size(); ++i) {
        EXPECT_EQ(snapshot->entries[i].sequence, snapshot->entries[i - 1].sequence + 1);
    }
}
