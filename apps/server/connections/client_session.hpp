#pragma once

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <limits>
#include <string>
#include <string_view>

#include "server/connections/socket_compat.hpp"
#include "cli/session_commands.hpp"
#include "valstore/database.hpp"
#include "valstore/formatter.hpp"

namespace valstore::cli::detail {

class ClientSession final {
    static constexpr size_t kReceiveBufferSize = 4096;

    Socket socket_;

    bool send_all(std::string_view data) const {
#ifdef MSG_NOSIGNAL
        constexpr int flags = MSG_NOSIGNAL;
#else
        constexpr int flags = 0;
#endif
        while (!data.empty()) {
            auto length = std::min<size_t>(data.size(), std::numeric_limits<int>::max());
            auto bytes_sent = send(socket_.get(), data.data(), static_cast<int>(length), flags);
#ifndef _WIN32
            if (bytes_sent < 0 && errno == EINTR) continue;
#endif
            if (bytes_sent <= 0) return false;
            data.remove_prefix(static_cast<size_t>(bytes_sent));
        }

        return true;
    }

public:
    explicit ClientSession(SocketHandle connection) : socket_(connection) {}

    void serve(Database& database, std::chrono::seconds timeout) {
        if (!socket_.set_timeout(timeout)) return;

#ifdef SO_NOSIGPIPE
        int enabled = 1;
        setsockopt(socket_.get(), SOL_SOCKET, SO_NOSIGPIPE, &enabled, sizeof(enabled));
#endif
        std::string buffer;
        std::array<char, kReceiveBufferSize> chunk{};
        size_t read_offset = 0;

        while (true) {
            auto bytes_received = recv(socket_.get(), chunk.data(), static_cast<int>(chunk.size()), 0);
#ifndef _WIN32
            if (bytes_received < 0 && errno == EINTR) continue;
#endif
            if (bytes_received <= 0) break;

            buffer.append(chunk.data(), static_cast<size_t>(bytes_received));

            size_t line_end;
            while ((line_end = buffer.find('\n', read_offset)) != std::string::npos) {
                const auto line = StripCarriageReturn({buffer.data() + read_offset, line_end - read_offset});
                read_offset = line_end + 1;

                if (line.empty()) continue;
                if (IsExitCommand(line)) return;

                auto response = formatter::Format(database.execute(line));
                response += '\n';
                if (!send_all(response)) return;
            }

            const size_t unread_bytes = buffer.size() - read_offset;
            if (read_offset > unread_bytes) {
                buffer.erase(0, read_offset);
                read_offset = 0;
            }
        }
    }
};

} // namespace valstore::cli::detail
