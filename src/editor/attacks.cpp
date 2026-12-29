// Whole attacks: the window that plans one, what is put on the map for it, and its Inspector.
// Who takes what is decided in animation/attack_plan.cpp.
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <string>

#include "animation/links.hpp"
#include "animation/random.hpp"
#include "editor/editor.hpp"
#include "editor/ui.hpp"
#include "map.hpp"

using animation::AttackEnding;
using animation::AttackSettings;
using animation::BattleCard;
using animation::Campaign;
using animation::Capture;
using animation::Group;
using animation::Land;
using animation::Object;
using animation::PlannedCapture;
using animation::Property;
using animation::Relation;
using animation::Scene;
using animation::Value;

namespace {

// ---------------------------------------------------------------- change what an attack looks like here

constexpr std::size_t most_fronts = 6;  // with tanks. More of them would only be a mess
constexpr std::size_t most_cards = 3, most_jets = 3;
constexpr int tanks_in_a_front = 6, defenders_in_a_front = 4;
constexpr int most_notices = 5;  // "Egypt declared war on Libya", below each other
constexpr int regions_on_the_way = 4;  // so far the tanks drive on

// ---------------------------------------------------------------- the world for the planner

std::vector<Land> land_at(const warera::World& world, const animation::MapLayer& map, double frame) {
    std::vector<Land> land;
    for (const warera::Region& region : world.regions) {
        Land one{.id = region.id, .owner = map.owner_at(region.id, region.owner, frame), .x = region.label.x(), .y = region.label.y(),
                 .size = region.bounds.width() * region.bounds.height(), .sides = {}};
        one.capital = region.is_capital && one.owner == region.owner;
        for (const int next : region.neighbors) one.sides.push_back({next, std::ranges::contains(region.land_neighbors, next) ? 0.01f : 0.0f});
        land.push_back(std::move(one));
    }
    for (const warera::Border& border : world.levels.back().borders) {  // the rough map is good enough to measure
        if (border.b < 0) continue;
        float length = 0;
        for (std::size_t i = 1; i < border.points.size(); ++i) length += (border.points[i] - border.points[i - 1]).length();
        for (const auto& [a, b] : {std::pair{border.a, border.b}, std::pair{border.b, border.a}}) {
            for (Land::Side& side : land[static_cast<std::size_t>(a)].sides) if (side.region == b) side.border += length;
        }
    }
    return land;
}

Scene without_old(const Editor& editor, int old) {
    Scene scene = editor.scene;
    scene.remove_campaign(old);
    return scene;
}

std::string name_of(const Editor& editor, const std::string& country) { return country.empty() ? "nobody" : country_film_name(*editor.assets.world, editor.scene.map, country); }

const warera::Region& region_at(const Editor& editor, int index) { return editor.assets.world->regions[static_cast<std::size_t>(index)]; }

std::string title_of(const Editor& editor, const AttackSettings& settings) {
    const std::string who = settings.attackers.size() == 1 ? name_of(editor, settings.attackers.front()) : std::to_string(settings.attackers.size()) + " countries";
    const int region = settings.regions.size() == 1 ? editor.assets.world->region_index(settings.regions.front()) : -1;
    const std::string whom = region >= 0 ? region_at(editor, region).name : settings.defenders.size() == 1 ? name_of(editor, settings.defenders.front()) : std::to_string(settings.defenders.size()) + " countries";
    return who + " against " + whom;
}

// ---------------------------------------------------------------- what is seen of it

Value map_value(SkPoint point) { return {point.x() * animation::map_units, point.y() * animation::map_units}; }

// Made up, but the same every time. The side that has to win wins the last round.
std::vector<animation::BattleRound> made_up_rounds(int seed, bool attacker_wins) {
    std::vector<animation::BattleRound> rounds;
    for (int i = 0; i < 3; ++i) {
        const bool attacker = i == 1 ? !attacker_wins : attacker_wins;
        const double winner = (6 + 9 * animation::random_at(seed, i, 1)) * 1e6, loser = winner * (0.55 + 0.4 * animation::random_at(seed, i, 2));
        const int points = 90 + static_cast<int>(180 * animation::random_at(seed, i, 3));
        rounds.push_back(attacker ? animation::BattleRound{loser, winner, points, animation::points_to_win} : animation::BattleRound{winner, loser, animation::points_to_win, points});
    }
    return rounds;
}

class Maker {
public:
    Maker(Editor& the_editor, const AttackSettings& how, const std::vector<PlannedCapture>& what, std::int32_t from) : editor(the_editor), scene(the_editor.scene), settings(how), plan(what), start(from) {}

