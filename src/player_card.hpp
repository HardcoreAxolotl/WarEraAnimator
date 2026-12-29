#pragma once

#include <algorithm>
#include <string>

#include "animation/scene.hpp"
#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkImage.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRRect.h"
#include "include/core/SkTypeface.h"

// How a player looks in the film: a round picture with a ring, a level, and their name. A military unit is square. Edit this file to change it.
// It is drawn with a picture that is 100 wide, and its middle is at 0, 0.
namespace player_card {

struct Look {
    sk_sp<SkImage> picture;  // may be empty: then the first letter of the name is shown
    sk_sp<SkTypeface> font;
    SkColor4f ring{0.7f, 0.72f, 0.76f, 1};
    sk_sp<SkImage> flags;  // all flags in one picture, or empty
    SkRect flag{};
};

constexpr SkColor4f dark{0.047f, 0.075f, 0.083f, 0.94f};
constexpr SkColor4f white{0.95f, 0.97f, 0.98f, 1};
constexpr float name_row = 30, damage_row = 24;

inline SkRect bounds(const animation::PlayerCard& player, float width) {
    const float bottom = 54 + (player.show_name || player.show_flag ? name_row + 4 : 0) + (player.show_damage ? damage_row + 3 : 0);
    const float scale = width / 100;
    return SkRect::MakeLTRB(-54 * scale, -54 * scale, 54 * scale, bottom * scale);
}

inline SkPaint fill(const SkColor4f& color) {
    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setColor4f(color);
    return paint;
}

inline void text_in_middle(SkCanvas& canvas, const std::string& text, const SkFont& font, float x, float y, const SkColor4f& color) {
    const float width = font.measureText(text.data(), text.size(), SkTextEncoding::kUTF8);
    canvas.drawSimpleText(text.data(), text.size(), SkTextEncoding::kUTF8, x - width / 2, y + font.getSize() * 0.35f, font, fill(color));
}

inline void draw(SkCanvas& canvas, const animation::PlayerCard& player, float width, const Look& look) {
    canvas.save();
    canvas.scale(width / 100, width / 100);
    const auto font = [&](float size) {
        SkFont font(look.font, size);
        font.setSubpixel(true);
        return font;
    };

    const auto form = [&](float side) {  // round for a player
        const float corner = player.is_unit ? 10 + (side - 45) : side;
        return SkRRect::MakeRectXY(SkRect::MakeLTRB(-side, -side, side, side), corner, corner);
    };
    canvas.drawRRect(form(53).makeOffset(1.5f, 3), fill({0, 0, 0, 0.35f}));  // its shadow
    canvas.drawRRect(form(53), fill(dark));
    canvas.drawRRect(form(50), fill(look.ring));
    const SkRect face = SkRect::MakeLTRB(-45, -45, 45, 45);
    canvas.save();
    canvas.clipRRect(form(45), true);
    if (look.picture) {
        // The middle of the picture, if it is not a square.
        const auto w = static_cast<float>(look.picture->width()), h = static_cast<float>(look.picture->height());
        const float side = std::min(w, h);
        canvas.drawImageRect(look.picture, SkRect::MakeXYWH((w - side) / 2, (h - side) / 2, side, side), face,
                             SkSamplingOptions(SkFilterMode::kLinear, SkMipmapMode::kLinear), nullptr, SkCanvas::kStrict_SrcRectConstraint);
    } else {
        canvas.drawPaint(fill({0.16f, 0.19f, 0.23f, 1}));
        std::size_t end = player.name.empty() ? 0 : 1;  // a letter can be more than one byte
        while (end < player.name.size() && (static_cast<unsigned char>(player.name[end]) & 0xC0) == 0x80) ++end;
        text_in_middle(canvas, player.name.substr(0, end), font(52), 0, 0, white);
    }
    canvas.restore();

    const int badge = player.is_unit ? player.members : player.level;
    if (player.show_level && badge > 0) {
        canvas.drawCircle(36, 34, 17, fill(dark));
        canvas.drawCircle(36, 34, 14.5f, fill(look.ring));
        text_in_middle(canvas, std::to_string(badge), font(16), 36, 34, white);
    }

    float y = 58 + name_row / 2;
    const auto row = [&](const std::string& text, float size, float height, bool with_flag, const SkColor4f& color) {
        const SkFont letters = font(size);
        const float text_width = text.empty() ? 0 : letters.measureText(text.data(), text.size(), SkTextEncoding::kUTF8);
        const float flag_width = with_flag ? 24.0f : 0.0f, gap = with_flag && !text.empty() ? 6.0f : 0.0f;
        const float all = text_width + flag_width + gap;
        canvas.drawRRect(SkRRect::MakeRectXY(SkRect::MakeXYWH(-all / 2 - 8, y - height / 2, all + 16, height), 5, 5), fill(dark));
        if (with_flag) {
            const SkRect place = SkRect::MakeXYWH(-all / 2, y - 9, 24, 18);
            canvas.drawImageRect(look.flags, look.flag, place, SkSamplingOptions(SkFilterMode::kLinear, SkMipmapMode::kLinear), nullptr,
                                 SkCanvas::kStrict_SrcRectConstraint);
        }
        if (!text.empty()) text_in_middle(canvas, text, letters, all / 2 - text_width / 2, y, color);
        y += height + 3;
    };
    const bool flag = player.show_flag && look.flags;
    if (player.show_name || flag) row(player.show_name ? player.name : "", 22, name_row, flag, white);
    if (player.show_damage) row(animation::short_number(player.weekly_damage) + " this week", 16, damage_row, false, {1.0f, 0.75f, 0.45f, 1});
    canvas.restore();
}

}  // namespace player_card
