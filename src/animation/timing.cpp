#include "animation/timing.hpp"

#include <algorithm>
#include <cmath>

namespace animation {

constexpr double most_pixels = 60;  // for one frame

static void keep_inside(TimeView& view, double width, std::int32_t length) {
    const double seen = width / view.scale;
    view.first = std::clamp(view.first, 0.0, std::max(0.0, length - seen * 0.6));
}

void TimeView::update(double width, std::int32_t length) {
    const double all = std::max(width, 1.0) / std::max(length, 1);
    if (whole_film || scale <= 0) {
        first = 0;
        scale = all;
    }
    scale = std::clamp(scale, all * 0.5, std::max(most_pixels, all));
    keep_inside(*this, width, length);
}

void TimeView::zoom(double factor, double x, double width, std::int32_t length) {
    const double all = std::max(width, 1.0) / std::max(length, 1), frame = frame_at(x);
    const double wanted = scale * factor;
    whole_film = wanted <= all;  // zoomed out completely
    scale = std::clamp(wanted, all, std::max(most_pixels, all));
    first = whole_film ? 0 : frame - x / scale;
    keep_inside(*this, width, length);
}

void TimeView::move(double frames, double width, std::int32_t length) {
    const double before = first;
    first += frames;
    keep_inside(*this, width, length);
    if (first != before) whole_film = false;
}

void TimeView::show(double frame, double width, std::int32_t length) {
    const double seen = width / scale;
    if (frame >= first && frame <= first + seen) return;
    move(frame - seen * (frame > first ? 0.15 : 0.5) - first, width, length);
}

std::int32_t label_step(double scale, double room, double frames_per_second) {
    const auto second = std::max(1, static_cast<std::int32_t>(std::lround(frames_per_second)));
    for (const std::int32_t step : {1, 2, 5, 10}) if (step < second && step * scale >= room) return step;
    for (const std::int32_t seconds : {1, 2, 5, 10, 30, 60, 120, 300, 600}) if (second * seconds * scale >= room) return second * seconds;
    return second * 1800;
}

Snapped snap(double moved, const std::vector<std::int32_t>& dragged, const std::vector<std::int32_t>& targets, double reach) {
    Snapped best{.moved = static_cast<std::int32_t>(std::lround(moved)), .to = {}};
    double closest = reach;
    for (const std::int32_t frame : dragged) {
        for (const std::int32_t target : targets) {
            const double far = std::abs(frame + moved - target);
            if (far >= closest) continue;
            closest = far;
            best = {.moved = target - frame, .to = target};
        }
    }
    return best;
}

std::vector<std::int32_t> moments(const Scene& scene, int id) {
    std::vector<std::int32_t> frames;
    const auto add_end = [&](std::int32_t end) { if (end >= 0) frames.push_back(end); };
    const auto add_track = [&](const Track& track) { for (const Key& key : track.keys) frames.push_back(key.frame); };
    for (const Object& object : scene.objects) {
        if (id != 0 && object.id != id) continue;
        frames.push_back(object.start);
        add_end(object.end);
        for (const Track& track : object.tracks) add_track(track);
        add_track(object.view);
        for (const Effect& effect : object.effects) frames.insert(frames.end(), {effect.start, effect.end});
        if (object.shape == Shape::battle) frames.insert(frames.end(), {object.battle.start, object.battle.end});
        if (object.shape == Shape::path) frames.insert(frames.end(), {object.path.depart, object.path.arrive});
        if (object.shape == Shape::camera && id != 0) for (const CameraCut& cut : scene.cuts) if (cut.camera == id) frames.push_back(cut.frame);
    }
    for (const Group& group : scene.groups) {
        if (id != 0 && group.id != id) continue;
        const Object* path = scene.path_of(group.follows);
        frames.insert(frames.end(), {group.start, path ? path->path.depart : group.depart, path ? path->path.arrive : group.arrive});
        add_end(group.end);
        if (group.target != 0) frames.insert(frames.end(), {group.fight_start, group.fight_end});
    }
    if (id == 0) {
        for (const CameraCut& cut : scene.cuts) frames.push_back(cut.frame);
        for (const Marker& marker : scene.markers) frames.push_back(marker.frame);
        for (const Sound& sound : scene.sounds) frames.insert(frames.end(), {sound.start, sound.end});
        for (const Capture& capture : scene.map.captures) frames.push_back(capture.frame);
        for (const RelationChange& change : scene.map.relations) frames.push_back(change.frame);
        for (const Attack& attack : scene.map.attacks) {
            frames.push_back(attack.start);
            add_end(attack.end);
        }
    }
    std::erase_if(frames, [&](std::int32_t frame) { return frame > scene.length; });
    std::ranges::sort(frames);
    const auto repeated = std::ranges::unique(frames);
    frames.erase(repeated.begin(), repeated.end());
    return frames;
}

std::optional<std::int32_t> next_moment(const std::vector<std::int32_t>& moments, std::int32_t frame, bool forward) {
    if (forward) {
        const auto found = std::ranges::upper_bound(moments, frame);
        return found == moments.end() ? std::nullopt : std::optional(*found);
    }
    const auto found = std::ranges::lower_bound(moments, frame);
    return found == moments.begin() ? std::nullopt : std::optional(*std::prev(found));
}

void drop_keys(Track& track, const std::vector<Key*>& moved) {
    const auto was_moved = [&](const Key& key) { return std::ranges::find(moved, &key) != moved.end(); };
    track.sort();
    for (auto key = track.keys.begin(); key != track.keys.end();) {
        const auto same = std::ranges::count(track.keys, key->frame, &Key::frame);
        const bool other_moved = std::ranges::any_of(track.keys, [&](const Key& other) { return &other != &*key && other.frame == key->frame && was_moved(other); });
        // Never two on one frame, also if both were moved.
        const bool goes = same > 1 && other_moved && (!was_moved(*key) || std::next(key) == track.keys.end() || std::next(key)->frame != key->frame);
        key = goes ? track.keys.erase(key) : std::next(key);
    }
}

std::vector<CopiedKey> copy_keys(const Scene& scene, const std::vector<Key*>& keys) {
    std::vector<CopiedKey> copied;
    const auto look = [&](int object, int number, const Track& track) {
        for (const Key& key : track.keys) if (std::ranges::find(keys, &key) != keys.end()) copied.push_back({object, number, key});
    };
    for (const Object& object : scene.objects) {
        for (std::size_t i = 0; i < object.tracks.size(); ++i) look(object.id, static_cast<int>(i), object.tracks[i]);
        look(object.id, -1, object.view);
    }
    if (copied.empty()) return copied;
    const std::int32_t first = std::ranges::min_element(copied, {}, [](const CopiedKey& one) { return one.key.frame; })->key.frame;
    for (CopiedKey& one : copied) one.key.frame -= first;
    return copied;
}

std::vector<Key*> paste_keys(Scene& scene, const std::vector<CopiedKey>& copied, std::int32_t frame, int onto) {
    std::vector<Key*> made;
    const bool from_one = std::ranges::all_of(copied, [&](const CopiedKey& one) { return one.object == copied.front().object; });
    for (const CopiedKey& one : copied) {
        Object* object = scene.find(from_one && scene.find(onto) ? onto : one.object);
        if (!object || (one.track < 0) != (object->shape == Shape::camera)) continue;  // a camera has other keys
        Track& track = one.track < 0 ? object->view : object->tracks[static_cast<std::size_t>(one.track)];
        Key& key = track.set_key(frame + one.key.frame, one.key.value);
        key.ease = one.key.ease;
        key.arc = one.key.arc;
        made.push_back(&key);
    }
    return made;
}

}  // namespace animation
