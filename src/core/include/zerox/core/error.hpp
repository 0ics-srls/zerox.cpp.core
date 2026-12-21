#pragma once

#include <string>

namespace zerox::core {

enum class Error_code { invalid, not_found, conflict, storage, cancelled };

struct Error {
    Error_code code{};
    std::string field;
    std::string detail;
};

}  // namespace zerox::core