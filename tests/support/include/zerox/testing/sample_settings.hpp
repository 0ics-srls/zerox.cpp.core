#pragma once

// The settings shape of a sample app: the db and log sections the core knows, plus the app's own
// section. Every member of a section is a field type, its default its initializer.

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

#include <zerox/core/settings.hpp>
#include <zerox/testing/sample_records.hpp>

namespace zerox::testing {

struct Sync_settings {
    std::string server = "localhost";
    std::int64_t port = 8080;
    bool enabled = false;
    double ratio = 0.5;
    std::chrono::milliseconds timeout{250};
    Hand hand = Hand::right;
    std::optional<std::string> label;
};

struct Sample_settings {
    zerox::core::Db_settings db;
    zerox::core::Log_settings log;
    Sync_settings sync;
};

}  // namespace zerox::testing