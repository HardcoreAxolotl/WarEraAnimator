#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "animation/scene.hpp"

// What the timeline does with frames and keys. How it looks is in editor/timeline.cpp.
namespace animation {

// Which part of the film the timeline shows. Distances are in pixels from the left side.
struct TimeView {
    double first = 0;       // the frame at the left side
    double scale = 0;       // pixels per frame
    bool whole_film = true; // keeps showing everything, also when the window or the film gets longer

    double x_of(double frame) const { return (frame - first) * scale; }
    double frame_at(double x) const { return first + x / scale; }

    void update(double width, std::int32_t length);  // before every use
    void zoom(double factor, double x, double width, std::int32_t length);  // the frame at x stays where it is
    void move(double frames, double width, std::int32_t length);
    void show(double frame, double width, std::int32_t length);  // moves only if it cannot be seen
};

// Frames between two numbers above the timeline, so that they are at least `room` pixels apart.
std::int32_t label_step(double scale, double room, double frames_per_second);

// Something is dragged by `moved` frames, and may jump to another frame that is close.
struct Snapped {
    std::int32_t moved = 0;
    std::optional<std::int32_t> to;  // the frame that it jumped to
};
Snapped snap(double moved, const std::vector<std::int32_t>& dragged, const std::vector<std::int32_t>& targets, double reach);

// All frames where something happens to this object or group, in order. With 0: of the whole film.
std::vector<std::int32_t> moments(const Scene& scene, int id);
std::optional<std::int32_t> next_moment(const std::vector<std::int32_t>& moments, std::int32_t frame, bool forward);

// After keys were moved: where two are on the same frame, the moved one stays.
void drop_keys(Track& track, const std::vector<Key*>& moved);

struct CopiedKey {
    int object = 0;
    int track = -1;  // a property, or -1: the view of a camera
    Key key;         // its frame is counted from the first copied key
};
std::vector<CopiedKey> copy_keys(const Scene& scene, const std::vector<Key*>& keys);
// Keys that come from one object can be put onto another one. Returns the new keys.
std::vector<Key*> paste_keys(Scene& scene, const std::vector<CopiedKey>& copied, std::int32_t frame, int onto);

}  // namespace animation
