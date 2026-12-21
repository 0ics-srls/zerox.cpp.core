#include <zerox/app/system_clock.hpp>

#include <chrono>

namespace zerox::app {

std::chrono::system_clock::time_point System_clock::utc_now() const { return std::chrono::system_clock::now(); }

std::chrono::steady_clock::time_point System_clock::timestamp() const { return std::chrono::steady_clock::now(); }

}  // namespace zerox::app