#pragma once

#include <condition_variable>
#include <mutex>
#include <optional>
#include <queue>

#include "server/connections/socket_compat.hpp"

namespace valstore::cli::detail {

class ConnectionQueue {
public:
    void push(SocketHandle connection) {
        {
            std::lock_guard lock{mutex_};
            queue_.push(connection);
        }
        condition_.notify_one();
    }

    std::optional<SocketHandle> pop() {
        std::unique_lock lock{mutex_};

        condition_.wait(lock, [&] { return !queue_.empty() || stopped_; });

        if (queue_.empty()) {
            return std::nullopt;
        }

        auto connection = queue_.front();
        queue_.pop();

        return connection;
    }

    void stop() {
        {
            std::lock_guard lock{mutex_};
            stopped_ = true;
        }
        condition_.notify_all();
    }

private:
    std::mutex mutex_;
    std::condition_variable condition_;
    std::queue<SocketHandle> queue_;
    bool stopped_ = false;
};

} // namespace valstore::cli::detail
