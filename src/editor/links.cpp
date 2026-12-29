// What starts together with what, markers, and more or less time for the whole film. The rules are in animation/links.hpp.
#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "animation/links.hpp"
#include "editor/editor.hpp"
#include "editor/ui.hpp"
#include "map.hpp"

using animation::Moment;
using animation::Part;
using animation::Scene;
using animation::Thing;

namespace {

std::string seconds_text(const Editor& editor, double frames) {
    char text[32];
    std::snprintf(text, sizeof text, "%.2f s", frames / editor.scene.frames_per_second);
    return text;
}

std::string country_name(const Editor& editor, const std::string& country) {
    if (country.empty()) return "nobody";
    return editor.assets.world ? country_film_name(*editor.assets.world, editor.scene.map, country) : country;
}

std::string region_name(const Editor& editor, const std::string& region) {
    const int index = editor.assets.world ? editor.assets.world->region_index(region) : -1;
    return index < 0 ? "a region" : editor.assets.world->regions[static_cast<std::size_t>(index)].name;
}

struct Choice {
    Moment moment;
    std::int32_t frame = 0;
    std::string name;
};

// Everything that this thing could wait for, the closest first.
std::vector<Choice> choices_for(const Editor& editor, Thing thing) {
    const Scene& scene = editor.scene;
    std::vector<Choice> choices;
    const auto now = animation::span_of(scene, thing);
    if (!now) return choices;
    Scene without = scene;  // the link that it has now does not count
    animation::unlink(without, thing);
    const auto add = [&](Thing other) {
        const auto span = animation::span_of(scene, other);
        if (!span || (other != Thing{} && !animation::can_link(without, thing, {other}))) return;
        if (other != Thing{}) choices.push_back({{other}, span->start, moment_name(editor, {other})});
        if (span->end != span->start) choices.push_back({{other, true}, span->end, moment_name(editor, {other, true})});
    };
    const auto add_all = [&](const auto& things) { for (const auto& one : things) add({one.id}); };
    add({});
    add_all(scene.markers);
    add_all(scene.campaigns);
    add_all(scene.map.relations);
    add_all(scene.map.attacks);
    add_all(scene.map.captures);
    add_all(scene.sounds);
    add_all(scene.cuts);
    for (const animation::Group& group : scene.groups) for (const Part part : {Part::whole, Part::fight}) add({group.id, part});
    for (const animation::Object& object : scene.objects) for (const Part part : {Part::whole, Part::fight, Part::travel}) add({object.id, part});
    std::ranges::stable_sort(choices, {}, [&](const Choice& choice) { return std::abs(choice.frame - now->start); });
    return choices;
}

std::string small(std::string text) {
    for (char& letter : text) letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
    return text;
}

}  // namespace

std::string moment_name(const Editor& editor, Moment moment) {
    const Scene& scene = editor.scene;
    const auto [id, part] = moment.thing;
    const auto either = [&](const char* start, const char* end) { return std::string(moment.end ? end : start); };
    const auto with_id = [&](const auto& things) {
        const auto found = std::ranges::find_if(things, [&](const auto& one) { return one.id == id; });
        return found == things.end() ? nullptr : &*found;
    };
    if (id == 0) return either("The film starts", "The film ends");
    if (const auto* object = scene.find(id)) {
        if (part == Part::fight) return object->name + either(": its fight starts", ": its fight ends");
        if (part == Part::travel) return object->name + either(": the travel starts", ": the travel ends");
        return object->name + either(" appears", " disappears");
    }
    if (const auto* group = scene.find_group(id)) {
        return group->name + (part == Part::fight ? either(" start to shoot", " stop shooting") : either(" leave", " arrive"));
    }
    if (const auto* change = with_id(scene.map.relations)) {
        const std::string a = country_name(editor, change->a), b = country_name(editor, change->b);
        return change->relation == animation::Relation::war ? "War: " + a + " and " + b : change->relation == animation::Relation::ally ? "Alliance: " + a + " and " + b : "Peace: " + a + " and " + b;
    }
    if (const auto* capture = with_id(scene.map.captures)) return region_name(editor, capture->region) + either(" is captured by ", " is full of ") + country_name(editor, capture->owner);
    if (const auto* attack = with_id(scene.map.attacks)) return country_name(editor, attack->attacker) + either(" attacks ", " stops attacking ") + region_name(editor, attack->region);
    if (const auto* sound = with_id(scene.sounds)) return std::filesystem::path(sound->file).stem().string() + either(" starts", " ends");
    if (const auto* marker = with_id(scene.markers)) return marker->name;
    if (const auto* campaign = with_id(scene.campaigns)) return campaign->name + either("", ": the end");
    if (const auto* cut = with_id(scene.cuts)) {
        const auto* camera = scene.find(cut->camera);
        return "Camera: " + (camera ? camera->name : "") + (moment.end ? " (is there)" : "");
    }
    return "?";
}

std::string link_text(const Editor& editor, const animation::Link& link) {
    const std::string target = moment_name(editor, {{link.to, link.to_part}, link.to_end});
    if (link.offset == 0) return "Together with: " + target;
    return seconds_text(editor, std::abs(link.offset)) + (link.offset > 0 ? " after: " : " before: ") + target;
}

