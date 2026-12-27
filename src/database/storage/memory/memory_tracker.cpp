#include "memory_tracker.hpp"

namespace valstore::storage {

MemoryTracker::MemoryTracker(MemoryUnit limit) noexcept : limit_(limit) {}

bool MemoryTracker::try_add(MemoryUnit delta) noexcept {
    if (delta.bytes() > available_bytes()) {
        return false;
    }

    usage_ += delta;
    return true;
}

void MemoryTracker::remove(MemoryUnit delta) noexcept {
    usage_ -= delta;
}

void MemoryTracker::set_limit(MemoryUnit new_limit) noexcept { limit_ = new_limit; }

MemoryUnit MemoryTracker::usage() const noexcept { return usage_; }
MemoryUnit MemoryTracker::limit() const noexcept { return limit_; }
bool MemoryTracker::has_limit() const noexcept { return limit_.bytes() != 0; }

} // namespace valstore::storage
