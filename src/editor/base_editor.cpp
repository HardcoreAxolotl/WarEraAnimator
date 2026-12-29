// Military units on the board: their Inspector, sending units out of them, and paths that begin or end there.
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <ranges>
#include <string>

#include "animation/base.hpp"
#include "editor/editor.hpp"
#include "editor/ui.hpp"
#include "group_render.hpp"

using animation::Domain;
using animation::Group;
using animation::Object;
using animation::Shape;
using animation::Spot;

namespace {

constexpr int most_sent = 60;

bool is_base(const Object* object) { return object && object->shape == Shape::base; }

// Where ships of a base lie: the nearest place in the sea, but not farther than about one base away.
std::optional<Spot> shore_near(const Editor& editor, Spot place, float reach, float ship) {
    if (!has_ground(editor)) return std::nullopt;
    const animation::IsLand is_land = land_of(editor.assets);
    if (!is_land(place.x, place.y)) return place;
    std::optional<Spot> best;
    for (int ring = 1; ring <= 24 && !best; ++ring) {
        const float radius = reach * static_cast<float>(ring) / 24;
        for (int i = 0; i < 48; ++i) {
            const float angle = static_cast<float>(i) * 0.1309f;
            const animation::Footing footing{place.x + std::cos(angle) * radius, place.y + std::sin(angle) * radius, 0, ship, ship};
            if (!animation::can_stand(Domain::sea, is_land, footing)) continue;
            best = Spot{footing.x, footing.y};
            break;
        }
    }
    return best;
}

float reach_of(const Editor& editor, const Object& base) { return 0.85f * base.width * editor.scene.map.things; }

std::optional<Spot> shore_of(const Editor& editor, const Object& base, double frame, float ship) {
    const auto place = editor.scene.map_place(base, frame);
    return shore_near(editor, {place.x, place.y}, reach_of(editor, base) + ship, ship);
}

void set_people(Object& base, std::vector<animation::UnitMember> people) {
    base.army.people = std::move(people);
    base.player.members = static_cast<int>(base.army.people.size());
}

void show_members(Editor& editor, Object& base) {
    std::vector<animation::UnitMember>& people = base.army.people;
    if (people.empty()) ImGui::DragInt(ui::field("How many"), &base.player.members, 0.1f, 0, 200, "%d", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::Button(people.empty() ? "Make up names" : "Make up others")) {
        // In the game, every level of the dormitories has room for five.
        const int count = base.player.members > 0 ? base.player.members : 5 * std::clamp(base.army.dormitories, 1, 5);
        const int seed = base.id * 97 + (people.empty() ? 0 : 1 + static_cast<int>(people.front().damage) % 9973);
        set_people(base, animation::made_up_members(count, seed));
    }
    ImGui::SetItemTooltip("Members that do not exist, with levels and damage");
    ImGui::SameLine();
    if (ImGui::Button("Add one")) {
        people.push_back({.name = "Player " + std::to_string(people.size() + 1), .level = 1});
        base.player.members = static_cast<int>(people.size());
    }
    if (people.empty() || !ImGui::BeginTable("members", 6, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg)) return;
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Level", 0, ImGui::GetFontSize() * 2.2f);
    ImGui::TableSetupColumn("This week", 0, ImGui::GetFontSize() * 4.5f);
    ImGui::TableSetupColumn("Leads");
    ImGui::TableSetupColumn("Face");
    ImGui::TableSetupColumn("");
    ImGui::TableHeadersRow();
    std::optional<std::size_t> gone;
    for (std::size_t i = 0; i < people.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        animation::UnitMember& one = people[i];
        char name[96];
        std::snprintf(name, sizeof name, "%s", one.name.c_str());
        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::InputText("##name", name, sizeof name)) {
            change_riders(editor, {one.name, one.picture}, {name, one.picture});
            one.name = name;
        }
        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::DragInt("##level", &one.level, 0.1f, 1, 999, "%d", ImGuiSliderFlags_AlwaysClamp);
        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(-FLT_MIN);
        ui::big_number("##damage", one.damage);
        ImGui::TableNextColumn();
        ImGui::Checkbox("##leads", &one.commander);
        ImGui::TableNextColumn();
        if (ImGui::SmallButton(one.picture.empty() ? "..." : "ok")) ask_image(editor, base.id, static_cast<int>(i));
        ImGui::SetItemTooltip(one.picture.empty() ? "Choose a picture. It is shown when they ride a unit" : "Choose another picture");
        ImGui::TableNextColumn();
        if (ImGui::SmallButton("x")) gone = i;
        ImGui::PopID();
    }
    ImGui::EndTable();
    if (gone) {
        people.erase(people.begin() + static_cast<std::ptrdiff_t>(*gone));
        base.player.members = static_cast<int>(people.size());
    }
}

