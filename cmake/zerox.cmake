# zerox_target(<target>): every target of the project passes through the lint gate.
function(zerox_target target)
    lint_gate(${target})
endfunction()

# zerox_unit_test(<file> <libs...>): a unit test executable, discovered by ctest with label unit.
function(zerox_unit_test file)
    add_executable(${file} ${file}.cpp)
    zerox_target(${file})
    target_link_libraries(${file} PRIVATE GTest::gtest_main ${ARGN})
    get_filename_component(name ${file} NAME)
    gtest_discover_tests(${file} TEST_PREFIX "${name}." PROPERTIES LABELS unit)
endfunction()

# zerox_integration_test(<file> <libs...>): the same with label integration.
function(zerox_integration_test file)
    add_executable(${file} ${file}.cpp)
    zerox_target(${file})
    target_link_libraries(${file} PRIVATE GTest::gtest_main ${ARGN})
    get_filename_component(name ${file} NAME)
    gtest_discover_tests(${file} TEST_PREFIX "${name}." PROPERTIES LABELS integration)
endfunction()

# zerox_dev_race_test(<file> <libs...>): a robustness test of many threads at once — labels DEV and race.
# A development test (owner, 2026-12-20): run by the dev-race preset under ThreadSanitizer, never by a plan or
# the gate; the presets unit, all and asan exclude the label DEV.
function(zerox_dev_race_test file)
    add_executable(${file} ${file}.cpp)
    zerox_target(${file})
    target_link_libraries(${file} PRIVATE GTest::gtest_main ${ARGN})
    get_filename_component(name ${file} NAME)
    gtest_discover_tests(${file} TEST_PREFIX "${name}." PROPERTIES LABELS "DEV;race")
endfunction()

# zerox_dev_bench(<file> <libs...>): a Google Benchmark program — labels DEV and perf. It measures and reports;
# nothing asserts on time. ctest fails it only when a benchmark stops with an error (SkipWithError).
function(zerox_dev_bench file)
    add_executable(${file} ${file}.cpp)
    zerox_target(${file})
    target_link_libraries(${file} PRIVATE benchmark::benchmark_main ${ARGN})
    add_test(NAME ${file} COMMAND ${file})
    set_tests_properties(${file} PROPERTIES LABELS "DEV;perf" FAIL_REGULAR_EXPRESSION "ERROR OCCURRED")
endfunction()