    void make() {
        declare_war();
        take_land();
        std::vector<const PlannedCapture*> fronts;
        for (const PlannedCapture& one : plan) if (one.first) fronts.push_back(&one);
        for (std::size_t i = 0; i < std::min(fronts.size(), most_fronts); ++i) {
            const int defenders = settings.tanks ? defend(*fronts[i]) : 0;
            if (fronts[i]->by_sea ? settings.ships : settings.tanks) attack(*fronts[i], defenders);
        }
        if (settings.jets) for (std::size_t i = 0; i < std::min(fronts.size(), most_jets); ++i) fly(*fronts[i]);
        if (settings.cards) for (std::size_t i = 0; i < std::min(fronts.size(), most_cards); ++i) show_card(*fronts[i]);
        update_bases(editor);
        remove_impossible();
    }

private:
    const warera::Region& region(int index) const { return region_at(editor, index); }
    std::int32_t frame_of(const PlannedCapture& one) const { return start + one.frame; }
    std::int32_t end_of(const PlannedCapture& one) const { return start + one.frame + one.length; }
    std::string owner_of(const PlannedCapture& one) const { return scene.map.owner_at(region(one.region).id, region(one.region).owner, start); }

    void declare_war() {
        int told = 0;
        for (const std::string& attacker : settings.attackers) {
            if (!std::ranges::contains(plan, attacker, &PlannedCapture::owner)) continue;  // there was no land for it
            for (const std::string& defender : settings.defenders) {
                if (attacker == defender || defender.empty()) continue;
                const Relation original = original_relation(*editor.assets.world, attacker, defender);
                if (scene.map.relation_at(attacker, defender, original, start) != Relation::war) {
                    scene.map.set_relation(attacker, defender, original, Relation::war, start);
                    if (++told > most_notices) scene.map.relations.back().announce = false;
                }
            }
        }
    }

    void take_land() {
        std::map<int, std::int32_t> full;  // when they can go on from there
        const bool pushed = settings.ending == AttackEnding::pushed_back;
        for (const PlannedCapture& one : plan) {
            scene.map.captures.push_back({.frame = frame_of(one), .length = one.length, .region = region(one.region).id, .owner = one.owner, .pushed_back = pushed});
            if (one.back) continue;
            const auto from = full.find(one.from);
            scene.map.attacks.push_back({.start = one.first ? start : from == full.end() ? std::max(start, frame_of(one) - 45) : std::min(from->second, frame_of(one)),
                                         .end = end_of(one), .from = region(one.from).id, .region = region(one.region).id, .attacker = one.owner});
            full[one.region] = end_of(one);
        }
    }

    // Small regions get small tanks.
    float length_in(int index, float usual) const {
        const SkRect& box = region(index).bounds;
        return std::clamp(std::min(box.width(), box.height()) * animation::map_units * 0.13f, std::min(8.0f, usual), usual);
    }

    Group& group(const std::string& unit, const std::string& name, const std::string& country, int count, int size_of) {
        Group& made = scene.add_group(unit);
        made.name = name;
        made.country = country;
        made.count = count;
        set_usual_size(editor, made);
        made.length = length_in(size_of, made.length);
        made.start = start;
        made.after = usual_after_arrival(unit);
        return made;
    }

