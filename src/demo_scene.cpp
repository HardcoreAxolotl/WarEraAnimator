#include "demo_scene.hpp"

#include <algorithm>
#include <string>

#include "animation/base.hpp"
#include "animation/links.hpp"
#include "group_render.hpp"
#include "units.hpp"
#include "warera/world.hpp"

using namespace animation;

namespace {

// The ids of War Era's server.
const std::string egypt = "6813b6d546e731854c7ac845", libya = "6813b6d546e731854c7ac852", greece = "6813b6d446e731854c7ac7e8", algeria = "6813b6d546e731854c7ac84b";

// Libya's regions.
const std::string tripoli = "6813b7099403bc4170a5d975", fezzan = "6813b7099403bc4170a5d978", benghazi = "6adf5d232e32f1b904a1bc7d",
                  jabal = "6813b7099403bc4170a5d97b", kufra = "6813b7099403bc4170a5d97e";

const std::string sahara = "6813b7099403bc4170a5d981";  // the east of Algeria

constexpr double close_zoom = 92.0;  // of the camera, in pixels per degree

Value place(double longitude, double latitude) {
    const SkPoint point = warera::project(longitude, latitude);
    return {point.x() * map_units, point.y() * map_units};
}

Group& add_group(Scene& scene, const std::string& unit, const std::string& name, const std::string& country, int count, Value from, Value to,
                 int depart, int arrive) {
    Group& group = scene.add_group(unit);
    group.name = name;
    group.country = country;
    group.count = count;
    group.length = units::find(unit)->map_size * units::board_scale;
    group.from = from;
    group.to = to;
    group.depart = depart;
    group.arrive = arrive;
    return group;
}

void fight(Group& group, const Group& target, int from, int to) {
    group.target = target.id;
    group.fight_start = from;
    group.fight_end = to;
}

void add_effect(Object& object, EffectKind kind, int start, int length) {
    object.effects.push_back(make_effect(kind, start));
    object.effects.back().end = start + length;
}

void add_sound(Scene& scene, const std::string& file, SoundKind kind, int start, int end, float volume) {
    scene.sounds.push_back({.file = ASSETS_FOLDER "/demo/" + file, .kind = kind, .start = start, .end = end, .volume = volume});
}

}  // namespace

