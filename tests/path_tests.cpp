// Checks paths, their speed graphs, what follows them, and the two layers.
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <string>

#include "animation/march.hpp"
#include "animation/links.hpp"
#include "animation/project.hpp"

using namespace animation;

static int failures = 0;
static const char* now_testing = "";

#define CHECK(condition) \
    ((condition) ? void() : (++failures, void(std::printf("%s, line %d: %s\n", now_testing, __LINE__, #condition))))

static bool near(double a, double b, double by = 0.01) { return std::abs(a - b) <= by; }

static Object& add_path(Scene& scene, std::vector<Value> points) {
    Object& path = scene.add(Shape::path, "Path");
    path.path.points = std::move(points);
    path.path.depart = 10;
    path.path.arrive = 110;
    return path;
}

static Object& add_camera(Scene& scene, double x, double y, double zoom) {
    Object& camera = scene.add(Shape::camera, "Camera");
    camera.view.base = Camera{.x = x, .y = y, .zoom = zoom}.value();
    return camera;
}

static Path with(std::vector<Value> points) {
    Path path;
    path.points = std::move(points);
    return path;
}

static void the_graph_decides_the_speed() {
    SpeedGraph steady;
    for (const double t : {0.0, 0.25, 0.5, 1.0}) CHECK(near(steady.distance_at(t), t));
    CHECK(near(steady.distance_at(-1), 0) && near(steady.distance_at(2), 1));

    // Fast in the first half, and three times slower in the second one.
    const SpeedGraph fast_first{{{0, 3}, {0.499f, 3}, {0.501f, 1}, {1, 1}}};
    CHECK(near(fast_first.distance_at(0.5), 0.75));
    CHECK(near(fast_first.distance_at(1), 1, 1e-6));
    CHECK(near(fast_first.speed_at(0.25), 3) && near(fast_first.speed_at(0.75), 1));

    // Nobody goes backwards, and a graph of zeros still arrives.
    const SpeedGraph stop{{{0, 1}, {0.4f, 0}, {0.6f, 0}, {1, 1}}};
    CHECK(near(stop.distance_at(0.42), stop.distance_at(0.58), 1e-6));
    double before = 0;
    for (int i = 0; i <= 100; ++i) {
        const double now = stop.distance_at(i / 100.0);
        CHECK(now >= before);
        before = now;
    }
    CHECK(near(SpeedGraph{{{0, 0}, {1, 0}}}.distance_at(1), 1) && near(SpeedGraph{{}}.distance_at(0.5), 0.5));
}

static void a_path_takes_its_time() {
    Path path;
    path.points = {{0, 0}, {100, 0}};
    path.depart = 10;
    path.arrive = 110;
    CHECK(near(path.progress(0), 0) && near(path.progress(60), 0.5) && near(path.progress(500), 1));
    path.after = AfterLast::loop;
    CHECK(near(path.progress(135), 0.25));
    path.after = AfterLast::ping_pong;
    CHECK(near(path.progress(135), 0.75) && path.goes_back(135) && !path.goes_back(60));
    CHECK(near(path.progress(235), 0.25) && !path.goes_back(235));
}

static void a_curve_passes_all_points_at_an_even_pace() {
    Path path;
    path.points = {{0, 0}, {100, 0}, {100, 300}, {-50, 300}};
    for (const bool rounded : {false, true}) {
        Path one = path;
        one.rounded = rounded;
        const Curve curve(one);
        for (const Value& point : one.points) {
            double closest = 1e9;
            for (int i = 0; i <= 2000; ++i) {
                const Value place = curve.at(i / 2000.0);
                closest = std::min(closest, static_cast<double>(std::hypot(place[0] - point[0], place[1] - point[1])));
            }
            CHECK(closest < 1.5);
        }
        const Value a = curve.at(0.2), b = curve.at(0.21), c = curve.at(0.7), d = curve.at(0.71);
        CHECK(near(std::hypot(b[0] - a[0], b[1] - a[1]), std::hypot(d[0] - c[0], d[1] - c[1]), 0.6));
    }
    Path straight;
    straight.points = {{0, 0}, {0, 100}};
    CHECK(near(Curve(straight).heading(0.5), 90) && near(Curve(straight).length(), 100));
    Path loop = path;
    loop.closed = true;
    const Curve closed(loop);
    CHECK(near(closed.at(0)[0], closed.at(1)[0]) && near(closed.at(0)[1], closed.at(1)[1]));
    // Nothing breaks without enough points.
    CHECK(near(Curve(Path{}).at(0.5)[0], 0) && near(Curve(with({{5, 6}})).at(0.5)[1], 6));
    CHECK(std::isfinite(Curve(with({{5, 6}, {5, 6}, {5, 6}})).at(0.5)[0]));
}

static void anything_can_follow_a_path() {
    Scene scene;
    const int path_id = add_path(scene, {{0, 0}, {200, 0}}).id;
    scene.find(path_id)->track(Property::position).base = {1000, 500};
    const int tank_id = scene.add(Shape::unit, "Tank").id;
    Object& tank = *scene.find(tank_id);
    tank.track(Property::position).base = {40, 40};
    CHECK(!scene.path_place(tank, 0));
    scene.follow(tank, path_id, 0);
    CHECK(tank.follows == path_id && tank.track(Property::position).at(0)[0] == 0);
    if (!scene.path_place(tank, 60)) {
        CHECK(false);
        return;
    }
    CHECK(near(scene.path_place(tank, 60)->x, 1100, 0.5) && near(scene.path_place(tank, 60)->y, 500, 0.5));
    tank.follow_delay = 50;
    tank.follow_side = 30;
    CHECK(near(scene.path_place(tank, 110)->x, 1100, 0.5) && near(scene.path_place(tank, 110)->y, 530, 0.5));
    // The path can be turned and moved itself.
    scene.find(path_id)->track(Property::rotation).base = {90};
    CHECK(near(scene.path_place(tank, 110)->x, 970, 0.5) && near(scene.path_place(tank, 110)->y, 600, 0.5));
    CHECK(near(scene.path_place(tank, 110)->heading, 90, 0.5));
    scene.follow(tank, 0, 110);
    CHECK(tank.follows == 0 && near(tank.track(Property::position).at(0)[0], 970, 0.5));
}

static void nothing_follows_itself() {
    Scene scene;
    const int path = add_path(scene, {{0, 0}, {200, 0}}).id, a = scene.add(Shape::unit, "A").id, b = scene.add(Shape::unit, "B").id;
    CHECK(!scene.can_follow(path, path) && !scene.can_follow(a, b) && scene.can_follow(a, path));
    scene.find(path)->parent = b;
    CHECK(!scene.can_follow(b, path) && scene.can_follow(a, path));
    scene.find(path)->parent = 0;
    scene.follow(*scene.find(a), path, 0);
    CHECK(!scene.can_parent(path, a));
    scene.remove(path);
    CHECK(scene.find(a)->follows == 0);
}

static void attaching_does_not_move_anything() {
    Scene scene;
    const int leader = scene.add(Shape::unit, "Leader").id, child = scene.add(Shape::unit, "Child").id;
    scene.find(leader)->track(Property::position).base = {300, 200};
    scene.find(leader)->track(Property::rotation).base = {90};
    scene.find(child)->track(Property::position).base = {340, 200};
    Object& object = *scene.find(child);
    scene.attach(object, leader, 0);
    CHECK(object.parent == leader && near(object.track(Property::position).base[0], 0, 0.1) && near(object.track(Property::position).base[1], -40, 0.1));
    scene.attach(object, 0, 0);
    CHECK(object.parent == 0 && near(object.track(Property::position).base[0], 340, 0.1) && near(object.track(Property::position).base[1], 200, 0.1));
}

static void old_projects_keep_their_look() {
    Scene scene;
    scene.resize(1920, 1080);
    Object& object = scene.add(Shape::rectangle, "Box");
    object.track(Property::position).base = {1920, 1080};  // was in pixels
    const auto file = std::filesystem::temp_directory_path() / "war_era_animator_old.json";
    give_ids(scene);  // or loading would do it
    save_project(scene, file);
    std::string text;
    {
        std::ifstream in(file);
        text.assign(std::istreambuf_iterator<char>(in), {});
    }
    auto old = nlohmann::ordered_json::parse(text);
    old["version"] = 3;
    // Its only camera was a part of the map.
    old["map"]["camera"] = {{"base", {5, 6, std::log(40.0), 0}}, {"keys", nlohmann::json::array()}, {"after_last", "Stay"}};
    std::ofstream(file) << old.dump();
    const Scene loaded = load_project(file);
    CHECK(near(loaded.camera_at(0).x, 5) && near(loaded.camera_at(0).zoom, 40, 0.1));
    CHECK(near(loaded.objects[0].track(Property::position).base[0], 1280, 0.1) && near(loaded.objects[0].width, 200 / 1.5, 0.1));
    std::filesystem::remove(file);
}

static void a_group_follows_a_path_with_its_speed() {
    Scene scene;
    Object& path = add_path(scene, {{0, 0}, {4000, 0}, {4000, 4000}});
    path.on_map = true;
    path.path.rounded = false;
    path.path.speed.points = {{0, 0}, {0.5f, 0}, {0.501f, 1}, {1, 1}};  // waits for half of the time
    Group& group = scene.add_group("Truck");
    group.count = 3;
    group.follows = path.id;
    Group plan = group;
    const auto route = route_of(scene, plan);
    CHECK(route.has_value() && plan.depart == 10 && plan.arrive == 110);
    CHECK(near(plan.to[0], 4000, 1) && near(plan.to[1], 4000, 1));
    const March march(plan, {Domain::land, 0.46f, true}, {}, route);
    const Stand waits = march.at(1, 30, 1), start = march.at(1, 0, 1), end = march.at(1, 200, 1);
    CHECK(std::hypot(waits.x - start.x, waits.y - start.y) < 30);
    CHECK(std::hypot(end.x - 4000, end.y - 4000) < 500);
    bool passes_corner = false;
    for (int frame = 0; frame < 120; ++frame) {
        const Stand stand = march.at(0, frame, 1);
        passes_corner |= std::hypot(stand.x - 4000, stand.y) < 400;
    }
    CHECK(passes_corner);
    group.follows = 999;
    CHECK(!route_of(scene, group));
}

static void the_ui_fits_films_of_all_sizes() {
    Scene scene;  // 1280 x 720
    Object& object = scene.add(Shape::text, "Title");
    object.track(Property::position).base = {1270, 710};
    scene.set_anchor(object, 1, 1);
    CHECK(near(object.track(Property::position).base[0], -10) && near(object.track(Property::position).base[1], -10));
    add_camera(scene, 3, 4, 50);
    scene.resize(1080, 1920);
    CHECK(near(scene.ui_width(), 720) && near(scene.ui_height(), 1280) && near(scene.ui_scale(), 1.5));
    CHECK(near(scene.camera_at(5).zoom, 75, 0.1) && near(scene.camera_at(5).x, 3));
    CHECK(near(object.track(Property::position).base[0], -10));

    // Between the layers and back: it stays where it is.
    scene.set_layer(object, true, 5);
    CHECK(object.on_map && scene.on_board(object));
    scene.set_layer(object, false, 5);
    CHECK(near(object.track(Property::position).base[0], -10, 0.1) && near(object.track(Property::position).base[1], -10, 0.1));
    CHECK(near(object.height, 100, 0.1));
}

static void a_path_takes_its_followers_to_the_other_layer() {
    Scene scene;
    const int path = add_path(scene, {{0, 0}, {200, 0}}).id;
    const int follower = scene.add(Shape::unit, "Tank").id;
    scene.follow(*scene.find(follower), path, 0);
    scene.set_layer(*scene.find(path), true, 0);
    CHECK(scene.on_board(*scene.find(follower)));
    const double length = 200.0 * map_units / scene.camera_at(0).zoom;
    CHECK(near(scene.find(path)->path.points[1][0], length, 0.5));
    CHECK(near(scene.find(follower)->width, length, 0.5));  // both were 200 long
}

static void the_film_switches_between_cameras() {
    Scene scene;
    CHECK(near(scene.camera_at(0).zoom, 1280 / 360.0));  // without a camera: the whole world
    const int a = add_camera(scene, 10, 20, 50).id, b = add_camera(scene, -30, 5, 200).id;
    CHECK(near(scene.camera_at(0).x, 10) && scene.live_camera(0)->id == a);
    scene.cuts.push_back({.frame = 60, .camera = b});
    scene.cuts.push_back({.frame = 100, .camera = a, .fly = 20});
    CHECK(near(scene.camera_at(59.9).x, 10) && near(scene.camera_at(60).x, -30) && near(scene.camera_at(60).zoom, 200, 0.1));
    CHECK(scene.live_camera(70)->id == b);
    // It flies to the next one, and does not jump at the beginning or the end.
    CHECK(near(scene.camera_at(100).x, -30, 0.1) && near(scene.camera_at(120).x, 10, 0.1));
    const Camera halfway = scene.camera_at(110);
    CHECK(halfway.x > -30 && halfway.x < 10 && halfway.zoom > 50 && halfway.zoom < 200);
    scene.look_through.camera = b;  // only in the editor
    CHECK(near(scene.camera_at(0).x, -30));
    CHECK(scene.live_camera(0, true)->id == a);
    Scene other = scene;
    other.look_through.camera = 0;
    CHECK(other == scene);
    scene.look_through.camera = 0;
    scene.remove(b);
    CHECK(scene.cuts.size() == 1 && near(scene.camera_at(70).x, 10));
}

static void cameras_follow_things() {
    Scene scene;
    const int tank = scene.add(Shape::unit, "Tank").id;
    scene.find(tank)->on_map = true;
    scene.find(tank)->track(Property::position).set_key(0, {1000, 2000});
    scene.find(tank)->track(Property::position).set_key(100, {3000, 2000});
    const int camera = add_camera(scene, 0, 0, 80).id;
    scene.attach(*scene.find(camera), tank, 0);
    CHECK(near(scene.camera_at(0).x, 10) && near(scene.camera_at(100).x, 30) && near(scene.camera_at(100).y, 20) && near(scene.camera_at(100).zoom, 80, 0.1));
    scene.attach(*scene.find(camera), 0, 100);
    CHECK(near(scene.camera_at(0).x, 30));  // it stays where it was when it let go

    const int path = add_path(scene, {{0, 0}, {200, 0}}).id;
    CHECK(!scene.can_follow(camera, path));  // a path on the screen is no place for a camera
    scene.set_layer(*scene.find(path), true, 0);
    scene.follow(*scene.find(camera), path, 0);
    const auto place = scene.path_place(*scene.find(camera), 60);
    CHECK(place && near(scene.camera_at(60).x, place->x / map_units));
    scene.set_layer(*scene.find(path), false, 60);  // now it has to let go
    CHECK(scene.find(camera)->follows == 0 && scene.find(camera)->on_map && near(scene.camera_at(0).zoom, 80, 0.1));
}

static void things_can_be_made_smaller_all_at_once() {
    Scene scene;
    add_camera(scene, 0, 0, 100);
    scene.map.things = 0.5f;
    Object& object = scene.add(Shape::unit, "Tank");  // 200 long on the screen
    scene.set_layer(object, true, 0);
    CHECK(near(object.width, 400, 0.5));
    scene.set_layer(object, false, 0);
    CHECK(near(object.width, 200, 0.5));
}

static void everything_is_saved() {
    Scene scene;
    Object& path = add_path(scene, {{0, 0}, {200, 0}, {5, 6}});
    path.path.speed.points = {{0, 1}, {0.3f, 4}, {1, 2}};
    path.path.closed = true;
    path.path.line = PathLine::progress;
    path.path.after = AfterLast::loop;
    const int path_id = path.id;
    Object& image = scene.add(Shape::image, "Image");
    image.image = "/somewhere/a picture.png";
    image.anchor = {0.5f, 1};
    image.follows = path_id;
    image.follow_delay = 12;
    image.follow_side = 3;
    Object& player = scene.add(Shape::player, "Player");
    player.player = {.id = "1", .name = "Somebody", .picture = "https://media.warera.io/a.jpg", .country = "2", .level = 7, .weekly_damage = 8, .total_damage = 9, .show_name = false, .show_flag = false, .show_level = false, .show_damage = true};
    scene.add_group("Truck").follows = path_id;
    const int camera = add_camera(scene, 1, 2, 30).id;
    scene.find(camera)->view.set_key(8, Camera{.x = 3, .y = 4, .zoom = 50}.value());
    scene.cuts.push_back({.frame = 40, .camera = camera, .fly = 6});
    scene.map.things = 0.7f;
    const auto file = std::filesystem::temp_directory_path() / "war_era_animator_paths.json";
    give_ids(scene);  // or loading would do it
    save_project(scene, file);
    CHECK(load_project(file) == scene);
    std::filesystem::remove(file);
}

int main() {
#define RUN(test) (now_testing = #test, test())
    RUN(the_graph_decides_the_speed);
    RUN(a_path_takes_its_time);
    RUN(a_curve_passes_all_points_at_an_even_pace);
    RUN(anything_can_follow_a_path);
    RUN(nothing_follows_itself);
    RUN(a_group_follows_a_path_with_its_speed);
    RUN(the_ui_fits_films_of_all_sizes);
    RUN(a_path_takes_its_followers_to_the_other_layer);
    RUN(the_film_switches_between_cameras);
    RUN(cameras_follow_things);
    RUN(attaching_does_not_move_anything);
    RUN(old_projects_keep_their_look);
    RUN(things_can_be_made_smaller_all_at_once);
    RUN(everything_is_saved);
    std::printf("%d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