    // From the border into the region, 0 to 1.
    SkPoint on_the_way(const PlannedCapture& one, float part) const {
        const SkPoint from = region(one.from).label, to = region(one.region).label;
        return from + (to - from) * part;
    }

    int defend(const PlannedCapture& one) {
        const std::string owner = owner_of(one);
        if (owner.empty()) return 0;
        const bool holds = settings.ending == AttackEnding::pushed_back;
        Group& made = group("Tank", "Defenders of " + region(one.region).name, owner, defenders_in_a_front, one.region);
        made.from = made.to = map_value(on_the_way(one, 1));
        const SkPoint enemy = region(one.from).label - region(one.region).label;
        made.camp = animation::Formation::line;
        made.face_ahead = false;
        made.facing = std::atan2(enemy.y(), enemy.x()) * 180 / std::numbers::pi_v<float>;
        made.depart = start;
        made.arrive = start + 1;
        made.end = holds ? -1 : end_of(one) + second(2);
        made.losses = holds ? 1 : made.count;
        stand_well(editor, made);
        return made.id;
    }

    // If a military unit of the attacker stands in the land where a front begins, everything comes out of it.
    void leave_base(Group& made, const PlannedCapture& one) const {
        if (const Object* base = base_in(editor, region(one.from).id, one.owner)) made.from_base = base->id;
    }

    void attack(const PlannedCapture& one, int defenders) {
        const bool holds = settings.ending == AttackEnding::pushed_back;
        // They drive on, as long as land falls behind it.
        std::vector<const PlannedCapture*> way{&one};
        while (!holds && static_cast<int>(way.size()) < regions_on_the_way) {
            const PlannedCapture* next = nullptr;
            for (const PlannedCapture& other : plan) if (!other.back && !other.by_sea && other.from == way.back()->region && (!next || other.frame > next->frame)) next = &other;
            if (!next) break;
            way.push_back(next);
        }
        Group& made = group("Tank", name_of(editor, one.owner) + " to " + region(way.back()->region).name, one.owner, tanks_in_a_front, one.region);
        made.from = map_value(region(one.from).label);
        leave_base(made, one);
        // Over the sea, most of the way is water: they stop just before the middle of the land.
        const SkRect& box = region(one.region).bounds;
        const float far = (region(one.region).label - region(one.from).label).length();
        const float stop_at = one.by_sea ? 1 - std::min(0.25f, 0.2f * std::min(box.width(), box.height()) / std::max(far, 0.01f)) : holds ? 0.55f : 0.75f;
        made.to = map_value(way.size() > 1 ? region(way.back()->region).label : on_the_way(one, stop_at));
        for (std::size_t i = 0; i + 1 < way.size(); ++i) made.via.push_back(map_value(region(way[i]->region).label));
        made.by_ship = settings.ships;
        made.depart = start + std::min<std::int32_t>(one.frame / 5, 12);
        made.arrive = std::max(made.depart + 1, frame_of(*way.back()) + way.back()->length / 3);
        if (holds) made.losses = made.count - 1;
        stand_well(editor, made);
        if (defenders == 0) return;
        const std::int32_t shoot = start + one.frame * 3 / 5, stop = end_of(one);
        for (const auto& [shooter, target] : {std::pair{made.id, defenders}, std::pair{defenders, made.id}}) {
            Group& who = *scene.find_group(shooter);
            who.target = target;
            who.fight_start = shoot;
            who.fight_end = std::max(shoot + 1, stop);
            who.numbers = true;
        }
    }

    void fly(const PlannedCapture& one) {
        Group& made = group("Jet", "Jets of " + name_of(editor, one.owner), one.owner, 3, one.region);
        made.from = map_value(region(one.from).label);
        leave_base(made, one);
        made.to = map_value(on_the_way(one, 1));
        made.depart = start + one.frame / 4;
        made.arrive = std::max(made.depart + 1, frame_of(one));
        made.after = animation::AfterArrival::circle;
    }

