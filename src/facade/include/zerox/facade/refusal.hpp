#pragma once

// The per-thread refusal text of a C door: every thread has its own, made at its first use, and every
// door function of the app records into it.

#include <format>
#include <string>

#include <zerox/core/error.hpp>

namespace zerox::facade {

// The text of the calling thread's last refusal (the errno / GetLastError scheme): every thread has
// its own, made at its first use.
struct Refusal {
    std::string refusal;
    const char* last_error = "";
};

inline Refusal& this_thread_refusal() noexcept {
    thread_local Refusal refusal;
    return refusal;
}

// The text of a failure that has no Error: a constant, so reporting it cannot fail.
inline constexpr const char* domain_threw = "unexpected: the domain threw";

// Records the refusal as this thread's last error: "<field>: <detail>", or the detail alone when the
// field is empty.
inline void record_refusal(const zerox::core::Error& error) {
    Refusal& refusal = this_thread_refusal();
    refusal.refusal = error.field.empty() ? error.detail : std::format("{}: {}", error.field, error.detail);
    refusal.last_error = refusal.refusal.c_str();
}

}  // namespace zerox::facade