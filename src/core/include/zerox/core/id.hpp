#pragma once

#include <compare>
#include <cstdint>

namespace zerox::core {

// 0 means "not saved yet".
struct Id {
    std::int64_t value{};
    friend auto operator<=>(const Id&, const Id&) = default;
};

}  // namespace zerox::core