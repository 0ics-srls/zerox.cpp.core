# zerox.cpp.core

The reusable C++23 core of 0ics: records described beside their struct, stored in SQLite through one generic
repository, changed through one generic service, with the settings, the log, the jobs and the kit of a C door an
app is built on. No app's name and no app's records are in it: an app brings its own.

| Library | What it holds | Depends on |
|---|---|---|
| `zerox::core` | `Describe<T>` and `check<T>`, `Id`, `Error`, `Unit`; the contracts `IRepository<T>`, `ITransactions`, `IChanges`, `IRule<T>`, `IClock`; `Load_options` (the query of a read); `Commit_actions`; `Seed_rows<T...>`; settings; the job's `Progress`; the version | Boost.PFR and Boost.Algorithm (Boost 1.93), magic_enum, nlohmann/json, date |
| `zerox::db` | `Sqlite_db`, `Sqlite_repository<T>`, `Schema<T>`, `Seeder<T...>` | `zerox::core`, SQLiteCpp over the system SQLite |
| `zerox::domain` | `Record_service<T>`, `Change_hub`, `Notices<Args...>` | `zerox::core`, sigslot |
| `zerox::app` | `process_sources`, `read_settings`, `Job_runner`, the JSON-lines log, `System_clock` | `zerox::domain`, spdlog, nlohmann/json, Boost.Asio (Boost 1.93) |
| `zerox::facade` | the kit of a C door: `Area_states`, the per-thread refusal text, the record ⇄ C row conversion, a job's cancellation handle and progress callback | `zerox::core`, Boost.PFR, magic_enum |
| `zerox::testing` | fakes of the contracts, `Temp_dir`, `Manual_clock`, SQLite helpers, sample records | `zerox::core` |

`db` and `domain` are siblings over `core`: neither knows the other, and only the app's composition joins them.

## Requirements

- C++23: macOS (Apple clang 21 or newer), Linux (clang 21+ with libstdc++ 14; `tools/linux/run.sh` gives the
  toolchain in Docker) or the iOS simulator on Apple silicon (Xcode with the iOS SDK, arm64, iOS 17.0 or newer),
  built by the preset `ios-sim`; on a real iPhone the suite passes except the 5 tests that start a program,
  which iOS forbids (docs/testing.md).
- CMake 3.29 or newer, Ninja, clang-tidy (the build runs it on every target: a finding fails the build).
- SQLite of the system on Apple (the Apple SDK), bundled by SQLiteCpp everywhere else.
- The executable's path, the environment and the data folder come from Boost.DLL, Boost.Process and PlatformFolders
  (`<data home>/<process>` — macOS `~/Library/Application Support`, Linux `$XDG_DATA_HOME` or `~/.local/share`,
  Windows `%APPDATA%`). Windows is planned.

Every other dependency is fetched at a fixed version by CMake (`cmake/dependencies.cmake`).

## Use it in a project

As a git submodule pinned to a release tag:

```
git submodule add https://github.com/0ics-srls/zerox.cpp.core.git externals/zerox.cpp.core
git -C externals/zerox.cpp.core checkout v0.1.0
```

```cmake
cmake_minimum_required(VERSION 3.29)
project(my_app LANGUAGES C CXX)
include(GoogleTest)
enable_testing()
add_subdirectory(externals/zerox.cpp.core)

add_library(my_records STATIC src/player.cpp)
target_link_libraries(my_records PUBLIC zerox::core)
zerox_target(my_records)          # the library's lint gate on your target too (optional)
```

