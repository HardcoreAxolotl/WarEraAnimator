#include "animation/events.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

#include "animation/random.hpp"

namespace animation {

// ---------------------------------------------------------------- fights

std::vector<double> loss_frames(const Scene& scene, const Group& group) {
    double from = group.fight_start, to = group.fight_end;  // when somebody shoots at it
    for (const Group& other : scene.groups) {
        if (other.target != group.id || other.id == group.id) continue;
        from = other.fight_start;
        to = other.fight_end;
    }
    const int losses = std::clamp(group.losses, 0, std::max(1, group.count));
    std::vector<double> frames;
    for (int i = 0; i < losses; ++i) frames.push_back(std::lerp(from, to, std::min((i + 1.0) / (losses + 0.35), 0.97)));
    return frames;
}

// The units in the order in which they are destroyed.
static std::vector<int> loss_order(const Group& group) {
    std::vector<int> order(static_cast<std::size_t>(std::max(1, group.count)));
    std::iota(order.begin(), order.end(), 0);
    std::ranges::sort(order, {}, [&](int i) { return random_at(group.id, i, 5); });
    return order;
}

std::vector<double> ends_of_units(const Scene& scene, const Group& group) {
    const std::vector<int> order = loss_order(group);
    const std::vector<double> losses = loss_frames(scene, group);
    std::vector<double> ends(order.size(), 1e12);
    for (std::size_t i = 0; i < losses.size(); ++i) ends[static_cast<std::size_t>(order[i])] = losses[i];
    return ends;
}

static double pace_of(const Group& group, int member, double rate) { return (1.1 + 0.8 * random_at(group.id, member, 1)) * rate; }

std::optional<Shot> shot_of(const Group& group, int member, int number, double rate, const std::vector<double>& dies, const std::vector<double>& enemies) {
    if (number < 0) return std::nullopt;
    const double fired = group.fight_start + (random_at(group.id, member, 2) + number + 0.25 * random_at(member, number, 3)) * pace_of(group, member, rate);
    if (fired >= group.fight_end || fired >= dies[static_cast<std::size_t>(member)]) return std::nullopt;
    // Aims at someone who is still there.
    const int count = static_cast<int>(enemies.size());
    const int first = static_cast<int>(random_at(member, number, group.id) * static_cast<float>(count));
    for (int i = 0; i < count; ++i) {
        const int target = (first + i) % count;
        if (enemies[static_cast<std::size_t>(target)] <= fired) continue;
        return Shot{fired, fired + (0.28 + 0.12 * random_at(member, number, 7)) * rate, target};
    }
    return std::nullopt;
}

int shots_until(const Group& group, int member, double frame, double rate) {
    return static_cast<int>(std::floor((frame - group.fight_start) / pace_of(group, member, rate)));
}

// ---------------------------------------------------------------- everything

std::vector<Event> events_of(const Scene& scene, unsigned kinds, const CanFire& can_fire) {
    std::vector<Event> events;
    const auto wanted = [&](EventKind kind) { return (kinds & only(kind)) != 0; };
    const auto add = [&](Event event) { if (wanted(event.kind) && event.frame <= scene.length) events.push_back(std::move(event)); };
    for (const RelationChange& change : scene.map.relations) {
        if (change.frame <= 0 && !change.announce) continue;  // it was always so
        const EventKind kind = change.relation == Relation::war ? EventKind::war : change.relation == Relation::ally ? EventKind::alliance : EventKind::peace;
        if (wanted(kind)) add({kind, static_cast<double>(change.frame), change.id, 0, {}, {change.a, change.b}});
    }
    if (wanted(EventKind::attack)) for (const Attack& attack : scene.map.attacks) add({EventKind::attack, static_cast<double>(attack.start), attack.id, 0, attack.region, {attack.attacker}});
    if (wanted(EventKind::capture)) for (const Capture& capture : scene.map.captures) add({EventKind::capture, static_cast<double>(capture.frame), capture.id, 0, capture.region, {capture.owner}});
    if (wanted(EventKind::marker)) for (const Marker& marker : scene.markers) add({EventKind::marker, static_cast<double>(marker.frame), marker.id});

    for (const Object& object : scene.objects) {
        if (object.hidden) continue;
        if (object.shape == Shape::path) {
            add({EventKind::leaving, static_cast<double>(object.path.depart), object.id});
            add({EventKind::arrival, static_cast<double>(object.path.arrive), object.id});
        }
        if (object.shape == Shape::unit && object.unit == "Explosion") add({EventKind::explosion, static_cast<double>(object.start), object.id});
        if (object.start > 0) add({EventKind::appears, static_cast<double>(object.start), object.id});
        if (object.end >= 0) add({EventKind::disappears, static_cast<double>(object.end), object.id});
    }
    for (const Group& group : scene.groups) {
        if (group.hidden) continue;
        const std::vector<std::string> countries = group.country.empty() ? std::vector<std::string>{} : std::vector{group.country};
        const auto exists = [&](double frame) { return frame >= group.start && (group.end < 0 || frame < group.end); };
        const Object* path = scene.path_of(group.follows);
        const double leaves = path ? path->path.depart : group.depart, arrives = path ? path->path.arrive : group.arrive;
        add({EventKind::leaving, leaves, group.id, 0, {}, countries});
        add({EventKind::arrival, arrives, group.id, 0, {}, countries});
        if (group.start > 0) add({EventKind::appears, static_cast<double>(group.start), group.id, 0, {}, countries});
        if (group.end >= 0) add({EventKind::disappears, static_cast<double>(group.end), group.id, 0, {}, countries});
        if (group.after == AfterArrival::explode && exists(arrives) && wanted(EventKind::explosion)) {
            {
            // Out of a base they come in waves, and hit in waves.
            const int waves = (path ? path->path.from_base : group.from_base) == 0 ? 1 : std::clamp(group.waves, 1, std::max(1, group.count)), each = (group.count + waves - 1) / waves;
            for (int i = 0; i < group.count; ++i) add({EventKind::explosion, std::max(leaves, arrives - static_cast<double>((group.count - 1) / each - i / each) * group.wave_gap), group.id, i, {}, countries});
        }
        }
        if (group.losses > 0 && wanted(EventKind::loss)) {
            const std::vector<double> losses = loss_frames(scene, group);
            const std::vector<int> order = loss_order(group);
            for (std::size_t i = 0; i < losses.size(); ++i) if (exists(losses[i])) add({EventKind::loss, losses[i], group.id, order[i], {}, countries});
        }
        const Group* target = group.target == group.id ? nullptr : scene.find_group(group.target);
        if (!target || !wanted(EventKind::shot) || !can_fire || !can_fire(group.unit)) continue;
        const std::vector<double> dies = ends_of_units(scene, group), enemies = ends_of_units(scene, *target);
        for (int member = 0; member < static_cast<int>(dies.size()); ++member) {
            const int last = shots_until(group, member, group.fight_end, scene.frames_per_second);
            for (int number = 0; number <= last; ++number) {
                const auto shot = shot_of(group, member, number, scene.frames_per_second, dies, enemies);
                if (shot && exists(shot->fired)) add({EventKind::shot, shot->fired, group.id, member, {}, countries});
            }
        }
    }
    std::ranges::stable_sort(events, {}, &Event::frame);
    return events;
}

}  // namespace animation
