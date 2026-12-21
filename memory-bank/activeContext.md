§MBEL:5.0

[FOCUS]
@state::EXECUTE{02-linux, tasks/02-linux/plan.md, 5 blocks step — tutti e 5 ✓; v0.1.0 released}
@plan::tasks/02-linux/plan.md{Boost 1.93✓+PlatformFolders✓+SQLite bundled outside Apple✓+run_program✓+Linux toolchain Docker+CI✓}
@b01::one-boost✓{dependencies.cmake: FetchContent Boost 1.93.0 cmake tarball SHA256 pinned SYSTEM EXCLUDE_FROM_ALL, BOOST_INCLUDE_LIBRARIES "pfr;asio;dll;process;nowide"+STD_FS ON; zerox_core/facade→Boost::pfr, zerox_app→Boost::asio; job_runner+test <boost/asio.hpp>; README/docs updated; grep boost_pfr|ASIO_STANDALONE vuoto; gate 0+ast-grep 0; ctest all 192✓; asan 192✓}
@b02::bootstrap-librerie✓{PlatformFolders 4.3.0 tag SYSTEM{PLATFORMFOLDERS_BUILD_TESTING/ENABLE_INSTALL/BUILD_SHARED_LIBS OFF}; zerox_app PRIVATE Boost::dll+process+sago::platform_folders; bootstrap.cpp: boost::dll::program_location(error)+getDataHome()+environment::current().string(){header <platform_folders.h>, dir sago/}; system headers+PATH_MAX+getenv("HOME") via; bootstrap_test: data_dir==getDataHome()/bootstrap_test + TheEnvironmentLayerReadsTheProcesssVariables{nowide::setenv→environment+Log_level::debug}; grep crt_externs|_NSGet|PATH_MAX vuoto; ctest bootstrap 5✓, all 193✓}
@b03::sqlite-sistema-o-bundled✓{dependencies.cmake: if(APPLE)→imported SQLite::SQLite3+SQLITECPP_INTERNAL_SQLITE OFF come prima; else→SQLITECPP_INTERNAL_SQLITE ON{SQLiteCpp compila e linka il suo bundled, dà l'include dir}, ¬find; SQLITE_OMIT_LOAD_EXTENSION ON su entrambi; grep libsqlite3 in build.ninja=16; ctest sqlite_ 51✓, all 193✓}
@b04::test-kit-senza-system✓{temp_dir: current_pid() via Boost.Process, <unistd.h> via; zerox_testing linka Boost::process; run_program.hpp{Program_result{exit_code,out,err}, Boost.Process v2+2 readable_pipe, letture async concorrenti, ¬shell, args=argv[1..]}+zerox_testing; tests/integration/testing/{program_echo, run_program_test 3✓}; grep unistd|getpid|popen vuoto; all 196✓, -N 197}
@b05::linux-toolchain-ci✓{run.sh{build -q zerox-cpp-core-linux, run --rm repo→/src+volume build→/src/build, "$@"}; ci.yml job linux ubuntu-24.04{run.sh debug+all+asan+asan}; README+docs/testing.md On Linux{clang 23, tsan solo macOS}; load_options.hpp {}: initializer espliciti; Linux 196✓×2 0 warn; host build/ intatto; all 196✓+asan✓; gate 0}
@branch::main

[DECISIONS]
@repo::github.com/0ics-srls/zerox.cpp.core PUBLIC©User 2026-12-21
@names::namespaces zerox::core|db|domain|app|facade|testing, targets zerox_<layer> with aliases zerox::<layer>©User 2026-12-21
@consumers::submodule externals/zerox.cpp.core pinned to a tag©User 2026-12-21
@install::¬install/export of a CMake package yet{dependencies from FetchContent; one Boost 1.93 cmake release>boost_pfr+asio local targets✓b01}→with the multiplatform step, when dependencies come from a package manager

[NEXT]
?Multiplatform{Linux, then Windows clang+MSVC STL; platform_folders block 03; SQLite bundled outside Apple}
?FieldTypes{int, bool, optional, UTC instant: one table of field types}
