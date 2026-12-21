# Step Plan: 05-ios-simulator — zerox.cpp.core builds for the iOS simulator and passes its whole suite there
**Date:** 2026-12-22

<mission>
## The project
zerox.cpp.core is the reusable C++23 core of 0ics, public at `github.com/0ics-srls/zerox.cpp.core` (MIT). This plan
is executed from the SimBi repository `/Users/mail0ics.it/dev/simbi-app/`, where the library is the git submodule
**`/Users/mail0ics.it/dev/simbi-app/externals/zerox.cpp.core/`**, checked out on its branch `develop`. Every file this
plan names is inside that folder, and **every git command — a block's commit included — runs in that repository**:
`git -C externals/zerox.cpp.core …`. The Memory Bank a block updates is the library's,
`externals/zerox.cpp.core/memory-bank/`. Nothing of SimBi's own files changes.

The library builds and passes on macOS and on Linux. SimBi, its first consumer, is an iPhone app, so the library
must build for iOS and its tests must pass there. A trial build by the lead (2026-12-22, outside the repository)
found exactly two failures, both inside Boost 1.93.0, and nothing else:

1. **Boost.Context picks the x86_64 assembly.** Boost.Asio's CMake links `Boost::context` (the library uses no
   context itself), and Boost.Context's CMake guesses its architecture from the host when cross-compiling for iOS:
   the cache holds `BOOST_CONTEXT_ARCHITECTURE=x86_64`, `BOOST_CONTEXT_ABI=sysv`, and
   `src/asm/*_x86_64_sysv_macho_gas.S` fail with `error: unknown token in expression`. Setting
   `BOOST_CONTEXT_ARCHITECTURE=arm64` and `BOOST_CONTEXT_ABI=aapcs` before Boost is made available fixes it.
2. **Boost.Process `src/shell.cpp` calls `wordexp`/`wordfree`**, which the iOS SDK marks unavailable:
   `error: 'wordexp' is unavailable: not available on iOS`. Boost guards the call for OpenBSD and Android only — a
   known Boost defect (conan-center-index issue 25628). The library never uses `boost::process::v2::shell`; it uses
   `environment::current()` (bootstrap), `current_pid()` (Temp_dir) and `process` (run_program). Removing
   `shell.cpp` from the sources of the target `boost_process` when building for iOS fixes it, without touching
   Boost's files.

With both, the trial built with 0 warnings and `ctest` passed **273/273** (every test except DEV) in the simulator
"iPhone 17 Pro" (iOS 27.2, arm64), the test executables running through `xcrun simctl spawn booted` as CMake's
`CMAKE_CROSSCOMPILING_EMULATOR`.

## Decisions (owner 2026-12-22, and the lead's within them)
- iOS is built through **one configure preset `ios-sim`**: generator Ninja, `binaryDir` `${sourceDir}/build/ios-sim`,
  cache variables `CMAKE_BUILD_TYPE=Debug`, `CMAKE_SYSTEM_NAME=iOS`, `CMAKE_OSX_SYSROOT=iphonesimulator`,
  `CMAKE_OSX_ARCHITECTURES=arm64`, `CMAKE_OSX_DEPLOYMENT_TARGET=17.0`, and `CMAKE_CROSSCOMPILING_EMULATOR` set to the
  CMake list `xcrun;simctl;spawn;booted`. A build preset `ios-sim` and a test preset `ios-sim` (every test except the
  label `DEV`, output on failure, jobs 0, `noTestsAction` error — the same shape as the test preset `all`).
- Only the arm64 simulator (Apple silicon). A real device needs code signing: not in this plan.
- The two Boost fixes live in `cmake/dependencies.cmake`, inside `if(CMAKE_SYSTEM_NAME STREQUAL "iOS")`, so macOS
  and Linux configure exactly as before. They are CMake settings of a dependency, not code: no `#if` is written in
  `src/` or `tests/`.
- A simulator must be booted before the `ios-sim` build, because `gtest_discover_tests` runs each test executable
  after it is linked, through the emulator, to list its tests. The commands below boot "iPhone 17 Pro" with
  `xcrun simctl bootstatus "iPhone 17 Pro" -b`, which waits until it is booted and exits 0 when it already is.

## The tests before this plan
`(cd externals/zerox.cpp.core && ctest --test-dir build/debug -N)` lists **274** (273 without DEV). This plan adds
no test and removes none: the same 273 run in the simulator.

