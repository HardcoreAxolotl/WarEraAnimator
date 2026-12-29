#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "animation/battle.hpp"
#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkImage.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkRRect.h"
#include "include/core/SkTypeface.h"
#include "include/effects/SkGradient.h"
#include "map_icons.hpp"

// How a battle looks: two flags, the rounds, the ground that each side has won, and the damage. Measured on the
// game's own cards (see refrences/04.jpg). Edit this file to change it. A card is drawn 300 wide, and its middle is at 0, 0.
namespace battle_card {

using map_icons::fill;
using map_icons::line;
using map_look::rgb;

struct Side {
    SkColor4f color{0.5f, 0.5f, 0.55f, 1};  // of the country, as on the map
    SkRect flag{};     // in Look::flags. Empty: it has none
};
struct Look {
    sk_sp<SkTypeface> font;
    sk_sp<SkImage> flags;
    Side defender, attacker;
};

// ---------------------------------------------------------------- change the look here

constexpr float width = 300;
constexpr SkColor4f panel = rgb(0x151E21, 0.96f), edge = rgb(0x070C0E, 0.95f), quiet = rgb(0x4A6569), grey_text = rgb(0x7F9A9C);
constexpr SkColor4f ground = rgb(0x0D1416), ground_line = rgb(0x2A393C), empty_bar = rgb(0x1D2A2C);
constexpr SkColor4f clock = rgb(0x8AA5A7), clock_hurry = rgb(0xF08A86), coin = rgb(0xC9C590);
constexpr double clock_seconds = 120;  // what the clock shows at the beginning of a round

// Where everything is, from the top of the card.
struct Rows {
    float title, flags, clock, hills, numbers, bar, bar_end, graph, fighters, end;  // negative: it is not there
};
inline std::size_t fighter_rows(const animation::BattleCard& card) {
    const auto attackers = static_cast<std::size_t>(std::ranges::count(card.fighters, true, &animation::Fighter::attacks));
    return std::min<std::size_t>(5, std::max(attackers, card.fighters.size() - attackers));
}
inline Rows rows_of(const animation::BattleCard& card) {
    Rows rows{};
    float y = 0;
    rows.title = card.small || card.title.empty() ? -1 : 23;
    y += rows.title > 0 ? 40 : 8;
    rows.flags = y + 20;
    y += 42;
    const bool middle = !card.small && (card.show_clock || card.defender_bounty > 0 || card.attacker_bounty > 0);
    rows.clock = middle ? y + 21 : -1;
    y += middle ? 48 : 22;
    rows.hills = y;
    rows.numbers = y + 17;
    rows.bar = y + 33;
    rows.bar_end = y + 60;
    y += 60;
    rows.graph = card.show_graph ? y + 10 : -1;
    if (card.show_graph) y += 84;
    rows.fighters = card.show_fighters && fighter_rows(card) > 0 ? y + 8 : -1;
    if (rows.fighters > 0) y += 14 + 21 * static_cast<float>(fighter_rows(card));
    rows.end = y;
    return rows;
}
inline SkRect bounds(const animation::BattleCard& card, float wide) {
    const float scale = wide / width, height = rows_of(card).end;
    return SkRect::MakeLTRB(-150 * scale, -height / 2 * scale, 150 * scale, height / 2 * scale);
}

// ---------------------------------------------------------------- small pieces

inline SkColor4f mix(const SkColor4f& a, const SkColor4f& b, float part) {
    return {std::lerp(a.fR, b.fR, part), std::lerp(a.fG, b.fG, part), std::lerp(a.fB, b.fB, part), std::lerp(a.fA, b.fA, part)};
}
inline SkColor4f bright(const SkColor4f& color) { return mix(color, {1, 1, 1, 1}, 0.55f); }
inline SkColor4f clear(SkColor4f color, float alpha) { color.fA *= alpha; return color; }

// Two flames, one behind the other.
inline void flame(SkCanvas& canvas, float x, float y, float size, const SkColor4f& color) {
    canvas.save();
    canvas.translate(x, y);
    canvas.scale(size, size);
    SkPathBuilder path;
    path.setFillType(SkPathFillType::kEvenOdd);
    path.moveTo(-0.15f, -1).cubicTo(0.25f, -0.7f, 0.15f, -0.35f, 0.32f, -0.12f).cubicTo(0.45f, -0.25f, 0.5f, -0.4f, 0.45f, -0.62f);
    path.cubicTo(0.95f, -0.2f, 1.0f, 0.25f, 0.85f, 0.55f).cubicTo(0.7f, 0.88f, 0.4f, 1, 0.05f, 1);
    path.cubicTo(-0.4f, 1, -0.78f, 0.75f, -0.8f, 0.3f).cubicTo(-0.82f, 0.1f, -0.75f, -0.1f, -0.62f, -0.25f);
    path.cubicTo(-0.58f, -0.05f, -0.5f, 0.05f, -0.38f, 0.1f).cubicTo(-0.42f, -0.3f, 0.05f, -0.5f, -0.15f, -1).close();
    path.moveTo(0.08f, 0.82f).cubicTo(-0.32f, 0.8f, -0.32f, 0.4f, -0.02f, 0.1f).cubicTo(0.05f, 0.3f, 0.15f, 0.35f, 0.25f, 0.32f).cubicTo(0.45f, 0.6f, 0.35f, 0.82f, 0.08f, 0.82f).close();
    canvas.drawPath(path.detach(), fill(color));
    canvas.restore();
}

inline void coins(SkCanvas& canvas, float x, float y) {
    canvas.drawRRect(SkRRect::MakeRectXY(SkRect::MakeLTRB(x - 9, y - 2, x + 9, y + 6), 6, 4), fill(mix(coin, {0, 0, 0, 1}, 0.45f)));
    for (const float at : {-6.0f, -2.0f, 2.0f, 6.0f}) canvas.drawLine(x + at, y + 2, x + at, y + 4.5f, line(coin, 1.4f));
    canvas.drawOval(SkRect::MakeLTRB(x - 9, y - 6, x + 9, y + 2), fill(coin));
}

// The hills between the two sides. They are the same on every card.
inline float hill(float x) { return -3.0f * std::sin(x * 0.030f + 0.4f) - 2.2f * std::sin(x * 0.071f + 1.7f) - 0.6f * std::sin(x * 0.17f); }

inline void tree(SkCanvas& canvas, float x, float y, int kind, const SkColor4f& color) {
    if (kind % 3 == 0) {
        canvas.drawLine(x, y, x, y - 8, line(color, 1.3f));
        canvas.drawCircle(x, y - 9.5f, 3.4f, fill(color));
    } else if (kind % 3 == 1) {
        canvas.drawPath(map_icons::shape({{x, y - 13}, {x + 3.4f, y - 2.5f}, {x - 3.4f, y - 2.5f}}), fill(color));
        canvas.drawLine(x, y, x, y - 3, line(color, 1.3f));
    } else {
        canvas.drawLine(x, y, x + 0.8f, y - 9, line(color, 1.3f));
        for (const float angle : {-2.7f, -2.0f, -1.1f, -0.4f}) canvas.drawLine(x + 0.8f, y - 9, x + 0.8f + std::cos(angle) * 4.6f, y - 8.4f + std::sin(angle) * 3.2f, line(color, 1.3f));
    }
}

// ---------------------------------------------------------------- the card

class Drawing {
public:
    Drawing(SkCanvas& canvas, const animation::BattleCard& card, const Look& look, double frame, double frames_per_second)
        : canvas_(canvas), card_(card), look_(look), now_(animation::battle_at(card, frame)), rate_(frames_per_second), rows_(rows_of(card)),
          left_(bright(look.defender.color)), right_(bright(look.attacker.color)) {}

