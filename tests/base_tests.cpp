// Military units on the board: what comes out of them, waves, and what happens when they move.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <vector>

#include "animation/base.hpp"
#include "animation/clipboard.hpp"
#include "animation/march.hpp"
#include "animation/project.hpp"
#include "warera/units.hpp"

using namespace animation;

static int failures = 0;
static const char* now_testing = "";
#define CHECK(condition) ((condition) ? void() : (++failures, void(std::printf("%s, line %d: %s\n", now_testing, __LINE__, #condition))))

constexpr Body tank{Domain::land, 0.6f, false};
constexpr Body ship{Domain::sea, 0.3f, false};
constexpr Body jet{Domain::air, 0.72f, false};
constexpr Body missile{Domain::air, 0.3f, false};

static Group from_base(int count = 5) {
    Group group;
    group.count = count;
    group.length = 100;
    group.depart = 10;
    group.arrive = 250;
    group.from = {0, 0};
    group.to = {4000, 1000};
    group.from_base = 1;
    return group;
}

// The frame on which each unit is first seen.
static std::vector<int> first_seen(const March& march, int count) {
    std::vector<int> seen(static_cast<std::size_t>(count), 9999);
    for (int frame = 0; frame < 600; ++frame) for (int i = 0; i < count; ++i) if (march.shown(i, frame, 1) > 0) seen[static_cast<std::size_t>(i)] = std::min(seen[static_cast<std::size_t>(i)], frame);
    return seen;
}

static void nobody_is_seen_before_their_turn() {
    for (const Body& body : {tank, jet}) {
        for (const AfterArrival after : {AfterArrival::stand, AfterArrival::circle, AfterArrival::explode, AfterArrival::fly_on}) {
            Group group = from_base();
            group.after = after;
            const March march(group, body, {});
            const std::vector<int> seen = first_seen(march, group.count);
            for (int i = 0; i < group.count; ++i) {
                CHECK(seen[static_cast<std::size_t>(i)] > group.depart && seen[static_cast<std::size_t>(i)] < group.arrive);
                const Stand stand = march.at(i, seen[static_cast<std::size_t>(i)], 1);
                CHECK(std::hypot(stand.x, stand.y) < 80);  // it comes out of the base and nowhere else
                CHECK(march.shown(i, group.arrive + 1, 1) == 1);
            }
            for (int i = 1; i < group.count; ++i) CHECK(seen[static_cast<std::size_t>(i)] > seen[static_cast<std::size_t>(i - 1)]);  // one after another
        }
    }
    Group usual = from_base();
    usual.from_base = 0;
    CHECK(March(usual, tank, {}).shown(3, 0, 1) == 1);
}

static void nobody_drives_through_another_at_the_gate() {
    for (const int count : {1, 5, 12, 40}) {
        for (const int waves : {1, 4}) {
            Group group = from_base(count);
            group.waves = waves;
            group.wave_gap = 30;
            const March march(group, tank, {});
            float closest = 1e9f;
            for (int frame = 0; frame <= 270; ++frame) {
                std::vector<Stand> out;
                for (int i = 0; i < count; ++i) if (march.shown(i, frame, 1) > 0) out.push_back(march.at(i, frame, 1));
                for (std::size_t i = 0; i < out.size(); ++i) for (std::size_t j = 0; j < i; ++j) closest = std::min(closest, std::hypot(out[i].x - out[j].x, out[i].y - out[j].y));
            }
            if (closest < 55) std::printf("  %d in %d waves: %.0f\n", count, waves, closest);
            CHECK(closest >= 55);
            for (int i = 0; i < count; ++i) CHECK(march.arrival(i) <= group.arrive + 0.5);
        }
    }
}

static void waves_come_one_after_another() {
    for (const AfterArrival after : {AfterArrival::stand, AfterArrival::explode}) {
        Group group = from_base(12);
        group.waves = 4;
        group.wave_gap = 45;
        group.arrive = 400;
        group.after = after;
        const March march(group, after == AfterArrival::stand ? tank : missile, {});
        const std::vector<int> seen = first_seen(march, group.count);
        for (int wave = 1; wave < 4; ++wave) {
            const int gap = seen[static_cast<std::size_t>(wave * 3)] - seen[static_cast<std::size_t>(wave * 3 - 3)];
            if (std::abs(gap - 45) > 8) std::printf("  wave %d comes %d frames later\n", wave, gap);
            CHECK(std::abs(gap - 45) <= 8);
            CHECK(seen[static_cast<std::size_t>(wave * 3)] - seen[static_cast<std::size_t>(wave * 3 - 1)] > 10);  // and there is a pause between them
        }
    }
    // More than fits in the time: all of them still arrive.
    Group group = from_base(20);
    group.waves = 10;
    group.wave_gap = 300;
    const March march(group, tank, {});
    for (int i = 0; i < group.count; ++i) CHECK(march.arrival(i) <= group.arrive + 0.5 && march.shown(i, group.arrive, 1) == 1);
}

