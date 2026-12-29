// The Inspector for what is selected on the map: a country, or one region.
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

#include "editor/editor.hpp"
#include "editor/ui.hpp"
#include "map.hpp"

using animation::Attack;
using animation::Capture;
using animation::MapLayer;
using animation::Relation;
using animation::RelationChange;

namespace {

std::string name_of(const Editor& editor, const std::string& id) { return country_film_name(*editor.assets.world, editor.scene.map, id); }

Relation relation_now(const Editor& editor, const std::string& a, const std::string& b) {
    return editor.scene.map.relation_at(a, b, original_relation(*editor.assets.world, a, b), editor.frame);
}

void set_relation(Editor& editor, const std::string& a, const std::string& b, Relation wanted) {
    const bool from_start = !editor.world_window.as_capture;
    if (!from_start) editor.go_to(editor.frame);
    MapLayer& map = editor.scene.map;
    const Relation original = original_relation(*editor.assets.world, a, b);
    if (from_start) {  // it is so in the whole film, whatever was going to happen later
        map.relations.remove_if([&](const RelationChange& change) { return (change.a == a && change.b == b) || (change.a == b && change.b == a); });
    }
    map.set_relation(a, b, original, wanted, from_start ? 0 : editor.whole_frame());
    editor.forget_selection();
}

// One row per country with this relation, and a button to end it.
void show_relations(Editor& editor, const std::string& country, Relation relation, const char* end, const char* nobody) {
    std::string ended;
    int count = 0;
    for (const warera::Country& other : editor.assets.world->countries) {
        if (other.id == country || relation_now(editor, country, other.id) != relation) continue;
        ++count;
        ImGui::PushID(other.id.c_str());
        if (ImGui::SmallButton(end)) ended = other.id;
        ImGui::SameLine();
        ui::color_dot(ImGui::ColorConvertFloat4ToU32({other.color.fR, other.color.fG, other.color.fB, 1}));
        if (ImGui::Selectable(name_of(editor, other.id).c_str())) editor.map_choice = {other.id, "", {}};
        ImGui::PopID();
    }
    if (count == 0) ImGui::TextDisabled("%s", nobody);
    if (!ended.empty()) set_relation(editor, country, ended, Relation::neutral);
}

void show_new_relation(Editor& editor, const std::string& country, Relation relation, const char* label) {
    std::string chosen;
    ImGui::PushID(label);
    if (show_country_choice(editor, "##choose", chosen, label) && !chosen.empty() && chosen != country) set_relation(editor, country, chosen, relation);
    ImGui::PopID();
}

void show_country(Editor& editor, const std::string& id) {
    const warera::World& world = *editor.assets.world;
    const warera::Country* country = world.country(id);
    if (!country) return;
    MapLayer& map = editor.scene.map;
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.2f);
    ui::color_dot(ImGui::ColorConvertFloat4ToU32({country->color.fR, country->color.fG, country->color.fB, 1}));
    ImGui::TextUnformatted(name_of(editor, id).c_str());
    ImGui::PopFont();

    std::vector<std::string> land;
    long long population = 0;
    for (const warera::Region& region : world.regions) {
        if (map.owner_at(region.id, region.owner, editor.frame) != id) continue;
        land.push_back(region.id);
        population += region.population;
    }
    ImGui::TextDisabled("%d regions, %lld people", static_cast<int>(land.size()), population);
    ImGui::TextDisabled("Money %s, damage this week %s", animation::exact_number(country->money).c_str(), animation::exact_number(country->weekly_damage).c_str());

    if (ui::section("Name and color")) {
        // What is changed here is only kept if it is different from the game.
        animation::CountryLook look = map.looks.contains(id) ? map.looks.at(id) : animation::CountryLook{};
        std::string name = look.name.empty() ? country->name : look.name;
        if (input_text("Name", name)) look.name = name == country->name ? "" : name;
        if (!look.own_color) look.color = {country->color.fR, country->color.fG, country->color.fB, 1};
        if (ImGui::ColorEdit3(ui::field("Color"), look.color.data())) look.own_color = true;
        if (look.own_color && ImGui::SmallButton("Use the game's color again")) look.own_color = false;
        ImGui::Checkbox("Bright border", &look.glow);
        if (!look.own_color) look.color = {};
        if (look == animation::CountryLook{}) map.looks.erase(id);
        else map.looks[id] = look;
    }

