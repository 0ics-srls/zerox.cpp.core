#pragma once

#include <cstddef>
#include <exception>
#include <expected>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include <zerox/core/error.hpp>

namespace zerox::core {

// The actions a transaction runs once its outermost run has committed (the change notices), kept per run
// level. Not thread-safe: its owner keeps it under its own lock (Sqlite_db) or on one thread (the fake).
class Commit_actions {
public:
    using Action = std::function<void()>;

    // Where a run starts: the count so far.
    [[nodiscard]] std::size_t mark() const noexcept { return m_actions.size(); }

    void add(Action action) { m_actions.push_back(std::move(action)); }

    // The run that started at mark rolled back: its actions are dropped.
    void discard_from(std::size_t mark) { m_actions.resize(mark); }

    // The outermost run committed: all of them, in order; the list is empty after.
    [[nodiscard]] std::vector<Action> take() noexcept {
        std::vector<Action> actions;
        actions.swap(m_actions);
        return actions;
    }

    // Runs every action in order; one that throws does not stop the others; the first exception's what()
    // becomes Error{storage, "after_commit", what}; the commit stands either way.
    [[nodiscard]] static std::expected<void, Error> run_all(std::vector<Action> actions) {
        std::optional<Error> failure;
        for (auto& action : actions) {
            try {
                action();
            } catch (const std::exception& error) {
                if (!failure.has_value()) {
                    failure = Error{Error_code::storage, "after_commit", error.what()};
                }
            } catch (...) {
                if (!failure.has_value()) {
                    failure = Error{Error_code::storage, "after_commit", "unknown failure of the action"};
                }
            }
        }
        if (failure.has_value()) {
            return std::unexpected(*failure);
        }
        return {};
    }

private:
    std::vector<Action> m_actions{};
};

}  // namespace zerox::core