static void they_drive_into_a_base_and_are_gone() {
    for (const bool also_from : {false, true}) {
        for (const Body& body : {tank, jet}) {
            Group group = from_base(6);
            group.from_base = also_from ? 1 : 0;
            group.to_base = 2;
            if (body.domain == Domain::air) group.after = AfterArrival::circle;
            const March march(group, body, {});
            int seen = 0;
            for (int i = 0; i < group.count; ++i) {
                seen += march.shown(i, 150, 1) > 0;
                for (int frame = 0; frame < 300; ++frame) {
                    const float shown = march.shown(i, frame, 1);
                    if (shown <= 0) continue;
                    const Stand stand = march.at(i, frame, 1);
                    CHECK((stand.x - 4000) * 4 + (stand.y - 1000) < 300);  // nobody comes out behind it
                }
                if (body.domain == Domain::land) CHECK(march.shown(i, group.arrive, 1) == 0);
            }
            CHECK(seen > 2);
        }
    }
}

static Scene with_base() {
    Scene scene;
    Object& base = scene.add(Shape::base, "Base");
    base.on_map = true;
    base.track(Property::position).base = {500, 300};
    return scene;
}

static BodyOf bodies() { return [](const std::string& unit) { return unit == "Warship" ? ship : tank; }; }

static void the_start_moves_with_the_base() {
    Scene scene = with_base();
    const int base = scene.objects.front().id;
    Object& path = scene.add(Shape::path, "Path");
    path.on_map = true;
    path.track(Property::position).base = {100, 100};
    path.path.points = {{0, 0}, {1000, 0}};
    path.path.from_base = base;
    const int path_id = path.id;
    Group& group = scene.add_group("Tank");
    group.from = {0, 0};
    group.to = {2000, 0};
    group.from_base = base;
    connect_bases(scene, bodies(), {});
    const auto start = [&] { return scene.from_object(*scene.find(path_id), scene.find(path_id)->path.points.front(), 0); };
    CHECK(std::hypot(start()[0] - 500, start()[1] - 300) < 0.01f && std::hypot(scene.groups.front().from[0] - 500, scene.groups.front().from[1] - 300) < 0.01f);
    const Value end = scene.from_object(*scene.find(path_id), scene.find(path_id)->path.points.back(), 0);
    scene.find(base)->track(Property::position).base = {-200, 50};
    connect_bases(scene, bodies(), {});
    CHECK(std::hypot(start()[0] + 200, start()[1] - 50) < 0.01f && scene.groups.front().from[0] == -200);
    CHECK(scene.from_object(*scene.find(path_id), scene.find(path_id)->path.points.back(), 0) == end);  // the rest stays
    const Scene settled = scene;
    connect_bases(scene, bodies(), {});
    CHECK(scene == settled);  // nothing changes by itself

    // Whoever follows the path comes out of the base too.
    Object& single = scene.add(Shape::unit, "One");
    single.on_map = true;
    single.unit = "Tank";
    single.width = 50;
    single.follows = path_id;
    scene.find(path_id)->path.depart = 20;
    scene.find(path_id)->path.arrive = 120;
    CHECK(scene.out_of_base(single, 10) == 0 && scene.out_of_base(single, 20) == 0 && scene.out_of_base(single, 22) > 0 && scene.out_of_base(single, 70) == 1);
    Group follower;
    follower.follows = path_id;
    CHECK(route_of(scene, follower) && follower.from_base == base);

    scene.remove(base);
    CHECK(scene.find(path_id)->path.from_base == 0 && scene.groups.front().from_base == 0);
}

static void ships_leave_from_the_shore() {
    Scene scene = with_base();
    Group& group = scene.add_group("Warship");
    group.from_base = scene.objects.front().id;
    connect_bases(scene, bodies(), [](Spot base, float) { return std::optional(Spot{base.x + 90, base.y}); });
    CHECK(group.from[0] == 590 && group.from[1] == 300);
    group.unit = "Tank";
    connect_bases(scene, bodies(), [](Spot base, float) { return std::optional(Spot{base.x + 90, base.y}); });
    CHECK(group.from[0] == 500);
}

