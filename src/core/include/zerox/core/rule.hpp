#pragma once

#include <expected>

#include <zerox/core/describe.hpp>
#include <zerox/core/error.hpp>

namespace zerox::core {

// The business rule of one record type: a row the type's business does not allow is an Error.
// The rule runs inside the record service, after check<T> and before the transaction.
template <Described T>
class IRule {
public:
    IRule() = default;
    IRule(const IRule&) = delete;
    IRule& operator=(const IRule&) = delete;
    IRule(IRule&&) = delete;
    IRule& operator=(IRule&&) = delete;
    virtual ~IRule() = default;

    [[nodiscard]] virtual std::expected<void, Error> check(const T& row) = 0;
};

// A record type without a rule: every row is accepted.
template <Described T>
class No_rule : public IRule<T> {
public:
    [[nodiscard]] std::expected<void, Error> check(const T& /*row*/) override { return {}; }
};

}  // namespace zerox::core