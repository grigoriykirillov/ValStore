#pragma once

#include <chrono>

namespace valstore::storage::detail {

struct FakeClock {
    using duration = std::chrono::milliseconds;
    using time_point = std::chrono::time_point<FakeClock, duration>;

    static time_point now() noexcept { return current_; }
    static void Set(time_point tp) noexcept { current_ = tp; }
    static void Advance(duration d) noexcept { current_ += d; }
    static void Reset() noexcept { current_ = {}; }

private:
    inline static time_point current_{};
};

} // namespace valstore::storage::detail