    void draw() {
        canvas_.save();
        canvas_.translate(-150, -rows_.end / 2);  // from here on, 0, 0 is the top left
        const SkRRect box = SkRRect::MakeRectXY(SkRect::MakeWH(300, rows_.end), 9, 9);
        canvas_.drawRRect(box.makeOffset(0, 2.5f), line({0, 0, 0, 0.30f}, 7));
        canvas_.drawRRect(box, line(edge, 5));
        canvas_.save();
        canvas_.clipRRect(box, true);
        canvas_.drawRRect(box, fill(panel));
        if (rows_.title > 0) draw_title();
        draw_rounds();
        if (rows_.clock > 0) draw_clock();
        draw_ground();
        draw_bar();
        if (rows_.graph > 0) draw_graph();
        if (rows_.fighters > 0) draw_fighters();
        canvas_.restore();
        canvas_.restore();
    }

private:
    float measure(const std::string& words, float size) const {
        SkFont font(look_.font, size);
        font.setSubpixel(true);
        return font.measureText(words.data(), words.size(), SkTextEncoding::kUTF8);
    }
    float fit(const std::string& words, float size, float room) const { return size * std::min(1.0f, room / std::max(1.0f, measure(words, size))); }
    // A long name gets a little smaller, and then loses its end.
    std::string shorten(std::string words, float size, float room) const {
        if (measure(words, size) <= room) return words;
        while (!words.empty() && measure(words + "...", size) > room) {
            while (!words.empty() && (static_cast<unsigned char>(words.back()) & 0xC0) == 0x80) words.pop_back();  // a whole letter
            if (!words.empty()) words.pop_back();
        }
        return words + "...";
    }
    // `side`: -1 starts at x, 1 ends there, and 0 is centered. y is the middle of the letters. Returns the width.
    float text(const std::string& words, float x, float y, float size, const SkColor4f& color, int side) const {
        SkFont font(look_.font, size);
        font.setSubpixel(true);
        const float wide = measure(words, size), from = side < 0 ? x : side > 0 ? x - wide : x - wide / 2;
        const auto put = [&](float dx, float dy, const SkColor4f& paint) {
            canvas_.drawSimpleText(words.data(), words.size(), SkTextEncoding::kUTF8, from + dx, y + size * 0.35f + dy, font, fill(paint));
        };
        put(size * 0.05f, size * 0.09f, clear(edge, color.fA));  // the game's hard shadow
        put(0, 0, color);
        return wide;
    }

