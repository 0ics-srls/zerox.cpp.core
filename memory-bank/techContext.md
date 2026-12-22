§MBEL:5.0

@settings::j-settings.md{commands, gate, navigation}

[STACK]
C++23{macOS: Apple clang 21+, Homebrew clang-tidy 23 | Linux: clang 23+libstdc++ 14 in Docker (tools/linux), clang-tidy 23; CMake≥3.29 (CMP0156), Ninja}+SQLite{system on Apple, bundled by SQLiteCpp elsewhere}
@version::project(zerox_cpp_core VERSION x.y.z) in CMakeLists.txt→zerox/core/version.hpp (configure_file)→tag v<version>+CHANGELOG.md
@license::MIT{Copyright (c) 2026 Ladislav Sopko, 0ics srls}©User 2026-12-21
@platform::macOS+Linux✓{v0.2.0; no system header: Boost.DLL program_location, Boost.Process environment, PlatformFolders data dir}; iOS simulator✓{preset ios-sim, arm64, iOS 17.0+, 273/273 in iPhone 17 Pro 2026-12-22; on iOS Boost.Context arm64/aapcs and Boost.Process shell.cpp left out (cmake/dependencies.cmake)}; iOS device✓{iPhone 16 Pro 2026-12-22: 268/273, the 5 others start a program=forbidden by iOS{run_program_test 3, json_log_test 2}; sdk iphoneos, signed by hand, no preset}; ?Windows{clang+MSVC STL on the owner VM}
!toolchain::same clang-tidy major on every system{a finding on one system only=version difference; a test is never weakened to quiet an analyzer}©Claude 2026-12-21

[DEPENDENCIES]{cmake/dependencies.cmake, FetchContent, SYSTEM}
GoogleTest§1.17.0+Boost§1.93.0{one fetch: pfr, asio, dll, process, nowide, algorithm(hex of blobs); std::filesystem}+date§3.0.6{ISO 8601 parse}+PlatformFolders§4.3.0+magic_enum§0.9.8+SQLiteCpp§3.4.0+nlohmann_json§3.12.0+spdlog§1.17.0+sigslot§1.2.3+GoogleBenchmark§1.9.5{only ZEROX_DEV_BENCH}

[BUILD]
preset::debug|asan|tsan|ios-sim{Ninja, build/<preset>}
LintGate{-Werror+clang-tidy WarningsAsErrors, tidy only where ZEROX_LINT_TIDY=ON (OFF in asan/tsan presets)}←cmake/lint-gate.cmake; ccache when present; helpers zerox_target|zerox_unit_test|zerox_integration_test|zerox_dev_race_test|zerox_dev_bench←cmake/zerox.cmake
option::ZEROX_CPP_CORE_TESTS{default PROJECT_IS_TOP_LEVEL}+ZEROX_DEV_BENCH{default OFF}
ast-grep{.ast-grep/_shared: secrets, SQL concatenation, TODO without issue}

[TESTS]
preset::unit|all|asan{without DEV}+dev-race{tsan, label race, macOS}+ios-sim{without DEV, in the booted simulator: xcrun simctl bootstatus "iPhone 17 Pro" -b first}
@linux::tools/linux/run.sh <command>{image zerox-cpp-core-linux, build tree in volume zerox-cpp-core-linux-build}
tests/unit{core, domain, facade}+tests/integration{db, app, testing}+tests/support{zerox_testing: fakes, Temp_dir, Manual_clock, sqlite, run_program, sample records}
!test::DEV©User 2026-12-20{performance+robustness=label DEV, ¬plan ¬gate; ¬time assertions ¬sleep ¬timeout waits}

[REMOTE]
@origin::github.com/0ics-srls/zerox.cpp.core{public}
!ci::none©User 2026-12-21{«spegni ci/cd, non faccio distribuzione su github, me lo compilo in progetto»: no workflow; checks run locally, macOS + tools/linux/run.sh}
