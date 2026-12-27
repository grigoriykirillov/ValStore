#pragma once

#include <chrono>
#include <concepts>

namespace valstore::storage {

template <typename T>
concept Clock = requires {
    typename T::time_point;
    typename T::duration;
    requires std::same_as<typename T::time_point::duration, typename T::duration>;
    { T::now() } noexcept -> std::same_as<typename T::time_point>;
};

using SteadyClock = std::chrono::steady_clock;

} // namespace valstore::storage
