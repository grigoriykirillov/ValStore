#include <gtest/gtest.h>

#include <algorithm>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "unit/support/fake_clock.hpp"
#include "database/storage/expiration/ttl_manager.hpp"

namespace {

using valstore::storage::TTLManager;
using FakeClock = valstore::storage::detail::FakeClock;
using ms = std::chrono::milliseconds;
using TestTTL = TTLManager<FakeClock>;

class TTLManagerTest : public testing::Test {
protected:
    void SetUp() override { FakeClock::reset(); }
};

TEST_F(TTLManagerTest, DeadlineIsInclusiveAndRelativeToCurrentTime) {
    FakeClock::advance(ms{500});
    const auto deadline = TestTTL::make_expiry(ms{100});
    EXPECT_EQ(deadline, FakeClock::now() + ms{100});
    EXPECT_TRUE(TestTTL::is_expired(TestTTL::make_expiry(ms{0})));

    FakeClock::advance(ms{99});
    EXPECT_FALSE(TestTTL::is_expired(deadline));
    FakeClock::advance(ms{1});
    EXPECT_TRUE(TestTTL::is_expired(deadline));
}

TEST_F(TTLManagerTest, SaturatesAtClockLimits) {
    FakeClock::set(FakeClock::time_point::max() - ms{1});
    EXPECT_EQ(TestTTL::make_expiry(ms{2}), FakeClock::time_point::max());

    FakeClock::set(FakeClock::time_point::min() + ms{1});
    EXPECT_EQ(TestTTL::make_expiry(ms{-2}), FakeClock::time_point::min());
    EXPECT_EQ(TestTTL::remaining(FakeClock::time_point::max()), ms::max());
    EXPECT_EQ(TestTTL::remaining(FakeClock::time_point::min()), ms::zero());
}

TEST_F(TTLManagerTest, MatchesReferenceAfterReschedulingAndBulkExpiration) {
    TestTTL manager;
    std::map<std::string, TestTTL::Expiration> handles;
    std::map<std::string, FakeClock::time_point> reference;
    std::mt19937 random{2026};

    for (int round = 0; round < 100; ++round) {
        for (int operation = 0; operation < 200; ++operation) {
            const auto key = std::to_string(random() % 512);
            if (random() % 4 == 0) {
                manager.cancel(handles[key]);
                handles.erase(key);
                reference.erase(key);
            } else {
                const auto deadline = FakeClock::now() + ms{random() % 50};
                manager.replace(key, handles[key], deadline);
                reference[key] = deadline;
            }
        }

        FakeClock::advance(ms{round % 3 == 0 ? 20 : 1});
        std::vector<std::string> expected;
        std::optional<ms> next_delay;
        for (const auto& [key, deadline] : reference) {
            if (deadline <= FakeClock::now()) {
                expected.push_back(key);
            } else {
                const auto delay = deadline - FakeClock::now();
                next_delay = std::min(next_delay.value_or(delay), delay);
            }
        }
        for (const auto& key : expected) {
            reference.erase(key);
        }

        std::vector<std::string> actual;
        manager.expire_due([&](const std::string& key) {
            actual.push_back(key);
            handles.erase(key);
        });
        std::ranges::sort(actual);

        ASSERT_EQ(actual, expected) << round;
        ASSERT_EQ(manager.next_delay(), next_delay) << round;
        ASSERT_EQ(handles.size(), reference.size());
    }
}

} // namespace