    void show_card(const PlannedCapture& one) {
        const warera::Region& place = region(one.region);
        Object& object = scene.add(animation::Shape::battle, "Battle of " + place.name);
        object.on_map = true;
        BattleCard& card = object.battle;
        card = {.title = place.name, .defender = owner_of(one), .attacker = one.owner, .resource = place.resource,
                .rounds = made_up_rounds(settings.seed * 31 + one.region, settings.ending != AttackEnding::pushed_back),
                .fighters = {}, .start = start + one.frame / 3, .end = std::max(start + one.frame / 3 + 1, frame_of(one) + one.length / 2), .small = true};
        set_usual_size(editor, object);
        const float usual = object.width;
        object.width = std::clamp(std::max(place.bounds.width(), place.bounds.height()) * animation::map_units * 0.55f, usual * 0.15f, usual);
        object.track(Property::position).base = map_value({place.label.x(), place.label.y() - object.width / animation::map_units * 0.55f});
        object.start = start;
        object.end = end_of(one) + second(1);
        object.effects.push_back(animation::make_effect(animation::EffectKind::grow_in, start));
        object.effects.push_back(animation::make_effect(animation::EffectKind::fade_out, object.end - 15));
    }

    // Some places cannot be reached, for example an inland region that is far away. Then only the map shows the attack.
    void remove_impossible() {
        // Ships are slow: they may arrive after the color.
        for (const animation::Problem& problem : find_problems(editor)) {
            Group* late = problem.id >= first_id && problem.kind == animation::ProblemKind::cut_off ? scene.find_group(problem.id) : nullptr;
            if (late) late->arrive = std::max(late->arrive, start + settings.length);
        }
        for (const animation::Problem& problem : find_problems(editor)) if (problem.id >= first_id) scene.remove(problem.id);
    }

    std::int32_t second(double seconds) const { return static_cast<std::int32_t>(std::lround(seconds * scene.frames_per_second)); }

    Editor& editor;
    Scene& scene;
    const AttackSettings& settings;
    const std::vector<PlannedCapture>& plan;
    const std::int32_t start;
    const int first_id = scene.next_id;
};

void clamp_settings(AttackSettings& settings) {
    settings.length = std::clamp(settings.length, 10, 100000);
    settings.part = std::clamp(settings.part, 0.0f, 1.0f);
}

// Names with a cross to take them away, and a list to add one.
void show_countries(Editor& editor, const char* label, const char* add, std::vector<std::string>& countries) {
    ImGui::PushID(label);
    ImGui::SeparatorText(label);
    std::string gone;
    for (const std::string& country : countries) {
        ImGui::PushID(country.c_str());
        if (ImGui::SmallButton("x")) gone = country;
        ImGui::SameLine();
        ui::color_dot(ImGui::ColorConvertFloat4ToU32([&] {
            const SkColor4f color = country_unit_color(*editor.assets.world, editor.scene.map, country);
            return ImVec4(color.fR, color.fG, color.fB, 1);
        }()));
        ImGui::TextUnformatted(name_of(editor, country).c_str());
        ImGui::PopID();
    }
    if (!gone.empty()) std::erase(countries, gone);
    std::string chosen;
    if (show_country_choice(editor, "##add", chosen, add) && !chosen.empty() && !std::ranges::contains(countries, chosen)) countries.push_back(chosen);
    ImGui::PopID();
}

void update_plan(Editor& editor) {
    AttackWindow& window = editor.attack_window;
    if (window.planned && *window.planned == window.settings && window.planned_start == window.start && window.planned_map == editor.scene.map && window.world == editor.assets.world) return;
    window.planned = window.settings;
    window.planned_start = window.start;
    window.planned_map = editor.scene.map;
    window.world = editor.assets.world;
    const Scene scene = without_old(editor, window.replaces);
    window.plan = animation::plan_attack(land_at(*editor.assets.world, scene.map, window.start), window.settings);
}

void show_plan(Editor& editor) {
    const AttackWindow& window = editor.attack_window;
    if (window.plan.empty()) {
        ui::hint(window.settings.attackers.empty() ? "Choose who attacks." : window.settings.defenders.empty() ? "Choose who is attacked." : "Nothing happens: the attackers have no land to come from, or there is nothing to take at this frame.");
        return;
    }
    std::map<std::string, int> count;
    for (const PlannedCapture& one : window.plan) if (!one.back) ++count[one.owner];
    std::string summary;
    for (const std::string& attacker : window.settings.attackers) {
        summary += (summary.empty() ? "" : ", ") + name_of(editor, attacker) + ": " + (count[attacker] == 0 ? "no land left for it" : std::to_string(count[attacker]) + (count[attacker] == 1 ? " region" : " regions"));
    }
    ImGui::TextWrapped("%s", summary.c_str());
    if (!ImGui::BeginChild("plan", {0, std::max(ImGui::GetFontSize() * 8, ImGui::GetContentRegionAvail().y)}, ImGuiChildFlags_Borders)) {
        ImGui::EndChild();
        return;
    }
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(window.plan.size()));
    while (clipper.Step()) {
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
            const PlannedCapture& one = window.plan[static_cast<std::size_t>(i)];
            const char* does = one.back ? "takes back" : window.settings.ending == AttackEnding::pushed_back ? "is pushed back in" : "takes";
            ImGui::TextDisabled("%5.1f s", one.frame / editor.scene.frames_per_second);
            ImGui::SameLine(ImGui::GetFontSize() * 4);
            ImGui::Text("%s %s %s%s", name_of(editor, one.owner).c_str(), does, region_at(editor, one.region).name.c_str(), one.by_sea && !one.back ? ", over the sea" : "");
        }
    }
    ImGui::EndChild();
}

}  // namespace

