// The menus of the right mouse button in the preview.
#include <imgui.h>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "editor/commands.hpp"
#include "editor/editor.hpp"
#include "group_render.hpp"
#include "map.hpp"

using animation::Relation;

namespace {

std::string name_of(const Editor& editor, const std::string& country) { return country_film_name(*editor.assets.world, editor.scene.map, country); }

// The owners of the land around these regions, without those of the regions themselves.
std::vector<std::string> neighbours(const Editor& editor, const std::vector<int>& regions) {
    std::vector<std::string> found, own;
    for (const int region : regions) own.push_back(owner_now(editor, region));
    for (const int region : regions) {
        for (const int next : editor.assets.world->regions[static_cast<std::size_t>(region)].neighbors) {
            const std::string owner = owner_now(editor, next);
            if (!owner.empty() && !std::ranges::contains(own, owner) && !std::ranges::contains(found, owner)) found.push_back(owner);
        }
    }
    return found;
}

// A menu with countries: first the likely ones, then all of them. Returns true when one was chosen.
bool country_menu(Editor& editor, const char* label, const std::vector<std::string>& likely, std::string& chosen, const char* nobody = nullptr) {
    if (!ImGui::BeginMenu(label)) return false;
    bool done = false;
    for (const std::string& country : likely) {
        ImGui::PushID(country.c_str());
        if (ImGui::MenuItem(name_of(editor, country).c_str())) {
            chosen = country;
            done = true;
        }
        ImGui::PopID();
    }
    if (nobody && ImGui::MenuItem(nobody)) {
        chosen.clear();
        done = true;
    }
    if (!likely.empty() || nobody) ImGui::Separator();
    std::string other;
    ImGui::Dummy({ImGui::GetFontSize() * 13, 0});
    if (show_country_choice(editor, "##all", other, "All countries...") && (nobody || !other.empty())) {
        chosen = other;
        done = true;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndMenu();
    return done;
}

void add_here(Editor& editor) {
    if (!ImGui::BeginMenu("Add here")) return;
    editor.add_at = editor.right_click.point;
    show_add_menu(editor);
    editor.add_at.reset();
    ImGui::EndMenu();
}

void paste_here(Editor& editor) {
    if (ImGui::MenuItem("Paste here", nullptr, false, !editor.clipboard.empty())) paste_copied(editor, editor.right_click.point);
}

void show_land_menu(Editor& editor) {
    const warera::World& world = *editor.assets.world;
    const int region = world.region_index(editor.right_click.region);
    if (region < 0) return;
    const std::string owner = owner_now(editor, region);
    // All selected regions of the same country, if this is one of them.
    std::vector<int> targets;
    for (const MapPick& pick : editor.map_choice.all()) {
        const int one = world.region_index(pick.region);
        if (one >= 0 && owner_now(editor, one) == owner && !std::ranges::contains(targets, one)) targets.push_back(one);
    }
    if (!std::ranges::contains(targets, region)) targets = {region};
    const std::string land = targets.size() == 1 ? world.regions[static_cast<std::size_t>(region)].name : std::to_string(targets.size()) + " regions";
    ImGui::TextDisabled("%s%s%s", land.c_str(), owner.empty() ? "" : " of ", owner.empty() ? "" : name_of(editor, owner).c_str());
    ImGui::Separator();

    if (has_map_card(editor, editor.right_click.region) && ImGui::MenuItem("Change its battle card")) {
        own_card(editor, editor.right_click.region);
        return;
    }
    std::string chosen;
    // Whole attacks, by everyone that was selected before the click.
    std::vector<std::string> attackers = editor.right_click.attackers;
    std::erase(attackers, owner);
    if (!owner.empty()) {
        const std::string whom = name_of(editor, owner);
        if (!attackers.empty() && ImGui::MenuItem(((attackers.size() == 1 ? name_of(editor, attackers.front()) + " attacks" : std::to_string(attackers.size()) + " countries attack") + " all of " + whom).c_str())) {
            animation::AttackSettings settings = editor.attack_window.settings;  // the way it was done the last time
            settings.attackers = attackers;
            settings.defenders = {owner};
            settings.regions.clear();
            settings.bases.clear();
            editor.go_to(editor.frame);
            start_campaign(editor, settings, editor.whole_frame());
        }
        if (ImGui::MenuItem(("Plan an attack on " + whom + "...").c_str())) {
            std::vector<std::string> regions;
            if (targets.size() > 1) for (const int one : targets) regions.push_back(world.regions[static_cast<std::size_t>(one)].id);
            plan_campaign(editor, attackers, {owner}, regions);
        }
        ImGui::Separator();
    }
    for (const std::string& attacker : attackers) {
        ImGui::PushID(attacker.c_str());
        if (ImGui::MenuItem((name_of(editor, attacker) + " attacks " + (targets.size() == 1 ? "this land" : land)).c_str())) attack_now(editor, attacker, targets);
        ImGui::PopID();
    }
    const std::vector<std::string> around = neighbours(editor, targets);
    if (country_menu(editor, "Attacked by", around, chosen) && chosen != owner) attack_now(editor, chosen, targets);
    if (country_menu(editor, "Captured now by", around, chosen, "Nobody: land without a country")) capture_now(editor, targets, chosen);
    if (country_menu(editor, "Owned from the start by", around, chosen, "Nobody: land without a country")) {
        const bool as_capture = std::exchange(editor.world_window.as_capture, false);
        for (const int one : targets) give_region(editor, world.regions[static_cast<std::size_t>(one)].id, chosen);
        editor.world_window.as_capture = as_capture;
    }
    ImGui::Separator();

    const std::vector<std::string> countries = editor.right_click.countries;
    if (countries.size() > 1) {
        const auto between = [&](const char* name, Relation relation) {
            if (!ImGui::MenuItem(name)) return;
            for (std::size_t a = 0; a < countries.size(); ++a) for (std::size_t b = a + 1; b < countries.size(); ++b) relate_now(editor, countries[a], countries[b], relation);
        };
        ImGui::TextDisabled("Between the %d countries", static_cast<int>(countries.size()));
        between("War", Relation::war);
        between("Alliance", Relation::ally);
        between("Peace", Relation::neutral);
        ImGui::Separator();
    } else if (!owner.empty()) {
        if (country_menu(editor, "War with", around, chosen)) relate_now(editor, owner, chosen, Relation::war);
        if (country_menu(editor, "Alliance with", around, chosen)) relate_now(editor, owner, chosen, Relation::ally);
        if (country_menu(editor, "Peace with", around, chosen)) relate_now(editor, owner, chosen, Relation::neutral);
        ImGui::Separator();
    }
    add_here(editor);
    paste_here(editor);
    ImGui::Separator();
    if (!owner.empty() && ImGui::MenuItem(("Select all of " + name_of(editor, owner)).c_str())) editor.map_choice = {owner, "", {}};
    command_item(editor, "focus");
    command_item(editor, "world_view");
}

void show_empty_menu(Editor& editor) {
    add_here(editor);
    paste_here(editor);
    ImGui::Separator();
    command_item(editor, "select_all");
    command_item(editor, "world_view");
    command_item(editor, "film_view");
}

}  // namespace

void show_thing_menu(Editor& editor, bool title) {
    const std::set<int> ids = editor.selection();
    if (ids.empty()) return;
    const animation::Object* object = editor.object();
    const animation::Group* group = editor.group();
    if (title) {
        if (ids.size() > 1) ImGui::TextDisabled("%d things", static_cast<int>(ids.size()));
        else ImGui::TextDisabled("%s", object ? object->name.c_str() : group ? group->name.c_str() : "");
        ImGui::Separator();
    }
    if (ids.size() == 1 && object && object->shape == animation::Shape::base) {
        const int before = editor.selected_object;
        show_send_menu(editor, before);
        if (editor.selected_object != before) return;  // something was sent, and is selected now
    }
    command_item(editor, "focus");
    const bool hidden = object ? object->hidden : group && group->hidden, locked = object ? object->locked : group && group->locked;
    command_item(editor, "hide", hidden ? "Show" : "Hide");
    command_item(editor, "lock", locked ? "Unlock" : "Lock");
    ImGui::Separator();
    command_item(editor, "starts_here");
    command_item(editor, "ends_here");
    if (object && ids.size() == 1) {
        ImGui::Separator();
        command_item(editor, "forward");
        command_item(editor, "backward");
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Copy", "Ctrl+C")) copy_selected(editor);  // of the things, also when the timeline has the keyboard
    command_item(editor, "duplicate");
    if (ImGui::MenuItem("Delete", "Delete")) editor.removes_selected = true;  // not while a list is being drawn
}

void open_right_click(Editor& editor, SkPoint point) {
    editor.go_to(editor.frame);
    RightClick& click = editor.right_click;
    click = {};
    click.point = point;
    int thing = object_at(editor.assets.typeface, editor.scene, editor.frame, point);
    if (thing == 0) thing = group_at(editor.assets, editor.scene, editor.frame, point);
    if (thing != 0) {
        if (!editor.selection().contains(thing)) editor.select(thing);
        ImGui::OpenPopup("thing menu");
        return;
    }
    int region = editor.assets.world && editor.scene.map.shown ? editor.assets.world->region_at(map_place(editor, point)) : -1;
    if (editor.assets.world && editor.scene.map.shown) if (const std::string card = card_at(editor, point); !card.empty()) region = editor.assets.world->region_index(card);
    if (region < 0) {
        ImGui::OpenPopup("empty menu");
        return;
    }
    // Who was selected before is who attacks, also when the click selects something else.
    click.attackers = picked_countries(editor);
    editor.select(0);
    click.region = editor.assets.world->regions[static_cast<std::size_t>(region)].id;
    if (!std::ranges::any_of(editor.map_choice.all(), [&](const MapPick& pick) { return is_picked(editor, pick, region); })) {
        editor.map_choice = {owner_now(editor, region), click.region, {}};
    }
    click.countries = picked_countries(editor);
    ImGui::OpenPopup("land menu");
}

void show_right_click(Editor& editor) {
    const auto menu = [&](const char* name, void (*show)(Editor&)) {
        if (!ImGui::BeginPopup(name)) return;
        show(editor);
        ImGui::EndPopup();
    };
    menu("thing menu", [](Editor& one) { show_thing_menu(one); });
    menu("land menu", show_land_menu);
    menu("empty menu", show_empty_menu);
}
