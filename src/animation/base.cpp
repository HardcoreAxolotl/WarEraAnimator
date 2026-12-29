#include "animation/base.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "animation/random.hpp"

namespace animation {

// Nothing is written when it is already there, or saved projects would look changed.
static void put(Value& value, Spot spot) {
    if (std::hypot(value[0] - spot.x, value[1] - spot.y) > 0.005f) value[0] = spot.x, value[1] = spot.y;
}

void connect_bases(Scene& scene, const BodyOf& body_of, const Shore& shore) {
    const auto base_of = [&](int& id) -> const Object* {
        const Object* base = id == 0 ? nullptr : scene.find(id);
        if (base && base->shape == Shape::base && scene.on_board(*base)) return base;
        id = 0;
        return nullptr;
    };
    const auto place = [&](const Object& base, double frame, bool by_sea, float length) {
        const Scene::MapPlace at = scene.map_place(base, frame);
        if (by_sea && shore) if (const auto spot = shore({at.x, at.y}, length)) return *spot;
        return Spot{at.x, at.y};
    };
    for (Object& object : scene.objects) {
        if (object.shape != Shape::path) continue;
        Path& path = object.path;
        const Object* from = base_of(path.from_base);
        const Object* to = base_of(path.to_base);
        if ((!from && !to) || path.points.empty() || !scene.on_board(object)) continue;
        float ship = 0;  // the longest one that follows it
        for (const Group& group : scene.groups) if (group.follows == object.id && body_of(group.unit).domain == Domain::sea) ship = std::max(ship, group.length);
        for (const Object& one : scene.objects) if (one.follows == object.id && one.shape == Shape::unit && body_of(one.unit).domain == Domain::sea) ship = std::max(ship, one.width);
        const auto pull = [&](Value& point, const Object& base, double frame) {
            const Spot spot = place(base, frame, ship > 0, ship);
            const Value now = scene.from_object(object, point, path.depart);
            if (std::hypot(now[0] - spot.x, now[1] - spot.y) < 0.01f) return;
            if (const auto inside = scene.to_object(object, {spot.x, spot.y}, path.depart)) point = *inside;
        };
        if (from) pull(path.points.front(), *from, path.depart);
        if (to && path.points.size() > 1) pull(path.points.back(), *to, path.arrive);
    }
    for (Group& group : scene.groups) {
        const Object* from = base_of(group.from_base);
        const Object* to = base_of(group.to_base);
        if (scene.path_of(group.follows)) continue;  // the path decides
        const bool by_sea = (from || to) && body_of(group.unit).domain == Domain::sea;
        if (from) put(group.from, place(*from, group.depart, by_sea, group.length));
        if (to) put(group.to, place(*to, group.arrive, by_sea, group.length));
    }
}

void seat_members(const Scene& scene, Group& group, const Object& base) {
    const auto rides = [&](const Rider& rider) {
        return std::ranges::any_of(scene.groups, [&](const Group& other) { return other.id != group.id && std::ranges::contains(other.riders, rider); }) ||
               std::ranges::contains(scene.objects, rider, &Object::rider);
    };
    std::vector<Rider> free, busy;
    for (const UnitMember& one : base.army.people) {
        if (one.name.empty()) continue;
        Rider rider{one.name, one.picture};
        (rides(rider) ? busy : free).push_back(std::move(rider));
    }
    free.insert(free.end(), busy.begin(), busy.end());
    if (free.size() > static_cast<std::size_t>(group.count)) free.resize(static_cast<std::size_t>(group.count));
    group.riders = std::move(free);
}

std::vector<UnitMember> made_up_members(int count, int seed) {
    constexpr std::array first{"Iron", "Silent", "Desert", "Lucky", "Red", "Old", "Storm", "Night", "Steel", "Mad", "Frozen", "Golden", "Brave", "Tiny", "Wild", "Grey"};
    constexpr std::array second{"Wolf", "Falcon", "Badger", "Sergeant", "Otter", "Raven", "Tiger", "Gunner", "Fox", "Turtle", "Viper", "Major", "Bear", "Hawk", "Walrus", "Ghost"};
    constexpr int all = static_cast<int>(first.size() * second.size());
    std::vector<UnitMember> people;
    for (int i = 0; i < count; ++i) {
        // Goes through all names once before one comes again: 101 has no divisor in common with their number.
        const int name = (static_cast<int>(random_at(seed, 0, 1) * all) + i * 101) % all, round = i / all;
        UnitMember one;
        one.name = std::string(first[static_cast<std::size_t>(name) % first.size()]) + second[static_cast<std::size_t>(name) / first.size()] + (round > 0 ? std::to_string(round + 1) : "");
        one.level = 3 + static_cast<int>(27 * random_at(seed, i, 2));
        one.damage = std::round(one.level * one.level * (800 + 9000 * random_at(seed, i, 3)));
        one.commander = i < std::max(1, count / 6);
        people.push_back(std::move(one));
    }
    return people;
}

}  // namespace animation