// A made-up war over Libya: Egypt comes by land and Greece by sea, and they fight through the night.
// It shows most of what the editor can do; delete what you do not need.
Scene make_demo_scene() {
    Scene scene;
    scene.length = 480;
    scene.background = {0.20f, 0.33f, 0.42f, 1.0f};

    // ---------------------------------------------------------------- the world
    // All of Libya is Libyan at the start, no matter who has it in the game today.
    for (const std::string& region : {tripoli, fezzan, benghazi, jabal, kufra}) scene.map.start_owners[region] = libya;
    scene.map.captures.push_back({.frame = 338, .length = 45, .region = jabal, .owner = egypt});
    scene.map.captures.push_back({.frame = 362, .length = 40, .region = benghazi, .owner = greece});
    scene.map.captures.push_back({.frame = 385, .length = 45, .region = kufra, .owner = egypt});
    scene.map.start_owners[sahara] = algeria;
    for (const std::string& enemy : {egypt, greece, algeria}) {
        scene.map.relations.push_back({.frame = 0, .a = enemy, .b = libya, .relation = Relation::neutral, .announce = false});
    }
    scene.map.relations.push_back({.frame = 88, .a = egypt, .b = libya, .relation = Relation::war});
    scene.map.relations.push_back({.frame = 175, .a = greece, .b = libya, .relation = Relation::war});
    scene.map.looks[libya] = {.name = "", .own_color = false, .color = {}, .glow = true};
    scene.map.looks[algeria] = {.name = "", .own_color = true, .color = {0.72f, 0.50f, 0.16f, 1}, .glow = false};  // or it would be as green as Libya

    // It gets dark when the fight starts, and the sun rises on what is left. The date on the screen runs along with it.
    scene.map.night = {.on = true, .hour = 11.0f, .speed = 1.3f, .lights = true};
    constexpr double morning = 1798542000;  // 29 December 2026, 11:00
    const double hours = scene.map.night.speed * scene.length / scene.frames_per_second;
    scene.map.calendar = {.shown = true, .with_hour = true, .from = morning, .to = morning + hours * 3600, .start = 0, .end = scene.length};

    // ---------------------------------------------------------------- cameras
    // The film opens on the whole world, flies to the coast, and at the end shows what became of Libya.
    const SkPoint middle = warera::project(23.6, 31.2);
    const Camera battlefield{.x = middle.x(), .y = middle.y(), .zoom = close_zoom};
    Object& overview = scene.add(Shape::camera, "Overview");
    overview.view.set_key(0, Camera{.zoom = scene.width / 360.0}.value());
    overview.view.set_key(50, battlefield.value());
    overview.view.set_key(200, battlefield.value());
    overview.view.set_key(300, Camera{.x = middle.x() - 0.2, .y = middle.y() + 0.3, .zoom = close_zoom * 1.2}.value());
    overview.view.set_key(345, Camera{.x = middle.x() - 0.2, .y = middle.y() + 0.3, .zoom = close_zoom * 1.2}.value());
    const SkPoint end = warera::project(19.0, 30.0);
    overview.view.set_key(430, Camera{.x = end.x(), .y = end.y(), .zoom = close_zoom * 0.42}.value());

    // ---------------------------------------------------------------- military units
    // Two bases with made-up members. Egypt's army comes out of the first one, and Libya's supplies drive into the other.
    const auto add_base = [&](const std::string& name, const std::string& country, Value where, int level, int people) {
        Object& base = scene.add(Shape::base, name);
        base.on_map = true;
        base.width = 190 * units::board_scale;
        base.track(Property::position).base = where;
        base.player.name = name;
        base.player.country = country;
        base.player.is_unit = true;
        base.army = {.people = made_up_members(people, base.id), .headquarters = level, .dormitories = level, .type = "State Army", .announcement = ""};
        base.player.members = people;
        return base.id;
    };
    const int falcons = add_base("Nile Falcons", egypt, place(28.6, 30.2), 5, 24), foxes = add_base("Sand Foxes", libya, place(19.6, 28.3), 3, 14);
    scene.find(falcons)->army.announcement = "To the coast!";
    scene.find(falcons)->army.show_announcement = true;

    // ---------------------------------------------------------------- armies
    Group& defenders = add_group(scene, "Tank", "Libya's tanks", libya, 8, place(17.8, 28.6), place(20.9, 30.4), 20, 135);
    defenders.camp = Formation::echelon;
    defenders.losses = 6;

    Group& attackers = add_group(scene, "Tank", "Egypt's tanks", egypt, 8, place(28.6, 29.9), place(24.2, 30.3), 25, 140);
    attackers.march = Formation::two_columns;
    attackers.camp = Formation::wedge;
    attackers.losses = 2;
    attackers.from_base = falcons;  // in two waves, with its members
    seat_members(scene, attackers, *scene.find(falcons));
    attackers.rider_names = false;
    attackers.waves = 2;
    attackers.wave_gap = 22;

    Group& convoy = add_group(scene, "Truck", "Supplies", libya, 5, place(15.6, 28.2), place(19.6, 28.3), 60, 300);
    convoy.via = {place(17.6, 27.8)};
    convoy.flags = convoy.route = true;
    convoy.to_base = foxes;

    // Crete is in the way, so they sail around it.
    Group& fleet = add_group(scene, "Warship", "Greece's fleet", greece, 4, place(25.7, 35.8), place(21.0, 33.7), 0, 165);
    fleet.camp = Formation::echelon;
    fleet.face_ahead = false;
    fleet.facing = 160;

    // Tanks cannot swim: they drive to the coast of Crete, take landing ships, and drive on in Libya.
    Group& landing_force = add_group(scene, "Tank", "Greece's landing", greece, 4, place(24.7, 35.25), place(21.9, 32.3), 180, 335);
    landing_force.by_ship = true;
    landing_force.camp = Formation::line;

    Group& jets = add_group(scene, "Jet", "Air cover", egypt, 3, place(31.0, 32.6), place(24.0, 32.0), 100, 180);
    jets.after = AfterArrival::circle;
    jets.from_base = falcons;
    seat_members(scene, jets, *scene.find(falcons));  // others than those in the tanks, and with their names

    // Where they come down, the picture shakes.
    Group& missiles = add_group(scene, "Missile", "Missiles", greece, 4, place(21.0, 33.7), place(20.6, 30.5), 225, 262);
    missiles.after = AfterArrival::explode;
    missiles.camp = Formation::loose;
    missiles.spacing = 1.6f;
    missiles.start = 225;

    fight(defenders, attackers, 140, 330);
    fight(attackers, defenders, 140, 330);
    fight(fleet, defenders, 185, 330);
    attackers.numbers = defenders.numbers = true;  // the damage, above whoever is hit
    attackers.hit = 52000;
    defenders.hit = 38000;

    // ---------------------------------------------------------------- the helicopter
    // One unit by itself, on a path that was drawn by hand.
    Object& helicopter = scene.add(Shape::unit, "Helicopter");
    const units::UnitInfo& info = *units::find("Helicopter");
    helicopter.unit = "Helicopter";
    helicopter.on_map = true;
    helicopter.width = info.map_size * units::board_scale;
    helicopter.track(Property::color).base = {info.color.fR, info.color.fG, info.color.fB};
    const int helicopter_id = helicopter.id;

    // The graph of the path says how fast it flies: it nearly stops halfway, to look around.
    Object& patrol = scene.add(Shape::path, "Patrol");
    patrol.on_map = true;
    patrol.outline = 3;
    patrol.track(Property::color).base = {0.75f, 0.85f, 0.65f};
    const Value start = place(16.8, 33.4);
    patrol.track(Property::position).base = start;
    for (const Value& point : {start, place(18.9, 32.6), place(19.2, 31.4), place(17.6, 31.5), place(16.2, 32.6)}) {
        patrol.path.points.push_back({point[0] - start[0], point[1] - start[1]});
    }
    patrol.path.depart = 40;
    patrol.path.arrive = 330;
    patrol.path.line = PathLine::progress;
    patrol.path.speed.points = {{0, 1}, {0.35f, 1.4f}, {0.5f, 0.1f}, {0.6f, 0.1f}, {0.75f, 1.4f}, {1, 1}};
    scene.find(helicopter_id)->follows = patrol.id;
    scene.find(helicopter_id)->face_travel = true;

    // A second camera that stays with the helicopter for a moment, and then the film flies back to the first one.
    Object& chase = scene.add(Shape::camera, "Helicopter camera");
    chase.parent = helicopter_id;
    chase.view.base = Camera{.zoom = 190}.value();
    scene.cuts.push_back({.frame = 58, .camera = chase.id, .fly = 14});
    scene.cuts.push_back({.frame = 98, .camera = overview.id, .fly = 20});

    // ---------------------------------------------------------------- war cards
    // The big one stands on the screen. All its numbers are made up; "Find real battles" fills in real ones.
    Object& battle = scene.add(Shape::battle, "Battle of Jabal al Akhdar");
    const int battle_id = battle.id;
    battle.width = 370;
    battle.anchor = {1, 0.5f};  // from the middle of the right side
    battle.track(Property::position).base = {-215, 10};
    battle.start = 128;
    battle.end = 385;
    battle.battle = {.title = "Jabal al Akhdar",
                     .defender = libya,
                     .attacker = egypt,
                     .resource = "",
                     .rounds = {{41.2e6, 33.7e6, 300, 214}, {38.5e6, 52.9e6, 187, 300}, {29.8e6, 61.4e6, 96, 300}},
                     .fighters = {},
                     .defender_bounty = 0.05f,
                     .attacker_bounty = 0.08f,
                     .start = 140,
                     .end = 330,
                     .show_graph = true};
    // Drawn by hand: Libya is far ahead, and then Egypt breaks through.
    battle.battle.defender_flow = {{0, 0}, {0.3, 0.42}, {0.62, 0.86}, {1, 1}};
    battle.battle.attacker_flow = {{0, 0}, {0.3, 0.14}, {0.62, 0.38}, {0.8, 0.8}, {1, 1}};
    add_effect(battle, EffectKind::slide_in, 128, 18);
    battle.effects.back().direction = 0;
    battle.effects.back().amount = 460;
    add_effect(battle, EffectKind::fade_out, 368, 17);

    // The small one stands on the board, at the place that is fought for, like on the game's own map.
    Object& landing = scene.add(Shape::battle, "Battle of Benghazi");
    landing.on_map = true;
    landing.width = 240;
    landing.track(Property::position).base = place(19.0, 32.4);
    landing.start = 185;
    landing.end = 372;
    landing.battle = {.title = "Benghazi",
                      .defender = libya,
                      .attacker = greece,
                      .resource = "",
                      .rounds = {{12.4e9, 21.6e9, 171, 300}, {0.91e12, 4.125e12, 122, 300}},  // from billions to trillions
                      .fighters = {},
                      .start = 190,
                      .end = 345,
                      .small = true};
    add_effect(landing, EffectKind::grow_in, 185, 14);
    add_effect(landing, EffectKind::fade_out, 357, 15);

    // ---------------------------------------------------------------- titles
    const auto add_title = [&](const std::string& name, const std::string& text, int from, int to) {
        Object& title = scene.add(Shape::text, name);
        title.text = text;
        title.height = 110;
        title.outline = 8;
        title.anchor = {0.5f, 0};  // in the UI, from the middle of the top
        title.track(Property::position).base = {0, 150};
        title.start = from;
        title.end = to;
        add_effect(title, EffectKind::reveal_in, from + 4, 24);
        add_effect(title, EffectKind::fade_out, to - 16, 16);
    };
    add_title("Title", "War Era Animator", 0, 76);
    add_title("Last words", "The coast has fallen", 400, scene.length);

    // ---------------------------------------------------------------- sound
    add_sound(scene, "music.ogg", SoundKind::music, 0, scene.length, 0.8f);
    scene.sounds.back().fade_out = 1.5f;
    add_sound(scene, "guns.ogg", SoundKind::effect, 140, 330, 0.6f);
    add_sound(scene, "explosion.ogg", SoundKind::effect, 262, 340, 1.0f);

    // ---------------------------------------------------------------- what belongs together
    // Move a declaration of war in the timeline, and its attack, card, sound and captures come along.
    give_ids(scene);
    const auto capture_of = [&](const std::string& region) { return Thing{std::ranges::find(scene.map.captures, region, &Capture::region)->id}; };
    const auto war_of = [&](const std::string& country) {
        return Thing{std::ranges::find_if(scene.map.relations, [&](const RelationChange& change) { return change.a == country && change.relation == Relation::war; })->id};
    };
    const auto sound_of = [&](const std::string& name) { return Thing{std::ranges::find_if(scene.sounds, [&](const Sound& sound) { return sound.file.ends_with(name); })->id}; };
    const Thing battle_of_egypt{attackers.id, Part::fight}, battle_of_greece{fleet.id, Part::fight};
    link(scene, {attackers.id}, {war_of(egypt)});
    link(scene, battle_of_egypt, {{attackers.id}, true});
    link(scene, {defenders.id, Part::fight}, {battle_of_egypt});
    link(scene, {battle_id}, {battle_of_egypt});
    link(scene, sound_of("guns.ogg"), {battle_of_egypt});
    link(scene, capture_of(jabal), {battle_of_egypt, true});
    link(scene, capture_of(kufra), {capture_of(jabal), true});
    link(scene, {fleet.id}, {war_of(greece)});
    link(scene, battle_of_greece, {{fleet.id}, true});
    link(scene, {landing.id}, {war_of(greece)});
    link(scene, {missiles.id}, {battle_of_greece});
    link(scene, {landing_force.id}, {war_of(greece)});
    link(scene, sound_of("explosion.ogg"), {{missiles.id}, true});
    link(scene, capture_of(benghazi), {battle_of_greece, true});

    // Algeria wants its part too, and is pushed back. This attack is one thing: move, change or delete all of it at once.
    const int first_of_attack = scene.next_id;
    Campaign attack{.id = 0, .name = "Algeria against Fezzan", .start = 350, .settings = {.attackers = {algeria}, .defenders = {libya}, .regions = {fezzan}, .bases = {}, .length = 125, .ending = AttackEnding::pushed_back}, .things = {}};
    scene.map.relations.push_back({.frame = 350, .a = algeria, .b = libya, .relation = Relation::war});
    scene.map.attacks.push_back({.start = 350, .end = 475, .from = sahara, .region = fezzan, .attacker = algeria});
    scene.map.captures.push_back({.frame = 385, .length = 88, .region = fezzan, .owner = algeria, .pushed_back = true});
    const int raiders = add_group(scene, "Tank", "Algeria's tanks", algeria, 6, place(9.6, 26.2), place(13.4, 26.4), 352, 415).id;
    const int guards = add_group(scene, "Tank", "Defenders of Fezzan", libya, 5, place(16.2, 26.6), place(15.4, 26.6), 352, 400).id;
    fight(*scene.find_group(raiders), *scene.find_group(guards), 395, 465);
    fight(*scene.find_group(guards), *scene.find_group(raiders), 395, 465);
    scene.find_group(raiders)->camp = Formation::wedge;
    scene.find_group(raiders)->losses = 5;
    scene.find_group(guards)->camp = Formation::line;
    give_ids(scene);
    for (int id = first_of_attack; id < scene.next_id; ++id) attack.things.push_back(id);
    attack.id = scene.next_id++;
    scene.campaigns.push_back(attack);
    for (const int id : attack.things) link(scene, {id}, {{attack.id}});

    // Names for the big moments. Only the editor shows them, above the timeline. They go along too.
    const auto add_marker = [&](const std::string& name, const Value& color, const Moment& moment) {
        const int id = scene.next_id++;
        scene.markers.push_back({.frame = *frame_of(scene, moment), .name = name, .color = color, .id = id});
        link(scene, {id}, moment);
    };
    add_marker("Egypt attacks", {0.93f, 0.36f, 0.33f, 1}, {war_of(egypt)});
    add_marker("Greece attacks", {0.36f, 0.68f, 0.95f, 1}, {war_of(greece)});
    add_marker("Tanks on the beach", {0.95f, 0.72f, 0.25f, 1}, {{landing_force.id}, true});
    connect_bases(scene, body_of, {});
    return scene;
}
