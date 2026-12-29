#include "editor/ui.hpp"

#include <imgui_internal.h>  // the settings file

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>
#include <string>

#include "animation/battle.hpp"

namespace ui {

// ---------------------------------------------------------------- change the look here

constexpr float font_size = 17.0f;
constexpr ImVec4 rgb(int color, float alpha = 1.0f) {
    return {static_cast<float>(color >> 16 & 255) / 255, static_cast<float>(color >> 8 & 255) / 255, static_cast<float>(color & 255) / 255, alpha};
}
const ImVec4 accent = rgb(0x3B7DDD);
const ImVec4 warning = rgb(0xF2A65A);
constexpr ImVec4 accent_light = rgb(0x5593EA);
constexpr ImVec4 text = rgb(0xE8EAED), quiet_text = rgb(0x9AA1AC);
constexpr ImVec4 behind = rgb(0x121418);  // between the windows
constexpr ImVec4 window = rgb(0x1C1F25), popup = rgb(0x24282F);
constexpr ImVec4 box = rgb(0x2C313A), box_hovered = rgb(0x383E49), box_active = rgb(0x444B58);
constexpr ImVec4 line = rgb(0x363B45), box_line = rgb(0x4A515E);

static void set_look(ImGuiStyle& style) {
    style.WindowPadding = {12, 12};
    style.FramePadding = {9, 5};
    style.ItemSpacing = {9, 8};
    style.ItemInnerSpacing = {7, 5};
    style.CellPadding = {6, 5};
    style.IndentSpacing = 18;
    style.ScrollbarSize = 13;
    style.GrabMinSize = 11;
    style.WindowRounding = style.PopupRounding = 6;
    style.FrameRounding = style.GrabRounding = style.TabRounding = 4;
    style.WindowBorderSize = style.PopupBorderSize = 1;
    style.FrameBorderSize = 1;
    style.DockingSeparatorSize = 3;
    style.SeparatorTextPadding = {0, 6};
    style.SeparatorTextBorderSize = 1;
    style.WindowMenuButtonPosition = ImGuiDir_None;

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_Text] = text;
    colors[ImGuiCol_TextDisabled] = quiet_text;
    colors[ImGuiCol_WindowBg] = window;
    colors[ImGuiCol_PopupBg] = popup;
    colors[ImGuiCol_MenuBarBg] = behind;
    colors[ImGuiCol_DockingEmptyBg] = behind;
    colors[ImGuiCol_Border] = box_line;
    colors[ImGuiCol_Separator] = line;
    colors[ImGuiCol_FrameBg] = colors[ImGuiCol_Button] = box;
    colors[ImGuiCol_FrameBgHovered] = colors[ImGuiCol_ButtonHovered] = box_hovered;
    colors[ImGuiCol_FrameBgActive] = colors[ImGuiCol_ButtonActive] = box_active;
    colors[ImGuiCol_TitleBg] = colors[ImGuiCol_TitleBgActive] = colors[ImGuiCol_TitleBgCollapsed] = behind;
    colors[ImGuiCol_Tab] = colors[ImGuiCol_TabDimmed] = behind;
    colors[ImGuiCol_TabSelected] = colors[ImGuiCol_TabDimmedSelected] = window;
    colors[ImGuiCol_TabHovered] = box_hovered;
    colors[ImGuiCol_TabSelectedOverline] = accent;
    colors[ImGuiCol_TabDimmedSelectedOverline] = line;
    colors[ImGuiCol_Header] = ImVec4(accent.x, accent.y, accent.z, 0.38f);
    colors[ImGuiCol_HeaderHovered] = box_hovered;
    colors[ImGuiCol_HeaderActive] = box_active;
    colors[ImGuiCol_CheckMark] = ImVec4(1, 1, 1, 1);
    colors[ImGuiCol_CheckboxSelectedBg] = accent;
    colors[ImGuiCol_SliderGrab] = accent;
    colors[ImGuiCol_SliderGrabActive] = accent_light;
    colors[ImGuiCol_PlotHistogram] = accent;
    colors[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
    colors[ImGuiCol_ScrollbarGrab] = box_active;
    colors[ImGuiCol_SeparatorHovered] = colors[ImGuiCol_SeparatorActive] = accent;
    colors[ImGuiCol_TableRowBgAlt] = ImVec4(1, 1, 1, 0.03f);
}

// ---------------------------------------------------------------- size and layout

constexpr int newest_layout = 2;  // one higher when the first layout in main.cpp changes

static float chosen_size = 1.0f;
static float used_size = 0.0f;
static int layout = 0;

float size() { return chosen_size; }

void set_size(float size) {
    chosen_size = std::clamp(size, 0.7f, 2.5f);
    ImGui::MarkIniSettingsDirty();
}

void reset_layout() { layout = 0; }

bool wants_new_layout() {
    if (layout == newest_layout) return false;
    layout = newest_layout;
    ImGui::MarkIniSettingsDirty();
    return true;
}

void start(const char* font_file) {
    std::error_code ignored;
    if (std::filesystem::exists(font_file, ignored)) ImGui::GetIO().Fonts->AddFontFromFileTTF(font_file);

    ImGuiSettingsHandler handler;
    handler.TypeName = "Editor";
    handler.TypeHash = ImHashStr("Editor");
    handler.ReadOpenFn = [](ImGuiContext*, ImGuiSettingsHandler*, const char*) -> void* { return &chosen_size; };
    handler.ReadLineFn = [](ImGuiContext*, ImGuiSettingsHandler*, void*, const char* text) {
        float size = 0;
        if (std::sscanf(text, "Size=%f", &size) == 1) chosen_size = std::clamp(size, 0.7f, 2.5f);
        std::sscanf(text, "Layout=%d", &layout);
    };
    handler.WriteAllFn = [](ImGuiContext*, ImGuiSettingsHandler* self, ImGuiTextBuffer* out) {
        out->appendf("[%s][Interface]\nSize=%.2f\nLayout=%d\n\n", self->TypeName, chosen_size, layout);
    };
    ImGui::AddSettingsHandler(&handler);
}

void update(float screen_scale) {
    const float wanted = chosen_size * std::clamp(screen_scale, 1.0f, 3.0f);
    if (wanted == used_size) return;
    used_size = wanted;
    ImGuiStyle style;  // always from the original sizes: scaling twice would add up rounding
    ImGui::StyleColorsDark(&style);
    set_look(style);
    style.ScaleAllSizes(wanted);
    style.FontSizeBase = font_size;
    style.FontScaleMain = wanted;
    ImGui::GetStyle() = style;
}

// ---------------------------------------------------------------- pieces

const char* field(const char* name) {
    const float start = ImGui::GetCursorStartPos().x;
    const float width = ImGui::GetCursorPosX() - start + ImGui::GetContentRegionAvail().x;
    const float em = ImGui::GetFontSize();
    const float column = std::max(std::min(width * 0.42f, em * 11), std::min(em * 6, width * 0.5f));
    ImGui::AlignTextToFramePadding();
    ImGui::PushStyleColor(ImGuiCol_Text, ImLerp(quiet_text, text, 0.5f));
    ImGui::TextUnformatted(name);
    ImGui::PopStyleColor();
    ImGui::SameLine();
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), start + column));
    ImGui::SetNextItemWidth(-FLT_MIN);
    static std::string label;
    label = std::string("##") + name;
    return label.c_str();
}

