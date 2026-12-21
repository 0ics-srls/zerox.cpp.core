# The lint gate of the build: every target of the project passes through lint_gate(<target>), so a
# compiler warning or a clang-tidy finding fails `cmake --build`. The warnings on are the ones that
# find a defect: a conversion that loses the value, a name that covers another, a null dereferenced. The dependencies are SYSTEM
# (cmake/dependencies.cmake): their headers are neither warned about nor analysed.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# clang-tidy runs in one build: the asan and tsan builds compile the same sources, and would only repeat its findings
# at twice the time (CMakePresets.json turns it off there).
option(ZEROX_LINT_TIDY "Run clang-tidy on every target of the project" ON)
if(ZEROX_LINT_TIDY)
    find_program(LINT_GATE_CLANG_TIDY NAMES clang-tidy REQUIRED)
endif()

function(lint_gate target)
    target_compile_options(${target} PRIVATE
        -Wall -Wextra -Werror -Wshadow -Wconversion -Wsign-conversion
        -Wnon-virtual-dtor -Woverloaded-virtual -Wnull-dereference -Wformat=2 -Wimplicit-fallthrough
        # A name never used is cleaning, not a defect.
        -Wno-unused-parameter -Wno-unused-variable -Wno-unused-function -Wno-unused-but-set-variable)
    if(ZEROX_LINT_TIDY)
        set_target_properties(${target} PROPERTIES CXX_CLANG_TIDY "${LINT_GATE_CLANG_TIDY}")
    endif()
endfunction()
