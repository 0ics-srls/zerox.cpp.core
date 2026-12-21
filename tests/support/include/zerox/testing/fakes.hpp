#pragma once

#include <boost/pfr.hpp>

#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <zerox/core/commit_actions.hpp>
#include <zerox/core/error.hpp>
#include <zerox/core/id.hpp>
#include <zerox/core/load_options.hpp>
#include <zerox/core/repository.hpp>
#include <zerox/core/transactions.hpp>

namespace zerox::testing {

// In-memory repository: a map from id to row, the next id from 1, a settable failure on every call.
template <core::Described T>
class Memory_repository : public core::IRepository<T> {
public:
    Memory_repository() = default;

    [[nodiscard]] std::expected<std::optional<T>, core::Error> load(core::Id id) override {
        if (m_failure) return std::unexpected(*m_failure);
        const auto it = m_rows.find(id);
        if (it == m_rows.end()) return std::nullopt;
        return it->second;
    }

    // The same rows, in the same order, with the same total as the SQLite repository: the map is
    // ordered by id, and core::apply is the reference semantics of a query.
    [[nodiscard]] std::expected<core::Loaded<T>, core::Error> load(const core::Load_options& options) override {
        if (m_failure) return std::unexpected(*m_failure);
        std::vector<T> rows;
        rows.reserve(m_rows.size());
        for (const auto& [id, row] : m_rows) rows.push_back(row);
        return core::apply<T>(std::move(rows), options);
    }

    [[nodiscard]] std::expected<core::Id, core::Error> save(const T& row) override {
        if (m_failure) return std::unexpected(*m_failure);
        // id 0 means new: assign the next id; any other id replaces the row with that id.
        core::Id id = boost::pfr::get<0>(row);
        if (id.value == 0) id = core::Id{m_next_id++};
        T stored = row;
        boost::pfr::get<0>(stored) = id;
        m_rows[id] = stored;
        return id;
    }

    [[nodiscard]] std::expected<void, core::Error> remove(core::Id id) override {
        if (m_failure) return std::unexpected(*m_failure);
        const auto it = m_rows.find(id);
        if (it == m_rows.end()) {
            return std::unexpected(core::Error{core::Error_code::not_found, "id", "no row with this id"});
        }
        m_rows.erase(it);
        return {};
    }

    void set_failure(core::Error failure) { m_failure = failure; }

private:
    std::map<core::Id, T> m_rows{};
    std::int64_t m_next_id{1};
    std::optional<core::Error> m_failure{};
};

// In-memory transactions: counts runs (nested ones too), a run inside a run nests like a savepoint,
// after-commit actions run after the outermost run; a settable failure. Single-threaded. It does not undo
// memory writes on a failure (it never did); data rollback is proved on Sqlite_db in sqlite_db_test.
class Memory_transactions : public core::ITransactions {
public:
    Memory_transactions() = default;

    [[nodiscard]] std::expected<void, core::Error> run(const Work& work) override {
        ++m_runs;
        if (m_failure) return std::unexpected(*m_failure);
        const auto mark = m_actions.mark();
        ++m_depth;
        const auto result = work();
        --m_depth;
        if (!result.has_value()) {
            m_actions.discard_from(mark);
            return result;
        }
        if (m_depth == 0) {
            return core::Commit_actions::run_all(m_actions.take());
        }
        return result;
    }

    // Inside a run only: the action runs after the outermost run commits; outside a run: std::logic_error.
    void after_commit(std::function<void()> action) override {
        if (m_depth == 0) {
            throw std::logic_error("after_commit outside a run");
        }
        m_actions.add(std::move(action));
    }

    [[nodiscard]] int runs() const { return m_runs; }
    [[nodiscard]] int depth() const { return m_depth; }
    void set_failure(core::Error failure) { m_failure = failure; }

private:
    int m_runs{};
    int m_depth{};
    core::Commit_actions m_actions{};
    std::optional<core::Error> m_failure;
};

}  // namespace zerox::testing