## Shared Capabilities
| Capability (what it does) | Owner (path + symbol) | Consumed by |
|---|---|---|
| Boost, one fetch | `cmake/dependencies.cmake`, `FetchContent_MakeAvailable(Boost)` — EXISTS | every target; blocks 01, 02 |
| The iOS simulator build | `CMakePresets.json`, configure and build preset `ios-sim` — NEW, block 01 | block 02 |
| Running a test executable in the simulator | `CMAKE_CROSSCOMPILING_EMULATOR` `xcrun;simctl;spawn;booted` — EXISTS (CMake, Xcode) | `gtest_discover_tests` in `cmake/zerox.cmake`, ctest |

## Design principles
- KISS: two CMake settings for Boost and one preset; no wrapper script, no toolchain file.
- DRY: one Boost fetch for every system; the iOS presets inherit nothing they would repeat badly — they state their
  own cache variables, the test preset has the shape of `all`.
- SRP: `cmake/dependencies.cmake` knows the dependencies and their per-system settings; the presets know the builds.
- OCP: a later device preset is one more configure preset; `dependencies.cmake` already keys on `iOS`, not on the
  simulator.
- LSP: no code changes; every public contract stays as it is.
- ISP: nothing in the public API changes.
- DIP: the library still depends on Boost's public targets; the fix removes a Boost source the library never calls.

## Code rules
- The plan ends with 0 errors and 0 warnings. Nothing is pre-existing: what is problematic is declared in this mission; any other failure met during the execution — a test, a warning, the environment — is fixed in FIX with Protocol D — principles.md 6.1
- GREEN, EXECUTE and FIX: write the code, build it, run the focused tests, and fix what the compiler, the analyzers and the tests report. Do not simulate them in the reasoning: a red build costs seconds, a long reasoning costs minutes — principles.md 7.1
- The mechanism a library provides is used, not rewritten: no system header and no platform `#if` in `src/` or `tests/`; Boost's own files are never edited — principles.md 1.1, owner 2026-12-21
- Every dependency stays pinned (tag or URL + SHA256) and SYSTEM — overlays/cpp/language.md §5
- No test is weakened, renamed, removed or skipped on iOS; no test asserts on time, sleeps, or waits on a timeout — testing-principles.md 1.1, owner 2026-12-20
- The library names no app: `grep -rni "simbi" externals/zerox.cpp.core/src externals/zerox.cpp.core/tests externals/zerox.cpp.core/cmake externals/zerox.cpp.core/CMakePresets.json` finds nothing — owner 2026-12-21

