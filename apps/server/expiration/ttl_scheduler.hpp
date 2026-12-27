#pragma once

#include <thread>

#include "valstore/database.hpp"

namespace valstore::cli::detail {

class TtlScheduler final {
public:
    explicit TtlScheduler(Database& database)
        : thread_([&database](std::stop_token stop) { database.run_expiration(stop); })
    {}

private:
    std::jthread thread_;
};

} // namespace valstore::cli::detail
