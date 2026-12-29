#include "animation/project.hpp"

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "animation/links.hpp"

namespace animation {
namespace {

using json = nlohmann::ordered_json;  // keeps the version first and the file readable

constexpr int current_version = 12;  // raise it when the format changes, and keep reading the old ones

// Kinds are saved by name, so their order in the code can change.
template <class Enum, class Names>
Enum find_name(const std::string& name, const Names& names) {
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (name == names[i]) return static_cast<Enum>(i);
    }
    throw std::runtime_error("the project uses something this version does not know: " + name);
}

template <class Infos>
std::vector<std::string> names_of(const Infos& infos) {
    std::vector<std::string> names;
    for (const auto& one : infos) names.emplace_back(one.name);
    return names;
}

template <class Enum, class Names>
const char* name_of(Enum value, const Names& names) {
    return names[static_cast<std::size_t>(value)];
}

json write(const Ease& ease) {
    json out{{"kind", name_of(ease.kind, ease_names)}};
    if (ease.kind == EaseKind::custom) out["handles"] = ease.handles;
    return out;
}

Ease read_ease(const json& in) {
    Ease ease{.kind = find_name<EaseKind>(in.at("kind"), ease_names)};
    if (in.contains("handles")) in["handles"].get_to(ease.handles);
    return ease;
}

json write(const Track& track) {
    json keys = json::array();
    for (const Key& key : track.keys) {
        keys.push_back({{"frame", key.frame}, {"value", key.value}, {"ease", write(key.ease)}, {"arc", key.arc}});
    }
    return {{"base", track.base}, {"after_last", name_of(track.after_last, after_last_names)}, {"keys", keys}};
}

Track read_track(const json& in) {
    Track track;
    in.at("base").get_to(track.base);
    track.after_last = find_name<AfterLast>(in.at("after_last"), after_last_names);
    for (const json& key : in.at("keys")) {
        track.keys.push_back(Key{.frame = key.at("frame").get<std::int32_t>(),
                                 .value = key.at("value").get<Value>(),
                                 .ease = read_ease(key.at("ease")),
                                 .arc = key.value("arc", 0.0f)});
    }
    track.sort();
    return track;
}

json write(const Path& path) {
    json out{{"points", path.points},
             {"rounded", path.rounded},
             {"closed", path.closed},
             {"depart", path.depart},
             {"arrive", path.arrive},
             {"after", name_of(path.after, after_last_names)},
             {"line", name_of(path.line, path_line_names)},
             {"speed", json::array()}};
    if (path.from_base != 0) out["from_base"] = path.from_base;
    if (path.to_base != 0) out["to_base"] = path.to_base;
    for (const SpeedPoint& point : path.speed.points) out["speed"].push_back({{"time", point.time}, {"speed", point.speed}});
    return out;
}

Path read_path(const json& in) {
    Path path;
    in.at("points").get_to(path.points);
    in.at("rounded").get_to(path.rounded);
    in.at("closed").get_to(path.closed);
    in.at("depart").get_to(path.depart);
    in.at("arrive").get_to(path.arrive);
    path.after = find_name<AfterLast>(in.at("after"), after_last_names);
    path.line = find_name<PathLine>(in.at("line"), path_line_names);
    path.from_base = in.value("from_base", 0);  // new in version 11
    path.to_base = in.value("to_base", 0);
    path.speed.points.clear();
    for (const json& point : in.at("speed")) path.speed.points.push_back({point.at("time").get<float>(), point.at("speed").get<float>()});
    path.speed.sort();
    return path;
}

json write(const PlayerCard& player) {
    return {{"id", player.id},
            {"name", player.name},
            {"picture", player.picture},
            {"country", player.country},
            {"is_unit", player.is_unit},
            {"members", player.members},
            {"level", player.level},
            {"weekly_damage", player.weekly_damage},
            {"total_damage", player.total_damage},
            {"show_name", player.show_name},
            {"show_flag", player.show_flag},
            {"show_level", player.show_level},
            {"show_damage", player.show_damage}};
}

PlayerCard read_player(const json& in) {
    PlayerCard player;
    in.at("id").get_to(player.id);
    in.at("name").get_to(player.name);
    in.at("picture").get_to(player.picture);
    in.at("country").get_to(player.country);
    player.is_unit = in.value("is_unit", false);  // new in version 5
    player.members = in.value("members", 0);
    in.at("level").get_to(player.level);
    in.at("weekly_damage").get_to(player.weekly_damage);
    in.at("total_damage").get_to(player.total_damage);
    in.at("show_name").get_to(player.show_name);
    in.at("show_flag").get_to(player.show_flag);
    in.at("show_level").get_to(player.show_level);
    in.at("show_damage").get_to(player.show_damage);
    return player;
}

json write(const Rider& rider) { return {{"name", rider.name}, {"picture", rider.picture}}; }
Rider read_rider(const json& in) { return {in.at("name").get<std::string>(), in.at("picture").get<std::string>()}; }

json write(const MilitaryUnit& army) {
    json out{{"headquarters", army.headquarters}, {"dormitories", army.dormitories}, {"type", army.type}, {"announcement", army.announcement}, {"show_announcement", army.show_announcement}, {"people", json::array()}};
    for (const UnitMember& one : army.people) out["people"].push_back({{"name", one.name}, {"level", one.level}, {"damage", one.damage}, {"commander", one.commander}, {"picture", one.picture}});
    return out;
}

MilitaryUnit read_army(const json& in) {
    MilitaryUnit army;
    in.at("headquarters").get_to(army.headquarters);
    in.at("dormitories").get_to(army.dormitories);
    in.at("type").get_to(army.type);
    in.at("announcement").get_to(army.announcement);
    in.at("show_announcement").get_to(army.show_announcement);
    for (const json& one : in.at("people")) army.people.push_back({one.at("name").get<std::string>(), one.at("level").get<int>(), one.at("damage").get<double>(), one.at("commander").get<bool>(), one.value("picture", "")});
    return army;
}

json write(const std::vector<FlowPoint>& flow) {
    json out = json::array();
    for (const FlowPoint& point : flow) out.push_back({point.time, point.part});
    return out;
}

// A file can be changed by hand: the graph has to go from left to right, and never down.
std::vector<FlowPoint> read_flow(const json& in) {
    std::vector<FlowPoint> flow;
    for (const json& point : in) flow.push_back({std::clamp(point.at(0).get<double>(), 0.0, 1.0), std::clamp(point.at(1).get<double>(), 0.0, 1.0)});
    if (flow.size() < 2) return {};
    std::ranges::stable_sort(flow, {}, &FlowPoint::time);
    for (std::size_t i = 1; i < flow.size(); ++i) flow[i].part = std::max(flow[i].part, flow[i - 1].part);
    flow.front().time = 0;
    flow.back() = {1, 1};
    return flow;
}

json write(const BattleCard& card) {
    json out{{"title", card.title},
             {"defender", card.defender},
             {"attacker", card.attacker},
             {"resource", card.resource},
             {"defender_bounty", card.defender_bounty},
             {"attacker_bounty", card.attacker_bounty},
             {"start", card.start},
             {"end", card.end},
             {"small", card.small},
             {"show_clock", card.show_clock},
             {"show_fighters", card.show_fighters},
             {"show_graph", card.show_graph},
             {"defender_flow", write(card.defender_flow)},
             {"attacker_flow", write(card.attacker_flow)},
             {"rounds", json::array()},
             {"fighters", json::array()}};
    for (const BattleRound& round : card.rounds) {
        out["rounds"].push_back({{"defender_damage", round.defender_damage},
                                 {"attacker_damage", round.attacker_damage},
                                 {"defender_points", round.defender_points},
                                 {"attacker_points", round.attacker_points}});
    }
    for (const Fighter& fighter : card.fighters) {
        out["fighters"].push_back({{"name", fighter.name}, {"damage", fighter.damage}, {"attacks", fighter.attacks}});
    }
    return out;
}

BattleCard read_battle(const json& in) {
    BattleCard card;
    in.at("title").get_to(card.title);
    in.at("defender").get_to(card.defender);
    in.at("attacker").get_to(card.attacker);
    in.at("resource").get_to(card.resource);
    in.at("defender_bounty").get_to(card.defender_bounty);
    in.at("attacker_bounty").get_to(card.attacker_bounty);
    in.at("start").get_to(card.start);
    in.at("end").get_to(card.end);
    in.at("small").get_to(card.small);
    in.at("show_clock").get_to(card.show_clock);
    in.at("show_fighters").get_to(card.show_fighters);
    in.at("show_graph").get_to(card.show_graph);
    card.defender_flow = read_flow(in.value("defender_flow", json::array()));  // new in version 10
    card.attacker_flow = read_flow(in.value("attacker_flow", json::array()));
    for (const json& round : in.at("rounds")) {
        card.rounds.push_back({round.at("defender_damage").get<double>(), round.at("attacker_damage").get<double>(),
                               round.at("defender_points").get<int>(), round.at("attacker_points").get<int>()});
    }
    for (const json& fighter : in.at("fighters")) {
        card.fighters.push_back({fighter.at("name").get<std::string>(), fighter.at("damage").get<double>(), fighter.at("attacks").get<bool>()});
    }
    return card;
}

json write(const Object& object) {
    json out{{"id", object.id},
             {"parent", object.parent},
             {"on_map", object.on_map},
             {"name", object.name},
             {"start", object.start},
             {"end", object.end},
             {"shape", name_of(object.shape, shape_names)},
             {"unit", object.unit},
             {"text", object.text},
             {"width", object.width},
             {"height", object.height},
             {"corner", object.corner},
             {"outline", object.outline},
             {"outline_color", object.outline_color},
             {"face_travel", object.face_travel},
             {"trail", object.trail},
             {"made_at_zoom", object.made_at_zoom},
             {"motions", json::array()},
             {"effects", json::array()}};
    out["anchor"] = object.anchor;
    out["follows"] = object.follows;
    out["follow_delay"] = object.follow_delay;
    out["follow_side"] = object.follow_side;
    if (object.hidden) out["hidden"] = true;
    if (object.locked) out["locked"] = true;
    if (object.allow_anywhere) out["allow_anywhere"] = true;
    if (object.shape == Shape::image) out["image"] = object.image;
    if (object.shape == Shape::player || object.shape == Shape::base) out["player"] = write(object.player);
    if (object.shape == Shape::base) out["army"] = write(object.army);
    if (!object.rider.name.empty()) out["rider"] = write(object.rider);
    if (!object.rider_name) out["rider_name"] = false;
    if (object.shape == Shape::battle) out["battle"] = write(object.battle);
    if (object.shape == Shape::camera) out["view"] = write(object.view);
    if (object.shape == Shape::path) out["path"] = write(object.path);
    for (std::size_t i = 0; i < property_count; ++i) out["tracks"][property_infos[i].name] = write(object.tracks[i]);
    for (const Motion& motion : object.motions) {
        out["motions"].push_back({{"kind", name_of(motion.kind, motion_names)},
                                  {"property", info(motion.property).name},
                                  {"amount", motion.amount},
                                  {"speed", motion.speed},
                                  {"offset", motion.offset}});
    }
    for (const Effect& effect : object.effects) {
        out["effects"].push_back({{"kind", info(effect.kind).name},
                                  {"start", effect.start},
                                  {"end", effect.end},
                                  {"ease", write(effect.ease)},
                                  {"amount", effect.amount},
                                  {"direction", effect.direction}});
    }
    return out;
}

Object read_object(const json& in) {
    Object object;
    in.at("id").get_to(object.id);
    in.at("parent").get_to(object.parent);
    object.on_map = in.value("on_map", false);  // new in version 2
    in.at("name").get_to(object.name);
    in.at("start").get_to(object.start);
    in.at("end").get_to(object.end);
    object.shape = find_name<Shape>(in.at("shape"), shape_names);
    in.at("unit").get_to(object.unit);
    in.at("text").get_to(object.text);
    in.at("width").get_to(object.width);
    in.at("height").get_to(object.height);
    in.at("corner").get_to(object.corner);
    in.at("outline").get_to(object.outline);
    in.at("outline_color").get_to(object.outline_color);
    in.at("face_travel").get_to(object.face_travel);
    object.trail = in.value("trail", false);  // new in version 3
    object.made_at_zoom = in.value("made_at_zoom", 0.0f);
    object.anchor = in.value("anchor", Value{});  // new in version 4
    object.follows = in.value("follows", 0);
    object.follow_delay = in.value("follow_delay", 0);
    object.follow_side = in.value("follow_side", 0.0f);
    object.image = in.value("image", "");
    object.hidden = in.value("hidden", false);  // new in version 6
    object.locked = in.value("locked", false);
    object.allow_anywhere = in.value("allow_anywhere", false);  // new in version 7
    if (in.contains("player")) object.player = read_player(in["player"]);
    if (in.contains("army")) object.army = read_army(in["army"]);  // new in version 11
    if (in.contains("rider")) object.rider = read_rider(in["rider"]);  // new in version 12
    object.rider_name = in.value("rider_name", true);
    if (in.contains("battle")) object.battle = read_battle(in["battle"]);
    if (in.contains("view")) object.view = read_track(in["view"]);
    if (in.contains("path")) object.path = read_path(in["path"]);
    // A property that an older version did not have yet keeps its usual value.
    for (std::size_t i = 0; i < property_count; ++i) {
        const json& tracks = in.at("tracks");
        if (tracks.contains(property_infos[i].name)) object.tracks[i] = read_track(tracks[property_infos[i].name]);
    }
    for (const json& motion : in.at("motions")) {
        object.motions.push_back(Motion{find_name<MotionKind>(motion.at("kind"), motion_names),
                                  find_name<Property>(motion.at("property"), names_of(property_infos)),
                                  motion.at("amount").get<Value>(), motion.at("speed").get<float>(),
                                  motion.at("offset").get<float>()});
    }
    for (const json& effect : in.at("effects")) {
        object.effects.push_back(Effect{find_name<EffectKind>(effect.at("kind"), names_of(effect_infos)), effect.at("start").get<std::int32_t>(),
                                  effect.at("end").get<std::int32_t>(), read_ease(effect.at("ease")),
                                  effect.at("amount").get<float>(), effect.at("direction").get<float>()});
    }
    return object;
}

json write(const Group& group) {
    json out{{"id", group.id},
             {"name", group.name},
             {"unit", group.unit},
             {"count", group.count},
             {"country", group.country},
             {"color", group.color},
             {"length", group.length},
             {"made_at_zoom", group.made_at_zoom},
             {"start", group.start},
             {"end", group.end},
             {"depart", group.depart},
             {"arrive", group.arrive},
             {"from", group.from},
             {"to", group.to},
             {"via", group.via},
             {"follows", group.follows},
             {"find_way", group.find_way},
             {"march", name_of(group.march, formation_names)},
             {"camp", name_of(group.camp, formation_names)},
             {"spacing", group.spacing},
             {"face_ahead", group.face_ahead},
             {"facing", group.facing},
             {"after", name_of(group.after, after_arrival_names)},
             {"trails", group.trails},
             {"flags", group.flags},
             {"route", group.route},
             {"target", group.target},
             {"fight_start", group.fight_start},
             {"fight_end", group.fight_end},
             {"losses", group.losses},
             {"numbers", group.numbers},
             {"hit", group.hit},
             {"from_places", json::array()},
             {"to_places", json::array()}};
    if (group.hidden) out["hidden"] = true;
    if (group.locked) out["locked"] = true;
    if (group.allow_anywhere) out["allow_anywhere"] = true;
    if (group.bridge > 0) out["bridge"] = group.bridge;
    if (group.by_ship) out["by_ship"] = true;
    if (group.from_base != 0) out["from_base"] = group.from_base;
    if (group.to_base != 0) out["to_base"] = group.to_base;
    if (group.waves > 1) out["waves"] = group.waves;
    out["wave_gap"] = group.wave_gap;
    for (const Rider& rider : group.riders) out["riders"].push_back(write(rider));
    if (!group.rider_names) out["rider_names"] = false;
    for (const auto& [member, place] : group.from_places) out["from_places"].push_back({{"unit", member}, {"place", place}});
    for (const auto& [member, place] : group.to_places) out["to_places"].push_back({{"unit", member}, {"place", place}});
    return out;
}

Group read_group(const json& in) {
    Group group;
    in.at("id").get_to(group.id);
    in.at("name").get_to(group.name);
    in.at("unit").get_to(group.unit);
    group.count = std::clamp(in.at("count").get<int>(), 1, 200);
    in.at("country").get_to(group.country);
    in.at("color").get_to(group.color);
    in.at("length").get_to(group.length);
    in.at("made_at_zoom").get_to(group.made_at_zoom);
    in.at("start").get_to(group.start);
    in.at("end").get_to(group.end);
    in.at("depart").get_to(group.depart);
    in.at("arrive").get_to(group.arrive);
    in.at("from").get_to(group.from);
    in.at("to").get_to(group.to);
    in.at("via").get_to(group.via);
    group.follows = in.value("follows", 0);  // new in version 4
    in.at("find_way").get_to(group.find_way);
    group.march = find_name<Formation>(in.at("march"), formation_names);
    group.camp = find_name<Formation>(in.at("camp"), formation_names);
    in.at("spacing").get_to(group.spacing);
    in.at("face_ahead").get_to(group.face_ahead);
    in.at("facing").get_to(group.facing);
    group.after = find_name<AfterArrival>(in.at("after"), after_arrival_names);
    in.at("trails").get_to(group.trails);
    in.at("flags").get_to(group.flags);
    in.at("route").get_to(group.route);
    in.at("target").get_to(group.target);
    in.at("fight_start").get_to(group.fight_start);
    in.at("fight_end").get_to(group.fight_end);
    in.at("losses").get_to(group.losses);
    group.numbers = in.value("numbers", false);  // new in version 5
    group.hit = in.value("hit", group.hit);
    group.hidden = in.value("hidden", false);  // new in version 6
    group.locked = in.value("locked", false);
    group.allow_anywhere = in.value("allow_anywhere", !group.find_way);  // new in version 7
    group.bridge = in.value("bridge", 0.0f);
    group.by_ship = in.value("by_ship", false);
    group.from_base = in.value("from_base", 0);  // new in version 11
    group.to_base = in.value("to_base", 0);
    group.waves = std::clamp(in.value("waves", 1), 1, 100);
    group.wave_gap = std::max(0, in.value("wave_gap", 90));
    for (const json& rider : in.value("riders", json::array())) group.riders.push_back(read_rider(rider));  // new in version 12
    group.rider_names = in.value("rider_names", true);
    for (const json& one : in.at("from_places")) group.from_places[one.at("unit").get<int>()] = one.at("place").get<Value>();
    for (const json& one : in.at("to_places")) group.to_places[one.at("unit").get<int>()] = one.at("place").get<Value>();
    return group;
}

json write(const MapLayer& map) {
    json out{{"world", map.world},
             {"shown", map.shown},
             {"country_names", map.country_names},
             {"region_names", map.region_names},
             {"capitals", map.capitals},
             {"battles", map.battles},
             {"battle_cards", map.battle_cards},
             {"own_cards", map.own_cards},
             {"details", map.details},
             {"cut_off_land", map.cut_off_land},
             {"sea_lines", map.sea_lines},
             {"clouds", map.clouds},
             {"things", map.things},
             {"start_owners", map.start_owners},
             {"captures", json::array()},
             {"relations", json::array()},
             {"attacks", json::array()},
             {"looks", json::object()}};
    out["night"] = {{"on", map.night.on}, {"hour", map.night.hour}, {"speed", map.night.speed}, {"lights", map.night.lights}};
    const Calendar& calendar = map.calendar;
    out["calendar"] = {{"shown", calendar.shown}, {"with_hour", calendar.with_hour}, {"from", calendar.from}, {"to", calendar.to}, {"start", calendar.start}, {"end", calendar.end}};
    for (const RelationChange& change : map.relations) {
        out["relations"].push_back({{"frame", change.frame},
                                    {"a", change.a},
                                    {"b", change.b},
                                    {"relation", name_of(change.relation, relation_names)},
                                    {"announce", change.announce},
                                    {"id", change.id}});
    }
    for (const Attack& attack : map.attacks) {
        out["attacks"].push_back({{"start", attack.start},
                                  {"end", attack.end},
                                  {"from", attack.from},
                                  {"region", attack.region},
                                  {"attacker", attack.attacker},
                                  {"id", attack.id}});
    }
    for (const auto& [country, look] : map.looks) {
        out["looks"][country] = {{"name", look.name}, {"own_color", look.own_color}, {"color", look.color}, {"glow", look.glow}};
    }
    for (const Capture& capture : map.captures) {
        out["captures"].push_back({{"frame", capture.frame},
                                   {"length", capture.length},
                                   {"region", capture.region},
                                   {"owner", capture.owner},
                                   {"id", capture.id},
                                   {"pushed_back", capture.pushed_back}});
    }
    return out;
}

MapLayer read_map(const json& in) {
    MapLayer map;
    in.at("world").get_to(map.world);
    in.at("shown").get_to(map.shown);
    in.at("country_names").get_to(map.country_names);
    in.at("region_names").get_to(map.region_names);
    map.capitals = in.value("capitals", true);
    map.battles = in.value("battles", true);
    map.battle_cards = in.value("battle_cards", false);  // new in version 7: older films stay as they were
    map.own_cards = in.value("own_cards", std::set<std::string>{});  // new in version 9
    map.details = in.value("details", true);
    map.cut_off_land = in.value("cut_off_land", true);
    map.sea_lines = in.value("sea_lines", true);
    map.clouds = in.value("clouds", true);
    map.things = std::clamp(in.value("things", 1.0f), 0.01f, 100.0f);
    in.at("start_owners").get_to(map.start_owners);
    for (const json& capture : in.at("captures")) {
        map.captures.push_back(Capture{.frame = capture.at("frame").get<std::int32_t>(),
                                       .length = capture.at("length").get<std::int32_t>(),
                                       .region = capture.at("region").get<std::string>(),
                                       .owner = capture.at("owner").get<std::string>(),
                                       .id = capture.value("id", 0),
                                       .pushed_back = capture.value("pushed_back", false)});  // new in version 9
    }
    // new in version 3
    for (const json& change : in.value("relations", json::array())) {
        map.relations.push_back({.frame = change.at("frame").get<std::int32_t>(),
                                 .a = change.at("a").get<std::string>(),
                                 .b = change.at("b").get<std::string>(),
                                 .relation = find_name<Relation>(change.at("relation"), relation_names),
                                 .announce = change.at("announce").get<bool>(),
                                 .id = change.value("id", 0)});
    }
    for (const json& attack : in.value("attacks", json::array())) {
        map.attacks.push_back({.start = attack.at("start").get<std::int32_t>(),
                               .end = attack.at("end").get<std::int32_t>(),
                               .from = attack.at("from").get<std::string>(),
                               .region = attack.at("region").get<std::string>(),
                               .attacker = attack.at("attacker").get<std::string>(),
                               .id = attack.value("id", 0)});
    }
    if (in.contains("night")) {  // new in version 5
        const json& night = in["night"];
        map.night = {night.at("on").get<bool>(), night.at("hour").get<float>(), night.at("speed").get<float>(), night.at("lights").get<bool>()};
        const json& calendar = in.at("calendar");
        map.calendar = {calendar.at("shown").get<bool>(), calendar.at("with_hour").get<bool>(), calendar.at("from").get<double>(),
                        calendar.at("to").get<double>(), calendar.at("start").get<std::int32_t>(), calendar.at("end").get<std::int32_t>()};
    }
    const json looks = in.value("looks", json::object());
    for (const auto& [country, look] : looks.items()) {
        map.looks[country] = {look.at("name").get<std::string>(), look.at("own_color").get<bool>(), look.at("color").get<Value>(), look.at("glow").get<bool>()};
    }
    return map;
}

}  // namespace

