#include "editor/settings.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <utility>

using json = nlohmann::ordered_json;

constexpr std::size_t most_recent = 8;

// The names in the file. A new switch only needs a line here, and one in settings_window.cpp.
static constexpr std::array<std::pair<const char*, bool animation::ViewOptions::*>, 9> view_names{{
    {"clouds", &animation::ViewOptions::clouds},
    {"night", &animation::ViewOptions::night},
    {"city_lights", &animation::ViewOptions::city_lights},
    {"trails", &animation::ViewOptions::trails},
    {"shaking", &animation::ViewOptions::shaking},
    {"buildings", &animation::ViewOptions::buildings},
    {"names", &animation::ViewOptions::names},
    {"sea_lines", &animation::ViewOptions::sea_lines},
    {"damage_numbers", &animation::ViewOptions::damage_numbers},
}};

void Settings::opened(const std::string& project) {
    std::erase(recent, project);
    recent.insert(recent.begin(), project);
    if (recent.size() > most_recent) recent.resize(most_recent);
}

std::string to_text(const Settings& settings) {
    json view;
    for (const auto& [name, member] : view_names) view[name] = settings.view.*member;
    const json out{{"view", view},
                   {"view_in_film", settings.view_in_film},
                   {"quality", settings.quality},
                   {"quality_playing", settings.quality_playing},
                   {"frames_per_second", settings.frames_per_second},
                   {"show_meter", settings.show_meter},
                   {"recent", settings.recent},
                   {"hotkeys", settings.hotkeys},
                   {"map_sizes", settings.map_sizes},
                   {"screen_sizes", settings.screen_sizes}};
    return out.dump(2, ' ', false, json::error_handler_t::replace) + "\n";
}

Settings settings_from(const std::string& text) {
    Settings settings;
    const json in = json::parse(text, nullptr, false);
    if (!in.is_object()) return settings;
    const auto read_bool = [](const json& from, const char* name, bool& to) {
        if (const auto found = from.find(name); found != from.end() && found->is_boolean()) to = found->get<bool>();
    };
    const auto read_number = [&](const char* name, int& to, int low, int high) {
        if (const auto found = in.find(name); found != in.end() && found->is_number()) to = static_cast<int>(std::clamp(found->get<double>(), static_cast<double>(low), static_cast<double>(high)));
    };
    if (const auto view = in.find("view"); view != in.end() && view->is_object()) {
        for (const auto& [name, member] : view_names) read_bool(*view, name, settings.view.*member);
    }
    read_bool(in, "view_in_film", settings.view_in_film);
    read_bool(in, "show_meter", settings.show_meter);
    read_number("quality", settings.quality, 1, 3);
    read_number("quality_playing", settings.quality_playing, 1, 3);
    read_number("frames_per_second", settings.frames_per_second, 0, 240);
    if (const auto recent = in.find("recent"); recent != in.end() && recent->is_array()) {
        for (const json& file : *recent) if (file.is_string() && settings.recent.size() < most_recent) settings.recent.push_back(file.get<std::string>());
    }
    if (const auto hotkeys = in.find("hotkeys"); hotkeys != in.end() && hotkeys->is_object()) {
        for (const auto& [name, key] : hotkeys->items()) if (key.is_string()) settings.hotkeys[name] = key.get<std::string>();
    }
    for (const auto& [name, sizes] : {std::pair("map_sizes", &settings.map_sizes), std::pair("screen_sizes", &settings.screen_sizes)}) {
        const auto found = in.find(name);
        if (found == in.end() || !found->is_object()) continue;
        for (const auto& [kind, size] : found->items()) {
            if (size.is_number() && size.get<double>() > 0) (*sizes)[kind] = static_cast<float>(std::clamp(size.get<double>(), static_cast<double>(smallest_size), static_cast<double>(biggest_size)));
        }
    }
    return settings;
}

Settings read_settings(const std::filesystem::path& file) {
    std::ifstream in(file);
    return settings_from(std::string(std::istreambuf_iterator<char>(in), {}));
}

void write_settings(const Settings& settings, const std::filesystem::path& file) {
    auto unfinished = file;
    unfinished += ".tmp";
    if (!(std::ofstream(unfinished) << to_text(settings) << std::flush)) return;
    std::error_code ignored;
    std::filesystem::rename(unfinished, file, ignored);
}
