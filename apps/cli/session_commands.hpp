#pragma once

#include <string_view>

namespace valstore::cli::detail {

constexpr std::string_view StripCarriageReturn(std::string_view line) noexcept {
    if (line.ends_with('\r')) line.remove_suffix(1);
    return line;
}

constexpr bool IsExitCommand(std::string_view line) noexcept {
    return line == "QUIT" || line == "quit" || line == "EXIT" || line == "exit";
}

} // namespace valstore::cli::detail
