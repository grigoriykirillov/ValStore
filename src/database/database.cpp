#include "valstore/database.hpp"

#include <condition_variable>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <utility>

#include "database/commands/registry.hpp"
#include "protocol/request/lexer/lexer.hpp"
#include "protocol/request/parser/parser.hpp"
#include "database/storage/storage.hpp"

namespace valstore {

struct Database::Impl {
    class WriteLock {
    public:
        explicit WriteLock(Impl& database)
            : database_(database)
            , lock_(database.mutex)
            , previous_expiry_(database.store.next_expiry())
        {}

        ~WriteLock() {
            if (database_.store.next_expiry() != previous_expiry_) {
                database_.expiry_changed.notify_all();
            }
        }

    private:
        Impl& database_;
        std::unique_lock<std::shared_mutex> lock_;
        std::optional<storage::Storage<>::time_point> previous_expiry_;
    };

    mutable std::shared_mutex mutex;
    std::condition_variable_any expiry_changed;
    storage::Storage<> store;
    const commands::CommandRegistry& registry = commands::DefaultRegistry();

    explicit Impl(MemoryUnit limit) : store(limit) {}

    [[nodiscard]] std::shared_lock<std::shared_mutex> lock_for_read() {
        std::shared_lock lock{mutex};
        const auto delay = store.time_until_next_expiry();

        if (delay && *delay == storage::Storage<>::duration::zero()) {
            lock.unlock();
            {
                WriteLock write_lock{*this};
                store.active_expire_cycle();
            }
            lock.lock();
        }

        return lock;
    }
};

Database::Database(MemoryUnit limit) : impl_(std::make_unique<Impl>(limit)) {}
Database::~Database() = default;

Reply Database::execute(std::string_view line) {
    thread_local parser::detail::Lexer lexer;
    parser::Parser arguments{lexer.tokenize(line)};
    auto name = arguments.next_keyword();
    if (!name) {
        return Reply::Nil{};
    }

    auto* command = impl_->registry.find(*name);
    if (!command) {
        return Reply::Error{"Error: unknown command '" + *name + "'"};
    }

    if (command->read_only) {
        auto lock = impl_->lock_for_read();
        return command->execute(impl_->store, arguments);
    }

    Impl::WriteLock lock{*impl_};
    impl_->store.active_expire_cycle();
    return command->execute(impl_->store, arguments);
}

size_t Database::size() const {
    auto lock = impl_->lock_for_read();
    return impl_->store.size();
}

MemoryUnit Database::memory_usage() const {
    auto lock = impl_->lock_for_read();
    return impl_->store.memory_usage();
}

std::optional<MemoryUnit> Database::memory_usage(std::string_view key) const {
    auto lock = impl_->lock_for_read();
    return impl_->store.memory_usage(key);
}

void Database::set_maxmemory(MemoryUnit limit) {
    std::unique_lock lock{impl_->mutex};
    impl_->store.set_maxmemory(limit);
}

void Database::clear() {
    Impl::WriteLock lock{*impl_};
    impl_->store.flush();
}

std::optional<std::chrono::milliseconds> Database::time_until_next_expiry() const {
    std::shared_lock lock{impl_->mutex};
    return impl_->store.time_until_next_expiry().transform([](auto duration) {
        return std::chrono::ceil<std::chrono::milliseconds>(duration);
    });
}

void Database::active_expire_cycle() {
    Impl::WriteLock lock{*impl_};
    impl_->store.active_expire_cycle();
}

void Database::run_expiration(std::stop_token stop) {
    std::unique_lock lock{impl_->mutex};

    while (!stop.stop_requested()) {
        const auto deadline = impl_->store.next_expiry();
        const auto changed = [&] { return impl_->store.next_expiry() != deadline; };

        if (!deadline) {
            impl_->expiry_changed.wait(lock, stop, changed);
            continue;
        }

        const bool rescheduled = impl_->expiry_changed.wait_until(lock, stop, *deadline, changed);
        if (!rescheduled && !stop.stop_requested()) {
            impl_->store.active_expire_cycle();
        }
    }
}

} // namespace valstore
