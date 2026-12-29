#pragma once

#include <imgui.h>

#include <optional>
#include <string>
#include <string_view>

// "Ctrl+Shift+S" and back. Empty: no key at all.
std::string key_text(ImGuiKeyChord key);
std::optional<ImGuiKeyChord> key_from(std::string_view text);  // nothing if there is no such key
