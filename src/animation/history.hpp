#pragma once

#include <deque>
#include <utility>

#include "animation/scene.hpp"

namespace animation {

// Undo and redo by remembering whole scenes. A scene is small, so this is cheap.
class History {
public:
    explicit History(Scene scene) : current_(std::move(scene)) {}

    // Call it whenever the user is not in the middle of a change.
    void remember(const Scene& scene) {
        if (scene == current_) return;
        past_.push_back(std::exchange(current_, scene));
        if (past_.size() > 200) past_.pop_front();
        future_.clear();
    }

    bool undo(Scene& scene) { return step(past_, future_, scene); }
    bool redo(Scene& scene) { return step(future_, past_, scene); }

private:
    bool step(std::deque<Scene>& from, std::deque<Scene>& to, Scene& scene) {
        if (from.empty()) return false;
        to.push_back(std::exchange(current_, std::move(from.back())));
        from.pop_back();
        scene = current_;
        return true;
    }

    Scene current_;
    std::deque<Scene> past_;
    std::deque<Scene> future_;
};

}  // namespace animation
