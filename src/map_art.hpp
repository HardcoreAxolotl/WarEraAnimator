#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>

#include "include/core/SkFontMgr.h"
#include "include/core/SkImage.h"
#include "include/core/SkRect.h"
#include "include/core/SkTypeface.h"

// The font, the flags and the patterns of the map. Made once, and only read after that.
struct MapArt {
    sk_sp<SkTypeface> font;
    sk_sp<SkImage> flags;  // all of them in one picture. May be empty
    std::unordered_map<std::string, SkRect> flag_places;  // by country code

    // Pictures that repeat without a seam. The first two are clear with dark or white spots.
    sk_sp<SkImage> spots, clouds;
    sk_sp<SkImage> dots, stripes;
};

// `folder` is the project's assets folder. If a file is missing, the map is drawn without it.
std::shared_ptr<const MapArt> make_map_art(const SkFontMgr& fonts, const sk_sp<SkTypeface>& other_font,
                                           const std::filesystem::path& folder);
