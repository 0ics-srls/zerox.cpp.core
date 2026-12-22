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

# Boost 1.93.0 (BSL-1.0) — the CMake release of Boost, fetched once: Boost.PFR (a struct's members and
# their names), Boost.Asio (the executor of jobs), Boost.DLL (the executable's path), Boost.Process and
# Boost.Nowide (the environment, running a program, paths). One Asio for Boost.Process and the jobs.
# The std::filesystem variants of Process and DLL: no Boost.Filesystem.
# ZEROX_EXTRA_BOOST_LIBRARIES: the Boost libraries only the consumer needs, set before it adds the library, so that
# one Boost serves both. FORCE: a build folder configured before keeps its old list otherwise.
set(ZEROX_EXTRA_BOOST_LIBRARIES "" CACHE STRING "Boost libraries the consumer needs besides the library's own")
set(boost_libraries pfr asio dll process nowide algorithm ${ZEROX_EXTRA_BOOST_LIBRARIES})
set(BOOST_INCLUDE_LIBRARIES "${boost_libraries}" CACHE STRING "" FORCE)
set(BOOST_PROCESS_USE_STD_FS ON CACHE BOOL "")
set(BOOST_DLL_USE_STD_FS ON CACHE BOOL "")
FetchContent_Declare(Boost
    URL https://github.com/boostorg/boost/releases/download/boost-1.93.0/boost-1.93.0-cmake.tar.xz
    URL_HASH SHA256=86e28244650fe9204838a7e74fd08e3a31ba4913cafe9cd9e4da30fa192646e5
    SYSTEM
    EXCLUDE_FROM_ALL
)
# iOS: Boost.Asio links Boost.Context, whose CMake guesses the host's architecture (x86_64, sysv) when
# cross-compiling for iOS; the Apple silicon simulator and the devices are arm64 with the aapcs ABI.
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(BOOST_CONTEXT_ARCHITECTURE "arm64" CACHE STRING "")
    set(BOOST_CONTEXT_ABI "aapcs" CACHE STRING "")
endif()
FetchContent_MakeAvailable(Boost)
# iOS: Boost.Process src/shell.cpp calls wordexp, which iOS does not have, and Boost guards it only for
# OpenBSD and Android; the library never uses boost::process::v2::shell, so its source is removed here.
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    get_target_property(boost_process_sources boost_process SOURCES)
    list(FILTER boost_process_sources EXCLUDE REGEX "shell\\.cpp$")
    set_property(TARGET boost_process PROPERTY SOURCES "${boost_process_sources}")
endif()

# PlatformFolders 4.3.0 (MIT) — the data folder of each system: getDataHome() is macOS
# ~/Library/Application Support, Linux $XDG_DATA_HOME or ~/.local/share, Windows %APPDATA%.
set(PLATFORMFOLDERS_BUILD_TESTING OFF)
set(PLATFORMFOLDERS_ENABLE_INSTALL OFF)
set(PLATFORMFOLDERS_BUILD_SHARED_LIBS OFF)
FetchContent_Declare(platform_folders
    GIT_REPOSITORY https://github.com/sago007/PlatformFolders.git
    GIT_TAG 4.3.0
    GIT_SHALLOW TRUE
    SYSTEM
)
FetchContent_MakeAvailable(platform_folders)

# magic_enum v0.9.8 (MIT) — an enum by its declared name
FetchContent_Declare(magic_enum
    GIT_REPOSITORY https://github.com/Neargye/magic_enum.git
    GIT_TAG v0.9.8
    GIT_SHALLOW TRUE
    SYSTEM
)
FetchContent_MakeAvailable(magic_enum)

# Howard Hinnant's date v3.0.6 (MIT) — the ISO 8601 UTC parse of an instant: date::parse("%FT%TZ"),
# the origin of std::chrono's calendar. Without its timezone library and its tests.
set(BUILD_TZ_LIB OFF)
set(ENABLE_DATE_TESTING OFF)
FetchContent_Declare(date
    GIT_REPOSITORY https://github.com/HowardHinnant/date.git
    GIT_TAG v3.0.6
    GIT_SHALLOW TRUE
    SYSTEM
)
FetchContent_MakeAvailable(date)

if(APPLE)
    # Apple: the SDK's system SQLite. find_package is NOT used: CMake 4.3+ marks its old target
    # name SQLite::SQLite3 deprecated, and SQLiteCpp 3.4.0 links exactly that name — a warning on every
    # configure. The same library is declared here once, under the name SQLiteCpp expects, without the mark.
    find_path(ZEROX_SQLITE3_INCLUDE_DIR sqlite3.h REQUIRED)
    find_library(ZEROX_SQLITE3_LIBRARY NAMES sqlite3 REQUIRED)
    add_library(SQLite::SQLite3 UNKNOWN IMPORTED)
    set_target_properties(SQLite::SQLite3 PROPERTIES
        IMPORTED_LOCATION "${ZEROX_SQLITE3_LIBRARY}"
        INTERFACE_INCLUDE_DIRECTORIES "${ZEROX_SQLITE3_INCLUDE_DIR}")
    set(SQLITECPP_INTERNAL_SQLITE OFF)
else()
    # Every other system: the SQLite SQLiteCpp bundles — it builds and links it and gives its include
    # directory, so nothing is found on the system and none is required.
    set(SQLITECPP_INTERNAL_SQLITE ON)
endif()
set(SQLITECPP_FIND_SQLITE OFF)
# Extension loading is left out on every system (and the library loads none).
set(SQLITE_OMIT_LOAD_EXTENSION ON)

# SQLiteCpp 3.4.0 (MIT) — the C++ wrapper of SQLite: database, statements, RAII transactions.
# Without its own lint, examples and tests.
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
