# Step Plan: 02-linux — zerox.cpp.core builds and passes on Linux: Boost for what the system API did, SQLite bundled outside Apple, a Linux toolchain and CI
**Date:** 2026-12-21

<mission>
## The project
zerox.cpp.core is the reusable C++23 core of 0ics, public at `github.com/0ics-srls/zerox.cpp.core` (MIT, v0.1.0).
This plan is executed from the SimBi repository `/Users/mail0ics.it/dev/simbi-app/`, where the library is the git
submodule **`/Users/mail0ics.it/dev/simbi-app/externals/zerox.cpp.core/`** (checked out on its branch `main`). Every file
this plan names is inside that folder, and **every git command — a block's commit included — runs in that repository**:
`git -C externals/zerox.cpp.core …`. The Memory Bank a block updates is the library's,
`externals/zerox.cpp.core/memory-bank/`. Nothing of SimBi's own files changes.

Today the library builds only on Apple: `src/app/src/bootstrap.cpp` reads the executable's path with
`_NSGetExecutablePath` (`<mach-o/dyld.h>`), the environment with `_NSGetEnviron` (`<crt_externs.h>`), puts the data
folder in `getenv("HOME")/Library/Application Support/<process>`; `tests/support/include/zerox/testing/temp_dir.hpp`
names its folder with `::getpid()` (`<unistd.h>`); `cmake/dependencies.cmake` links the system SQLite found by
`find_path`/`find_library`. The owner's decision (2026-12-21): the library runs on Linux, then Windows; what the
system API did is done by proven libraries — «librerie come boost, zmq possiamo prendere a occhi chiusi» — never by
hand-written `#ifdef` code.

## Decisions (owner 2026-12-21, and the lead's within them)
- **One Boost**, 1.93.0 (2026-12-11), fetched once as Boost's CMake release:
  `URL https://github.com/boostorg/boost/releases/download/boost-1.93.0/boost-1.93.0-cmake.tar.xz`,
  `URL_HASH SHA256=86e28244650fe9204838a7e74fd08e3a31ba4913cafe9cd9e4da30fa192646e5`, `SYSTEM`, `EXCLUDE_FROM_ALL`,
  with `BOOST_INCLUDE_LIBRARIES "pfr;asio;dll;process;nowide"`, `BOOST_PROCESS_USE_STD_FS ON`, `BOOST_DLL_USE_STD_FS ON`
  (std::filesystem, no Boost.Filesystem). Targets: `Boost::pfr`, `Boost::asio`, `Boost::dll`, `Boost::process`,
  `Boost::nowide`. It replaces the standalone Boost.PFR 1.88 fetch (target `boost_pfr`) and the standalone Asio 1.40
  fetch (target `asio`, `ASIO_STANDALONE`): Boost.Process needs Boost.Asio, and one Asio is DRY.
- The executable's path: `boost::dll::program_location(std::error_code&)` (`<boost/dll/runtime_symbol_info.hpp>`).
- The environment: `boost::process::v2::environment::current()` (`<boost/process/v2/environment.hpp>`); each entry's
  `.string()` is the whole `NAME=value`, the form `Settings_sources::environment` holds.
- The data folder: PlatformFolders 4.3.0 (`https://github.com/sago007/PlatformFolders.git`, tag `4.3.0`, MIT), target
  `sago::platform_folders`, `sago::getDataHome()` (macOS `~/Library/Application Support`, Linux `$XDG_DATA_HOME` or
  `~/.local/share`, Windows `%APPDATA%`); `data_dir = getDataHome() / process_name`.