    void draw_title() const {
        const float icon = card_.resource.empty() ? 0.0f : 30.0f;  // what is in the ground there
        const float size = std::max(15.0f, fit(card_.title, 21, 280 - icon));
        const std::string title = shorten(card_.title, size, 280 - icon);
        const float wide = measure(title, size), from = 150 - (wide + icon) / 2;
        text(title, from, rows_.title, size, left_, -1);
        if (icon <= 0) return;
        canvas_.save();
        canvas_.translate(from + wide + 19, rows_.title);
        canvas_.scale(12, 12);
        map_icons::resource(canvas_, card_.resource);
        canvas_.restore();
    }

    void draw_flag(const Side& side, float x) const {
        const SkRect box = SkRect::MakeXYWH(x, rows_.flags - 16.5f, 44, 33);
        const SkRRect round = SkRRect::MakeRectXY(box, 3, 3);
        canvas_.drawRRect(round.makeOffset(0, 1.5f), line(edge, 4));
        canvas_.drawRRect(round, fill(side.color));
        if (!look_.flags || side.flag.isEmpty()) return;
        canvas_.save();
        canvas_.clipRRect(round, true);
        canvas_.drawImageRect(look_.flags, side.flag, box, SkSamplingOptions(SkFilterMode::kLinear, SkMipmapMode::kLinear), nullptr, SkCanvas::kStrict_SrcRectConstraint);
        canvas_.restore();
    }

    void draw_rounds() const {
        draw_flag(look_.defender, 43);
        draw_flag(look_.attacker, 213);
        // The number jumps when a round is won, and then goes back to its size.
        const double since = now_.since_round_won / rate_;
        const float jump = since < 0.7 ? static_cast<float>(std::exp(-since * 6) * 0.7) : 0.0f;
        const animation::BattleRound* round = card_.rounds.empty() ? nullptr : &card_.rounds[static_cast<std::size_t>(now_.round)];
        // During the first moments of a round, the one before it was the last that was won.
        const bool same_round = round && now_.left <= 0;
        const animation::BattleRound* won = same_round || now_.round == 0 ? round : &card_.rounds[static_cast<std::size_t>(now_.round - 1)];
        const bool attacker_won = won && won->attacker_points > won->defender_points;
        text(std::to_string(now_.defender_won), 107, rows_.flags, 31 * (1 + (attacker_won ? 0 : jump)), now_.defender_won > 0 ? left_ : quiet, 0);
        text(std::to_string(now_.attacker_won), 193, rows_.flags, 31 * (1 + (attacker_won ? jump : 0)), now_.attacker_won > 0 ? right_ : quiet, 0);

        const auto icon = [&](float x, float angle, float size, const SkColor4f& color, bool sword) {
            canvas_.save();
            canvas_.translate(x, rows_.flags);
            canvas_.rotate(angle);
            canvas_.scale(size, size);
            if (sword) {
                canvas_.drawLine(0, -0.9f, 0, 0.7f, line(panel, 0.62f));  // a gap between the sword and the shield
                canvas_.scale(1.25f, 1);
                map_icons::sword(canvas_, color);
            } else {
                map_icons::shield(canvas_, color);
            }
            canvas_.restore();
        };
        icon(143, 0, 13.5f, now_.defender_won > 0 ? left_ : quiet, false);
        icon(159, -45, 17, now_.attacker_won > 0 ? right_ : quiet, true);
    }

