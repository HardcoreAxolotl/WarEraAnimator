// What belongs together in time: links, markers, inserting time, and the list of everything that happens.
#include <algorithm>
#include <cstdio>
#include <filesystem>

#include "animation/clipboard.hpp"
#include "animation/events.hpp"
#include "animation/links.hpp"
#include "animation/project.hpp"

using namespace animation;

static int failures = 0;
static const char* now_testing = "";
#define CHECK(condition) ((condition) ? void() : (++failures, void(std::printf("%s, line %d: %s\n", now_testing, __LINE__, #condition))))

// A war at 100, tanks that leave at 60 and shoot at 150, a card at 140 with a key and an effect, and a sound at 150.
struct War {
    Scene scene;
    int war = 0, tanks = 0, enemy = 0, card = 0, sound = 0, capture = 0;

    War() {
        scene.length = 500;
        scene.map.relations.push_back({.frame = 100, .a = "x", .b = "y"});
        scene.map.captures.push_back({.frame = 260, .length = 40, .region = "r", .owner = "x"});
        scene.sounds.push_back({.file = "guns.ogg", .kind = SoundKind::effect, .start = 150, .end = 250});
        enemy = scene.add_group("Tank").id;
        Group& group = scene.add_group("Tank");
        tanks = group.id;
        group.country = "x";
        group.depart = 60;
        group.arrive = 140;
        group.target = enemy;
        group.fight_start = 150;
        group.fight_end = 250;
        scene.find_group(enemy)->losses = 3;
        Object& object = scene.add(Shape::battle, "Card");
        card = object.id;
        object.start = 140;
        object.end = 300;
        object.battle.start = 150;
        object.battle.end = 250;
        object.track(Property::position).set_key(145, {});
        object.effects.push_back(make_effect(EffectKind::fade_in, 140));
        give_ids(scene);
        war = scene.map.relations.front().id;
        capture = scene.map.captures.front().id;
        sound = scene.sounds.front().id;
    }
    std::int32_t& war_frame() { return scene.map.relations.front().frame; }
    std::int32_t start(int id, Part part = Part::whole) { return span_of(scene, {id, part})->start; }
    void change(auto&& how) {
        const Scene before = scene;
        how();
        settle_links(scene, before);
    }
};

static void a_chain_moves_together() {
    War w;
    CHECK(link(w.scene, {w.tanks, Part::fight}, {{w.war}}));
    CHECK(link(w.scene, {w.card}, {{w.tanks, Part::fight}}));
    CHECK(link(w.scene, {w.sound}, {{w.tanks, Part::fight}}));
    CHECK(link(w.scene, {w.capture}, {{w.tanks, Part::fight}, true}));
    CHECK(link_of(w.scene, {w.card})->offset == -10 && link_of(w.scene, {w.capture})->offset == 10);
    w.change([&] { w.war_frame() = 130; });
    CHECK(w.start(w.tanks, Part::fight) == 180 && w.start(w.tanks) == 60);
    CHECK(w.start(w.card) == 170 && w.start(w.card, Part::fight) == 180 && w.scene.find(w.card)->end == 330);
    CHECK(w.scene.find(w.card)->track(Property::position).keys.front().frame == 175 && w.scene.find(w.card)->effects.front().start == 170);
    CHECK(w.start(w.sound) == 180 && w.scene.sounds.front().end == 280 && w.start(w.capture) == 290);
    // Longer fight: what waits for its end comes later, and the rest stays.
    w.change([&] { w.scene.find_group(w.tanks)->fight_end += 20; });
    CHECK(w.start(w.capture) == 310 && w.start(w.sound) == 180);
    // Settling twice changes nothing.
    const Scene settled = w.scene;
    settle_links(w.scene, settled);
    CHECK(w.scene == settled);
}

static void moving_it_yourself_changes_the_distance() {
    War w;
    link(w.scene, {w.sound}, {{w.war}});
    w.change([&] { w.scene.sounds.front().start = 170; });
    CHECK(w.start(w.sound) == 170 && link_of(w.scene, {w.sound})->offset == 70);
    w.change([&] { w.war_frame() += 5; w.scene.sounds.front().start += 5; });  // both together
    CHECK(w.start(w.sound) == 175 && link_of(w.scene, {w.sound})->offset == 70);
    w.change([&] { w.scene.links.front().offset = 10; });
    CHECK(w.start(w.sound) == 115);
}

