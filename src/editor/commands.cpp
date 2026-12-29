#include "editor/commands.hpp"

#include <imgui_internal.h>  // who owns the Tab key

#include <algorithm>
#include <cctype>
#include <optional>
#include <utility>
#include <vector>

#include "editor/editor.hpp"
#include "editor/hotkeys.hpp"
#include "editor/ui.hpp"
#include "map.hpp"

// ---------------------------------------------------------------- the list

static bool has_things(const Editor& editor) { return !editor.selection().empty(); }
static bool has_object(const Editor& editor) { return editor.scene.find(editor.selected_object) != nullptr; }
static bool can_remove(const Editor& editor) { return has_things(editor) || editor.scene.find_campaign(editor.selected_object) || editor.timeline.focused; }
static bool can_copy(const Editor& editor) { return has_things(editor) || editor.timeline.focused; }
static bool can_paste(const Editor& editor) { return !editor.clipboard.empty() || editor.timeline.focused; }
static bool can_focus(const Editor& editor) { return has_things(editor) || editor.map_choice.country || editor.timeline.focused; }
static bool has_map(const Editor& editor) { return editor.assets.world && editor.scene.map.shown; }

// The mouse decides where the new thing goes, if it is over the picture.
template <void (*add)(Editor&)>
static void add_at_mouse(Editor& editor) {
    editor.add_at = editor.mouse;
    add(editor);
    editor.add_at.reset();
}

static void step(Editor& editor, int frames) { editor.go_to(editor.whole_frame() + frames); }

static void escape(Editor& editor) {
    if (editor.timeline.drag != TimelineDrag::none) return;  // the timeline puts back what is being dragged
    if (editor.placing != Placing::none) {
        editor.placing = Placing::none;
        return;
    }
    if (std::exchange(editor.world_window.paint, false)) return;
    editor.select(0);
    editor.map_choice = {};
    editor.forget_selection();
}

// In the timeline these work on keys, everywhere else on objects and groups.
static void remove(Editor& editor) { if (!timeline_command(editor, TimelineCommand::remove)) remove_selected(editor); }
static void copy(Editor& editor) { if (!timeline_command(editor, TimelineCommand::copy)) copy_selected(editor); }
static void paste(Editor& editor) { if (!timeline_command(editor, TimelineCommand::paste)) paste_copied(editor, editor.mouse); }
static void cut(Editor& editor) {
    copy(editor);
    remove(editor);
}
static void all(Editor& editor) { if (!timeline_command(editor, TimelineCommand::select_all)) select_everything(editor); }
static void focus(Editor& editor) { if (!timeline_command(editor, TimelineCommand::focus)) focus_selected(editor); }

static constexpr const char *film = "Film and files", *edit = "Change", *look = "Look", *time_part = "Time", *add = "Add at the mouse";

