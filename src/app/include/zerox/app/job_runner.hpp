#pragma once

#include <boost/asio.hpp>

#include <cstddef>
#include <expected>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <stop_token>
#include <string>
#include <utility>

#include <zerox/core/error.hpp>

namespace zerox::app {

// Runs domain work on an Asio executor (a thread pool in the app, an io_context in the tests). A job stops when
// the caller's token is requested OR the runner stops: each job has its own std::stop_source, joined to the
// caller's token by a std::stop_callback. done gets the result on the job's thread; an exception of the work
// becomes Error{storage, "", "job: <what>"}. The set of running jobs is behind one mutex.
class Job_runner {
public:
    explicit Job_runner(boost::asio::any_io_executor executor) : m_executor(std::move(executor)) {}

    Job_runner(const Job_runner&) = delete;
    Job_runner& operator=(const Job_runner&) = delete;
    Job_runner(Job_runner&&) = delete;
    Job_runner& operator=(Job_runner&&) = delete;
    ~Job_runner() = default;

    template <class Result>
    void start(std::stop_token cancel,
               std::function<std::expected<Result, zerox::core::Error>(std::stop_token)> work,
               std::function<void(std::expected<Result, zerox::core::Error>)> done) {
        auto source = std::make_shared<std::stop_source>();
        {
            std::scoped_lock lock(m_mutex);
            m_jobs.insert(source);
        }
        // The caller's stop, when it can happen, requests this job's stop; the callback lives with the job.
        // A stop_callback is neither copied nor moved, so it is owned by a unique_ptr that travels with it.
        auto bridge = [source]() { source->request_stop(); };
        std::unique_ptr<std::stop_callback<decltype(bridge)>> stopper;
        if (cancel.stop_possible()) {
            stopper = std::make_unique<std::stop_callback<decltype(bridge)>>(cancel, std::move(bridge));
        }
        boost::asio::post(m_executor, [source, stopper = std::move(stopper), work = std::move(work),
                                done = std::move(done), this]() {
            std::expected<Result, zerox::core::Error> result;
            try {
                result = work(source->get_token());
            } catch (const std::exception& error) {
                result = std::unexpected(zerox::core::Error{zerox::core::Error_code::storage, "",
                                                     std::string("job: ") + error.what()});
            } catch (...) {
                result = std::unexpected(zerox::core::Error{zerox::core::Error_code::storage, "", "job: exception"});
            }
            {
                std::scoped_lock lock(m_mutex);
                m_jobs.erase(source);
            }
            done(std::move(result));
        });
    }

    // Requests the stop of every running job: each work sees it and finishes.
    void stop_all() {
        std::scoped_lock lock(m_mutex);
        for (const auto& source : m_jobs) {
            source->request_stop();
        }
    }

    // Started and not yet done.
    [[nodiscard]] std::size_t running() const {
        std::scoped_lock lock(m_mutex);
        return m_jobs.size();
    }

private:
    mutable std::mutex m_mutex;
    std::set<std::shared_ptr<std::stop_source>> m_jobs;
    boost::asio::any_io_executor m_executor;
};

}  // namespace zerox::app