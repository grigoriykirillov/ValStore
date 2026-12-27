#pragma once

#include <algorithm>
#include <chrono>
#include <thread>
#include <vector>

#include "server/connections/client_session.hpp"
#include "server/connections/connection_queue.hpp"
#include "server/server_config.hpp"

namespace valstore::cli::detail {

class ConnectionPool final {
public:
    explicit ConnectionPool(Database& database, std::chrono::seconds timeout = ServerConfig::kDefaultTimeout) {
        const auto count = std::max(kMinWorkers, std::thread::hardware_concurrency());
        workers_.reserve(count);
        try {
            for (unsigned index = 0; index < count; ++index) {
                workers_.emplace_back([this, &database, timeout] {
                    while (auto connection = pending_.pop()) {
                        ClientSession{*connection}.serve(database, timeout);
                    }
                });
            }
        } catch (...) {
            pending_.stop();
            throw;
        }
    }

    ~ConnectionPool() { pending_.stop(); }

    void submit(SocketHandle connection) {
        pending_.push(connection);
    }

private:
    static constexpr unsigned kMinWorkers = 2;

    ConnectionQueue pending_;
    std::vector<std::jthread> workers_;
};

} // namespace valstore::cli::detail
