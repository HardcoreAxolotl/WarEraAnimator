// The Inspector for a battle card: whose battle it is, its rounds, and the real battles of the game.
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "animation/war_history.hpp"
#include "battle_card.hpp"
#include "editor/editor.hpp"
#include "editor/ui.hpp"
#include "map.hpp"

using animation::BattleCard;
using animation::BattleRound;
using animation::Object;

namespace {

std::string country_name(const Editor& editor, const std::string& id) {
    return id.empty() ? "?" : country_film_name(*editor.assets.world, editor.scene.map, id);
}

const warera::Region* region_of(const Editor& editor, const std::string& id) {
    const int index = editor.assets.world->region_index(id);
    return index < 0 ? nullptr : &editor.assets.world->regions[static_cast<std::size_t>(index)];
}

void use_battle(Editor& editor, Object& object, const warera::RealBattle& battle) {
    BattleCard card = battle.card;  // its numbers. How it looks and when it plays stays
    const BattleCard& old = object.battle;
    card.start = old.start;
    card.end = old.end;
    card.small = old.small;
    card.show_clock = old.show_clock;
    card.show_fighters = old.show_fighters;
    card.show_graph = old.show_graph;
    card.defender_flow = old.defender_flow;
    card.attacker_flow = old.attacker_flow;
    if (const warera::Region* region = region_of(editor, battle.region)) {
        card.title = region->name;
        card.resource = region->resource;
    }
    object.battle = std::move(card);
    BattlesWindow& window = editor.battles_window;
    window.chosen = battle.id;
    window.chosen_for = object.id;
}

void show_real_battles(Editor& editor, Object& object) {
    BattlesWindow& window = editor.battles_window;
    if (auto found = window.search.poll()) {
        window.found = std::move(*found);
        window.searched = true;
    }
    show_country_choice(editor, "Of", window.country, "All countries");
    ImGui::BeginDisabled(window.search.running());
    if (ui::wide_button("Find real battles")) {
        window.found.clear();
        window.searched = false;
        window.search.start([country = window.country] { return warera::find_battles(country); });
    }
    ImGui::EndDisabled();
    if (window.search.running()) ImGui::TextDisabled("Asking War Era's server...");
    if (!window.search.error.empty()) ui::problem(window.search.error.c_str());
    if (window.searched && window.found.empty()) ui::hint("There are no battles.");
    if (!window.found.empty() && ImGui::BeginChild("found", {0, ImGui::GetFontSize() * 14}, ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeY)) {
        for (const warera::RealBattle& battle : window.found) {
            const warera::Region* region = region_of(editor, battle.region);
            ImGui::PushID(battle.id.c_str());
            const ImVec2 before = ImGui::GetCursorPos();
            const float line = ImGui::GetTextLineHeight();
            if (ImGui::Selectable("##battle", window.chosen == battle.id && window.chosen_for == object.id, 0, {0, line * 2.1f})) use_battle(editor, object, battle);
            const ImVec2 after = ImGui::GetCursorPos();
            ImGui::SetCursorPos(before);
            ImGui::Text("%s: %s", region ? region->name.c_str() : "?", (country_name(editor, battle.defender) + " - " + country_name(editor, battle.attacker)).c_str());
            ImGui::SetCursorPos({before.x, before.y + line * 1.05f});
            const std::string when = battle.active ? "now" : animation::date_text(animation::seconds_of(battle.began), false);
            const auto rounds = static_cast<int>(battle.card.rounds.size());
            ImGui::TextDisabled("%s, %d %s, %s damage", when.c_str(), rounds, rounds == 1 ? "round" : "rounds", animation::short_number(battle.damage).c_str());
            ImGui::SetCursorPos(after);
            ImGui::PopID();
        }
        ImGui::Dummy({0, 0});
    }
    if (!window.found.empty()) ImGui::EndChild();

    // Who fought in it can only be asked about a real one.
    if (auto fighters = window.fighters.poll()) {
        if (Object* card = editor.scene.find(window.fighters_for); card && card->shape == animation::Shape::battle) {
            card->battle.fighters = std::move(*fighters);
            card->battle.show_fighters = !card->battle.fighters.empty();
        }
    }
    if (window.chosen.empty() || window.chosen_for != object.id) return;
    ImGui::BeginDisabled(window.fighters.running());
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Add the best");
    for (const bool units : {false, true}) {
        ImGui::SameLine();
        if (!ImGui::Button(units ? "Military units" : "Players")) continue;
        window.fighters_for = object.id;
        window.fighters.start([id = window.chosen, units] { return warera::best_fighters(id, units); });
    }
    ImGui::EndDisabled();
    if (window.fighters.running()) ImGui::TextDisabled("Asking who fought there...");
    if (!window.fighters.error.empty()) ui::problem(window.fighters.error.c_str());
}

bool damage_pair(const char* name, double& defender, double& attacker) {
    ui::field(name);
    ImGui::PushID(name);
    const float gap = ImGui::GetStyle().ItemInnerSpacing.x, width = (ImGui::GetContentRegionAvail().x - gap) / 2;
    ImGui::SetNextItemWidth(width);
    bool changed = ui::big_number("##defender", defender);
    ImGui::SameLine(0, gap);
    ImGui::SetNextItemWidth(width);
    changed |= ui::big_number("##attacker", attacker);
    ImGui::PopID();
    return changed;
}

void show_rounds(BattleCard& card) {
    ui::hint("The defender is on the left. Whoever has 300 points wins the round.");
    // With a graph, the end result stays and the graph decides the damage of every round.
    const bool drawn = card.defender_flow.size() >= 2 || card.attacker_flow.size() >= 2;
    const double defender = animation::result_of(card, false), attacker = animation::result_of(card, true);
    for (std::size_t i = 0; i < card.rounds.size(); ++i) {
        BattleRound& round = card.rounds[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::SeparatorText(("Round " + std::to_string(i + 1)).c_str());
        int points[2]{round.defender_points, round.attacker_points};
        if (ImGui::DragInt2(ui::field("Points"), points, 1.0f, 0, 400)) {
            round.defender_points = std::clamp(points[0], 0, 400);
            round.attacker_points = std::clamp(points[1], 0, 400);
        }
        if (drawn) {
            const auto count = static_cast<double>(card.rounds.size()), at = static_cast<double>(i);
            const auto damage = [&](const std::vector<animation::FlowPoint>& flow, double usual, double all) {
                return animation::short_number(flow.size() < 2 ? usual : all * (animation::flow_at(flow, (at + 1) / count) - (i == 0 ? 0.0 : animation::flow_at(flow, at / count))));
            };
            ImGui::TextDisabled("Damage from the graph: %s and %s", damage(card.defender_flow, round.defender_damage, defender).c_str(), damage(card.attacker_flow, round.attacker_damage, attacker).c_str());
        } else {
            damage_pair("Damage", round.defender_damage, round.attacker_damage);
        }
        const bool removed = card.rounds.size() > 1 && ImGui::SmallButton("Remove");
        ImGui::PopID();
        if (removed) {
            card.rounds.erase(card.rounds.begin() + static_cast<std::ptrdiff_t>(i));
            if (drawn) {
                animation::set_result(card, false, defender);
                animation::set_result(card, true, attacker);
            }
            break;
        }
    }
    ImGui::Spacing();
    if (card.rounds.size() < 9 && ui::wide_button("+  Add round")) card.rounds.push_back(drawn ? BattleRound{0, 0, 210, 300} : BattleRound{3e6, 4e6, 210, 300});
}

void show_fighters(BattleCard& card) {
    int remove = -1;
    for (std::size_t i = 0; i < card.fighters.size(); ++i) {
        animation::Fighter& fighter = card.fighters[i];
        ImGui::PushID(static_cast<int>(i));
        input_text(fighter.attacks ? "Attacker" : "Defender", fighter.name);
        ui::big_number(ui::field("Damage"), fighter.damage);
        if (ImGui::SmallButton("Other side")) fighter.attacks = !fighter.attacks;
        ImGui::SameLine();
        if (ImGui::SmallButton("Remove")) remove = static_cast<int>(i);
        ImGui::Spacing();
        ImGui::PopID();
    }
    if (remove >= 0) card.fighters.erase(card.fighters.begin() + remove);
    for (const bool attacks : {false, true}) {
        if (attacks) ImGui::SameLine();
        if (ImGui::Button(attacks ? "+  Attacker" : "+  Defender")) {
            card.fighters.push_back({"Name", 1e6, attacks});
            card.show_fighters = true;
        }
    }
    ui::hint("Five on each side are shown. Ask players before you publish their names.");
}

}  // namespace

BattleCard make_battle(Editor& editor) {
    BattleCard card;
    card.title = "Region";
    card.rounds = {{5.0e6, 3.1e6, 301, 84}, {2.2e6, 6.4e6, 134, 302}, {8.9e6, 9.7e6, 250, 300}};
    card.start = editor.whole_frame();
    card.end = card.start + static_cast<std::int32_t>(8 * editor.scene.frames_per_second);
    if (!editor.assets.world) return card;
    // About what is selected on the map, if anything is.
    const warera::World& world = *editor.assets.world;
    const std::string country = editor.map_choice.country.value_or("");
    card.defender = country;
    if (const warera::Region* region = region_of(editor, editor.map_choice.region)) {
        card.title = region->name;
        card.resource = region->resource;
    }
    for (const warera::Battle& battle : world.battles) {
        const warera::Region& region = world.regions[static_cast<std::size_t>(battle.region)];
        if (region.id != editor.map_choice.region && (!editor.map_choice.region.empty() || battle.defender != country)) continue;
        card.title = region.name;
        card.resource = region.resource;
        card.defender = battle.defender;
        card.attacker = battle.attacker;
        if (!battle.card.rounds.empty()) {  // the real ones
            card.rounds = battle.card.rounds;
            card.defender_bounty = battle.card.defender_bounty;
            card.attacker_bounty = battle.card.attacker_bounty;
        }
        return card;
    }
    if (editor.map_choice.region.empty()) {
        const auto capital = std::ranges::find_if(world.regions, [&](const warera::Region& region) { return region.is_capital && region.owner == country && region.first_owner == country; });
        if (capital != world.regions.end()) {
            card.title = capital->name;
            card.resource = capital->resource;
        }
    }
    if (const warera::Country* one = world.country(country); one && !one->wars.empty()) card.attacker = one->wars.front();
    return card;
}

void show_battle(Editor& editor, Object& object) {
    BattleCard& card = object.battle;
    if (ui::section("Battle")) {
        input_text("Title", card.title);
        if (editor.assets.world) {
            show_country_choice(editor, "Defender", card.defender, "Choose...");
            show_country_choice(editor, "Attacker", card.attacker, "Choose...");
            if (ImGui::Button("Swap them")) {
                std::swap(card.defender, card.attacker);
                std::swap(card.defender_bounty, card.attacker_bounty);
                std::swap(card.defender_flow, card.attacker_flow);
                editor.flow_pick = {};
                for (BattleRound& round : card.rounds) {
                    std::swap(round.defender_damage, round.attacker_damage);
                    std::swap(round.defender_points, round.attacker_points);
                }
                for (animation::Fighter& fighter : card.fighters) fighter.attacks = !fighter.attacks;
            }
        } else {
            ui::hint("Pull the world first: the countries and their flags come from there.");
        }
        if (ImGui::DragInt(ui::field("Fights from"), &card.start, 0.25f, 0, 100000)) card.end = std::max(card.end, card.start + 1);
        if (ImGui::DragInt(ui::field("Until"), &card.end, 0.25f, 1, 100000)) card.end = std::max(card.end, card.start + 1);
        ImGui::SetItemTooltip("All rounds are fought between these two frames. Drag the red bar in the timeline to move them");
    }
    if (ui::section("End result")) show_battle_flow(editor, object);
    if (editor.assets.world && ui::section("Real battles")) show_real_battles(editor, object);
    if (ui::section("What it shows")) {
        ImGui::DragFloat(ui::field("Size"), &object.width, std::max(0.01f, object.width * 0.01f), 0.01f, 100000.0f, "%.4g", ImGuiSliderFlags_AlwaysClamp);
        ImGui::Checkbox("Small", &card.small);
        ImGui::SetItemTooltip("Like the ones on the game's map: without a name and a clock");
        ImGui::BeginDisabled(card.small);
        ImGui::Checkbox("Clock", &card.show_clock);
        ImGui::EndDisabled();
        ImGui::Checkbox("Graph of the damage", &card.show_graph);
        ImGui::Checkbox("Best fighters", &card.show_fighters);
        float bounties[2]{card.defender_bounty, card.attacker_bounty};
        if (ImGui::DragFloat2(ui::field("Bounties"), bounties, 0.005f, 0.0f, 1000.0f, "%.3g", ImGuiSliderFlags_AlwaysClamp)) {
            card.defender_bounty = bounties[0];
            card.attacker_bounty = bounties[1];
        }
        ImGui::SetItemTooltip("What is paid for 1000 damage. 0: not shown");
    }
    if (ui::section("Rounds")) show_rounds(card);
    ImGui::PushID("fighters");
    if (ui::section("Fighters", false)) show_fighters(card);
    ImGui::PopID();
}

// ---------------------------------------------------------------- the cards that come with the world

namespace {

const warera::Battle* battle_of(const Editor& editor, const std::string& region) {
    const warera::World& world = *editor.assets.world;
    const int index = world.region_index(region);
    const auto found = std::ranges::find_if(world.battles, [&](const warera::Battle& battle) { return battle.region == index && !battle.card.rounds.empty(); });
    return found == world.battles.end() ? nullptr : &*found;
}

// It takes the place of the one that was there, and is as big at this moment.
int make_own_card(Editor& editor, const std::string& region) {
    const warera::Battle* battle = battle_of(editor, region);
    if (!battle || editor.scene.map.own_cards.contains(region)) return 0;
    const warera::World& world = *editor.assets.world;
    const warera::Region& place = world.regions[static_cast<std::size_t>(battle->region)];
    const float unit = static_cast<float>(std::min(editor.scene.width, editor.scene.height)) / 720.0f;
    const auto zoom = static_cast<float>(editor.scene.camera_at(editor.frame).zoom);
    const float in_map = animation::map_units / zoom;  // one pixel of the film

    Object& object = editor.scene.add(animation::Shape::battle, "Battle of " + place.name);
    object.on_map = true;
    object.battle = battle->card;
    object.battle.title = place.name;
    object.battle.resource = place.resource;
    object.battle.defender = battle->defender;
    object.battle.attacker = battle->attacker;
    object.battle.small = true;
    // It is over when somebody takes the land.
    std::int32_t end = -1;
    for (const animation::Capture& capture : editor.scene.map.captures) if (capture.region == region && !capture.pushed_back && (end < 0 || capture.frame + capture.length < end)) end = std::max(1, capture.frame + capture.length);
    object.end = end;
    object.battle.start = 0;
    object.battle.end = end < 0 ? editor.scene.length : end;
    object.width = map_look::battle_card_width * unit * in_map / editor.scene.map.things;
    object.made_at_zoom = zoom;  // it stays readable, like before
    const SkRect size = battle_card::bounds(object.battle, map_look::battle_card_width * unit);
    object.track(animation::Property::position).base = {place.label.x() * animation::map_units,
                                                         place.label.y() * animation::map_units - ((map_look::battle_size + 3) * unit + size.bottom()) * in_map};
    editor.scene.map.own_cards.insert(region);
    return object.id;
}

}  // namespace

bool has_map_card(const Editor& editor, const std::string& region) {
    const animation::MapLayer& map = editor.scene.map;
    return map.battles && map.battle_cards && !map.own_cards.contains(region) && battle_of(editor, region);
}

bool own_card(Editor& editor, const std::string& region) {
    editor.go_to(editor.frame);
    const int id = make_own_card(editor, region);
    if (id == 0) return false;
    editor.select(id);
    editor.message = "This card is a part of your film now. Its rounds are played from the start of the film to its end";
    show_tab("Inspector");
    return true;
}

void own_all_cards(Editor& editor) {
    if (!editor.assets.world) return;
    editor.go_to(editor.frame);
    std::vector<int> made;
    for (const MapCard& card : map_cards(*editor.assets.world, editor.scene, editor.frame)) {
        if (const int id = make_own_card(editor, editor.assets.world->regions[static_cast<std::size_t>(card.region)].id); id != 0) made.push_back(id);
    }
    if (!made.empty()) editor.select_all(made);
    editor.message = made.empty() ? "There are no battle cards in the picture" : std::to_string(made.size()) + " battle cards are a part of your film now";
}

void show_map_card(Editor& editor, int index) {
    const std::string region = editor.assets.world->regions[static_cast<std::size_t>(index)].id;
    const warera::Battle* battle = battle_of(editor, region);
    if (!battle || !editor.scene.map.battles || !editor.scene.map.battle_cards || !ui::section("Battle card")) return;
    if (editor.scene.map.own_cards.contains(region)) {
        ui::hint("The card of this battle was made your own.");
        if (ui::wide_button("Show the game's card again")) editor.scene.map.own_cards.erase(region);
        return;
    }
    const auto state = animation::battle_at(battle->card, battle->card.end);
    ImGui::TextWrapped("%s against %s, %s damage", country_name(editor, battle->defender).c_str(), country_name(editor, battle->attacker).c_str(), animation::short_number(state.defender_total + state.attacker_total).c_str());
    if (ui::main_button("Change this card")) own_card(editor, region);
    ImGui::SetItemTooltip("Makes it a battle card of your film, with the same numbers. Then you can move it, and change its rounds, sides and looks");
    ImGui::SameLine();
    if (ImGui::Button("Hide it")) editor.scene.map.own_cards.insert(region);
}
