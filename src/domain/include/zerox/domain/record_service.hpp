#pragma once

#include <expected>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

#include <zerox/core/changes.hpp>
#include <zerox/core/check.hpp>
#include <zerox/core/describe.hpp>
#include <zerox/core/error.hpp>
#include <zerox/core/id.hpp>
#include <zerox/core/load_options.hpp>
#include <zerox/core/repository.hpp>
#include <zerox/core/rule.hpp>
#include <zerox/core/transactions.hpp>

namespace zerox::domain {

// The generic record service: the check at the boundary, the type's rule and the write in one transaction,
// the change notice after the commit.
template <zerox::core::Described T>
class Record_service {
public:
    Record_service(std::shared_ptr<zerox::core::IRepository<T>> rows, std::shared_ptr<zerox::core::ITransactions> transactions,
                   std::shared_ptr<zerox::core::IChanges> changes, std::shared_ptr<zerox::core::IRule<T>> rule)
        : m_rows(std::move(rows)),
          m_transactions(std::move(transactions)),
          m_changes(std::move(changes)),
          m_rule(std::move(rule)) {
        if (!m_rows) throw std::invalid_argument("null repository");
        if (!m_transactions) throw std::invalid_argument("null transactions");
        if (!m_changes) throw std::invalid_argument("null changes");
        if (!m_rule) throw std::invalid_argument("null rule");
    }

    [[nodiscard]] std::expected<std::optional<T>, zerox::core::Error> load(zerox::core::Id id) { return m_rows->load(id); }

    [[nodiscard]] std::expected<zerox::core::Loaded<T>, zerox::core::Error> load(const zerox::core::Load_options& options) {
        return m_rows->load(options);
    }

    [[nodiscard]] std::expected<zerox::core::Id, zerox::core::Error> save(const T& row) {
        // The check of the limits is pure: an invalid row never opens a transaction.
        if (auto checked = zerox::core::check(row); !checked.has_value()) {
            return std::unexpected(checked.error());
        }
        zerox::core::Id saved{};
        auto ran = m_transactions->run([&]() -> std::expected<void, zerox::core::Error> {
            // The rule runs inside the transaction: checking first and writing after in two steps would let
            // another thread change the data in between.
            if (auto ruled = m_rule->check(row); !ruled.has_value()) {
                return std::unexpected(ruled.error());
            }
            auto id = m_rows->save(row);
            if (!id.has_value()) return std::unexpected(id.error());
            saved = *id;
            // The notice outlives the work's frame: it captures the changes and the change by value.
            m_transactions->after_commit([changes = m_changes, change = zerox::core::Change{zerox::core::Describe<T>::table, *id}] {
                changes->publish(change);
            });
            return {};
        });
        if (!ran.has_value()) return std::unexpected(ran.error());
        return saved;
    }

    // The repository reports an unknown id as not_found; nothing is published then.
    [[nodiscard]] std::expected<void, zerox::core::Error> remove(zerox::core::Id id) {
        auto ran = m_transactions->run([&]() -> std::expected<void, zerox::core::Error> {
            auto removed = m_rows->remove(id);
            if (!removed.has_value()) return std::unexpected(removed.error());
            m_transactions->after_commit([changes = m_changes, change = zerox::core::Change{zerox::core::Describe<T>::table, id}] {
                changes->publish(change);
            });
            return {};
        });
        if (!ran.has_value()) return std::unexpected(ran.error());
        return {};
    }

private:
    std::shared_ptr<zerox::core::IRepository<T>> m_rows;
    std::shared_ptr<zerox::core::ITransactions> m_transactions;
    std::shared_ptr<zerox::core::IChanges> m_changes;
    std::shared_ptr<zerox::core::IRule<T>> m_rule;
};

}  // namespace zerox::domain