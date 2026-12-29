// Who may be where: placing, checking, stopping at the shore, bridges and landing ships. On a made-up map.
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "animation/march.hpp"
#include "animation/links.hpp"
#include "animation/project.hpp"
#include "animation/rules.hpp"

using namespace animation;

static int failures = 0;
static const char* now_testing = "";
#define CHECK(condition) ((condition) ? void() : (++failures, void(std::printf("%s, line %d: %s\n", now_testing, __LINE__, #condition))))

constexpr Body tank{.domain = Domain::land, .width = 0.6f};
constexpr Body ship{.domain = Domain::sea, .width = 0.3f};

static Body body_of(const std::string& unit) { return unit == "Tank" ? tank : unit == "Ship" ? ship : Body{.domain = Domain::air}; }

// Two countries with a channel between them, a lake in the left one, and a small island.
static bool islands(float x, float y) {
    if (std::hypot(x + 2000, y) < 300) return false;             // the lake
    if (std::hypot(x - 3000, y - 6000) < 250) return true;       // the island
    return std::abs(y) < 4000 && ((x > -6000 && x < 2000) || (x > 4000 && x < 12000));
}
// One land with a river through it, which is 120 wide and has no end.
static bool river(float x, float y) { return std::abs(x - 1500 - 100 * std::sin(y / 400)) > 60; }

static Group make_group(int count, Value from, Value to) {
    Group group;
    group.count = count;
    group.length = 100;
    group.depart = 10;
    group.arrive = 310;
    group.from = from;
    group.to = to;
    return group;
}

static void a_whole_unit_needs_good_ground() {
    CHECK(can_stand(Domain::land, islands, {0, 0, 0, 100, 60}));
    CHECK(!can_stand(Domain::land, islands, {1970, 0, 0, 100, 60}));  // its nose is in the water
    CHECK(can_stand(Domain::land, islands, {1965, 0, 90, 100, 60}));  // along the shore it fits
    CHECK(!can_stand(Domain::land, islands, {1980, 0, 90, 100, 60}));  // but not with one side in the water
    CHECK(!can_stand(Domain::sea, islands, {0, 0, 0, 100, 60}));
    CHECK(can_stand(Domain::air, islands, {3000, 0, 0, 100, 60}));
    CHECK(can_stand(Domain::land, {}, {3000, 0, 0, 100, 60}));  // no map, no rules
}

static void the_nearest_place_is_near() {
    const auto place = nearest_stand(Domain::land, islands, {2300, 500, 0, 100, 60});
    CHECK(place && can_stand(Domain::land, islands, {place->x, place->y, 0, 100, 60}) && std::hypot(place->x - 1950, place->y - 500) < 40);
    const auto at_sea = nearest_stand(Domain::sea, islands, {1500, 0, 0, 100, 60});
    CHECK(at_sea && std::hypot(at_sea->x - 2050, at_sea->y) < 60);
    CHECK(!nearest_stand(Domain::land, [](float, float) { return false; }, {0, 0, 0, 100, 60}));
}

static void a_film_with_mistakes() {
    Scene scene;
    const auto add = [&](const char* unit, Value place) -> Object& {
        Object& object = scene.add(Shape::unit, unit);
        object.unit = unit;
        object.on_map = true;
        object.width = 100;
        object.track(Property::position).base = place;
        return object;
    };
    add("Tank", {0, 0});
    add("Ship", {3000, 0});
    add("Jet", {3000, 100});
    CHECK(problems(scene, islands, "islands", body_of).empty());
    const int wet = add("Tank", {3000, 500}).id;
    const int dry = add("Ship", {500, 0}).id;
    Object& driver = add("Tank", {});  // both keys are fine, but not the way between them
    driver.track(Property::position).set_key(0, {0, 1000});
    driver.track(Property::position).set_key(100, {8000, 1000});
    const int swims = driver.id;
    std::vector<Problem> found = problems(scene, islands, "islands", body_of);
    CHECK(found.size() == 3);
    if (found.size() != 3) return;
    CHECK(found[0].id == wet && found[0].frame == 0 && found[1].id == dry);
    CHECK(found[2].id == swims && found[2].frame > 20 && found[2].frame < 50);
    CHECK(found[1].text == "Ship is on land");
    allow(scene, found);
    CHECK(problems(scene, islands, "islands", body_of).empty());
    // Things in the UI and hidden things are not on any ground.
    add("Tank", {3000, 500}).hidden = true;
    add("Tank", {3000, 500}).on_map = false;
    CHECK(problems(scene, islands, "islands", body_of).empty());
}

