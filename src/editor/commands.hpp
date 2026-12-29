#pragma once

#include <imgui.h>

#include <span>
#include <string>
#include <string_view>

struct Editor;

// Everything that can be done with one key, one line of a menu, or by its name in the search box. They all read the
// one list in commands.cpp, so they always agree. A new command only needs a line there.
struct Command {
    const char* id;    // in the settings file: never change it
    const char* name;  // what people read
    const char* part;  // the title it is under in the help
    ImGuiKeyChord key;  // the usual one. 0: none
    void (*run)(Editor&);
    bool (*usable)(const Editor&) = nullptr;  // empty: always
    bool repeats = false;                     // while the key is held down
    bool while_typing = false;                // also when a text box is active
};

std::span<const Command> all_commands();
const Command& command(std::string_view id);

ImGuiKeyChord key_of(const Editor& editor, const Command& command);
const Command* command_with(const Editor& editor, ImGuiKeyChord key);  // or nothing
void set_key(Editor& editor, const Command& command, ImGuiKeyChord key);

void run_hotkeys(Editor& editor);
bool command_item(Editor& editor, std::string_view id, const char* name = nullptr);  // a line of a menu
void show_search(Editor& editor);        // Ctrl+K
void show_hotkey_help(const Editor& editor);
void show_hotkey_settings(Editor& editor);
