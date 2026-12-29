#pragma once

// Every tank, jet and other unit, drawn from code. This is the file to edit to change how they look.
//
//   * Units are seen from above and face RIGHT. The middle is (0, 0) and a unit is about 100 long,
//     so x goes from -50 (back) to 50 (front), and y from up (negative) to down (positive).
//     The editor does the moving, turning and resizing.
//   * mirror({...}) takes only the upper half of an outline, from front to back,
//     and adds the lower half. Change one point and both sides change.
//   * Things drawn later cover things drawn earlier.
//   * unit.color is the color picked in the editor. Use darker() and lighter() to get the other
//     colors from it, and a unit can fight for any country.
//   * Never keep anything between two frames: work it out from `unit`. The same moment must
//     always give the same picture.
//
// To add a unit, write a draw_something() function and add one line to `all` at the bottom.
// It then shows up in the editor's Add menu by itself.

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string_view>
#include <vector>

#include "include/core/SkBlendMode.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkPoint.h"
#include "include/core/SkRRect.h"
#include "trails.hpp"

namespace units {

// What a unit knows about the moment being drawn.
struct Unit {
    SkColor4f color{0.34f, 0.44f, 0.17f, 1.0f};
    float aim = 0.0f;            // degrees the turret is turned, compared to the body
    float travelled = 0.0f;      // how far the ground slid along it, for tracks and wheels
    float seconds = 0.0f;        // since the unit appeared, for rotors and flames
    float speed = 1.0f;          // 0 when it stands still, for the foam of ships
    float fire = -1.0f;          // 0 to 1 while it is shooting, below 0 when it is not
    SkVector shadow{0.7f, 0.7f};  // towards the lower right of the picture, however the unit is turned
    int seed = 0;                // different for every unit, for things that should look random
};

using Points = std::vector<SkPoint>;

// ================================================================ settings for all units

inline constexpr float outline_width = 2.2f;
inline constexpr SkColor4f outline_color{0.05f, 0.06f, 0.08f, 1.0f};
inline constexpr SkColor4f metal{0.25f, 0.27f, 0.30f, 1.0f};
inline constexpr SkColor4f rubber{0.13f, 0.14f, 0.16f, 1.0f};
inline constexpr SkColor4f glass{0.45f, 0.75f, 0.92f, 1.0f};
inline constexpr SkColor4f flame{1.0f, 0.62f, 0.18f, 1.0f};
inline constexpr SkColor4f hot{1.0f, 0.94f, 0.70f, 1.0f};
inline constexpr float shadow_strength = 0.30f;

// ================================================================ helpers

// 0 is the same color, 1 is black or white.
inline SkColor4f darker(const SkColor4f& c, float amount) {
    return {c.fR * (1 - amount), c.fG * (1 - amount), c.fB * (1 - amount), c.fA};
}
inline SkColor4f lighter(const SkColor4f& c, float amount) {
    return {std::lerp(c.fR, 1.0f, amount), std::lerp(c.fG, 1.0f, amount), std::lerp(c.fB, 1.0f, amount), c.fA};
}
inline SkColor4f see_through(SkColor4f c, float opacity) {
    c.fA *= std::clamp(opacity, 0.0f, 1.0f);
    return c;
}

// From 0 to 1 while x goes from `from` to `to`.
inline float ramp(float x, float from, float to) { return std::clamp((x - from) / (to - from), 0.0f, 1.0f); }
inline float ease_out(float x) { return 1.0f - (1.0f - x) * (1.0f - x) * (1.0f - x); }

// Looks random, but the same number always gives the same answer, from 0 to 1.
inline float random_at(double number) {
    const double s = std::sin(number * 127.1 + 311.7) * 43758.5453;
    return static_cast<float>(s - std::floor(s));
}

inline SkPaint fill(const SkColor4f& color) {
    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setColor4f(color);
    return paint;
}
inline SkPaint stroke(const SkColor4f& color, float width) {
    SkPaint paint = fill(color);
    paint.setStyle(SkPaint::kStroke_Style);
    paint.setStrokeWidth(width);
    paint.setStrokeJoin(SkPaint::kRound_Join);
    paint.setStrokeCap(SkPaint::kRound_Cap);
    return paint;
}

inline SkPath path_of(const Points& points) {
    SkPathBuilder builder;
    builder.addPolygon(points, true);
    return builder.detach();
}

// The upper half of an outline, plus the same thing upside down.
inline Points mirror(Points upper) {
    for (std::size_t i = upper.size(); i-- > 0;) {
        if (upper[i].y() != 0.0f) upper.push_back({upper[i].x(), -upper[i].y()});  // points on the middle line stay single
    }
    return upper;
}

inline void polygon(SkCanvas& canvas, const Points& points, const SkColor4f& color) {
    const SkPath path = path_of(points);
    canvas.drawPath(path, fill(color));
    canvas.drawPath(path, stroke(outline_color, outline_width));
}
inline void box(SkCanvas& canvas, float left, float top, float right, float bottom, float corner, const SkColor4f& color) {
    const SkRRect shape = SkRRect::MakeRectXY(SkRect::MakeLTRB(left, top, right, bottom), corner, corner);
    canvas.drawRRect(shape, fill(color));
    canvas.drawRRect(shape, stroke(outline_color, outline_width));
}
inline void disc(SkCanvas& canvas, float x, float y, float radius, const SkColor4f& color) {
    canvas.drawCircle(x, y, radius, fill(color));
    canvas.drawCircle(x, y, radius, stroke(outline_color, outline_width));
}
inline void line(SkCanvas& canvas, float x1, float y1, float x2, float y2, float width, const SkColor4f& color) {
    canvas.drawLine(x1, y1, x2, y2, stroke(color, width));
}

// The shadow of something that flies. A bigger height moves the shadow farther away.
inline void shadow(SkCanvas& canvas, const Unit& unit, const Points& points, float height) {
    canvas.save();
    canvas.translate(unit.shadow.x() * height, unit.shadow.y() * height);
    canvas.drawPath(path_of(points), fill({0, 0, 0, shadow_strength}));
    canvas.restore();
}

// Fire out of an engine that ends at (x, y), blowing to the left.
inline void engine_flame(SkCanvas& canvas, const Unit& unit, float x, float y, float length, float width) {
    const float flicker = 0.8f + 0.2f * std::sin(unit.seconds * 47.0f + y) * std::sin(unit.seconds * 31.0f);
    const float tip = x - length * flicker;
    canvas.drawPath(path_of({{x, y - width / 2}, {tip, y}, {x, y + width / 2}}), fill(flame));
    canvas.drawPath(path_of({{x, y - width / 4}, {std::lerp(x, tip, 0.6f), y}, {x, y + width / 4}}), fill(hot));
}

// The flash in front of a gun whose end is at (x, y).
inline void muzzle_flash(SkCanvas& canvas, const Unit& unit, float x, float y, float size) {
    if (unit.fire < 0.0f || unit.fire > 0.35f) return;
    const float left = 1.0f - unit.fire / 0.35f;
    const float s = size * (0.6f + 0.4f * left);
    canvas.drawPath(path_of({{x, y - s * 0.15f}, {x + s * 0.4f, y - s * 0.5f}, {x + s * 0.5f, y - s * 0.15f}, {x + s, y},
                             {x + s * 0.5f, y + s * 0.15f}, {x + s * 0.4f, y + s * 0.5f}, {x, y + s * 0.15f}}),
                    fill(see_through(flame, left)));
    canvas.drawCircle(x + s * 0.25f, y, s * 0.17f, fill(see_through(hot, left)));
}

// How hard a shot pushes back right now: 1 at the moment of firing, 0 soon after.
inline float recoil(const Unit& unit) {
    if (unit.fire < 0.0f) return 0.0f;
    const float left = 1.0f - ramp(unit.fire, 0.0f, 0.5f);
    return left * left;
}

// ================================================================ on the ground

inline void draw_tank(SkCanvas& canvas, const Unit& unit) {
    const SkColor4f body = unit.color;
    canvas.translate(-10.0f * recoil(unit), 0);  // the shot pushes the whole tank back

    // two tracks
    constexpr float tread_gap = 8.0f;
    for (const float side : {-1.0f, 1.0f}) {
        const float inner = side * 16, outer = side * 30;
        box(canvas, -46, std::min(inner, outer), 44, std::max(inner, outer), 5, rubber);
        // The marks move with the ground, so they stop when the tank stops.
        float x = -43 + std::fmod(unit.travelled, tread_gap);
        if (x < -43) x += tread_gap;
        for (; x < 42; x += tread_gap) line(canvas, x, inner + side * 2.5f, x, outer - side * 2.5f, 2, metal);
    }

    // hull
    polygon(canvas, mirror({{48, -13}, {36, -20}, {-44, -20}}), body);
    line(canvas, 34, -14, 34, 14, 1.5f, darker(body, 0.35f));                                  // front plate
    for (const float x : {-39.0f, -34.0f, -29.0f}) line(canvas, x, -11, x, 11, 2, darker(body, 0.45f));  // engine grille

    // turret, which aims by itself
    canvas.save();
    canvas.translate(-4, 0);
    canvas.rotate(unit.aim);
    const float slide = -7.0f * recoil(unit);
    box(canvas, 14 + slide, -3, 58 + slide, 3, 1.5f, darker(body, 0.25f));  // barrel
    box(canvas, 52 + slide, -4.5f, 61 + slide, 4.5f, 1.5f, metal);          // its end
    muzzle_flash(canvas, unit, 62 + slide, 0, 34);
    polygon(canvas, mirror({{20, -6}, {10, -14}, {-14, -13}, {-21, -7}}), lighter(body, 0.14f));
    disc(canvas, -5, -4, 5, darker(body, 0.15f));  // hatch
    canvas.restore();
}

inline void draw_truck(SkCanvas& canvas, const Unit& unit) {
    const SkColor4f body = unit.color;
    for (const float x : {-34.0f, -18.0f, 28.0f}) {
        for (const float y : {-19.0f, 19.0f}) {
            box(canvas, x - 7, y - 4, x + 7, y + 4, 2, rubber);
            const float mark = std::fmod(std::fmod(unit.travelled, 12.0f) + 12.0f, 12.0f) - 6;
            line(canvas, x + mark, y - 2, x + mark, y + 2, 1.5f, metal);
        }
    }
    box(canvas, -48, -18, 18, 18, 3, lighter(body, 0.12f));  // canvas roof
    for (const float x : {-35.0f, -22.0f, -9.0f, 4.0f}) line(canvas, x, -15, x, 15, 1.5f, darker(body, 0.2f));
    polygon(canvas, mirror({{48, -11}, {42, -15}, {20, -16}}), body);                 // cab
    polygon(canvas, mirror({{37, -11}, {30, -12}}), glass);                           // windscreen
}

// ================================================================ in the air

inline void draw_jet(SkCanvas& canvas, const Unit& unit) {
    const SkColor4f body = unit.color;
    const Points outline = mirror({
        {52, 0},     // nose
        {36, -4},    //
        {18, -6},    // where the wing starts
        {-14, -36},  // wing tip, front
        {-24, -36},  // wing tip, back
        {-18, -8},   // where the wing ends
        {-32, -7},   //
        {-44, -19},  // tail, front
        {-50, -19},  // tail, back
        {-44, -5},   // engine
    });
    shadow(canvas, unit, outline, 26);
    engine_flame(canvas, unit, -44, 0, 24, 9);
    polygon(canvas, outline, body);
    for (const float side : {-1.0f, 1.0f}) {
        line(canvas, 8, side * 9, -17, side * 29, 1.5f, darker(body, 0.3f));    // wing panel
        line(canvas, -20, side * 31, 6, side * 31, 3.5f, metal);                 // missile on the wing
        muzzle_flash(canvas, unit, 8, side * 31, 16);
    }
    polygon(canvas, mirror({{34, 0}, {28, -3.5f}, {14, -3.5f}, {8, 0}}), glass);  // cockpit
    line(canvas, -10, 0, -38, 0, 3, darker(body, 0.35f));                         // spine
}

inline void draw_bomber(SkCanvas& canvas, const Unit& unit) {
    const SkColor4f body = unit.color;
    const Points outline = mirror({{34, 0}, {24, -7}, {-22, -56}, {-32, -52}, {-15, -31}, {-28, -16}, {-18, -7}, {-26, 0}});
    shadow(canvas, unit, outline, 34);
    polygon(canvas, outline, body);
    polygon(canvas, mirror({{22, -5}, {8, -9}, {-12, -7}}), lighter(body, 0.12f));  // raised middle
    polygon(canvas, mirror({{24, 0}, {18, -4}, {12, -4}}), glass);
    for (const float side : {-1.0f, 1.0f}) {
        box(canvas, -10, side * 16 - 3, 4, side * 16 + 3, 2, darker(body, 0.3f));  // engine
        line(canvas, 6, side * 22, -22, side * 48, 1.5f, darker(body, 0.3f));
    }
}

inline void draw_helicopter(SkCanvas& canvas, const Unit& unit) {
    const SkColor4f body = unit.color;
    const Points outline = mirror({{44, -4}, {36, -10}, {8, -12}, {-10, -7}, {-46, -2.5f}});
    shadow(canvas, unit, outline, 24);

    line(canvas, 0, -19, 0, 19, 4, metal);  // small wings with rockets
    for (const float y : {-18.0f, 18.0f}) {
        box(canvas, -8, y - 3, 10, y + 3, 2, darker(body, 0.3f));
        muzzle_flash(canvas, unit, 10, y, 18);
    }
    polygon(canvas, outline, body);
    polygon(canvas, mirror({{41, -3}, {34, -7}, {22, -7}}), glass);
    box(canvas, -50, -9, -42, 9, 2, darker(body, 0.2f));  // tail

    // main rotor
    constexpr int blades = 4;
    constexpr float turns_per_second = 2.3f;
    constexpr float blade_length = 46.0f;
    canvas.save();
    canvas.translate(6, 0);
    canvas.drawCircle(0, 0, blade_length, fill({0.8f, 0.85f, 0.9f, 0.13f}));  // blur
    canvas.rotate(std::fmod(unit.seconds * turns_per_second, 1.0f) * 360.0f);
    for (int i = 0; i < blades; ++i) {
        line(canvas, 0, 0, blade_length, 0, 3.5f, see_through(rubber, 0.85f));
        canvas.rotate(360.0f / blades);
    }
    canvas.restore();
    disc(canvas, 6, 0, 4.5f, metal);
}

inline void draw_missile(SkCanvas& canvas, const Unit& unit) {
    const Points outline = mirror({{50, 0}, {36, -7}, {-22, -7}, {-38, -20}, {-44, -20}, {-38, -6}});
    shadow(canvas, unit, outline, 20);
    engine_flame(canvas, unit, -38, 0, 42, 13);
    polygon(canvas, outline, {0.86f, 0.88f, 0.90f, 1.0f});
    polygon(canvas, mirror({{50, 0}, {36, -7}, {30, -7}}), unit.color);  // nose
    box(canvas, -16, -7, -8, 7, 0, unit.color);                          // stripe
}

// ================================================================ at sea

inline void draw_warship(SkCanvas& canvas, const Unit& unit) {
    const SkColor4f body = unit.color;
    // foam behind it
    for (int i = 0; i < 3; ++i) {
        const float age = std::fmod(unit.seconds * 0.8f + i / 3.0f, 1.0f);
        for (const float side : {-1.0f, 1.0f}) {
            line(canvas, -48 - age * 26, side * (6 + age * 9), -56 - age * 26, side * (8 + age * 9), 3,
                 {1, 1, 1, 0.55f * (1 - age) * std::clamp(unit.speed * 2.0f, 0.12f, 1.0f)});
        }
    }
    polygon(canvas, mirror({{52, 0}, {34, -9}, {10, -13}, {-40, -13}, {-50, -9}}), darker(body, 0.25f));  // hull
    polygon(canvas, mirror({{43, 0}, {31, -5}, {10, -9}, {-38, -9}, {-45, -6}}), lighter(body, 0.15f));   // deck
    box(canvas, -18, -7, 8, 7, 2, lighter(body, 0.35f));   // bridge
    box(canvas, 1, -5, 5, 5, 1, glass);                    // its windows
    disc(canvas, -10, 0, 3.5f, metal);                     // funnel
    for (const float x : {21.0f, -31.0f}) {                // guns: both turn with "aim"
        canvas.save();
        canvas.translate(x, 0);
        canvas.rotate(unit.aim);
        const float slide = -3.0f * recoil(unit);
        line(canvas, 0, -2, 14 + slide, -2, 2, outline_color);
        line(canvas, 0, 2, 14 + slide, 2, 2, outline_color);
        muzzle_flash(canvas, unit, 15, 0, 18);
        disc(canvas, 0, 0, 5.5f, body);
        canvas.restore();
    }
}

// ================================================================ landing ship

// An open deck for four tanks, and a ramp at the front.
inline void draw_landing_ship(SkCanvas& canvas, const Unit& unit) {
    const SkColor4f body = unit.color;
    for (int i = 0; i < 3; ++i) {  // foam behind it
        const float age = std::fmod(unit.seconds * 0.8f + i / 3.0f, 1.0f);
        for (const float side : {-1.0f, 1.0f}) {
            line(canvas, -48 - age * 18, side * (12 + age * 8), -54 - age * 18, side * (14 + age * 8), 2.5f,
                 {1, 1, 1, 0.55f * (1 - age) * std::clamp(unit.speed * 2.0f, 0.0f, 1.0f)});
        }
    }
    polygon(canvas, mirror({{44, -16}, {36, -23}, {-44, -23}, {-50, -18}}), darker(body, 0.25f));  // hull
    box(canvas, -33, -18.5f, 40, 18.5f, 1.5f, {0.24f, 0.26f, 0.28f, 1});                            // deck
    for (const float x : {-25.0f, -12.0f, 1.0f, 14.0f, 27.0f}) line(canvas, x, -17, x, 17, 0.7f, {0.36f, 0.38f, 0.40f, 1});
    line(canvas, -32, 0, 38, 0, 0.7f, {0.80f, 0.74f, 0.42f, 0.8f});
    box(canvas, 38, -14, 51, 14, 1.5f, {0.40f, 0.42f, 0.44f, 1});  // ramp
    for (const float y : {-9.0f, -3.0f, 3.0f, 9.0f}) line(canvas, 40, y, 49, y, 0.8f, {0.24f, 0.26f, 0.28f, 1});
    box(canvas, -47, -15, -35, 15, 2, lighter(body, 0.25f));  // bridge
    box(canvas, -38, -12, -36, 12, 0.6f, glass);
    for (const float side : {-1.0f, 1.0f}) disc(canvas, -43, side * 9, 2.2f, metal);
}

// ================================================================ explosion

// Worked out from its age: every layer lives for a different time, and that makes it look real.
// Its `seconds` start when the object appears.
inline void draw_explosion(SkCanvas& canvas, const Unit& unit) {
    constexpr float flash_time = 0.34f;
    constexpr float ring_time = 0.5f;
    constexpr float spark_time = 0.5f;
    constexpr float smoke_time = 1.4f;
    constexpr float scorch_time = 3.5f;
    constexpr int sparks = 10;
    constexpr int puffs = 9;
    constexpr float full_circle = 2.0f * std::numbers::pi_v<float>;

    const float age = unit.seconds;
    if (age < 0.0f) return;
    const auto random = [&](int number) { return random_at(number + unit.seed * 100.0); };

    if (age < scorch_time) {
        const float grown = ease_out(ramp(age, 0, 0.15f));
        canvas.drawOval(SkRect::MakeLTRB(-32 * grown, -20 * grown, 32 * grown, 20 * grown),
                        fill({0.05f, 0.04f, 0.03f, 0.55f * (1 - ramp(age, 1, scorch_time))}));
    }
    if (age < smoke_time) {
        const float life = age / smoke_time;
        for (int i = 0; i < puffs; ++i) {
            const float angle = (i + random(i)) / puffs * full_circle;
            const float distance = (12 + 22 * random(i + 20)) * ease_out(life);
            const float radius = (9 + 9 * random(i + 40)) * (0.5f + 0.7f * ease_out(life));
            const float gray = 0.25f + 0.25f * random(i + 60);
            canvas.drawCircle(std::cos(angle) * distance, std::sin(angle) * distance - 22 * life, radius,
                              fill({gray, gray, gray, 0.75f * (1 - life) * ramp(age, 0, 0.06f)}));
        }
    }
    if (age < ring_time) {
        const float life = age / ring_time;
        canvas.drawCircle(0, 0, 50 * ease_out(life), stroke({1, 0.9f, 0.7f, 1 - life}, 7 * (1 - life)));
    }
    if (age < spark_time) {
        const float life = age / spark_time;
        for (int i = 0; i < sparks; ++i) {
            const float angle = (i + random(i + 80)) / sparks * full_circle;
            const float to = (30 + 28 * random(i + 100)) * ease_out(life);
            const float from = to * (0.55f + 0.4f * life);
            line(canvas, std::cos(angle) * from, std::sin(angle) * from, std::cos(angle) * to, std::sin(angle) * to, 2.5f,
                 see_through(flame, 1 - life));
        }
    }
    if (age < flash_time) {
        const float left = 1 - age / flash_time;
        const float size = 14 + 24 * ease_out(1 - left);
        // circles inside each other, brighter where they meet
        for (const auto& [part, color] : {std::pair{1.0f, flame}, std::pair{0.72f, flame}, std::pair{0.45f, hot}}) {
            SkPaint glow = fill(see_through(color, left * 0.8f));
            glow.setBlendMode(SkBlendMode::kPlus);
            canvas.drawCircle(0, 0, size * part, glow);
        }
    }
}

// ================================================================ the list

// How long a unit is on the board, compared to `map_size` below: hundredths of a degree for each step. A tank is
// about half a degree long, which is 50 km. Make this smaller and the whole map feels bigger.
constexpr float board_scale = 0.8f;

enum class Place { land, sea, air };

struct UnitInfo {
    std::string_view name;  // saved in project files: rename a unit and old projects lose it
    void (*draw)(SkCanvas&, const Unit&);
    float width;            // from wing tip to wing tip, for clicking and the selection box. The length is 100
    bool has_turret;        // shows "Aim" in the editor
    bool can_fire;          // offers the "Fire" effect
    SkColor4f color;        // the color of a new one
    float size;             // length of a new one without a map, in pixels
    float map_size;         // and on the board, before board_scale
    Place place;            // where it belongs. Groups of ships go around land, and tanks around water
    trails::Kind trail;     // what it leaves behind
};

inline constexpr std::array all{
    UnitInfo{"Tank", draw_tank, 60, true, true, {0.34f, 0.44f, 0.17f, 1}, 200, 62, Place::land, trails::Kind::tracks},
    UnitInfo{"Truck", draw_truck, 46, false, false, {0.42f, 0.40f, 0.22f, 1}, 180, 56, Place::land, trails::Kind::dust},
    UnitInfo{"Jet", draw_jet, 72, false, true, {0.48f, 0.54f, 0.60f, 1}, 200, 74, Place::air, trails::Kind::white_lines},
    UnitInfo{"Bomber", draw_bomber, 112, false, false, {0.27f, 0.30f, 0.35f, 1}, 240, 108, Place::air, trails::Kind::white_lines},
    UnitInfo{"Helicopter", draw_helicopter, 60, false, true, {0.30f, 0.38f, 0.26f, 1}, 200, 74, Place::air, trails::Kind::none},
    UnitInfo{"Missile", draw_missile, 40, false, false, {0.75f, 0.18f, 0.16f, 1}, 100, 40, Place::air, trails::Kind::smoke},
    UnitInfo{"Warship", draw_warship, 30, true, true, {0.42f, 0.49f, 0.56f, 1}, 340, 112, Place::sea, trails::Kind::foam},
    UnitInfo{"Landing ship", draw_landing_ship, 46, false, false, {0.42f, 0.49f, 0.56f, 1}, 300, 192, Place::sea, trails::Kind::foam},
    UnitInfo{"Explosion", draw_explosion, 100, false, false, {1, 1, 1, 1}, 260, 110, Place::air, trails::Kind::none},
};

// nullptr if there is no unit with this name.
inline const UnitInfo* find(std::string_view name) {
    const auto found = std::ranges::find(all, name, &UnitInfo::name);
    return found == all.end() ? nullptr : &*found;
}

}  // namespace units