static void no_way_means_the_shore() {
    const Group group = make_group(9, {-500, 1000}, {6000, 1000});
    const March march(group, tank, islands);
    CHECK(march.is_cut_off() && march.ships() == 0);
    for (int member = 0; member < group.count; ++member) {
        for (int frame = 0; frame <= 330; frame += 3) {
            const Stand stand = march.at(member, frame, 1);
            CHECK(islands(stand.x, stand.y) && stand.x < 2000);
        }
        CHECK(march.at(member, 330, 1).x > 1000);  // but they do go as far as they can
    }
    Group joke = group;
    joke.allow_anywhere = true;
    const March through(joke, tank, islands);
    CHECK(!through.is_cut_off() && through.at(0, 330, 1).x > 5500);

    Scene scene;
    scene.add_group("Tank") = group;
    const auto found = problems(scene, islands, "islands", body_of);
    CHECK(found.size() == 1 && found[0].kind == ProblemKind::cut_off);
    // Around the lake is not a problem.
    CHECK(!March(make_group(9, {-3500, 0}, {-500, 0}), tank, islands).is_cut_off());
}

static void small_water_gets_a_bridge() {
    Group group = make_group(8, {0, 0}, {3000, 300});
    CHECK(March(group, tank, river).is_cut_off());
    group.bridge = 60;
    CHECK(March(group, tank, river).is_cut_off());  // too short
    group.bridge = 200;
    const March march(group, tank, river);
    CHECK(!march.is_cut_off() && march.all_bridges().size() == 1);
    int crossing = 0;
    for (int member = 0; member < group.count; ++member) {
        for (int frame = 0; frame <= 330; ++frame) {
            const Stand stand = march.at(member, frame, 1);
            if (river(stand.x, stand.y)) continue;
            ++crossing;
            CHECK(march.is_on_bridge({stand.x, stand.y}));
        }
        CHECK(march.at(member, 330, 1).x > 2000);
    }
    CHECK(crossing > 0);
    group.unit = "Tank";
    Scene scene;
    scene.add_group("Tank") = group;
    CHECK(problems(scene, river, "river", body_of).empty());
    // A long bridge is not a way over the sea.
    Group far = make_group(4, {-500, 1000}, {6000, 1000});
    far.bridge = 200;
    CHECK(March(far, tank, islands).is_cut_off());
}

static void a_rock_is_not_a_mistake() {
    for (const float size : {15.0f, 200.0f}) {
        const IsLand rock = [size](float x, float y) { return std::hypot(x - 1500, y) < size; };
        Scene scene;
        Object& object = scene.add(Shape::unit, "Ship");
        object.unit = "Ship";
        object.on_map = true;
        object.width = 100;
        object.track(Property::position).set_key(0, {0, 0});
        object.track(Property::position).set_key(100, {3000, 0});
        CHECK(problems(scene, rock, "rock", body_of).size() == (size > 100 ? 1 : 0));
    }
}