// ---------------------------------------------------------------- making one

bool start_campaign(Editor& editor, const AttackSettings& settings, std::int32_t start, int replaces) {
    if (!editor.assets.world) return false;
    Scene& scene = editor.scene;
    std::string name;
    if (const Campaign* old = scene.find_campaign(replaces); old && old->name != title_of(editor, old->settings)) name = old->name;  // the user's own
    const Scene before = scene;
    scene.remove_campaign(replaces);
    animation::give_ids(scene);
    const std::vector<PlannedCapture> plan = animation::plan_attack(land_at(*editor.assets.world, scene.map, start), settings);
    if (plan.empty()) {
        scene = before;
        editor.message = "There is nothing to take, or nowhere to come from";
        return false;
    }
    const int first_id = scene.next_id;
    Maker(editor, settings, plan, start).make();
    finish_campaign(editor, {.id = 0, .name = name.empty() ? title_of(editor, settings) : name, .start = start, .settings = settings, .things = {}}, first_id);
    return true;
}

// Everything with an id from `first_id` on belongs to it.
void finish_campaign(Editor& editor, Campaign campaign, int first_id) {
    Scene& scene = editor.scene;
    animation::give_ids(scene);
    for (int id = first_id; id < scene.next_id; ++id) if (animation::span_of(scene, {id})) campaign.things.push_back(id);
    if (campaign.things.empty()) return;
    campaign.id = scene.next_id++;
    for (const int id : campaign.things) {
        const std::int32_t offset = animation::span_of(scene, {id})->start - campaign.start;
        scene.links.push_back({.id = id, .to = campaign.id, .offset = offset});
    }
    scene.campaigns.push_back(std::move(campaign));
    const int id = scene.campaigns.back().id;
    editor.settled = scene;
    editor.select(id);
    editor.forget_selection();
    editor.message = scene.campaigns.back().name;
    if (const std::int32_t end = animation::span_of(scene, {id})->end; end > scene.length) {
        scene.length = end;
        editor.message += ". The film is longer now";
        editor.settled = scene;
    }
    show_tab("Inspector");
}

