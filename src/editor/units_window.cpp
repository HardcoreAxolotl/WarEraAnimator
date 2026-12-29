// Finds the military units of the game, and puts them in the film with everyone who is in them.
#include <imgui.h>

#include <algorithm>
#include <array>
#include <string>
#include <utility>

#include "editor/editor.hpp"
#include "editor/ui.hpp"

using warera::RealUnit;

void open_units_window(Editor& editor, int replaces) {
    editor.units_window.open = true;
    editor.units_window.replaces = replaces;
}

void load_unit(Editor& editor, const std::string& id, int replaces, bool at_home) {
    UnitsWindow& window = editor.units_window;
    if (window.loading.running()) return;
    window.loading_for = replaces;
    window.at_home = at_home;
    editor.message = "Reading the military unit and its members...";
    window.loading.start([id] { return warera::load_unit(id); });
}

static void put_in_film(Editor& editor, const warera::LoadedUnit& unit) {
    const UnitsWindow& window = editor.units_window;
    if (animation::Object* base = editor.scene.find(window.loading_for); base && base->shape == animation::Shape::base) {
        const animation::PlayerCard before = std::exchange(base->player, unit.card);
        base->player.show_name = before.show_name;
        base->player.show_flag = before.show_flag;
        base->player.show_level = before.show_level;
        base->player.show_damage = before.show_damage;
        base->army = unit.army;
        if (base->name == before.name) base->name = unit.card.name;
        editor.message = base->name + " is loaded, with " + std::to_string(unit.army.people.size()) + " members";
        return;
    }
    animation::Object& base = add_base(editor, &unit);
    editor.message = "Click where it should be. Ask them before you publish their names and pictures";
    const int home = editor.assets.world ? editor.assets.world->region_index(unit.region) : -1;
    if (!window.at_home || home < 0) return;
    const SkPoint place = editor.assets.world->regions[static_cast<std::size_t>(home)].label;
    base.track(animation::Property::position).base = {place.x() * animation::map_units, place.y() * animation::map_units};
    editor.placing = Placing::none;
    focus_selected(editor);
    editor.message = base.name + " stands in " + editor.assets.world->regions[static_cast<std::size_t>(home)].name + ". Ask them before you publish their names and pictures";
}

