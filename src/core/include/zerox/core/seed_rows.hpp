#pragma once

#include <tuple>
#include <vector>

namespace zerox::core {

// The rows a new db starts with: one list per record type, in the order of the types, parents before
// children. Every row has a fixed id (≠ 0): a child names its parent's id directly, so the rows are
// data and nothing passes between saves.
template <class... T>
struct Seed_rows {
    std::tuple<std::vector<T>...> rows;
};

}  // namespace zerox::core