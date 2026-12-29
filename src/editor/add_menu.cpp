// Everything that can be put in a film, for the Add button, the right mouse button and the hotkeys.
#include <imgui.h>

#include <string>

#include "editor/editor.hpp"
#include "editor/ui.hpp"
#include "units.hpp"

using animation::Object;
using animation::Property;
using animation::Shape;

// The new thing goes to `add_at`, if that is known. A group or a path goes on asking for its other places.
static void place_new(Editor& editor) {
    if (!editor.add_at) return;
    if (editor.placing == Placing::none) editor.placing = Placing::object;
    place_click(editor, *editor.add_at);
    editor.add_at.reset();
}

void add_unit(Editor& editor, const units::UnitInfo& unit) {
    const std::string name(unit.name);
    editor.last_unit = name;
    Object& object = add_object(editor, Shape::unit, name);
    object.unit = name;
    set_usual_size(editor, object);
    object.track(Property::color).base = {unit.color.fR, unit.color.fG, unit.color.fB};
    object.trail = true;
    if (name == "Explosion") object.start = editor.whole_frame();  // it goes off when it appears
    place_new(editor);
}

static void add_group_of(Editor& editor, const units::UnitInfo& unit) {
    editor.last_unit = std::string(unit.name);
    add_group(editor, unit);
    place_new(editor);
}

static const units::UnitInfo& last_unit(const Editor& editor, bool group) {
    const units::UnitInfo* unit = units::find(editor.last_unit);
    return unit && !(group && unit->name == "Explosion") ? *unit : units::all.front();
}
void add_last_unit(Editor& editor) { add_unit(editor, last_unit(editor, false)); }
void add_last_group(Editor& editor) { add_group_of(editor, last_unit(editor, true)); }

void add_text(Editor& editor) {
    add_object(editor, Shape::text, "Text");
    place_new(editor);
}

void add_path(Editor& editor) {
    Object& path = add_object(editor, Shape::path, "Path");
    path.path.depart = editor.whole_frame();
    path.path.arrive = path.path.depart + static_cast<std::int32_t>(3 * editor.scene.frames_per_second);
    editor.go_to(editor.frame);
    editor.placing = Placing::path;
    place_new(editor);
}

void add_battle(Editor& editor) {
    animation::BattleCard card = make_battle(editor);  // before the new object is selected instead of the map
    Object& object = add_object(editor, Shape::battle, "Battle");
    object.battle = std::move(card);
    editor.go_to(editor.frame);
    editor.placing = Placing::object;
    place_new(editor);
}

static void add_made_up_base(Editor& editor) {
    add_base(editor);
    place_new(editor);
}

void show_add_menu(Editor& editor) {
    if (editor.assets.world && editor.scene.map.shown) {
        if (ImGui::RadioButton("On the board", editor.adds_to_board)) editor.adds_to_board = true;
        ImGui::SetItemTooltip("At a place on the map");
        ImGui::SameLine();
        if (ImGui::RadioButton("In the UI", !editor.adds_to_board)) editor.adds_to_board = false;
        ImGui::SetItemTooltip("On the screen, wherever the camera goes");
        ImGui::Separator();
    }
    if (ImGui::BeginMenu("Group of units")) {
        for (const units::UnitInfo& unit : units::all) {
            if (unit.name != "Explosion" && ImGui::MenuItem((std::string(unit.name) + " group").c_str())) add_group_of(editor, unit);
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Single unit")) {
        for (const units::UnitInfo& unit : units::all) if (ImGui::MenuItem(std::string(unit.name).c_str())) add_unit(editor, unit);
        ImGui::EndMenu();
    }
    if (editor.assets.world && editor.scene.map.shown) {
        if (ImGui::MenuItem("Military unit")) add_made_up_base(editor);
        ImGui::SetItemTooltip("A base on the map that units come out of. You make up who it is");
        if (ImGui::MenuItem("Military unit of the game...")) open_units_window(editor);
        ImGui::SetItemTooltip("Find a real one, by country, name, member, size or damage");
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Battle card")) add_battle(editor);
    ImGui::SetItemTooltip("Two countries that fight: their rounds, points and damage.\nSelect a region on the map first to make it about that one");
    if (ImGui::MenuItem("Text")) add_text(editor);
    if (ImGui::MenuItem("Image...")) ask_image(editor, 0);
    if (ImGui::MenuItem("Sound...")) ask_sound(editor);
    if (ImGui::MenuItem("Player, or a unit's picture...")) {
        editor.message = "Search a player or a unit, and then put them in the film";
        show_tab("Players");
    }
    if (ImGui::BeginMenu("Shape")) {
        for (const Shape shape : {Shape::rectangle, Shape::ellipse, Shape::triangle}) {
            const char* name = animation::shape_names[static_cast<std::size_t>(shape)];
            if (!ImGui::MenuItem(name)) continue;
            add_object(editor, shape, name);
            place_new(editor);
        }
        ImGui::EndMenu();
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Path")) add_path(editor);
    ImGui::SetItemTooltip("Click its points in the preview. Anything can follow it");
    if (editor.assets.world && ImGui::MenuItem("Camera")) add_camera(editor);
}

void show_add_button(Editor& editor, ImVec2 size) {
    if (ui::main_button("+  Add", size)) {
        editor.add_at.reset();
        ImGui::OpenPopup("add");
    }
    if (!ImGui::BeginPopup("add")) return;
    show_add_menu(editor);
    ImGui::EndPopup();
}
