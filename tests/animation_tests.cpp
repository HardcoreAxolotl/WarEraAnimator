// Checks the animation code without a window. Run with: ctest --test-dir <build folder>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>

#include "animation/history.hpp"
#include "animation/links.hpp"
#include "animation/project.hpp"
#include "animation/scene.hpp"

using namespace animation;

static int failures = 0;

#define CHECK(condition) \
    ((condition) ? void() : (++failures, void(std::printf("line %d: %s\n", __LINE__, #condition))))

static bool near(float a, float b) { return std::abs(a - b) < 0.001f; }

static Track two_keys(EaseKind ease) {
    Track track;
    track.set_key(10, {0.0f}).ease.kind = ease;
    track.set_key(20, {100.0f});
    return track;
}

static void test_easing() {
    for (int kind = 0; kind < static_cast<int>(EaseKind::count); ++kind) {
        const Ease ease{.kind = static_cast<EaseKind>(kind)};
        CHECK(ease(0.0f) == 0.0f);
        CHECK(ease(1.0f) == 1.0f);
        if (ease.kind == EaseKind::hold) continue;
        CHECK(std::abs(ease(0.0001f)) < 0.01f);  // no jump at either end
        CHECK(std::abs(ease(0.9999f) - 1.0f) < 0.01f);
    }
    const Ease straight{.kind = EaseKind::custom, .handles = {0.25f, 0.25f, 0.75f, 0.75f}};
    CHECK(near(straight(0.3f), 0.3f));
}

static void test_track() {
    Track track;
    track.set(5, {7.0f});
    CHECK(track.keys.empty() && track.at(99)[0] == 7.0f);

    track = two_keys(EaseKind::linear);
    CHECK(track.at(0)[0] == 0.0f);
    CHECK(near(track.at(12.5)[0], 25.0f));
    CHECK(track.at(500)[0] == 100.0f);

    track.after_last = AfterLast::loop;
    CHECK(near(track.at(25)[0], 50.0f));
    track.after_last = AfterLast::ping_pong;
    CHECK(near(track.at(20)[0], 100.0f));
    CHECK(near(track.at(22)[0], 80.0f));
    CHECK(near(track.at(32)[0], 20.0f));
    track.after_last = AfterLast::keep_going;
    CHECK(near(track.at(20)[0], 100.0f));
    CHECK(near(track.at(35)[0], 250.0f));

    CHECK(two_keys(EaseKind::hold).at(19.9)[0] == 0.0f);
    CHECK(two_keys(EaseKind::hold).at(20)[0] == 100.0f);

    track = two_keys(EaseKind::linear);
    track.set_key(20, {60.0f});
    CHECK(track.keys.size() == 2 && track.at(20)[0] == 60.0f);
    track.remove_key(10);
    track.remove_key(20);
    CHECK(track.keys.empty() && track.at(0)[0] == 60.0f);
}

static void test_dragging_a_key_past_another() {
    Track track = two_keys(EaseKind::linear);
    Key* dragged = &track.keys.front();
    dragged->frame = 30;
    track.sort();
    CHECK(&track.keys.back() == dragged);  // still at the same address
    CHECK(near(track.at(25)[0], 50.0f));

    dragged->frame = 20;  // two keys on one frame
    track.sort();
    CHECK(std::isfinite(track.at(20)[0]) && std::isfinite(track.at(19)[0]));
    track.after_last = AfterLast::loop;
    CHECK(std::isfinite(track.at(50)[0]));
}

static void test_arc() {
    Track track;
    Key& start = track.set_key(0, {0.0f, 0.0f});
    start.ease.kind = EaseKind::linear;
    start.arc = 0.5f;
    track.set_key(10, {100.0f, 0.0f});
    CHECK(near(track.at(5)[0], 50.0f) && near(track.at(5)[1], -50.0f));
    CHECK(near(track.at(10)[1], 0.0f));
}

static void test_effects() {
    Object object;
    const auto opacity = [&](double frame) { return pose_at(object, frame, 30.0)[Property::opacity][0]; };
    const auto x = [&](double frame) { return pose_at(object, frame, 30.0)[Property::position][0]; };

    object.effects.push_back(make_effect(EffectKind::fade_in, 10));
    object.effects.push_back(make_effect(EffectKind::fade_out, 50));
    CHECK(opacity(0) == 0.0f && opacity(25) == 1.0f && opacity(50) == 1.0f && opacity(65) == 0.0f);

    object.effects.push_back(make_effect(EffectKind::slide_in, 80));
    CHECK(near(x(30), 0.0f));  // the later entrance does not move it yet
    CHECK(near(x(80), -1200.0f));
    CHECK(opacity(79) == 0.0f && opacity(95) == 1.0f && near(x(95), 0.0f));

    object.effects = {make_effect(EffectKind::jump, 10)};
    const auto y = [&](double frame) { return pose_at(object, frame, 30.0)[Property::position][1]; };
    CHECK(y(10) == 0.0f && near(y(17.5), -120.0f) && y(25) == 0.0f);

    object.effects.front().end = 5;  // ends before it starts
    CHECK(std::isfinite(y(7)));
}

static void test_motions() {
    Object object;
    object.motions = {{.kind = MotionKind::wiggle, .amount = {50.0f, 50.0f}, .speed = 3.0f}};
    float biggest = 0.0f;
    for (int frame = 0; frame < 300; ++frame) {
        const Value now = pose_at(object, frame, 30.0)[Property::position];
        CHECK(now == pose_at(object, frame, 30.0)[Property::position]);
        CHECK(std::abs(now[0]) <= 50.0f);
        biggest = std::max(biggest, std::abs(now[0] - now[1]));
    }
    CHECK(biggest > 10.0f);  // x and y wiggle on their own

    object.motions = {{.kind = MotionKind::drift, .property = Property::rotation, .amount = {90.0f}}};
    CHECK(near(pose_at(object, 60, 30.0)[Property::rotation][0], 180.0f));
}

static void test_scene_and_history() {
    Scene scene;
    const int a = scene.add(Shape::rectangle, "a").id;
    const int b = scene.add(Shape::ellipse, "b").id;
    scene.find(b)->parent = a;
    CHECK(!scene.can_parent(a, b) && !scene.can_parent(a, a) && scene.can_parent(a, 0));

    // Adding objects must not move the keys the timeline is pointing at.
    const Key* key = &scene.find(a)->track(Property::position).set_key(3, {});
    for (int i = 0; i < 50; ++i) scene.add(Shape::text, "more");
    CHECK(key == &scene.find(a)->track(Property::position).keys.front());

    History history(scene);
    const Scene before = scene;
    scene.remove(a);
    CHECK(scene.find(b)->parent == 0);
    const Scene after = scene;
    history.remember(scene);
    CHECK(history.undo(scene) && scene == before);
    CHECK(!history.undo(scene));
    CHECK(history.redo(scene) && scene == after);
}

static void test_face_travel() {
    Object object;
    object.face_travel = true;
    Track& position = object.track(Property::position);
    position.set_key(10, {0, 0});
    position.set_key(40, {100, 0});
    position.set_key(70, {100, 100});
    const auto angle = [&](double frame) { return pose_at(object, frame, 30.0)[Property::rotation][0]; };
    CHECK(near(angle(0), 0.0f) && near(angle(25), 0.0f));
    CHECK(near(angle(55), 90.0f) && near(angle(200), 90.0f));  // still faces down after it has arrived
    Object still;
    still.face_travel = true;
    CHECK(pose_at(still, 5, 30.0)[Property::rotation][0] == 0.0f);
}

static void test_map() {
    MapLayer map;
    const std::string original = "red";
    CHECK(map.owner_at("r1", original, 0) == "red");
    map.start_owners["r1"] = "";  // no country
    CHECK(map.owner_at("r1", original, 0).empty() && map.owner_at("r2", original, 0) == "red");
    map.captures.push_back({.frame = 50, .length = 10, .region = "r1", .owner = "blue"});
    map.captures.push_back({.frame = 20, .length = 10, .region = "r1", .owner = "green"});
    CHECK(map.owner_at("r1", original, 25).empty() && map.owner_at("r1", original, 30) == "green");
    CHECK(map.owner_at("r1", original, 59) == "green" && map.owner_at("r1", original, 60) == "blue");

    // Zooming in on a point keeps it in the picture all the way.
    Scene scene;
    Track& view = scene.add(Shape::camera, "Camera").view;
    view.set_key(0, Camera{0, 0, 4}.value());
    view.set_key(60, Camera{35, -32, 200}.value());
    for (int frame = 0; frame <= 60; ++frame) {
        const Camera now = scene.camera_at(frame);
        CHECK(std::abs((35 - now.x) * now.zoom) <= 35 * 4 + 1);
    }
    CHECK(near(static_cast<float>(scene.camera_at(60).zoom / 200), 1.0f));

    scene.map = map;
    Object& tank = scene.add(Shape::unit, "Tank");
    tank.track(Property::position).set_key(5, {300, 200});
    tank.motions = {{.amount = {30, 20}}};
    const Object before = tank;
    scene.set_on_map(tank, true, 60);
    CHECK(near(tank.width, 200.0f * 100 / 200));
    scene.set_on_map(tank, false, 60);
    CHECK(std::abs(tank.track(Property::position).at(5)[0] - 300) < 0.1f && near(tank.width, before.width));
    CHECK(near(tank.motions[0].amount[1], 20.0f));
}

static void test_project_file() {
    Scene scene;
    scene.map.world = "world.json";
    scene.map.battles = false;
    scene.map.clouds = false;
    scene.map.region_names = false;
    scene.map.start_owners["r1"] = "";
    scene.map.captures.push_back({.frame = 3, .region = "r2", .owner = "c"});
    scene.add(Shape::camera, "Camera").view.set_key(9, {1, 2, 3});
    scene.width = 1080;
    scene.height = 1920;
    const int tank = scene.add(Shape::unit, "Tank \"1\" \xD7\xA9").id;
    Object& object = scene.add(Shape::text, "b");
    object.parent = tank;
    object.start = 7;
    object.on_map = true;
    object.end = 90;
    object.face_travel = true;
    for (int kind = 0; kind < static_cast<int>(EffectKind::count); ++kind) {
        object.effects.push_back(make_effect(static_cast<EffectKind>(kind), kind));
    }
    object.motions.push_back({.kind = MotionKind::wiggle, .property = Property::aim, .amount = {0.1f}});
    object.track(Property::position).set_key(3, {0.1f, 2}).ease = {.kind = EaseKind::custom, .handles = {0.1f, 0.2f, 0.3f, 0.4f}};
    object.track(Property::position).after_last = AfterLast::keep_going;

    const auto file = std::filesystem::temp_directory_path() / "war_era_animator_test.json";
    give_ids(scene);  // or loading would do it
    save_project(scene, file);
    CHECK(load_project(file) == scene);

    scene.find(tank)->parent = object.id;  // a circle must not hang the editor
    give_ids(scene);  // or loading would do it
    save_project(scene, file);
    const Scene loaded = load_project(file);
    CHECK((loaded.objects[0].parent == 0) != (loaded.objects[1].parent == 0));

    for (const char* broken : {"", "{}", "{\"version\": 99}", "[1, 2"}) {
        std::ofstream(file) << broken;
        bool refused = false;
        try {
            load_project(file);
        } catch (const std::exception&) {
            refused = true;
        }
        CHECK(refused);
    }
    std::filesystem::remove(file);
}

int main() {
    test_face_travel();
    test_map();
    test_project_file();
    test_easing();
    test_track();
    test_dragging_a_key_past_another();
    test_arc();
    test_effects();
    test_motions();
    test_scene_and_history();
    std::printf("%d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
