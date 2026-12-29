// Checks what the timeline does with frames and keys, without a window.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "animation/timing.hpp"

using namespace animation;

static int failures = 0;
static const char* now_testing = "";

#define CHECK(condition) \
    ((condition) ? void() : (++failures, void(std::printf("%s, line %d: %s\n", now_testing, __LINE__, #condition))))

static bool near(double a, double b) { return std::abs(a - b) < 1e-6; }

static void zooming_keeps_the_frame_under_the_mouse() {
    TimeView view;
    view.update(600, 300);
    CHECK(near(view.scale, 2) && near(view.x_of(300), 600));  // at first, the whole film
    const double frame = view.frame_at(400);
    view.zoom(3, 400, 600, 300);
    CHECK(near(view.frame_at(400), frame));
    CHECK(near(view.scale, 6));
    view.zoom(0.01, 100, 600, 300);
    CHECK(view.whole_film && near(view.scale, 2) && near(view.first, 0));
    view.update(900, 300);  // the window gets wider
    CHECK(near(view.scale, 3));
}

static void the_view_moves_only_if_it_must() {
    TimeView view;
    view.update(600, 300);
    view.zoom(4, 0, 600, 300);  // 0 to 75
    view.show(50, 600, 300);
    CHECK(near(view.first, 0));
    view.show(200, 600, 300);
    CHECK(view.first < 200 && view.first + 75 > 200);
    view.show(10, 600, 300);
    CHECK(view.first <= 10);
    view.move(-1000, 600, 300);
    CHECK(near(view.first, 0));
    view.move(100000, 600, 300);
    CHECK(view.first < 300);
}

static void numbers_have_enough_room() {
    for (const double scale : {0.01, 0.3, 1.0, 2.0, 7.0, 60.0}) CHECK(label_step(scale, 50, 30) * scale >= 50 || scale < 0.02);
    CHECK(label_step(60, 50, 30) == 1);
    CHECK(label_step(2, 50, 30) == 30);
    CHECK(label_step(1, 50, 30) == 60);
}

static void dragged_things_snap() {
    CHECK(snap(9.4, {10}, {50}, 3).moved == 9);
    CHECK(!snap(9.4, {10}, {50}, 3).to);
    CHECK(snap(38.2, {10}, {50}, 3).moved == 40);
    CHECK(snap(38.2, {10}, {50}, 3).to == 50);
    CHECK(snap(38.2, {10}, {50, 48}, 3).to == 48);
    CHECK(snap(28.0, {10, 21}, {50}, 3).moved == 29);  // the other end of a bar
    CHECK(snap(38.2, {10}, {50}, 0).moved == 38);
}

static void jumps_go_from_one_moment_to_the_next() {
    Scene scene;
    scene.length = 200;
    Object& a = scene.add(Shape::rectangle, "a");
    const int id = a.id;
    a.start = 5;
    a.track(Property::position).set_key(20, {});
    a.track(Property::position).set_key(60, {});
    a.track(Property::opacity).set_key(60, {});
    a.effects.push_back(make_effect(EffectKind::fade_in, 30));
    const std::int32_t fade_end = a.effects.front().end;
    Object& b = scene.add(Shape::rectangle, "b");
    b.track(Property::position).set_key(100, {});
    b.track(Property::position).set_key(900, {});  // after the film

    const auto own = moments(scene, id);
    CHECK((own == std::vector<std::int32_t>{5, 20, 30, fade_end, 60}));
    CHECK(moments(scene, 0).back() == 100);
    CHECK(next_moment(own, 20, true) == 30);
    CHECK(next_moment(own, 20, false) == 5);
    CHECK(next_moment(own, 21, false) == 20);
    CHECK(!next_moment(own, 60, true));
    CHECK(!next_moment(own, 5, false));
}

static void a_moved_key_replaces_the_one_below() {
    Track track;
    track.set_key(10, {1});
    track.set_key(20, {2});
    track.set_key(30, {3});
    Key* moved = track.key_at(10);
    moved->frame = 20;
    drop_keys(track, {moved});
    CHECK(track.keys.size() == 2);
    CHECK(track.key_at(20) == moved && track.key_at(20)->value[0] == 1);

    track.key_at(30)->frame = 20;  // two moved keys on one frame
    drop_keys(track, {&track.keys.front(), &track.keys.back()});
    CHECK(track.keys.size() == 1);
}

static void copied_keys_keep_their_distance_and_ease() {
    Scene scene;
    const int a = scene.add(Shape::rectangle, "a").id, b = scene.add(Shape::rectangle, "b").id, camera = scene.add(Shape::camera, "c").id;
    Track& position = scene.find(a)->track(Property::position);
    position.set_key(10, {1, 1}).ease.kind = EaseKind::bounce_out;
    position.set_key(25, {2, 2});
    Track& opacity = scene.find(a)->track(Property::opacity);
    opacity.set_key(12, {0.5f});
    const auto copied = copy_keys(scene, {&position.keys.front(), &position.keys.back(), &opacity.keys.front()});
    CHECK(copied.size() == 3);

    CHECK(paste_keys(scene, copied, 100, a).size() == 3);
    CHECK(position.keys.size() == 4);
    CHECK(position.key_at(100) && position.key_at(100)->ease.kind == EaseKind::bounce_out);
    CHECK(position.key_at(115) && position.key_at(115)->value[0] == 2);
    CHECK(opacity.key_at(102));

    CHECK(paste_keys(scene, copied, 0, b).size() == 3);  // onto another object
    CHECK(scene.find(b)->track(Property::position).keys.size() == 2);
    CHECK(paste_keys(scene, copied, 0, camera).empty());
    CHECK(paste_keys(scene, copied, 50, 0).size() == 3);  // nothing selected: where they come from
    CHECK(position.key_at(50));
    CHECK(paste_keys(scene, {}, 50, a).empty());
}

#define RUN(test) (now_testing = #test, test())

int main() {
    RUN(zooming_keeps_the_frame_under_the_mouse);
    RUN(the_view_moves_only_if_it_must);
    RUN(numbers_have_enough_room);
    RUN(dragged_things_snap);
    RUN(jumps_go_from_one_moment_to_the_next);
    RUN(a_moved_key_replaces_the_one_below);
    RUN(copied_keys_keep_their_distance_and_ease);
    std::printf("%d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
