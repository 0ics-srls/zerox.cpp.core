#pragma once

namespace zerox::core {

// The unit a field's value is held in. fraction: a value in 0..1; none: a count or a ratio without a unit.
enum class Unit {
    none,
    metre,
    kilogram,
    fraction,
    second,
    metre_per_second,
    metre_per_second_squared,
    second_per_metre,
    radian,
    degree,
    pascal
};

}  // namespace zerox::core
