#pragma once

#include <boost/process/v2/pid.hpp>

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <format>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>

namespace zerox::testing {

// A folder of its own under the system temp dir, removed on destruction; each test works inside one.
// The folder is unique to this process and this instance: ctest runs test programs in parallel, and two
// tests that pick the same name (a typed test's variants do) never share, nor remove, each other's folder.
class Temp_dir {
public:
    explicit Temp_dir(std::string_view name) {
        static std::atomic<std::uint64_t> next{0};
        const std::string unique = std::format("{}-{}-{}", name, boost::process::v2::current_pid(),
                                               next.fetch_add(1));
        m_dir = std::filesystem::temp_directory_path() / "zerox-tests" / unique;
        std::error_code ec;
        std::filesystem::remove_all(m_dir, ec);
        std::filesystem::create_directories(m_dir, ec);
    }

    Temp_dir(const Temp_dir&) = delete;
    Temp_dir& operator=(const Temp_dir&) = delete;
    Temp_dir(Temp_dir&&) = delete;
    Temp_dir& operator=(Temp_dir&&) = delete;

    ~Temp_dir() {
        std::error_code ec;
        std::filesystem::remove_all(m_dir, ec);
    }

    [[nodiscard]] std::filesystem::path path(std::string_view name) const { return m_dir / std::string{name}; }

private:
    std::filesystem::path m_dir;
};

// Reads a whole file into a string: the log lines the tests assert on.
[[nodiscard]] inline std::string read_file(const std::filesystem::path& file) {
    std::ifstream stream(file);
    return std::string{std::istreambuf_iterator<char>{stream}, std::istreambuf_iterator<char>{}};
}

}  // namespace zerox::testing