## Commands
Every command runs from the repository root; one that needs another folder runs in a subshell — `(cd web && npm test)` — so the next one still starts from the root.
- macOS gate: `(cd externals/zerox.cpp.core && cmake --preset debug && cmake --build --preset debug)` · `(cd externals/zerox.cpp.core && ast-grep scan --globs '!externals/**' --globs '!**/*.pb.cc' --globs '!**/*.pb.h')` → exit 0
- Fast regression: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset unit --stop-on-failure)`
- iOS simulator build (from block 01): `xcrun simctl bootstatus "iPhone 17 Pro" -b && (cd externals/zerox.cpp.core && cmake --preset ios-sim && cmake --build --preset ios-sim)`
- iOS simulator tests (from block 02): `xcrun simctl bootstatus "iPhone 17 Pro" -b && (cd externals/zerox.cpp.core && cmake --build --preset ios-sim && ctest --preset ios-sim --stop-on-failure)`
No criterion needs a running service; the simulator is booted by the commands above.
</mission>

<block id="01-ios-simulator-build">
## Step 1: The library builds for the iOS simulator

<intro>
No precondition. Files: `/Users/mail0ics.it/dev/simbi-app/externals/zerox.cpp.core/cmake/dependencies.cmake` and
`/Users/mail0ics.it/dev/simbi-app/externals/zerox.cpp.core/CMakePresets.json`.

Today `cmake/dependencies.cmake` sets `BOOST_INCLUDE_LIBRARIES`, `BOOST_PROCESS_USE_STD_FS`, `BOOST_DLL_USE_STD_FS`,
declares Boost 1.93.0 and calls `FetchContent_MakeAvailable(Boost)`, with no per-system setting.
`CMakePresets.json` (version 6) has the configure presets `debug`, `asan` (inherits debug), `tsan` (inherits debug),
the build presets `debug`, `asan`, `tsan`, and the test presets `unit`, `all`, `asan`, `dev-race`. After this block
the library configures and builds for the iOS simulator with 0 warnings; macOS and Linux configure exactly as before.
</intro>

<actions>
- action: In `cmake/dependencies.cmake`, just before `FetchContent_MakeAvailable(Boost)`, add an `if(CMAKE_SYSTEM_NAME STREQUAL "iOS")` block that sets `BOOST_CONTEXT_ARCHITECTURE` to `arm64` and `BOOST_CONTEXT_ABI` to `aapcs` as `CACHE STRING ""` entries, with a comment: Boost.Asio links Boost.Context, whose CMake guesses the host's architecture (x86_64, sysv) when cross-compiling for iOS; the simulator of Apple silicon and the devices are arm64 with the aapcs ABI.
- action: In `cmake/dependencies.cmake`, just after `FetchContent_MakeAvailable(Boost)`, add an `if(CMAKE_SYSTEM_NAME STREQUAL "iOS")` block that reads the `SOURCES` of the target `boost_process` (`get_target_property`), removes the entry matching the regex `shell\\.cpp$` (`list(FILTER … EXCLUDE REGEX …)`) and sets the list back (`set_property(TARGET boost_process PROPERTY SOURCES …)`), with a comment: Boost.Process `src/shell.cpp` calls `wordexp`, which iOS does not have, and Boost guards it only for OpenBSD and Android; the library never uses `boost::process::v2::shell`.
- action: In `CMakePresets.json` add the configure preset `ios-sim` with the generator, binary folder and cache variables of the mission's Decisions (`CMAKE_CROSSCOMPILING_EMULATOR` as the string `xcrun;simctl;spawn;booted`), and the build preset `ios-sim` on it. It does not inherit `debug`: it states its own generator and cache variables.
- action: Boot the simulator and build: `xcrun simctl bootstatus "iPhone 17 Pro" -b && (cd externals/zerox.cpp.core && cmake --preset ios-sim && cmake --build --preset ios-sim 2>&1 | tee build/ios-sim-build.log)`.
</actions>

If an action or a criterion fails, the cause is found with Protocol D — `/Users/mail0ics.it/.claude/plugins/cache/ai-agent/dev/2.32.19/commands/mind-sets/debug-protocol.md`, read in full — before any change.

<success>
- [ ] `xcrun simctl bootstatus "iPhone 17 Pro" -b && (cd externals/zerox.cpp.core && cmake --preset ios-sim && cmake --build --preset ios-sim)` → exit 0
- [ ] `grep -c 'warning:' externals/zerox.cpp.core/build/ios-sim-build.log` prints `0`
- [ ] `grep -E '^BOOST_CONTEXT_(ARCHITECTURE|ABI):' externals/zerox.cpp.core/build/ios-sim/CMakeCache.txt` prints `BOOST_CONTEXT_ARCHITECTURE:STRING=arm64` and `BOOST_CONTEXT_ABI:STRING=aapcs`
- [ ] `grep -c 'CMAKE_SYSTEM_NAME STREQUAL "iOS"' externals/zerox.cpp.core/cmake/dependencies.cmake` prints `2`: both Boost settings are inside an iOS-only block
- [ ] `xcrun vtool -show-build "$(find externals/zerox.cpp.core/build/ios-sim -name field_type_test -type f -perm +111 | head -1)"` shows `platform IOSSIMULATOR`
- [ ] `git -C externals/zerox.cpp.core diff --stat` lists only `cmake/dependencies.cmake` and `CMakePresets.json`; no file under `build/debug/_deps/boost-src` or any other Boost source is changed
- [ ] `grep -rni "simbi" externals/zerox.cpp.core/src externals/zerox.cpp.core/tests externals/zerox.cpp.core/cmake externals/zerox.cpp.core/CMakePresets.json` finds nothing
- [ ] Gate: `(cd externals/zerox.cpp.core && cmake --preset debug && cmake --build --preset debug)` · `(cd externals/zerox.cpp.core && ast-grep scan --globs '!externals/**' --globs '!**/*.pb.cc' --globs '!**/*.pb.h')` → exit 0
- [ ] Block tests: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure)` → all pass, 273 tests
- [ ] Regression: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset unit --stop-on-failure)` → all pass
</success>
</block>

<block id="02-ios-simulator-tests-and-docs">
## Step 2: The whole suite runs in the iOS simulator, and the documents say how

<intro>
Precondition: block 01 — `CMakePresets.json` has the configure and build preset `ios-sim`, and
`cmake/dependencies.cmake` has the two iOS settings for Boost. Files:
`/Users/mail0ics.it/dev/simbi-app/externals/zerox.cpp.core/CMakePresets.json`,
`/Users/mail0ics.it/dev/simbi-app/externals/zerox.cpp.core/README.md`,
`/Users/mail0ics.it/dev/simbi-app/externals/zerox.cpp.core/docs/testing.md`,
`/Users/mail0ics.it/dev/simbi-app/externals/zerox.cpp.core/CHANGELOG.md`.

Today README `## Requirements` names macOS and Linux («C++23: macOS (Apple clang 21 or newer) or Linux …»), and
`## Build and test` has the macOS commands and a Linux paragraph. `docs/testing.md` has `## Presets` (a table of
`unit`, `all`, `asan`, `dev-race`), `## On Linux`, `## Rules`. `CHANGELOG.md` `## [Unreleased]` has an intro paragraph
per platform («Linux: …») and `### Added`.
</intro>