void show_link_choice(Editor& editor, Thing thing) {
    static char words[64];
    static std::vector<Choice> choices;  // made when the list opens: a film can have thousands of captures
    if (ImGui::IsWindowAppearing()) {
        words[0] = 0;
        choices = choices_for(editor, thing);
        ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 20);
    ImGui::InputTextWithHint("##words", "Starts together with...", words, sizeof words);
    int shown = 0;
    for (const Choice& choice : choices) {
        if (small(choice.name).find(small(words)) == std::string::npos) continue;
        if (++shown > 14) {
            ui::hint("There are more: type a part of the name.");
            break;
        }
        ImGui::PushID(&choice);
        if (ImGui::Selectable(choice.name.c_str(), false, ImGuiSelectableFlags_AllowOverlap)) {
            animation::link(editor.scene, thing, choice.moment);
            editor.message = "Linked: when one moves, the other goes along";
            ImGui::CloseCurrentPopup();
        }
        const std::string time = seconds_text(editor, choice.frame);
        ImGui::SameLine(ImGui::GetFontSize() * 20 - ImGui::CalcTextSize(time.c_str()).x);
        ImGui::TextDisabled("%s", time.c_str());
        ImGui::PopID();
    }
    if (shown == 0) ImGui::TextDisabled("Nothing to wait for");
}

void show_link(Editor& editor, Thing thing, const char* name) {
    if (!animation::span_of(editor.scene, thing)) return;
    if (const auto* group = editor.scene.find_group(thing.id); group && thing.part == Part::whole && editor.scene.path_of(group->follows)) {
        ui::hint("The path says when they leave. Link the path instead.");
        return;
    }
    ImGui::PushID(static_cast<int>(thing.part));
    ImGui::PushID(thing.id);
    const auto found = std::ranges::find_if(editor.scene.links, [&](const animation::Link& link) { return Thing{link.id, link.part} == thing; });
    const bool linked = found != editor.scene.links.end();
    const std::string now = linked ? moment_name(editor, {{found->to, found->to_part}, found->to_end}) : "(on its own)";
    if (ImGui::BeginCombo(ui::field(name), now.c_str(), ImGuiComboFlags_HeightLargest)) {
        show_link_choice(editor, thing);
        ImGui::EndCombo();
    } else if (linked) {
        ImGui::SetItemTooltip("%s", link_text(editor, *found).c_str());
        const double rate = editor.scene.frames_per_second;
        float seconds = static_cast<float>(found->offset / rate);
        if (ImGui::DragFloat(ui::field("Later by"), &seconds, 0.02f, -3000, 3000, "%.2f s")) found->offset = static_cast<std::int32_t>(std::lround(seconds * rate));
        ImGui::SetItemTooltip("Below zero: it starts before that");
        if (ImGui::SmallButton("Let go")) animation::unlink(editor.scene, thing);
        ImGui::SetItemTooltip("It stays where it is, and does not go along any more");
    }
    ImGui::PopID();
    ImGui::PopID();
}

void update_links(Editor& editor) {
    if (editor.timeline.drag == TimelineDrag::frames || editor.scene == editor.settled) return;  // the timeline does it by itself
    animation::settle_links(editor.scene, editor.settled);
    editor.settled = editor.scene;
}

// ---------------------------------------------------------------- markers

void add_marker(Editor& editor) {
    editor.go_to(editor.frame);
    const std::int32_t frame = editor.whole_frame();
    if (std::ranges::contains(editor.scene.markers, frame, &animation::Marker::frame)) return;
    editor.scene.markers.push_back({.frame = frame, .name = "Marker " + std::to_string(editor.scene.markers.size() + 1)});
    editor.scene.markers.back().id = editor.scene.next_id++;
    editor.timeline.selected = {&editor.scene.markers.back().frame};  // its name can be typed in the Easing window
    editor.message = "Marker set. Its name is in the window at the bottom right";
}

void show_marker(Editor& editor, animation::Marker& marker) {
    ImGui::PushID(marker.id);
    input_text("Name", marker.name);
    ImGui::ColorEdit3(ui::field("Color"), marker.color.data(), ImGuiColorEditFlags_NoInputs);
    if (ImGui::DragInt(ui::field("Frame"), &marker.frame, 0.25f, 0, 100000)) marker.frame = std::max(0, marker.frame);
    show_link(editor, {marker.id}, "Together with");
    ImGui::PopID();
    ui::hint("Only the editor shows markers. Other things jump to them, and can be linked to them.");
}

// ---------------------------------------------------------------- more or less time

void ask_time(Editor& editor) {
    editor.go_to(editor.frame);
    editor.time_open = true;
}

void show_time_window(Editor& editor) {
    if (editor.time_open) {
        editor.time_open = false;
        ImGui::OpenPopup("More or less time");
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, {0.5f, 0.5f});
    }
    if (!ImGui::BeginPopup("More or less time", ImGuiWindowFlags_NoMove)) return;
    const double rate = editor.scene.frames_per_second;
    ImGui::Text("The whole film, at %s", seconds_text(editor, editor.whole_frame()).c_str());
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
    ImGui::DragFloat("seconds", &editor.time_seconds, 0.05f, 0.05f, 600, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    const auto frames = std::max(1, static_cast<std::int32_t>(std::lround(editor.time_seconds * rate)));
    const auto done = [&](const char* message) {
        editor.settled = editor.scene;  // everything was moved already
        editor.forget_selection();
        editor.message = message;
        ImGui::CloseCurrentPopup();
    };
    if (ui::main_button("Insert it here")) {
        animation::insert_time(editor.scene, editor.whole_frame(), frames);
        done("Everything after the red line happens later now");
    }
    ImGui::SetItemTooltip("Everything after the red line happens later. What goes on at the red line takes longer");
    ImGui::SameLine();
    ImGui::BeginDisabled(editor.whole_frame() >= editor.scene.length || editor.scene.length <= 10);
    if (ImGui::Button("Take it away")) {
        animation::remove_time(editor.scene, editor.whole_frame(), frames);
        done("This part of the film is gone. Undo brings it back");
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Cuts out this much after the red line. What is only in there is removed");
    ImGui::EndPopup();
}
