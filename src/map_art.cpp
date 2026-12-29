#include "map_art.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <functional>

#include "include/codec/SkCodec.h"
#include "include/codec/SkPngDecoder.h"
#include "include/core/SkBitmap.h"
#include "include/core/SkData.h"
#include "map_look.hpp"

namespace {

float smooth(float from, float to, float value) {
    const float t = std::clamp((value - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// A number from 0 to 1 that is always the same for the same corner.
float corner(int x, int y, int seed) {
    std::uint32_t n = static_cast<std::uint32_t>(x) * 374761393u + static_cast<std::uint32_t>(y) * 668265263u +
                      static_cast<std::uint32_t>(seed) * 974634777u;
    n = (n ^ (n >> 13)) * 1274126177u;
    return static_cast<float>((n ^ (n >> 16)) & 0xFFFF) / 65535.0f;
}

// Soft random hills from 0 to 1: big ones, with smaller and smaller ones on top. x and y go from 0 to 1, and
// the right side fits onto the left side.
float hills(float x, float y, int cells, int layers, int seed) {
    float sum = 0.0f, strength = 0.5f, total = 0.0f;
    for (int layer = 0; layer < layers; ++layer, cells *= 2, strength *= 0.5f) {
        const float across = x * static_cast<float>(cells), down = y * static_cast<float>(cells);
        const int left = static_cast<int>(across), top = static_cast<int>(down);
        const float right_part = smooth(0, 1, across - static_cast<float>(left));
        const float low_part = smooth(0, 1, down - static_cast<float>(top));
        const auto at = [&](int dx, int dy) { return corner((left + dx) % cells, (top + dy) % cells, seed + layer); };
        sum += strength * std::lerp(std::lerp(at(0, 0), at(1, 0), right_part), std::lerp(at(0, 1), at(1, 1), right_part), low_part);
        total += strength;
    }
    return sum / total;
}

// One color, and how solid it is at every point.
sk_sp<SkImage> make_pattern(int size, const SkColor4f& color, const std::function<float(float, float)>& solid) {
    SkBitmap bitmap;
    bitmap.allocN32Pixels(size, size);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            SkColor4f point = color;
            point.fA = std::clamp(solid((static_cast<float>(x) + 0.5f) / static_cast<float>(size),
                                        (static_cast<float>(y) + 0.5f) / static_cast<float>(size)), 0.0f, 1.0f);
            *bitmap.getAddr32(x, y) = SkPreMultiplyColor(point.toSkColor());
        }
    }
    bitmap.setImmutable();
    return bitmap.asImage()->withDefaultMipmaps();
}

}  // namespace

std::shared_ptr<const MapArt> make_map_art(const SkFontMgr& fonts, const sk_sp<SkTypeface>& other_font,
                                           const std::filesystem::path& folder) {
    auto art = std::make_shared<MapArt>();
    art->font = fonts.makeFromFile((folder / "SairaSemiCondensed-SemiBold.ttf").c_str());
    if (!art->font) art->font = other_font;

    if (const sk_sp<SkData> file = SkData::MakeFromFileName((folder / "flags.png").c_str())) {
        SkCodec::Result result{};
        if (const auto codec = SkPngDecoder::Decode(file, &result)) art->flags = std::get<0>(codec->getImage());
    }
    if (art->flags) {
        art->flags = art->flags->withDefaultMipmaps();
        std::ifstream names(folder / "flags.txt");
        std::string code;
        for (int i = 0; std::getline(names, code); ++i) {
            // One pixel less on every side, or the neighbor's color comes through at the edge.
            art->flag_places[code] = SkRect::MakeXYWH(static_cast<float>(i % 16 * 128), static_cast<float>(i / 16 * 96), 128, 96).makeInset(1, 1);
        }
    }

    const SkColor4f black{0, 0, 0, 1};
    art->spots = make_pattern(512, black, [](float x, float y) {
        // wide clouds of small spots, as in the game
        return 0.26f * smooth(0.50f, 0.74f, hills(x, y, 9, 3, 1)) + 0.10f * smooth(0.42f, 0.7f, hills(x, y, 28, 2, 7));
    });
    art->clouds = make_pattern(512, map_look::cloud, [](float x, float y) {
        return smooth(0.46f, 0.80f, hills(x, y, 5, 5, 21)) * (0.45f + 0.55f * smooth(0.3f, 0.7f, hills(x, y, 3, 2, 33)));
    });
    art->dots = make_pattern(32, black, [](float x, float y) {
        return 1.0f - smooth(0.20f, 0.30f, std::hypot(x - 0.5f, y - 0.5f));
    });
    art->stripes = make_pattern(64, black, [](float x, float y) {
        const float across = std::abs(std::fmod(x + y, 1.0f) - 0.5f);  // 0 in the middle of a stripe
        return 1.0f - smooth(0.21f, 0.27f, across);
    });
    return art;
}
