#pragma once

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <istream>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>

#include "console/file_input_buffer.hpp"
#include "cli/session_commands.hpp"
#include "valstore/database.hpp"
#include "valstore/formatter.hpp"

namespace valstore::cli {

class ConsoleListener final {
public:
    explicit ConsoleListener(std::ostream& output) : output_(output) {}

    bool run(Database& database) {
        if (detail::FileInputBuffer::supports(stdin)) {
            detail::FileInputBuffer buffer{stdin};
            run(database, buffer);
            return std::ferror(stdin) == 0;
        }

        run(database, std::cin);
        return !std::cin.bad();
    }

    void run(Database& database, std::istream& input) {
        std::string line;
        run_session(database, [&]() -> std::optional<std::string_view> {
            if (!std::getline(input, line)) return std::nullopt;
            return line;
        });
    }

    void run(Database& database, detail::FileInputBuffer& input) {
        run_session(database, [&] { return input.next_line(); });
    }

private:
    std::ostream& output_;

    void run_session(Database& database, auto next_line) {
        while (true) {
            output_ << "> ";
            const auto input = next_line();
            if (!input) break;

            const auto line = detail::StripCarriageReturn(*input);
            if (detail::IsExitCommand(line)) break;
            if (line.empty()) continue;

            const Reply reply = database.execute(line);
            if (reply.is<Reply::Empty>()) {
#ifdef _WIN32
                std::system("cls");
#else
                std::system("clear");
#endif
            }

            output_ << formatter::Format(reply) << '\n';
        }
    }
};

} // namespace valstore::cli
