#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <cstdio>
#include <iterator>
#include <ranges>
#include <string>
#include <utility>

#include "editor/editor.hpp"
#include "editor/ui.hpp"
#include "map.hpp"
#include "units.hpp"

using namespace animation;

namespace {

// Measured in pixels or degrees, and not in parts of 1.
bool is_big(Property property) {
    return property == Property::position || property == Property::rotation || property == Property::aim;
}

// The diamond in front of a property. Full: there is a key on this frame. Returns true when clicked.
bool key_button(bool has_keys, bool key_here) {
    const float side = ImGui::GetFrameHeight();
    const bool clicked = ImGui::InvisibleButton("key", ImVec2(side, side));
    const ImVec2 low = ImGui::GetItemRectMin();
    const ImVec2 middle(low.x + side / 2, low.y + side / 2);
    const ImU32 color = ImGui::IsItemHovered() ? IM_COL32(255, 220, 160, 255)
                        : has_keys             ? IM_COL32(250, 180, 82, 255)
                                               : IM_COL32(120, 120, 130, 255);
    ImDrawList& draw = *ImGui::GetWindowDrawList();
    if (key_here) draw.AddNgonFilled(middle, side * 0.33f, color, 4);
    else draw.AddNgon(middle, side * 0.33f, color, 4, 1.5f);
    ImGui::SetItemTooltip(key_here ? "Remove the key on this frame" : "Add a key on this frame");
    return clicked;
}

bool edit_value(Property property, Value& value) {
    switch (property) {
        case Property::position: return ImGui::DragFloat2("##value", value.data(), 1.0f, 0, 0, "%.0f");
        case Property::scale: return ImGui::DragFloat2("##value", value.data(), 0.01f, 0, 0, "%.2f");
        case Property::rotation:
        case Property::aim: return ImGui::DragFloat("##value", value.data(), 1.0f, 0, 0, "%.0f deg");
        case Property::color: return ImGui::ColorEdit3("##value", value.data());
        default: return ImGui::SliderFloat("##value", value.data(), 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    }
}

void show_property(Editor& editor, Object& object, Property property) {
    Track& track = object.track(property);
    const std::int32_t frame = editor.whole_frame();
    ImGui::PushID(static_cast<int>(property));

    show_key_button(editor, track);
    ImGui::SameLine(0, ImGui::GetStyle().ItemInnerSpacing.x);
    Value value = track.at(editor.frame);
    ui::field(info(property).name);
    if (edit_value(property, value)) {
        editor.go_to(frame);
        track.set(frame, value);
    }

    if (track.keys.size() >= 2) {
        int after = static_cast<int>(track.after_last);
        const float indent = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x;
        ImGui::Indent(indent);
        if (ImGui::Combo(ui::field("then"), &after, after_last_names.data(), static_cast<int>(after_last_names.size()))) {
            track.after_last = static_cast<AfterLast>(after);
        }
        ImGui::SetItemTooltip("What happens after the last key");
        ImGui::Unindent(indent);
    }
    ImGui::PopID();
}

bool unit_has_rules(const Object& object) {
    const units::UnitInfo* unit = units::find(object.unit);
    return unit && unit->place != units::Place::air && object.on_map;
}

void show_shape(Editor& editor, Object& object) {
    if (object.shape == Shape::text) {
        input_text("Text", object.text);
        ImGui::DragFloat(ui::field("Size"), &object.height, 1.0f, 1.0f, 2000.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp);
    } else if (object.shape == Shape::unit) {
        if (ImGui::BeginCombo(ui::field("Unit"), object.unit.c_str())) {
            for (const units::UnitInfo& unit : units::all) {
                const std::string name(unit.name);
                if (ImGui::Selectable(name.c_str(), name == object.unit)) object.unit = name;
            }
            ImGui::EndCombo();
        }
        ImGui::DragFloat(ui::field("Length"), &object.width, std::max(0.01f, object.width * 0.01f), 0.01f, 100000.0f, "%.3g", ImGuiSliderFlags_AlwaysClamp);
        if (editor.assets.world) {
            std::string country;
            if (show_country_choice(editor, "##country", country, "Color of a country...") && !country.empty()) {
                const SkColor4f color = country_unit_color(*editor.assets.world, editor.scene.map, country);
                object.track(Property::color).set(editor.whole_frame(), {color.fR, color.fG, color.fB});
            }
        }
        if (unit_has_rules(object)) {
            ImGui::Checkbox("May be anywhere", &object.allow_anywhere);
            ImGui::SetItemTooltip("Also in the water, or a ship on land. For jokes");
        }
        show_rider(editor, object);
        ImGui::Checkbox("Trail", &object.trail);
        ImGui::SetItemTooltip("Tracks, dust, foam or smoke behind it while it moves");
    } else if (object.shape == Shape::image) {
        ImGui::TextWrapped("%s", object.image.empty() ? "No file" : std::filesystem::path(object.image).filename().string().c_str());
        if (const auto error = editor.pictures.errors.find(object.image); error != editor.pictures.errors.end()) {
            ui::problem(error->second.c_str());
            if (ImGui::SmallButton("Try again")) editor.pictures.errors.erase(error);
        }
        if (ui::wide_button("Choose a file...")) ask_image(editor, object.id);
        const float shape = object.height / std::max(object.width, 0.001f);
        if (ImGui::DragFloat(ui::field("Width"), &object.width, std::max(0.01f, object.width * 0.01f), 0.01f, 100000.0f, "%.4g", ImGuiSliderFlags_AlwaysClamp)) {
            object.height = object.width * shape;  // it keeps its shape
        }
        ImGui::DragFloat(ui::field("Height"), &object.height, std::max(0.01f, object.height * 0.01f), 0.01f, 100000.0f, "%.4g", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Only the height: stretches the image");
        ImGui::DragFloat(ui::field("Corners"), &object.corner, std::max(0.01f, object.width * 0.002f), 0.0f, 100000.0f, "%.3g", ImGuiSliderFlags_AlwaysClamp);
    } else if (object.shape == Shape::player) {
        input_text("Shown name", object.player.name);
        if (const auto error = editor.pictures.errors.find(object.player.picture); error != editor.pictures.errors.end()) {
            ui::problem(error->second.c_str());
            if (ImGui::SmallButton("Try again")) editor.pictures.errors.erase(error);
        }
        ImGui::DragFloat(ui::field("Size"), &object.width, std::max(0.01f, object.width * 0.01f), 0.01f, 100000.0f, "%.4g", ImGuiSliderFlags_AlwaysClamp);
        ImGui::Checkbox("Name", &object.player.show_name);
        ImGui::Checkbox("Flag", &object.player.show_flag);
        ImGui::Checkbox(object.player.is_unit ? "Number of members" : "Level", &object.player.show_level);
        ImGui::Checkbox("Damage this week", &object.player.show_damage);
    } else {
        ImGui::DragFloat(ui::field("Width"), &object.width, 1.0f, 1.0f, 10000.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::DragFloat(ui::field("Height"), &object.height, 1.0f, 1.0f, 10000.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp);
    }
    if (object.shape == Shape::rectangle) {
        ImGui::DragFloat(ui::field("Corners"), &object.corner, 1.0f, 0.0f, 1000.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp);
    }
    if (object.shape != Shape::unit && object.shape != Shape::player && object.shape != Shape::path) {
        ImGui::DragFloat(ui::field("Outline"), &object.outline, 0.2f, 0.0f, 200.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        if (object.outline > 0.0f) ImGui::ColorEdit3(ui::field("Outline color"), object.outline_color.data());
    }
}

void show_times(Editor& editor, Object& object) {
    if (ImGui::DragInt(ui::field("Appears"), &object.start, 0.25f, 0, 100000)) {
        object.start = std::max(0, object.start);
        if (object.end >= 0) object.end = std::max(object.end, object.start + 1);
    }
    bool until_the_end = object.end < 0;
    if (ImGui::Checkbox("Stays until the film ends", &until_the_end)) {
        object.end = until_the_end ? -1 : std::max(object.start + 1, editor.scene.length);
    }
    if (!until_the_end && ImGui::DragInt(ui::field("Disappears"), &object.end, 0.25f, 1, 100000)) {
        object.end = std::max(object.end, object.start + 1);
    }
    show_link(editor, {object.id}, "Together with");
    if (object.shape == Shape::path) show_link(editor, {object.id, animation::Part::travel}, "Travel starts with");
}

// Which layer it is in, and what it moves along with.
void show_place(Editor& editor, Object& object) {
    const Object* path = editor.scene.path_of(object.follows);
    const Object* parent = editor.scene.find(object.parent);
    const bool board = editor.scene.on_board(object);
    int layer = board ? 0 : 1;
    ImGui::BeginDisabled(!editor.assets.world && !board);
    if (ImGui::Combo(ui::field("Layer"), &layer, "Board\0UI\0")) {
        editor.scene.set_layer(object, layer == 0, editor.frame);
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Board: stays at its place on the map, and grows when the camera comes near.\nUI: stays on the screen, above the board, and only grows with the size of the film");
    if (!board && !path && !parent) {
        static constexpr std::array corners{"Top left", "Top", "Top right", "Left", "Middle", "Right", "Bottom left", "Bottom", "Bottom right"};
        int corner = static_cast<int>(std::lround(object.anchor[1] * 2)) * 3 + static_cast<int>(std::lround(object.anchor[0] * 2));
        if (ImGui::Combo(ui::field("Measured from"), &corner, corners.data(), static_cast<int>(corners.size()))) {
            editor.scene.set_anchor(object, static_cast<float>(corner % 3) / 2, static_cast<float>(corner / 3) / 2);
        }
        ImGui::SetItemTooltip("It keeps its distance to this point when the film gets another size");
    }
    if (board && !parent && object.shape != Shape::path) {
        const double zoom = editor.scene.camera_at(editor.frame).zoom;
        bool steady = object.made_at_zoom > 0;
        if (ImGui::Checkbox("Stay readable when zooming", &steady)) {
            if (!steady) {
                const float size = steady_size(zoom, object.made_at_zoom);
                for (float* side : {&object.width, &object.height, &object.corner, &object.outline}) *side *= size;
            }
            object.made_at_zoom = steady ? static_cast<float>(zoom) : 0.0f;
        }
        ImGui::SetItemTooltip("It grows slower than the map, so it does not cover it when the camera comes near");
    }

    if (object.shape != Shape::path) {
        int chosen = -1;
        if (ImGui::BeginCombo(ui::field("Path"), path ? path->name.c_str() : "(none, just slides)")) {
            if (ImGui::Selectable("(none, just slides)", !path)) chosen = 0;
            for (const Object& other : editor.scene.objects) {
                if (!editor.scene.can_follow(object.id, other.id)) continue;
                ImGui::PushID(other.id);
                if (ImGui::Selectable(other.name.c_str(), other.id == object.follows)) chosen = other.id;
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("Without a path it slides from one position key to the next.\nMake a path with Objects > Add > Path");
        if (chosen == 0) editor.scene.follow(object, 0, editor.frame);
        else if (chosen > 0 && chosen != object.follows) follow_path(editor, object, chosen);
        if (editor.scene.path_of(object.follows)) {
            ImGui::DragInt(ui::field("Frames behind"), &object.follow_delay, 0.25f, -100000, 100000);
            ImGui::DragFloat(ui::field("Beside it"), &object.follow_side, std::max(0.05f, object.width * 0.01f), 0, 0, "%.3g");
        }
    }
    ImGui::Checkbox("Face where it is going", &object.face_travel);
    ImGui::SetItemTooltip("Along its path or its position keys. Rotation is added to it");

    if (object.follows == 0) {
        int chosen = -1;
        if (ImGui::BeginCombo(ui::field("Moves with"), parent ? parent->name.c_str() : "(nothing)")) {
            if (ImGui::Selectable("(nothing)", !parent)) chosen = 0;
            for (const Object& other : editor.scene.objects) {
                if (!editor.scene.can_parent(object.id, other.id)) continue;
                ImGui::PushID(other.id);
                if (ImGui::Selectable(other.name.c_str(), other.id == object.parent)) chosen = other.id;
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        if (chosen >= 0 && chosen != object.parent) editor.scene.attach(object, chosen, editor.frame);
    }
}

void show_motions(Object& object) {
    if (ui::wide_button("+  Add motion")) object.motions.push_back({.amount = {30.0f, 0.0f}});

    for (std::size_t i = 0; i < object.motions.size();) {
        Motion& motion = object.motions[i];
        bool keep = true;
        ImGui::PushID(static_cast<int>(i));
        const std::string title = std::string(motion_names[static_cast<std::size_t>(motion.kind)]) + ": " +
                                  info(motion.property).name + "###motion";
        if (ImGui::CollapsingHeader(title.c_str(), &keep)) {
            int kind = static_cast<int>(motion.kind);
            if (ImGui::Combo(ui::field("Kind"), &kind, motion_names.data(), static_cast<int>(motion_names.size()))) {
                motion.kind = static_cast<MotionKind>(kind);
            }
            if (ImGui::BeginCombo(ui::field("Property"), info(motion.property).name)) {
                for (std::size_t p = 0; p < property_count; ++p) {
                    const auto property = static_cast<Property>(p);
                    if (ImGui::Selectable(info(property).name, property == motion.property) &&
                        property != motion.property) {
                        motion.property = property;
                        // 30 is a fair amount of pixels or degrees, but far too much for a scale.
                        const bool big = is_big(property);
                        motion.amount = {};
                        std::fill_n(motion.amount.begin(), info(property).components, big ? 30.0f : 0.2f);
                    }
                }
                ImGui::EndCombo();
            }
            const bool big = is_big(motion.property);
            ImGui::DragScalarN(ui::field(motion.kind == MotionKind::drift ? "Per second" : "Amount"), ImGuiDataType_Float,
                               motion.amount.data(), info(motion.property).components, big ? 1.0f : 0.01f, nullptr,
                               nullptr, big ? "%.0f" : "%.2f");
            if (motion.kind != MotionKind::drift) {
                ImGui::DragFloat(ui::field("Speed"), &motion.speed, 0.02f, 0.0f, 60.0f, "%.2f per second",
                                 ImGuiSliderFlags_AlwaysClamp);
                ImGui::SliderFloat(ui::field(motion.kind == MotionKind::wiggle ? "Variation" : "Start at"), &motion.offset, 0.0f, 1.0f);
            }
        }
        ImGui::PopID();
        if (keep) ++i;
        else object.motions.erase(object.motions.begin() + static_cast<std::ptrdiff_t>(i));
    }
}

}  // namespace

void show_effects(Editor& editor, Object& object) {
    if (ui::wide_button("+  Add effect at the playhead")) ImGui::OpenPopup("effects");
    if (ImGui::BeginPopup("effects")) {
        const units::UnitInfo* unit = object.shape == Shape::unit ? units::find(object.unit) : nullptr;
        constexpr std::array role_names{"Entrances", "Exits", "Accents"};
        for (int role = 0; role < static_cast<int>(role_names.size()); ++role) {
            ImGui::SeparatorText(role_names[role]);
            for (int kind = 0; kind < static_cast<int>(EffectKind::count); ++kind) {
                const auto effect_kind = static_cast<EffectKind>(kind);
                if (static_cast<int>(info(effect_kind).role) != role) continue;
                if (effect_kind == EffectKind::fire && !(unit && unit->can_fire)) continue;
                if (ImGui::Selectable(info(effect_kind).name)) {
                    object.effects.push_back(make_effect(effect_kind, editor.whole_frame()));
                }
            }
        }
        ImGui::EndPopup();
    }

    for (auto effect = object.effects.begin(); effect != object.effects.end();) {
        const EffectInfo& effect_info = info(effect->kind);
        bool keep = true;
        ImGui::PushID(&*effect);
        if (ImGui::CollapsingHeader(effect_info.name, &keep)) {
            int range[2]{effect->start, effect->end};
            if (ImGui::DragInt2(ui::field("From, to"), range, 0.25f, 0, 100000)) {
                effect->start = std::max(0, range[0]);
                effect->end = std::max(effect->start + 1, range[1]);
            }
            int kind = static_cast<int>(effect->ease.kind);
            if (ImGui::Combo(ui::field("Easing"), &kind, ease_names.data(), static_cast<int>(ease_names.size()))) {
                effect->ease.kind = static_cast<EaseKind>(kind);
            }
            if (effect_info.amount_name) {
                ImGui::DragFloat(ui::field(effect_info.amount_name), &effect->amount, std::max(0.01f, effect_info.amount / 200.0f));
            }
            if (effect_info.has_direction) {
                ImGui::SliderFloat(ui::field("Direction"), &effect->direction, 0.0f, 360.0f, "%.0f deg");
                ImGui::SetItemTooltip("0 is the right side, 90 the bottom, 180 the left side, 270 the top");
            }
        }
        ImGui::PopID();
        if (keep) {
            ++effect;
        } else {
            effect = object.effects.erase(effect);
            editor.forget_selection();
        }
    }
}

bool input_text(const char* label, std::string& text) {
    std::array<char, 256> buffer{};
    std::snprintf(buffer.data(), buffer.size(), "%s", text.c_str());
    if (!ImGui::InputText(ui::field(label), buffer.data(), buffer.size())) return false;
    text = buffer.data();
    return true;
}

void show_key_button(Editor& editor, Track& track) {
    const std::int32_t frame = editor.whole_frame();
    const bool key_here = track.key_at(frame) != nullptr;
    if (!key_button(!track.keys.empty(), key_here)) return;
    editor.go_to(frame);
    if (key_here) {
        track.remove_key(frame);
        editor.forget_selection();
    } else {
        track.set_key(frame, track.at(frame));
    }
}

// One line of the list: a colored dot, the name, and on the right what it is.
static void show_list_item(Editor& editor, int id, const std::string& name, std::string kind, ImU32 color, bool hidden, bool locked) {
    if (locked) kind = "locked";
    if (hidden) kind = locked ? "hidden, locked" : "hidden";
    ImGui::PushID(id);
    ui::color_dot(color);
    const float left = ImGui::GetCursorPosX(), space = ImGui::GetContentRegionAvail().x;
    if (ImGui::Selectable("##item", editor.selected_object == id || editor.others.contains(id), ImGuiSelectableFlags_AllowOverlap)) {
        if (ImGui::GetIO().KeyCtrl) editor.toggle(id);
        else editor.select(id);
        show_tab("Inspector");
    }
    if (ImGui::BeginPopupContextItem("item menu")) {
        if (!editor.selection().contains(id)) editor.select(id);
        show_thing_menu(editor);
        ImGui::EndPopup();
    }
    const float kind_width = ImGui::CalcTextSize(kind.c_str()).x;
    ImGui::SameLine(left);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float room = space - kind_width - ImGui::GetStyle().ItemSpacing.x;
    ImGui::PushClipRect(at, ImVec2(at.x + std::max(room, 0.0f), at.y + ImGui::GetTextLineHeightWithSpacing()), true);
    if (hidden) ImGui::TextDisabled("%s", name.c_str());
    else ImGui::TextUnformatted(name.c_str());
    ImGui::PopClipRect();
    ImGui::SameLine(left + space - kind_width);
    ImGui::TextDisabled("%s", kind.c_str());
    ImGui::PopID();
}

static ImU32 list_color(const Editor& editor, const Object& object) {
    if (object.shape == Shape::camera) return camera_color(editor, object.id);
    if (object.shape == Shape::path) return IM_COL32(120, 200, 255, 255);
    if (object.shape == Shape::battle) return IM_COL32(222, 110, 84, 255);
    if (object.shape == Shape::base) return IM_COL32(160, 200, 120, 255);
    if (object.shape == Shape::image || object.shape == Shape::player) return IM_COL32(190, 150, 235, 255);
    const Value color = object.track(Property::color).at(editor.frame);
    return ImGui::ColorConvertFloat4ToU32({color[0], color[1], color[2], 1});
}

void show_objects(Editor& editor) {
    ImGui::Begin("Objects");
    // The front object is at the top of the list.
    const auto show_layer = [&](bool board) {
        bool empty = true;
        for (const Object& object : editor.scene.objects | std::views::reverse) {
            if (editor.scene.on_board(object) != board) continue;
            empty = false;
            const std::string kind = object.shape == Shape::unit ? object.unit : shape_names[static_cast<std::size_t>(object.shape)];
            show_list_item(editor, object.id, object.name, object.name == kind ? "" : kind, list_color(editor, object), object.hidden, object.locked);
        }
        return empty;
    };
    if (ui::section("Screen (UI)") && show_layer(false)) ui::hint("Titles and logos that stay on the screen.");
    if (ui::section("Board")) {
        show_layer(true);
        for (const Group& group : editor.scene.groups | std::views::reverse) {
            ImU32 color = ImGui::ColorConvertFloat4ToU32({group.color[0], group.color[1], group.color[2], 1});
            if (editor.assets.world && !group.country.empty()) color = country_unit_color(*editor.assets.world, editor.scene.map, group.country).toSkColor();
            if (editor.assets.world && !group.country.empty()) {  // Skia has red and blue the other way around
                color = (color & 0xFF00FF00u) | (color >> 16 & 0xFFu) | (color & 0xFFu) << 16;
            }
            show_list_item(editor, group.id, group.name, std::to_string(group.count) + " x " + group.unit, color, group.hidden, group.locked);
        }
    }
    if (!editor.scene.campaigns.empty() && ui::section("Attacks")) {
        for (const animation::Campaign& campaign : editor.scene.campaigns) show_list_item(editor, campaign.id, campaign.name, "", IM_COL32(236, 106, 94, 255), false, false);
    }
    ImGui::End();
    if (std::exchange(editor.removes_selected, false)) remove_selected(editor);  // not while the list is being drawn
}

// The name on top, and what you can do with the whole thing. False if it was deleted.
static bool show_title(Editor& editor, std::string& name, const char* fallback, const std::string& kind) {
    std::array<char, 256> buffer{};
    std::snprintf(buffer.data(), buffer.size(), "%s", name.c_str());
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.2f);
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputTextWithHint("##name", "Name", buffer.data(), buffer.size())) name = buffer.data();
    ImGui::PopFont();
    if (name.empty() && !ImGui::IsItemActive()) name = fallback;  // the timeline needs a label
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", kind.c_str());

    const ImGuiStyle& style = ImGui::GetStyle();
    const float width = ImGui::CalcTextSize("Duplicate").x + ImGui::CalcTextSize("Delete").x + style.FramePadding.x * 4 + style.ItemSpacing.x;
    ImGui::SameLine();
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - width));
    if (ImGui::Button("Duplicate")) {
        duplicate_selected(editor);
        return false;
    }
    ImGui::SetItemTooltip("Ctrl+D");
    ImGui::SameLine();
    if (ImGui::Button("Delete")) {
        remove_selected(editor);
        return false;
    }
    return true;
}

static void show_object_inspector(Editor& editor, Object& object) {
    const units::UnitInfo* unit = object.shape == Shape::unit ? units::find(object.unit) : nullptr;
    const char* kind = shape_names[static_cast<std::size_t>(object.shape)];
    const int id = object.id;
    if (!show_title(editor, object.name, "Object", kind)) return;
    show_problem(editor, object.id);
    if (object.shape == Shape::path) show_path(editor, object);
    else if (object.shape == Shape::battle) show_battle(editor, object);
    else if (object.shape == Shape::base) show_base(editor, object);
    else if (ui::section(object.shape == Shape::unit || object.shape == Shape::text || object.shape == Shape::image || object.shape == Shape::player ? kind : "Shape")) show_shape(editor, object);
    if (editor.selected_object != id) return;  // something was added, and the object may be somewhere else now
    show_usual_size(editor, object);

    if (ui::section("Animate")) {
        for (std::size_t i = 0; i < property_count; ++i) {
            const auto property = static_cast<Property>(i);
            if (property == Property::aim && !(unit && unit->has_turret)) continue;
            if (object.shape == Shape::battle && (property == Property::color || property == Property::reveal)) continue;  // it has none
            show_property(editor, object, property);
        }
        ui::hint("Click a diamond to add a key at the playhead.");
    }
    if (ui::section("Place and movement")) show_place(editor, object);
    ImGui::PushID("effects");
    if (ui::section("Effects")) show_effects(editor, object);
    ImGui::PopID();
    ImGui::PushID("motions");
    if (ui::section("Continuous motion", false)) show_motions(object);
    ImGui::PopID();
    if (ui::section("In the film")) show_times(editor, object);
}

// What can be done with all of them. The names are buttons: a click selects only that one.
static void show_several(Editor& editor, const std::set<int>& ids) {
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.2f);
    ImGui::Text("%d things", static_cast<int>(ids.size()));
    ImGui::PopFont();
    ui::hint("Drag one of them in the preview to move them all. Ctrl+click adds one, or takes it away.");
    ImGui::PushID("several");
    show_thing_menu(editor, false);
    ImGui::PopID();
    ImGui::SeparatorText("Selected");
    int chosen = 0;
    const auto line = [&](const auto& thing) {
        if (!ids.contains(thing.id)) return;
        ImGui::PushID(thing.id);
        if (ImGui::Selectable(thing.name.c_str())) chosen = thing.id;
        ImGui::PopID();
    };
    for (const Object& object : editor.scene.objects) line(object);
    for (const Group& group : editor.scene.groups) line(group);
    if (chosen != 0) editor.select(chosen);
}

static void show_several_lands(Editor& editor) {
    const std::vector<int> regions = picked_regions(editor);
    const std::vector<std::string> countries = picked_countries(editor);
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.2f);
    ImGui::Text("%d regions", static_cast<int>(regions.size()));
    ImGui::PopFont();
    ui::hint("Right-click one of them in the preview: the country of the others can attack it.");
    ImGui::SeparatorText("When changes happen");
    show_when(editor);
    std::string owner;
    if (show_country_choice(editor, "##all", owner, "Give all of it to...") && !owner.empty()) {
        for (const int region : regions) give_region(editor, editor.assets.world->regions[static_cast<std::size_t>(region)].id, owner);
    }
    if (countries.size() > 1 && ui::section("Between these countries")) {
        ImGui::TextDisabled("At this frame:");
        constexpr std::pair<const char*, Relation> all[]{{"War", Relation::war}, {"Alliance", Relation::ally}, {"Peace", Relation::neutral}};
        for (const auto& [name, relation] : all) {
            if (relation != Relation::war) ImGui::SameLine();
            if (!ImGui::Button(name)) continue;
            for (std::size_t a = 0; a < countries.size(); ++a) for (std::size_t b = a + 1; b < countries.size(); ++b) relate_now(editor, countries[a], countries[b], relation);
        }
    }
    ImGui::SeparatorText("Selected");
    for (const MapPick& pick : editor.map_choice.all()) {
        const int region = editor.assets.world->region_index(pick.region);
        ImGui::PushID((pick.country + "/" + pick.region).c_str());
        if (ImGui::SmallButton("x")) editor.map_choice.toggle(pick);
        ImGui::SetItemTooltip("Not this one");
        ImGui::SameLine();
        const std::string country = pick.country.empty() ? "no country" : country_film_name(*editor.assets.world, editor.scene.map, pick.country);
        ImGui::TextUnformatted(region < 0 ? country.c_str() : editor.assets.world->regions[static_cast<std::size_t>(region)].name.c_str());
        if (region >= 0) {
            ImGui::SameLine();
            ImGui::TextDisabled("%s", country.c_str());
        }
        ImGui::PopID();
    }
}

void show_inspector(Editor& editor) {
    ImGui::Begin("Inspector");
    if (const std::set<int> ids = editor.selection(); ids.size() > 1) {
        show_several(editor, ids);
    } else if (editor.assets.world && !editor.map_choice.others.empty()) {
        show_several_lands(editor);
    } else if (Object* object = editor.object()) {
        ImGui::PushID(object->id);  // or a text box would carry its text over to the next object
        if (object->shape != Shape::camera) show_object_inspector(editor, *object);
        else if (show_title(editor, object->name, "Camera", "Camera")) show_camera(editor, *object);
        ImGui::PopID();
    } else if (Group* group = editor.group()) {
        ImGui::PushID(group->id);
        if (show_title(editor, group->name, "Group", "Group")) show_group(editor, *group);
        ImGui::PopID();
    } else if (editor.campaign()) {
        ImGui::PushID(editor.selected_object);
        show_campaign(editor, editor.selected_object);
        ImGui::PopID();
    } else if (editor.assets.world && editor.map_choice.country) {
        ImGui::PushID((*editor.map_choice.country + editor.map_choice.region).c_str());
        show_map_choice(editor);
        ImGui::PopID();
    } else {
        ui::hint("Nothing is selected.\n\nClick something in the preview or in the list to change it. Click a country on the map to change its wars, land and color.");
        if (ui::section("Film")) show_film(editor);
    }
    ImGui::End();
}
