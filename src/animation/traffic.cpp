#include "animation/traffic.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numeric>

namespace animation {

constexpr float room_around = 0.14f;  // that units keep free between each other
constexpr float catches_up = 0.45f;   // how eagerly they get back to their place in the formation
constexpr float top_speed = 1.4f;
constexpr float turning = 0.55f;       // radians in the time that one length usually takes
constexpr float brakes = 0.35f;       // before a turn
constexpr double tick = 0.25;         // time between two decisions
constexpr float cell = 0.05f;         // lanes are cut into pieces of this length
constexpr int gears = 8;              // in gear 3 a unit drives 3 cells in one tick; it changes one gear at a time

Spot Lane::at(float done) const {
    const float index = std::clamp(done / step, 0.0f, static_cast<float>(points.size() - 1));
    const std::size_t i = std::min(static_cast<std::size_t>(index), points.size() - 2);
    const float part = index - static_cast<float>(i);
    return {std::lerp(points[i].x, points[i + 1].x, part), std::lerp(points[i].y, points[i + 1].y, part)};
}

Spot Lane::direction(float done) const {
    const float reach = std::min(0.6f, length() / 2);
    const float middle = std::clamp(done, reach, length() - reach);
    const Spot a = at(middle - reach), b = at(middle + reach);
    const float far = distance(a, b);
    return far < 1e-5f ? Spot{1, 0} : Spot{(b.x - a.x) / far, (b.y - a.y) / far};
}

double Traffic::leader(double time) const {
    // Speeds up evenly to 1, and then keeps going.
    const double until = 1.0 / speeding_up_;
    return time <= 0 ? 0 : time < until ? speeding_up_ * time * time / 2 : until / 2 + (time - until);
}

namespace {

// One bit for every cell of a lane.
using Bits = std::vector<std::uint64_t>;

// Adds `from`, moved `by` cells back, to `to`.
void add_moved(Bits& to, const Bits& from, int by) {
    for (std::size_t i = 0; i < to.size(); ++i) {
        std::uint64_t bits = from[i] >> by;
        if (by > 0 && i + 1 < from.size()) bits |= from[i + 1] << (64 - by);
        to[i] |= bits;
    }
}

bool has(const Bits& bits, int at) { return bits[static_cast<std::size_t>(at / 64)] >> (at % 64) & 1; }

}  // namespace

float apart(const Footprint& a, const Footprint& b, float width) {
    const float c = std::abs(a.direction.x * b.direction.x + a.direction.y * b.direction.y), s = std::sqrt(std::max(0.0f, 1 - c * c));
    const float x = b.at.x - a.at.x, y = b.at.y - a.at.y;
    const float front = (x * a.direction.x + y * a.direction.y) / (0.5f + 0.5f * c + 0.5f * width * s + room_around);
    const float side = (y * a.direction.x - x * a.direction.y) / (0.5f * width + 0.5f * s + 0.5f * width * c + room_around);
    return std::sqrt(front * front + side * side);
}

// One after another, the units look for the best way to drive their lane. Everyone knows exactly where the ones
// before them will be at any time, so they never get into a place that they cannot get out of again.
Traffic::Traffic(const std::vector<Lane>& lanes, float width, float way_length) {
    step_ = tick;
    const std::size_t count = lanes.size();
    speeding_up_ = 1.0f / (2 * std::clamp(way_length * 0.10f, 1.2f, 8.0f));
    const float slowing_down = 1.0f / (2 * std::clamp(way_length * 0.14f, 1.5f, 10.0f));
    std::vector<std::size_t> order(count);
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::ranges::sort(order, {}, [&](std::size_t i) { return lanes[i].order; });

    std::vector<std::vector<Footprint>> known;  // where the ones before are, at every tick
    std::vector<Bits> free_cells;          // for every tick
    std::vector<Bits> good;                // for every tick and gear: from here it can still get to its place
    done_.resize(count);
    arrives_.assign(count, 0);
    std::size_t last_arrival = 0;
    for (const std::size_t unit : order) {
        const Lane& lane = lanes[unit];
        const float length = lane.length();
        const int cells = std::max(1, static_cast<int>(std::lround(length / cell)));
        const float real_cell = length / static_cast<float>(cells);
        const std::size_t words = static_cast<std::size_t>(cells) / 64 + 1;
        std::vector<Footprint> poses;
        for (int i = 0; i <= cells; ++i) poses.push_back({lane.at(static_cast<float>(i) * real_cell), lane.direction(static_cast<float>(i) * real_cell)});
        const Footprint last{lane.points.back(), lane.facing};
        std::vector<float> top(poses.size(), top_speed);  // slower in sharp turns
        const int around = static_cast<int>(0.4f / cell);
        for (int i = around; i + around <= cells; ++i) {
            const Spot a = poses[static_cast<std::size_t>(i - around)].direction, b = poses[static_cast<std::size_t>(i + around)].direction;
            const float turn = std::abs(std::atan2(a.x * b.y - a.y * b.x, a.x * b.x + a.y * b.y)) / 0.8f;
            top[static_cast<std::size_t>(i)] = std::clamp(turning / std::max(turn, 1e-3f), 0.1f, top_speed);
        }
        const std::vector<float> exact_top = top;
        for (int i = 0; i <= cells; ++i) {  // also a bit before and after it
            for (int j = std::max(0, i - around); j <= std::min(cells, i + around); ++j) top[static_cast<std::size_t>(i)] = std::min(top[static_cast<std::size_t>(i)], exact_top[static_cast<std::size_t>(j)]);
        }
        for (std::size_t i = top.size() - 1; i-- > 0;) top[i] = std::min(top[i], std::sqrt(top[i + 1] * top[i + 1] + 2 * brakes * real_cell));
        const double behind = std::max(0.0f, lane.along.front() - lane.place) + std::max(0.0f, -lane.place);
        const auto ticks = static_cast<std::size_t>((static_cast<double>(length) * 1.6 + behind + 40) / tick) + last_arrival;

        std::vector<Bits> slow_enough(gears, Bits(words, 0));  // the cells where this gear is not too fast
        for (int gear = 0; gear < gears; ++gear) {
            for (int i = 0; i <= cells; ++i) {
                if (static_cast<float>(gear) <= top[static_cast<std::size_t>(i)] * static_cast<float>(tick) / real_cell + 1) slow_enough[static_cast<std::size_t>(gear)][static_cast<std::size_t>(i / 64)] |= std::uint64_t{1} << (i % 64);
            }
        }

        // Which cells are free at what time. If there is no way to keep the usual distance, try with less of it,
        // in the second half of the lane or in the first one.
        constexpr std::array<std::pair<float, float>, 9> distances{{{1, 1}, {1, 0.8f}, {0.8f, 1}, {1, 0.6f}, {0.6f, 1}, {0.6f, 0.6f}, {1, 0}, {0, 1}, {0, 0}}};
        for (const auto& [at_first, later] : distances) {
            Bits all(words, 0);
            for (int i = 0; i <= cells; ++i) all[static_cast<std::size_t>(i / 64)] |= std::uint64_t{1} << (i % 64);
            free_cells.assign(ticks + 1, all);
            for (std::size_t o = 0; o < known.size() && at_first + later > 0; ++o) {
                const std::vector<Footprint>& other = known[o];
                // Where they begin and end was decided before. Whoever stands close there may do that.
                const float limit = std::min({1.0f, 0.97f * apart(poses.front(), other.front(), width), 0.97f * apart(last, other.back(), width)});
                Bits blocked(words, 0);
                for (std::size_t time = 0; time <= ticks; ++time) {
                    if (time < other.size()) {
                        std::ranges::fill(blocked, 0);
                        const Footprint& there = other[time];
                        for (int i = 0; i <= cells;) {
                            const float far = distance(poses[static_cast<std::size_t>(i)].at, there.at) - (1.02f + room_around);
                            if (far > cell) {  // it cannot get there faster than in a straight line
                                i += std::max(1, static_cast<int>(far / real_cell));
                                continue;
                            }
                            if (apart(poses[static_cast<std::size_t>(i)], there, width) < std::min(limit, i * 2 < cells ? at_first : later)) blocked[static_cast<std::size_t>(i / 64)] |= std::uint64_t{1} << (i % 64);
                            ++i;
                        }
                    }
                    for (std::size_t w = 0; w < words; ++w) free_cells[time][w] &= ~blocked[w];
                }
            }

            // From the end to the beginning: from where, and how fast, is there still a way to the last cell?
            good.assign((ticks + 1) * gears, Bits(words, 0));
            good[ticks * gears][static_cast<std::size_t>(cells / 64)] = std::uint64_t{1} << (cells % 64);
            for (std::size_t time = ticks; time-- > 0;) {
                for (int gear = 0; gear < gears; ++gear) {
                    Bits& here = good[time * gears + static_cast<std::size_t>(gear)];
                    for (int next = std::max(0, gear - 1); next <= std::min(gears - 1, gear + 1); ++next) add_moved(here, good[(time + 1) * gears + static_cast<std::size_t>(next)], next);
                    for (std::size_t w = 0; w < words; ++w) here[w] &= free_cells[time][w] & slow_enough[static_cast<std::size_t>(gear)][w];
                }
            }
            if (!has(good[0], 0)) continue;
            const float least = std::min(at_first, later);
            squeezed_ += least > 0.9f ? 0 : least > 0.7f ? 1 : least > 0.5f ? 10 : 100;
            break;
        }

        // Now drive. Its place in the formation moves on, and it wants to be there.
        std::vector<float> done{0};
        int at = 0, gear = 0;
        float carry = 0;  // what the gears could not do exactly
        for (std::size_t time = 0; time < ticks && at < cells; ++time) {
            const float here = static_cast<float>(at) * real_cell;
            const std::size_t point = std::min(static_cast<std::size_t>(here / lane.step), lane.points.size() - 2);
            const float metric = std::clamp(lane.along[point + 1] - lane.along[point], lane.step * 0.4f, lane.step * 2.5f) / lane.step;
            const float along = std::lerp(lane.along[point], lane.along[point + 1], std::clamp(here / lane.step - static_cast<float>(point), 0.0f, 1.0f));
            const double now = static_cast<double>(time) * tick;
            const float pace = std::min(1.0f, static_cast<float>(now + tick) * speeding_up_);
            float wanted = std::clamp((pace + catches_up * (static_cast<float>(leader(now)) + lane.place - along)) / metric, 0.12f * pace, top[static_cast<std::size_t>(at)]);
            wanted = std::min(wanted, std::sqrt(2 * slowing_down * (length - here)) + 0.05f);
            const float exact = wanted * static_cast<float>(tick) / real_cell + carry;
            int best = -1;
            float least = 1e9f;
            for (int next = std::max(0, gear - 1); next <= std::min(gears - 1, gear + 1); ++next) {
                if (at + next > cells || !has(good[(time + 1) * gears + static_cast<std::size_t>(next)], at + next)) continue;
                if (const float wrong = std::abs(static_cast<float>(next) - exact); wrong < least) least = wrong, best = next;
            }
            if (best < 0) break;  // cannot happen: there is always a next step from a good one
            carry = std::clamp(exact - static_cast<float>(best), -0.5f, 0.5f);
            gear = best;
            at += best;
            done.push_back(static_cast<float>(at) * real_cell);
        }
        if (done.size() < 2) done.push_back(length);
        done.back() = length;
        // The gears make small jumps. Take the average of the moments around.
        for (int pass = 0; pass < 2; ++pass) {
            const std::vector<float> raw = done;
            const int size = static_cast<int>(raw.size());
            for (int i = 1; i + 1 < size; ++i) {
                const int wide = std::min({2, i, size - 1 - i});
                float sum = 0;
                for (int j = i - wide; j <= i + wide; ++j) sum += raw[static_cast<std::size_t>(j)];
                done[static_cast<std::size_t>(i)] = sum / static_cast<float>(2 * wide + 1);
            }
        }
        last_arrival = std::max(last_arrival, done.size() - 1);
        arrives_[unit] = static_cast<double>(done.size() - 1) * tick;
        std::vector<Footprint> places;
        for (const float far : done) places.push_back({lane.at(far), lane.direction(far)});
        places.back() = last;
        known.push_back(std::move(places));
        done_[unit] = std::move(done);
    }
    total_ = std::max(step_, *std::ranges::max_element(arrives_));
}

float Traffic::done(int unit, double time) const {
    const std::vector<float>& steps = done_[static_cast<std::size_t>(unit)];
    const double index = std::clamp(time / step_, 0.0, static_cast<double>(steps.size() - 1));
    const std::size_t i = std::min(static_cast<std::size_t>(index), steps.size() - 1), next = std::min(i + 1, steps.size() - 1);
    return std::lerp(steps[i], steps[next], static_cast<float>(index - static_cast<double>(i)));
}

}  // namespace animation
