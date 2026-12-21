#pragma once

#include <SQLiteCpp/Database.h>

#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <utility>

#include <zerox/core/commit_actions.hpp>
#include <zerox/core/error.hpp>
#include <zerox/core/transactions.hpp>

namespace zerox::db {

// Turns an exception of SQLiteCpp or of the standard library into an Error of the closed set:
// a constraint SQLite rejects is a conflict, anything else of the storage is storage.
// Called only inside a catch block.
[[nodiscard]] zerox::core::Error current_storage_error();

// The SQLite file of the nucleus: ONE connection, used by one thread at a time. Every use of it is serialized by
// m_mutex: through locked(work), or inside run(work). The mutex is recursive: a run's work reaches the connection
// again through the repositories, on the same thread.
class Sqlite_db : public zerox::core::ITransactions {
public:
    // A second connection to the same file (another process, a tool) waits this long for the first writer
    // instead of failing with "database is locked".
    static constexpr int busy_timeout_ms = 5000;

    explicit Sqlite_db(std::unique_ptr<SQLite::Database> database);

    [[nodiscard]] static std::expected<std::shared_ptr<Sqlite_db>, zerox::core::Error> open(
        const std::filesystem::path& file);

    // work(SQLite::Database&) under the lock; returns what work returns. SQLiteCpp throws, the callers catch.
    template <class Work>
    decltype(auto) locked(Work&& work) {
        const std::scoped_lock lock(m_mutex);
        return std::forward<Work>(work)(*m_database);
    }

    // Holds the lock for the whole transaction: one operation, one commit. A run inside a run is a savepoint.
    [[nodiscard]] std::expected<void, zerox::core::Error> run(const Work& work) override;

    // Inside a run only: the action runs once, after the OUTERMOST run commits, outside the transaction and its
    // lock; it is dropped when its run, or a run around it, rolls back. Outside a run: std::logic_error.
    void after_commit(std::function<void()> action) override;

private:
    std::recursive_mutex m_mutex;
    std::unique_ptr<SQLite::Database> m_database;
    // The run nesting and the after-commit actions: both touched only under m_mutex.
    int m_depth{};
    zerox::core::Commit_actions m_actions;
};

}  // namespace zerox::db