bool section(const char* name, bool open_at_first) {
    if (ImGui::GetCurrentWindow()->SkipItems) return false;  // behind another tab: nothing is drawn, so nothing was closed
    static std::map<std::string, bool> open;
    bool& now = open.try_emplace(name, open_at_first).first->second;
    ImGui::Dummy({0, ImGui::GetStyle().ItemSpacing.y * 0.25f});
    ImGui::SetNextItemOpen(now);
    ImGui::PushStyleColor(ImGuiCol_Header, box);
    now = ImGui::CollapsingHeader(name);
    ImGui::PopStyleColor();
    return now;
}

static void wrapped(const char* text, const ImVec4& color) {
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

void hint(const char* text) { wrapped(text, quiet_text); }
void problem(const char* text) { wrapped(text, warning); }

void help(const char* text) {
    const float side = ImGui::GetFrameHeight();
    ImGui::PushID(text);
    ImGui::InvisibleButton("help", {side, side});
    ImGui::PopID();
    const ImVec2 low = ImGui::GetItemRectMin(), sign = ImGui::CalcTextSize("?");
    const ImU32 color = ImGui::GetColorU32(ImGui::IsItemHovered() ? ImGuiCol_Text : ImGuiCol_TextDisabled);
    ImGui::GetWindowDrawList()->AddCircle({low.x + side / 2, low.y + side / 2}, side * 0.36f, color, 0, 1.5f);
    ImGui::GetWindowDrawList()->AddText({low.x + (side - sign.x) / 2, low.y + (side - sign.y) / 2}, color, "?");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", text);
}

bool wide_button(const char* label) { return ImGui::Button(label, {-FLT_MIN, 0}); }

bool big_number(const char* label, double& number) {
    static ImGuiID typing = 0;  // the one with a text box now
    static char text[48];
    static bool starts = false;
    const ImGuiID id = ImGui::GetID(label);
    const float width = ImGui::CalcItemWidth();
    if (typing == id) {
        ImGui::SetNextItemWidth(width);
        if (starts) ImGui::SetKeyboardFocusHere();
        ImGui::PushID("typing");
        ImGui::InputText(label, text, sizeof text, ImGuiInputTextFlags_AutoSelectAll);
        ImGui::PopID();
        const bool done = !starts && !ImGui::IsItemActive();
        const bool changed = ImGui::IsItemDeactivatedAfterEdit();
        starts = false;
        if (done) typing = 0;
        const auto read = changed ? animation::read_number(text) : std::nullopt;
        if (!read || *read == number) return false;
        number = *read;
        return true;
    }
    ImGui::SetNextItemWidth(width);
    const std::string shown = animation::exact_number(number);  // a format without a % is shown as it is
    constexpr double least = 0, most = 1e60;
    double dragged = number;
    const bool moved = ImGui::DragScalar(label, ImGuiDataType_Double, &dragged, static_cast<float>(std::min(1e36, std::max(number * 0.005, 100.0))), &least, &most, shown.c_str(), ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput);
    if (ImGui::IsItemHovered() && (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) || (ImGui::GetIO().KeyCtrl && ImGui::IsMouseClicked(ImGuiMouseButton_Left)))) {
        typing = id;
        starts = true;
        std::snprintf(text, sizeof text, "%s", shown.c_str());
        ImGui::ClearActiveID();
        return false;
    }
    ImGui::SetItemTooltip("Drag it, or double-click to type, for example 4.125M or 3T");
    if (!moved) return false;
    // Four digits are enough: nobody wants 4.127319M.
    if (dragged > 0) {
        const double step = std::pow(10.0, std::floor(std::log10(dragged)) - 3);
        dragged = std::round(dragged / step) * step;
    }
    number = std::round(dragged);
    return true;
}

