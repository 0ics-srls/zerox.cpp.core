#pragma once

// The job part of the C door's kit: the body of the cancellation handle the C caller owns, and the
// adapters from a C progress callback to the job's Progress. The kit knows no app's C names: the app's
// C header declares `typedef struct <app>_cancel <app>_cancel;`, its door defines
// `struct <app>_cancel : zerox::facade::Cancel {};` and writes its four C functions as one-line calls
// to the ones below.

#include <zerox/core/job.hpp>

#include <memory>
#include <new>
#include <stop_token>
#include <utility>

namespace zerox::facade {

// The body of an app's C cancellation handle: its stop_source.
struct Cancel {
    std::stop_source source;
};

// A new handle, handed to the C caller; std::bad_alloc → null.
template <class Handle>
    requires std::derived_from<Handle, Cancel>
[[nodiscard]] Handle* new_cancel() noexcept {
    try {
        return std::make_unique<Handle>().release();
    } catch (const std::bad_alloc&) {
        return nullptr;
    }
}

// Request the cancellation; a null handle: nothing.
inline void request(Cancel* cancel) noexcept {
    if (cancel != nullptr) {
        cancel->source.request_stop();
    }
}

// Whether cancellation was requested; a null handle: false.
[[nodiscard]] inline bool requested(const Cancel* cancel) noexcept {
    return cancel != nullptr && cancel->source.stop_requested();
}

// Take the handle back; a null handle: nothing (no raw delete).
template <class Handle>
    requires std::derived_from<Handle, Cancel>
void free_cancel(Handle* cancel) noexcept {
    if (cancel != nullptr) {
        [[maybe_unused]] std::unique_ptr<Handle> owned{cancel};
    }
}

// A job's stop_token; a null handle: a token never requested.
[[nodiscard]] inline std::stop_token token_of(const Cancel* cancel) noexcept {
    if (cancel == nullptr) {
        return std::stop_token{};
    }
    return cancel->source.get_token();
}

// A C progress callback; an app's C typedef with the same signature is the same type.
using C_progress = void (*)(void* context, double percent);

// The job's Progress from the C callback and its context; a null callback gives a Progress that does
// nothing. The callback runs on the job's thread.
[[nodiscard]] inline zerox::core::Progress progress_of(C_progress callback, void* context) {
    if (callback == nullptr) {
        return [](double) {};
    }
    return [callback, context](double percent) { callback(context, percent); };
}

}  // namespace zerox::facade