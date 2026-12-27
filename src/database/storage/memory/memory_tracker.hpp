#pragma once

#include <limits>

#include "valstore/memory_unit.hpp"

namespace valstore::storage {

class MemoryTracker {
public:
    explicit MemoryTracker(MemoryUnit limit = {}) noexcept;

    bool try_add(MemoryUnit delta) noexcept;
    void remove(MemoryUnit delta) noexcept;
    void clear() noexcept { usage_ = {}; }

    [[nodiscard]] size_t available_bytes() const noexcept {
        return (maximum() - usage_).bytes();
    }

    bool try_resize(size_t previous_bytes, size_t new_bytes) noexcept {
        if (new_bytes > previous_bytes) {
            return try_add(MemoryUnit{new_bytes - previous_bytes});
        }

        usage_ -= MemoryUnit{previous_bytes - new_bytes};
        return true;
    }

    void set_limit(MemoryUnit new_limit) noexcept;

    [[nodiscard]] MemoryUnit usage() const noexcept;
    [[nodiscard]] MemoryUnit limit() const noexcept;
    [[nodiscard]] bool has_limit() const noexcept;

private:
    MemoryUnit usage_;
    MemoryUnit limit_;

    [[nodiscard]] MemoryUnit maximum() const noexcept {
        return has_limit() ? limit_ : MemoryUnit{std::numeric_limits<size_t>::max()};
    }
};

} // namespace valstore::storage
