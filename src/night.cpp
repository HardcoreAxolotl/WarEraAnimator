#include "night.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "animation/war_history.hpp"
#include "include/core/SkFont.h"
#include "include/core/SkRRect.h"
#include "include/effects/SkGradient.h"
#include "map.hpp"
#include "map_icons.hpp"

using animation::Scene;

namespace {

// ---------------------------------------------------------------- change the look here

constexpr SkColor4f night_color{0.012f, 0.020f, 0.075f, 1}, dusk_color{1.0f, 0.45f, 0.12f, 1};
constexpr SkColor4f city_color{1.0f, 0.76f, 0.38f, 1};
constexpr float darkest = 0.68f, dusk_strength = 0.13f;
constexpr int stops = 13;

}  // namespace

void draw_night(SkCanvas& canvas, const Assets& assets, const Scene& scene, double frame) {
    const animation::Night& night = scene.map.night;
    if (!night.on || !assets.world) return;
    const double seconds = frame / scene.frames_per_second;
    const SkMatrix matrix = map_matrix(scene, frame);
    const auto inverse = matrix.invert();
    if (!inverse) return;
    const auto width = static_cast<float>(scene.width), height = static_cast<float>(scene.height);

    // Every column of the picture has its own time of day.
    SkColor4f dark[stops], dusk[stops];
    for (int i = 0; i < stops; ++i) {
        const float x = width * static_cast<float>(i) / (stops - 1);
        const float darkness = animation::darkness_at(night, seconds, inverse->mapPoint({x, 0}).x());
        dark[i] = night_color;
        dark[i].fA = darkness * darkest;
        dusk[i] = dusk_color;
        dusk[i].fA = 4 * darkness * (1 - darkness) * dusk_strength;
    }
    const SkPoint ends[]{{0, 0}, {width, 0}};
    for (const SkColor4f* colors : {dusk, dark}) {
        SkPaint paint;
        paint.setShader(SkShaders::LinearGradient(ends, {{{colors, stops}, {}, SkTileMode::kClamp}, {}}));
        canvas.drawRect(SkRect::MakeWH(width, height), paint);
    }
    if (!night.lights) return;

    // The lights grow a little when the camera comes near, but stay points.
    const float unit = std::min(width, height) / 720.0f;
    const float size = std::clamp(0.62f * std::pow(matrix.getScaleX() / unit / 8.0f, 0.35f), 0.4f, 2.4f) * unit;
    const SkRect picture = SkRect::MakeWH(width, height).makeOutset(8 * size, 8 * size);
    const float crowded = std::clamp(matrix.getScaleX() / unit / 9.0f, 0.35f, 1.0f);  // from far away they are close together
    for (const warera::Light& light : assets.world->lights) {
        const SkPoint place = matrix.mapPoint(light.place);
        if (!picture.contains(place.x(), place.y())) continue;
        const float on = std::clamp((animation::darkness_at(night, seconds, light.place.x()) - 0.35f - 0.3f * light.size) * 4, 0.0f, 1.0f) * crowded;
        if (on <= 0) continue;
        const float big = size * (0.7f + 0.8f * light.size);
        for (const auto& [radius, strength] : {std::pair{6.0f, 0.10f}, {2.6f, 0.26f}, {1.0f, 0.95f}}) {
            SkPaint paint = map_icons::fill({city_color.fR, city_color.fG, city_color.fB, strength * on});
            paint.setBlendMode(SkBlendMode::kPlus);
            canvas.drawCircle(place, radius * big, paint);
        }
    }
}

void draw_calendar(SkCanvas& canvas, const Assets& assets, const Scene& scene, double frame) {
    const animation::Calendar& calendar = scene.map.calendar;
    if (!calendar.shown || !assets.art || calendar.to <= 0) return;
    const double part = std::clamp((frame - calendar.start) / std::max(1, calendar.end - calendar.start), 0.0, 1.0);
    const std::string text = animation::date_text(std::lerp(calendar.from, calendar.to, part), calendar.with_hour);
    const float unit = static_cast<float>(std::min(scene.width, scene.height)) / 720.0f;
    SkFont font(assets.art->font, 24 * unit);
    font.setSubpixel(true);
    // As wide as the widest date, so the box does not jump from day to day.
    const std::string widest = calendar.with_hour ? "28 September 2028, 08:00" : "28 September 2028";
    const float box_width = font.measureText(widest.data(), widest.size(), SkTextEncoding::kUTF8) + 28 * unit;
    const float text_width = font.measureText(text.data(), text.size(), SkTextEncoding::kUTF8);
    const SkRect box = SkRect::MakeXYWH(24 * unit, 24 * unit, box_width, 44 * unit);
    canvas.drawRRect(SkRRect::MakeRectXY(box, 5 * unit, 5 * unit), map_icons::fill(map_look::rgb(0x0C1315, 0.92f)));
    canvas.drawRRect(SkRRect::MakeRectXY(box, 5 * unit, 5 * unit), map_icons::line(map_look::rgb(0x2A393C), 1.6f * unit));
    canvas.drawSimpleText(text.data(), text.size(), SkTextEncoding::kUTF8, box.centerX() - text_width / 2, box.centerY() + 8.5f * unit, font, map_icons::fill({0.94f, 0.96f, 0.97f, 1}));
}