    void draw_clock() const {
        if (card_.show_clock) {
            const double length = std::max(1, card_.end - card_.start) / std::max<double>(1, static_cast<double>(card_.rounds.size())) * 0.9;
            const int seconds = static_cast<int>(std::ceil(clock_seconds * std::clamp(now_.left / length, 0.0, 1.0)));
            const std::string words = (seconds >= 60 ? std::to_string(seconds / 60) + "m" : "") + std::to_string(seconds % 60) + "s";
            text(words, 150, rows_.clock, 19, seconds <= 10 ? clock_hurry : clock, 0);
        }
        const auto bounty = [](float number) {
            char words[32];
            std::snprintf(words, sizeof words, "%.4g", static_cast<double>(number));
            return std::string(words);
        };
        if (card_.defender_bounty > 0) {
            coins(canvas_, 26, rows_.clock);
            text(bounty(card_.defender_bounty), 43, rows_.clock, 19, coin, -1);
        }
        if (card_.attacker_bounty > 0) {
            const float wide = text(bounty(card_.attacker_bounty), 285, rows_.clock, 19, coin, 1);
            coins(canvas_, 285 - wide - 17, rows_.clock);
        }
    }

    // Whoever has 300 points has reached the flag in the middle.
    void draw_ground() const {
        const float y = rows_.hills;
        const float left = 150 * std::clamp(static_cast<float>(now_.defender_points) / animation::points_to_win, 0.0f, 1.0f);
        const float right = 300 - 150 * std::clamp(static_cast<float>(now_.attacker_points) / animation::points_to_win, 0.0f, 1.0f);
        SkPathBuilder top;
        top.moveTo(-4, y + hill(-4));
        for (float x = 0; x <= 304; x += 4) top.lineTo(x, y + hill(x));
        const SkPath line_path = top.snapshot();
        top.lineTo(304, rows_.bar + 1).lineTo(-4, rows_.bar + 1).close();
        const SkPath under = top.detach();
        const auto part = [&](float from, float to, const SkColor4f& color, const SkColor4f& land, float strong) {
            if (to <= from) return;
            canvas_.save();
            canvas_.clipRect(SkRect::MakeLTRB(from, y - 30, to, rows_.bar), true);
            for (const auto& [x, kind] : {std::pair{22, 2}, {50, 0}, {74, 1}, {98, 2}, {121, 0}, {181, 1}, {206, 2}, {229, 0}, {256, 1}, {280, 2}}) {
                tree(canvas_, static_cast<float>(x), y + hill(static_cast<float>(x)), kind + static_cast<int>(card_.title.size()), color);
            }
            canvas_.drawLine(150, y + hill(150), 150, y + hill(150) - 17, line(color, 1.6f));
            canvas_.drawPath(map_icons::shape({{150.5f, y + hill(150) - 17}, {162, y + hill(150) - 16}, {162, y + hill(150) - 8}, {150.5f, y + hill(150) - 9}}), fill(color));
            canvas_.drawPath(under, fill(land));
            canvas_.drawPath(line_path, line(color, strong));
            canvas_.restore();
        };
        part(0, 300, ground_line, ground, 2.6f);
        part(0, left, look_.defender.color, mix(ground, look_.defender.color, 0.30f), 3.2f);
        part(right, 300, look_.attacker.color, mix(ground, look_.attacker.color, 0.30f), 3.2f);

        const auto mountain = [&](float x, const SkColor4f& color) {
            SkPathBuilder path;
            path.moveTo(x - 12, rows_.numbers + 6).quadTo(x - 6, rows_.numbers + 4, x - 3, rows_.numbers - 3).quadTo(x, rows_.numbers - 8, x + 3, rows_.numbers - 3);
            path.quadTo(x + 6, rows_.numbers + 4, x + 12, rows_.numbers + 6).close();
            canvas_.drawPath(path.detach(), fill(color));
        };
        const SkColor4f a = now_.defender_points > 0 ? left_ : quiet, b = now_.attacker_points > 0 ? right_ : quiet;
        mountain(27, a);
        mountain(273, b);
        const float a_end = 47 + text(std::to_string(now_.defender_points), 47, rows_.numbers, 23, a, -1);
        const float b_end = 253 - text(std::to_string(now_.attacker_points), 253, rows_.numbers, 23, b, 1);
        // Arrows for whoever gains more, one after another.
        if (now_.left <= 0 || card_.rounds.empty() || now_.defender_points + now_.attacker_points == 0) return;
        const animation::BattleRound& round = card_.rounds[static_cast<std::size_t>(now_.round)];
        const bool attacker = round.attacker_points > round.defender_points;
        const float share = static_cast<float>(std::max(round.attacker_points, round.defender_points)) / static_cast<float>(std::max(1, round.attacker_points + round.defender_points));
        const int count = share > 0.8f ? 3 : share > 0.6f ? 2 : 1;
        for (int i = 0; i < count; ++i) {
            const float way = attacker ? -1.0f : 1.0f, x = (attacker ? b_end : a_end) + way * (10 + 8 * static_cast<float>(i));
            const float glow = 0.55f + 0.45f * std::sin(static_cast<float>(now_.left / rate_) * 7 + static_cast<float>(i) * 1.1f);
            const SkPoint points[]{{x, rows_.numbers - 5}, {x + way * 4, rows_.numbers}, {x, rows_.numbers + 5}};
            SkPathBuilder arrow;
            arrow.addPolygon(points, false);
            canvas_.drawPath(arrow.detach(), line(clear(attacker ? look_.attacker.color : look_.defender.color, glow), 2.4f));
        }
    }

