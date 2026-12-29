// Keeps units where they belong: puts them back on good ground after a drag, and tells what is wrong in the film.
#include <imgui.h>

#include <algorithm>
#include <optional>
#include <utility>

#include "animation/rules.hpp"
#include "editor/editor.hpp"
#include "editor/ui.hpp"
#include "group_render.hpp"

using animation::Body;
using animation::Domain;
using animation::Footing;
using animation::Group;
using animation::Object;
using animation::Problem;
using animation::ProblemKind;
using animation::Property;
using animation::Shape;
using animation::Spot;
using animation::Value;

namespace {

// The ground that a single unit has to stand on. Nothing if it may be anywhere. On a path, the path decides.
std::optional<Body> rule_of(const Editor& editor, const Object& object) {
    if (!has_ground(editor) || object.shape != Shape::unit || object.allow_anywhere || object.follows != 0 || !editor.scene.on_board(object)) return std::nullopt;
    const Body body = body_of(object.unit);
    return body.domain == Domain::air ? std::nullopt : std::optional(body);
}

std::optional<Body> rule_of(const Editor& editor, const Group& group) {
    if (!has_ground(editor) || group.allow_anywhere) return std::nullopt;
    const Body body = body_of(group.unit);
    return body.domain == Domain::air ? std::nullopt : std::optional(body);
}

Footing footing(const Editor& editor, const Object& object, const Body& body, double frame) {
    const auto place = editor.scene.map_place(object, frame);
    const float length = object.width * place.scale * (object.parent == 0 ? editor.scene.map.things : 1.0f);
    return {place.x, place.y, place.heading, length, length * body.width};
}

// They turn before they stand still, so it has to be good in every direction.
Footing footing(const Editor& editor, const Group& group, const Value& place) {
    const float length = group.length * editor.scene.map.things;
    return {place[0], place[1], 0, length, length};
}

void settle(Editor& editor, Object& object, bool whole) {
    const std::optional<Body> body = rule_of(editor, object);
    if (!body) return;
    const animation::IsLand is_land = land_of(editor.assets);
    std::vector<std::int32_t> frames{editor.whole_frame()};
    if (whole) for (const animation::Key& key : object.track(Property::position).keys) frames.push_back(key.frame);
    for (const std::int32_t frame : frames) {
        const Footing unit = footing(editor, object, *body, frame);
        if (animation::can_stand(body->domain, is_land, unit)) continue;
        const std::optional<Spot> spot = animation::nearest_stand(body->domain, is_land, unit);
        const std::optional<SkMatrix> to_parent = parent_matrix(editor.scene, object, frame).invert();
        if (!spot || !to_parent) continue;
        const SkVector moved = SkMatrix::Concat(*to_parent, group_matrix(editor.scene, frame)).mapVector(spot->x - unit.x, spot->y - unit.y);
        animation::Track& position = object.track(Property::position);
        Value place = position.at(frame);
        place[0] += moved.x();
        place[1] += moved.y();
        position.set(frame, place);
        editor.message = object.name + (body->domain == Domain::land ? " cannot be in the water" : " cannot be on land") + ", so it went to the nearest good place. \"May be anywhere\" in the Inspector turns this off";
    }
}

void settle(Editor& editor, Group& group) {
    const std::optional<Body> body = rule_of(editor, group);
    if (!body) return;
    const animation::IsLand is_land = land_of(editor.assets);
    bool any = false;
    const auto moved = [&](const Value& place) {
        const Footing unit = footing(editor, group, place);
        const std::optional<Spot> spot = animation::nearest_stand(body->domain, is_land, unit);
        const SkVector move = spot ? SkVector{spot->x - unit.x, spot->y - unit.y} : SkVector{0, 0};
        any |= !move.isZero();
        return move;
    };
    if (!editor.scene.path_of(group.follows)) {
        if (group.from_base == 0) move_handle(group, {HandleKind::from, 0}, moved(group.from));  // a base stands where it wants
        if (group.to_base == 0) move_handle(group, {HandleKind::to, 0}, moved(group.to));
        for (std::size_t i = 0; i < group.via.size(); ++i) move_handle(group, {HandleKind::via, static_cast<int>(i)}, moved(group.via[i]));
    }
    for (auto& [member, place] : group.from_places) move_handle(group, {HandleKind::start_place, member}, moved(place));
    for (auto& [member, place] : group.to_places) move_handle(group, {HandleKind::goal_place, member}, moved(place));
    if (any) editor.message = group.name + (body->domain == Domain::land ? " cannot be in the water" : " cannot be on land") + ", so it went to the nearest good place. \"May be anywhere\" in the Inspector turns this off";
}

// The project is older than the rules. What is wrong in it was meant to be so, or at least it was seen.
void accept_old_film(Editor& editor) {
    const bool untouched = editor.scene == editor.saved_scene;
    animation::allow(editor.scene, find_problems(editor));
    if (!untouched) return;
    editor.saved_scene = editor.scene;
    editor.history = animation::History(editor.scene);
}

}  // namespace

bool has_ground(const Editor& editor) { return editor.assets.world && editor.scene.map.shown; }

std::vector<Problem> find_problems(const Editor& editor) {
    if (!has_ground(editor)) return {};
    return animation::problems(editor.scene, land_of(editor.assets), editor.assets.world->name, body_of);
}

void keep_on_ground(Editor& editor, int id, bool whole) {
    bool& all = editor.rules.moved[id];
    all |= whole;
}

void stand_well(Editor& editor, Group& group) {
    const std::string message = editor.message;
    settle(editor, group);
    editor.message = message;
}

