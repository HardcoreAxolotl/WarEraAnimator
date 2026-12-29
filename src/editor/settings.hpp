#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "animation/view_options.hpp"

inline constexpr float smallest_size = 0.05f, biggest_size = 20;  // for map_sizes and screen_sizes

// What the editor remembers about you, and not about one film. It is in settings.json in the data folder.
struct Settings {
    animation::ViewOptions view;
    bool view_in_film = false;  // also leave those things out of the exported film
    int quality = 1;            // of the preview. 1: every pixel, 2: half as many in each direction, 3: a third
    int quality_playing = 1;
    int frames_per_second = 0;  // of the preview while playing. 0: as many as possible
    bool show_meter = false;    // how long one picture takes
    std::vector<std::string> recent;            // project files, the newest first
    std::map<std::string, std::string> hotkeys;  // only the changed ones: "focus" -> "Ctrl+F". Empty: no key

    // How big new things are, compared to the usual size. Only the changed ones: "Tank" -> 1.5
    std::map<std::string, float> map_sizes, screen_sizes;

    void opened(const std::string& project);  // puts it at the top of `recent`
    bool operator==(const Settings&) const = default;
};

// Whatever is missing or makes no sense gets its usual value, so an old or broken file never stops the editor.
Settings settings_from(const std::string& text);
std::string to_text(const Settings& settings);

Settings read_settings(const std::filesystem::path& file);
void write_settings(const Settings& settings, const std::filesystem::path& file);
