#include <imgui.h>

#include <algorithm>
#include <string>

#include "editor/editor.hpp"
#include "editor/ui.hpp"
#include "group_render.hpp"
#include "units.hpp"

using namespace animation;

namespace {

template <class Kind, std::size_t size>
bool choose(const char* label, Kind& kind, const std::array<const char*, size>& names) {
    int index = static_cast<int>(kind);
    if (!ImGui::Combo(ui::field(label), &index, names.data(), static_cast<int>(size))) return false;
    kind = static_cast<Kind>(index);
    return true;
}

void show_units(Editor& editor, Group& group) {
    if (ImGui::BeginCombo(ui::field("Unit"), group.unit.c_str())) {
        for (const units::UnitInfo& unit : units::all) {
            const std::string name(unit.name);
            if (name == "Explosion" || !ImGui::Selectable(name.c_str(), name == group.unit)) continue;
            // The new ones have the size that suits them.
            const float before = group.length;
            set_usual_size(editor, group);
            const float bigger = before / group.length;
            group.unit = name;
            set_usual_size(editor, group);
            group.length *= bigger;
            group.after = usual_after_arrival(name);
        }
        ImGui::EndCombo();
    }
    ImGui::SliderInt(ui::field("How many"), &group.count, 1, 60, "%d", ImGuiSliderFlags_AlwaysClamp);
    group.waves = std::min(group.waves, group.count);
    if (editor.assets.world) show_country_choice(editor, "Country", group.country, "Own color");
    if (group.country.empty()) ImGui::ColorEdit3(ui::field("Color"), group.color.data());

    ImGui::DragFloat(ui::field("Length"), &group.length, group.length * 0.01f, 0.01f, 100000.0f, "%.3g", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip("Of one unit, in hundredths of a degree");
    show_usual_size(editor, group);
    bool steady = group.made_at_zoom > 0;
    if (ImGui::Checkbox("Stay readable when zooming", &steady)) {
        const double zoom = editor.scene.camera_at(editor.frame).zoom;
        if (!steady) group.length *= steady_size(zoom, group.made_at_zoom);
        group.made_at_zoom = steady ? static_cast<float>(zoom) : 0.0f;
    }
    ImGui::SetItemTooltip("They grow slower than the map, so they do not cover it when the camera comes near");
}

void show_way(Editor& editor, Group& group) {
    const Object* path = editor.scene.path_of(group.follows);
    if (ImGui::BeginCombo(ui::field("Path"), path ? path->name.c_str() : "(finds its own way)")) {
        if (ImGui::Selectable("(finds its own way)", !path)) group.follows = 0;
        for (const Object& other : editor.scene.objects) {
            if (other.shape != Shape::path || !editor.scene.on_board(other)) continue;
            ImGui::PushID(other.id);
            if (ImGui::Selectable(other.name.c_str(), other.id == group.follows)) group.follows = other.id;
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    if (const Object* followed = editor.scene.path_of(group.follows)) {
        if (followed->path.from_base != 0) show_waves(editor, group);
        ui::hint("The path decides the way, the times and the speed.");
        if (ImGui::Button("Go to the path")) editor.select(group.follows);
        choose("Then", group.after, after_arrival_names);
        return;
    }
    show_base_choice(editor, "Out of", group.from_base, "(a place on the map)");
    if (group.from_base != 0) show_waves(editor, group);
    show_base_choice(editor, "Into", group.to_base, "(a place on the map) ");
    if (group.to_base == group.from_base) group.to_base = 0;
    if (ImGui::DragInt(ui::field("Leaves at"), &group.depart, 0.25f, 0, 100000)) group.arrive = std::max(group.arrive, group.depart + 1);
    if (ImGui::DragInt(ui::field("Arrives at"), &group.arrive, 0.25f, 1, 100000)) group.arrive = std::max(group.arrive, group.depart + 1);
    if (ImGui::Button("Place on the map")) editor.placing = Placing::from;
    ImGui::SetItemTooltip("Click where they come from, and then where they go to.\nYou can also drag the pins in the preview");
    ImGui::SameLine();
    if (ImGui::Button("Add a stop")) editor.placing = Placing::via;
    for (std::size_t i = 0; i < group.via.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        if (ImGui::SmallButton("Remove")) {
            group.via.erase(group.via.begin() + static_cast<std::ptrdiff_t>(i));
            ImGui::PopID();
            break;
        }
        ImGui::SameLine();
        ImGui::Text("Stop %d", static_cast<int>(i) + 1);
        ImGui::PopID();
    }
    const units::UnitInfo* unit = units::find(group.unit);
    if (unit && unit->place == units::Place::land && !group.allow_anywhere) {
        bool crosses = group.bridge > 0;
        if (ImGui::Checkbox("May cross small water", &crosses)) group.bridge = crosses ? 100.0f : 0.0f;
        ImGui::SetItemTooltip("Over a bridge");
        if (crosses) {
            ImGui::DragFloat(ui::field("Not wider than"), &group.bridge, 1.0f, 1.0f, 1000.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("In hundredths of a degree, like the length of a unit");
        }
        ImGui::BeginDisabled(group.after != AfterArrival::stand);
        ImGui::Checkbox("May go by ship", &group.by_ship);
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip(group.after == AfterArrival::stand ? "Where there is no way over land they drive to the coast, sail across, and drive on" : "Only a group that stops at its goal can do that");
        }
    }
    choose("Then", group.after, after_arrival_names);
}

// For jokes: a tank that swims.
void show_freedom(Group& group) {
    const units::UnitInfo* unit = units::find(group.unit);
    if (!unit || unit->place == units::Place::air) return;
    if (ImGui::Checkbox("May be anywhere", &group.allow_anywhere)) group.find_way = !group.allow_anywhere;
    ImGui::SetItemTooltip("Also in the water, or a ship on land. For jokes");
    if (group.allow_anywhere) ImGui::Checkbox(unit->place == units::Place::sea ? "But around land if they can" : "But around water if they can", &group.find_way);
}

void show_formation(Group& group) {
    choose("On the way", group.march, formation_names);
    if (group.after == AfterArrival::stand || group.after == AfterArrival::explode) {
        choose("At the goal", group.camp, formation_names);
    }
    ImGui::SliderFloat(ui::field("Spacing"), &group.spacing, 0.7f, 4.0f, "%.2f");
    if (group.after == AfterArrival::stand) {
        ImGui::Checkbox("Look ahead at the goal", &group.face_ahead);
        if (!group.face_ahead) ImGui::SliderFloat(ui::field("Look towards"), &group.facing, -180.0f, 180.0f, "%.0f deg");
    }
    const auto count = [&](const std::map<int, Value>& places) { return static_cast<int>(std::ranges::count_if(places, [&](const auto& one) { return one.first < group.count; })); };
    const int by_hand = count(group.from_places) + count(group.to_places);
    if (by_hand == 0) {
        ui::hint("Everyone finds their own place. Drag a numbered circle in the preview to choose it yourself.");
    } else {
        ImGui::Text("%d places set by hand", by_hand);
        if (ImGui::Button("Choose all places automatically")) {
            group.from_places.clear();
            group.to_places.clear();
        }
    }
}

void show_fight(Editor& editor, Group& group) {
    const units::UnitInfo* unit = units::find(group.unit);
    if (unit && unit->can_fire) {
        const Group* target = editor.scene.find_group(group.target);
        if (ImGui::BeginCombo(ui::field("Shoots at"), target ? target->name.c_str() : "(nobody)")) {
            if (ImGui::Selectable("(nobody)", !target)) group.target = 0;
            for (const Group& other : editor.scene.groups) {
                if (other.id == group.id) continue;
                ImGui::PushID(other.id);
                if (ImGui::Selectable(other.name.c_str(), other.id == group.target)) {
                    if (group.target == 0) {  // a first guess: they shoot when both are there
                        group.fight_start = std::max(group.arrive, other.arrive);
                        group.fight_end = group.fight_start + static_cast<std::int32_t>(4 * editor.scene.frames_per_second);
                    }
                    group.target = other.id;
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        if (group.target != 0) {
            ImGui::Checkbox("Show the damage", &group.numbers);
            ImGui::SetItemTooltip("Every hit shows a number, like in the game");
            double hit = group.hit;
            if (group.numbers && ui::big_number(ui::field("About, per hit"), hit)) group.hit = static_cast<float>(std::clamp(hit, 1.0, 1e36));
            if (ImGui::DragInt(ui::field("From frame"), &group.fight_start, 0.25f, 0, 100000)) group.fight_end = std::max(group.fight_end, group.fight_start + 1);
            if (ImGui::DragInt(ui::field("To frame"), &group.fight_end, 0.25f, 1, 100000)) group.fight_end = std::max(group.fight_end, group.fight_start + 1);
        }
    }
    const bool is_shot_at = std::ranges::any_of(editor.scene.groups, [&](const Group& other) { return other.target == group.id; });
    ImGui::BeginDisabled(!is_shot_at);
    ImGui::SliderInt(ui::field("Loses"), &group.losses, 0, group.count, "%d", ImGuiSliderFlags_AlwaysClamp);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip(is_shot_at ? "How many of its units are destroyed while it is shot at" : "Nobody shoots at this group yet");
    }
}

}  // namespace

AfterArrival usual_after_arrival(const std::string& unit) {
    if (unit == "Missile") return AfterArrival::explode;
    return unit == "Jet" || unit == "Bomber" ? AfterArrival::circle : AfterArrival::stand;
}

Group& add_group(Editor& editor, const units::UnitInfo& unit) {
    const std::string country = editor.map_choice.country.value_or("");
    Group& group = editor.scene.add_group(std::string(unit.name));
    const Camera camera = editor.scene.camera_at(editor.frame);
    group.count = unit.place == units::Place::air ? 3 : unit.place == units::Place::sea ? 4 : 6;
    group.country = country;
    group.color = {unit.color.fR, unit.color.fG, unit.color.fB, 1};
    const auto pixel = static_cast<float>(map_units / camera.zoom);
    set_usual_size(editor, group);
    group.after = usual_after_arrival(group.unit);
    group.depart = editor.whole_frame();
    group.arrive = group.depart + static_cast<std::int32_t>(3 * editor.scene.frames_per_second);
    const auto x = static_cast<float>(camera.x * map_units), y = static_cast<float>(camera.y * map_units);
    group.from = {x - static_cast<float>(editor.scene.width) * 0.3f * pixel, y};
    group.to = {x + static_cast<float>(editor.scene.width) * 0.25f * pixel, y};
    editor.go_to(editor.frame);
    editor.select(group.id);
    editor.placing = Placing::from;
    show_tab("Inspector");
    return group;
}

void show_group(Editor& editor, Group& group) {
    show_problem(editor, group.id);
    if (ui::section("Units")) show_units(editor, group);
    if (ui::section("Who rides them", false)) show_riders(editor, group);
    if (ui::section("Way")) {
        show_way(editor, group);
        show_freedom(group);
    }
    if (ui::section("Formation")) show_formation(group);
    if (ui::section("Fight")) show_fight(editor, group);
    if (ui::section("Linked in time")) {
        show_link(editor, {group.id}, "Leave with");
        if (group.target != 0) show_link(editor, {group.id, animation::Part::fight}, "Shoot with");
    }
    if (ui::section("Look", false)) {
        ImGui::Checkbox("Trails", &group.trails);
        ImGui::SetItemTooltip("Tracks, dust, foam or smoke behind them");
        ImGui::Checkbox("Flags", &group.flags);
        ImGui::SetItemTooltip("Of their country, above every unit");
        ImGui::Checkbox("Line along the way", &group.route);
    }
    if (!ui::section("In the film", false)) return;
    if (ImGui::DragInt(ui::field("Appears"), &group.start, 0.25f, 0, 100000) && group.end >= 0) group.end = std::max(group.end, group.start + 1);
    bool until_the_end = group.end < 0;
    if (ImGui::Checkbox("Stays until the film ends", &until_the_end)) group.end = until_the_end ? -1 : std::max(group.start + 1, editor.scene.length);
    if (!until_the_end && ImGui::DragInt(ui::field("Disappears"), &group.end, 0.25f, 1, 100000)) group.end = std::max(group.end, group.start + 1);
}
