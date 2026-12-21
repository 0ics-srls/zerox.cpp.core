§MBEL:5.0

@settings::j-settings.md{commands, gate, navigation}

[STACK]
C++23{Apple clang 21, CMake≥3.29 (CMP0156), Ninja, clang-tidy}+SQLite of the system{Apple SDK}
@version::project(zerox_cpp_core VERSION x.y.z) in CMakeLists.txt→zerox/core/version.hpp (configure_file)→tag v<version>+CHANGELOG.md
@license::MIT{Copyright (c) 2026 Ladislav Sopko, 0ics srls}©User 2026-12-21
@platform::macOS|iOS today{bootstrap: _NSGetExecutablePath, _NSGetEnviron, HOME/Library/Application Support}; ?Linux+Windows

[DEPENDENCIES]{cmake/dependencies.cmake, FetchContent, SYSTEM}
GoogleTest§1.17.0+Boost.PFR§boost-1.88.0+magic_enum§0.9.8+SQLiteCpp§3.4.0+nlohmann_json§3.12.0+spdlog§1.17.0+sigslot§1.2.3+Asio§1.40.0{standalone}+GoogleBenchmark§1.9.5{only ZEROX_DEV_BENCH}

[BUILD]
preset::debug|asan|tsan{Ninja, build/<preset>}
LintGate{-Werror+clang-tidy WarningsAsErrors}←cmake/lint-gate.cmake; helpers zerox_target|zerox_unit_test|zerox_integration_test|zerox_dev_race_test|zerox_dev_bench←cmake/zerox.cmake
option::ZEROX_CPP_CORE_TESTS{default PROJECT_IS_TOP_LEVEL}+ZEROX_DEV_BENCH{default OFF}
ast-grep{.ast-grep/_shared: secrets, SQL concatenation, TODO without issue}

[TESTS]
preset::unit|all|asan{without DEV}+dev-race{tsan, label race}
tests/unit{core, domain, facade}+tests/integration{db, app}+tests/support{zerox_testing}
!test::DEV©User 2026-12-20{performance+robustness=label DEV, ¬plan ¬gate; ¬time assertions ¬sleep ¬timeout waits}

[REMOTE]
@origin::github.com/0ics-srls/zerox.cpp.core{public}
