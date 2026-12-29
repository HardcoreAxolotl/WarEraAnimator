#pragma once

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPathBuilder.h"

// What units leave behind them: tracks, dust, foam, white lines in the sky, smoke. Edit this file to change them.
//
//   * A trail is not remembered. It asks where the unit was a moment ago (`at`), and draws from that.
//   * All sizes are parts of the unit's own length, so they fit when a unit gets another size.
//   * `ago` is in seconds.
namespace trails {

enum class Kind { none, tracks, dust, foam, white_lines, smoke };

struct Moment {
    SkPoint place{0, 0};
    float heading = 0;     // degrees
    float speed = 0;       // 1 is the usual speed
    bool is_there = false;  // false before the unit appears
};
using At = std::function<Moment(double ago)>;

inline SkPoint beside(const Moment& moment, float back, float side) {
    const float angle = moment.heading * 3.14159265f / 180.0f;
    const float c = std::cos(angle), s = std::sin(angle);
    return {moment.place.x() - c * back - s * side, moment.place.y() - s * back + c * side};
}

// A line along the way that gets weaker as it gets older. It starts `back` behind the middle of the unit and
// `side` next to it, and moves outwards by `spread` in every second.
inline void line(SkCanvas& canvas, const At& at, float size, float life, float back, float side, float spread, float width, SkColor4f color,
                 bool only_moving) {
    constexpr int pieces = 9, steps = 3;  // every piece has one strength
    for (int piece = 0; piece < pieces; ++piece) {
        SkPathBuilder path;
        bool started = false;
        float speed = 0;
        for (int step = 0; step <= steps; ++step) {
            const float age = life * static_cast<float>(piece * steps + step) / static_cast<float>(pieces * steps);
            const Moment moment = at(age);
            if (!moment.is_there) break;
            const SkPoint point = beside(moment, back * size, (side + (side < 0 ? -spread : spread) * age) * size);
            if (started) path.lineTo(point);
            else path.moveTo(point);
            started = true;
            speed = std::max(speed, moment.speed);
        }
        if (!started) return;
        SkPaint paint;
        paint.setAntiAlias(true);
        paint.setStyle(SkPaint::kStroke_Style);
        paint.setStrokeJoin(SkPaint::kRound_Join);
        paint.setStrokeWidth(width * size);
        SkColor4f now = color;
        now.fA *= 1.0f - (static_cast<float>(piece) + 0.5f) / static_cast<float>(pieces);
        if (only_moving) now.fA *= std::clamp((speed - 0.2f) * 2.0f, 0.0f, 1.0f);  // not while it turns on the spot
        if (now.fA < 0.01f) continue;
        paint.setColor4f(now);
        canvas.drawPath(path.detach(), paint);
    }
}

// Soft balls that are left behind one after another, grow, and fade away.
inline void puffs(SkCanvas& canvas, const At& at, float size, double seconds, float life, float per_second, float back, float from, float to,
                  SkColor4f color, bool only_moving) {
    const double newest = std::floor(seconds * per_second);
    for (int i = static_cast<int>(life * per_second); i >= 0; --i) {
        const double number = newest - i;
        const auto age = static_cast<float>(seconds - number / per_second);
        if (age >= life) continue;
        const Moment moment = at(age);
        if (!moment.is_there) continue;
        // It looks random, but the same puff always goes the same way.
        const auto random = static_cast<float>(std::fmod(std::abs(std::sin(number * 12.9898)) * 43758.5453, 1.0)) - 0.5f;
        const float part = age / life;
        SkPaint paint;
        paint.setAntiAlias(true);
        SkColor4f now = color;
        now.fA *= (1.0f - part) * std::min(1.0f, part * 8.0f) * (only_moving ? std::clamp(moment.speed * 1.6f, 0.0f, 1.0f) : 1.0f);
        if (now.fA < 0.01f) continue;
        paint.setColor4f(now);
        canvas.drawCircle(beside(moment, back * size, random * (0.12f + 0.4f * part) * size), std::lerp(from, to, part) * size, paint);
    }
}

// `size` is the unit's length on the canvas, and `seconds` the time of the film.
inline void draw(SkCanvas& canvas, Kind kind, const At& at, float size, double seconds) {
    switch (kind) {
        case Kind::none: break;
        case Kind::tracks:
            for (const float side : {-0.23f, 0.23f}) line(canvas, at, size, 3.2f, 0.35f, side, 0, 0.11f, {0.02f, 0.02f, 0.02f, 0.34f}, false);
            puffs(canvas, at, size, seconds, 0.7f, 9, 0.5f, 0.07f, 0.24f, {0.72f, 0.66f, 0.55f, 0.20f}, true);
            break;
        case Kind::dust:
            for (const float side : {-0.17f, 0.17f}) line(canvas, at, size, 2.2f, 0.4f, side, 0, 0.055f, {0.02f, 0.02f, 0.02f, 0.28f}, false);
            puffs(canvas, at, size, seconds, 0.9f, 10, 0.5f, 0.06f, 0.26f, {0.76f, 0.70f, 0.58f, 0.26f}, true);
            break;
        case Kind::foam:
            line(canvas, at, size, 1.5f, 0.42f, 0.0001f, 0, 0.15f, {0.75f, 0.88f, 1.0f, 0.20f}, true);
            for (const float side : {-0.09f, 0.09f}) line(canvas, at, size, 2.6f, 0.30f, side, 0.10f, 0.030f, {0.88f, 0.95f, 1.0f, 0.55f}, true);
            for (const float side : {-0.05f, 0.05f}) line(canvas, at, size, 1.7f, -0.30f, side, 0.19f, 0.018f, {0.88f, 0.95f, 1.0f, 0.35f}, true);
            break;
        case Kind::white_lines:
            for (const float side : {-0.33f, 0.33f}) line(canvas, at, size, 1.1f, 0.18f, side, 0, 0.028f, {0.92f, 0.96f, 1.0f, 0.55f}, true);
            break;
        case Kind::smoke:
            puffs(canvas, at, size, seconds, 0.9f, 26, 0.6f, 0.10f, 0.30f, {0.80f, 0.82f, 0.85f, 0.40f}, true);
            break;
    }
}

}  // namespace trails