static void nothing_happens_before_the_film() {
    War w;
    link(w.scene, {w.card}, {{w.war}});
    w.scene.links.front().offset = -30;
    w.change([&] {});
    CHECK(w.start(w.card) == 70);
    w.change([&] { w.war_frame() = 10; });
    CHECK(w.start(w.card) == 0 && w.scene.find(w.card)->battle.start == 10 && w.scene.links.front().offset == -30);
    w.change([&] { w.war_frame() = 100; });
    CHECK(w.start(w.card) == 70 && w.scene.find(w.card)->battle.start == 80);
}

static void circles_are_refused() {
    War w;
    CHECK(link(w.scene, {w.card}, {{w.war}}));
    CHECK(link(w.scene, {w.sound}, {{w.card}}));
    CHECK(!link(w.scene, {w.war}, {{w.sound}}));
    CHECK(!link(w.scene, {w.war}, {{w.war}}));
    CHECK(!link(w.scene, {w.tanks}, {{w.tanks, Part::fight}}));  // the fight comes along with the tanks
    CHECK(link(w.scene, {w.tanks, Part::fight}, {{w.tanks}, true}));
    CHECK(!link(w.scene, {w.tanks}, {{w.tanks, Part::fight}}));
    CHECK(link(w.scene, {w.tanks, Part::fight}, {{w.war}}));     // now it does not
    CHECK(link(w.scene, {w.tanks}, {{w.tanks, Part::fight}}));
    CHECK(link(w.scene, {w.sound}, {{w.sound == 0 ? 1 : w.war}}));  // a new link replaces the old one
    CHECK(std::ranges::count(w.scene.links, w.sound, &Link::id) == 1);
    CHECK(!link(w.scene, {w.war}, {{999}}));
    // Without the link of the fight, the tanks would wait for themselves.
    w.change([&] { unlink(w.scene, {w.tanks, Part::fight}); });
    CHECK(!link_of(w.scene, {w.tanks}));
}

static void what_is_gone_lets_go() {
    War w;
    link(w.scene, {w.sound}, {{w.card}});
    link(w.scene, {w.card}, {{w.war}});
    w.change([&] { w.scene.remove(w.card); });
    CHECK(w.scene.links.empty() && w.start(w.sound) == 150);
}

static void a_group_on_a_path_has_its_times() {
    War w;
    Object& path = w.scene.add(Shape::path, "Path");
    path.path.points = {{0, 0}, {100, 0}};
    path.path.depart = 20;
    path.path.arrive = 90;
    const int id = path.id;
    w.scene.find_group(w.tanks)->follows = id;
    CHECK(w.start(w.tanks) == 20 && !link(w.scene, {w.tanks}, {{w.war}}));
    CHECK(link(w.scene, {w.sound}, {{w.tanks}, true}));
    CHECK(!link(w.scene, {id, Part::travel}, {{w.sound}}));
    CHECK(link(w.scene, {id, Part::travel}, {{w.war}}));
    w.change([&] { w.war_frame() += 10; });
    CHECK(w.start(id, Part::travel) == 30 && w.start(w.sound) == 160);
}

static void the_end_of_the_film_can_be_waited_for() {
    War w;
    CHECK(link(w.scene, {w.sound}, {{0}, true}));
    w.change([&] { w.scene.length = 600; });
    CHECK(w.start(w.sound) == 250);
}

static void copies_keep_their_links() {
    War w;
    link(w.scene, {w.tanks, Part::fight}, {{w.war}});
    link(w.scene, {w.card}, {{w.tanks, Part::fight}});
    const Clipboard copied = copy_things(w.scene, {w.tanks, w.card});
    const std::vector<int> made = paste_things(w.scene, copied);
    CHECK(made.size() == 2 && w.scene.links.size() == 4);
    CHECK(link_of(w.scene, {made[0]})->to == made[1] && link_of(w.scene, {made[1], Part::fight})->to == w.war);
}

static void time_can_be_inserted() {
    War w;
    link(w.scene, {w.sound}, {{w.war}});
    link(w.scene, {w.tanks}, {{w.war}});  // 40 frames before the war
    w.scene.map.captures.front().frame = 110;
    w.scene.markers.push_back({.frame = 120});
    insert_time(w.scene, 120, 30);
    CHECK(w.scene.length == 530 && w.war_frame() == 100 && w.start(w.sound) == 180 && w.start(w.tanks) == 60);
    CHECK(w.scene.find_group(w.tanks)->arrive == 170 && w.scene.map.captures.front().length == 70 && w.scene.markers.front().frame == 150);
    const Scene now = w.scene;
    settle_links(w.scene, now);
    CHECK(w.scene.find_group(w.tanks)->depart == 60 && w.start(w.sound) == 180);
    // At the start: what was always there still is.
    insert_time(w.scene, 0, 10);
    CHECK(w.scene.find_group(w.tanks)->start == 0 && w.war_frame() == 110);
    remove_time(w.scene, 0, 10);
    remove_time(w.scene, 120, 30);
    CHECK(w.scene.length == 500 && w.start(w.sound) == 150 && w.scene.find_group(w.tanks)->arrive == 140 && w.start(w.card) == 140);
}