`zerox_target` runs clang-tidy with the `.clang-tidy` nearest to the source: a project that uses it needs its own
at its root (start from the library's).

A record, its repository and its service — the whole path of a save:

```cpp
#include <zerox/core/describe.hpp>
#include <zerox/core/rule.hpp>
#include <zerox/db/sqlite_repository.hpp>
#include <zerox/domain/change_hub.hpp>
#include <zerox/domain/record_service.hpp>

namespace my {
struct Player {
    zerox::core::Id id;
    std::string name;
    double skill = 0.5;
};
}  // namespace my

template <>
struct zerox::core::Describe<my::Player> {
    static constexpr std::string_view table = "Player";
    static constexpr std::array fields{
        zerox::core::Field{"Identifier"},
        zerox::core::Field{"Name"},
        zerox::core::Field{"Skill", zerox::core::Unit::fraction, 0.0, 1.0},
    };
    static my::Player standard() { return {}; }
};

int main() try {
    auto db = zerox::db::Sqlite_db::open("players.db");
    auto players = zerox::db::Sqlite_repository<my::Player>::create(*db);   // creates the table
    zerox::domain::Record_service<my::Player> service(*players, *db, std::make_shared<zerox::domain::Change_hub>(),
                                                      std::make_shared<zerox::core::No_rule<my::Player>>());
    auto id = service.save(my::Player{{}, "Anna", 0.7});              // std::expected<Id, Error>
    auto query = zerox::core::parse_load_options<my::Player>(R"({"filter":["name","=","Anna"],"take":10})");
    auto page = service.load(*query);                                // std::expected<Loaded<Player>, Error>
    return id && page ? 0 : 1;
} catch (const std::exception&) {   // a null dependency given to a constructor is a misuse: it throws
    return 2;
}
```

[docs/usage.md](docs/usage.md) walks every piece; [docs/architecture.md](docs/architecture.md) says how they fit
and why.

### CMake options

| Option | Default | What it does |
|---|---|---|
| `ZEROX_CPP_CORE_TESTS` | ON when the library is the project built, OFF as a subdirectory | builds the library's tests |
| `ZEROX_DEV_BENCH` | OFF | fetches Google Benchmark, for `zerox_dev_bench(<file> <libs…>)` |

### CMake helpers

`add_subdirectory` makes these functions available to the project that uses the library:

| Function | What it does |
|---|---|
| `lint_gate(<target>)`, `zerox_target(<target>)` | warnings that find a defect as errors, and clang-tidy, on the target |
| `zerox_unit_test(<file> <libs…>)` | a GoogleTest executable from `<file>.cpp`, its tests labelled `unit` |
| `zerox_integration_test(<file> <libs…>)` | the same, labelled `integration` |
| `zerox_dev_race_test(<file> <libs…>)` | the same, labelled `DEV;race`: a robustness test, run under ThreadSanitizer only |
| `zerox_dev_bench(<file> <libs…>)` | a Google Benchmark program, labelled `DEV;perf` |

## Build and test

From this folder:

```
cmake --preset debug && cmake --build --preset debug
ctest --preset all --stop-on-failure                 # every test but the DEV ones
cmake --preset asan && cmake --build --preset asan && ctest --preset asan --stop-on-failure
cmake --preset tsan && cmake --build --preset tsan && ctest --preset dev-race --stop-on-failure
```

On Linux, through the Docker toolchain (the host's `build/` is untouched; the build tree lives in a volume):

```
tools/linux/run.sh sh -c 'cmake --preset debug && cmake --build --preset debug && ctest --preset all --stop-on-failure && cmake --preset asan && cmake --build --preset asan && ctest --preset asan --stop-on-failure'
```

In the iOS simulator (the tests run through `xcrun simctl spawn booted`, so a simulator must be booted before the
build as well):

```
xcrun simctl bootstatus "iPhone 17 Pro" -b && cmake --preset ios-sim && cmake --build --preset ios-sim && ctest --preset ios-sim --stop-on-failure
```

[docs/testing.md](docs/testing.md) says what each preset runs and the rules the tests follow.

## Versions

[Semantic Versioning](https://semver.org): each release is a tag `v<major>.<minor>.<patch>`, its changes in
[CHANGELOG.md](CHANGELOG.md). There is no CI: a project builds the library from source, as a submodule, and its
own build runs the library's lint gate. Before a release the checks run on the developer's machine — macOS, and
Linux through `tools/linux/run.sh`. The version is written once, in `project()`, and the code reads it as
`zerox::core::version` (`zerox/core/version.hpp`).

## License

[MIT](LICENSE) — Copyright (c) 2026 Ladislav Sopko, 0ics srls.
