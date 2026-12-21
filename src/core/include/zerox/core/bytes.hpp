#pragma once

#include <cstddef>
#include <vector>

namespace zerox::core {

// Raw bytes: an image, a file, any binary data; SQLite's BLOB.
using Bytes = std::vector<std::byte>;

}  // namespace zerox::core