<actions>
- action: In `CMakePresets.json` add the test preset `ios-sim` on the configure preset `ios-sim`: filter exclude label `DEV`, `output.outputOnFailure` true, `execution.jobs` 0, `execution.noTestsAction` `error`.
- action: Run the suite in the simulator: `xcrun simctl bootstatus "iPhone 17 Pro" -b && (cd externals/zerox.cpp.core && cmake --build --preset ios-sim && ctest --preset ios-sim --stop-on-failure)`.
- action: README `## Requirements`: the first item names iOS too — the iOS simulator on Apple silicon (Xcode with the iOS SDK, arm64, iOS 17.0 or newer), built by the preset `ios-sim`; a real device needs code signing and is not built yet. `## Build and test`: after the Linux paragraph, a paragraph «In the iOS simulator» with the command `xcrun simctl bootstatus "iPhone 17 Pro" -b && cmake --preset ios-sim && cmake --build --preset ios-sim && ctest --preset ios-sim --stop-on-failure` and one line: the tests run through `xcrun simctl spawn booted`, so a simulator must be booted before the build as well.
- action: `docs/testing.md`: one row in the `## Presets` table, `ctest --preset ios-sim` | ios-sim (iOS simulator, arm64) | every test except `DEV`, run in the booted simulator; a section `## In the iOS simulator` after `## On Linux`: the preset's settings (iOS 17.0, arm64, the emulator `xcrun simctl spawn booted`), why the simulator must be booted before the build (`gtest_discover_tests` lists each executable's tests through the emulator after linking), the command of the README, and that the simulator runs processes where a real device does not (`run_program` and the json_log probe pass in the simulator; a device run is a later step).
- action: `CHANGELOG.md` `## [Unreleased]`: after the Linux paragraph, «iOS: the library builds for the iOS simulator and passes its whole suite there.»; under `### Added` an item: the presets `ios-sim` (configure, build, test) for the iOS simulator on Apple silicon; on iOS, `cmake/dependencies.cmake` sets Boost.Context to arm64/aapcs and leaves Boost.Process's `shell.cpp` out (it calls `wordexp`, which iOS does not have; the library does not use it).
</actions>

If an action or a criterion fails, the cause is found with Protocol D — `/Users/mail0ics.it/.claude/plugins/cache/ai-agent/dev/2.32.19/commands/mind-sets/debug-protocol.md`, read in full — before any change.

<success>
- [ ] `xcrun simctl bootstatus "iPhone 17 Pro" -b && (cd externals/zerox.cpp.core && cmake --build --preset ios-sim && ctest --preset ios-sim --stop-on-failure)` → `100% tests passed out of 273`
- [ ] `(cd externals/zerox.cpp.core && ctest --preset ios-sim -N)` ends with `Total Tests: 273`
- [ ] `grep -n 'ios-sim' externals/zerox.cpp.core/README.md externals/zerox.cpp.core/docs/testing.md externals/zerox.cpp.core/CHANGELOG.md` finds the command in README, the table row and the section in `docs/testing.md`, the item in `CHANGELOG.md`
- [ ] `git -C externals/zerox.cpp.core diff --stat HEAD -- tests src` is empty: no test or source file changed
- [ ] Gate: `(cd externals/zerox.cpp.core && cmake --preset debug && cmake --build --preset debug)` · `(cd externals/zerox.cpp.core && ast-grep scan --globs '!externals/**' --globs '!**/*.pb.cc' --globs '!**/*.pb.h')` → exit 0
- [ ] Block tests: `xcrun simctl bootstatus "iPhone 17 Pro" -b && (cd externals/zerox.cpp.core && cmake --build --preset ios-sim && ctest --preset ios-sim --stop-on-failure)` → all pass
- [ ] Regression: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset unit --stop-on-failure)` → all pass
</success>
</block>

## Execution Order
01-ios-simulator-build           → no dependencies
02-ios-simulator-tests-and-docs  → depends on 01