bool main_button(const char* label, ImVec2 size) {
    ImGui::PushStyleColor(ImGuiCol_Button, accent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, accent_light);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, accent_light);
    const bool clicked = ImGui::Button(label, size);
    ImGui::PopStyleColor(3);
    return clicked;
}

void color_dot(ImU32 color) {
    const float side = ImGui::GetFontSize();
    const ImVec2 low = ImGui::GetCursorScreenPos();
    const float middle = low.y + ImGui::GetCurrentWindow()->DC.CurrLineTextBaseOffset + side / 2;
    ImGui::GetWindowDrawList()->AddCircleFilled({low.x + side / 2, middle}, side * 0.33f, color);
    ImGui::Dummy({side, side});
    ImGui::SameLine();
}

bool icon_button(const char* id, Icon icon, const char* tooltip, bool important) {
    const float side = ImGui::GetFrameHeight();
    const ImVec2 size(side * (important ? 1.8f : 1.2f), side);
    ImGui::PushID(id);
    const bool clicked = important ? main_button("##icon", size) : ImGui::Button("##icon", size);
    ImGui::PopID();
    ImGui::SetItemTooltip("%s", tooltip);

    const ImVec2 low = ImGui::GetItemRectMin();
    const float x = low.x + size.x / 2, y = low.y + size.y / 2, r = side * 0.24f;
    const ImU32 color = ImGui::GetColorU32(ImGuiCol_Text);
    ImDrawList& draw = *ImGui::GetWindowDrawList();
    const auto bar = [&](float at) { draw.AddRectFilled({at - r * 0.18f, y - r}, {at + r * 0.18f, y + r}, color); };
    const auto arrow = [&](float way) {  // 1: to the right
        const ImVec2 back_low(x - way * r * 0.7f, y - r), back_high(x - way * r * 0.7f, y + r), tip(x + way * r * 0.9f, y);
        if (way > 0) draw.AddTriangleFilled(back_low, tip, back_high, color);
        else draw.AddTriangleFilled(back_low, back_high, tip, color);
    };
    switch (icon) {
        case Icon::play: arrow(1); break;
        case Icon::pause:
            draw.AddRectFilled({x - r * 0.8f, y - r}, {x - r * 0.2f, y + r}, color);
            draw.AddRectFilled({x + r * 0.2f, y - r}, {x + r * 0.8f, y + r}, color);
            break;
        case Icon::first: arrow(-1); bar(x - r * 1.1f); break;
        case Icon::last: arrow(1); bar(x + r * 1.1f); break;
        case Icon::previous:
        case Icon::next: {
            const float way = icon == Icon::next ? r * 0.45f : -r * 0.45f;
            const ImVec2 points[]{{x - way, y - r * 0.9f}, {x + way, y}, {x - way, y + r * 0.9f}};
            draw.AddPolyline(points, 3, color, std::max(1.5f, side * 0.08f));
            break;
        }
        case Icon::previous_key:
        case Icon::next_key: {
            const float way = icon == Icon::next_key ? 1.0f : -1.0f, side_x = x + way * r * 0.55f, k = r * 0.75f;
            const ImVec2 points[]{{x - way * r * 1.25f, y - r * 0.7f}, {x - way * r * 0.65f, y}, {x - way * r * 1.25f, y + r * 0.7f}};
            draw.AddPolyline(points, 3, color, std::max(1.5f, side * 0.08f));
            draw.AddQuadFilled({side_x, y - k}, {side_x + k, y}, {side_x, y + k}, {side_x - k, y}, color);
            break;
        }
    }
    return clicked;
}

}  // namespace ui