void save_project(const Scene& scene, const std::filesystem::path& file) {
    json out;
    out["version"] = current_version;
    out["film"] = {{"width", scene.width},
                   {"height", scene.height},
                   {"frames_per_second", scene.frames_per_second},
                   {"length", scene.length},
                   {"background", scene.background},
                   {"shake", scene.shake}};
    out["map"] = write(scene.map);
    out["cameras"] = json::array();
    for (const CameraCut& cut : scene.cuts) {
        out["cameras"].push_back({{"frame", cut.frame}, {"camera", cut.camera}, {"fly", cut.fly}, {"ease", write(cut.ease)}, {"id", cut.id}});
    }
    out["sounds"] = json::array();
    for (const Sound& sound : scene.sounds) {
        out["sounds"].push_back({{"file", sound.file},
                                 {"kind", name_of(sound.kind, sound_kind_names)},
                                 {"start", sound.start},
                                 {"end", sound.end},
                                 {"volume", sound.volume},
                                 {"skip", sound.skip},
                                 {"fade_in", sound.fade_in},
                                 {"fade_out", sound.fade_out},
                                 {"id", sound.id}});
    }
    out["markers"] = json::array();
    for (const Marker& marker : scene.markers) out["markers"].push_back({{"frame", marker.frame}, {"name", marker.name}, {"color", marker.color}, {"id", marker.id}});
    out["campaigns"] = json::array();
    for (const Campaign& campaign : scene.campaigns) {
        const AttackSettings& how = campaign.settings;
        out["campaigns"].push_back({{"id", campaign.id},
                                    {"name", campaign.name},
                                    {"start", campaign.start},
                                    {"things", campaign.things},
                                    {"attackers", how.attackers},
                                    {"defenders", how.defenders},
                                    {"regions", how.regions},
                                    {"bases", how.bases},
                                    {"length", how.length},
                                    {"part", how.part},
                                    {"order", attack_order_names[static_cast<std::size_t>(how.order)]},
                                    {"ending", attack_ending_names[static_cast<std::size_t>(how.ending)]},
                                    {"seed", how.seed},
                                    {"tanks", how.tanks},
                                    {"ships", how.ships},
                                    {"jets", how.jets},
                                    {"cards", how.cards}});
    }
    out["links"] = json::array();
    for (const Link& link : scene.links) {
        out["links"].push_back({{"id", link.id},
                                {"part", name_of(link.part, part_names)},
                                {"to", link.to},
                                {"to_part", name_of(link.to_part, part_names)},
                                {"to_end", link.to_end},
                                {"offset", link.offset}});
    }
    out["groups"] = json::array();
    for (const Group& group : scene.groups) out["groups"].push_back(write(group));
    out["objects"] = json::array();
    for (const Object& object : scene.objects) out["objects"].push_back(write(object));

    // Write a second file first: if something goes wrong halfway, the old project is still there.
    std::filesystem::path unfinished = file;
    unfinished += ".tmp";
    {
        std::ofstream stream(unfinished);
        stream << out.dump(2) << '\n';
        stream.close();
        if (!stream) throw std::runtime_error("cannot write " + unfinished.string());
    }
    std::filesystem::rename(unfinished, file);
}

