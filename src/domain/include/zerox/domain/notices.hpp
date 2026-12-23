#pragma once

#include <sigslot/signal.hpp>

#include <functional>
#include <mutex>
#include <utility>

#include <zerox/core/changes.hpp>

namespace zerox::domain {

// The listeners of a service that gives notices of its own. A delivery and an unsubscribe exclude each other:
// when unsubscribe returns, no call of that listener is running and none will start, so its owner may be
// destroyed. A listener may unsubscribe, itself or another, and may cause another notice, while it is called.
// The service notifies with its own lock free; a listener must not wait for another thread that notifies.
template <class... Args>
class Notices {
public:
    using Listener = std::function<void(Args...)>;

    [[nodiscard]] zerox::core::Subscription subscribe(Listener listener) {
        const std::scoped_lock lock(m_mutex);
        const zerox::core::Subscription token = ++m_last;
        m_signal.connect(std::move(listener), static_cast<sigslot::group_id>(token));
        return token;
    }

    // A token that is not there is ignored.
    void unsubscribe(zerox::core::Subscription token) {
        const std::scoped_lock lock(m_mutex);
        m_signal.disconnect(static_cast<sigslot::group_id>(token));
    }

    void notify(Args... args) {
        const std::scoped_lock lock(m_mutex);
        m_signal(args...);
    }

private:
    std::recursive_mutex m_mutex;  // recursive: a listener may come back while it is called
    sigslot::signal<Args...> m_signal;
    zerox::core::Subscription m_last{0};
};

}  // namespace zerox::domain
