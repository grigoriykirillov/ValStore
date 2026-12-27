#include <limits>
#include <gtest/gtest.h>
#include "database/storage/memory/memory_tracker.hpp"

namespace {

using valstore::storage::MemoryTracker;
using valstore::storage::MemoryUnit;
using valstore::storage::operator""_b;
using valstore::storage::operator""_gb;
using valstore::storage::operator""_kb;

TEST(MemoryTracker, DefaultAllowsUnboundedGrowth) {
    MemoryTracker tracker;
    EXPECT_FALSE(tracker.has_limit());
    EXPECT_EQ(tracker.limit(), 0_b);
    EXPECT_TRUE(tracker.try_add(1_gb));
    EXPECT_TRUE(tracker.try_add(1_gb));
    EXPECT_EQ(tracker.usage(), 2_gb);
}

TEST(MemoryTracker, FailedAllocationKeepsUsageAndReleasedSpaceIsReusable) {
    MemoryTracker tracker{1_kb};
    EXPECT_TRUE(tracker.has_limit());
    ASSERT_TRUE(tracker.try_add(1_kb));
    EXPECT_FALSE(tracker.try_add(1_b));
    EXPECT_EQ(tracker.usage(), 1_kb);

    tracker.remove(512_b);
    EXPECT_EQ(tracker.usage(), 512_b);
    EXPECT_TRUE(tracker.try_add(512_b));
    tracker.remove(2_kb);
    EXPECT_EQ(tracker.usage(), 0_b);
}

TEST(MemoryTracker, OverflowDoesNotWrapUsage) {
    MemoryTracker tracker;
    const MemoryUnit maximum{std::numeric_limits<size_t>::max()};

    ASSERT_TRUE(tracker.try_add(maximum));
    EXPECT_FALSE(tracker.try_add(1_b));
    EXPECT_EQ(tracker.usage(), maximum);
}

} // namespace
