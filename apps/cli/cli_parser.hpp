#pragma once

#include <charconv>
#include <chrono>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

#include "server/server_config.hpp"
#include "valstore/memory_unit.hpp"

namespace valstore::cli {

class CliParser final {
public:
    explicit CliParser(int count, char** arguments) {
        if (count > 1) {
            parse({arguments + 1, static_cast<size_t>(count - 1)});
        }
    }

    [[nodiscard]] bool need_help() const noexcept { return help_; }
    [[nodiscard]] bool valid() const noexcept { return error_.empty(); }
    [[nodiscard]] std::string_view error() const noexcept { return error_; }
    [[nodiscard]] storage::MemoryUnit maxmemory() const noexcept { return maxmemory_; }

    [[nodiscard]] std::optional<ServerConfig> server_config() const noexcept {
        if (!port_) return std::nullopt;
        return ServerConfig{*port_, timeout_};
    }

private:
    using Arguments = std::span<char* const>;

    static constexpr uint32_t kMaxTimeoutSeconds = ServerConfig::kMaxTimeout.count();

    storage::MemoryUnit maxmemory_{};
    std::optional<uint16_t> port_;
    std::chrono::seconds timeout_ = ServerConfig::kDefaultTimeout;
    bool help_ = false;
    std::string error_;

    static std::string_view Consume(Arguments& arguments) {
        const std::string_view argument = arguments.front();
        arguments = arguments.subspan(1);
        return argument;
    }

    void parse(Arguments arguments) {
        while (!arguments.empty() && valid()) {
            const auto option = Consume(arguments);
            if (option == "--help" || option == "-h") {
                help_ = true;
                return;
            }

            if (option == "--port" || option == "-p") {
                port_ = parse_number(arguments, "--port", std::numeric_limits<uint16_t>::max());
            } else if (option == "--timeout") {
                if (auto seconds = parse_number(arguments, option, kMaxTimeoutSeconds)) {
                    timeout_ = std::chrono::seconds{*seconds};
                }
            } else if (option == "--maxmemory" || option == "-m") {
                parse_memory_limit(arguments);
            } else {
                error_ = "Error: unknown option: " + std::string{option};
            }
        }
    }

    template <typename Number>
    std::optional<Number> parse_number(Arguments& arguments, std::string_view option, Number maximum) {
        if (arguments.empty()) {
            error_ = "Error: " + std::string{option} + " requires a value";
            return std::nullopt;
        }

        const auto text = Consume(arguments);
        Number value{};
        const auto [position, error] = std::from_chars(text.data(), text.data() + text.size(), value);
        if (error != std::errc{} || position != text.data() + text.size() || value > maximum) {
            error_ = "Error: invalid " + std::string{option} + " value: " + std::string{text};
            return std::nullopt;
        }

        return value;
    }

    void parse_memory_limit(Arguments& arguments) {
        if (arguments.empty()) {
            error_ = "Error: --maxmemory requires a value";
            return;
        }

        const auto text = Consume(arguments);
        std::optional<std::string_view> unit;
        if (!arguments.empty() && !std::string_view{arguments.front()}.starts_with('-')) {
            unit = Consume(arguments);
        }

        const auto limit = storage::ParseMemoryUnit(text, unit);
        if (!limit) {
            error_ = "Error: invalid --maxmemory value: " + std::string{text};
            if (unit) error_.append(" ").append(*unit);
            return;
        }

        maxmemory_ = *limit;
    }
};

} // namespace valstore::cli