static void bases_are_saved_and_copied() {
    Scene scene = with_base();
    Object& base = scene.objects.front();
    base.player = {.name = "Night Owls", .is_unit = true};
    base.army = {.people = {{"Ann", 22, 5e6, true, "ann.png"}, {"Bob", 3, 12, false, ""}}, .headquarters = 4, .dormitories = 5, .type = "State Army", .announcement = "Attack at dawn"};
    Object& path = scene.add(Shape::path, "Path");
    path.on_map = true;
    path.path.points = {{0, 0}, {1000, 0}};
    path.path.from_base = 1;
    Group& group = scene.add_group("Tank");
    group.from_base = 1;
    group.waves = 3;
    group.wave_gap = 77;
    const auto file = std::filesystem::temp_directory_path() / "base_tests.json";
    save_project(scene, file);
    const Scene loaded = load_project(file);
    CHECK(loaded == scene);
    std::filesystem::remove(file);

    const std::vector<int> pasted = paste_things(scene, copy_things(scene, {1, path.id, group.id}));
    CHECK(pasted.size() == 3 && scene.find(pasted[1])->path.from_base == pasted[0] && scene.find_group(pasted[2])->from_base == pasted[0]);
}

static void members_ride_units() {
    Scene scene = with_base();
    scene.objects.front().army.people = {{"Ann", 22, 5e6, true, "ann.png"}, {"Bob", 3, 12, false, ""}, {"", 1, 0, false, ""}, {"Cem", 5, 3, false, ""}};
    Group& tanks = scene.add_group("Tank");
    Group& jets = scene.add_group("Jet");
    tanks.count = 2, jets.count = 5;
    seat_members(scene, tanks, scene.objects.front());
    CHECK((tanks.riders == std::vector<Rider>{{"Ann", "ann.png"}, {"Bob", ""}}));
    seat_members(scene, jets, scene.objects.front());  // the one who is free first, nobody twice, and nobody without a name
    CHECK((jets.riders == std::vector<Rider>{{"Cem", ""}, {"Ann", "ann.png"}, {"Bob", ""}}));
    seat_members(scene, tanks, scene.objects.front());  // their own seats do not count
    CHECK(tanks.riders.size() == 2 && tanks.riders[0].name == "Ann");
    tanks.rider_names = false;
    Object& one = scene.add(Shape::unit, "One");
    one.rider = {"Ann", "ann.png"};
    one.rider_name = false;
    const auto file = std::filesystem::temp_directory_path() / "rider_tests.json";
    save_project(scene, file);
    CHECK(load_project(file) == scene);
    std::filesystem::remove(file);
}

static void members_can_be_made_up() {
    const std::vector<UnitMember> people = made_up_members(12, 7);
    CHECK(people.size() == 12 && people == made_up_members(12, 7) && !(people == made_up_members(12, 8)));
    CHECK(std::ranges::count_if(people, &UnitMember::commander) >= 1);
    for (const UnitMember& one : people) CHECK(!one.name.empty() && one.level > 0 && std::ranges::count(people, one.name, &UnitMember::name) == 1);
}

static void units_of_the_game_can_be_filtered() {
    using warera::RealUnit;
    const auto unit = [](std::string name, std::string country, std::vector<std::string> members, int level, double weekly) {
        RealUnit made;
        made.name = std::move(name), made.country = std::move(country), made.members = std::move(members), made.level = level, made.weekly = weekly;
        return made;
    };
    const std::vector<RealUnit> all{unit("Night Owls", "a", {"1", "2", "3"}, 5, 100), unit("Day Owls", "b", {"4"}, 9, 900), unit("Foxes", "a", {}, 1, 500)};
    using Found = std::vector<std::size_t>;
    CHECK((warera::find_units(all, {}) == Found{1, 2, 0}));  // the most damage first
    warera::UnitFilter filter;
    filter.name = "OWL";
    CHECK((warera::find_units(all, filter) == Found{1, 0}));
    filter.country = "a";
    CHECK((warera::find_units(all, filter) == Found{0}));
    filter = {};
    filter.member = "4";
    CHECK((warera::find_units(all, filter) == Found{1}));
    filter = {};
    filter.fewest = 1, filter.most = 2;
    CHECK((warera::find_units(all, filter) == Found{1}));
    filter = {};
    filter.level = 5, filter.weekly = 50, filter.order = warera::UnitOrder::members;
    CHECK((warera::find_units(all, filter) == Found{0, 1}));
}

int main() {
#define RUN(test) (now_testing = #test, test())
    RUN(nobody_is_seen_before_their_turn);
    RUN(nobody_drives_through_another_at_the_gate);
    RUN(waves_come_one_after_another);
    RUN(they_drive_into_a_base_and_are_gone);
    RUN(the_start_moves_with_the_base);
    RUN(ships_leave_from_the_shore);
    RUN(bases_are_saved_and_copied);
    RUN(members_ride_units);
    RUN(members_can_be_made_up);
    RUN(units_of_the_game_can_be_filtered);
    std::printf("%d failures\n", failures);
    return failures;
}