void plan_campaign(Editor& editor, const std::vector<std::string>& attackers, const std::vector<std::string>& defenders, const std::vector<std::string>& regions) {
    AttackWindow& window = editor.attack_window;
    editor.go_to(editor.frame);
    window.open = true;
    window.replaces = 0;
    window.start = editor.whole_frame();
    window.settings.attackers = attackers;
    window.settings.defenders = defenders;
    window.settings.regions = regions;
    window.settings.bases.clear();
}

void show_attack_window(Editor& editor) {
    AttackWindow& window = editor.attack_window;
    if (!window.open || !has_ground(editor)) {
        window.open = false;
        window.plan.clear();
        window.planned.reset();
        return;
    }
    if (window.replaces != 0 && !editor.scene.find_campaign(window.replaces)) window.replaces = 0;  // it was deleted
    const ImGuiViewport* screen = ImGui::GetMainViewport();
    const float size = ImGui::GetFontSize();
    ImGui::SetNextWindowPos({screen->WorkPos.x + size, screen->WorkPos.y + size * 6}, ImGuiCond_Appearing);  // next to the map, which shows the plan
    ImGui::SetNextWindowSize({size * 24, std::min(size * 46, screen->WorkSize.y - size * 8)}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Plan an attack", &window.open, ui::floating)) {
        ImGui::End();
        return;
    }
    AttackSettings& settings = window.settings;
    // The buttons are always in sight, also on a small screen.
    const float line = ImGui::GetFrameHeightWithSpacing(), hint = window.replaces != 0 ? ImGui::GetTextLineHeightWithSpacing() * 2 : 0;
    ImGui::BeginChild("settings", {0, -(line + hint + ImGui::GetStyle().ItemSpacing.y)});
    show_countries(editor, "Who attacks", "Add a country...", settings.attackers);
    show_countries(editor, "Who is attacked", "Add a country ...", settings.defenders);
    if (!settings.regions.empty()) {
        ImGui::Text("Only %d chosen %s", static_cast<int>(settings.regions.size()), settings.regions.size() == 1 ? "region" : "regions");
        ImGui::SameLine();
        if (ImGui::SmallButton("All of their land")) settings.regions.clear();
    }

    ImGui::SeparatorText("How");
    const double rate = editor.scene.frames_per_second;
    auto seconds = static_cast<float>(settings.length / rate);
    if (ImGui::SliderFloat(ui::field("Takes"), &seconds, 1, 60, "%.1f seconds", ImGuiSliderFlags_Logarithmic)) settings.length = static_cast<std::int32_t>(std::lround(seconds * rate));
    float percent = settings.part * 100;
    if (ImGui::SliderFloat(ui::field("Land"), &percent, 1, 100, percent > 99.5f ? "All of it" : "%.0f%%", ImGuiSliderFlags_AlwaysClamp)) settings.part = percent / 100;
    ImGui::SetItemTooltip("How much of the land they take. The capital only falls with everything else");
    int order = static_cast<int>(settings.order), ending = static_cast<int>(settings.ending);
    if (ImGui::Combo(ui::field("Order"), &order, animation::attack_order_names.data(), static_cast<int>(animation::attack_order_names.size()))) settings.order = static_cast<animation::AttackOrder>(order);
    if (ImGui::Combo(ui::field("Ending"), &ending, animation::attack_ending_names.data(), static_cast<int>(animation::attack_ending_names.size()))) settings.ending = static_cast<AttackEnding>(ending);
    if (ImGui::Button("Roll the dice again")) ++settings.seed;
    ImGui::SetItemTooltip("Other numbers for a random order and for the battles");
    ImGui::Checkbox("Tanks", &settings.tanks);
    ImGui::SameLine();
    ImGui::Checkbox("Ships", &settings.ships);
    ImGui::SetItemTooltip("They cross the sea where there is no way over land");
    ImGui::SameLine();
    ImGui::Checkbox("Jets", &settings.jets);
    ImGui::SameLine();
    ImGui::Checkbox("Battle cards", &settings.cards);
    if (ImGui::DragInt(ui::field("Starts at"), &window.start, 0.5f, 0, 100000, "frame %d", ImGuiSliderFlags_AlwaysClamp)) window.start = std::max(0, window.start);
    clamp_settings(settings);

    ImGui::SeparatorText("What will happen");
    update_plan(editor);
    show_plan(editor);
    ImGui::EndChild();
    if (window.replaces != 0) ui::hint("Everything in this attack is made again. What you changed in it by hand is lost.");
    ImGui::BeginDisabled(window.plan.empty());
    if (ui::main_button(window.replaces != 0 ? "Change it" : "Attack") && start_campaign(editor, settings, window.start, window.replaces)) window.open = false;
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) window.open = false;
    ImGui::End();
    if (!window.open) {
        window.plan.clear();
        window.planned.reset();
    }
}

