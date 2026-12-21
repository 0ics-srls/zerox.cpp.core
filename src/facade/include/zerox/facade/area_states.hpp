#pragma once

// The per-app slots of the areas' states: the common door's, and it never knows an area's type. A
// state is made by its area at its first use, under the lock — the same object for every thread
// afterwards — and destroyed with the app.

#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <type_traits>
#include <typeindex>
#include <utility>

namespace zerox::facade {

// The state an area keeps for one app (its handles, its caches).
class Area_state {
public:
    Area_state() = default;
    Area_state(const Area_state&) = delete;
    Area_state& operator=(const Area_state&) = delete;
    Area_state(Area_state&&) = delete;
    Area_state& operator=(Area_state&&) = delete;
    virtual ~Area_state() = default;
};

// The states of the areas of one app, keyed by their type.
class Area_states {
public:
    // State derives from Area_state; make() returns std::unique_ptr<State>. A make that throws
    // propagates and stores nothing: the next use makes the state.
    template <class State, class Make>
    [[nodiscard]] State& of(Make make) {
        static_assert(std::is_base_of_v<Area_state, State>, "an area's state derives from Area_state");
        std::scoped_lock lock(m_mutex);
        const std::type_index key(typeid(State));
        auto found = m_states.find(key);
        if (found == m_states.end()) {
            // Made before it is stored: a make that throws leaves the slots as they were.
            std::unique_ptr<State> made = make();
            if (!made) throw std::logic_error("an area's make returned no state");
            found = m_states.emplace(key, std::move(made)).first;
        }
        return *static_cast<State*>(found->second.get());
    }

private:
    std::mutex m_mutex;
    std::map<std::type_index, std::unique_ptr<Area_state>> m_states;
};

}  // namespace zerox::facade