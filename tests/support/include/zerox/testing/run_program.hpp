#pragma once

#include <boost/asio/io_context.hpp>
#include <boost/asio/read.hpp>
#include <boost/asio/readable_pipe.hpp>
#include <boost/asio/streambuf.hpp>
#include <boost/process/v2/environment.hpp>
#include <boost/process/v2/process.hpp>
#include <boost/process/v2/stdio.hpp>

#include <array>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace zerox::testing {

// What a run gave back: the exit code, standard output and standard error of the program.
struct Program_result {
    int exit_code = -1;
    std::string out;
    std::string err;
};

namespace {

// Reads one pipe to its end into a string. Armed before the context runs, both pipes drain concurrently:
// a full pipe never blocks the other.
class Pipe_reader {
public:
    Pipe_reader(boost::asio::readable_pipe& pipe, std::string& text)
        : m_pipe(pipe), m_text(text), m_buffer() {}

    void start() { read_chunk(); }

private:
    void read_chunk() {
        boost::asio::async_read(m_pipe, m_buffer, [this](const boost::system::error_code& ec, std::size_t) {
            for (;;) {
                std::array<char, 4096> chunk{};
                const std::streamsize got =
                    m_buffer.sgetn(chunk.data(), static_cast<std::streamsize>(chunk.size()));
                if (got <= 0) {
                    break;
                }
                m_text.append(chunk.data(), static_cast<std::size_t>(got));
            }
            if (!ec) {
                read_chunk();
            }
        });
    }

    boost::asio::readable_pipe& m_pipe;
    std::string& m_text;
    boost::asio::streambuf m_buffer;
};

}  // namespace

// Runs program with its arguments, no shell: the child's environment is the process's own followed by
// extra_environment, each "NAME=value". Standard output and standard error are read to their end
// concurrently, then the process is waited for and its exit code returned.
[[nodiscard]] inline Program_result run_program(const std::filesystem::path& program,
                                                const std::vector<std::string>& arguments,
                                                const std::vector<std::string>& extra_environment = {}) {
    boost::asio::io_context context;
    boost::asio::readable_pipe out_pipe(context);
    boost::asio::readable_pipe err_pipe(context);

    std::vector<std::string> environment;
    for (const auto& entry : boost::process::v2::environment::current()) {
        environment.push_back(entry.string());
    }
    environment.insert(environment.end(), extra_environment.begin(), extra_environment.end());

    // The launcher takes argv[0] from the program; the arguments are argv[1] on.
    boost::process::v2::process child(context, program, arguments,
                                      boost::process::v2::process_stdio{{}, out_pipe, err_pipe},
                                      boost::process::v2::process_environment{environment});

    Program_result result;
    Pipe_reader out_reader(out_pipe, result.out);
    Pipe_reader err_reader(err_pipe, result.err);
    out_reader.start();
    err_reader.start();
    context.run();
    result.exit_code = child.wait();
    return result;
}

}  // namespace zerox::testing