#include <zerox/db/db_version.hpp>

#include <SQLiteCpp/Database.h>
#include <sqlite3.h>

#include <cstdint>
#include <filesystem>
#include <format>
#include <string>
#include <utility>

#include <zerox/db/sqlite_db.hpp>

namespace zerox::db {
namespace {

std::filesystem::path free_name_beside(const std::filesystem::path& file, std::int64_t version) {
    const std::string stem = std::format("{}-v{}", file.stem().string(), version);
    const std::string extension = file.extension().string();
    auto name = file.parent_path() / (stem + extension);
    for (int next = 2; std::filesystem::exists(name); ++next) {
        name = file.parent_path() / std::format("{}-{}{}", stem, next, extension);
    }
    return name;
}

// The file's version. An older file has its WAL written back into it: the rename moves one file only.
std::int64_t version_written_back(const std::filesystem::path& file, int version) {
    SQLite::Database database(file, SQLite::OPEN_READWRITE, Sqlite_db::busy_timeout_ms);
    const std::int64_t found = database.execAndGet("PRAGMA user_version").getInt64();
    if (found != 0 && found < version) {
        database.exec("PRAGMA wal_checkpoint(TRUNCATE)");
        // Apple's SQLite keeps the WAL also after the last close: not here, where one that stays means the file is in use.
        int keeps_wal = 0;
        database.check(sqlite3_file_control(database.getHandle(), nullptr, SQLITE_FCNTL_PERSIST_WAL, &keeps_wal));
    }
    return found;
}

}  // namespace

std::expected<std::optional<std::filesystem::path>, zerox::core::Error> set_older_aside(
    const std::filesystem::path& file, int version) {
    try {
        if (!std::filesystem::exists(file)) return std::nullopt;
        const std::int64_t found = version_written_back(file, version);
        if (found > version) {
            return std::unexpected(zerox::core::Error{zerox::core::Error_code::conflict, "",
                                                      std::format("{}: version {} is newer than {}", file.string(), found, version)});
        }
        if (found == 0 || found == version) return std::nullopt;
        // The last connection that closes removes the WAL.
        if (std::filesystem::exists(file.string() + "-wal")) {
            return std::unexpected(zerox::core::Error{zerox::core::Error_code::conflict, "",
                                                      file.string() + ": another connection has it open"});
        }
        auto aside = free_name_beside(file, found);
        std::filesystem::rename(file, aside);
        return aside;
    } catch (...) {
        zerox::core::Error error = current_storage_error();
        error.detail = file.string() + ": " + error.detail;
        return std::unexpected(std::move(error));
    }
}

}  // namespace zerox::db