void show_sending(Editor& editor) {
    Sending& send = editor.sending;
    ImGui::DragInt(ui::field("In one wave"), &send.count, 0.1f, 1, most_sent, "%d", ImGuiSliderFlags_AlwaysClamp);
    ImGui::DragInt(ui::field("Waves"), &send.waves, 0.05f, 1, most_sent, "%d", ImGuiSliderFlags_AlwaysClamp);
    if (send.waves > 1) ImGui::DragFloat(ui::field("One every"), &send.seconds, 0.05f, 0.1f, 600, "%.1f seconds", ImGuiSliderFlags_AlwaysClamp);
    ImGui::Checkbox("Members ride them", &send.riders);
    ImGui::SetItemTooltip("One member of this military unit on each, with their picture and name");
    if (send.count * send.waves > most_sent) ui::hint(("Only " + std::to_string(most_sent) + " can be sent at once.").c_str());
}

// Everything that leaves this base or comes to it.
void show_traffic(Editor& editor, const Object& base) {
    int chosen = 0;
    const auto line = [&](int id, const std::string& name, int from, int to) {
        if (from != base.id && to != base.id) return;
        ImGui::PushID(id);
        if (ImGui::Selectable((std::string(from == base.id ? "Out: " : "In: ") + name).c_str())) chosen = id;
        ImGui::PopID();
    };
    for (const Object& object : editor.scene.objects) if (object.shape == Shape::path) line(object.id, object.name, object.path.from_base, object.path.to_base);
    for (const Group& group : editor.scene.groups) if (!editor.scene.path_of(group.follows)) line(group.id, group.name, group.from_base, group.to_base);
    if (chosen != 0) editor.select(chosen);
}

}  // namespace

const Object* base_at(const Editor& editor, SkPoint point) {
    for (const Object& object : editor.scene.objects | std::views::reverse) {
        if (object.shape != Shape::base || !object.exists_at(editor.frame) || !editor.scene.on_board(object)) continue;
        const auto inverse = world_matrix(editor.scene, object, editor.frame).invert();
        if (!inverse) continue;
        const SkPoint local = inverse->mapPoint(point);
        if (std::abs(local.x()) <= 0.5f * object.width && std::abs(local.y()) <= 0.42f * object.width) return &object;
    }
    return nullptr;
}

const Object* base_in(const Editor& editor, const std::string& region, const std::string& country) {
    if (!editor.assets.world) return nullptr;
    const int wanted = editor.assets.world->region_index(region);
    for (const Object& object : editor.scene.objects) {
        if (object.shape != Shape::base || object.hidden || object.player.country != country || !editor.scene.on_board(object)) continue;
        const auto place = editor.scene.map_place(object, editor.frame);
        if (editor.assets.world->region_at({place.x / animation::map_units, place.y / animation::map_units}) == wanted) return &object;
    }
    return nullptr;
}

bool is_at_coast(const Editor& editor, const Object& base) { return !has_ground(editor) || shore_of(editor, base, editor.frame, 60).has_value(); }

void update_bases(Editor& editor) {
    if (editor.handle.kind != HandleKind::none) return;  // the mouse decides where the end is now
    animation::connect_bases(editor.scene, body_of, [&](Spot base, float ship) {
        float reach = 0;  // of the biggest one: they all look for the sea in the same way
        for (const Object& object : editor.scene.objects) if (object.shape == Shape::base) reach = std::max(reach, reach_of(editor, object));
        const float length = ship * editor.scene.map.things;
        return shore_near(editor, base, reach + length, length);
    });
}

void attach_end(Editor& editor, int& end, int other_end, SkPoint point) {
    const Object* base = base_at(editor, point);
    const int before = std::exchange(end, base && base->id != other_end ? base->id : 0);
    if (end == before) return;
    if (end != 0) editor.message = "Connected to " + base->name + ". It goes along when the base moves";
    else if (before != 0) editor.message = "Not connected to the military unit any more";
}

