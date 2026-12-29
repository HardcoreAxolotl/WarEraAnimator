#pragma once

#include <atomic>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>

#include "animation/scene.hpp"
#include "render.hpp"

// Draws every frame and lets FFmpeg write them to a video. Returns an empty string, or what went wrong.
// `done` goes from 0 to 1. Set `cancel` to stop early.
std::string export_film(const animation::Scene& scene, const Assets& assets,
                        const std::filesystem::path& file, std::atomic<float>& done, const std::atomic<bool>& cancel);

// Runs export_film on another thread, so the editor stays usable. It works on a copy of the scene.
class Exporter {
public:
    ~Exporter() { cancel(); }  // the thread is joined after this

    void start(animation::Scene scene, Assets assets, std::filesystem::path file);
    void cancel() { cancel_ = true; }
    bool running() const { return running_; }
    float done() const { return done_; }
    std::string message();  // the result of the last export

private:
    std::atomic<bool> running_ = false;
    std::atomic<bool> cancel_ = false;
    std::atomic<float> done_ = 0.0f;
    std::mutex mutex_;
    std::string message_;
    std::jthread thread_;  // last, so it ends before the things it uses are gone
};
