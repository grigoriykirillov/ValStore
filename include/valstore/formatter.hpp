#pragma once

#include <string>

#include "valstore/reply.hpp"

namespace valstore::formatter {

[[nodiscard]] std::string Format(const Reply& reply);

} // namespace valstore::formatter