void show_base_choice(Editor& editor, const char* label, int& id, const char* nobody) {
    const Object* chosen = editor.scene.find(id);
    if (!is_base(chosen) && !std::ranges::contains(editor.scene.objects, Shape::base, &Object::shape)) return;
    if (!ImGui::BeginCombo(ui::field(label), is_base(chosen) ? chosen->name.c_str() : nobody)) return;
    if (ImGui::Selectable(nobody, id == 0)) id = 0;
    for (const Object& object : editor.scene.objects) {
        if (object.shape != Shape::base || !editor.scene.on_board(object)) continue;
        ImGui::PushID(object.id);
        if (ImGui::Selectable(object.name.c_str(), object.id == id)) id = object.id;
        ImGui::PopID();
    }
    ImGui::EndCombo();
}

void show_waves(const Editor& editor, Group& group) {
    ImGui::SliderInt(ui::field("Waves"), &group.waves, 1, std::max(1, group.count), "%d", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip("They come out one after another. With more waves there are pauses in between");
    if (group.waves < 2) return;
    auto seconds = static_cast<float>(group.wave_gap / editor.scene.frames_per_second);
    if (ImGui::DragFloat(ui::field("One every"), &seconds, 0.05f, 0, 600, "%.1f seconds", ImGuiSliderFlags_AlwaysClamp)) group.wave_gap = static_cast<std::int32_t>(std::lround(seconds * editor.scene.frames_per_second));
}

void send_units(Editor& editor, int from, const units::UnitInfo& unit) {
    const Object* base = editor.scene.find(from);
    if (!is_base(base)) return;
    const Sending& send = editor.sending;
    editor.last_unit = std::string(unit.name);
    Group& group = add_group(editor, unit);
    group.name = std::string(unit.name) + (send.count * send.waves > 1 ? "s of " : " of ") + base->player.name;
    group.country = base->player.country;
    group.flags = !group.country.empty();
    group.waves = std::clamp(send.waves, 1, most_sent);
    group.count = std::clamp(send.count * group.waves, 1, most_sent);
    group.waves = std::min(group.waves, group.count);
    group.wave_gap = static_cast<std::int32_t>(std::lround(send.seconds * editor.scene.frames_per_second));
    group.from_base = from;
    if (send.riders) animation::seat_members(editor.scene, group, *base);
    group.arrive += (group.waves - 1) * group.wave_gap;
    if (group.arrive > editor.scene.length) {
        editor.scene.length = group.arrive;
        editor.message = "The film is longer now, so that all of them arrive";
    }
    editor.placing = Placing::to;
}

void send_path(Editor& editor, int from) {
    if (!is_base(editor.scene.find(from))) return;
    editor.adds_to_board = true;
    add_path(editor);
    Object& path = *editor.object();
    const auto place = editor.scene.map_place(*editor.scene.find(from), editor.frame);
    path.track(animation::Property::position).base = {place.x, place.y};
    path.path.points = {{}};
    path.path.from_base = from;
    path.name = "Path of " + editor.scene.find(from)->player.name;
}

void show_send_menu(Editor& editor, int id) {
    const Object* base = editor.scene.find(id);
    if (!is_base(base) || !editor.scene.on_board(*base)) return;
    if (ImGui::BeginMenu("Send units")) {
        ImGui::PushItemWidth(ImGui::GetFontSize() * 8);
        ImGui::Dummy({ImGui::GetFontSize() * 16, 0});
        show_sending(editor);
        ImGui::PopItemWidth();
        ImGui::Separator();
        const bool coast = is_at_coast(editor, *base);
        for (const units::UnitInfo& unit : units::all) {
            if (unit.name == "Explosion") continue;
            const bool possible = unit.place != units::Place::sea || coast;
            if (ImGui::MenuItem(std::string(unit.name).c_str(), nullptr, false, possible)) send_units(editor, id, unit);
            if (!possible && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("This base is not at the coast");
        }
        ImGui::EndMenu();
    }
    if (ImGui::MenuItem("Draw a path from here")) send_path(editor, id);
    if (!base->player.country.empty() && has_ground(editor) && ImGui::MenuItem("Attack from here...")) attack_from(editor, *base);
    ImGui::Separator();
}

void attack_from(Editor& editor, const Object& base) {
    const auto place = editor.scene.map_place(base, editor.frame);
    const int region = editor.assets.world->region_at({place.x / animation::map_units, place.y / animation::map_units});
    plan_campaign(editor, {base.player.country}, {}, {});
    if (region >= 0 && owner_now(editor, region) == base.player.country) editor.attack_window.settings.bases = {editor.assets.world->regions[static_cast<std::size_t>(region)].id};
    else editor.message = "This base does not stand in its own country, so the attack starts from the nearest border";
}

Object& add_base(Editor& editor, const warera::LoadedUnit* real) {
    editor.adds_to_board = true;
    const std::string country = editor.map_choice.country.value_or("");
    Object& base = add_object(editor, Shape::base, real ? real->card.name : "Military unit");
    if (real) {
        base.player = real->card;
        base.army = real->army;
    } else {
        base.player = {.id = "", .name = "Military unit", .picture = "", .country = country, .is_unit = true, .members = 15};
        base.army.headquarters = base.army.dormitories = 3;
    }
    base.track(animation::Property::color).base = {0.45f, 0.50f, 0.40f};  // without a country
    editor.go_to(editor.frame);
    editor.placing = Placing::object;
    return base;
}

void show_base(Editor& editor, Object& base) {
    animation::PlayerCard& card = base.player;
    if (ui::section("Military unit")) {
        const std::string before = card.name;
        input_text("Shown name", card.name);
        if (card.name != before && base.name == before) base.name = card.name;
        if (editor.assets.world) show_country_choice(editor, "Country", card.country, "Own color");
        if (ImGui::Button("Picture...")) ask_image(editor, base.id);
        if (!card.picture.empty()) {
            ImGui::SameLine();
            if (ImGui::Button("Without a picture")) card.picture.clear();
        }
        if (const auto error = editor.pictures.errors.find(card.picture); error != editor.pictures.errors.end()) {
            ui::problem(error->second.c_str());
            if (ImGui::SmallButton("Try again")) editor.pictures.errors.erase(error);
        }
        ImGui::SliderInt(ui::field("Headquarters"), &base.army.headquarters, 0, 5, "level %d", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SliderInt(ui::field("Dormitories"), &base.army.dormitories, 0, 5, "level %d", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("The base on the map grows with its buildings");
        ImGui::DragFloat(ui::field("Size"), &base.width, std::max(0.01f, base.width * 0.01f), 0.01f, 100000.0f, "%.4g", ImGuiSliderFlags_AlwaysClamp);
        ImGui::Checkbox("Name", &card.show_name);
        ImGui::SameLine();
        ImGui::Checkbox("Flag", &card.show_flag);
        ImGui::SameLine();
        ImGui::Checkbox("Members##number", &card.show_level);
        ImGui::Checkbox("Damage this week", &card.show_damage);
        if (card.show_damage) ui::big_number(ui::field("Damage"), card.weekly_damage);
        if (ImGui::Button("Load a real one...")) open_units_window(editor, base.id);
        ImGui::SetItemTooltip("With its name, picture, buildings and members. What it sends and where it is stays the same");
    }
    if (editor.scene.on_board(base) && ui::section("Send units")) {
        if (ImGui::BeginCombo(ui::field("Unit"), editor.last_unit.c_str())) {
            for (const units::UnitInfo& unit : units::all) {
                if (unit.name != "Explosion" && ImGui::Selectable(std::string(unit.name).c_str(), unit.name == editor.last_unit)) editor.last_unit = std::string(unit.name);
            }
            ImGui::EndCombo();
        }
        show_sending(editor);
        const units::UnitInfo* unit = units::find(editor.last_unit);
        const bool possible = unit && unit->name != "Explosion" && (unit->place != units::Place::sea || is_at_coast(editor, base));
        const int id = base.id;  // adding something can move all objects in memory
        ImGui::BeginDisabled(!possible);
        const bool send = ui::main_button("Send them...");
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("Then click in the preview where they go");
        ImGui::SameLine();
        const bool path = ImGui::Button("Draw a path from here");
        if (!possible) ui::hint("Ships need a base at the coast.");
        show_traffic(editor, base);
        if (send) return send_units(editor, id, *unit);
        if (path) return send_path(editor, id);
    }
    if (ui::section("Members", false)) show_members(editor, base);
    if (ui::section("Announcement", false)) {
        input_text("Text", base.army.announcement);
        ImGui::Checkbox("Show it above the base", &base.army.show_announcement);
        input_text("Type", base.army.type);
        ImGui::SetItemTooltip("Like in the game: State Army, or Private Mercenary");
    }
}