    ImGui::SeparatorText("When changes happen");
    show_when(editor);

    if (ui::section("At war with")) {
        ImGui::PushID("wars");
        show_new_relation(editor, id, Relation::war, "Declare war on...");
        show_relations(editor, id, Relation::war, "Peace", "Nobody at this frame");
        ImGui::PopID();
    }
    if (ui::section("Allies")) {
        ImGui::PushID("allies");
        show_new_relation(editor, id, Relation::ally, "New ally...");
        show_relations(editor, id, Relation::ally, "End", "None at this frame");
        ImGui::PopID();
    }

    // Everything about this country that is different from the game.
    const bool any_change = std::ranges::any_of(map.relations, [&](const RelationChange& change) { return change.a == id || change.b == id; });
    const bool show_changes = any_change && ui::section("Changed in this film");
    for (auto change = map.relations.begin(); show_changes && change != map.relations.end();) {
        if (change->a != id && change->b != id) {
            ++change;
            continue;
        }
        ImGui::PushID(&*change);
        const bool remove = ImGui::SmallButton("Undo");
        ImGui::SameLine();
        ImGui::Text("%s: %s", name_of(editor, change->a == id ? change->b : change->a).c_str(), animation::relation_names[static_cast<std::size_t>(change->relation)]);
        if (ImGui::DragInt(ui::field("At frame"), &change->frame, 0.25f, 0, 100000)) change->frame = std::max(0, change->frame);
        ImGui::Checkbox("Announce it", &change->announce);
        ImGui::SetItemTooltip("Shows a box at the top of the film when it happens");
        ImGui::PopID();
        if (remove) {
            change = map.relations.erase(change);
            editor.forget_selection();
        } else {
            ++change;
        }
    }

    if (!ui::section("Land")) return;
    for (const warera::Battle& battle : world.battles) {
        const std::string& region = world.regions[static_cast<std::size_t>(battle.region)].name;
        if (battle.attacker == id) ImGui::TextWrapped("Attacks %s", region.c_str());
        else if (battle.defender == id) ImGui::TextWrapped("%s attacks %s", name_of(editor, battle.attacker).c_str(), region.c_str());
    }
    std::string receiver;
    bool gives = false;
    ImGui::PushID("land");
    if (show_country_choice(editor, "##land", receiver, "Give all its land to...")) gives = true;
    ImGui::PopID();
    if (gives && receiver != id) {
        for (const std::string& region : land) give_region(editor, region, receiver);
    }
    ui::hint("Click one of its regions, or double-click any region, to change only that one.");
}

