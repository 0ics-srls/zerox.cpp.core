# Every dependency with its version, all SYSTEM: their headers are neither warned about nor analysed.
# Nothing is written by hand that one of these already does well.
include(FetchContent)

# GoogleTest v1.17.0 (BSD-3) — the tests
FetchContent_Declare(googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.17.0
    GIT_SHALLOW TRUE
    SYSTEM
)
set(INSTALL_GTEST OFF)
FetchContent_MakeAvailable(googletest)
# GoogleTest's own sources convert char8_t to char32_t on purpose (gtest-printers.h, PrintTo): the
# compiler's note about it is GoogleTest's, not the project's, and is silenced only on its targets.
foreach(gtest_target gtest gtest_main gmock gmock_main)
    target_compile_options(${gtest_target} PRIVATE $<$<CXX_COMPILER_ID:Clang,AppleClang>:-Wno-character-conversion>)
endforeach()

# Boost.PFR boost-1.88.0 (BSL-1.0) — a struct's members and their names.
# SOURCE_SUBDIR no-cmake so its own CMakeLists is NOT added.
FetchContent_Declare(boost_pfr
    GIT_REPOSITORY https://github.com/boostorg/pfr.git
    GIT_TAG boost-1.88.0
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR no-cmake
)
FetchContent_MakeAvailable(boost_pfr)
add_library(boost_pfr INTERFACE)
target_include_directories(boost_pfr SYSTEM INTERFACE ${boost_pfr_SOURCE_DIR}/include)

# magic_enum v0.9.8 (MIT) — an enum by its declared name
FetchContent_Declare(magic_enum
    GIT_REPOSITORY https://github.com/Neargye/magic_enum.git
    GIT_TAG v0.9.8
    GIT_SHALLOW TRUE
    SYSTEM
)
FetchContent_MakeAvailable(magic_enum)

# SQLite: the Apple SDK's system library. find_package is NOT used: CMake 4.3+ marks its old target
# name SQLite::SQLite3 deprecated, and SQLiteCpp 3.4.0 links exactly that name — a warning on every
# configure. The same library is declared here once, under the name SQLiteCpp expects, without the mark.
find_path(ZEROX_SQLITE3_INCLUDE_DIR sqlite3.h REQUIRED)
find_library(ZEROX_SQLITE3_LIBRARY NAMES sqlite3 REQUIRED)
add_library(SQLite::SQLite3 UNKNOWN IMPORTED)
set_target_properties(SQLite::SQLite3 PROPERTIES
    IMPORTED_LOCATION "${ZEROX_SQLITE3_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${ZEROX_SQLITE3_INCLUDE_DIR}")

# SQLiteCpp 3.4.0 (MIT) — the C++ wrapper of SQLite: database, statements, RAII transactions.
# On the system SQLite declared above, without its own lint, examples and tests.
set(SQLITECPP_INTERNAL_SQLITE OFF)
set(SQLITECPP_FIND_SQLITE OFF)
# The Apple SDK's SQLite has no extension loading (and the nucleus loads none).
set(SQLITE_OMIT_LOAD_EXTENSION ON)
set(SQLITECPP_RUN_CPPLINT OFF)
set(SQLITECPP_RUN_CPPCHECK OFF)
set(SQLITECPP_BUILD_EXAMPLES OFF)
set(SQLITECPP_BUILD_TESTS OFF)
set(SQLITECPP_INCLUDE_SCRIPT OFF)
FetchContent_Declare(SQLiteCpp
    GIT_REPOSITORY https://github.com/SRombauts/SQLiteCpp.git
    GIT_TAG 3.4.0
    GIT_SHALLOW TRUE
    SYSTEM
)
FetchContent_MakeAvailable(SQLiteCpp)

# nlohmann/json v3.12.0 (MIT) — the JSON object of a log line
FetchContent_Declare(nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.12.0
    GIT_SHALLOW TRUE
    SYSTEM
)
FetchContent_MakeAvailable(nlohmann_json)

# spdlog v1.17.0 (MIT) — the log file: sink, levels, flush. On std::format, without its bundled fmt.
set(SPDLOG_USE_STD_FORMAT ON)
FetchContent_Declare(spdlog
    GIT_REPOSITORY https://github.com/gabime/spdlog.git
    GIT_TAG v1.17.0
    GIT_SHALLOW TRUE
    SYSTEM
)
FetchContent_MakeAvailable(spdlog)

# sigslot v1.2.3 (MIT) — the change notices: signal, connections, disconnect during emission, thread-safe
FetchContent_Declare(sigslot
    GIT_REPOSITORY https://github.com/palacaze/sigslot.git
    GIT_TAG v1.2.3
    GIT_SHALLOW TRUE
    SYSTEM
)
FetchContent_MakeAvailable(sigslot)

# Asio 1.40.0 standalone (BSL-1.0) — the executor of jobs: thread_pool, io_context, post, any_io_executor.
FetchContent_Declare(asio
    GIT_REPOSITORY https://github.com/chriskohlhoff/asio.git
    GIT_TAG asio-1-40-0
    GIT_SHALLOW TRUE
    SYSTEM
)
FetchContent_MakeAvailable(asio)
add_library(asio INTERFACE)
target_include_directories(asio SYSTEM INTERFACE ${asio_SOURCE_DIR}/asio/include)
target_compile_definitions(asio INTERFACE ASIO_STANDALONE ASIO_NO_DEPRECATED)

# Google Benchmark v1.9.5 (Apache-2.0) — the DEV benchmarks: they measure and report, nothing asserts on time.
# Fetched only when ZEROX_DEV_BENCH is on (the bench preset): the other builds do not carry it.
option(ZEROX_DEV_BENCH "Build the DEV benchmarks with Google Benchmark" OFF)
if(ZEROX_DEV_BENCH)
    set(BENCHMARK_ENABLE_TESTING OFF)
    set(BENCHMARK_ENABLE_GTEST_TESTS OFF)
    set(BENCHMARK_ENABLE_INSTALL OFF)
    set(BENCHMARK_INSTALL_DOCS OFF)
    set(BENCHMARK_ENABLE_WERROR OFF)
    FetchContent_Declare(benchmark
        GIT_REPOSITORY https://github.com/google/benchmark.git
        GIT_TAG v1.9.5
        GIT_SHALLOW TRUE
        SYSTEM
    )
    FetchContent_MakeAvailable(benchmark)
endif()
