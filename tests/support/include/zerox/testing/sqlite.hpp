#pragma once

#include <gtest/gtest.h>

#include <filesystem>
#include <memory>

#include <zerox/db/sqlite_db.hpp>

namespace zerox::testing {

// Opens the test db file, failing the test when it cannot. Used only by tests that link zerox_db.
[[nodiscard]] inline std::shared_ptr<db::Sqlite_db> open_db(const std::filesystem::path& file) {
    auto opened = db::Sqlite_db::open(file);
    EXPECT_TRUE(opened.has_value());
    return opened.has_value() ? *opened : nullptr;
}

}  // namespace zerox::testing