void show_region(Editor& editor, int index) {
    const warera::World& world = *editor.assets.world;
    const warera::Region& region = world.regions[static_cast<std::size_t>(index)];
    MapLayer& map = editor.scene.map;
    const std::string owner = map.owner_at(region.id, region.owner, editor.frame);

    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.2f);
    ImGui::TextUnformatted(region.name.c_str());
    ImGui::PopFont();
    if (!owner.empty()) {
        if (ui::wide_button(("Select all of " + name_of(editor, owner)).c_str())) {
            editor.map_choice = {owner, "", {}};
            return;
        }
    }
    show_map_card(editor, index);
    if (!editor.map_choice.country) return;  // the card is selected now
    if (ui::section("About it", false)) {
        ImGui::Text("Owner in the game: %s", name_of(editor, region.owner).c_str());
        ImGui::Text("Owner at the very start: %s", name_of(editor, region.first_owner).c_str());
        ImGui::Text("Population: %d", region.population);
        if (!region.city.empty()) ImGui::Text(region.is_capital ? "Capital: %s" : "Main city: %s", region.city.c_str());
    }

    ImGui::SeparatorText("When changes happen");
    show_when(editor);
    if (ui::section("Who owns it")) {
        std::string chosen = owner;
        if (show_country_choice(editor, "Owner", chosen, "No country")) give_region(editor, region.id, chosen);
        ImGui::SetItemTooltip("At this frame");
        if (ui::wide_button("Undo all changes to this region")) {
            map.start_owners.erase(region.id);
            std::erase_if(map.captures, [&](const Capture& capture) { return capture.region == region.id; });
            std::erase_if(map.attacks, [&](const Attack& attack) { return attack.region == region.id; });
            editor.forget_selection();
        }

    }
    if (std::ranges::contains(map.captures, region.id, &Capture::region) && ui::section("Captured in this film")) {
        for (Capture& capture : map.captures) {
            if (capture.region != region.id) continue;
            ImGui::PushID(&capture);
            ImGui::Text("By %s", name_of(editor, capture.owner).c_str());
            if (ImGui::DragInt(ui::field("From frame"), &capture.frame, 0.25f, 0, 100000, "%d", ImGuiSliderFlags_AlwaysClamp)) capture.frame = std::max(0, capture.frame);
            if (ImGui::DragInt(ui::field("Takes"), &capture.length, 0.25f, 0, 10000, "%d frames", ImGuiSliderFlags_AlwaysClamp)) capture.length = std::max(0, capture.length);
            ImGui::Checkbox("Pushed back", &capture.pushed_back);
            ImGui::SetItemTooltip("The color comes in and goes out again: the owner stays the same");
            ImGui::PopID();
        }
    }
    if (!ui::section("Battles")) return;
    for (const warera::Battle& battle : world.battles) {
        if (battle.region == index) ImGui::TextWrapped("Under attack by %s", name_of(editor, battle.attacker).c_str());
    }
    for (auto attack = map.attacks.begin(); attack != map.attacks.end();) {
        if (attack->region != region.id) {
            ++attack;
            continue;
        }
        ImGui::PushID(&*attack);
        const bool remove = ImGui::SmallButton("Remove");
        ImGui::SameLine();
        ImGui::Text("Attack by %s", name_of(editor, attack->attacker).c_str());
        ImGui::DragInt(ui::field("From frame"), &attack->start, 0.25f, 0, 100000, "%d", ImGuiSliderFlags_AlwaysClamp);
        bool until_taken = attack->end < 0;
        if (ImGui::Checkbox("Until it is taken", &until_taken)) attack->end = until_taken ? -1 : attack->start + 90;
        if (!until_taken) {
            ImGui::DragInt(ui::field("To frame"), &attack->end, 0.25f, attack->start + 1, 100000, "%d", ImGuiSliderFlags_AlwaysClamp);
        }
        ImGui::PopID();
        if (remove) {
            attack = map.attacks.erase(attack);
            editor.forget_selection();
        } else {
            ++attack;
        }
    }
    std::string attacker;
    if (show_country_choice(editor, "##attack", attacker, "Attack it with...") && !attacker.empty() && attacker != owner) {
        const bool now = editor.world_window.as_capture;
        map.attacks.push_back({.start = now ? editor.whole_frame() : 0, .from = nearest_land(editor, attacker, index), .region = region.id, .attacker = attacker});
    }
}

}  // namespace

// The attack comes from the nearest land of the attacker.
std::string nearest_land(const Editor& editor, const std::string& country, int target) {
    const warera::World& world = *editor.assets.world;
    std::string best;
    float closest = std::numeric_limits<float>::max();
    const warera::Region& aim = world.regions[static_cast<std::size_t>(target)];
    const SkPoint goal = aim.label;
    for (std::size_t i = 0; i < world.regions.size(); ++i) {
        const warera::Region& region = world.regions[i];
        if (editor.scene.map.owner_at(region.id, region.owner, editor.frame) != country) continue;
        // A shared border is better than anything else, and then a way over the sea.
        const int index = static_cast<int>(i);
        const float far = (region.label - goal).length() + (std::ranges::contains(aim.land_neighbors, index) ? 0 : std::ranges::contains(aim.neighbors, index) ? 1000.0f : 2000.0f);
        if (far >= closest) continue;
        closest = far;
        best = region.id;
    }
    return best;
}

void show_when(Editor& editor) {
    WorldWindow& window = editor.world_window;
    if (ImGui::RadioButton("From the start of the film", !window.as_capture)) window.as_capture = false;
    if (ImGui::RadioButton("At the playhead", window.as_capture)) window.as_capture = true;
    if (window.as_capture) {
        ImGui::DragInt(ui::field("Capture takes"), &window.capture_length, 0.25f, 0, 10000, "%d frames", ImGuiSliderFlags_AlwaysClamp);
    }
}

void show_map_choice(Editor& editor) {
    const int region = editor.assets.world->region_index(editor.map_choice.region);
    if (region >= 0) show_region(editor, region);
    else if (editor.map_choice.country && !editor.map_choice.country->empty()) show_country(editor, *editor.map_choice.country);
}
