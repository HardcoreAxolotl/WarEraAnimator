#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "animation/scene.hpp"
#include "player_card.hpp"
#include "units.hpp"

// How the base of a military unit looks on the map, from above. Edit this file to change it.
// It is drawn 100 wide around 0, 0. It grows with the levels of its two buildings, like in the game:
//   * the headquarters: the house in the middle gets bigger, then come a radar, a mast, a second radar and a landing place
//   * the dormitories: one more row of barracks for every level
// Units that leave come out from below it, so the ground has to cover its whole middle.
namespace base_art {

constexpr float half_width = 50, half_height = 39;
constexpr SkColor4f ground{0.27f, 0.29f, 0.27f, 1}, road{0.20f, 0.21f, 0.22f, 1}, wall{0.52f, 0.53f, 0.50f, 1}, concrete{0.62f, 0.63f, 0.60f, 1};
constexpr SkColor4f stripe{0.93f, 0.78f, 0.27f, 1}, lamp{1.0f, 0.86f, 0.55f, 1};

struct Moment {
    float seconds = 0;
    float busy = 0;  // 1 while something drives through the gates: the lights are on
};

inline SkRect bounds(const animation::PlayerCard& card, float width) {
    const float scale = width / 100, bottom = half_height + 4 + (card.show_name || card.show_flag ? 19 : 0) + (card.show_damage ? 15 : 0);
    return SkRect::MakeLTRB(-54 * scale, -46 * scale, 54 * scale, bottom * scale);
}

// A house with a roof in two halves, one of them in the light.
inline void house(SkCanvas& canvas, float x, float y, float width, float height, const SkColor4f& roof) {
    canvas.drawRect(SkRect::MakeXYWH(x - width / 2 + 1.6f, y - height / 2 + 1.8f, width, height), units::fill({0, 0, 0, 0.35f}));
    units::box(canvas, x - width / 2, y - height / 2, x + width / 2, y + height / 2, 0.8f, units::darker(roof, 0.12f));
    canvas.drawRect(SkRect::MakeLTRB(x - width / 2 + 0.8f, y - height / 2 + 0.8f, x + width / 2 - 0.8f, y), units::fill(units::lighter(roof, 0.12f)));
    units::line(canvas, x - width / 2 + 1, y, x + width / 2 - 1, y, 0.7f, units::darker(roof, 0.45f));
}

inline void radar(SkCanvas& canvas, float x, float y, float size, float seconds, float speed) {
    canvas.save();
    canvas.translate(x, y);
    units::disc(canvas, 0, 0, size * 0.55f, concrete);
    canvas.rotate(seconds * speed);
    canvas.drawArc(SkRect::MakeLTRB(-size, -size, size, size), -60, 120, false, units::stroke(units::outline_color, 3.2f));
    canvas.drawArc(SkRect::MakeLTRB(-size, -size, size, size), -60, 120, false, units::stroke({0.86f, 0.88f, 0.88f, 1}, 1.7f));
    units::line(canvas, 0, 0, size, 0, 0.9f, {0.86f, 0.88f, 0.88f, 1});
    canvas.restore();
}

inline void draw_compound(SkCanvas& canvas, const animation::MilitaryUnit& army, const SkColor4f& color, const Moment& now) {
    const int headquarters = std::clamp(army.headquarters, 0, 5), dormitories = std::clamp(army.dormitories, 0, 5);
    const SkRRect yard = SkRRect::MakeRectXY(SkRect::MakeLTRB(-half_width, -half_height, half_width, half_height), 7, 7);
    canvas.drawRRect(yard.makeOffset(2, 2.6f), units::fill({0, 0, 0, 0.38f}));
    canvas.drawRRect(yard, units::fill(ground));
    canvas.save();
    canvas.clipRRect(yard, true);
    // two roads that cross below the house
    canvas.drawRect(SkRect::MakeLTRB(-half_width, 8, half_width, 19), units::fill(road));
    canvas.drawRect(SkRect::MakeLTRB(-5.5f, -half_height, 5.5f, half_height), units::fill(road));
    for (float x = -46; x < 48; x += 8) canvas.drawRect(SkRect::MakeXYWH(x, 13, 4, 0.9f), units::fill(units::see_through(stripe, 0.7f)));
    canvas.restore();

    // The wall with its gates: left, right, above and below.
    const SkRRect line = SkRRect::MakeRectXY(SkRect::MakeLTRB(-48, -37, 48, 37), 6, 6);
    canvas.drawRRect(line, units::stroke(units::outline_color, 5.0f));
    canvas.drawRRect(line, units::stroke(wall, 3.0f));
    struct Gate { float x, y, w, h; };
    for (const Gate gate : {Gate{-48, 13.5f, 5.4f, 11}, Gate{48, 13.5f, 5.4f, 11}, Gate{0, -37, 11, 5.4f}, Gate{0, 37, 11, 5.4f}}) {
        canvas.drawRect(SkRect::MakeXYWH(gate.x - gate.w / 2, gate.y - gate.h / 2, gate.w, gate.h), units::fill(road));
        const bool upright = gate.h > gate.w;
        for (const float side : {-1.0f, 1.0f}) {
            const float x = gate.x + (upright ? 0 : side * 6.6f), y = gate.y + (upright ? side * 6.6f : 0);
            units::disc(canvas, x, y, 2.0f, units::darker(color, 0.1f));
            if (now.busy > 0) canvas.drawCircle(x, y, 3.6f, units::fill(units::see_through(lamp, 0.55f * now.busy)));
            canvas.drawCircle(x, y, 0.9f, units::fill(now.busy > 0.5f ? lamp : units::darker(lamp, 0.5f)));
        }
    }
    for (const float x : {-46.0f, 46.0f}) for (const float y : {-35.0f, 35.0f}) {  // towers
        units::box(canvas, x - 5, y - 5, x + 5, y + 5, 1.5f, wall);
        units::box(canvas, x - 2.9f, y - 2.9f, x + 2.9f, y + 2.9f, 1, units::darker(color, 0.15f));
    }

    // Barracks, one for every level.
    constexpr std::array<SkPoint, 5> places{{{-32, -26}, {-32, -15}, {-32, -4}, {-28, 27}, {28, 27}}};
    for (int i = 0; i < dormitories; ++i) {
        const auto [x, y] = places[static_cast<std::size_t>(i)];
        house(canvas, x, y, 23, 7.6f, units::darker(color, 0.28f));
        for (float window = -8; window <= 8; window += 4) canvas.drawRect(SkRect::MakeXYWH(x + window - 0.7f, y + 1.6f, 1.4f, 1.1f), units::fill(units::see_through(lamp, 0.8f)));
    }

    // The headquarters.
    if (headquarters >= 5) {
        units::disc(canvas, 32, -7, 8.5f, road);
        canvas.drawCircle(32, -7, 6.6f, units::stroke({0.92f, 0.93f, 0.9f, 1}, 0.9f));
        units::line(canvas, 29.8f, -10, 29.8f, -4, 1.1f, {0.92f, 0.93f, 0.9f, 1});
        units::line(canvas, 34.2f, -10, 34.2f, -4, 1.1f, {0.92f, 0.93f, 0.9f, 1});
        units::line(canvas, 29.8f, -7, 34.2f, -7, 1.1f, {0.92f, 0.93f, 0.9f, 1});
    }
    if (headquarters >= 2) radar(canvas, 25, -26, 5.0f, now.seconds, 55);
    if (headquarters >= 4) radar(canvas, 37, -25, 3.8f, now.seconds + 1, -80);
    const float big = 15 + 1.1f * static_cast<float>(std::max(1, headquarters));
    house(canvas, 0, -9, 2 * big, 1.7f * big, color);
    if (headquarters >= 3) {  // a mast with a red light
        units::line(canvas, big - 3, -21, big + 5, -33, 2.6f, units::outline_color);
        units::line(canvas, big - 3, -21, big + 5, -33, 1.3f, {0.8f, 0.81f, 0.82f, 1});
        const float blink = std::fmod(now.seconds, 1.6f) < 0.8f ? 1.0f : 0.25f;
        canvas.drawCircle(big + 5, -33, 2.6f, units::fill({1, 0.2f, 0.15f, 0.35f * blink}));
        canvas.drawCircle(big + 5, -33, 1.2f, units::fill({1, 0.35f, 0.3f, 1}));
    }
}

// What the unit has to say, in a speech bubble above it.
inline void draw_announcement(SkCanvas& canvas, const std::string& text, const sk_sp<SkTypeface>& typeface) {
    SkFont font(typeface, 14);
    font.setSubpixel(true);
    const auto width_of = [&](const std::string& words) { return font.measureText(words.data(), words.size(), SkTextEncoding::kUTF8); };
    std::vector<std::string> lines{""};
    for (std::size_t at = 0; at < text.size();) {
        const std::size_t end = std::min(text.find(' ', at), text.size());
        const std::string word = text.substr(at, end - at), longer = lines.back().empty() ? word : lines.back() + " " + word;
        if (width_of(longer) > 150 && !lines.back().empty()) lines.push_back(word);
        else lines.back() = longer;
        at = end + 1;
    }
    float width = 24;
    for (const std::string& line : lines) width = std::max(width, width_of(line));
    const float bottom = -half_height - 9, height = 17.0f * static_cast<float>(lines.size()) + 8;
    SkPathBuilder bubble;
    bubble.addRRect(SkRRect::MakeRectXY(SkRect::MakeLTRB(-width / 2 - 7, bottom - height, width / 2 + 7, bottom), 5, 5));
    const SkPath box = bubble.detach();
    const SkPath tip = units::path_of({{-5, bottom - 0.5f}, {5, bottom - 0.5f}, {0, bottom + 7}});
    canvas.drawPath(box, units::fill(player_card::white));
    canvas.drawPath(tip, units::fill(player_card::white));
    float y = bottom - height + 4 + 17.0f / 2;
    for (const std::string& line : lines) {
        player_card::text_in_middle(canvas, line, font, 0, y, player_card::dark);
        y += 17.0f;
    }
}

inline void draw(SkCanvas& canvas, const animation::PlayerCard& card, const animation::MilitaryUnit& army, float width, const player_card::Look& look, const Moment& now) {
    canvas.save();
    canvas.scale(width / 100, width / 100);
    draw_compound(canvas, army, units::darker(look.ring, 0.12f), now);
    if (army.show_announcement && !army.announcement.empty()) draw_announcement(canvas, army.announcement, look.font);

    // Its picture is on the roof, with the number of members. The name is below it, like for players.
    animation::PlayerCard sign = card;
    sign.is_unit = true;
    sign.show_name = sign.show_flag = sign.show_damage = false;
    canvas.save();
    canvas.translate(0, -9);
    player_card::draw(canvas, sign, 26, look);
    canvas.restore();

    float y = half_height + 11;
    const auto row = [&](const std::string& text, float size, float height, bool with_flag, const SkColor4f& color) {
        SkFont font(look.font, size);
        font.setSubpixel(true);
        const float letters = text.empty() ? 0 : font.measureText(text.data(), text.size(), SkTextEncoding::kUTF8);
        const float flag = with_flag ? 14.0f : 0.0f, gap = with_flag && !text.empty() ? 4.0f : 0.0f, all = letters + flag + gap;
        canvas.drawRRect(SkRRect::MakeRectXY(SkRect::MakeXYWH(-all / 2 - 5, y - height / 2, all + 10, height), 3, 3), units::fill(player_card::dark));
        if (with_flag) {
            canvas.drawImageRect(look.flags, look.flag, SkRect::MakeXYWH(-all / 2, y - 5.2f, 14, 10.4f), SkSamplingOptions(SkFilterMode::kLinear, SkMipmapMode::kLinear), nullptr,
                                 SkCanvas::kStrict_SrcRectConstraint);
        }
        if (!text.empty()) player_card::text_in_middle(canvas, text, font, all / 2 - letters / 2, y, color);
        y += height + 1.5f;
    };
    const bool flag = card.show_flag && look.flags;
    if (card.show_name || flag) row(card.show_name ? card.name : "", 12.5f, 17, flag, player_card::white);
    if (card.show_damage) row(animation::short_number(card.weekly_damage) + " this week", 9, 13, false, {1.0f, 0.75f, 0.45f, 1});
    canvas.restore();
}

}  // namespace base_art