static void they_go_by_ship() {
    for (const int count : {1, 4, 9}) {
        Group group = make_group(count, {-500, 1000}, {6500, 500});
        group.by_ship = true;
        group.arrive = 610;
        const March march(group, tank, islands);
        CHECK(!march.is_cut_off() && march.ships() == (count + 3) / 4);
        if (march.ships() == 0) continue;
        std::vector<Stand> before;
        float fastest = 0;
        for (int frame = 0; frame <= 640; ++frame) {
            for (int one = 0; one < march.ships(); ++one) {
                const Stand stand = march.ship_at(one, frame, 1);
                CHECK(!islands(stand.x, stand.y));
            }
            std::vector<Stand> now;
            for (int member = 0; member < count; ++member) {
                now.push_back(march.at(member, frame, 1));
                const Stand& stand = now.back();
                if (!islands(stand.x, stand.y)) CHECK(march.is_carried(member, frame));
                if (!before.empty()) fastest = std::max(fastest, std::hypot(stand.x - before[static_cast<std::size_t>(member)].x, stand.y - before[static_cast<std::size_t>(member)].y));
            }
            before = std::move(now);
        }
        CHECK(fastest < 90);  // nobody jumps: 7000 in 600 frames is 12 a frame
        for (int member = 0; member < count; ++member) CHECK(std::hypot(before[static_cast<std::size_t>(member)].x - 6500, before[static_cast<std::size_t>(member)].y - 500) < 400);
        CHECK(march.progress(0) == 0 && march.progress(640) > 0.99 && march.arrival(0) <= group.arrive);
        const Value start = march.way(0), end = march.way(1);
        CHECK(std::hypot(start[0] + 500, start[1] - 1000) < 100 && std::hypot(end[0] - 6500, end[1] - 500) < 100);
        Scene scene;
        scene.add_group("Tank") = group;
        CHECK(problems(scene, islands, "islands", body_of).empty());
    }
    // They do not drive around a whole sea if they can sail. Here there is a way far in the south.
    const IsLand horseshoe = [](float x, float y) { return islands(x, y) || (y >= 3900 && y < 30000 && (x < -1000 || x > 9000)) || (y >= 29000 && y < 31000); };
    Group far = make_group(4, {-500, 1000}, {6500, 500});
    CHECK(!March(far, tank, horseshoe).is_cut_off());
    far.by_ship = true;
    CHECK(March(far, tank, horseshoe).ships() == 1);
    // Over land they do not need any.
    Group group = make_group(4, {-3500, 0}, {-500, 0});
    group.by_ship = true;
    CHECK(March(group, tank, islands).ships() == 0);
}

static void a_path_goes_around_the_lake() {
    Scene scene;
    Object& path = scene.add(Shape::path, "Path");
    path.on_map = true;
    path.track(Property::position).base = {-3500, 0};
    path.track(Property::rotation).base = {10};
    path.path.points = {{0, 0}, {3000, 0}};
    const int id = path.id;
    CHECK(!domain_of_path(scene, path, body_of));
    Object& unit = scene.add(Shape::unit, "Tank");
    unit.unit = "Tank";
    unit.on_map = true;
    unit.width = 100;
    unit.follows = id;
    CHECK(domain_of_path(scene, *scene.find(id), body_of) == Domain::land);
    auto found = problems(scene, islands, "islands", body_of);
    CHECK(found.size() == 1 && found[0].kind == ProblemKind::on_its_path && found[0].path == id);
    CHECK(fix_path(scene, id, islands, body_of));
    CHECK(problems(scene, islands, "islands", body_of).empty());
    CHECK(scene.find(id)->path.points.size() > 2);
    // To the other country there is no way, and then the path stays what it was.
    const auto end = scene.to_object(*scene.find(id), {6000, 0}, 0);
    scene.find(id)->path.points = {{0, 0}, *end};
    const Path before = scene.find(id)->path;
    CHECK(!fix_path(scene, id, islands, body_of));
    CHECK(scene.find(id)->path == before);
}

static void old_films_are_recognised() {
    Scene scene;
    Group& group = scene.add_group("Tank");
    group.by_ship = true;
    group.bridge = 150;
    group.allow_anywhere = true;
    scene.add(Shape::unit, "Tank").allow_anywhere = true;
    const auto file = std::filesystem::temp_directory_path() / "war_era_animator_rules.json";
    give_ids(scene);  // or loading would do it
    save_project(scene, file);
    bool before_rules = true;
    CHECK(load_project(file, &before_rules) == scene && !before_rules);
    std::ifstream in(file);
    std::string text(std::istreambuf_iterator<char>(in), {});
    const auto at = text.find("\"version\": 12");
    CHECK(at != std::string::npos);
    if (at != std::string::npos) text.replace(at, 13, "\"version\": 6");
    std::ofstream(file) << text;
    load_project(file, &before_rules);
    CHECK(before_rules);
    std::filesystem::remove(file);
}

int main() {
#define RUN(test) (now_testing = #test, test())
    RUN(a_whole_unit_needs_good_ground);
    RUN(the_nearest_place_is_near);
    RUN(a_film_with_mistakes);
    RUN(no_way_means_the_shore);
    RUN(small_water_gets_a_bridge);
    RUN(a_rock_is_not_a_mistake);
    RUN(they_go_by_ship);
    RUN(a_path_goes_around_the_lake);
    RUN(old_films_are_recognised);
    std::printf("%d failures\n", failures);
    return failures != 0;
}
