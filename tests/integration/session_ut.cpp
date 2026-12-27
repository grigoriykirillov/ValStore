#include <cerrno>
#include <chrono>
#include <cstdio>
#include <memory>
#include <sstream>
#include <thread>

#ifndef _WIN32
#include <poll.h>
#endif

#include "console/console_listener.hpp"
#include "server/connections/connection_pool.hpp"
#include "server/connections/connection_queue.hpp"
#include "server/expiration/ttl_scheduler.hpp"

#include "database_test.hpp"

namespace valstore::tests {

TEST_F(DatabaseTest, ConsoleKeepsPromptAndStopsOnExit) {
    for (const std::string newline : {"\n", "\r\n"}) {
        SCOPED_TRACE(testing::PrintToString(newline));
        std::istringstream input{"SET k v" + newline + "GET k" + newline + "EXIT" + newline + "DEL k" + newline};
        std::ostringstream output;
        valstore::cli::ConsoleListener{output}.run(database, input);

        EXPECT_EQ(output.str(), "> OK\n> \"v\"\n> ");
        EXPECT_EQ(run("GET k"), "\"v\"");
    }
}

#ifndef _WIN32
class ClientSessionTest : public DatabaseTest {
protected:
    void expect_exchange(std::string_view request, std::string_view expected) {
        int sockets[2];
        ASSERT_EQ(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets), 0);
        cli::detail::ConnectionPool pool{database};
        pool.submit(sockets[0]);

        while (!request.empty()) {
            const auto sent = send(sockets[1], request.data(), request.size(), 0);
            if (sent < 0 && errno == EINTR) continue;
            if (sent <= 0) break;
            request.remove_prefix(static_cast<size_t>(sent));
        }
        shutdown(sockets[1], SHUT_WR);

        std::string reply;
        char buffer[4096];
        while (true) {
            const auto received = recv(sockets[1], buffer, sizeof(buffer), 0);
            if (received < 0 && errno == EINTR) continue;
            if (received <= 0) {
                EXPECT_EQ(received, 0);
                break;
            }
            reply.append(buffer, static_cast<size_t>(received));
        }
        cli::detail::CloseSocket(sockets[1]);

        EXPECT_TRUE(request.empty());
        ASSERT_EQ(reply.size(), expected.size());
        EXPECT_TRUE(reply == expected);
    }
};

TEST_F(ClientSessionTest, ClosesIdleConnectionAfterTimeout) {
    using namespace std::chrono_literals;
    constexpr auto timeout = 1s;
    constexpr auto test_limit = 5s;

    int sockets[2];
    ASSERT_EQ(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets), 0);
    cli::detail::ConnectionPool pool{database, timeout};
    cli::detail::Socket client{sockets[1]};
    const auto start = std::chrono::steady_clock::now();
    pool.submit(sockets[0]);

    pollfd event{client.get(), POLLIN, 0};
    ASSERT_EQ(poll(&event, 1, std::chrono::milliseconds{test_limit}.count()), 1);
    EXPECT_GE(std::chrono::steady_clock::now() - start, timeout);

    char byte;
    EXPECT_EQ(recv(client.get(), &byte, sizeof(byte), 0), 0);
}

TEST_F(ClientSessionTest, SendsFullReplyBeforeExitAndHandlesCRLF) {
    const std::string value(512 * 1024, 'x');
    ASSERT_EQ(run("SET large " + value), "OK");

    expect_exchange("GET large\r\nSTRLEN large\nEXIT\n", "\"" + value + "\"\n(integer) 524288\n");
}

TEST_F(ClientSessionTest, ProcessesSplitCommandsAndDiscardsIncompleteTail) {
    const std::string value(8192, 'x');
    expect_exchange("\r\nSET key " + value + "\r\nDEL key", "OK\n");

    EXPECT_EQ(run("STRLEN key"), "(integer) 8192");
}
#endif

TEST_F(DatabaseTest, FileAndStreamGiveIdenticalRepliesAtBlockBoundaries) {
    constexpr size_t block_size = 64 * 1024;
    for (size_t length : {block_size - 1, block_size, block_size + 1, 3 * block_size}) {
        const std::string command = "SET key " + std::string(length - 8, 'x');
        const std::string input = command + "\n\nSTRLEN key\nGET missing\nGET key";

        std::unique_ptr<std::FILE, decltype(&std::fclose)> file{std::tmpfile(), &std::fclose};
        ASSERT_NE(file, nullptr);
        ASSERT_EQ(std::fwrite(input.data(), 1, input.size(), file.get()), input.size());
        std::rewind(file.get());

        valstore::cli::detail::FileInputBuffer buffer{file.get()};
        std::ostringstream actual;
        valstore::cli::ConsoleListener{actual}.run(database, buffer);

        database.clear();
        std::istringstream stream{input};
        std::ostringstream expected;
        valstore::cli::ConsoleListener{expected}.run(database, stream);

        EXPECT_TRUE(actual.str() == expected.str()) << length;
    }
}

TEST(ConnectionQueueTest, StopDrainsPendingClientsInOrder) {
    cli::detail::ConnectionQueue queue;
    queue.push(17);
    queue.push(31);
    queue.stop();

    EXPECT_EQ(queue.pop(), 17);
    EXPECT_EQ(queue.pop(), 31);
    EXPECT_FALSE(queue.pop());
}

TEST_F(DatabaseTest, SchedulerExpiresRescheduledKeyWithoutClientCommands) {
    using namespace std::chrono_literals;

    cli::detail::TtlScheduler scheduler{database};
    ASSERT_EQ(run("SET key value"), "OK");
    ASSERT_EQ(run("EXPIRE key 3600"), "(true)");
    ASSERT_EQ(run("EXPIRE key 1"), "(true)");
    ASSERT_TRUE(database.time_until_next_expiry());

    const auto timeout = std::chrono::steady_clock::now() + 5s;
    while (database.time_until_next_expiry() && std::chrono::steady_clock::now() < timeout) {
        std::this_thread::sleep_for(10ms);
    }

    EXPECT_FALSE(database.time_until_next_expiry());
    EXPECT_EQ(database.size(), 0);
}

TEST_F(DatabaseTest, SchedulerStopsWithPendingDeadlineAndAfterClear) {
    for (bool clear : {false, true}) {
        ASSERT_EQ(run("SET key value"), "OK");
        ASSERT_EQ(run("EXPIRE key 3600"), "(true)");

        cli::detail::TtlScheduler scheduler{database};
        if (clear) database.clear();
    }

    EXPECT_FALSE(database.time_until_next_expiry());
}

} // namespace valstore::tests
