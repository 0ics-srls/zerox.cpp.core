add_executable(program_echo program_echo.cpp)
zerox_target(program_echo)
target_link_libraries(program_echo PRIVATE Boost::nowide)

zerox_integration_test(run_program_test zerox::testing)
target_compile_definitions(run_program_test PRIVATE ZEROX_PROGRAM_ECHO="$<TARGET_FILE:program_echo>")
add_dependencies(run_program_test program_echo)