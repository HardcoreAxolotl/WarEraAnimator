#include "editor/hotkeys.hpp"

#include <array>
#include <utility>

// Keys whose name in ImGui is not what people call them.
static constexpr std::array<std::pair<ImGuiKey, std::string_view>, 13> short_names{{
    {ImGuiKey_LeftArrow, "Left"}, {ImGuiKey_RightArrow, "Right"}, {ImGuiKey_UpArrow, "Up"}, {ImGuiKey_DownArrow, "Down"},
    {ImGuiKey_LeftBracket, "["}, {ImGuiKey_RightBracket, "]"}, {ImGuiKey_Comma, ","}, {ImGuiKey_Period, "."},
    {ImGuiKey_Slash, "/"}, {ImGuiKey_Semicolon, ";"}, {ImGuiKey_Minus, "-"}, {ImGuiKey_Equal, "="}, {ImGuiKey_Apostrophe, "'"},
}};
static constexpr std::array<std::pair<ImGuiKeyChord, std::string_view>, 4> mods{{
    {ImGuiMod_Ctrl, "Ctrl+"}, {ImGuiMod_Shift, "Shift+"}, {ImGuiMod_Alt, "Alt+"}, {ImGuiMod_Super, "Super+"},
}};

static std::string_view name_of(ImGuiKey key) {
    for (const auto& [one, name] : short_names) if (one == key) return name;
    return ImGui::GetKeyName(key);
}

std::string key_text(ImGuiKeyChord key) {
    if (key == 0) return "";
    std::string text;
    for (const auto& [mod, name] : mods) if (key & mod) text += name;
    return text += name_of(static_cast<ImGuiKey>(key & ~ImGuiMod_Mask_));
}

std::optional<ImGuiKeyChord> key_from(std::string_view text) {
    if (text.empty()) return 0;
    ImGuiKeyChord key = 0;
    for (const auto& [mod, name] : mods) {
        if (!text.starts_with(name)) continue;
        key |= mod;
        text.remove_prefix(name.size());
    }
    for (int one = ImGuiKey_NamedKey_BEGIN; one < ImGuiKey_GamepadStart; ++one) {
        if (name_of(static_cast<ImGuiKey>(one)) == text) return key | one;
    }
    return std::nullopt;
}
