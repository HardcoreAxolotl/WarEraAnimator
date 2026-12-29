#pragma once

// The look of the editor, and the small pieces that all its windows are made of.
// Change the colors and distances at the top of ui.cpp.
#include <imgui.h>

namespace ui {

extern const ImVec4 accent;   // the main button, and whatever is selected
extern const ImVec4 warning;  // things that went wrong

void start(const char* font_file);  // once, after ImGui::CreateContext()
void update(float screen_scale);    // before every ImGui::NewFrame()

// For a window that floats above the others and never becomes one of the panels.
inline constexpr ImGuiWindowFlags floating = ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse;

// How big the interface is, 1 is normal. Remembered in imgui.ini.
float size();
void set_size(float size);

// True once: on the first start, after an update with a new layout, and after reset_layout().
bool wants_new_layout();
void reset_layout();

// Writes a name on the left and gives the rest of the line to the next widget. Returns the widget's own hidden
// label, so use it right in the call: ImGui::DragInt(ui::field("Leaves at"), &frame)
const char* field(const char* name);

// A big number like 4.125M. Drag it, or double-click it to type: "4.125M", "3T" and "4125000" all work.
bool big_number(const char* label, double& number);

// A part of a window that folds. The editor remembers which ones are open, also when something else is selected.
bool section(const char* name, bool open_at_first = true);

void hint(const char* text);     // a quiet explanation, over as many lines as it needs
void problem(const char* text);  // the same for something that went wrong
void help(const char* text);     // a "?" that explains more when the mouse is over it
bool wide_button(const char* label);  // as wide as the window
bool main_button(const char* label, ImVec2 size = {});  // the one thing you most likely want to do here
void color_dot(ImU32 color);          // in front of a name, on the same line

enum class Icon { play, pause, first, last, previous, next, previous_key, next_key };
bool icon_button(const char* id, Icon icon, const char* tooltip, bool important = false);

}  // namespace ui
