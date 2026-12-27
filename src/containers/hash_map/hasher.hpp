#pragma once

#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <string_view>
#include <type_traits>

namespace valstore::hashmap {

namespace detail {

template <typename T>
[[nodiscard]] constexpr T UnalignedLoad(const void* bytes) noexcept {
    T value;
    std::memcpy(&value, bytes, sizeof(T));
    if constexpr (std::endian::native == std::endian::big) return std::byteswap(value);
    return value;
}

[[nodiscard]] constexpr size_t HashInt(uint64_t x) noexcept {
    x ^= x >> 33U;
    x *= 0xff51afd7ed558ccdULL;
    x ^= x >> 33U;
    return static_cast<size_t>(x);
}

[[nodiscard]] constexpr uint64_t PortableWyMix(uint64_t left, uint64_t right) noexcept {
    const uint64_t left_low = static_cast<uint32_t>(left);
    const uint64_t left_high = left >> 32;
    const uint64_t right_low = static_cast<uint32_t>(right);
    const uint64_t right_high = right >> 32;

    const uint64_t low_product = left_low * right_low;
    const uint64_t cross = left_high * right_low + (low_product >> 32);
    const uint64_t middle = left_low * right_high + static_cast<uint32_t>(cross);
    const uint64_t high = left_high * right_high + (cross >> 32) + (middle >> 32);

    return (left * right) ^ high;
}

[[nodiscard]] constexpr uint64_t WyMix(uint64_t left, uint64_t right) noexcept {
#ifdef __SIZEOF_INT128__
    const auto product = static_cast<__uint128_t>(left) * right;
    return static_cast<uint64_t>(product) ^ static_cast<uint64_t>(product >> 64);
#else
    return PortableWyMix(left, right);
#endif
}

[[nodiscard]] constexpr size_t HashBytes(const void* input, size_t length) noexcept {
    static constexpr uint64_t p0 = 0xa0761d6478bd642fULL;
    static constexpr uint64_t p1 = 0xe7037ed1a0b428dbULL;
    static constexpr uint64_t p2 = 0x8ebc6af09c88c6e3ULL;

    const auto* bytes = static_cast<const uint8_t*>(input);
    uint64_t seed = p0 ^ (static_cast<uint64_t>(length) * p1);

    uint64_t a, b;
    if (length <= 3) {
        if (length == 0) {
            a = b = 0;
        } else {
            a = (static_cast<uint64_t>(bytes[0]) << 16U)
                | (static_cast<uint64_t>(bytes[length >> 1]) << 8U)
                | static_cast<uint64_t>(bytes[length - 1]);
            b = 0;
        }
    } else if (length <= 8) {
        a = (static_cast<uint64_t>(UnalignedLoad<uint32_t>(bytes)) << 32U)
            | static_cast<uint64_t>(UnalignedLoad<uint32_t>(bytes + ((length >> 3) << 2)));
        b = (static_cast<uint64_t>(UnalignedLoad<uint32_t>(bytes + length - 4)) << 32U)
            | static_cast<uint64_t>(UnalignedLoad<uint32_t>(bytes + length - 4 - ((length >> 3) << 2)));
    } else if (length <= 16) {
        a = UnalignedLoad<uint64_t>(bytes);
        b = UnalignedLoad<uint64_t>(bytes + length - 8);
    } else {
        const auto* end = bytes + length;
        while (bytes <= end - 16) {
            seed = WyMix(UnalignedLoad<uint64_t>(bytes) ^ p1, UnalignedLoad<uint64_t>(bytes + 8) ^ seed);
            bytes += 16;
        }

        a = UnalignedLoad<uint64_t>(end - 16);
        b = UnalignedLoad<uint64_t>(end - 8);
    }

    return WyMix(a ^ p1, b ^ seed);
}

} // namespace detail

template <typename T, typename = void>
struct Hash {
    size_t operator()(const T& key) const noexcept(noexcept(std::hash<T>{}(key))) {
        return detail::HashInt(static_cast<uint64_t>(std::hash<T>{}(key)));
    }
};

template <std::integral T>
struct Hash<T> {
    constexpr size_t operator()(T key) const noexcept {
        return detail::HashInt(static_cast<uint64_t>(key));
    }
};

template <typename T>
    requires std::is_enum_v<T>
struct Hash<T> {
    constexpr size_t operator()(T key) const noexcept {
        return detail::HashInt(static_cast<uint64_t>(
            static_cast<std::underlying_type_t<T>>(key))
        );
    }
};

template <>
struct Hash<std::string> {
    constexpr size_t operator()(std::string_view text) const noexcept {
        return detail::HashBytes(text.data(), text.size());
    }
};

template <>
struct Hash<std::string_view> {
    constexpr size_t operator()(std::string_view text) const noexcept {
        return detail::HashBytes(text.data(), text.size());
    }
};

} // namespace valstore::hashmap
