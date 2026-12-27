#pragma once

#include <optional>
#include <string_view>

namespace valstore::commands::detail {

class DistanceUnit {
public:
    static constexpr std::optional<DistanceUnit> parse(std::string_view name) noexcept {
        if (name == "M") return DistanceUnit{1.0, 1.0};
        if (name == "KM") return DistanceUnit{1000.0, 1.0};
        if (name == "MI") return DistanceUnit{1609.344, 1.0};
        if (name == "FT") return DistanceUnit{1.0, 3.28084};

        return std::nullopt;
    }

    constexpr double to_meters(double distance) const noexcept {
        return distance * meters_ / units_;
    }

    constexpr double from_meters(double distance) const noexcept {
        return distance * (units_ / meters_);
    }

private:
    double meters_;
    double units_;

    constexpr DistanceUnit(double meters, double units) : meters_(meters), units_(units) {}
};

} // namespace valstore::commands::detail