// ---------------------------------------------------------------- the Inspector

void show_campaign(Editor& editor, int id) {
    Campaign* campaign = editor.scene.find_campaign(id);
    if (!campaign || !editor.assets.world) return;
    input_text("Name", campaign->name);
    ImGui::TextDisabled("Attack");
    if (ui::main_button("Change it...")) {
        AttackWindow& window = editor.attack_window;
        editor.go_to(editor.frame);
        window.open = true;
        window.replaces = id;
        window.start = campaign->start;
        window.settings = campaign->settings;
    }
    ImGui::SetItemTooltip("Who, how long, how much land, and what is seen");
    ImGui::SameLine();
    if (ImGui::Button("Take it apart")) {
        editor.scene.remove_campaign(id, false);
        editor.select(0);
        editor.message = "Its captures, tanks and cards are still there, but each one on its own";
        return;
    }
    ImGui::SetItemTooltip("Everything stays, but does not belong together any more");
    ImGui::SameLine();
    if (ImGui::Button("Delete")) {
        editor.removes_selected = true;
        return;
    }
    if (ui::section("When")) {
        if (ImGui::DragInt(ui::field("Starts at"), &campaign->start, 0.5f, 0, 100000, "frame %d", ImGuiSliderFlags_AlwaysClamp)) campaign->start = std::max(0, campaign->start);
        ImGui::SetItemTooltip("Everything in it moves along");
        show_link(editor, {id}, "Together with");
    }
    const auto is_part = [&](int thing) { return std::ranges::contains(campaign->things, thing); };
    if (ui::section("Land")) {
        for (Capture& capture : editor.scene.map.captures) {
            if (!is_part(capture.id)) continue;
            const int region = editor.assets.world->region_index(capture.region);
            if (region < 0) continue;
            ImGui::PushID(capture.id);
            if (ImGui::Selectable((region_at(editor, region).name + ": " + name_of(editor, capture.owner)).c_str(), false, ImGuiSelectableFlags_AllowOverlap)) editor.go_to(capture.frame);
            ImGui::Checkbox("Pushed back", &capture.pushed_back);
            ImGui::SetItemTooltip("The color comes in and goes out again");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::DragInt("##frame", &capture.frame, 0.25f, 0, 100000, "frame %d", ImGuiSliderFlags_AlwaysClamp)) capture.frame = std::max(0, capture.frame);
            ImGui::PopID();
        }
    }
    int chosen = 0;
    if (ui::section("On the map")) {
        const auto line = [&](int thing, const std::string& name) {
            ImGui::PushID(thing);
            if (is_part(thing) && ImGui::Selectable(name.c_str())) chosen = thing;
            ImGui::PopID();
        };
        for (const Group& group : editor.scene.groups) line(group.id, group.name);
        for (const Object& object : editor.scene.objects) line(object.id, object.name);
    }
    if (chosen != 0) editor.select(chosen);
}
