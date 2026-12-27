#pragma once

#include <algorithm>
#include <bit>
#include <cstddef>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace valstore::storage::detail {

template <typename TimePoint>
class DeadlineHeap {
public:
    using Handle = size_t;
    static constexpr Handle kInvalid = std::numeric_limits<Handle>::max();

    [[nodiscard]] std::optional<TimePoint> earliest() const noexcept {
        if (heap_.empty()) return std::nullopt;
        return heap_.front().deadline;
    }

    [[nodiscard]] Handle insert(const std::string& key, TimePoint deadline) {
        const auto slot = acquire(key);
        try {
            heap_.push_back({deadline, slot});
        } catch (...) {
            release(slot);
            throw;
        }

        sift_up(heap_.size() - 1);
        return slot;
    }

    void reschedule(Handle slot, TimePoint deadline) {
        const size_t position = slots_[slot].position;
        heap_[position].deadline = deadline;
        restore(position);
    }

    void cancel(Handle slot) {
        remove(slots_[slot].position);
    }

    template <typename Erase>
    void expire_due(TimePoint cutoff, Erase&& erase) {
        if (heap_.empty() || heap_.front().deadline > cutoff) return;

        size_t individual_removals = heap_.size() / std::bit_width(heap_.size());
        while (!heap_.empty() && heap_.front().deadline <= cutoff) {
            if (individual_removals == 0) {
                compact(cutoff, erase);
                return;
            }

            erase(slots_[heap_.front().slot].key);
            remove(0);
            --individual_removals;
        }
    }

    void clear() noexcept {
        slots_.clear();
        heap_.clear();
        first_free_ = kInvalid;
    }

private:
    struct Slot {
        std::string key;
        size_t position;
    };

    struct Entry {
        TimePoint deadline;
        Handle slot;
    };

    static constexpr size_t kArity = 4;

    std::vector<Slot> slots_;
    std::vector<Entry> heap_;
    Handle first_free_ = kInvalid;

    Handle acquire(const std::string& key) {
        if (slots_.empty()) first_free_ = kInvalid;
        if (first_free_ == kInvalid) {
            slots_.push_back({key, heap_.size()});
            return slots_.size() - 1;
        }

        const auto slot = first_free_;
        slots_[slot].key = key;
        first_free_ = slots_[slot].position;
        return slot;
    }

    void release(Handle slot) noexcept {
        slots_[slot] = {std::string{}, first_free_};
        first_free_ = slot;
    }

    void remove(size_t position) {
        release(heap_[position].slot);
        heap_[position] = heap_.back();
        heap_.pop_back();

        if (position < heap_.size()) {
            restore(position);
        }
    }

    template <typename Erase>
    void compact(TimePoint cutoff, Erase& erase) {
        size_t remaining = 0;
        for (const auto entry : heap_) {
            if (entry.deadline <= cutoff) {
                erase(slots_[entry.slot].key);
                release(entry.slot);
            } else {
                place(remaining++, entry);
            }
        }

        heap_.resize(remaining);
        for (size_t parent = (remaining + kArity - 2) / kArity; parent > 0; --parent) {
            sift_down(parent - 1);
        }
    }

    void place(size_t position, Entry entry) {
        heap_[position] = entry;
        slots_[entry.slot].position = position;
    }

    void restore(size_t position) {
        if (position && heap_[position].deadline < heap_[(position - 1) / kArity].deadline) {
            sift_up(position);
        } else {
            sift_down(position);
        }
    }

    void sift_up(size_t position) {
        const auto entry = heap_[position];
        while (position) {
            const size_t parent = (position - 1) / kArity;
            if (heap_[parent].deadline <= entry.deadline) break;

            place(position, heap_[parent]);
            position = parent;
        }

        place(position, entry);
    }

    void sift_down(size_t position) {
        const auto entry = heap_[position];
        while (position * kArity + 1 < heap_.size()) {
            size_t child = position * kArity + 1;
            const size_t end = std::min(heap_.size(), child + kArity);
            for (size_t sibling = child + 1; sibling < end; ++sibling) {
                if (heap_[sibling].deadline < heap_[child].deadline) child = sibling;
            }
            if (entry.deadline <= heap_[child].deadline) break;

            place(position, heap_[child]);
            position = child;
        }

        place(position, entry);
    }
};

} // namespace valstore::storage::detail
