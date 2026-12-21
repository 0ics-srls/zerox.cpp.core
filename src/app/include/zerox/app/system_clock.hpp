#pragma once

#include <chrono>

#include <zerox/core/clock.hpp>

namespace zerox::app {

// The process's real time: the one place that reads the standard library's clocks.
class System_clock : public zerox::core::IClock {
public:
    System_clock() = default;

    [[nodiscard]] std::chrono::system_clock::time_point utc_now() const override;
    [[nodiscard]] std::chrono::steady_clock::time_point timestamp() const override;
};

}  // namespace zerox::app