static constexpr Command commands[]{
    {"search", "Search everything", film, ImGuiMod_Ctrl | ImGuiKey_K, [](Editor& e) { e.search_open = true; }, nullptr, false, true},
    {"new", "New project", film, 0, new_project},
    {"open", "Open...", film, ImGuiMod_Ctrl | ImGuiKey_O, ask_open, nullptr, false, true},
    {"save", "Save", film, ImGuiMod_Ctrl | ImGuiKey_S, save_project, nullptr, false, true},
    {"save_as", "Save as...", film, ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_S, ask_save_as, nullptr, false, true},
    {"export", "Export film...", film, ImGuiMod_Ctrl | ImGuiKey_E, ask_export, [](const Editor& e) { return !e.exporter.running(); }},
    {"settings", "Settings", film, 0, [](Editor& e) { e.settings_open = true; }},
    {"help", "Help", film, ImGuiKey_F1, [](Editor& e) { e.controls_open = !e.controls_open; }, nullptr, false, true},
    {"report", "Report an issue...", film, ImGuiKey_F8, start_report, nullptr, false, true},

    {"attack", "Plan an attack...", film, 0, [](Editor& e) { plan_campaign(e, {}, picked_countries(e), {}); }, has_map},

    {"undo", "Undo", edit, ImGuiMod_Ctrl | ImGuiKey_Z, undo, nullptr, true},
    {"redo", "Redo", edit, ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z, redo, nullptr, true},
    {"redo_2", "Redo (second key)", edit, ImGuiMod_Ctrl | ImGuiKey_Y, redo, nullptr, true},
    {"copy", "Copy", edit, ImGuiMod_Ctrl | ImGuiKey_C, copy, can_copy},
    {"cut", "Cut", edit, ImGuiMod_Ctrl | ImGuiKey_X, cut, can_copy},
    {"paste", "Paste", edit, ImGuiMod_Ctrl | ImGuiKey_V, paste, can_paste},
    {"duplicate", "Duplicate", edit, ImGuiMod_Ctrl | ImGuiKey_D, duplicate_selected, has_things},
    {"delete", "Delete", edit, ImGuiKey_Delete, remove, can_remove},
    {"select_all", "Select everything", edit, ImGuiMod_Ctrl | ImGuiKey_A, all},
    {"select_none", "Stop placing or painting, or select nothing", edit, ImGuiKey_Escape, escape},
    {"next_thing", "Select the next thing", edit, ImGuiKey_Tab, [](Editor& e) { select_next(e, 1); }, nullptr, true},
    {"last_thing", "Select the thing before", edit, ImGuiMod_Shift | ImGuiKey_Tab, [](Editor& e) { select_next(e, -1); }, nullptr, true},
    {"hide", "Hide or show", edit, ImGuiKey_H, hide_selected, has_things},
    {"lock", "Lock or unlock", edit, ImGuiKey_L, lock_selected, has_things},
    {"forward", "Bring forward", edit, ImGuiMod_Ctrl | ImGuiKey_RightBracket, [](Editor& e) { move_in_list(e, 1); }, has_object},
    {"backward", "Send backward", edit, ImGuiMod_Ctrl | ImGuiKey_LeftBracket, [](Editor& e) { move_in_list(e, -1); }, has_object},

    {"focus", "Look at what is selected", look, ImGuiKey_F, focus, can_focus},
    {"film_view", "Back to the film's camera", look, ImGuiMod_Shift | ImGuiKey_F, [](Editor& e) { e.free_view.reset(); }, [](const Editor& e) { return e.free_view.has_value(); }},
    {"world_view", "Look at the whole world", look, ImGuiKey_W, look_at_world, has_map},
    {"guides", "Show or hide the guides", look, 0, [](Editor& e) { e.show_guides = !e.show_guides; }},

    {"play", "Play or pause", time_part, ImGuiKey_Space, [](Editor& e) { if (e.playing) e.go_to(e.frame); else e.playing = true; }},
    {"frame_back", "One frame back", time_part, ImGuiKey_LeftArrow, [](Editor& e) { step(e, -1); }, nullptr, true},
    {"frame_on", "One frame further", time_part, ImGuiKey_RightArrow, [](Editor& e) { step(e, 1); }, nullptr, true},
    {"frames_back", "Ten frames back", time_part, ImGuiMod_Shift | ImGuiKey_LeftArrow, [](Editor& e) { step(e, -10); }, nullptr, true},
    {"frames_on", "Ten frames further", time_part, ImGuiMod_Shift | ImGuiKey_RightArrow, [](Editor& e) { step(e, 10); }, nullptr, true},
    {"key_back", "To the key before", time_part, ImGuiMod_Ctrl | ImGuiKey_LeftArrow, [](Editor& e) { jump_to_key(e, false); }, nullptr, true},
    {"key_on", "To the next key", time_part, ImGuiMod_Ctrl | ImGuiKey_RightArrow, [](Editor& e) { jump_to_key(e, true); }, nullptr, true},
    {"film_start", "To the start", time_part, ImGuiKey_Home, [](Editor& e) { e.go_to(0); }},
    {"film_end", "To the end", time_part, ImGuiKey_End, [](Editor& e) { e.go_to(e.scene.length); }},
    {"starts_here", "Appears at the playhead", time_part, ImGuiKey_LeftBracket, [](Editor& e) { set_times(e, true); }, has_things},
    {"ends_here", "Disappears at the playhead", time_part, ImGuiKey_RightBracket, [](Editor& e) { set_times(e, false); }, has_things},
    {"marker", "Set a marker", time_part, ImGuiKey_M, add_marker},
    {"time", "Insert time, or take some away...", time_part, 0, ask_time},

    {"add_text", "Text", add, ImGuiKey_T, add_at_mouse<add_text>},
    {"add_unit", "Unit", add, ImGuiKey_U, add_at_mouse<add_last_unit>},
    {"add_group", "Group of units", add, ImGuiKey_G, add_at_mouse<add_last_group>},
    {"add_path", "Path", add, ImGuiKey_P, add_at_mouse<add_path>},
    {"add_camera", "Camera", add, ImGuiKey_C, add_at_mouse<add_camera>, has_map},
    {"add_battle", "Battle card", add, ImGuiKey_B, add_at_mouse<add_battle>},
};

std::span<const Command> all_commands() { return commands; }

const Command& command(std::string_view id) {
    const auto found = std::ranges::find(commands, id, [](const Command& one) { return std::string_view(one.id); });
    IM_ASSERT(found != std::end(commands));
    return *found;
}

// ---------------------------------------------------------------- keys

