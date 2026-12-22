# Testing

The library's tests live in `tests/`: `unit/` (no file, no thread pool) and `integration/` (a real SQLite file, a
real log file, a real thread pool), on GoogleTest. They use sample records (`tests/support/include/zerox/testing/
sample_records.hpp`, `sample_schemas.hpp`, `sample_builders.hpp`): a player, a cue that references it, and a
singleton row that references both.

## Presets

| Preset | Build | Runs |
|---|---|---|
| `ctest --preset unit` | debug | the tests labelled `unit` |
| `ctest --preset all` | debug | every test except those labelled `DEV` |
| `ctest --preset asan` | asan (AddressSanitizer + UndefinedBehaviorSanitizer) | every test except `DEV` |
| `ctest --preset dev-race` | tsan (ThreadSanitizer) | the tests labelled `race` |
| `ctest --preset ios-sim` | ios-sim (iOS simulator, arm64) | every test except `DEV`, run in the booted simulator |

Each test runs as `<file>.<Suite>.<Test>`: `ctest --preset all -R '^seeder_test\.'` runs one file.

## On Linux

The toolchain is the Docker image of `tools/linux/Dockerfile` (Ubuntu 24.04, clang 23 with libstdc++ 14,
clang-tidy 23, CMake, Ninja), run by `tools/linux/run.sh` on the repository folder; the build tree lives in the
volume `zerox-cpp-core-linux-build`, the host's `build/` is never touched:

```
tools/linux/run.sh sh -c 'cmake --preset debug && cmake --build --preset debug && ctest --preset all --stop-on-failure && cmake --preset asan && cmake --build --preset asan && ctest --preset asan --stop-on-failure'
```

ThreadSanitizer runs on macOS only (`cmake --preset tsan && ctest --preset dev-race`).

## In the iOS simulator

The preset `ios-sim` configures for iOS (deployment target 17.0, arm64) and runs each test through the emulator
`xcrun simctl spawn booted`. A simulator must be booted before the build as well: `gtest_discover_tests` lists each
executable's tests through the emulator after linking it.

```
xcrun simctl bootstatus "iPhone 17 Pro" -b && cmake --preset ios-sim && cmake --build --preset ios-sim && ctest --preset ios-sim --stop-on-failure
```

The simulator runs processes where a real device does not. On an iPhone 16 Pro (2026-12-22, built with the
`iphoneos` SDK, each test program signed and installed as an app) 268 of the 273 tests pass; the 5 others start a
program with `run_program` (3 of `run_program_test`, 2 of `json_log_test`), and iOS answers "Operation not
permitted". There is no preset for the device: signing belongs to whoever builds.

## Rules

- **No test depends on time.** No assertion on a duration, no `sleep`, no wait on a timeout: time comes from an
  injected `IClock`, and a test moves `Manual_clock` itself. A wait on another thread waits on what it waits for
  (a latch, a future), never on a deadline.
- **Performance and robustness tests are development tools**, labelled `DEV`: `zerox_dev_race_test` (many threads
  at once, under ThreadSanitizer) and `zerox_dev_bench` (Google Benchmark, which measures and reports). The presets
  `unit`, `all` and `asan` exclude them, and no gate runs them.
- **A test that changes its data source keeps every assertion**; no test is weakened to pass.
- **Every target passes through the lint gate**, tests included: warnings that find a defect are errors, and
  clang-tidy runs with the checks of `.clang-tidy`.
