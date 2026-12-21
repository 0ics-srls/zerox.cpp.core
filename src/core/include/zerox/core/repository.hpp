#pragma once

#include <expected>
#include <optional>

#include <zerox/core/describe.hpp>
#include <zerox/core/error.hpp>
#include <zerox/core/id.hpp>
#include <zerox/core/load_options.hpp>

namespace zerox::core {

// The storage contract, two reads and nothing else: one row by id, rows by the query. Save of a row
// whose id is 0 inserts it and returns the new id; remove of an unknown id is not_found.
template <Described T>
class IRepository {
public:
    IRepository() = default;
    IRepository(const IRepository&) = delete;
    IRepository& operator=(const IRepository&) = delete;
    IRepository(IRepository&&) = delete;
    IRepository& operator=(IRepository&&) = delete;
    virtual ~IRepository() = default;

    [[nodiscard]] virtual std::expected<std::optional<T>, Error> load(Id id) = 0;
    [[nodiscard]] virtual std::expected<Loaded<T>, Error> load(const Load_options& options) = 0;
    [[nodiscard]] virtual std::expected<Id, Error> save(const T& row) = 0;
    [[nodiscard]] virtual std::expected<void, Error> remove(Id id) = 0;
};

}  // namespace zerox::core