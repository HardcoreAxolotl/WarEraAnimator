#include "editor/autosave.hpp"

#include <signal.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <utility>

#include "animation/project.hpp"

namespace fs = std::filesystem;

constexpr double wait = 20;  // seconds after the first change that is not written yet

// Next to 1234.json, 1234.txt says which project it was.
static fs::path note_of(fs::path file) { return file.replace_extension(".txt"); }

static void remove_both(const fs::path& file) {
    std::error_code ignored;
    fs::remove(file, ignored);
    fs::remove(note_of(file), ignored);
}

static bool is_running(const std::string& process) {
    int id = 0;
    const auto [end, error] = std::from_chars(process.data(), process.data() + process.size(), id);
    if (error != std::errc() || end != process.data() + process.size() || id <= 0) return true;  // not one of ours: leave it alone
    return id != getpid() && (kill(id, 0) == 0 || errno == EPERM);
}

void Autosave::start(fs::path folder) {
    folder_ = std::move(folder);
    file_ = folder_ / (std::to_string(getpid()) + ".json");
    std::error_code error;
    fs::create_directories(folder_, error);
    for (const fs::directory_entry& entry : fs::directory_iterator(folder_, error)) {
        const fs::path& path = entry.path();
        if (path.extension() != ".json" || is_running(path.stem().string())) continue;
        std::ifstream note(note_of(path));
        std::error_code no_time;
        lost.push_back({path, std::string(std::istreambuf_iterator<char>(note), {}), fs::last_write_time(path, no_time)});
    }
    std::ranges::sort(lost, std::greater{}, &Lost::time);
}

void Autosave::update(const animation::Scene& scene, const animation::Scene& saved, const fs::path& project, double seconds) {
    if (const auto written = job_.poll()) has_file_ |= *written;
    if (file_.empty() || job_.running()) return;
    if (scene == saved) {
        if (std::exchange(has_file_, false)) remove_both(file_);
        changed_at_ = -1;
        return;
    }
    if (has_file_ && scene == written_) {
        changed_at_ = -1;
        return;
    }
    if (changed_at_ < 0) changed_at_ = seconds;
    if (seconds - changed_at_ < wait) return;
    changed_at_ = -1;
    written_ = scene;
    job_.start([scene, project, file = file_] {
        fs::path unfinished = file;
        unfinished += ".tmp";
        animation::save_project(scene, unfinished);
        std::ofstream(note_of(file)) << project.string();
        fs::rename(unfinished, file);  // so there is never half a file
        return true;
    });
}

void Autosave::end() {
    job_.wait();
    if (!file_.empty()) remove_both(file_);
}

void Autosave::take(std::size_t i) {
    std::error_code ignored;
    fs::rename(lost[i].file, file_, ignored);
    fs::rename(note_of(lost[i].file), note_of(file_), ignored);
    has_file_ = true;
    lost.erase(lost.begin() + static_cast<std::ptrdiff_t>(i));
}

void Autosave::remove(std::size_t i) {
    remove_both(lost[i].file);
    lost.erase(lost.begin() + static_cast<std::ptrdiff_t>(i));
}
