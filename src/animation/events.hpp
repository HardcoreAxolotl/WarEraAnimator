#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "animation/scene.hpp"

// Everything that happens in a film, in order. It is never saved but always worked out from the scene, so the notices,
// the shaking and the sounds can never disagree about when something is.
namespace animation {

enum class EventKind { war, alliance, peace, attack, capture, leaving, arrival, shot, loss, explosion, appears, disappears, marker, count };

struct Event {
    EventKind kind{};
    double frame = 0;
    int id = 0;      // of what made it: an object, a group, a capture...
    int number = 0;  // which unit of the group
    std::string region{};
    std::vector<std::string> countries{};  // who did it comes first
};

template <class... Kinds>
constexpr unsigned only(Kinds... kinds) { return (0u | ... | (1u << static_cast<unsigned>(kinds))); }
inline constexpr unsigned all_events = (1u << static_cast<unsigned>(EventKind::count)) - 1;

// Not every unit has a gun, and that is not known here: without `can_fire` there are no shots.
using CanFire = std::function<bool(const std::string& unit)>;
std::vector<Event> events_of(const Scene& scene, unsigned kinds = all_events, const CanFire& can_fire = {});

// ---------------------------------------------------------------- fights

std::vector<double> loss_frames(const Scene& scene, const Group& group);  // when its units are destroyed
// The frame for every unit. Very big: it survives.
std::vector<double> ends_of_units(const Scene& scene, const Group& group);

struct Shot {
    double fired = 0, lands = 0;  // frames
    int target = -1;              // which unit
};
// Everyone shoots at their own pace. `dies` and `enemies` are the ends of its own units and of those it shoots at.
std::optional<Shot> shot_of(const Group& group, int member, int number, double frames_per_second, const std::vector<double>& dies, const std::vector<double>& enemies);
int shots_until(const Group& group, int member, double frame, double frames_per_second);

}  // namespace animation
