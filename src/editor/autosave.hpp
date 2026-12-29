#pragma once

#include <filesystem>
#include <vector>

#include "animation/scene.hpp"
#include "task.hpp"

// Writes a changed project to a folder of its own every now and then, so that nothing is lost when the editor is
// killed. Every running editor has its own file there, named after its process.
class Autosave {
public:
    struct Lost {
        std::filesystem::path file;
        std::filesystem::path project;  // where it was saved the last time, or empty
        std::filesystem::file_time_type time;
    };

    void start(std::filesystem::path folder);  // and looks for files of editors that did not end well
    // On every frame. `seconds` is a clock.
    void update(const animation::Scene& scene, const animation::Scene& saved, const std::filesystem::path& project, double seconds);
    void end();  // a clean exit: there is nothing to rescue

    std::vector<Lost> lost;     // the newest first
    void take(std::size_t i);   // it is open now: its file becomes ours until the next autosave
    void remove(std::size_t i);

private:
    std::filesystem::path folder_, file_;
    animation::Scene written_;
    bool has_file_ = false;
    double changed_at_ = -1;
    Task<bool> job_;
};
