#include <zerox/db/sqlite_db.hpp>

#include <SQLiteCpp/Exception.h>
#include <SQLiteCpp/Savepoint.h>
#include <SQLiteCpp/Transaction.h>
#include <sqlite3.h>

#include <exception>
#include <format>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace zerox::db {
namespace {

// The primary result code inside an extended one (SQLITE_CONSTRAINT_UNIQUE → SQLITE_CONSTRAINT).
constexpr unsigned primary_code_mask = 0xffU;

// One run's level in the nesting: ++ on entry, -- on exit, however the run ends.
class Depth_guard {
public:
    explicit Depth_guard(int& depth) : m_depth(depth) { ++m_depth; }
    Depth_guard(const Depth_guard&) = delete;
    Depth_guard& operator=(const Depth_guard&) = delete;
    ~Depth_guard() { --m_depth; }

private:
    int& m_depth;
};

}  // namespace

zerox::core::Error current_storage_error() {
    try {
        throw;
    } catch (const SQLite::Exception& error) {
        const bool constraint = (static_cast<unsigned>(error.getErrorCode()) & primary_code_mask) ==
                                static_cast<unsigned>(SQLITE_CONSTRAINT);
        return zerox::core::Error{constraint ? zerox::core::Error_code::conflict : zerox::core::Error_code::storage, "", error.what()};
    } catch (const std::exception& error) {
        return zerox::core::Error{zerox::core::Error_code::storage, "", error.what()};
    } catch (...) {
        return zerox::core::Error{zerox::core::Error_code::storage, "", "unknown failure of the storage"};
    }
}

Sqlite_db::Sqlite_db(std::unique_ptr<SQLite::Database> database) : m_database(std::move(database)) {
    if (!m_database) throw std::invalid_argument("null database");
}

std::expected<std::shared_ptr<Sqlite_db>, zerox::core::Error> Sqlite_db::open(const std::filesystem::path& file) {
    try {
        const auto flags = static_cast<unsigned>(SQLite::OPEN_READWRITE) | static_cast<unsigned>(SQLite::OPEN_CREATE);
        auto database = std::make_unique<SQLite::Database>(file, static_cast<int>(flags));
        database->exec("PRAGMA foreign_keys = ON");
        // WAL + synchronous NORMAL: SQLite's recommended pair (no corruption on power loss, at most the last
        // commits lost); the mode is checked here because it is stored in the file and a read-only open keeps it.
        const auto journal = database->execAndGet("PRAGMA journal_mode = WAL").getString();
        if (journal != "wal") {
            return std::unexpected(zerox::core::Error{zerox::core::Error_code::storage, "",
                                               std::format("{}: journal_mode is {}, not wal", file.string(), journal)});
        }
        database->exec("PRAGMA synchronous = NORMAL");
        database->setBusyTimeout(busy_timeout_ms);
        return std::make_shared<Sqlite_db>(std::move(database));
    } catch (...) {
        zerox::core::Error error = current_storage_error();
        error.detail = file.string() + ": " + error.detail;
        return std::unexpected(std::move(error));
    }
}

std::expected<void, zerox::core::Error> Sqlite_db::run(const Work& work) {
    std::vector<zerox::core::Commit_actions::Action> to_run;
    {
        const std::scoped_lock lock(m_mutex);
        const auto mark = m_actions.mark();
        const Depth_guard depth{m_depth};
        try {
            if (m_depth == 1) {
                // Outermost: begins at once (IMMEDIATE); rolled back by the destructor unless committed.
                SQLite::Transaction transaction(*m_database, SQLite::TransactionBehavior::IMMEDIATE);
                if (auto done = work(); !done.has_value()) {
                    m_actions.discard_from(mark);
                    return done;
                }
                transaction.commit();
                to_run = m_actions.take();
            } else {
                // Nested: a savepoint of the outer transaction; on failure its destructor does ROLLBACK TO +
                // RELEASE and the error comes back to the outer work, which decides.
                SQLite::Savepoint savepoint(*m_database, std::format("savepoint_{}", m_depth));
                if (auto done = work(); !done.has_value()) {
                    m_actions.discard_from(mark);
                    return done;
                }
                savepoint.release();
            }
        } catch (...) {
            m_actions.discard_from(mark);
            return std::unexpected(current_storage_error());
        }
    }
    // After the commit: outside the transaction and outside the lock; a listener may call the database back.
    return zerox::core::Commit_actions::run_all(std::move(to_run));
}

void Sqlite_db::after_commit(std::function<void()> action) {
    const std::scoped_lock lock(m_mutex);
    if (m_depth == 0) {
        throw std::logic_error("after_commit outside a run");
    }
    m_actions.add(std::move(action));
}

}  // namespace zerox::db