void update_rules(Editor& editor) {
    Rules& rules = editor.rules;
    if (rules.old_film && editor.assets.world && editor.assets.world->name == std::filesystem::path(editor.scene.map.world).filename().string()) {
        rules.old_film = false;
        accept_old_film(editor);
    }
    if (ImGui::IsAnyMouseDown()) return;  // while something is dragged it may be anywhere
    for (const auto& [id, whole] : std::exchange(rules.moved, {})) {
        if (Object* object = editor.scene.find(id)) settle(editor, *object, whole);
        if (Group* group = editor.scene.find_group(id)) settle(editor, *group);
    }
    if (ImGui::IsAnyItemActive() || (rules.checked == editor.scene && rules.world == editor.assets.world)) return;
    rules.checked = editor.scene;
    rules.world = editor.assets.world;
    rules.problems = find_problems(editor);
}

void draw_bad_places(Editor& editor, ImVec2 corner, float scale) {
    if (!has_ground(editor)) return;
    const animation::IsLand is_land = land_of(editor.assets);
    const SkMatrix matrix = group_matrix(editor.scene, editor.frame);
    ImDrawList& draw = *ImGui::GetWindowDrawList();
    const auto look_at = [&](const Body& body, const Footing& unit) {
        if (animation::can_stand(body.domain, is_land, unit)) return;
        const SkPoint at = matrix.mapPoint({unit.x, unit.y});
        const ImVec2 middle(corner.x + at.x() * scale, corner.y + at.y() * scale);
        const float radius = std::max(14.0f, unit.length * 0.62f * matrix.getScaleX() * scale);
        draw.AddCircleFilled(middle, radius, IM_COL32(255, 60, 50, 90));
        draw.AddCircle(middle, radius, IM_COL32(255, 80, 70, 255), 0, 2.5f);
    };
    for (const auto& [id, whole] : editor.rules.moved) {
        if (const Object* object = editor.scene.find(id)) {
            if (const auto body = rule_of(editor, *object)) look_at(*body, footing(editor, *object, *body, editor.whole_frame()));
        }
        if (const Group* group = editor.scene.find_group(id)) {
            const auto body = rule_of(editor, *group);
            if (!body) continue;
            if (!editor.scene.path_of(group->follows)) {
                look_at(*body, footing(editor, *group, group->from));
                look_at(*body, footing(editor, *group, group->to));
                for (const Value& place : group->via) look_at(*body, footing(editor, *group, place));
            }
            for (const auto& [member, place] : group->from_places) look_at(*body, footing(editor, *group, place));
            for (const auto& [member, place] : group->to_places) look_at(*body, footing(editor, *group, place));
        }
    }
}

void fix_path(Editor& editor, int path) {
    if (animation::fix_path(editor.scene, path, land_of(editor.assets), body_of)) editor.message = "The path goes around it now";
    else editor.message = "There is no way around it for this path. Nothing has changed";
}

void show_problem(Editor& editor, int id) {
    const auto found = std::ranges::find(editor.rules.problems, id, &Problem::id);
    if (found == editor.rules.problems.end()) return;
    const Problem problem = *found;
    ImGui::PushID("problem");
    ui::problem((problem.text + ".").c_str());
    Object* object = editor.scene.find(id);
    Group* group = editor.scene.find_group(id);
    if (problem.kind == ProblemKind::on_its_path) {
        if (ImGui::Button("Fix the path")) fix_path(editor, problem.path);
        ImGui::SetItemTooltip("Puts new points around the wrong places");
        ImGui::SameLine();
    } else if (problem.kind == ProblemKind::cut_off && problem.domain == Domain::land) {
        if (group->after == animation::AfterArrival::stand && !group->by_ship) {
            if (ImGui::Button("Go by ship")) group->by_ship = true;
            ImGui::SetItemTooltip("They drive to the coast, sail across and drive on");
            ImGui::SameLine();
        } else if (group->by_ship) {
            ui::hint("Ships cannot get there either, or there is too little time.");
        }
    } else if (problem.kind == ProblemKind::wrong_ground && object) {
        if (ImGui::Button("Show me")) editor.go_to(problem.frame);
        ImGui::SetItemTooltip("Goes to the frame where it begins");
        ImGui::SameLine();
        if (object->follows == 0 && ImGui::Button("Move it")) {
            editor.go_to(problem.frame);
            keep_on_ground(editor, id, true);
        }
        ImGui::SetItemTooltip("To the nearest good place on this frame, and on all of its keys");
        ImGui::SameLine();
    }
    if (ImGui::Button("Allow it")) {
        if (object) object->allow_anywhere = true;
        if (group) group->allow_anywhere = true;
    }
    ImGui::SetItemTooltip("It may be anywhere from now on");
    ImGui::PopID();
}

void show_problem_list(Editor& editor) {
    const std::vector<Problem>& problems = editor.rules.problems;
    if (problems.empty()) return;
    ImGui::PushStyleColor(ImGuiCol_Text, ui::warning);
    const std::string title = problems.size() == 1 ? "1 thing is where it cannot be" : std::to_string(problems.size()) + " things are where they cannot be";
    if (ImGui::SmallButton(title.c_str())) ImGui::OpenPopup("problems");
    ImGui::PopStyleColor();
    if (!ImGui::BeginPopup("problems")) return;
    for (const Problem& problem : problems) {
        ImGui::PushID(problem.id);
        if (ImGui::Selectable(problem.text.c_str())) {
            editor.select(problem.id);
            editor.go_to(problem.frame);
            show_tab("Inspector");
        }
        ImGui::PopID();
    }
    ImGui::EndPopup();
}