- The process id in tests: `boost::process::v2::current_pid()` (`<boost/process/v2/pid.hpp>`).
- Running a program from a test (the consumers' command-line tests use `popen` today): a `zerox::testing` helper on
  Boost.Process v2.
- SQLite: Apple keeps the SDK's system library exactly as today; every other system uses the SQLite that SQLiteCpp
  bundles (`SQLITECPP_INTERNAL_SQLITE ON`).
- The Linux toolchain is a Docker image in the repository, `tools/linux/Dockerfile` (Ubuntu 24.04, clang 23 with
  libstdc++ 14, clang-tidy 23, CMake from pip, Ninja), run by `tools/linux/run.sh <command…>` on the repository folder,
  its build tree in a Docker volume so `build/` stays the host's. The same image runs in CI. The same presets
  (`debug`, `asan`) build on both systems. ThreadSanitizer stays a macOS DEV run.
- `Job_runner` takes a `boost::asio::any_io_executor`: a change of the public API, recorded in the CHANGELOG by the
  release, not by this plan.

## The tests before this plan
`(cd externals/zerox.cpp.core && ctest --test-dir build/debug -N)` lists **193** (192 without DEV). This plan adds:
bootstrap_test +1 (5), run_program_test 3 (new) → **197** (196 without DEV). No other count changes.

## Shared Capabilities
| Capability (what it does) | Owner (path + symbol) | Consumed by |
|---|---|---|
| Boost, one fetch | `cmake/dependencies.cmake`, targets `Boost::pfr|asio|dll|process|nowide` — NEW, block 01 | zerox_core, zerox_facade, zerox_app, zerox_testing |
| The executable's path | `boost::dll::program_location` — EXISTS (Boost) | bootstrap (block 02) |
| The process's environment | `boost::process::v2::environment::current()` — EXISTS (Boost) | bootstrap (block 02) |
| The data folder | `sago::getDataHome()` — EXISTS (PlatformFolders) | bootstrap (block 02) |
| Run a program from a test | `zerox::testing::run_program` — NEW, block 04 | library tests, consumers' tests |
| The Linux toolchain | `tools/linux/Dockerfile` — EXISTS; `tools/linux/run.sh` — NEW, block 05 | every Linux criterion from block 05, CI |

## Design principles
- KISS: a library call where the system API was; no `#ifdef` written by this plan.
- DRY: one Boost, one Asio; the toolchain image serves the developer and CI.
- SRP: bootstrap gathers the process's layers; the libraries know the systems.
- OCP: Windows is added later without touching bootstrap: Boost and PlatformFolders already cover it.
- LSP: `process_sources` and `read_settings` keep their contracts; only where the data folder is changes per system.
- ISP: `run_program` gives a test what it needs: exit code, standard output, standard error.
- DIP: the library depends on Boost's and PlatformFolders' public API, never on a system header.

## Code rules
- The plan ends with 0 errors and 0 warnings. Nothing is pre-existing: what is problematic is declared in this mission; any other failure met during the execution — a test, a warning, the environment — is fixed in FIX with Protocol D — principles.md 6.1
- GREEN, EXECUTE and FIX: write the code, build it, run the focused tests, and fix what the compiler, the analyzers and the tests report. Do not simulate them in the reasoning: a red build costs seconds, a long reasoning costs minutes — principles.md 7.1
- The mechanism a library provides is used, not rewritten: no system header (`<unistd.h>`, `<mach-o/…>`, `<crt_externs.h>`, `<windows.h>`) in `src/` or `tests/`, no platform `#if` written by this plan — principles.md 1.1, owner 2026-12-21
- Every dependency is pinned (tag or URL + SHA256) and SYSTEM — overlays/cpp/language.md §5
- C++23; types `Leading_upper_snake_case`; functions, variables, enumerators `snake_case`; private members `m_` — overlays/cpp/language.md §1
- A value with a meaning is a named constant with one home — code-principles.md 3.6
- Errors are values: `std::expected<…, zerox::core::Error>`; an `std::error_code` from a library becomes an `Error` with its message — principles.md 4.1
- No test is weakened, renamed or removed; no test asserts on time, sleeps, or waits on a timeout — testing-principles.md 1.1, owner 2026-12-20
- The library names no app: `grep -rni "simbi" externals/zerox.cpp.core/src externals/zerox.cpp.core/tests externals/zerox.cpp.core/cmake` finds nothing — owner 2026-12-21

## Commands
Every command runs from the repository root; one that needs another folder runs in a subshell — `(cd web && npm test)` — so the next one still starts from the root.
- macOS gate: `(cd externals/zerox.cpp.core && cmake --preset debug && cmake --build --preset debug)` · `(cd externals/zerox.cpp.core && ast-grep scan --globs '!externals/**')` → exit 0
- macOS tests: `(cd externals/zerox.cpp.core && ctest --preset all --stop-on-failure)`
- macOS sanitizers: `(cd externals/zerox.cpp.core && cmake --preset asan && cmake --build --preset asan && ctest --preset asan --stop-on-failure)`
- Linux (from block 05): `(cd externals/zerox.cpp.core && tools/linux/run.sh sh -c 'cmake --preset debug && cmake --build --preset debug && ctest --preset all --stop-on-failure && cmake --preset asan && cmake --build --preset asan && ctest --preset asan --stop-on-failure')`
- Fast regression: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset unit --stop-on-failure)`
No criterion needs a running service.
</mission>

<block id="01-one-boost">
## Step 1: Fetch Boost Once and Take PFR and Asio From It

<intro>
No precondition. Today `cmake/dependencies.cmake` fetches Boost.PFR 1.88 by git (an INTERFACE target `boost_pfr` with its
include dir) and Asio 1.40 standalone (INTERFACE target `asio`, definitions `ASIO_STANDALONE ASIO_NO_DEPRECATED`).
`zerox_core` and `zerox_facade` link `boost_pfr`; `zerox_app` links `asio`; `src/app/include/zerox/app/job_runner.hpp`
includes `<asio.hpp>` and uses `asio::any_io_executor`, `asio::post`; `tests/integration/app/job_runner_test.cpp` uses
`asio::io_context`. Files: cmake/dependencies.cmake, src/core/CMakeLists.txt, src/facade/CMakeLists.txt,
src/app/CMakeLists.txt, src/app/include/zerox/app/job_runner.hpp, tests/integration/app/job_runner_test.cpp, README.md and
docs/usage.md (their Asio lines).
</intro>

<actions>
- action: cmake/dependencies.cmake: replace the Boost.PFR and the Asio fetches with one `FetchContent_Declare(Boost URL … URL_HASH SHA256=… SYSTEM EXCLUDE_FROM_ALL)` + `FetchContent_MakeAvailable(Boost)` with the URL, hash, `BOOST_INCLUDE_LIBRARIES "pfr;asio;dll;process;nowide"`, `BOOST_PROCESS_USE_STD_FS ON` and `BOOST_DLL_USE_STD_FS ON` of the mission (set as cache variables before the declaration), and a comment in the file's style (what it is, the license BSL-1.0, what the library takes from it).
- action: `zerox_core` and `zerox_facade` link `Boost::pfr` instead of `boost_pfr`; `zerox_app` links `Boost::asio` instead of `asio`.
- action: job_runner.hpp includes `<boost/asio.hpp>` and uses `boost::asio::any_io_executor` and `boost::asio::post`; job_runner_test.cpp includes `<boost/asio.hpp>` and uses `boost::asio::io_context`; the assertions stay.
- action: README.md and docs/usage.md: the Asio dependency is Boost.Asio (Boost 1.93); the jobs example includes `<boost/asio.hpp>` and uses `boost::asio::thread_pool` (the line about `<asio/thread_pool.hpp>` missing `<exception>` goes); the PFR row says Boost.PFR (Boost 1.93).
</actions>

If an action or a criterion fails, the cause is found with Protocol D — `/Users/mail0ics.it/.claude/plugins/cache/ai-agent/dev/2.32.19/commands/mind-sets/debug-protocol.md`, read in full — before any change.

<success>
- [ ] `grep -rn "boost_pfr\|ASIO_STANDALONE\|asio-1-40\|<asio.hpp>\|[^:]asio::" externals/zerox.cpp.core/cmake externals/zerox.cpp.core/src externals/zerox.cpp.core/tests externals/zerox.cpp.core/docs externals/zerox.cpp.core/README.md` finds nothing
- [ ] Gate: `(cd externals/zerox.cpp.core && cmake --preset debug && cmake --build --preset debug)` · `(cd externals/zerox.cpp.core && ast-grep scan --globs '!externals/**')` → exit 0
- [ ] Block tests: `(cd externals/zerox.cpp.core && ctest --preset all --stop-on-failure)` → all pass, 192
- [ ] Regression: `(cd externals/zerox.cpp.core && cmake --preset asan && cmake --build --preset asan && ctest --preset asan --stop-on-failure)` → all pass
</success>
</block>

<block id="02-bootstrap-through-libraries">
## Step 2: The Bootstrap Reads the Process Through Boost and PlatformFolders

<intro>
Precondition: 01 (Boost::dll, Boost::process, Boost::nowide exist). Today src/app/src/bootstrap.cpp includes
`<crt_externs.h>`, `<mach-o/dyld.h>`, `<limits.h>`, has `executable_path()` on `_NSGetExecutablePath` with a `PATH_MAX`
buffer, reads `std::getenv("HOME")` (null → `Error{storage, "", "HOME not set"}`), builds `data_dir` as
`HOME/Library/Application Support/<process>`, and copies `*_NSGetEnviron()` into `sources.environment`.
src/app/include/zerox/app/bootstrap.hpp's comment says `data_dir = $HOME/Library/Application Support/<process-name>`.
tests/integration/app/bootstrap_test.cpp (4 tests) asserts `data_dir.ends_with("Library/Application Support/bootstrap_test")`.
Files: cmake/dependencies.cmake, src/app/CMakeLists.txt, src/app/src/bootstrap.cpp, src/app/include/zerox/app/bootstrap.hpp,
tests/integration/app/bootstrap_test.cpp, tests/integration/app/CMakeLists.txt.
</intro>

<actions>
- action: cmake/dependencies.cmake: fetch PlatformFolders 4.3.0 by git tag, SYSTEM, with `PLATFORMFOLDERS_BUILD_TESTING OFF`, `PLATFORMFOLDERS_ENABLE_INSTALL OFF`, `PLATFORMFOLDERS_BUILD_SHARED_LIBS OFF`, and its comment (MIT, the data folder of each system).
- action: zerox_app links PRIVATE `Boost::dll`, `Boost::process`, `sago::platform_folders`.
- action: bootstrap.cpp: the executable's path is `boost::dll::program_location(error)`; an error → `Error{storage, "", "executable path unreadable: <error.message()>"}`. `data_dir = (std::filesystem::path(sago::getDataHome()) / process_name).string()`. The environment is every entry of `boost::process::v2::environment::current()`, as `entry.string()`. The system headers, `PATH_MAX` and `getenv("HOME")` go.
- action: bootstrap.hpp: the comment says where the data folder is through PlatformFolders: `<data home>/<process-name>` — macOS `~/Library/Application Support`, Linux `$XDG_DATA_HOME` or `~/.local/share`, Windows `%APPDATA%`.
- action: bootstrap_test: `ProcessSourcesNameTheProcessAfterItsExecutable` asserts `data_dir == (std::filesystem::path(sago::getDataHome()) / "bootstrap_test").string()` instead of the Apple suffix; a new test `TheEnvironmentLayerReadsTheProcesssVariables` sets `BOOTSTRAP_TEST_LOG__LEVEL=debug` with `boost::nowide::setenv` (`<boost/nowide/cstdlib.hpp>`) and asserts `process_sources` holds the entry `"BOOTSTRAP_TEST_LOG__LEVEL=debug"` and `read_settings` gives `Log_level::debug`. The test links `sago::platform_folders` and `Boost::nowide`.
</actions>

If an action or a criterion fails, the cause is found with Protocol D — `/Users/mail0ics.it/.claude/plugins/cache/ai-agent/dev/2.32.19/commands/mind-sets/debug-protocol.md`, read in full — before any change.

<success>
- [ ] `grep -rn "crt_externs\|mach-o\|_NSGet\|PATH_MAX\|getenv(\"HOME\")\|Library/Application Support/bootstrap_test" externals/zerox.cpp.core/src externals/zerox.cpp.core/tests` finds nothing
- [ ] Gate: `(cd externals/zerox.cpp.core && cmake --preset debug && cmake --build --preset debug)` · `(cd externals/zerox.cpp.core && ast-grep scan --globs '!externals/**')` → exit 0
- [ ] Block tests: `(cd externals/zerox.cpp.core && ctest --preset all --stop-on-failure -R '^bootstrap_test\.')` → 5 pass
- [ ] Regression: `(cd externals/zerox.cpp.core && ctest --preset all --stop-on-failure)` → all pass, 193
</success>
</block>

<block id="03-sqlite-bundled-outside-apple">
## Step 3: SQLite From the System on Apple, Bundled by SQLiteCpp Elsewhere

<intro>
Precondition: none of this plan's. Today cmake/dependencies.cmake always declares an imported `SQLite::SQLite3` from
`find_path(ZEROX_SQLITE3_INCLUDE_DIR sqlite3.h REQUIRED)` and `find_library(ZEROX_SQLITE3_LIBRARY NAMES sqlite3 REQUIRED)`,
and builds SQLiteCpp 3.4.0 with `SQLITECPP_INTERNAL_SQLITE OFF`, `SQLITECPP_FIND_SQLITE OFF`,
`SQLITE_OMIT_LOAD_EXTENSION ON`. `src/db/include/zerox/db/sqlite_repository.hpp` includes `<sqlite3.h>` for the
extended result codes. File: cmake/dependencies.cmake.
</intro>

<actions>
- action: cmake/dependencies.cmake: `if(APPLE)` → the imported `SQLite::SQLite3` and `SQLITECPP_INTERNAL_SQLITE OFF` exactly as today; `else()` → `SQLITECPP_INTERNAL_SQLITE ON` (SQLiteCpp builds and links its bundled SQLite, and gives its include directory) and no find. `SQLITE_OMIT_LOAD_EXTENSION ON` on both. The comment says why each.
</actions>

If an action or a criterion fails, the cause is found with Protocol D — `/Users/mail0ics.it/.claude/plugins/cache/ai-agent/dev/2.32.19/commands/mind-sets/debug-protocol.md`, read in full — before any change.

<success>
- [ ] On macOS the db still links the system SQLite: `(cd externals/zerox.cpp.core && grep -c "libsqlite3" build/debug/build.ninja)` ≥ 1 after the gate
- [ ] Gate: `(cd externals/zerox.cpp.core && cmake --preset debug && cmake --build --preset debug)` · `(cd externals/zerox.cpp.core && ast-grep scan --globs '!externals/**')` → exit 0
- [ ] Block tests: `(cd externals/zerox.cpp.core && ctest --preset all --stop-on-failure -R '^sqlite_')` → all pass
- [ ] Regression: `(cd externals/zerox.cpp.core && ctest --preset all --stop-on-failure)` → all pass, 193
</success>
</block>

<block id="04-testing-without-system-headers">
## Step 4: The Test Kit Without System Headers, and a Program Runner for Command-Line Tests

<intro>
Precondition: 01. Today tests/support/include/zerox/testing/temp_dir.hpp includes `<unistd.h>` for `::getpid()`;
`zerox_testing` (tests/support/CMakeLists.txt, INTERFACE, alias `zerox::testing`) links `zerox::core`. A consumer's
command-line tests run its program through `popen` and a shell. Files: tests/support/CMakeLists.txt,
tests/support/include/zerox/testing/temp_dir.hpp, tests/support/include/zerox/testing/run_program.hpp (new),
tests/integration/testing/{CMakeLists.txt, run_program_test.cpp, program_echo.cpp} (new), tests/integration/CMakeLists.txt.
</intro>

<actions>
- action: temp_dir.hpp: the unique name uses `boost::process::v2::current_pid()` (`<boost/process/v2/pid.hpp>`); `<unistd.h>` goes. `zerox_testing` links INTERFACE `Boost::process`.
- action: Create run_program.hpp in namespace `zerox::testing`: `struct Program_result { int exit_code = -1; std::string out; std::string err; };` and `[[nodiscard]] Program_result run_program(const std::filesystem::path& program, const std::vector<std::string>& arguments, const std::vector<std::string>& extra_environment = {});` — runs the program with Boost.Process v2 (`boost::process::v2::process` on a `boost::asio::io_context`, `process_stdio` with two `boost::asio::readable_pipe`s, `process_environment` = the entries of `environment::current()` followed by `extra_environment`, each "NAME=value"), reads standard output and standard error to their end concurrently (both reads started before the context runs: a full pipe must not block the other), waits, and returns the exit code. No shell.
- action: tests/integration/testing/program_echo.cpp: a program with a `main` that writes each argument after the first on its own line to standard output, writes the value of the variable `ZEROX_ECHO_ERR` (when set, through `boost::nowide::getenv`) to standard error, and returns the first argument as its exit code. CMakeLists: `add_executable(program_echo program_echo.cpp)` + `zerox_target(program_echo)` + Boost::nowide; `zerox_integration_test(run_program_test zerox::testing)` with `target_compile_definitions(run_program_test PRIVATE ZEROX_PROGRAM_ECHO="$<TARGET_FILE:program_echo>")` and `add_dependencies(run_program_test program_echo)`; tests/integration/CMakeLists.txt adds the folder.
- action: run_program_test.cpp, three tests: `RunsTheProgramWithItsArgumentsAndReadsItsOutput` (arguments `0 a b` → exit 0, out `"a\nb\n"`, err empty); `PassesTheEnvironmentItIsGiven` (extra `ZEROX_ECHO_ERR=from-env` → err `"from-env"`); `ReturnsTheProgramsExitCode` (first argument `3` → exit 3).
</actions>

If an action or a criterion fails, the cause is found with Protocol D — `/Users/mail0ics.it/.claude/plugins/cache/ai-agent/dev/2.32.19/commands/mind-sets/debug-protocol.md`, read in full — before any change.

<success>
- [ ] `grep -rn "unistd\|getpid\|popen" externals/zerox.cpp.core/src externals/zerox.cpp.core/tests` finds nothing
- [ ] Gate: `(cd externals/zerox.cpp.core && cmake --preset debug && cmake --build --preset debug)` · `(cd externals/zerox.cpp.core && ast-grep scan --globs '!externals/**')` → exit 0
- [ ] Block tests: `(cd externals/zerox.cpp.core && ctest --preset all --stop-on-failure -R '^run_program_test\.')` → 3 pass
- [ ] Regression: `(cd externals/zerox.cpp.core && ctest --preset all --stop-on-failure)` → all pass, 196; `ctest --test-dir build/debug -N` lists 197
</success>
</block>

<block id="05-linux-toolchain-and-ci">
## Step 5: A Linux Toolchain in the Repository, the Whole Suite on Linux, and Linux in CI

<intro>
Preconditions: 01-04 (no Apple API left). Today tools/linux/Dockerfile exists (the Linux toolchain image, not yet run by anything) and `.github/workflows/ci.yml` has one
job, `macos`. Docker runs on this Mac (Ubuntu 24.04 engine, aarch64). Files: tools/linux/run.sh (new), .github/workflows/ci.yml, README.md (Requirements, Build and test), docs/testing.md.
</intro>

<actions>
- action: Leave tools/linux/Dockerfile unchanged — the lead wrote and tried it (Ubuntu 24.04, clang 23.1.8 and clang-tidy 23, the version macOS's Homebrew clang-tidy has, so both systems give the same findings; CMake, Ninja; the whole suite passes there); it is used as it is. A test is never weakened to quiet an analyzer: a finding on one system only is a version difference of the toolchain.
- action: Create tools/linux/run.sh (executable, `#!/usr/bin/env bash`, `set -euo pipefail`): builds the image `zerox-cpp-core-linux` from tools/linux quietly, then `docker run --rm` with the repository folder mounted at /src, the named volume `zerox-cpp-core-linux-build` mounted at /src/build (the host's build/ is never touched), workdir /src, and runs the arguments it was given. A comment says what it is for and that the build tree lives in the volume.
- action: .github/workflows/ci.yml: a second job `linux` on `ubuntu-24.04`: checkout, then `tools/linux/run.sh sh -c 'cmake --preset debug && cmake --build --preset debug && ctest --preset all --stop-on-failure && cmake --preset asan && cmake --build --preset asan && ctest --preset asan --stop-on-failure'`. The header comment names both systems.
- action: README.md: Requirements says macOS (Apple clang 21+) or Linux (clang 21+ with libstdc++ 14; `tools/linux/run.sh` gives the toolchain in Docker), SQLite of the system on Apple and bundled elsewhere; Build and test shows the Linux line. docs/testing.md: a section "On Linux" with the run.sh command, and that ThreadSanitizer runs on macOS.
</actions>

