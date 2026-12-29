#pragma once

#include <chrono>
#include <exception>
#include <future>
#include <optional>
#include <string>
#include <utility>

// One slow job on another thread. The window asks poll() on every frame and never waits.
//
//     task.start([] { return ApiClient().call(...); });
//     if (auto answer = task.poll()) use(*answer);
//     else if (!task.error.empty()) show(task.error);
template <class Result>
class Task {
public:
    std::string error;  // why the last job failed, or empty

    template <class Job>
    void start(Job job) {  // does nothing while the last job is still running
        if (running()) return;
        error.clear();
        future_ = std::async(std::launch::async, std::move(job));
    }

    bool running() const { return future_.valid(); }

    void wait() const { if (future_.valid()) future_.wait(); }  // only when the editor is closing

    // The result, once: on the first call after the job is done.
    std::optional<Result> poll() {
        using namespace std::chrono_literals;
        if (!future_.valid() || future_.wait_for(0s) != std::future_status::ready) return std::nullopt;
        try {
            return future_.get();
        } catch (const std::exception& problem) {  // the other thread's error arrives here
            error = problem.what();
            return std::nullopt;
        }
    }

private:
    std::future<Result> future_;
};
