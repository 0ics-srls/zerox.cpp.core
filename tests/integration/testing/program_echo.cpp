// The program run_program_test runs: the first argument is its exit code, the ones after it are echoed to
// standard output, one per line, and the value of ZEROX_ECHO_ERR (when set) goes to standard error.
#include <boost/nowide/cstdlib.hpp>

#include <cstdio>
#include <cstdlib>

int main(int argc, char* argv[]) {
    for (int index = 1; index < argc; ++index) {
        if (index > 1) {
            std::fputs(argv[index], stdout);
            std::fputc('\n', stdout);
        }
    }
    if (const char* value = boost::nowide::getenv("ZEROX_ECHO_ERR"); value != nullptr) {
        std::fputs(value, stderr);
    }
    return argc > 1 ? static_cast<int>(std::strtol(argv[1], nullptr, 10)) : 0;
}