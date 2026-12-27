#pragma once

#include <chrono>
#include <memory>
#include <optional>
#include <stop_token>
#include <string_view>

#include "valstore/memory_unit.hpp"
#include "valstore/reply.hpp"

namespace valstore {

using storage::MemoryUnit;

class Database {
public:
    explicit Database(MemoryUnit memory_limit = {});
    ~Database();

    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    Reply execute(std::string_view line);

    [[nodiscard]] size_t size() const;
    [[nodiscard]] MemoryUnit memory_usage() const;
    [[nodiscard]] std::optional<MemoryUnit> memory_usage(std::string_view key) const;
    void set_maxmemory(MemoryUnit limit);
    void clear();

    [[nodiscard]] std::optional<std::chrono::milliseconds> time_until_next_expiry() const;
    void active_expire_cycle();
    void run_expiration(std::stop_token stop);

private:
    struct Impl;

    std::unique_ptr<Impl> impl_;
};

} // namespace valstore
