// The Inspector's graph of a battle: both sides get their end result, and two lines decide how.
#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "editor/editor.hpp"
#include "editor/ui.hpp"
#include "map.hpp"

using animation::BattleCard;
using animation::FlowPoint;

namespace {

constexpr std::array<ImU32, 2> colors{IM_COL32(96, 176, 255, 255), IM_COL32(255, 122, 98, 255)};  // the defender and the attacker

std::vector<FlowPoint>& flow_of(BattleCard& card, bool attacks) { return attacks ? card.attacker_flow : card.defender_flow; }

std::string side_name(const Editor& editor, const BattleCard& card, bool attacks) {
    const std::string& id = attacks ? card.attacker : card.defender;
    if (id.empty() || !editor.assets.world) return attacks ? "Attacker" : "Defender";
    return country_film_name(*editor.assets.world, editor.scene.map, id);
}

// From here on the lines are drawn by hand.
void start_flow(BattleCard& card) {
    std::array<std::vector<FlowPoint>, 2> usual{animation::usual_flow(card, false), animation::usual_flow(card, true)};
    for (const bool attacks : {false, true}) if (flow_of(card, attacks).size() < 2) flow_of(card, attacks) = std::move(usual[attacks ? 1 : 0]);
}

void show_graph(Editor& editor, animation::Object& object) {
    BattleCard& card = object.battle;
    auto& pick = editor.flow_pick;
    const std::array<double, 2> results{animation::result_of(card, false), animation::result_of(card, true)};
    const double most = std::max({1.0, results[0], results[1]});
    // What is shown before anything was drawn. A click makes it the real one.
    const std::array<std::vector<FlowPoint>, 2> shown{card.defender_flow.size() < 2 ? animation::usual_flow(card, false) : card.defender_flow,
                                                      card.attacker_flow.size() < 2 ? animation::usual_flow(card, true) : card.attacker_flow};

    const ImVec2 size(std::max(140.0f, ImGui::GetContentRegionAvail().x), ImGui::GetFontSize() * 11);
    const ImVec2 corner = ImGui::GetCursorScreenPos(), mouse = ImGui::GetIO().MousePos;
    constexpr float edge = 7;
    const auto to_screen = [&](double time, double damage) {
        return ImVec2(corner.x + edge + static_cast<float>(time) * (size.x - 2 * edge), corner.y + edge + static_cast<float>(1 - damage / most) * (size.y - 2 * edge));
    };
    const double mouse_time = std::clamp((mouse.x - corner.x - edge) / (size.x - 2 * edge), 0.0f, 1.0f);
    const double mouse_damage = std::clamp(1 - (mouse.y - corner.y - edge) / (size.y - 2 * edge), 0.0f, 1.0f) * most;

    ImGui::InvisibleButton("graph", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    const bool hovered = ImGui::IsItemHovered();
    int near = -1;
    bool near_attacks = false;
    float closest = 10.0f;
    for (const bool attacks : {pick.attacks, !pick.attacks}) {  // where both are, the chosen side is taken
        const auto side = static_cast<std::size_t>(attacks);
        for (std::size_t i = 0; i + 1 < shown[side].size(); ++i) {  // the last one is the end result
            const ImVec2 place = to_screen(shown[side][i].time, shown[side][i].part * results[side]);
            if (const float far = std::hypot(place.x - mouse.x, place.y - mouse.y); far < closest) {
                closest = far;
                near = static_cast<int>(i);
                near_attacks = attacks;
            }
        }
    }
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        if (near < 0 && mouse_time > 0.01 && mouse_time < 0.99) {  // a new point, on the line that is closer. It can be dragged at once
            const auto away = [&](std::size_t side) { return std::abs(animation::flow_at(shown[side], mouse_time) * results[side] - mouse_damage); };
            near_attacks = away(1) < away(0);
            start_flow(card);
            std::vector<FlowPoint>& flow = flow_of(card, near_attacks);
            const auto after = std::ranges::find_if(flow, [&](const FlowPoint& point) { return point.time > mouse_time; });
            near = static_cast<int>(after - flow.begin());
            flow.insert(after, {mouse_time, animation::flow_at(flow, mouse_time)});
        }
        pick = {object.id, near_attacks, near, near >= 0, shown[near_attacks ? 1 : 0]};
        if (flow_of(card, near_attacks).size() >= 2) pick.before = flow_of(card, near_attacks);  // with the new point
    } else if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && near > 0) {
        start_flow(card);
        std::vector<FlowPoint>& flow = flow_of(card, near_attacks);
        flow.erase(flow.begin() + near);
        pick = {};
    }
    if (!ImGui::IsItemActive() || !ImGui::IsMouseDown(ImGuiMouseButton_Left)) pick.dragged = false;
    if (pick.dragged && pick.object == object.id && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2)) {
        start_flow(card);
        std::vector<FlowPoint>& flow = flow_of(card, pick.attacks);
        const double result = results[pick.attacks ? 1 : 0];
        if (const auto i = static_cast<std::size_t>(pick.point); i + 1 < flow.size()) {
            // Damage is never taken back: the other points make place, and return when it is dragged back.
            if (pick.before.size() == flow.size()) flow = pick.before;
            if (i > 0) {
                const double from = flow[i - 1].time, to = flow[i + 1].time, gap = std::min(0.004, (to - from) / 3);
                flow[i].time = std::clamp(mouse_time, from + gap, to - gap);
            }
            if (result > 0) animation::set_part(flow, i, mouse_damage / result);
        }
    }

    ImDrawList& draw = *ImGui::GetWindowDrawList();
    const ImVec2 far_corner(corner.x + size.x, corner.y + size.y);
    draw.AddRectFilled(corner, far_corner, ImGui::GetColorU32(ImGuiCol_FrameBg), 4);
    draw.PushClipRect(corner, far_corner, true);
    for (std::size_t i = 1; i < card.rounds.size(); ++i) {
        const float x = to_screen(static_cast<double>(i) / static_cast<double>(card.rounds.size()), 0).x;
        draw.AddLine({x, corner.y}, {x, far_corner.y}, ImGui::GetColorU32(ImGuiCol_Border));
    }
    for (const bool attacks : {false, true}) {
        const auto side = static_cast<std::size_t>(attacks);
        const bool own = flow_of(card, attacks).size() >= 2;
        const std::vector<FlowPoint>& flow = own ? flow_of(card, attacks) : shown[side];
        constexpr int steps = 120;
        std::array<ImVec2, steps + 1> line;
        for (int i = 0; i <= steps; ++i) {
            const double time = static_cast<double>(i) / steps;
            line[static_cast<std::size_t>(i)] = to_screen(time, animation::flow_at(flow, time) * results[side]);
        }
        draw.AddPolyline(line.data(), steps + 1, colors[side], 2.0f);
        for (std::size_t i = 0; i < flow.size(); ++i) {
            const ImVec2 place = to_screen(flow[i].time, flow[i].part * results[side]);
            const bool chosen = pick.object == object.id && pick.attacks == attacks && pick.point == static_cast<int>(i);
            if (chosen) draw.AddCircleFilled(place, 7.0f, IM_COL32_WHITE);
            draw.AddCircleFilled(place, own ? 5.0f : 3.5f, colors[side]);
        }
        const std::string name = side_name(editor, card, attacks);
        draw.AddText({corner.x + 10, corner.y + 6 + static_cast<float>(side) * ImGui::GetTextLineHeight()}, colors[side], name.c_str());
    }
    if (editor.frame >= card.start && editor.frame <= card.end) {
        const float x = to_screen(animation::fight_time(card, editor.frame), 0).x;
        draw.AddLine({x, corner.y}, {x, far_corner.y}, IM_COL32(255, 90, 80, 220), 1.5f);
    }
    draw.PopClipRect();

    if (hovered || pick.dragged) {
        const double seconds = animation::frame_of_fight(card, mouse_time) / std::max(1.0, editor.scene.frames_per_second);
        std::array<std::string, 2> now;
        for (const bool attacks : {false, true}) {
            const auto side = static_cast<std::size_t>(attacks);
            const std::vector<FlowPoint>& flow = flow_of(card, attacks).size() >= 2 ? flow_of(card, attacks) : shown[side];
            now[side] = side_name(editor, card, attacks) + ": " + animation::exact_number(std::round(animation::flow_at(flow, mouse_time) * results[side]));
        }
        ImGui::SetTooltip("At %.1f s\n%s\n%s%s", seconds, now[0].c_str(), now[1].c_str(),
                          pick.dragged ? "" : "\n\nClick to add a point, drag to move it, right-click to remove it");
    }
}

