#include <algorithm>
#include <array>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <iostream>
#include <poll.h>
#include <span>
#include <string>
#include <string_view>
#include <sys/resource.h>
#include <vector>

#include "server/connections/connection_pool.hpp"
#include "server/expiration/ttl_scheduler.hpp"

namespace {

namespace detail = valstore::cli::detail;

void RunPool(valstore::Database& database, std::span<const int> sockets) {
    detail::ConnectionPool pool{database};
    for (int connection : sockets) pool.submit(connection);
    std::cout << "ready" << std::endl;
}

struct Session {
    std::string input;
    std::string output;
    size_t sent = 0;
    bool closing = false;

    bool receive(int descriptor, valstore::Database& database) {
        std::array<char, 4096> buffer;
        const auto count = recv(descriptor, buffer.data(), buffer.size(), 0);
        if (count < 0) return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
        if (count == 0) return false;

        input.append(buffer.data(), count);
        size_t start = 0;
        for (auto end = input.find('\n'); end != std::string::npos; end = input.find('\n', start)) {
            std::string_view command{input.data() + start, end - start};
            start = end + 1;
            if (command.ends_with('\r')) command.remove_suffix(1);
            if (command.empty()) continue;
            if (detail::IsExitCommand(command)) {
                closing = true;
                break;
            }

            output += valstore::formatter::Format(database.execute(command));
            output += '\n';
        }

        input.erase(0, start);
        return true;
    }

    bool flush(int descriptor) {
        if (output.empty()) return true;

        const auto count = send(descriptor, output.data() + sent, output.size() - sent, 0);
        if (count < 0) return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
        sent += count;
        if (sent == output.size()) {
            output.clear();
            sent = 0;
        }

        return count != 0;
    }
};

bool RunPoll(valstore::Database& database, std::span<const int> sockets) {
    std::vector<Session> sessions(sockets.size());
    std::vector<pollfd> events;
    for (int descriptor : sockets) {
        const int flags = fcntl(descriptor, F_GETFL);
        if (flags < 0 || fcntl(descriptor, F_SETFL, flags | O_NONBLOCK) < 0) return false;
        events.push_back({descriptor, POLLIN, 0});
    }

    std::cout << "ready" << std::endl;
    size_t remaining = sockets.size();
    while (remaining) {
        if (poll(events.data(), events.size(), -1) < 0) {
            if (errno == EINTR) continue;
            return false;
        }

        for (size_t index = 0; index < events.size(); ++index) {
            auto& event = events[index];
            if (!event.revents) continue;

            auto& session = sessions[index];
            if ((event.revents & (POLLERR | POLLHUP | POLLNVAL)) ||
                ((event.revents & POLLIN) && !session.receive(event.fd, database)) ||
                !session.flush(event.fd) || (session.closing && session.output.empty())) {
                detail::CloseSocket(event.fd);
                event.fd = -1;
                --remaining;
                continue;
            }

            event.events = session.output.empty() ? POLLIN : POLLOUT;
        }
    }

    return true;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) return EXIT_FAILURE;
    std::signal(SIGPIPE, SIG_IGN);
    std::vector<int> sockets;
    for (int index = 2; index < argc; ++index) sockets.push_back(std::stoi(argv[index]));

    valstore::Database database;
    valstore::cli::detail::TtlScheduler scheduler{database};

    const std::string_view mode = argv[1];
    if (mode == "pool") {
        RunPool(database, sockets);
    } else if (mode != "poll" || !RunPoll(database, sockets)) {
        return EXIT_FAILURE;
    }

    rusage usage{};
    if (getrusage(RUSAGE_SELF, &usage) != 0) return EXIT_FAILURE;
    std::cout << usage.ru_maxrss << '\n';
}