ImGuiKeyChord key_of(const Editor& editor, const Command& command) {
    if (const auto changed = editor.settings.hotkeys.find(command.id); changed != editor.settings.hotkeys.end()) {
        if (const auto key = key_from(changed->second)) return *key;
    }
    return command.key;
}

const Command* command_with(const Editor& editor, ImGuiKeyChord key) {
    if (key == 0) return nullptr;
    const auto found = std::ranges::find_if(commands, [&](const Command& one) { return key_of(editor, one) == key; });
    return found == std::end(commands) ? nullptr : &*found;
}

void set_key(Editor& editor, const Command& command, ImGuiKeyChord key) {
    if (key == command.key) editor.settings.hotkeys.erase(command.id);
    else editor.settings.hotkeys[command.id] = key_text(key);
}

static void run(Editor& editor, const Command& command) {
    if (!command.usable || command.usable(editor)) command.run(editor);
}

void run_hotkeys(Editor& editor) {
    if (!editor.changing_hotkey.empty()) return;
    if (ImGui::GetTopMostPopupModal()) return;  // it is waiting for an answer
    const bool typing = ImGui::GetIO().WantTextInput;
    const bool menu = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
    if (menu && typing) return;
    if (menu && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        ImGui::ClosePopupsExceptModals();
        return;
    }
    // Tab is ours, and does not go to the next box of a window. Unless you are in one.
    if (!typing) ImGui::SetKeyOwner(ImGuiKey_Tab, ImGui::GetID("commands"));
    for (const Command& command : commands) {
        const ImGuiKeyChord key = key_of(editor, command);
        if (key == 0 || (typing && !command.while_typing)) continue;
        if (ImGui::IsKeyChordPressed(key, command.repeats ? ImGuiInputFlags_Repeat : ImGuiInputFlags_None)) {
            if (menu) ImGui::ClosePopupsExceptModals();  // the key of a line does the same as a click on it
            run(editor, command);
            return;  // it may have changed anything
        }
    }
}

bool command_item(Editor& editor, std::string_view id, const char* name) {
    const Command& one = command(id);
    if (!ImGui::MenuItem(name ? name : one.name, key_text(key_of(editor, one)).c_str(), false, !one.usable || one.usable(editor))) return false;
    one.run(editor);
    return true;
}

// ---------------------------------------------------------------- the search box

namespace {

struct Hit {
    std::string name, kind;
    const Command* command = nullptr;
    int thing = 0;     // an object or a group
    MapPick land{};    // or a place on the map
    int rank = 0;      // lower is better
};

std::string small(std::string text) {
    for (char& letter : text) letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
    return text;
}

std::vector<Hit> search(const Editor& editor, const std::string& words) {
    std::vector<Hit> hits;
    const std::string wanted = small(words);
    const auto look_at = [&](Hit hit) {
        const std::size_t at = small(hit.name).find(wanted);
        if (at == std::string::npos) return;
        hit.rank = at == 0 ? 0 : hit.name[at - 1] == ' ' ? 1 : 2;
        hits.push_back(std::move(hit));
    };
    for (const Command& command : commands) {
        if (command.usable && !command.usable(editor)) continue;
        if (std::string_view(command.id) == "search" || std::string_view(command.id) == "redo_2") continue;
        look_at({.name = std::string(command.part == add ? "Add: " : "") + command.name, .kind = key_text(key_of(editor, command)), .command = &command});
    }
    if (!wanted.empty()) {
        for (const animation::Object& object : editor.scene.objects) look_at({.name = object.name, .kind = "object", .thing = object.id});
        for (const animation::Group& group : editor.scene.groups) look_at({.name = group.name, .kind = "group", .thing = group.id});
        if (has_map(editor)) {
            const warera::World& world = *editor.assets.world;
            for (const warera::Country& country : world.countries) look_at({.name = country_film_name(world, editor.scene.map, country.id), .kind = "country", .land = {country.id, ""}});
            for (const warera::Region& region : world.regions) {
                look_at({.name = region.name, .kind = "region", .land = {editor.scene.map.owner_at(region.id, region.owner, editor.frame), region.id}});
            }
        }
    }
    // The closest name first: "Egypt" before "Egypt's tanks".
    if (!wanted.empty()) std::ranges::stable_sort(hits, {}, [](const Hit& hit) { return std::pair(hit.rank, hit.name.size()); });
    return hits;
}

void use(Editor& editor, const Hit& hit) {
    if (hit.command) {
        run(editor, *hit.command);
    } else if (hit.thing != 0) {
        editor.select(hit.thing);
        focus_selected(editor);
        show_tab("Inspector");
    } else {
        editor.select(0);
        editor.map_choice = {hit.land.country, hit.land.region, {}};
        focus_selected(editor);
        show_tab("Inspector");
    }
}

}  // namespace

