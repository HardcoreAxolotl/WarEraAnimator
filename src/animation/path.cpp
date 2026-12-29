#include "animation/path.hpp"

#include <algorithm>
#include <cmath>
#include <list>
#include <mutex>
#include <numbers>
#include <utility>

namespace animation {
namespace {

float distance(const Value& a, const Value& b) { return std::hypot(b[0] - a[0], b[1] - a[1]); }

// The speed goes from one point to the next without a kink. `part` is how far it is between them.
struct Stretch {
    double time, length, from, to;
    double speed(double part) const { return std::lerp(from, to, part * part * (3 - 2 * part)); }
    double distance(double part) const { return length * (from * part + (to - from) * (part * part * part - part * part * part * part / 2)); }
};

std::vector<Stretch> stretches(const SpeedGraph& graph) {
    std::vector<Stretch> all;
    double time = 0, speed = graph.points.empty() ? 1.0 : std::max(0.0f, graph.points.front().speed);
    const auto add = [&](double next_time, double next_speed) {
        next_time = std::clamp(next_time, time, 1.0);
        if (next_time > time) all.push_back({time, next_time - time, speed, next_speed});
        time = next_time;
        speed = next_speed;
    };
    for (const SpeedPoint& point : graph.points) add(point.time, std::max(0.0f, point.speed));
    add(1.0, speed);
    return all;
}

// The way between b and c that passes smoothly through both, without loops even if the points are uneven
// (a "centripetal Catmull-Rom" curve).
Value rounded_step(const Value& a, const Value& b, const Value& c, const Value& d, float part) {
    const auto gap = [](const Value& one, const Value& two) { return std::max(1e-3f, std::sqrt(distance(one, two))); };
    const float ta = 0, tb = ta + gap(a, b), tc = tb + gap(b, c), td = tc + gap(c, d);
    const float t = std::lerp(tb, tc, part);
    const auto mix = [t](const Value& one, const Value& two, float from, float to) {
        const float s = (t - from) / (to - from);
        return Value{std::lerp(one[0], two[0], s), std::lerp(one[1], two[1], s)};
    };
    const Value ab = mix(a, b, ta, tb), bc = mix(b, c, tb, tc), cd = mix(c, d, tc, td);
    return mix(mix(ab, bc, ta, tc), mix(bc, cd, tb, td), tb, tc);
}

}  // namespace

float SpeedGraph::speed_at(double time) const {
    for (const Stretch& stretch : stretches(*this)) {
        if (time <= stretch.time + stretch.length) return static_cast<float>(stretch.speed(std::clamp((time - stretch.time) / stretch.length, 0.0, 1.0)));
    }
    return points.empty() ? 1.0f : std::max(0.0f, points.back().speed);
}

double SpeedGraph::distance_at(double time) const {
    time = std::clamp(time, 0.0, 1.0);
    double done = 0, all = 0;
    for (const Stretch& stretch : stretches(*this)) {
        all += stretch.distance(1);
        done += stretch.distance(std::clamp((time - stretch.time) / stretch.length, 0.0, 1.0));
    }
    return all > 1e-6 ? done / all : time;
}

void SpeedGraph::sort() { std::ranges::stable_sort(points, {}, &SpeedPoint::time); }

static double rounds(const Path& path, double frame) { return (frame - path.depart) / std::max(1, path.arrive - path.depart); }

bool Path::goes_back(double frame) const {
    const double done = rounds(*this, frame);
    return after == AfterLast::ping_pong && done > 0 && std::fmod(done, 2.0) >= 1.0;
}

double Path::progress(double frame) const {
    double done = rounds(*this, frame);
    if (done > 1 && after == AfterLast::loop) done = std::fmod(done, 1.0);
    if (goes_back(frame)) done = 1.0 - std::fmod(done, 1.0);
    else if (done > 1 && after == AfterLast::ping_pong) done = std::fmod(done, 1.0);
    return speed.distance_at(done);
}

Curve::Curve(const Path& path) {
    std::vector<Value> corners;
    for (const Value& point : path.points) {  // twice the same place would have no direction
        if (corners.empty() || distance(corners.back(), point) > 1e-4f) corners.push_back(point);
    }
    if (path.closed && corners.size() > 2) {
        if (distance(corners.front(), corners.back()) > 1e-4f) corners.push_back(corners.front());
    }
    if (corners.size() < 2) {
        points_ = corners.empty() ? std::vector<Value>{Value{}} : corners;
        return;
    }
    const bool is_round = path.closed && corners.size() > 3;
    std::vector<Value> line{corners.front()};
    const auto count = static_cast<int>(corners.size());
    for (int i = 0; i + 1 < count; ++i) {
        const auto corner = [&](int index) {
            if (is_round) index = (index + count - 1) % (count - 1);  // the last one is the first one again
            if (index < 0) return Value{2 * corners[0][0] - corners[1][0], 2 * corners[0][1] - corners[1][1]};
            if (index >= count) {
                const Value &last = corners[static_cast<std::size_t>(count - 1)], &before = corners[static_cast<std::size_t>(count - 2)];
                return Value{2 * last[0] - before[0], 2 * last[1] - before[1]};
            }
            return corners[static_cast<std::size_t>(index)];
        };
        constexpr int steps = 32;
        for (int step = 1; step <= steps; ++step) {
            const float part = static_cast<float>(step) / steps;
            const Value a = corner(i), b = corner(i + 1);
            line.push_back(path.rounded && count > 2 ? rounded_step(corner(i - 1), a, b, corner(i + 2), part)
                                                     : Value{std::lerp(a[0], b[0], part), std::lerp(a[1], b[1], part)});
        }
    }

    std::vector<double> at{0.0};
    for (std::size_t i = 1; i < line.size(); ++i) at.push_back(at.back() + distance(line[i - 1], line[i]));
    length_ = at.back();
    const std::size_t wanted = std::min<std::size_t>(4000, line.size() * 4);
    std::size_t next = 1;
    for (std::size_t i = 0; i <= wanted; ++i) {
        const double far = length_ * static_cast<double>(i) / static_cast<double>(wanted);
        while (next + 1 < line.size() && at[next] < far) ++next;
        const double step = at[next] - at[next - 1];
        const auto part = static_cast<float>(step > 0 ? std::clamp((far - at[next - 1]) / step, 0.0, 1.0) : 0.0);
        points_.push_back({std::lerp(line[next - 1][0], line[next][0], part), std::lerp(line[next - 1][1], line[next][1], part)});
    }
}

Value Curve::at(double part) const {
    if (points_.size() < 2) return points_.front();
    const double place = std::clamp(part, 0.0, 1.0) * static_cast<double>(points_.size() - 1);
    const std::size_t i = std::min(static_cast<std::size_t>(place), points_.size() - 2);
    const auto t = static_cast<float>(place - static_cast<double>(i));
    return {std::lerp(points_[i][0], points_[i + 1][0], t), std::lerp(points_[i][1], points_[i + 1][1], t)};
}

float Curve::heading(double part) const {
    if (points_.size() < 2) return 0;
    // Looks a little back and ahead, so a sharp corner is a quick turn and not a jump.
    const Value a = at(std::max(0.0, part - 0.008)), b = at(std::min(1.0, part + 0.008));
    return std::atan2(b[1] - a[1], b[0] - a[0]) * 180.0f / std::numbers::pi_v<float>;
}

std::shared_ptr<const Curve> curve_of(const Path& path) {
    struct Known {
        std::vector<Value> points;
        bool rounded, closed;
        std::shared_ptr<const Curve> curve;
    };
    static std::mutex mutex;
    static std::list<Known> known;  // the last used one first
    const std::scoped_lock lock(mutex);
    const auto found = std::ranges::find_if(known, [&](const Known& one) { return one.rounded == path.rounded && one.closed == path.closed && one.points == path.points; });
    if (found != known.end()) {
        known.splice(known.begin(), known, found);
    } else {
        known.push_front({path.points, path.rounded, path.closed, std::make_shared<const Curve>(path)});
        if (known.size() > 64) known.pop_back();
    }
    return known.front().curve;
}

}  // namespace animation
