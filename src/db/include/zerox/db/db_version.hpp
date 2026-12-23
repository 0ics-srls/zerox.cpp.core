#pragma once

#include <expected>
#include <filesystem>
#include <optional>

#include <zerox/core/error.hpp>

namespace zerox::db {

// Before the db is opened: a file whose PRAGMA user_version is older than `version` is renamed `<name>-v<its
// version><ext>` in its folder (`-2`, `-3`… when that name is taken), so that a new one is born at its place. It is
// never changed nor deleted. The path it has now; empty when there is no file, when the file was never seeded (0) or
// is at `version`. A newer file, or one another connection has open, is refused with conflict and stays.
[[nodiscard]] std::expected<std::optional<std::filesystem::path>, zerox::core::Error> set_older_aside(
    const std::filesystem::path& file, int version);

}  // namespace zerox::db
