#pragma once

#include <cerrno>
#include <cstdint>
#include <iostream>

#include "server/connections/connection_pool.hpp"
#include "server/expiration/ttl_scheduler.hpp"
#include "server/server_config.hpp"
#include "valstore/database.hpp"

namespace valstore::cli {

#ifdef _WIN32
namespace detail {

class WindowsSockets final {
public:
    WindowsSockets() {
        WSADATA data{};
        ready_ = WSAStartup(kWinsockVersion, &data) == 0;
    }

    ~WindowsSockets() {
        if (ready_) WSACleanup();
    }

    WindowsSockets(const WindowsSockets&) = delete;
    WindowsSockets& operator=(const WindowsSockets&) = delete;

    [[nodiscard]] bool ready() const noexcept { return ready_; }

private:
    static constexpr WORD kWinsockVersion = MAKEWORD(2, 2);

    bool ready_;
};

} // namespace detail
#endif

class TcpListener final {
public:
    explicit TcpListener(ServerConfig config) : config_(config) {}

    bool run(Database& database) const {
#ifdef _WIN32
        detail::WindowsSockets sockets;
        if (!sockets.ready()) {
            std::cerr << "WSAStartup() failed\n";
            return false;
        }
#endif
        detail::Socket listener{socket(AF_INET, SOCK_STREAM, 0)};
        if (!start_listening(listener.get())) return false;

        detail::TtlScheduler scheduler{database};
        detail::ConnectionPool pool{database, config_.timeout};
        std::cout << "Listening on port " << config_.port << std::endl;

        while (true) {
            const auto client = accept(listener.get(), nullptr, nullptr);
            if (client == detail::kInvalidSocket) {
#ifndef _WIN32
                if (errno == EINTR) continue;
#endif
                std::cerr << "accept() failed\n";
                return false;
            }

            pool.submit(client);
        }
    }

private:
    static constexpr int kListenBacklog = 128;

    ServerConfig config_;

    bool start_listening(detail::SocketHandle listener) const {
        if (listener == detail::kInvalidSocket) {
            std::cerr << "socket() failed\n";
            return false;
        }

        int reuse_address = 1;
        setsockopt(listener, SOL_SOCKET, SO_REUSEADDR,
            reinterpret_cast<const char*>(&reuse_address), sizeof(reuse_address));

        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = INADDR_ANY;
        address.sin_port = htons(config_.port);

        if (bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0) {
            std::cerr << "bind() failed\n";
            return false;
        }

        if (listen(listener, kListenBacklog) < 0) {
            std::cerr << "listen() failed\n";
            return false;
        }

        return true;
    }
};

} // namespace valstore::cli
