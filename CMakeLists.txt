cmake_minimum_required(VERSION 3.29)  # CMP0156: the static libraries appear once on a link line
project(zerox_cpp_core VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# ccache, when the machine has it, compiles again only what changed — the dependencies included.
find_program(ZEROX_CCACHE ccache)
if(ZEROX_CCACHE)
    set(CMAKE_C_COMPILER_LAUNCHER "${ZEROX_CCACHE}")
    set(CMAKE_CXX_COMPILER_LAUNCHER "${ZEROX_CCACHE}")
endif()
include(cmake/lint-gate.cmake)
include(cmake/dependencies.cmake)
include(cmake/zerox.cmake)
add_subdirectory(src)
# The fixtures a consumer's tests use, built always.
add_subdirectory(tests/support)
option(ZEROX_CPP_CORE_TESTS "Build the library's tests" ${PROJECT_IS_TOP_LEVEL})
if(ZEROX_CPP_CORE_TESTS)
  # The library builds and tests alone once it is its own repository.
  include(GoogleTest)
  enable_testing()
  add_subdirectory(tests)
endif()