Scene load_project(const std::filesystem::path& file, bool* before_rules) {
    std::ifstream stream(file);
    if (!stream) throw std::runtime_error("cannot open " + file.string());
    const json in = json::parse(stream);
    if (in.at("version").get<int>() > current_version) {
        throw std::runtime_error("this project was made with a newer version of the editor");
    }
    if (before_rules) *before_rules = in.at("version").get<int>() < 7;

    Scene scene;
    const json& film = in.at("film");
    scene.width = std::clamp(film.at("width").get<int>(), 16, 8192) / 2 * 2;  // video needs even sizes
    scene.height = std::clamp(film.at("height").get<int>(), 16, 8192) / 2 * 2;
    scene.frames_per_second = std::clamp(film.at("frames_per_second").get<double>(), 1.0, 240.0);
    scene.length = std::clamp(film.at("length").get<int>(), 10, 100000);
    film.at("background").get_to(scene.background);
    scene.shake = film.value("shake", 0.0f);  // new in version 5. Older films stay as they were
    for (const json& sound : in.value("sounds", json::array())) {
        scene.sounds.push_back({.file = sound.at("file").get<std::string>(),
                                .kind = find_name<SoundKind>(sound.at("kind"), sound_kind_names),
                                .start = sound.at("start").get<std::int32_t>(),
                                .end = sound.at("end").get<std::int32_t>(),
                                .volume = sound.at("volume").get<float>(),
                                .skip = sound.at("skip").get<float>(),
                                .fade_in = sound.at("fade_in").get<float>(),
                                .fade_out = sound.at("fade_out").get<float>(),
                                .id = sound.value("id", 0)});
    }

    if (in.contains("map")) scene.map = read_map(in["map"]);  // new in version 2

    std::set<int> ids;
    for (const json& group : in.value("groups", json::array())) {  // new in version 3
        scene.groups.push_back(read_group(group));
        const int id = scene.groups.back().id;
        if (id <= 0 || !ids.insert(id).second) throw std::runtime_error("two groups have the same id");
        scene.next_id = std::max(scene.next_id, id + 1);
    }
    for (const json& object : in.at("objects")) {
        scene.objects.push_back(read_object(object));
        const int id = scene.objects.back().id;
        if (id <= 0 || !ids.insert(id).second) throw std::runtime_error("two objects have the same id");
        scene.next_id = std::max(scene.next_id, id + 1);
    }
    // Connect the parents one by one: a circle in the file would otherwise never end.
    std::vector<int> parents, paths;
    for (Object& object : scene.objects) {
        parents.push_back(std::exchange(object.parent, 0));
        paths.push_back(std::exchange(object.follows, 0));
    }
    for (std::size_t i = 0; i < parents.size(); ++i) {
        if (scene.find(parents[i]) && scene.can_parent(scene.objects[i].id, parents[i])) scene.objects[i].parent = parents[i];
    }
    for (std::size_t i = 0; i < paths.size(); ++i) {
        if (scene.can_follow(scene.objects[i].id, paths[i])) scene.objects[i].follows = paths[i];
    }
    for (const json& cut : in.value("cameras", json::array())) {  // new in version 4
        const CameraCut read{cut.at("frame").get<std::int32_t>(), cut.at("camera").get<int>(), cut.at("fly").get<std::int32_t>(), read_ease(cut.at("ease")), cut.value("id", 0)};
        if (const Object* camera = scene.find(read.camera); camera && camera->shape == Shape::camera) scene.cuts.push_back(read);
    }
    // Before that, the map had the only camera.
    if (in.contains("map") && in["map"].contains("camera")) {
        scene.add(Shape::camera, "Camera").view = read_track(in["map"]["camera"]);
    }
    // Before version 4, everything on the screen was measured in pixels.
    if (in.at("version").get<int>() < 4) {
        std::vector<Object*> on_screen;
        for (Object& object : scene.objects) {
            if (!scene.on_board(object)) on_screen.push_back(&object);
        }
        for (Object* object : on_screen) scale_object(*object, 1.0f / scene.ui_scale());
    }
    // New in version 8: markers, links, and an id for everything that has a time.
    for (const json& marker : in.value("markers", json::array())) {
        scene.markers.push_back({marker.at("frame").get<std::int32_t>(), marker.at("name").get<std::string>(), marker.at("color").get<Value>(), marker.at("id").get<int>()});
    }
    for (const json& one : in.value("campaigns", json::array())) {  // new in version 9
        using Names = std::vector<std::string>;
        scene.campaigns.push_back({.id = one.at("id").get<int>(), .name = one.at("name").get<std::string>(), .start = one.at("start").get<std::int32_t>(),
                                   .settings = {.attackers = one.at("attackers").get<Names>(), .defenders = one.at("defenders").get<Names>(),
                                                .regions = one.at("regions").get<Names>(), .bases = one.at("bases").get<Names>(),
                                                .length = one.at("length").get<std::int32_t>(), .part = one.at("part").get<float>(),
                                                .order = find_name<AttackOrder>(one.at("order"), attack_order_names),
                                                .ending = find_name<AttackEnding>(one.at("ending"), attack_ending_names), .seed = one.at("seed").get<int>(),
                                                .tanks = one.at("tanks").get<bool>(), .ships = one.at("ships").get<bool>(),
                                                .jets = one.at("jets").get<bool>(), .cards = one.at("cards").get<bool>()},
                                   .things = one.at("things").get<std::vector<int>>()});
    }
    for (const json& link : in.value("links", json::array())) {
        scene.links.push_back({link.at("id").get<int>(), find_name<Part>(link.at("part"), part_names), link.at("to").get<int>(),
                               find_name<Part>(link.at("to_part"), part_names), link.at("to_end").get<bool>(), link.at("offset").get<std::int32_t>()});
    }
    const auto check_ids = [&](auto& things) {
        for (auto& thing : things) {
            if (thing.id <= 0 || !ids.insert(thing.id).second) thing.id = 0;  // it gets a new one
            scene.next_id = std::max(scene.next_id, thing.id + 1);
        }
    };
    check_ids(scene.map.captures);
    check_ids(scene.map.relations);
    check_ids(scene.map.attacks);
    check_ids(scene.sounds);
    check_ids(scene.cuts);
    check_ids(scene.markers);
    check_ids(scene.campaigns);
    settle_links(scene, scene);
    return scene;
}

}  // namespace animation
