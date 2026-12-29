// Checks the commander of the groups, and the relations between countries, without a window.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <set>

#include "animation/march.hpp"
#include "animation/links.hpp"
#include "animation/project.hpp"
#include "editor/map_choice.hpp"

using namespace animation;

static int failures = 0;
static const char* now_testing = "";

#define CHECK(condition) \
    ((condition) ? void() : (++failures, void(std::printf("%s, line %d: %s\n", now_testing, __LINE__, #condition))))

constexpr Body tank{Domain::land, 0.6f, false};
constexpr Body truck{Domain::land, 0.46f, true};
constexpr Body ship{Domain::sea, 0.3f, false};
constexpr Body jet{Domain::air, 0.72f, false};

static float distance(float ax, float ay, float bx, float by) { return std::hypot(ax - bx, ay - by); }
static float turn_between(float a, float b) { return std::abs(std::remainder(a - b, 360.0f)); }

static Group make_group(int count = 6) {
    Group group;
    group.count = count;
    group.length = 100;
    group.depart = 10;
    group.arrive = 130;
    group.from = {0, 0};
    group.to = {3000, 1000};
    return group;
}

static void formations_have_a_place_for_everyone() {
    for (int f = 0; f < static_cast<int>(Formation::count); ++f) {
        for (const int count : {1, 2, 3, 5, 8, 13, 40}) {
            const auto slots = make_formation(static_cast<Formation>(f), count, 0.6f);
            CHECK(static_cast<int>(slots.size()) == count);
            float forward = 0, side = 0, closest = 1e9f;
            for (std::size_t i = 0; i < slots.size(); ++i) {
                forward += slots[i].forward;
                side += slots[i].side;
                for (std::size_t j = 0; j < i; ++j) {
                    // Two units touch if they are closer than one length and one width.
                    const float gap = std::max(std::abs(slots[i].forward - slots[j].forward), std::abs(slots[i].side - slots[j].side) / 0.6f);
                    closest = std::min(closest, gap);
                }
            }
            CHECK(std::abs(forward) < 0.01f * static_cast<float>(count) && std::abs(side) < 0.01f * static_cast<float>(count));
            CHECK(closest > 1.0f);
        }
    }
}

static void they_go_from_the_start_to_the_goal() {
    const Group group = make_group();
    const March march(group, tank, {});
    float x = 0, y = 0;
    for (int i = 0; i < group.count; ++i) {
        const Stand first = march.at(i, 0, 1);
        CHECK(distance(first.x, first.y, 0, 0) < 600);
        CHECK(first.speed < 0.01f);
        const Stand last = march.at(i, 130, 1);
        CHECK(distance(last.x, last.y, 3000, 1000) < 600);
        const Stand later = march.at(i, 400, 1);
        CHECK(distance(last.x, last.y, later.x, later.y) < 1.0f);
        CHECK(later.speed < 0.01f);
        x += last.x / static_cast<float>(group.count);
        y += last.y / static_cast<float>(group.count);
    }
    CHECK(distance(x, y, 3000, 1000) < 60);
}

static void units_never_drive_through_each_other() {
    for (int march_as = 0; march_as < static_cast<int>(Formation::count); ++march_as) {
        for (int camp_as = 0; camp_as < static_cast<int>(Formation::count); ++camp_as) {
            Group group = make_group(9);
            group.march = static_cast<Formation>(march_as);
            group.camp = static_cast<Formation>(camp_as);
            const March march(group, tank, {});
            float closest = 1e9f;
            for (double frame = 0; frame <= 140; frame += 2) {
                std::vector<Stand> stands;
                for (int i = 0; i < group.count; ++i) stands.push_back(march.at(i, frame, 1));
                for (std::size_t i = 0; i < stands.size(); ++i) {
                    for (std::size_t j = 0; j < i; ++j) closest = std::min(closest, distance(stands[i].x, stands[i].y, stands[j].x, stands[j].y));
                }
            }
            if (closest < 55) std::printf("  %s to %s: %.0f\n", formation_names[march_as], formation_names[camp_as], closest);
            CHECK(closest >= 55);  // a tank is 100 long and 60 wide
        }
    }
}

static void they_move_and_turn_smoothly() {
    for (const Body& body : {tank, truck, ship, jet}) {
        for (const AfterArrival after : {AfterArrival::stand, AfterArrival::circle, AfterArrival::fly_on}) {
            Group group = make_group(7);
            group.after = after;
            group.via = {{1500, -600}};
            const March march(group, body, {});
            float step = 0, turn = 0;
            for (int i = 0; i < group.count; ++i) {
                Stand before = march.at(i, 0, 1);
                for (int frame = 1; frame < 200; ++frame) {
                    const Stand stand = march.at(i, frame, 1);
                    step = std::max(step, distance(stand.x, stand.y, before.x, before.y));
                    turn = std::max(turn, turn_between(stand.heading, before.heading));
                    before = stand;
                }
            }
            if (turn >= 16 || step >= 95) std::printf("  domain %d after %d: turn %.1f step %.1f\n", static_cast<int>(body.domain), static_cast<int>(after), turn, step);
            CHECK(turn < 16);
            CHECK(step < 95);  // about 29 is the average
        }
    }
}

static void places_set_by_hand_are_kept() {
    Group group = make_group(5);
    group.to_places[2] = {3500, 400};
    group.from_places[3] = {-900, 700};
    const March march(group, tank, {});
    for (const float size : {0.5f, 1.0f, 2.0f}) {
        const Stand end = march.at(2, 200, size), start = march.at(3, 0, size);
        CHECK(distance(end.x, end.y, 3500, 400) < 1);
        CHECK(distance(start.x, start.y, -900, 700) < 1);
    }
    const Value shown = march.end_place(1, 1);
    const Stand real = march.at(1, 200, 1);
    CHECK(distance(shown[0], shown[1], real.x, real.y) < 1);
}

static void nobody_stops_on_a_place_that_is_taken() {
    Group group = make_group(6);
    const Value taken = March(group, tank, {}).end_place(0, 1);
    group.to_places[4] = taken;
    const March march(group, tank, {});
    for (int i = 0; i < 6; ++i) {
        if (i != 4) CHECK(distance(march.end_place(i, 1)[0], march.end_place(i, 1)[1], taken[0], taken[1]) > 80);
    }
}

static void they_pass_through_the_places_in_between() {
    Group group = make_group(1);
    group.via = {{500, 1800}};
    const March march(group, tank, {});
    float closest = 1e9f;
    for (int frame = 0; frame < 140; ++frame) {
        const Stand stand = march.at(0, frame, 1);
        closest = std::min(closest, distance(stand.x, stand.y, 500, 1800));
    }
    CHECK(closest < 200);
}

static void ships_go_around_land_and_tanks_around_water() {
    // A wall from top to bottom with an opening far to the south.
    const IsLand wall = [](float x, float y) { return x > 1300 && x < 1700 && y < 1500; };
    const auto worst = [&](const Body& body, const IsLand& is_land, bool find_way) {
        Group group = make_group(1);
        group.to = {3000, 0};
        group.find_way = find_way;
        group.allow_anywhere = !find_way;
        const March march(group, body, is_land);
        int wrong = 0;
        for (int i = 0; i <= 200; ++i) {
            const Value place = march.way(i / 200.0);
            wrong += is_land(place[0], place[1]) != (body.domain == Domain::land);
        }
        return wrong;
    };
    CHECK(worst(ship, wall, true) == 0);
    CHECK(worst(ship, wall, false) > 10);
    CHECK(worst(tank, [&](float x, float y) { return !wall(x, y); }, true) == 0);
    // No other way: they stop at the shore.
    CHECK(worst(tank, [](float x, float) { return x < 1300 || x > 1700; }, true) == 0);
}

static void nobody_stops_in_the_water() {
    const IsLand beach = [](float x, float) { return x > 2950; };
    Group group = make_group(8);
    group.from = {6000, 1000};
    const March march(group, tank, beach);
    for (int i = 0; i < group.count; ++i) CHECK(beach(march.end_place(i, 1)[0], march.end_place(i, 1)[1]));
}

static void whole_ships_stay_in_the_water() {
    const IsLand coast = [](float x, float) { return x > 3020; };
    Group group = make_group(5);
    group.to = {3000, 0};
    const March march(group, ship, coast);
    for (int i = 0; i < group.count; ++i) {
        const Stand stand = march.at(i, 400, 1);
        const float angle = stand.heading * 3.14159265f / 180;
        for (const float end : {-45.0f, 45.0f}) CHECK(!coast(stand.x + std::cos(angle) * end, stand.y + std::sin(angle) * end));
    }
}

static void jets_do_not_stop_in_the_air() {
    Group group = make_group(3);
    group.after = AfterArrival::circle;
    const March march(group, jet, {});
    for (int frame = 140; frame < 600; frame += 20) {
        const Stand stand = march.at(1, frame, 1);
        CHECK(stand.speed > 0.4f);
        CHECK(distance(stand.x, stand.y, 3000, 1000) < 1200);
    }
}

static void missiles_hit_their_places_at_full_speed() {
    Group group = make_group(4);
    group.after = AfterArrival::explode;
    group.to_places[1] = {3300, 900};
    const March march(group, jet, {});
    for (int i = 0; i < group.count; ++i) {
        const double there = march.arrival(i);
        CHECK(there <= group.arrive && there > group.arrive - 40);
        const Stand hit = march.at(i, there, 1);
        const Value place = march.end_place(i, 1);
        CHECK(distance(hit.x, hit.y, place[0], place[1]) < 3);
        CHECK(march.at(i, there - 2, 1).speed > 0.5f);
        CHECK(turn_between(march.at(i, there, 1).heading, march.at(i, there - 3, 1).heading) < 10);
    }
}

static void things_keep_their_size_when_they_leave_the_map() {
    Scene scene;
    scene.add(Shape::camera, "Camera").view.base = Camera{.x = 0, .y = 0, .zoom = 40}.value();
    Object& object = scene.add(Shape::unit, "Tank");
    object.width = 100;
    scene.set_on_map(object, true, 0);
    object.made_at_zoom = 10;  // drawn smaller than on the map by now
    const float pixels = object.width * steady_size(40, 10) * 40 / map_units;
    scene.set_on_map(object, false, 0);
    CHECK(std::abs(object.width - pixels) < 0.1f);
}

static void any_frame_gives_the_same_answer_in_any_order() {
    const Group group = make_group();
    const March march(group, tank, {});
    const Stand a = march.at(3, 77, 1);
    march.at(3, 12, 1);
    const Stand b = March(group, tank, {}).at(3, 77, 1);
    CHECK(a.x == b.x && a.y == b.y && a.heading == b.heading);
    CHECK(march_of(group, tank, {}, "a") == march_of(group, tank, {}, "a"));
    CHECK(march_of(group, tank, {}, "a") != march_of(group, tank, {}, "b"));
}

static void strange_groups_do_no_harm() {
    Group group = make_group(4);
    group.to = group.from;
    group.arrive = group.depart;
    for (const Body& body : {tank, ship, jet}) {
        for (const AfterArrival after : {AfterArrival::stand, AfterArrival::circle, AfterArrival::fly_on}) {
            group.after = after;
            const March march(group, body, {});
            for (const double frame : {-5.0, 0.0, 10.0, 11.0, 500.0}) {
                const Stand stand = march.at(3, frame, 1);
                CHECK(std::isfinite(stand.x) && std::isfinite(stand.y) && std::isfinite(stand.heading));
            }
        }
    }
}

static void units_keep_a_readable_size() {
    CHECK(std::abs(steady_size(50, 50) - 1.0f) < 0.001f);
    CHECK(steady_size(50, 0) == 1.0f);
    const auto pixels = [](double zoom) { return steady_size(zoom, 50) * zoom / 50; };  // 1: as big as when it was made
    CHECK(pixels(500) > 1.5 && pixels(500) < 4);
    CHECK(pixels(5) < 0.7 && pixels(5) > 0.25);
    CHECK(pixels(51) > pixels(50));
}

static void countries_make_war_and_peace() {
    MapLayer map;
    CHECK(map.relation_at("a", "b", Relation::ally, 50) == Relation::ally);
    map.set_relation("a", "b", Relation::ally, Relation::war, 40);
    CHECK(map.relation_at("a", "b", Relation::ally, 39) == Relation::ally);
    CHECK(map.relation_at("b", "a", Relation::ally, 40) == Relation::war);
    CHECK(map.relation_at("a", "c", Relation::neutral, 40) == Relation::neutral);
    map.set_relation("b", "a", Relation::ally, Relation::neutral, 90);
    CHECK(map.relation_at("a", "b", Relation::ally, 90) == Relation::neutral);
    CHECK(map.relations.size() == 2);
    map.set_relation("a", "b", Relation::ally, Relation::neutral, 95);  // already so
    CHECK(map.relations.size() == 2);
    map.set_relation("a", "b", Relation::ally, Relation::ally, 90);  // changed their mind on the same frame
    CHECK(map.relations.size() == 2 && map.relation_at("a", "b", Relation::ally, 90) == Relation::ally);
    map.set_relation("a", "b", Relation::ally, Relation::ally, 40);  // back to how it was: nothing is left to tell
    CHECK(map.relations.empty());
}

static void groups_are_saved() {
    Scene scene;
    Group& group = scene.add_group("Jet");
    group.name = "Raid";
    group.country = "il";
    group.via = {{1, 2}, {3, 4}};
    group.to_places[2] = {5, 6};
    group.from_places[0] = {7, 8};
    group.camp = Formation::ring;
    group.after = AfterArrival::circle;
    group.flags = group.route = true;
    group.losses = 2;
    group.target = scene.add_group("Warship").id;
    CHECK(group.id != group.target && scene.find_group(group.id) == &group);
    Object& object = scene.add(Shape::unit, "Tank");
    object.trail = true;
    object.made_at_zoom = 12;
    scene.map.set_relation("a", "b", Relation::neutral, Relation::war, 30);
    scene.map.attacks.push_back({.start = 5, .end = 60, .from = "r1", .region = "r2", .attacker = "a"});
    scene.map.looks["a"] = {.name = "Atlantis", .own_color = true, .color = {0.1f, 0.2f, 0.3f}, .glow = true};
    const auto file = std::filesystem::temp_directory_path() / "war_era_animator_groups.json";
    give_ids(scene);  // or loading would do it
    save_project(scene, file);
    const Scene loaded = load_project(file);
    CHECK(loaded == scene);
    std::filesystem::remove(file);

    const int gone = group.target;
    scene.remove(gone);
    CHECK(!scene.find_group(gone) && scene.groups.front().target == 0);
}

static void clicks_choose_a_country_and_then_a_region() {
    MapChoice choice;
    choice.click("negev", "israel", false);
    CHECK(choice.country == "israel" && choice.region.empty());
    choice.click("galilee", "israel", false);  // it was already selected
    CHECK(choice.country == "israel" && choice.region == "galilee");
    choice.click("negev", "israel", false);
    CHECK(choice.region == "negev");
    choice.click("sinai", "egypt", false);  // another country: all of it
    CHECK(choice.country == "egypt" && choice.region.empty());
    choice.click("cyrenaica", "libya", true);
    CHECK(choice.country == "libya" && choice.region == "cyrenaica");
    choice.click("", "", false);  // the sea
    CHECK(!choice.country && choice.region.empty());
    choice.click("desert", "", false);  // belongs to nobody, so there is no country to select
    CHECK(choice.region == "desert");
}

// ---------------------------------------------------------------- big groups on difficult ground

struct Trouble {
    int wet = 0;            // how often somebody was on the wrong ground
    int backwards = 0;      // or drove backwards
    float closest = 1e9f;   // two units, in map units
    float fastest = 0;      // the longest step in one frame, compared to the usual one
    float sharpest = 0;     // the biggest turn in one frame, in degrees
};

static Trouble watch(const Group& group, const Body& body, const IsLand& is_land, std::optional<Route> route = {}) {
    const March march(group, body, is_land, route);
    Trouble trouble;
    double way = 0;
    for (int i = 0; i < 400; ++i) way += distance(march.way(i / 400.0)[0], march.way(i / 400.0)[1], march.way((i + 1) / 400.0)[0], march.way((i + 1) / 400.0)[1]);
    const auto usual = static_cast<float>(way / (group.arrive - group.depart));
    std::vector<Stand> before;
    for (int frame = group.depart - 5; frame <= group.arrive + 20; ++frame) {
        std::vector<Stand> now;
        for (int i = 0; i < group.count; ++i) now.push_back(march.at(i, frame, 1));
        for (std::size_t i = 0; i < now.size(); ++i) {
            trouble.wet += is_land(now[i].x, now[i].y) != (body.domain == Domain::land);
            for (std::size_t j = 0; j < i; ++j) trouble.closest = std::min(trouble.closest, distance(now[i].x, now[i].y, now[j].x, now[j].y));
            if (before.empty()) continue;
            const float x = now[i].x - before[i].x, y = now[i].y - before[i].y, angle = now[i].heading * 3.14159265f / 180;
            trouble.fastest = std::max(trouble.fastest, std::hypot(x, y) / usual);
            trouble.sharpest = std::max(trouble.sharpest, turn_between(now[i].heading, before[i].heading));
            if (std::hypot(x, y) > 0.03f * group.length && x * std::cos(angle) + y * std::sin(angle) < 0) ++trouble.backwards;
        }
        before = std::move(now);
    }
    return trouble;
}

static void check(const char* what, int count, const Trouble& trouble, float room = 50) {
    const bool good = trouble.wet == 0 && trouble.backwards == 0 && trouble.closest >= room && trouble.fastest < 3.2f && trouble.sharpest < 25;
    if (!good) std::printf("  %s, %d units: wrong ground %d, backwards %d, closest %.0f, fastest %.1f, turn %.0f\n", what, count, trouble.wet, trouble.backwards, trouble.closest, trouble.fastest, trouble.sharpest);
    CHECK(good);
}

static float to_line(float x, float y, const std::vector<Value>& line) {
    float best = 1e9f;
    for (std::size_t i = 1; i < line.size(); ++i) {
        const float ax = line[i - 1][0], ay = line[i - 1][1], bx = line[i][0] - ax, by = line[i][1] - ay;
        const float t = std::clamp(((x - ax) * bx + (y - ay) * by) / (bx * bx + by * by), 0.0f, 1.0f);
        best = std::min(best, distance(x, y, ax + bx * t, ay + by * t));
    }
    return best;
}

// The sea begins right behind the goal, and right behind the start.
static void big_groups_stop_at_the_coast() {
    const IsLand island = [](float x, float y) { return x > -250 && x < 3300 && std::abs(y) < 1500; };
    for (const Body& body : {truck, tank}) {
        for (const int count : {3, 8, 12, 16, 24, 40}) {
            Group group = make_group(count);
            group.to = {3000, 0};
            check("coast", count, watch(group, body, island));
        }
    }
}

// A drawn path that ends at the beach, with the sea along it.
static void big_groups_stay_on_their_path() {
    std::vector<Value> points;
    for (int i = 0; i <= 400; ++i) {
        const float t = static_cast<float>(i) / 400;
        points.push_back({4000 * t, 700 * std::sin(t * 6.0f)});
    }
    const IsLand land = [&](float x, float y) { return to_line(x, y, points) < 330; };
    for (const int count : {5, 12, 20, 30}) {
        Group group = make_group(count);
        group.arrive = 250;
        group.from = points.front();
        group.to = points.back();
        // 30 of them hardly fit between the water. A truck is 46 wide, and these may squeeze past each other.
        check("path", count, watch(group, truck, land, Route{points, {}}), count > 20 ? 40 : 50);
    }
}

// Two lands with a narrow bridge that has a corner. Two columns do not fit on it.
static void formations_squeeze_through_narrow_places() {
    const std::vector<Value> bridge{{800, 0}, {2000, 0}, {2000, 1200}, {3200, 1200}};
    const IsLand land = [&](float x, float y) { return x < 900 || x > 3100 || to_line(x, y, bridge) < 75; };
    for (const int count : {6, 12, 20}) {
        Group group = make_group(count);
        group.arrive = 250;
        group.from = {-800, 0};
        group.to = {4500, 1200};
        check("bridge", count, watch(group, tank, land));
    }
}

// The nearest free ground can be on the other side of the water. Nobody may stand there, or cross to it.
static void nobody_is_sent_across_the_water() {
    const IsLand land = [](float x, float y) { return std::hypot(x, y) < 700 || (std::hypot(x - 3000, y) < 420) || (x > 0 && x < 3000 && std::abs(y) < 200) || x > 3500; };
    Group group = make_group(12);
    group.to = {3150, 0};
    check("bay", 12, watch(group, truck, land));
}

static void a_pin_in_the_water_means_the_shore() {
    const IsLand land = [](float x, float) { return x < 2700 && x > 100; };
    Group group = make_group(12);
    group.to = {3000, 0};
    check("pins", 12, watch(group, truck, land));
}

// Far around: the only way is much longer than the places are apart.
static void they_find_long_ways_around() {
    const IsLand wall = [](float x, float y) { return x > 1300 && x < 1700 && y > -9000 && y < 12000; };
    Group group = make_group(8);
    group.to = {3000, 0};
    group.arrive = 700;
    check("detour", 8, watch(group, ship, wall));
}

// Units with a place of their own go around the water to reach it.
static void places_by_hand_are_reached_by_land() {
    const IsLand land = [](float x, float y) { return !(x > 2300 && x < 3600 && y > 500 && y < 900); };  // a lake
    Group group = make_group(12);
    group.to = {3000, 0};
    group.to_places[3] = {3000, 1500};
    group.from_places[5] = {200, 1200};
    check("lake", 12, watch(group, truck, land));
    const March march(group, truck, land);
    CHECK(distance(march.at(3, 200, 1).x, march.at(3, 200, 1).y, 3000, 1500) < 1);
    CHECK(distance(march.at(5, 0, 1).x, march.at(5, 0, 1).y, 200, 1200) < 1);
}

static void everybody_has_arrived_in_time() {
    for (const int count : {1, 12, 40}) {
        const Group group = make_group(count);
        const March march(group, truck, {});
        for (int i = 0; i < count; ++i) {
            const Stand at = march.at(i, group.arrive, 1), later = march.at(i, group.arrive + 50, 1);
            CHECK(distance(at.x, at.y, later.x, later.y) < 0.5f);
            CHECK(march.arrival(i) <= group.arrive);
        }
    }
}

int main() {
#define RUN(test) (now_testing = #test, test())
    RUN(formations_have_a_place_for_everyone);
    RUN(they_go_from_the_start_to_the_goal);
    RUN(units_never_drive_through_each_other);
    RUN(they_move_and_turn_smoothly);
    RUN(places_set_by_hand_are_kept);
    RUN(nobody_stops_on_a_place_that_is_taken);
    RUN(they_pass_through_the_places_in_between);
    RUN(ships_go_around_land_and_tanks_around_water);
    RUN(nobody_stops_in_the_water);
    RUN(whole_ships_stay_in_the_water);
    RUN(jets_do_not_stop_in_the_air);
    RUN(missiles_hit_their_places_at_full_speed);
    RUN(things_keep_their_size_when_they_leave_the_map);
    RUN(any_frame_gives_the_same_answer_in_any_order);
    RUN(strange_groups_do_no_harm);
    RUN(units_keep_a_readable_size);
    RUN(countries_make_war_and_peace);
    RUN(groups_are_saved);
    RUN(clicks_choose_a_country_and_then_a_region);
    RUN(big_groups_stop_at_the_coast);
    RUN(big_groups_stay_on_their_path);
    RUN(formations_squeeze_through_narrow_places);
    RUN(nobody_is_sent_across_the_water);
    RUN(a_pin_in_the_water_means_the_shore);
    RUN(they_find_long_ways_around);
    RUN(places_by_hand_are_reached_by_land);
    RUN(everybody_has_arrived_in_time);
    std::printf("%d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
