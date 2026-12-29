#include "animation/links.hpp"

#include <algorithm>
#include <utility>

namespace animation {

void give_ids(Scene& scene) {
    const auto give = [&](auto& things) { for (auto& thing : things) if (thing.id == 0) thing.id = scene.next_id++; };
    give(scene.map.captures);
    give(scene.map.relations);
    give(scene.map.attacks);
    give(scene.sounds);
    give(scene.cuts);
    give(scene.markers);
    give(scene.campaigns);
}

// ---------------------------------------------------------------- where things are in time

template <class List>
static auto* with_id(List& things, int id) {
    const auto found = std::ranges::find_if(things, [id](const auto& thing) { return thing.id == id; });
    return found == things.end() ? nullptr : &*found;
}

std::optional<Span> span_of(const Scene& scene, Thing thing) {
    const auto [id, part] = thing;
    const auto until = [&](std::int32_t end) { return end < 0 ? scene.length : end; };
    if (id == 0) return part == Part::whole ? std::optional(Span{0, scene.length}) : std::nullopt;
    if (const Object* object = scene.find(id)) {
        if (part == Part::whole) return Span{object->start, until(object->end)};
        if (part == Part::fight && object->shape == Shape::battle) return Span{object->battle.start, until(object->battle.end)};
        if (part == Part::travel && object->shape == Shape::path) return Span{object->path.depart, until(object->path.arrive)};
        return std::nullopt;
    }
    if (const Group* group = scene.find_group(id)) {
        if (part == Part::fight && group->target != 0) return Span{group->fight_start, until(group->fight_end)};
        if (part != Part::whole) return std::nullopt;
        if (const Object* path = scene.path_of(group->follows)) return Span{path->path.depart, until(path->path.arrive)};
        return Span{group->depart, until(group->arrive)};
    }
    if (part != Part::whole) return std::nullopt;
    if (const Campaign* campaign = scene.find_campaign(id)) {
        Span all{campaign->start, campaign->start};
        // Through the lists only once: there can be thousands of captures.
        std::vector<int> things = campaign->things;
        std::ranges::sort(things);
        const auto add = [&](const auto& list, const auto& end) { for (const auto& one : list) if (std::ranges::binary_search(things, one.id)) all.end = std::max(all.end, end(one)); };
        add(scene.map.captures, [](const Capture& one) { return one.frame + one.length; });
        add(scene.map.attacks, [&](const Attack& one) { return until(one.end); });
        add(scene.map.relations, [](const RelationChange& one) { return one.frame; });
        add(scene.sounds, [&](const Sound& one) { return until(one.end); });
        add(scene.groups, [&](const Group& one) { return span_of(scene, {one.id})->end; });
        add(scene.objects, [&](const Object& one) { return until(one.end); });
        return all;
    }
    if (const Capture* capture = with_id(scene.map.captures, id)) return Span{capture->frame, capture->frame + capture->length};
    if (const RelationChange* change = with_id(scene.map.relations, id)) return Span{change->frame, change->frame};
    if (const Attack* attack = with_id(scene.map.attacks, id)) return Span{attack->start, until(attack->end)};
    if (const Sound* sound = with_id(scene.sounds, id)) return Span{sound->start, until(sound->end)};
    if (const CameraCut* cut = with_id(scene.cuts, id)) return Span{cut->frame, cut->frame + cut->fly};
    if (const Marker* marker = with_id(scene.markers, id)) return Span{marker->frame, marker->frame};
    return std::nullopt;
}

std::optional<std::int32_t> frame_of(const Scene& scene, Moment moment) {
    // The end of an attack takes long to find, and mostly it is not needed.
    if (const Campaign* campaign = moment.end ? nullptr : scene.find_campaign(moment.thing.id)) return moment.thing.part == Part::whole ? std::optional(campaign->start) : std::nullopt;
    const auto span = span_of(scene, moment.thing);
    return span ? std::optional(moment.end ? span->end : span->start) : std::nullopt;
}

std::int32_t* start_of(Scene& scene, Thing thing) {
    const auto [id, part] = thing;
    if (id == 0 || !span_of(scene, thing)) return nullptr;
    if (Object* object = scene.find(id)) return part == Part::fight ? &object->battle.start : part == Part::travel ? &object->path.depart : &object->start;
    if (Group* group = scene.find_group(id)) return part == Part::fight ? &group->fight_start : scene.path_of(group->follows) ? nullptr : &group->depart;
    if (Campaign* campaign = scene.find_campaign(id)) return &campaign->start;
    if (Capture* capture = with_id(scene.map.captures, id)) return &capture->frame;
    if (RelationChange* change = with_id(scene.map.relations, id)) return &change->frame;
    if (Attack* attack = with_id(scene.map.attacks, id)) return &attack->start;
    if (Sound* sound = with_id(scene.sounds, id)) return &sound->start;
    if (CameraCut* cut = with_id(scene.cuts, id)) return &cut->frame;
    return &with_id(scene.markers, id)->frame;
}

// ---------------------------------------------------------------- all frames of a film

std::vector<FrameOf> all_frames(Scene& scene) {
    std::vector<FrameOf> frames;
    const auto add = [&](std::int32_t& frame, Thing thing, FrameKind kind, bool always = false) {
        if (kind != FrameKind::end || frame >= 0) frames.push_back({&frame, thing, kind, always});
    };
    const auto add_both = [&](std::int32_t& start, std::int32_t& end, Thing thing, bool always = false) {
        add(start, thing, FrameKind::start, always);
        add(end, thing, FrameKind::end);
    };
    for (Object& object : scene.objects) {
        add_both(object.start, object.end, {object.id}, true);
        for (Track& track : object.tracks) for (Key& key : track.keys) add(key.frame, {object.id}, FrameKind::key);
        for (Key& key : object.view.keys) add(key.frame, {object.id}, FrameKind::key);
        for (Effect& effect : object.effects) add_both(effect.start, effect.end, {object.id});
        if (object.shape == Shape::battle) add_both(object.battle.start, object.battle.end, {object.id, Part::fight});
        if (object.shape == Shape::path) add_both(object.path.depart, object.path.arrive, {object.id, Part::travel});
    }
    for (Group& group : scene.groups) {
        add_both(group.start, group.end, {group.id}, true);
        if (!scene.path_of(group.follows)) add_both(group.depart, group.arrive, {group.id});
        if (group.target != 0) add_both(group.fight_start, group.fight_end, {group.id, Part::fight});
    }
    for (Capture& capture : scene.map.captures) add(capture.frame, {capture.id}, FrameKind::start);
    for (RelationChange& change : scene.map.relations) add(change.frame, {change.id}, FrameKind::start, true);
    for (Attack& attack : scene.map.attacks) add_both(attack.start, attack.end, {attack.id});
    for (Sound& sound : scene.sounds) add_both(sound.start, sound.end, {sound.id}, sound.kind == SoundKind::music);
    for (CameraCut& cut : scene.cuts) add(cut.frame, {cut.id}, FrameKind::start);
    for (Marker& marker : scene.markers) add(marker.frame, {marker.id}, FrameKind::start);
    for (Campaign& campaign : scene.campaigns) add(campaign.start, {campaign.id}, FrameKind::start);
    return frames;
}

void keep_order(Scene& scene) {
    const auto later = [](std::int32_t start, std::int32_t& end) { if (end >= 0) end = std::max(end, start + 1); };
    for (Object& object : scene.objects) {
        later(object.start, object.end);
        for (Effect& effect : object.effects) later(effect.start, effect.end);
        later(object.path.depart, object.path.arrive);
        later(object.battle.start, object.battle.end);
        for (Track& track : object.tracks) track.sort();
        object.view.sort();
    }
    for (Group& group : scene.groups) {
        later(group.start, group.end);
        later(group.depart, group.arrive);
        later(group.fight_start, group.fight_end);
    }
    for (Attack& attack : scene.map.attacks) later(attack.start, attack.end);
    for (Sound& sound : scene.sounds) later(sound.start, sound.end);
}

void shift(Scene& scene, Thing thing, std::int32_t frames) {
    if (frames == 0) return;
    // Most things have only one or two frames, and then there is no need to look through the whole film.
    if (!scene.find(thing.id) && !scene.find_group(thing.id)) {
        std::int32_t* start = start_of(scene, thing);
        if (!start) return;
        frames = std::max(frames, -*start);
        *start += frames;
        if (Attack* attack = with_id(scene.map.attacks, thing.id); attack && attack->end >= 0) attack->end += frames;
        if (Sound* sound = with_id(scene.sounds, thing.id); sound && sound->end >= 0) sound->end += frames;
        return;
    }
    std::vector<std::int32_t*> moved;
    const Group* group = scene.find_group(thing.id);
    for (const FrameOf& one : all_frames(scene)) {
        const bool comes_along = one.thing == thing || (one.thing.id == thing.id && thing.part == Part::whole && !link_of(scene, one.thing));
        if (!comes_along || (group && one.frame == &group->start && group->start == 0)) continue;  // it stands there from the first frame on
        moved.push_back(one.frame);
    }
    for (const std::int32_t* frame : moved) frames = std::max(frames, -*frame);  // nothing happens before the film
    for (std::int32_t* frame : moved) *frame += frames;
}

void insert_time(Scene& scene, std::int32_t at, std::int32_t frames) {
    at = std::clamp(at, 0, scene.length);
    if (frames <= 0) return;
    for (Capture& capture : scene.map.captures) if (capture.frame < at && at < capture.frame + capture.length) capture.length += frames;
    for (CameraCut& cut : scene.cuts) if (cut.frame < at && at < cut.frame + cut.fly) cut.fly += frames;
    // What ends here ends before the new time, and what begins here begins after it.
    const auto moves = [&](std::int32_t frame, FrameKind kind) { return kind == FrameKind::end ? frame > at : frame >= at; };
    for (const FrameOf& one : all_frames(scene)) if (moves(*one.frame, one.kind) && !(one.always && *one.frame == 0)) *one.frame += frames;
    Calendar& calendar = scene.map.calendar;
    if (calendar.start > 0 && moves(calendar.start, FrameKind::start)) calendar.start += frames;
    if (moves(calendar.end, FrameKind::end)) calendar.end += frames;
    scene.length += frames;
    measure_links(scene);
}

void remove_time(Scene& scene, std::int32_t from, std::int32_t frames) {
    from = std::clamp(from, 0, scene.length);
    const std::int32_t to = std::min({from + frames, scene.length, from + scene.length - 10});  // a film has at least 10 frames
    frames = to - from;
    if (frames <= 0) return;
    const auto only_there = [&](std::int32_t start, std::int32_t end) { return start >= from && end >= 0 && end <= to; };
    std::vector<int> gone;
    for (const Object& object : scene.objects) if (only_there(object.start, object.end)) gone.push_back(object.id);
    for (const Group& group : scene.groups) if (only_there(group.start, group.end)) gone.push_back(group.id);
    for (const int id : gone) scene.remove(id);
    scene.map.attacks.remove_if([&](const Attack& attack) { return only_there(attack.start, attack.end); });
    scene.sounds.remove_if([&](const Sound& sound) { return only_there(sound.start, sound.end); });
    scene.markers.remove_if([&](const Marker& marker) { return marker.frame > from && marker.frame < to; });
    // Of the cameras that are switched to in there, only the last one still matters.
    const CameraCut* last = nullptr;
    const auto inside = [&](std::int32_t frame) { return frame >= from && frame <= to; };
    for (const CameraCut& cut : scene.cuts) if (inside(cut.frame) && (!last || cut.frame >= last->frame)) last = &cut;
    scene.cuts.remove_if([&](const CameraCut& cut) { return inside(cut.frame) && &cut != last; });

    // The film goes on with how things are at the end of the piece.
    const auto cut_track = [&](Track& track) {
        const Key* last_key = nullptr;
        for (const Key& key : track.keys) if (inside(key.frame)) last_key = &key;
        if (!last_key) return;
        const Value value = track.at(to);
        Key kept = *last_key;
        track.keys.remove_if([&](const Key& key) { return inside(key.frame); });
        Key& key = track.set_key(to, value);
        key.ease = kept.ease;
        key.arc = kept.arc;
    };
    for (Object& object : scene.objects) {
        object.effects.remove_if([&](const Effect& effect) { return only_there(effect.start, effect.end); });
        for (Track& track : object.tracks) cut_track(track);
        cut_track(object.view);
    }
    const auto now = [&](std::int32_t frame) { return frame <= from ? frame : frame >= to ? frame - frames : from; };
    for (Capture& capture : scene.map.captures) if (!inside(capture.frame)) capture.length = std::max(1, now(capture.frame + capture.length) - now(capture.frame));
    for (CameraCut& cut : scene.cuts) if (!inside(cut.frame)) cut.fly = std::max(0, now(cut.frame + cut.fly) - now(cut.frame));
    for (const FrameOf& one : all_frames(scene)) *one.frame = now(*one.frame);
    scene.map.calendar.start = now(scene.map.calendar.start);
    scene.map.calendar.end = now(scene.map.calendar.end);
    scene.length -= frames;
    keep_order(scene);
    measure_links(scene);
}

// ---------------------------------------------------------------- links

static Thing thing_of(const Link& link) { return {link.id, link.part}; }
static Moment target_of(const Link& link) { return {{link.to, link.to_part}, link.to_end}; }

const Link* link_of(const Scene& scene, Thing thing) {
    const auto found = std::ranges::find(scene.links, thing, thing_of);
    return found == scene.links.end() ? nullptr : &*found;
}

// What decides when this thing happens, or nothing if it decides itself. There is never more than one.
static std::optional<Thing> decided_by(const Scene& scene, Thing thing) {
    if (const Link* link = link_of(scene, thing)) return target_of(*link).thing;
    if (thing.part != Part::whole) return Thing{thing.id};
    const Group* group = scene.find_group(thing.id);
    if (group && scene.path_of(group->follows)) return Thing{group->follows, Part::travel};
    return std::nullopt;
}

bool can_link(const Scene& scene, Thing thing, Moment after) {
    if (!frame_of(scene, {thing}) || !frame_of(scene, {after.thing}) || thing.id == 0) return false;
    if (const Group* group = scene.find_group(thing.id); group && thing.part == Part::whole && scene.path_of(group->follows)) return false;  // the path has the times
    std::optional<Thing> one = after.thing;
    for (std::size_t steps = 0; one && steps < 2 * scene.links.size() + 4; ++steps) {
        if (*one == thing) return false;
        one = decided_by(scene, *one);
    }
    return !one;
}

bool link(Scene& scene, Thing thing, Moment after) {
    Scene without = scene;  // the old link may be a part of the circle
    unlink(without, thing);
    if (!can_link(without, thing, after)) return false;
    unlink(scene, thing);
    scene.links.push_back({thing.id, thing.part, after.thing.id, after.thing.part, after.end, span_of(scene, thing)->start - *frame_of(scene, after)});
    return true;
}

void unlink(Scene& scene, Thing thing) { std::erase_if(scene.links, [&](const Link& link) { return thing_of(link) == thing; }); }

void measure_links(Scene& scene) {
    for (Link& link : scene.links) {
        const auto span = span_of(scene, thing_of(link));
        const auto target = frame_of(scene, target_of(link));
        if (span && target) link.offset = span->start - *target;
    }
}

void settle_links(Scene& scene, const Scene& before) {
    give_ids(scene);
    // An attack without anything left is gone.
    for (Campaign& campaign : scene.campaigns) std::erase_if(campaign.things, [&](int id) { return id == campaign.id || !frame_of(scene, {id}); });
    scene.campaigns.remove_if([](const Campaign& campaign) { return campaign.things.empty(); });
    if (scene.links.empty()) return;
    // One by one: a link that is not possible any more would otherwise be followed.
    std::vector<Link> links = std::exchange(scene.links, {});
    for (const Link& link : links) if (!link_of(scene, thing_of(link)) && can_link(scene, thing_of(link), target_of(link))) scene.links.push_back(link);

    // First those that others wait for.
    std::vector<std::pair<int, std::size_t>> order;
    for (std::size_t i = 0; i < scene.links.size(); ++i) {
        int steps = 0;
        for (std::optional<Thing> one = thing_of(scene.links[i]); one; one = decided_by(scene, *one)) ++steps;
        order.emplace_back(steps, i);
    }
    std::ranges::sort(order);
    for (const auto& [steps, number] : order) {
        Link& link = scene.links[number];
        const Thing thing = thing_of(link);
        const std::int32_t now = *frame_of(scene, {thing}), target = *frame_of(scene, target_of(link));
        const auto was = frame_of(before, {thing});
        const Link* old = link_of(before, thing);
        if (was && old && *old == link && *was != now) link.offset = now - target;
        else shift(scene, thing, target + link.offset - now);
    }
}

std::set<Thing> followers_of(const Scene& scene, const std::set<Thing>& things) {
    std::set<Thing> found;
    for (const Link& link : scene.links) {
        std::optional<Thing> one = target_of(link).thing;
        for (std::size_t steps = 0; one && steps < 2 * scene.links.size() + 4; ++steps) {
            if (things.contains(*one)) {
                found.insert(thing_of(link));
                break;
            }
            one = decided_by(scene, *one);
        }
    }
    return found;
}

}  // namespace animation