static void time_can_be_taken_away() {
    War w;
    Object& title = w.scene.add(Shape::text, "Title");
    const int id = title.id;
    title.start = 160;
    title.end = 180;
    Object& moving = w.scene.add(Shape::rectangle, "Moving");
    const int moving_id = moving.id;
    moving.track(Property::position).set_key(100, {0, 0}).ease.kind = EaseKind::linear;
    moving.track(Property::position).set_key(200, {100, 0});
    moving.track(Property::position).set_key(155, {55, 0}).ease.kind = EaseKind::linear;
    w.scene.map.captures.front().frame = 170;
    remove_time(w.scene, 150, 50);
    CHECK(w.scene.length == 450 && !w.scene.find(id));
    CHECK(w.scene.map.captures.size() == 1 && w.scene.map.captures.front().frame == 150 && w.scene.map.captures.front().length == 40);
    const Track& track = w.scene.find(moving_id)->track(Property::position);
    CHECK(track.keys.size() == 2 && track.at(150)[0] == 100);
    CHECK(w.scene.find_group(w.tanks)->fight_start == 150 && w.scene.find_group(w.tanks)->fight_end == 200);
    remove_time(w.scene, 0, 10000);
    CHECK(w.scene.length == 10);
}

static void events_are_in_order() {
    War w;
    w.scene.find_group(w.tanks)->after = AfterArrival::explode;
    w.scene.markers.push_back({.frame = 5, .name = "Start", .color = {}, .id = 77});
    w.scene.map.relations.push_front({.frame = 0, .a = "x", .b = "z", .relation = Relation::neutral, .announce = false});
    const auto events = events_of(w.scene, all_events, [](const std::string&) { return true; });
    const auto count = [&](EventKind kind) { return std::ranges::count(events, kind, &Event::kind); };
    CHECK(std::ranges::is_sorted(events, {}, &Event::frame));
    CHECK(count(EventKind::war) == 1 && count(EventKind::peace) == 0 && count(EventKind::capture) == 1 && count(EventKind::loss) == 3);
    CHECK(count(EventKind::marker) == 1 && count(EventKind::explosion) == 6 && count(EventKind::appears) == 1 && count(EventKind::disappears) == 1);
    CHECK(count(EventKind::leaving) == 2 && count(EventKind::arrival) == 2);
    CHECK(count(EventKind::shot) > 10);
    for (const Event& event : events) if (event.kind == EventKind::shot) CHECK(event.id == w.tanks && event.frame >= 150 && event.frame < 250);
    CHECK(events_of(w.scene, only(EventKind::war)).size() == 1);
    CHECK(events_of(w.scene, only(EventKind::shot)).empty());  // nobody said who has a gun
    CHECK(events_of(w.scene, only(EventKind::war)).front().countries == std::vector<std::string>({"x", "y"}));
}

static void followers_are_known() {
    War w;
    link(w.scene, {w.tanks, Part::fight}, {{w.war}});
    link(w.scene, {w.card}, {{w.tanks, Part::fight}});
    CHECK((followers_of(w.scene, {{w.war}}) == std::set<Thing>{{w.tanks, Part::fight}, {w.card}}));
    CHECK(followers_of(w.scene, {{w.tanks}}).empty());
}

static void links_are_saved() {
    War w;
    link(w.scene, {w.tanks, Part::fight}, {{w.war}});
    link(w.scene, {w.sound}, {{w.tanks, Part::fight}, true});
    w.scene.markers.push_back({.frame = 5, .name = "Start"});
    give_ids(w.scene);
    const auto file = std::filesystem::temp_directory_path() / "war_era_time_test.json";
    save_project(w.scene, file);
    CHECK(load_project(file) == w.scene);
    std::filesystem::remove(file);
}

#define RUN(test) (now_testing = #test, test())

int main() {
    RUN(a_chain_moves_together);
    RUN(moving_it_yourself_changes_the_distance);
    RUN(nothing_happens_before_the_film);
    RUN(circles_are_refused);
    RUN(what_is_gone_lets_go);
    RUN(a_group_on_a_path_has_its_times);
    RUN(the_end_of_the_film_can_be_waited_for);
    RUN(copies_keep_their_links);
    RUN(time_can_be_inserted);
    RUN(time_can_be_taken_away);
    RUN(events_are_in_order);
    RUN(followers_are_known);
    RUN(links_are_saved);
    std::printf("%d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
