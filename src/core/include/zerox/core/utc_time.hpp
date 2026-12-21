#pragma once

#include <chrono>

namespace zerox::core {

// An instant, UTC, to the microsecond: what a record stores for "when".
using Utc_time = std::chrono::sys_time<std::chrono::microseconds>;

}  // namespace zerox::core