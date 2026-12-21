#pragma once

#include <sigslot/signal.hpp>

#include <functional>
#include <map>
#include <mutex>

#include <zerox/core/changes.hpp>

namespace zerox::domain {

// The real IChanges, on sigslot's signal: a listener may unsubscribe — itself or another — while a
// change is being delivered, and calls may come from more than one thread.
class Change_hub : public zerox::core::IChanges {
public:
    Change_hub() = default;

    [[nodiscard]] zerox::core::Subscription subscribe(std::function<void(const zerox::core::Change&)> listener) override;
    void unsubscribe(zerox::core::Subscription token) override;
    void publish(const zerox::core::Change& change) override;

private:
    sigslot::signal<const zerox::core::Change&> m_signal;
    std::mutex m_mutex;  // guards the tokens; the signal has its own
    std::map<zerox::core::Subscription, sigslot::scoped_connection> m_connections;
    zerox::core::Subscription m_next{1};
};

}  // namespace zerox::domain