static void show_member_search(Editor& editor) {
    UnitsWindow& window = editor.units_window;
    if (auto found = window.player_search.poll()) {
        window.players = std::move(*found);
        window.players_searched = true;
    }
    if (!window.filter.member.empty()) {
        ImGui::Text("With %s in it", window.member_name.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("Any member")) window.filter.member.clear();
        return;
    }
    const float button = ImGui::CalcTextSize("Find").x + ImGui::GetStyle().FramePadding.x * 2 + ImGui::GetStyle().ItemSpacing.x;
    const char* label = ui::field("A member");
    ImGui::SetNextItemWidth(-button);
    const bool enter = ImGui::InputTextWithHint(label, "Name of a player", window.player, sizeof window.player, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    ImGui::BeginDisabled(window.player_search.running() || window.player[0] == '\0');
    if ((ImGui::Button("Find") || enter) && window.player[0] != '\0') {
        window.players_searched = false;
        window.player_search.start([name = std::string(window.player)] { return warera::find_players(name); });
    }
    ImGui::EndDisabled();
    if (window.player_search.running()) ImGui::TextDisabled("Searching...");
    if (!window.player_search.error.empty()) ui::problem(window.player_search.error.c_str());
    if (!window.players_searched) return;
    if (window.players.empty()) ui::hint("Nobody found.");
    for (const warera::FoundPlayer& player : window.players) {
        ImGui::PushID(player.id.c_str());
        if (ImGui::Selectable((player.name + (player.unit.empty() ? "  (in no unit)" : "")).c_str(), false, player.unit.empty() ? ImGuiSelectableFlags_Disabled : 0)) {
            window.filter.member = player.id;
            window.member_name = player.name;
            window.players_searched = false;
            window.chosen = player.unit;
        }
        ImGui::PopID();
    }
}

void show_units_window(Editor& editor) {
    UnitsWindow& window = editor.units_window;
    if (const auto unit = window.loading.poll()) {
        put_in_film(editor, *unit);
        window.open = false;
    } else if (!window.loading.error.empty() && !window.open) {
        editor.message = "The military unit cannot be read: " + std::exchange(window.loading.error, "");
    }
    if (auto all = window.reading.poll()) window.all = std::move(*all);
    if (!window.open) return;
    if (window.all.empty() && !window.reading.running() && window.reading.error.empty()) window.reading.start([] { return warera::all_units(); });

    const float size = ImGui::GetFontSize();
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetWorkCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({size * 38, size * 34}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Military units", &window.open, ui::floating)) return ImGui::End();
    if (window.reading.running()) ImGui::TextDisabled("Reading all military units of the game. This takes a few seconds...");
    if (!window.reading.error.empty()) {
        ui::problem(window.reading.error.c_str());
        if (ImGui::Button("Try again")) window.reading.error.clear();
    }

    warera::UnitFilter& filter = window.filter;
    input_text("Name", filter.name);
    if (editor.assets.world) show_country_choice(editor, "Country", filter.country, "Any country");
    show_member_search(editor);
    ImGui::DragIntRange2(ui::field("Members"), &filter.fewest, &filter.most, 0.1f, 0, 100, "from %d", filter.most > 0 ? "to %d" : "any", ImGuiSliderFlags_AlwaysClamp);
    ImGui::DragInt(ui::field("Level"), &filter.level, 0.1f, 0, 1000, filter.level > 0 ? "%d or more" : "any", ImGuiSliderFlags_AlwaysClamp);
    ui::big_number(ui::field("Weekly damage"), filter.weekly);
    ImGui::SetItemTooltip("At least this much. Type 5M for five million");
    filter.weekly = std::max(0.0, filter.weekly);
    constexpr std::array orders{"Damage this week", "Damage in total", "Members", "Level", "Name"};
    int order = static_cast<int>(filter.order);
    if (ImGui::Combo(ui::field("Sorted by"), &order, orders.data(), static_cast<int>(orders.size()))) filter.order = static_cast<warera::UnitOrder>(order);

    const std::vector<std::size_t> found = warera::find_units(window.all, filter);
    if (!window.all.empty()) ImGui::TextDisabled("%d of %d units", static_cast<int>(found.size()), static_cast<int>(window.all.size()));
    const float buttons = ImGui::GetFrameHeightWithSpacing() + ImGui::GetTextLineHeightWithSpacing();
    if (ImGui::BeginTable("units", 5, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit, {0, std::max(size * 6, ImGui::GetContentRegionAvail().y - buttons)})) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Country");
        ImGui::TableSetupColumn("Members");
        ImGui::TableSetupColumn("Level");
        ImGui::TableSetupColumn("This week");
        ImGui::TableHeadersRow();
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(found.size()));
        while (clipper.Step()) {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                const RealUnit& unit = window.all[found[static_cast<std::size_t>(row)]];
                ImGui::PushID(unit.id.c_str());
                ImGui::TableNextColumn();
                if (ImGui::Selectable(unit.name.c_str(), window.chosen == unit.id, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {
                    window.chosen = unit.id;
                    if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) load_unit(editor, unit.id, window.replaces);
                }
                ImGui::TableNextColumn();
                const warera::Country* country = editor.assets.world ? editor.assets.world->country(unit.country) : nullptr;
                ImGui::TextUnformatted(country ? country->name.c_str() : "?");
                ImGui::TableNextColumn();
                ImGui::Text("%d", static_cast<int>(unit.members.size()));
                ImGui::TableNextColumn();
                ImGui::Text("%d", unit.level);
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(animation::short_number(unit.weekly).c_str());
                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }
    if (!window.loading.error.empty()) ui::problem(window.loading.error.c_str());
    else if (window.loading.running()) ImGui::TextDisabled("Reading its members...");
    else ImGui::TextDisabled("Ask them before you publish their names and pictures.");
    ImGui::BeginDisabled(window.chosen.empty() || window.loading.running());
    const bool replaces = editor.scene.find(window.replaces) != nullptr;
    if (ui::main_button(replaces ? "Load it into this base" : "Put it in the film")) load_unit(editor, window.chosen, window.replaces);
    if (!replaces) {
        ImGui::SetItemTooltip("Then click in the preview where it should be");
        ImGui::SameLine();
        if (ImGui::Button("In its own region")) load_unit(editor, window.chosen, 0, true);
    }
    ImGui::EndDisabled();
    ImGui::End();
}