If an action or a criterion fails, the cause is found with Protocol D — `/Users/mail0ics.it/.claude/plugins/cache/ai-agent/dev/2.32.19/commands/mind-sets/debug-protocol.md`, read in full — before any change.

<success>
- [ ] Linux: `(cd externals/zerox.cpp.core && tools/linux/run.sh sh -c 'cmake --preset debug && cmake --build --preset debug && ctest --preset all --stop-on-failure && cmake --preset asan && cmake --build --preset asan && ctest --preset asan --stop-on-failure')` → exit 0, 0 warnings in the build output, 196 tests pass twice
- [ ] The host's build tree is still macOS's after the Linux run: `grep -c 'CMAKE_CACHEFILE_DIR:INTERNAL=/Users/' externals/zerox.cpp.core/build/debug/CMakeCache.txt` ≥ 1, and `docker volume ls` lists `zerox-cpp-core-linux-build`
- [ ] `ruby -e 'require "yaml"; YAML.load_file("externals/zerox.cpp.core/.github/workflows/ci.yml")'` → exit 0, and the file has the jobs `macos` and `linux`
- [ ] Gate: `(cd externals/zerox.cpp.core && cmake --preset debug && cmake --build --preset debug)` · `(cd externals/zerox.cpp.core && ast-grep scan --globs '!externals/**')` → exit 0
- [ ] Block tests: `(cd externals/zerox.cpp.core && ctest --preset all --stop-on-failure)` → all pass, 196
- [ ] Regression: `(cd externals/zerox.cpp.core && cmake --preset asan && cmake --build --preset asan && ctest --preset asan --stop-on-failure)` → all pass
</success>
</block>

## Execution Order
01-one-boost                          → no dependencies
02-bootstrap-through-libraries        → depends on 01
03-sqlite-bundled-outside-apple       → no dependencies
04-testing-without-system-headers     → depends on 01
05-linux-toolchain-and-ci             → depends on 01, 02, 03, 04
