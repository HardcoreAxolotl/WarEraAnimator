#pragma once

#include <cmath>
#include <numbers>
#include <string_view>
#include <vector>

#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkRRect.h"
#include "map_look.hpp"

// The small marks on the map. Like the units, each one is drawn around 0, 0. It reaches from -1 to 1,
// y points down, and whoever calls it chooses the place and the size.
namespace map_icons {

using map_look::rgb;

inline SkPaint fill(const SkColor4f& color) {
    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setColor4f(color);
    return paint;
}

inline SkPaint line(const SkColor4f& color, float width) {
    SkPaint paint = fill(color);
    paint.setStyle(SkPaint::kStroke_Style);
    paint.setStrokeWidth(width);
    paint.setStrokeJoin(SkPaint::kRound_Join);
    paint.setStrokeCap(SkPaint::kRound_Cap);
    return paint;
}

inline SkPath shape(const std::vector<SkPoint>& points) {
    SkPathBuilder builder;
    builder.addPolygon(points, true);
    return builder.detach();
}

// A shape with equal sides and one corner on top.
inline SkPath polygon(int corners, float radius) {
    std::vector<SkPoint> points;
    for (int i = 0; i < corners; ++i) {
        const float angle = (static_cast<float>(2 * i) / static_cast<float>(corners) - 0.5f) * std::numbers::pi_v<float>;
        points.push_back({std::cos(angle) * radius, std::sin(angle) * radius});
    }
    return shape(points);
}

inline SkPath star() {
    std::vector<SkPoint> points;
    for (int i = 0; i < 10; ++i) {
        const float angle = (static_cast<float>(i) / 5.0f - 0.5f) * std::numbers::pi_v<float>;
        const float radius = i % 2 == 0 ? 1.0f : 0.45f;
        points.push_back({std::cos(angle) * radius, std::sin(angle) * radius});
    }
    return shape(points);
}

// Points up.
inline void sword(SkCanvas& canvas, const SkColor4f& color) {
    canvas.drawPath(shape({{0, -1}, {0.15f, -0.78f}, {0.15f, 0.38f}, {-0.15f, 0.38f}, {-0.15f, -0.78f}}), fill(color));
    canvas.drawLine(-0.38f, 0.5f, 0.38f, 0.5f, line(color, 0.18f));
    canvas.drawLine(0, 0.5f, 0, 0.88f, line(color, 0.2f));
}

inline void shield(SkCanvas& canvas, const SkColor4f& color) {
    SkPathBuilder builder;
    builder.moveTo(0, -0.95f).lineTo(0.75f, -0.65f).lineTo(0.75f, 0.1f);
    builder.quadTo(0.65f, 0.7f, 0, 1).quadTo(-0.65f, 0.7f, -0.75f, 0.1f).lineTo(-0.75f, -0.65f).close();
    canvas.drawPath(builder.detach(), fill(color));
}

inline void dove(SkCanvas& canvas, const SkColor4f& color) {
    SkPathBuilder builder;
    builder.moveTo(0.95f, -0.35f).lineTo(0.6f, -0.6f).quadTo(0.3f, -0.65f, 0.2f, -0.3f);  // the head
    builder.lineTo(-0.35f, -1.0f).quadTo(-0.55f, -0.4f, -0.3f, 0.05f);                    // a wing
    builder.lineTo(-1.0f, 0.55f).lineTo(-0.45f, 0.6f).lineTo(-0.35f, 0.95f);              // the tail
    builder.quadTo(0.75f, 0.75f, 0.68f, -0.25f).close();
    canvas.drawPath(builder.detach(), fill(color));
}

inline void fist(SkCanvas& canvas, const SkColor4f& color) {
    for (int finger = 0; finger < 4; ++finger) {
        const float x = -0.72f + 0.37f * static_cast<float>(finger);
        const float top = finger == 1 || finger == 2 ? -0.9f : -0.78f;
        canvas.drawRRect(SkRRect::MakeRectXY(SkRect::MakeLTRB(x, top, x + 0.31f, -0.05f), 0.13f, 0.13f), fill(color));
    }
    canvas.drawRRect(SkRRect::MakeRectXY(SkRect::MakeLTRB(-0.72f, 0.03f, 0.7f, 0.5f), 0.18f, 0.18f), fill(color));
    canvas.drawRect(SkRect::MakeLTRB(-0.42f, 0.4f, 0.42f, 0.95f), fill(color));
}

// The red mark on a battle. People who rise up against their owner get a fist in place of the swords.
inline void battle(SkCanvas& canvas, bool uprising) {
    const SkPath diamond = polygon(4, 1.0f);
    canvas.drawPath(diamond, line(rgb(0x05070C, 0.8f), 0.34f));
    canvas.drawPath(diamond, fill(rgb(0x2A0A10)));
    canvas.drawPath(diamond, line(rgb(0xB0282E), 0.11f));
    const SkColor4f color = rgb(0xFF5A5A);
    if (uprising) {
        canvas.save();
        canvas.scale(0.48f, 0.48f);
        fist(canvas, color);
        canvas.restore();
        return;
    }
    for (const float angle : {-45.0f, 45.0f}) {
        canvas.save();
        canvas.rotate(angle);
        canvas.scale(0.55f, 0.6f);
        sword(canvas, color);
        canvas.restore();
    }
}

// What was built in a region: "base", "bunker" or "pacificationCenter".
inline void upgrade(SkCanvas& canvas, std::string_view kind) {
    const SkColor4f color = rgb(0x43B581);
    const SkPath frame = polygon(5, 1.0f);
    canvas.drawPath(frame, line(rgb(0x05070C, 0.7f), 0.32f));
    canvas.drawPath(frame, fill(rgb(0x10201F)));
    canvas.drawPath(frame, line({color.fR * 0.55f, color.fG * 0.55f, color.fB * 0.55f, 1}, 0.12f));
    canvas.save();
    canvas.translate(0, -0.08f);
    canvas.scale(0.52f, 0.52f);
    if (kind == "bunker") shield(canvas, color);
    else if (kind == "base") {
        canvas.rotate(45);
        canvas.scale(1.15f, 1.15f);
        sword(canvas, color);
    } else dove(canvas, color);
    canvas.restore();
}

// What is in the ground: "diamonds", "gold", "uranium", "rareEarths", "coal" or "lithium".
inline void resource(SkCanvas& canvas, std::string_view kind) {
    struct Look { std::string_view kind; SkColor4f light, dark; int form; };  // form: 0 gem, 1 bars, 2 rock, 3 crystals
    static const Look looks[]{
        {"diamonds", rgb(0xBFE6FF), rgb(0x3C8FDC), 0},   {"gold", rgb(0xFFC94A), rgb(0xC07A12), 1},
        {"lithium", rgb(0xD9DCE4), rgb(0x868B9C), 1},    {"uranium", rgb(0xD2D873), rgb(0x77803A), 2},
        {"coal", rgb(0x6B6468), rgb(0x322E33), 2},       {"rareEarths", rgb(0xC9D4E6), rgb(0x7D8396), 3},
    };
    const Look* look = &looks[2];
    for (const Look& other : looks) if (other.kind == kind) look = &other;

    const SkPath frame = polygon(6, 1.0f);
    canvas.drawPath(frame, line(rgb(0x05070C, 0.7f), 0.32f));
    canvas.drawPath(frame, fill(rgb(0x171D27)));
    canvas.drawPath(frame, line({look->dark.fR * 0.8f, look->dark.fG * 0.8f, look->dark.fB * 0.8f, 1}, 0.12f));
    switch (look->form) {
        case 0:
            canvas.drawPath(shape({{-0.35f, -0.42f}, {0.35f, -0.42f}, {0.62f, -0.1f}, {0, 0.58f}, {-0.62f, -0.1f}}), fill(look->dark));
            canvas.drawPath(shape({{-0.35f, -0.42f}, {0.35f, -0.42f}, {0.25f, -0.1f}, {-0.25f, -0.1f}}), fill(look->light));
            canvas.drawPath(shape({{-0.25f, -0.1f}, {0.25f, -0.1f}, {0, 0.58f}}), fill(rgb(0x7CC0F5)));
            break;
        case 1:
            for (const SkPoint place : {SkPoint{0, -0.22f}, SkPoint{-0.3f, 0.22f}, SkPoint{0.3f, 0.22f}}) {
                const float x = place.x(), y = place.y();
                canvas.drawPath(shape({{x - 0.17f, y - 0.2f}, {x + 0.17f, y - 0.2f}, {x + 0.29f, y + 0.2f}, {x - 0.29f, y + 0.2f}}), fill(look->dark));
                canvas.drawPath(shape({{x - 0.17f, y - 0.2f}, {x + 0.17f, y - 0.2f}, {x + 0.22f, y - 0.03f}, {x - 0.22f, y - 0.03f}}), fill(look->light));
            }
            break;
        case 2:
            canvas.drawPath(shape({{-0.55f, 0.1f}, {-0.3f, -0.42f}, {0.2f, -0.48f}, {0.56f, -0.05f}, {0.42f, 0.42f}, {-0.35f, 0.45f}}), fill(look->dark));
            canvas.drawPath(shape({{-0.3f, -0.42f}, {0.2f, -0.48f}, {0.3f, -0.12f}, {-0.12f, 0.06f}}), fill(look->light));
            break;
        default:
            for (const float x : {-0.36f, 0.36f, 0.0f}) {
                const float top = x == 0.0f ? -0.62f : -0.22f;
                canvas.drawPath(shape({{x, top}, {x + 0.2f, top + 0.25f}, {x + 0.2f, 0.45f}, {x - 0.2f, 0.45f}, {x - 0.2f, top + 0.25f}}), fill(look->dark));
                canvas.drawPath(shape({{x, top}, {x, 0.45f}, {x - 0.2f, 0.45f}, {x - 0.2f, top + 0.25f}}), fill(look->light));
            }
    }
}

}  // namespace map_icons