    // The side with more damage has the color, and the line moves with the share of both.
    void draw_bar() const {
        const double all = now_.defender_damage + now_.attacker_damage;
        const float at = all > 0 ? 300 * static_cast<float>(std::clamp(now_.defender_damage / all, 0.012, 0.988)) : 150.0f;
        const bool defender = all > 0 && now_.defender_damage >= now_.attacker_damage, attacker = all > 0 && !defender;
        const float top = rows_.bar, bottom = rows_.bar_end, middle = (top + bottom) / 2;
        canvas_.drawRect(SkRect::MakeLTRB(0, top, 300, bottom), fill(empty_bar));
        const auto shade = [&](float from, float to, float dark_end, const SkColor4f& color) {
            const SkColor4f full = mix(color, {0, 0, 0, 1}, 0.18f), dark = mix(color, {0, 0, 0, 1}, 0.62f);
            const SkColor4f colors[]{dark_end == from ? dark : full, dark_end == from ? full : dark};
            const SkPoint ends[]{{from, 0}, {to, 0}};
            SkPaint paint = fill(full);
            paint.setShader(SkShaders::LinearGradient(ends, {{colors, {}, SkTileMode::kClamp}, {}}));
            canvas_.drawRect(SkRect::MakeLTRB(from, top, to, bottom), paint);
        };
        if (defender) shade(0, at, 0, look_.defender.color);
        if (attacker) shade(at, 300, 300, look_.attacker.color);
        canvas_.drawRect(SkRect::MakeXYWH(at - 1.7f, top, 3.4f, bottom - top), fill(defender ? left_ : attacker ? right_ : quiet));

        // A number that has no room on its side is not shown, like in the game.
        const auto number = [&](double damage, bool on_left, bool leads) {
            const std::string words = animation::short_number(damage);
            const float need = measure(words, 20) + 34, room = on_left ? at : 300 - at;
            if (damage <= 0 || room < need) return;
            const SkColor4f color = !leads ? grey_text : on_left ? left_ : right_;
            const float way = on_left ? -1.0f : 1.0f;
            flame(canvas_, at + way * 16, middle, 9.5f, color);
            text(words, at + way * 30, middle, 20, color, on_left ? 1 : -1);
        };
        number(now_.defender_damage, true, defender);
        number(now_.attacker_damage, false, attacker);
    }

