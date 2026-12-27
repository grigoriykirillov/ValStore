#pragma once

#include <chrono>

#include "server/server_config.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

namespace valstore::cli::detail {

#ifdef _WIN32
using SocketHandle = SOCKET;
inline constexpr SocketHandle kInvalidSocket = INVALID_SOCKET;

inline void CloseSocket(SocketHandle connection) noexcept {
    closesocket(connection);
}
#else
using SocketHandle = int;
inline constexpr SocketHandle kInvalidSocket = -1;

inline void CloseSocket(SocketHandle connection) noexcept {
    close(connection);
}
#endif

class Socket final {
public:
    explicit Socket(SocketHandle handle) noexcept : handle_(handle) {}

    ~Socket() {
        if (handle_ != kInvalidSocket) CloseSocket(handle_);
    }

    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;

    [[nodiscard]] SocketHandle get() const noexcept { return handle_; }

    [[nodiscard]] bool set_timeout(std::chrono::seconds timeout) const noexcept {
        if (timeout < std::chrono::seconds::zero() || timeout > ServerConfig::kMaxTimeout) return false;

#ifdef _WIN32
        const DWORD value = std::chrono::duration_cast<ServerConfig::SocketMilliseconds>(timeout).count();
#else
        timeval value{};
        value.tv_sec = static_cast<decltype(value.tv_sec)>(timeout.count());
#endif
        const auto* data = reinterpret_cast<const char*>(&value);
        return setsockopt(handle_, SOL_SOCKET, SO_RCVTIMEO, data, sizeof(value)) == 0
            && setsockopt(handle_, SOL_SOCKET, SO_SNDTIMEO, data, sizeof(value)) == 0;
    }

private:
    SocketHandle handle_;
};

} // namespace valstore::cli::detail
