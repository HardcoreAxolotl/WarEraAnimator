#pragma once

#include <algorithm>
#include <map>
#include <string>
#include <string_view>

#include "include/core/SkColor.h"

// Every color and size of the map, measured on screenshots of the game (see refrences/).
// Change anything here and build again. Sizes are in pixels of a film that is 720 pixels high.
namespace map_look {

constexpr SkColor4f rgb(unsigned hex, float alpha = 1.0f) {
    return {static_cast<float>(hex >> 16 & 255) / 255.0f, static_cast<float>(hex >> 8 & 255) / 255.0f,
            static_cast<float>(hex & 255) / 255.0f, alpha};
}

// ---------------------------------------------------------------- countries

// The game's names for its colors, as they look on a country with the "normal" accent.
inline const std::map<std::string_view, SkColor4f> schemes{
    {"red", rgb(0x842F32)},     {"deepOrange", rgb(0x85402A)}, {"orange", rgb(0x7A4025)},     {"lightOrange", rgb(0x684721)},
    {"amber", rgb(0x644E1E)},   {"yellow", rgb(0x575A20)},     {"sand", rgb(0x625A3E)},       {"brown", rgb(0x5E402D)},
    {"olive", rgb(0x4E4D39)},   {"lime", rgb(0x4D6423)},       {"lightGreen", rgb(0x315C2D)}, {"green", rgb(0x275C39)},
    {"emerald", rgb(0x175F43)}, {"teal", rgb(0x19645A)},       {"cyan", rgb(0x195E66)},       {"lightBlue", rgb(0x165A88)},
    {"blue", rgb(0x274D9A)},    {"indigo", rgb(0x493E9C)},     {"violet", rgb(0x5F4082)},     {"purple", rgb(0x653477)},
    {"pink", rgb(0x743870)},    {"deepPink", rgb(0x842F45)},   {"gray", rgb(0x4E666F)},
};
constexpr SkColor4f no_country = rgb(0x4A4D54);
constexpr float light_accent = 1.16f;  // how much brighter
constexpr float dark_accent = 0.84f;

// ---------------------------------------------------------------- the sea

constexpr SkColor4f sea = rgb(0x0A142E);
constexpr SkColor4f grid = rgb(0x2F57B8, 0.30f);
constexpr SkColor4f sea_route = rgb(0x3F66C4, 0.38f);
constexpr float grid_step = 10.0f;  // degrees

// ---------------------------------------------------------------- the land

constexpr SkColor4f border = rgb(0x05070C);
constexpr float shade_strength = 0.13f;    // of each of the two dark steps along the edge of a country
constexpr float mottle_strength = 0.7f;    // of the dark spots
constexpr float pattern_strength = 0.36f;  // of the dots and the stripes
constexpr float dots_size = 7.0f;
constexpr float stripes_size = 9.0f;

// These grow when the camera comes closer, up to a limit. `zoom` is in pixels per degree.
inline float coast_width(double zoom) { return static_cast<float>(std::clamp(zoom * 0.12, 1.2, 4.5)); }
inline float country_border_width(double zoom) { return static_cast<float>(std::clamp(zoom * 0.05, 0.9, 2.4)); }
inline float region_border_width(double zoom) { return static_cast<float>(std::clamp(zoom * 0.03, 0.35, 1.1)); }
inline float shade_width(double zoom) { return static_cast<float>(std::clamp(zoom * 0.35, 1.5, 17.0)); }

// ---------------------------------------------------------------- the air

constexpr SkColor4f cloud = rgb(0xB4C0DC);
constexpr float cloud_strength = 0.30f;
constexpr float cloud_size = 130.0f;  // degrees until the pattern repeats
constexpr float cloud_speed = 0.8f;   // degrees per second
constexpr float dark_corners = 0.50f;

// ---------------------------------------------------------------- names and marks

constexpr float country_name_size = 17.0f;        // the biggest. Small countries get smaller names
constexpr float small_country_name_size = 11.5f;
constexpr float region_name_size = 12.0f;
constexpr float flag_height = 14.0f;
// Between these two zooms the names of countries make place for the names of regions.
constexpr double regions_from = 34.0, regions_full = 44.0;

constexpr SkColor4f battle = rgb(0xF0282C);
constexpr float battle_size = 12.0f;
constexpr float battle_card_width = 120;  // of the small cards above the battles
constexpr float badge_size = 12.0f;

}  // namespace map_look
