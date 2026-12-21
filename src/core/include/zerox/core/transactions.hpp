#pragma once

#include <expected>
#include <functional>

#include <zerox/core/error.hpp>

namespace zerox::core {

// One operation, one commit. A run inside a run, on the same thread, is a savepoint of the outer one: its failure
// undoes its own work only and comes back to the outer work, which decides; only the outermost run commits.
class ITransactions {
public:
    ITransactions() = default;
    ITransactions(const ITransactions&) = delete;
    ITransactions& operator=(const ITransactions&) = delete;
    ITransactions(ITransactions&&) = delete;
    ITransactions& operator=(ITransactions&&) = delete;
    virtual ~ITransactions() = default;

    using Work = std::function<std::expected<void, Error>()>;

    [[nodiscard]] virtual std::expected<void, Error> run(const Work& work) = 0;

    // Inside a run only: action runs once, after the OUTERMOST run commits, on the committing thread, outside the
    // transaction and its lock; it is dropped when its run, or a run around it, rolls back. Outside a run:
    // std::logic_error.
    virtual void after_commit(std::function<void()> action) = 0;
};

}  // namespace zerox::core