void show_search(Editor& editor) {
    static char words[128];
    static int chosen = 0;
    if (std::exchange(editor.search_open, false)) {
        words[0] = 0;
        chosen = 0;
        ImGui::OpenPopup("search");
    }
    const ImVec2 middle = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(ImVec2(middle.x, middle.y * 0.45f), ImGuiCond_Appearing, ImVec2(0.5f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 32, 0));
    if (!ImGui::BeginPopup("search", ImGuiWindowFlags_NoMove)) return;
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputTextWithHint("##words", "What to do, or the name of something", words, sizeof(words))) chosen = 0;
    const std::vector<Hit> hits = search(editor, words);
    const int count = static_cast<int>(std::min<std::size_t>(hits.size(), 12));
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) ++chosen;
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) --chosen;
    chosen = std::clamp(chosen, 0, std::max(0, count - 1));
    const Hit* used = nullptr;
    for (int i = 0; i < count; ++i) {
        const Hit& hit = hits[static_cast<std::size_t>(i)];
        ImGui::PushID(i);
        const float kind = ImGui::CalcTextSize(hit.kind.c_str()).x, right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
        if (ImGui::Selectable(hit.name.c_str(), i == chosen, ImGuiSelectableFlags_AllowOverlap)) used = &hit;
        ImGui::SameLine(right - kind);
        ImGui::TextDisabled("%s", hit.kind.c_str());
        ImGui::PopID();
    }
    if (count == 0) ImGui::TextDisabled("Nothing has this name");
    if (count > 0 && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false))) used = &hits[static_cast<std::size_t>(chosen)];
    if (used || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    if (used) use(editor, *used);
}

// ---------------------------------------------------------------- help and settings

template <class Row>
static void for_each_part(Row&& row) {
    const char* part = nullptr;
    bool open = false;
    for (const Command& command : commands) {
        if (command.part != part) {
            if (open) ImGui::EndTable();
            part = command.part;
            ImGui::SeparatorText(part);
            open = ImGui::BeginTable(part, 2, ImGuiTableFlags_RowBg);
            if (open) {
                ImGui::TableSetupColumn("key", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 14);
                ImGui::TableSetupColumn("does", ImGuiTableColumnFlags_WidthStretch);
            }
        }
        if (open) row(command);
    }
    if (open) ImGui::EndTable();
}

void show_hotkey_help(const Editor& editor) {
    for_each_part([&](const Command& command) {
        const ImGuiKeyChord key = key_of(editor, command);
        if (key == 0) return;
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(key_text(key).c_str());
        ImGui::TableNextColumn();
        ImGui::TextDisabled("%s", command.name);
    });
}

// The key that is pressed right now, with Ctrl, Shift and Alt.
static std::optional<ImGuiKeyChord> pressed_key() {
    for (int key = ImGuiKey_NamedKey_BEGIN; key < ImGuiKey_GamepadStart; ++key) {
        if (key >= ImGuiKey_LeftCtrl && key <= ImGuiKey_RightSuper) continue;  // they wait for another one
        if (ImGui::IsKeyPressed(static_cast<ImGuiKey>(key), false)) return ImGui::GetIO().KeyMods | key;
    }
    return std::nullopt;
}

void show_hotkey_settings(Editor& editor) {
    static std::string problem;
    ui::hint("Click a key to change it, and press the new one. Backspace takes the key away, Escape leaves it as it was.");
    if (!problem.empty()) ui::problem(problem.c_str());
    ImGui::BeginChild("hotkeys", ImVec2(0, ImGui::GetFontSize() * 24));
    for_each_part([&](const Command& command) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::PushID(command.id);
        const bool changing = editor.changing_hotkey == command.id;
        const std::string now = key_text(key_of(editor, command));
        if (ImGui::Button(changing ? "Press a key..." : now.empty() ? "none" : now.c_str(), ImVec2(-FLT_MIN, 0))) {
            editor.changing_hotkey = command.id;
            problem.clear();
        } else if (changing) {
            if (const auto key = pressed_key()) {
                const ::Command* other = command_with(editor, *key);
                if (*key == ImGuiKey_Escape && command.key != ImGuiKey_Escape) {
                    // as it was
                } else if (*key == ImGuiKey_Backspace) {
                    set_key(editor, command, 0);
                } else if (other && other != &command) {
                    problem = key_text(*key) + " already does \"" + other->name + "\". Change that one first.";
                } else {
                    set_key(editor, command, *key);
                }
                editor.changing_hotkey.clear();
            }
        }
        ImGui::PopID();
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(command.name);
    });
    ImGui::EndChild();
    if (ImGui::Button("Put all keys back")) {
        editor.settings.hotkeys.clear();
        editor.changing_hotkey.clear();
        problem.clear();
    }
}
