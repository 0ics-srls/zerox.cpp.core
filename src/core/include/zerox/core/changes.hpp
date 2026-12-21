#pragma once

#include <cstdint>
#include <functional>
#include <string_view>

#include <zerox/core/id.hpp>

namespace zerox::core {

// The table is the record type's `Describe<T>::table`: static storage, valid for the program's life.
struct Change {
    std::string_view table{};
    Id id;
};

using Subscription = std::int64_t;

// Subscribers get a published change synchronously, on the caller's thread, in subscription order.
class IChanges {
public:
    IChanges() = default;
    IChanges(const IChanges&) = delete;
    IChanges& operator=(const IChanges&) = delete;
    IChanges(IChanges&&) = delete;
    IChanges& operator=(IChanges&&) = delete;
    virtual ~IChanges() = default;

    [[nodiscard]] virtual Subscription subscribe(std::function<void(const Change&)> listener) = 0;
    virtual void unsubscribe(Subscription token) = 0;
    virtual void publish(const Change& change) = 0;
};

}  // namespace zerox::core