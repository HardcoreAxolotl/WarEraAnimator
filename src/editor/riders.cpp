// The members of military units who ride tanks, jets and ships.
#include <imgui.h>

#include <algorithm>
#include <string>

#include "animation/base.hpp"
#include "editor/editor.hpp"
#include "editor/ui.hpp"

using animation::Group;
using animation::Object;
using animation::Rider;
using animation::Shape;

// The military unit whose members are offered: where the units come from, or go to, or the one that was chosen here.
static const Object* crew_base(Editor& editor, int path_id, int from, int to) {
    if (const Object* path = editor.scene.path_of(path_id)) from = path->path.from_base, to = path->path.to_base;
    for (const int id : {editor.crew_base, from, to}) if (const Object* base = editor.scene.find(id); base && base->shape == Shape::base) return base;
    const auto first = std::ranges::find(editor.scene.objects, Shape::base, &Object::shape);
    return first == editor.scene.objects.end() ? nullptr : &*first;
}

static void show_crew_base(Editor& editor, const Object& now) {
    if (std::ranges::count(editor.scene.objects, Shape::base, &Object::shape) < 2) return;
    if (!ImGui::BeginCombo(ui::field("Members of"), now.name.c_str())) return;
    for (const Object& object : editor.scene.objects) {
        if (object.shape != Shape::base) continue;
        ImGui::PushID(object.id);
        if (ImGui::Selectable(object.name.c_str(), object.id == now.id)) editor.crew_base = object.id;
        ImGui::PopID();
    }
    ImGui::EndCombo();
}

static bool choose_rider(const char* label, const Object* base, Rider& rider) {
    if (!ImGui::BeginCombo(label, rider.name.empty() ? "(nobody)" : rider.name.c_str())) return false;
    bool changed = false;
    if (ImGui::Selectable("(nobody)", rider.name.empty())) rider = {}, changed = true;
    if (base) {
        for (std::size_t i = 0; i < base->army.people.size(); ++i) {
            const animation::UnitMember& one = base->army.people[i];
            ImGui::PushID(static_cast<int>(i));
            if (!one.name.empty() && ImGui::Selectable(one.name.c_str(), one.name == rider.name)) rider = {one.name, one.picture}, changed = true;
            ImGui::PopID();
        }
    }
    ImGui::EndCombo();
    return changed;
}

static void show_failed_pictures(Editor& editor, const std::vector<Rider>& riders) {
    const auto failed = [&](const Rider& rider) { return !rider.picture.empty() && editor.pictures.errors.contains(rider.picture); };
    if (std::ranges::none_of(riders, failed)) return;
    ui::problem("Some pictures could not be loaded. The first letter of the name is shown instead.");
    if (ImGui::SmallButton("Load them again")) for (const Rider& rider : riders) editor.pictures.errors.erase(rider.picture);
}

void show_riders(Editor& editor, Group& group) {
    const Object* base = crew_base(editor, group.follows, group.from_base, group.to_base);
    if (!base && group.riders.empty()) return ui::hint("Put a military unit on the map first (Add > Military unit). Its members can ride these.");
    if (base) {
        show_crew_base(editor, *base);
        if (base->army.people.empty()) ui::hint("This military unit has no members yet. Add them in its Inspector, under Members.");
        ImGui::BeginDisabled(base->army.people.empty());
        if (ImGui::Button("Everyone gets in")) animation::seat_members(editor.scene, group, *base);
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("One member in every unit. First those who do not ride anything else yet");
        ImGui::SameLine();
    }
    ImGui::BeginDisabled(group.riders.empty());
    if (ImGui::Button("Everyone gets out")) group.riders.clear();
    ImGui::EndDisabled();
    ImGui::Checkbox("Show their names", &group.rider_names);
    show_failed_pictures(editor, group.riders);
    for (int i = 0; i < group.count; ++i) {
        ImGui::PushID(i);
        const auto place = static_cast<std::size_t>(i);
        Rider rider = place < group.riders.size() ? group.riders[place] : Rider{};
        if (choose_rider(ui::field((group.unit + " " + std::to_string(i + 1)).c_str()), base, rider)) {
            if (place >= group.riders.size()) group.riders.resize(place + 1);
            group.riders[place] = std::move(rider);
        }
        ImGui::PopID();
    }
}

void show_rider(Editor& editor, Object& object) {
    const Object* base = crew_base(editor, object.follows, 0, 0);
    if (!base && object.rider.name.empty()) return;
    if (base) show_crew_base(editor, *base);
    choose_rider(ui::field("Who rides it"), base, object.rider);
    ImGui::SetItemTooltip("A member of a military unit. Their picture is shown on top of it");
    if (object.rider.name.empty()) return;
    ImGui::Checkbox("Show their name", &object.rider_name);
    show_failed_pictures(editor, {object.rider});
}

void change_riders(Editor& editor, const Rider& before, const Rider& after) {
    if (before.name.empty() || before == after) return;
    for (Group& group : editor.scene.groups) std::ranges::replace(group.riders, before, after);
    for (Object& object : editor.scene.objects) if (object.rider == before) object.rider = after;
}