// The chosen point in numbers.
void show_point(Editor& editor, animation::Object& object) {
    BattleCard& card = object.battle;
    const auto& pick = editor.flow_pick;
    std::vector<FlowPoint>& flow = flow_of(card, pick.attacks);
    const double result = animation::result_of(card, pick.attacks);
    if (pick.object != object.id || pick.point < 0 || pick.point + 1 >= static_cast<int>(flow.size())) {
        ui::hint("Click a point to type its damage.");
        return;
    }
    const auto i = static_cast<std::size_t>(pick.point);
    ImGui::PushStyleColor(ImGuiCol_Text, colors[pick.attacks ? 1 : 0]);
    ImGui::TextUnformatted((side_name(editor, card, pick.attacks) + ", point " + std::to_string(i + 1)).c_str());
    ImGui::PopStyleColor();
    if (i > 0) {
        int frame = static_cast<int>(std::lround(animation::frame_of_fight(card, flow[i].time)));
        if (ImGui::DragInt(ui::field("At frame"), &frame, 0.25f, card.start, card.end, "%d", ImGuiSliderFlags_AlwaysClamp)) {
            const double from = flow[i - 1].time, to = flow[i + 1].time, gap = std::min(0.004, (to - from) / 3);
            flow[i].time = std::clamp(animation::fight_time(card, frame), from + gap, to - gap);
        }
    }
    double damage = std::round(flow[i].part * result);
    if (ui::big_number(ui::field("Has done"), damage) && result > 0) animation::set_part(flow, i, damage / result);
}

}  // namespace

