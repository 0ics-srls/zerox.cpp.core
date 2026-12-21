#pragma once

#include <chrono>

namespace zerox::core {

// The only way the code learns the time (as .NET's TimeProvider): wall time for records and replays,
// monotonic time for durations. No code reads the standard library's clocks but app::System_clock;
// tests drive testing::Manual_clock, which moves only when told.
class IClock {
public:
    IClock() = default;
    IClock(const IClock&) = delete;
    IClock& operator=(const IClock&) = delete;
    IClock(IClock&&) = delete;
    IClock& operator=(IClock&&) = delete;
    virtual ~IClock() = default;

    [[nodiscard]] virtual std::chrono::system_clock::time_point utc_now() const = 0;
    [[nodiscard]] virtual std::chrono::steady_clock::time_point timestamp() const = 0;
};

}  // namespace zerox::core