#pragma once

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string_view>
#include <compare>

namespace valstore::storage {

class MemoryUnit {
public:
    constexpr MemoryUnit() noexcept = default;
    explicit constexpr MemoryUnit(size_t bytes) noexcept : bytes_(bytes) {}

    [[nodiscard]] constexpr size_t bytes() const noexcept { return bytes_; }
    [[nodiscard]] explicit constexpr operator size_t() const noexcept { return bytes_; }

    constexpr MemoryUnit operator+(MemoryUnit other) const noexcept {
        return MemoryUnit{bytes_ + other.bytes_};
    }

    constexpr MemoryUnit& operator+=(MemoryUnit other) noexcept {
        bytes_ += other.bytes_;
        return *this;
    }

    constexpr MemoryUnit operator-(MemoryUnit other) const noexcept {
        return MemoryUnit{bytes_ >= other.bytes_ ? bytes_ - other.bytes_ : 0};
    }

    constexpr MemoryUnit& operator-=(MemoryUnit other) noexcept {
        bytes_ = (bytes_ >= other.bytes_) ? bytes_ - other.bytes_ : 0;
        return *this;
    }

    constexpr auto operator<=>(const MemoryUnit&) const noexcept = default;
    constexpr bool operator==(const MemoryUnit&) const noexcept = default;

private:
    size_t bytes_ = 0;
};

inline std::optional<MemoryUnit> ParseMemoryUnit(std::string_view text) {
    size_t amount = 0;
    auto [position, error] = std::from_chars(text.data(), text.data() + text.size(), amount);
    if (error != std::errc{}) {
        return std::nullopt;
    }

    std::string_view suffix{position, text.data() + text.size()};
    size_t factor = 1;
    if (suffix.size() == 2) {
        switch (suffix.front()) {
            case 'k': case 'K': factor = 1024; break;
            case 'm': case 'M': factor = 1024 * 1024; break;
            case 'g': case 'G': factor = 1024 * 1024 * 1024; break;
            default: return std::nullopt;
        }
        suffix.remove_prefix(1);
    }
    if (!suffix.empty() && suffix != "b" && suffix != "B") {
        return std::nullopt;
    }

    if (amount > std::numeric_limits<int64_t>::max() / factor ||
        amount > std::numeric_limits<size_t>::max() / factor) {
        return std::nullopt;
    }

    return MemoryUnit{amount * factor};
}

constexpr MemoryUnit operator""_b(unsigned long long amount) noexcept {
    return MemoryUnit{static_cast<size_t>(amount)};
}

constexpr MemoryUnit operator""_kb(unsigned long long amount) noexcept {
    return MemoryUnit{static_cast<size_t>(amount * 1024ULL)};
}

constexpr MemoryUnit operator""_mb(unsigned long long amount) noexcept {
    return MemoryUnit{static_cast<size_t>(amount * 1024ULL * 1024ULL)};
}

constexpr MemoryUnit operator""_gb(unsigned long long amount) noexcept {
    return MemoryUnit{static_cast<size_t>(amount * 1024ULL * 1024ULL * 1024ULL)};
}

} // namespace valstore::storage
