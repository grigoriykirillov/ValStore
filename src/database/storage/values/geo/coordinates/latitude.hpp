#pragma once

#include <compare>

namespace valstore::storage::types::geo {

class Longitude;

class Latitude final {
public:
    static constexpr double kMin = -85.05112878;
    static constexpr double kMax = 85.05112878;

    constexpr Latitude() noexcept = default;
    constexpr explicit Latitude(double value) : value_(value) {}

    constexpr double value() const noexcept {
        return value_;
    }

    constexpr bool is_valid() const noexcept {
        return value_ >= kMin && value_ <= kMax;
    }

    constexpr explicit operator Longitude() const noexcept;

    constexpr Latitude operator-() const noexcept {
        return Latitude{-value_};
    }

    constexpr Latitude operator+(Latitude rhs) const noexcept {
        return Latitude{value_ + rhs.value_};
    }

    constexpr Latitude operator-(Latitude rhs) const noexcept {
        return Latitude{value_ - rhs.value_};
    }

    constexpr Latitude operator*(double scalar) const noexcept {
        return Latitude{value_ * scalar};
    }

    constexpr Latitude operator/(double scalar) const noexcept {
        return Latitude{value_ / scalar};
    }

    constexpr Latitude& operator+=(Latitude rhs) noexcept {
        value_ += rhs.value_;
        return *this;
    }

    constexpr Latitude& operator-=(Latitude rhs) noexcept {
        value_ -= rhs.value_;
        return *this;
    }

    constexpr Latitude& operator*=(double scalar) noexcept {
        value_ *= scalar;
        return *this;
    }

    constexpr Latitude& operator/=(double scalar) noexcept {
        value_ /= scalar;
        return *this;
    }

    constexpr bool operator==(const Latitude&) const noexcept = default;
    constexpr auto operator<=>(const Latitude&) const noexcept = default;

private:
    double value_ = 47.2405;
};

constexpr Latitude operator*(double scalar, Latitude latitude) noexcept {
    return latitude * scalar;
}

constexpr Latitude operator""_lat(long double value) {
    return Latitude{static_cast<double>(value)};
}

} // namespace valstore::storage::types::geo
