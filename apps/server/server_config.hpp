#pragma once

#include <chrono>
#include <cstdint>

namespace valstore::cli {

struct ServerConfig {
    using SocketMilliseconds = std::chrono::duration<uint32_t, std::milli>;

    static constexpr std::chrono::seconds kDefaultTimeout = std::chrono::minutes{5};
    static constexpr auto kMaxTimeout = std::chrono::duration_cast<std::chrono::seconds>(SocketMilliseconds::max());

    uint16_t port;
    std::chrono::seconds timeout = kDefaultTimeout;
};

} // namespace valstore::cli
