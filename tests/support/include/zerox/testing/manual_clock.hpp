#pragma once

#include <chrono>

#include <zerox/core/clock.hpp>

namespace zerox::testing {

// A test double of the clock: it moves only when told, so a test asserts on exact times.
// Not thread-safe.
class Manual_clock : public core::IClock {
public:
    explicit Manual_clock(std::chrono::system_clock::time_point utc, std::chrono::steady_clock::time_point timestamp)
        : m_utc(utc), m_timestamp(timestamp) {}

    void advance(std::chrono::nanoseconds by) {
        m_utc += std::chrono::duration_cast<std::chrono::system_clock::duration>(by);
        m_timestamp += std::chrono::duration_cast<std::chrono::steady_clock::duration>(by);
    }

    [[nodiscard]] std::chrono::system_clock::time_point utc_now() const override { return m_utc; }

    [[nodiscard]] std::chrono::steady_clock::time_point timestamp() const override { return m_timestamp; }

private:
    std::chrono::system_clock::time_point m_utc;
    std::chrono::steady_clock::time_point m_timestamp;
};

}  // namespace zerox::testing