void show_battle_flow(Editor& editor, animation::Object& object) {
    BattleCard& card = object.battle;
    ImGui::PushID("flow");
    for (const bool attacks : {false, true}) {
        ImGui::PushID(attacks ? 1 : 0);
        double result = animation::result_of(card, attacks);
        if (ui::big_number(ui::field(side_name(editor, card, attacks).c_str()), result)) animation::set_result(card, attacks, result);
        ImGui::PopID();
    }
    ImGui::TextDisabled("How they get there");
    show_graph(editor, object);
    const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    bool first = true;
    const auto button = [&](const char* name, const char* help) {
        // On the next line when there is no place for it.
        const float width = ImGui::CalcTextSize(name).x + ImGui::GetStyle().FramePadding.x * 2;
        if (!first && ImGui::GetItemRectMax().x + 4 + width <= right) ImGui::SameLine(0, 4);
        first = false;
        const bool clicked = ImGui::SmallButton(name);
        ImGui::SetItemTooltip("%s", help);
        return clicked;
    };
    for (const animation::FlowPreset& preset : animation::flow_presets) {
        if (!button(preset.name.c_str(), preset.help.c_str())) continue;
        animation::use_flow(card, preset);
        editor.flow_pick = {};
    }
    const bool own = !card.defender_flow.empty() || !card.attacker_flow.empty();
    ImGui::BeginDisabled(!own);
    if (button("By itself", "Without your graph, as it was before")) {
        card.defender_flow.clear();
        card.attacker_flow.clear();
        editor.flow_pick = {};
    }
    ImGui::EndDisabled();
    if (own) show_point(editor, object);
    ImGui::PopID();
}
