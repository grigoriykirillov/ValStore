#pragma once

#include <charconv>
#include <expected>
#include <string_view>

#ifdef __APPLE__
#include <Availability.h>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <new>
#include <string>
#include <type_traits>
#include <xlocale.h>
#endif

#include "protocol/request/parser/parse_error.hpp"

namespace valstore::parser::detail {

template <typename T>
std::expected<T, ParseError> ParseNumber(std::string_view text) {
    T result;
    const auto end = text.data() + text.size();
    const auto [position, error] = std::from_chars(text.data(), end, result);

    if (error == std::errc::result_out_of_range) {
        return std::unexpected{ParseError::OutOfRange};
    }
    if (error != std::errc{} || position != end) {
        return std::unexpected{ParseError::WrongType};
    }

    return result;
}

#if defined(__ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__) && \
    (!defined(__MAC_26_0) || __ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__ < __MAC_26_0)
template <>
inline std::expected<double, ParseError> ParseNumber<double>(std::string_view text) {
    using Locale = std::unique_ptr<std::remove_pointer_t<locale_t>, decltype(&freelocale)>;
    static const Locale locale{newlocale(LC_NUMERIC_MASK, "C", nullptr), freelocale};
    if (!locale) throw std::bad_alloc{};

    const std::string input{text};
    char* end = nullptr;
    errno = 0;
    const double result = strtod_l(input.c_str(), &end, locale.get());

    if (end == input.c_str() || end != input.c_str() + input.size()) {
        return std::unexpected{ParseError::WrongType};
    }
    if (!std::isfinite(result) || (errno == ERANGE && result == 0.0)) {
        return std::unexpected{ParseError::OutOfRange};
    }

    return result;
}
#endif

} // namespace valstore::parser::detail
