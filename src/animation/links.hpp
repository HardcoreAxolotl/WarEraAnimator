#pragma once

#include <compare>
#include <cstdint>
#include <optional>
#include <set>
#include <vector>

#include "animation/scene.hpp"

// Things that belong together in time: "the tanks shoot 2 seconds after the war is declared". A link is only used to
// write frames: settle_links() does that after every change, so nothing that draws knows about links.
namespace animation {

// Everything that has a time has an id: objects, groups, captures, relations, attacks, sounds, camera keys and
// markers. This gives one to those that were just made.
void give_ids(Scene& scene);

struct Thing {
    int id = 0;  // 0: the film itself
    Part part = Part::whole;
    auto operator<=>(const Thing&) const = default;
};
struct Moment {
    Thing thing;
    bool end = false;
    bool operator==(const Moment&) const = default;
};
struct Span { std::int32_t start = 0, end = 0; };

// From when to when. For a group: from leaving to arriving. Nothing if there is no such thing.
std::optional<Span> span_of(const Scene& scene, Thing thing);
std::optional<std::int32_t> frame_of(const Scene& scene, Moment moment);
// The frame that moves when a link moves this thing. nullptr if it has none of its own.
std::int32_t* start_of(Scene& scene, Thing thing);

// ---------------------------------------------------------------- all frames of a film

enum class FrameKind { start, end, key };
struct FrameOf {
    std::int32_t* frame = nullptr;
    Thing thing;
    FrameKind kind = FrameKind::key;
    bool always = false;  // frame 0 does not mean "at the first frame" but "it was always so"
};
std::vector<FrameOf> all_frames(Scene& scene);  // an end that is below 0 is not in it
void keep_order(Scene& scene);                  // things that end have to end after they begin

// Takes everything that it does along: keys, effects, the fight. Not what has a link of its own.
void shift(Scene& scene, Thing thing, std::int32_t frames);

// Everything from this frame on happens later, and whatever goes on at this frame takes longer.
void insert_time(Scene& scene, std::int32_t at, std::int32_t frames);
// Cuts a piece out of the film. What was only in there is gone, but land that changed hands there still does.
void remove_time(Scene& scene, std::int32_t from, std::int32_t frames);

// ---------------------------------------------------------------- links

const Link* link_of(const Scene& scene, Thing thing);
bool can_link(const Scene& scene, Thing thing, Moment after);  // false if it would be a circle
bool link(Scene& scene, Thing thing, Moment after);            // as far apart as they are now. It replaces the old link
void unlink(Scene& scene, Thing thing);
void measure_links(Scene& scene);  // everything stays where it is, and the links learn the new distances

// `before` is the scene as it was the last time. What follows something that has moved goes along. If it was moved
// itself, only its distance changes. Links to things that are gone are removed.
void settle_links(Scene& scene, const Scene& before);

// Everything that a change of these moves too.
std::set<Thing> followers_of(const Scene& scene, const std::set<Thing>& things);

}  // namespace animation
