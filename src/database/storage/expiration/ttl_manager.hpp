#pragma once

#include <optional>
#include <string>
#include <utility>

#include "clock.hpp"
#include "detail/deadline_heap.hpp"

namespace valstore::storage {

template <Clock ClockType = SteadyClock>
class TTLManager {
    using Heap = detail::DeadlineHeap<typename ClockType::time_point>;

public:
    using clock = ClockType;
    using time_point = typename ClockType::time_point;
    using duration = typename ClockType::duration;

    class Expiration {
        friend class TTLManager;

    public:
        explicit operator bool() const noexcept { return handle_ != Heap::kInvalid; }
        time_point operator*() const noexcept { return deadline_; }

    private:
        time_point deadline_{};
        typename Heap::Handle handle_ = Heap::kInvalid;
    };

    [[nodiscard]] static time_point now() noexcept {
        return ClockType::now();
    }

    [[nodiscard]] static time_point make_expiry(duration ttl) noexcept {
        const auto start = now();
        if (ttl > duration::zero() && start > time_point::max() - ttl) return time_point::max();
        if (ttl < duration::zero() && start < time_point::min() - ttl) return time_point::min();

        return start + ttl;
    }

    [[nodiscard]] static bool is_expired(time_point at) noexcept {
        return now() >= at;
    }

    [[nodiscard]] static duration remaining(time_point deadline) noexcept {
        const auto start = now();
        if (deadline <= start) return duration::zero();
        if (start < time_point{} && deadline > start + duration::max()) return duration::max();

        return deadline - start;
    }

    void replace(const std::string& key, Expiration& current, std::optional<time_point> next) {
        if (!next) {
            cancel(current);
            return;
        }

        if (!current) {
            current.handle_ = deadlines_.insert(key, *next);
        } else if (*current != *next) {
            deadlines_.reschedule(current.handle_, *next);
        }

        current.deadline_ = *next;
    }

    void cancel(Expiration& current) {
        if (!current) return;

        deadlines_.cancel(current.handle_);
        current = {};
    }

    void clear() noexcept { deadlines_.clear(); }

    [[nodiscard]] std::optional<time_point> next_deadline() const noexcept {
        return deadlines_.earliest();
    }

    [[nodiscard]] std::optional<duration> next_delay() const noexcept {
        return next_deadline().transform(remaining);
    }

    template <typename Erase>
    void expire_due(Erase&& erase) {
        if (deadlines_.earliest()) {
            deadlines_.expire_due(now(), std::forward<Erase>(erase));
        }
    }

private:
    Heap deadlines_;
};

} // namespace valstore::storage
