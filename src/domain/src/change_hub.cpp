#include <zerox/domain/change_hub.hpp>

#include <utility>

namespace zerox::domain {

zerox::core::Subscription Change_hub::subscribe(std::function<void(const zerox::core::Change&)> listener) {
    sigslot::scoped_connection connection = m_signal.connect(std::move(listener));
    const std::scoped_lock lock(m_mutex);
    const zerox::core::Subscription token = m_next++;
    m_connections.emplace(token, std::move(connection));
    return token;
}

void Change_hub::unsubscribe(zerox::core::Subscription token) {
    sigslot::scoped_connection gone;
    {
        const std::scoped_lock lock(m_mutex);
        const auto found = m_connections.find(token);
        if (found == m_connections.end()) return;
        gone = std::move(found->second);
        m_connections.erase(found);
    }
    // gone disconnects here, outside the lock: a listener that unsubscribes while it is called is safe.
}

void Change_hub::publish(const zerox::core::Change& change) { m_signal(change); }

}  // namespace zerox::domain
