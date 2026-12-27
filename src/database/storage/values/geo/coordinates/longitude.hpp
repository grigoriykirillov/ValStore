#pragma once

#include <compare>

namespace valstore::storage::types::geo {

class Latitude;

class Longitude final {
public:
    static constexpr double kMin = -180.0;
    static constexpr double kMax = 180.0;

    constexpr Longitude() noexcept = default;
    constexpr explicit Longitude(double value) : value_(value) {}

    constexpr double value() const noexcept {
        return value_;
    }

    constexpr bool is_valid() const noexcept {
        return value_ >= kMin && value_ <= kMax;
    }

    constexpr explicit operator Latitude() const noexcept;

    constexpr Longitude operator-() const noexcept {
        return Longitude{-value_};
    }

    constexpr Longitude operator+(Longitude rhs) const noexcept {
        return Longitude{value_ + rhs.value_};
    }

    constexpr Longitude operator-(Longitude rhs) const noexcept {
        return Longitude{value_ - rhs.value_};
    }

    constexpr Longitude operator*(double scalar) const noexcept {
        return Longitude{value_ * scalar};
    }

    constexpr Longitude operator/(double scalar) const noexcept {
        return Longitude{value_ / scalar};
    }

    constexpr Longitude& operator+=(Longitude rhs) noexcept {
        value_ += rhs.value_;
        return *this;
    }

    constexpr Longitude& operator-=(Longitude rhs) noexcept {
        value_ -= rhs.value_;
        return *this;
    }

    constexpr Longitude& operator*=(double scalar) noexcept {
        value_ *= scalar;
        return *this;
    }

    constexpr Longitude& operator/=(double scalar) noexcept {
        value_ /= scalar;
        return *this;
    }

    constexpr bool operator==(const Longitude&) const noexcept = default;
    constexpr auto operator<=>(const Longitude&) const noexcept = default;

private:
    double value_ = 39.7105;
};

constexpr Longitude operator*(double scalar, Longitude longitude) noexcept {
    return longitude * scalar;
}

constexpr Longitude operator""_lon(long double value) {
    return Longitude{static_cast<double>(value)};
}

} // namespace valstore::storage::types::geo
