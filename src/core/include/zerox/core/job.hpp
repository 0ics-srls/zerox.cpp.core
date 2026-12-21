#pragma once

#include <functional>

namespace zerox::core {

// A job's progress, in percent (0..100), reported by the work as it goes (as .NET's IProgress<double>).
using Progress = std::function<void(double percent)>;

// The shape of a job method of a domain service (a convention, not a type):
//   [[nodiscard]] std::expected<R, Error> work(const Input&, std::stop_token cancel, const Progress& progress);
// It checks `cancel` between its steps and returns Error{Error_code::cancelled, "", "cancelled"} when stopped.

}  // namespace zerox::core