#include <iostream>
#include <utility>

#include "cli/cli_parser.hpp"
#include "cli/help.hpp"
#include "console/console_listener.hpp"
#include "server/tcp_listener.hpp"
#include "valstore/database.hpp"

enum class ExitCode {
        Success = 0,
        Failure = 1
    };

int main(int argc, char** argv) {
    std::ios::sync_with_stdio(false);

    const valstore::cli::CliParser arguments{argc, argv};
    if (!arguments.valid()) {
        std::cerr << arguments.error() << '\n';
        return std::to_underlying(ExitCode::Failure);
    }

    if (arguments.need_help()) {
        std::cout << valstore::cli::detail::kHelp;
        return std::to_underlying(ExitCode::Success);
    }

    valstore::Database database{arguments.maxmemory()};
    const auto server = arguments.server_config();
    const bool success = server
        ? valstore::cli::TcpListener{*server}.run(database)
        : valstore::cli::ConsoleListener{std::cout}.run(database);

    return std::to_underlying(success ? ExitCode::Success : ExitCode::Failure);
}