    // The damage of both sides since the battle began.
    void draw_graph() const {
        const float top = rows_.graph + 6, bottom = rows_.graph + 64, from = 12, to = 288;
        double most = 1;
        for (const bool attacks : {false, true}) {
            double all = 0;
            for (const animation::BattleRound& round : card_.rounds) all += attacks ? round.attacker_damage : round.defender_damage;
            most = std::max(most, all);
        }
        const int rounds = static_cast<int>(card_.rounds.size());
        for (int i = 0; i <= rounds; ++i) {
            const float x = from + (to - from) * static_cast<float>(i) / static_cast<float>(std::max(1, rounds));
            canvas_.drawLine(x, top - 4, x, bottom, line(clear(ground_line, 0.8f), 1));
        }
        canvas_.drawLine(from, bottom, to, bottom, line(ground_line, 1.4f));
        const int steps = std::max(1, static_cast<int>(now_.part * 120));
        for (const bool attacks : {false, true}) {
            const SkColor4f color = attacks ? look_.attacker.color : look_.defender.color, light = attacks ? right_ : left_;
            SkPathBuilder path;
            SkPoint end{};
            for (int i = 0; i <= steps; ++i) {
                const double part = now_.part * i / steps;
                const animation::BattleState then = animation::battle_at(card_, card_.start + part * (card_.end - card_.start));
                const double damage = attacks ? then.attacker_total : then.defender_total;
                end = {from + (to - from) * static_cast<float>(part), bottom - (bottom - top) * static_cast<float>(damage / most)};
                if (i == 0) path.moveTo(end);
                else path.lineTo(end);
            }
            canvas_.drawPath(path.snapshot(), line(attacks ? mix(color, light, 0.35f) : light, 2.4f));
            path.lineTo(end.x(), bottom).lineTo(from, bottom).close();
            canvas_.drawPath(path.detach(), fill(clear(color, 0.20f)));
            canvas_.drawCircle(end, 3.2f, fill(light));
        }
        if (now_.defender_total + now_.attacker_total <= 0) return;
        text(animation::short_number(now_.defender_total), 18, top + 4, 13, left_, -1);
        const float wide = measure(animation::short_number(now_.defender_total), 13);
        text(animation::short_number(now_.attacker_total), 18 + wide + 12, top + 4, 13, right_, -1);
    }

    void draw_fighters() const {
        for (const bool attacks : {false, true}) {
            double all = 0;
            for (const animation::BattleRound& round : card_.rounds) all += attacks ? round.attacker_damage : round.defender_damage;
            const double share = all > 0 ? (attacks ? now_.attacker_total : now_.defender_total) / all : now_.part;
            const float from = attacks ? 154.0f : 8.0f, to = from + 138;
            float y = rows_.fighters + 11;
            double best = 1;
            for (const animation::Fighter& fighter : card_.fighters) if (fighter.attacks == attacks) best = std::max(best, fighter.damage);
            std::size_t shown = 0;
            for (const animation::Fighter& fighter : card_.fighters) {
                if (fighter.attacks != attacks || shown++ >= fighter_rows(card_)) continue;
                const SkColor4f color = attacks ? look_.attacker.color : look_.defender.color;
                const SkRect row = SkRect::MakeLTRB(from, y - 9, to, y + 9);
                canvas_.drawRRect(SkRRect::MakeRectXY(row, 3, 3), fill(ground));
                const float part = static_cast<float>(fighter.damage / best * share);
                canvas_.drawRRect(SkRRect::MakeRectXY(SkRect::MakeXYWH(from, y - 9, 138 * std::clamp(part, 0.0f, 1.0f), 18), 3, 3), fill(clear(color, 0.42f)));
                text(animation::short_number(fighter.damage * share), to - 5, y, 13, attacks ? right_ : left_, 1);
                const float room = 138 - 52, size = std::max(11.0f, fit(fighter.name, 13, room));
                text(shorten(fighter.name, size, room), from + 5, y, size, rgb(0xDCE6E8), -1);
                y += 21;
            }
        }
    }

    SkCanvas& canvas_;
    const animation::BattleCard& card_;
    const Look& look_;
    animation::BattleState now_;
    double rate_;
    Rows rows_;
    SkColor4f left_, right_;
};

inline void draw(SkCanvas& canvas, const animation::BattleCard& card, float wide, const Look& look, double frame, double frames_per_second) {
    canvas.save();
    canvas.scale(wide / width, wide / width);
    Drawing(canvas, card, look, frame, frames_per_second).draw();
    canvas.restore();
}

}  // namespace battle_card
