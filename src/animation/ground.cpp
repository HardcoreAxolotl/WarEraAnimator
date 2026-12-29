#include "animation/ground.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <tuple>

namespace animation {

constexpr float along_shore = 3.0f;    // added right next to it, less and less farther away

float distance(Spot a, Spot b) { return std::hypot(b.x - a.x, b.y - a.y); }

static Spot between(Spot a, Spot b, float part) { return {std::lerp(a.x, b.x, part), std::lerp(a.y, b.y, part)}; }

void Box::add(Spot spot) {
    left = std::min(left, spot.x), right = std::max(right, spot.x);
    top = std::min(top, spot.y), bottom = std::max(bottom, spot.y);
}

void Box::grow(float more) { left -= more, top -= more, right += more, bottom += more; }

int Ground::column(float x) const { return std::clamp(static_cast<int>((x - box_.left) / square_), 0, columns_ - 1); }
int Ground::row(float y) const { return std::clamp(static_cast<int>((y - box_.top) / square_), 0, rows_ - 1); }

Ground::Ground(IsBad is_bad, Box box, float square, float room, const std::vector<Spot>* near, float near_distance, float wrong_price)
    : is_bad_(std::move(is_bad)), box_(box), square_(square), wrong_price_(wrong_price) {
    columns_ = std::max(2, static_cast<int>((box.right - box.left) / square) + 1);
    rows_ = std::max(2, static_cast<int>((box.bottom - box.top) / square) + 1);
    const std::size_t count = index(0, rows_);
    bad_.assign(count, 0);
    price_.assign(count, near ? -1.0f : 1.0f);
    if (near) {
        const int reach = static_cast<int>(near_distance / square) + 1;
        const auto open = [&](Spot spot) {
            const int x = column(spot.x), y = row(spot.y);
            for (int dy = std::max(0, y - reach); dy <= std::min(rows_ - 1, y + reach); ++dy) {
                std::fill_n(price_.begin() + static_cast<std::ptrdiff_t>(index(std::max(0, x - reach), dy)), std::min(columns_ - 1, x + reach) - std::max(0, x - reach) + 1, 1.0f);
            }
        };
        for (std::size_t i = 1; i < near->size(); ++i) {
            const Spot a = (*near)[i - 1], b = (*near)[i];
            const int steps = 1 + static_cast<int>(distance(a, b) / std::max(near_distance * 0.5f, square));
            for (int step = 0; step <= steps; ++step) open(between(a, b, static_cast<float>(step) / static_cast<float>(steps)));
        }
    }
    if (!is_bad_) return;

    // How far the wrong ground is, in squares: once from the top left and once from the bottom right.
    constexpr float far = 1e6f;
    std::vector<float> away(count, far);
    for (int y = 0; y < rows_; ++y) {
        for (int x = 0; x < columns_; ++x) {
            if (price_[index(x, y)] < 0) continue;
            const Spot at = middle(x, y);
            int wrong = is_bad_(at) ? 2 : 0;
            const float side = square_ * 0.3f;
            for (const Spot part : {Spot{-side, -side}, Spot{side, -side}, Spot{-side, side}, Spot{side, side}}) wrong += is_bad_({at.x + part.x, at.y + part.y});
            bad_[index(x, y)] = wrong >= 3;
            if (wrong >= 3) away[index(x, y)] = 0;
            else if (wrong > 0) away[index(x, y)] = 0.5f;
        }
    }
    const auto spread = [&](int x, int y, int way) {
        float& here = away[index(x, y)];
        const auto look = [&](int dx, int dy, float step) {
            if (x + dx >= 0 && x + dx < columns_ && y + dy >= 0 && y + dy < rows_) here = std::min(here, away[index(x + dx, y + dy)] + step);
        };
        look(-way, 0, 1), look(0, -way, 1), look(-way, -way, 1.4142f), look(way, -way, 1.4142f);
    };
    for (int y = 0; y < rows_; ++y) for (int x = 0; x < columns_; ++x) spread(x, y, 1);
    for (int y = rows_ - 1; y >= 0; --y) for (int x = columns_ - 1; x >= 0; --x) spread(x, y, -1);
    for (std::size_t i = 0; i < count; ++i) {
        if (price_[i] < 0) continue;
        const float free = std::max(0.0f, away[i] - 0.5f) * square_;
        const float near_it = std::max(0.0f, 1 - free / std::max(room, square_));
        price_[i] = bad_[i] ? wrong_price_ : 1 + along_shore * near_it * near_it;
    }
}

float Ground::cost(Spot from, Spot to) const {
    const float far = distance(from, to);
    const int steps = 1 + static_cast<int>(far / (square_ * 0.45f));
    float sum = 0;
    for (int i = 0; i <= steps; ++i) {
        const Spot at = between(from, to, static_cast<float>(i) / static_cast<float>(steps));
        const float price = price_[index(column(at.x), row(at.y))];
        sum += price < 0 || is_bad(at) ? wrong_price_ : std::min(price, 1 + along_shore);
    }
    return sum / static_cast<float>(steps + 1) * far;
}

bool Ground::is_free(Spot from, Spot to) const {
    if (!is_bad_) return true;
    const int steps = 1 + static_cast<int>(distance(from, to) / (square_ * 0.45f));
    for (int i = 0; i <= steps; ++i) if (is_bad_(between(from, to, static_cast<float>(i) / static_cast<float>(steps)))) return false;
    return true;
}

Spot Ground::nearest_good(Spot spot) const {
    if (!is_bad(spot)) return spot;
    Spot best = spot;
    float closest = std::numeric_limits<float>::max();
    for (int y = 0; y < rows_; ++y) {
        for (int x = 0; x < columns_; ++x) {
            const float price = price_[index(x, y)];
            if (price < 0 || bad_[index(x, y)] || price > 1 + along_shore * 0.8f) continue;  // not on the very edge
            const Spot at = middle(x, y);
            if (const float far = distance(at, spot); far < closest && !is_bad_(at)) {
                closest = far;
                best = at;
            }
        }
    }
    return best;
}

std::vector<Spot> Ground::reachable(Spot from) const {
    std::vector<Spot> spots;
    std::vector<char> seen(bad_.size(), 0);
    std::vector<std::pair<int, int>> open{{column(from.x), row(from.y)}};
    seen[index(open[0].first, open[0].second)] = 1;
    for (std::size_t i = 0; i < open.size(); ++i) {
        const auto [x, y] = open[i];
        spots.push_back(middle(x, y));
        for (const auto& [dx, dy] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            const int to_x = x + dx, to_y = y + dy;
            if (to_x < 0 || to_y < 0 || to_x >= columns_ || to_y >= rows_) continue;
            const std::size_t to = index(to_x, to_y);
            if (seen[to] || bad_[to] || price_[to] < 0) continue;
            seen[to] = 1;
            open.emplace_back(to_x, to_y);
        }
    }
    return spots;
}

std::vector<Spot> Ground::way(Spot from, Spot to) const {
    // The cheapest way over the squares (A*).
    const int start_x = column(from.x), start_y = row(from.y), goal_x = column(to.x), goal_y = row(to.y);
    std::vector<float> best(bad_.size(), std::numeric_limits<float>::max());
    std::vector<int> before(bad_.size(), -1);
    const auto left_over = [&](int x, int y) {  // the shortest way there with steps in 8 directions
        const auto dx = static_cast<float>(std::abs(goal_x - x)), dy = static_cast<float>(std::abs(goal_y - y));
        return std::max(dx, dy) + 0.4142f * std::min(dx, dy);
    };
    using Entry = std::tuple<float, int, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
    best[index(start_x, start_y)] = 0;
    open.emplace(left_over(start_x, start_y), start_x, start_y);
    while (!open.empty()) {
        const auto [guess, x, y] = open.top();
        open.pop();
        if (x == goal_x && y == goal_y) break;
        const float so_far = best[index(x, y)], price = std::max(1.0f, price_[index(x, y)]);
        if (guess > so_far + left_over(x, y) + 0.01f) continue;  // an old entry
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const int to_x = x + dx, to_y = y + dy;
                if ((dx == 0 && dy == 0) || to_x < 0 || to_y < 0 || to_x >= columns_ || to_y >= rows_) continue;
                const std::size_t next = index(to_x, to_y);
                if (price_[next] < 0) continue;
                const float cost = so_far + (dx != 0 && dy != 0 ? 1.4142f : 1.0f) * (price + price_[next]) / 2;
                if (cost >= best[next]) continue;
                best[next] = cost;
                before[next] = static_cast<int>(index(x, y));
                open.emplace(cost + left_over(to_x, to_y), to_x, to_y);
            }
        }
    }
    std::vector<Spot> steps{to};
    for (int at = before[index(goal_x, goal_y)]; at >= 0; at = before[static_cast<std::size_t>(at)]) steps.push_back(middle(at % columns_, at / columns_));
    if (steps.size() > 1) steps.back() = from;
    else steps.push_back(from);
    std::ranges::reverse(steps);

    // Pull the string tight: go straight wherever that is not more expensive.
    std::vector<float> so_far{0};
    for (std::size_t i = 1; i < steps.size(); ++i) so_far.push_back(so_far.back() + cost(steps[i - 1], steps[i]));
    std::vector<Spot> corners{from};
    for (std::size_t i = 0; i + 1 < steps.size();) {
        const auto works = [&](std::size_t next) { return cost(steps[i], steps[next]) <= (so_far[next] - so_far[i]) * 1.002f + square_ * 0.01f; };
        std::size_t good = i + 1, step = 1;
        while (good + step < steps.size() && works(good + step)) good += step, step *= 2;
        for (; step > 0; step /= 2) if (good + step < steps.size() && works(good + step)) good += step;
        corners.push_back(steps[good]);
        i = good;
    }
    return corners;
}

std::vector<Spot> find_way(const IsBad& is_bad, const std::vector<Spot>& stops, float length, float room, float wrong_price) {
    if (!is_bad || stops.size() < 2) return stops;
    std::vector<Spot> best;
    float least = std::numeric_limits<float>::max();
    for (const float margin : {0.7f, 2.5f, 7.0f}) {
        Box box{stops[0].x, stops[0].y, stops[0].x, stops[0].y};
        for (const Spot& stop : stops) box.add(stop);
        const float extent = std::max({box.right - box.left, box.bottom - box.top, length * 6});
        box.grow(extent * margin);
        const float side = std::max(box.right - box.left, box.bottom - box.top), finest = length * 0.3f;
        const float square = std::max(finest, side / 170);
        const Ground ground(is_bad, box, square, room, nullptr, 0, wrong_price);
        std::vector<Spot> good_stops;
        for (const Spot& stop : stops) good_stops.push_back(ground.nearest_good(stop));
        const auto through = [&](const Ground& over, std::vector<Spot> all) {
            std::vector<Spot> way{all.front()};
            for (std::size_t i = 1; i < all.size(); ++i) {
                const std::vector<Spot> leg = over.way(all[i - 1], all[i]);
                way.insert(way.end(), leg.begin() + 1, leg.end());
            }
            return way;
        };
        std::vector<Spot> way = through(ground, good_stops);
        const auto measure = [&](const std::vector<Spot>& line) {
            std::pair<float, float> sums{0, 0};  // all of it, and what is on the wrong ground
            for (std::size_t i = 1; i < line.size(); ++i) {
                const float far = distance(line[i - 1], line[i]);
                const int steps = 1 + static_cast<int>(far / finest);
                int wrong = 0;
                for (int step = 0; step < steps; ++step) wrong += is_bad(between(line[i - 1], line[i], (static_cast<float>(step) + 0.5f) / static_cast<float>(steps)));
                sums.first += far;
                sums.second += far * static_cast<float>(wrong) / static_cast<float>(steps);
            }
            return sums;
        };
        // Again with small squares, but only close to the way that was found.
        if (square > finest * 1.5f) {
            const Ground fine(is_bad, box, std::max(finest, square / 5), room, &way, square * 2.5f, wrong_price);
            std::vector<Spot> better = through(fine, good_stops);
            if (measure(better).second <= measure(way).second) way = std::move(better);
        }
        const auto [all, wrong] = measure(way);
        const float price = all + wrong * wrong_price;
        if (price < least) {
            least = price;
            best = std::move(way);
        }
        if (wrong <= length * 0.5f) break;
    }
    return best;
}

std::vector<Spot> spread_out(const std::vector<Spot>& line, std::size_t count, double& length) {
    std::vector<double> at{0.0};
    for (std::size_t i = 1; i < line.size(); ++i) at.push_back(at.back() + distance(line[i - 1], line[i]));
    length = at.back();
    std::vector<Spot> out;
    std::size_t i = 1;
    for (std::size_t n = 0; n < count; ++n) {
        if (line.size() < 2) {
            out.push_back(line.front());
            continue;
        }
        const double wanted = length * static_cast<double>(n) / static_cast<double>(count - 1);
        while (i + 1 < line.size() && at[i] < wanted) ++i;
        const double step = at[i] - at[i - 1];
        out.push_back(between(line[i - 1], line[i], static_cast<float>(step > 0 ? std::clamp((wanted - at[i - 1]) / step, 0.0, 1.0) : 0.0)));
    }
    return out;
}

std::vector<Spot> round_corners(const std::vector<Spot>& line, int reach, const std::function<bool(Spot)>& is_good) {
    const int count = static_cast<int>(line.size());
    if (count < 3 || reach < 1) return line;
    std::vector<Spot> round = line;
    std::vector<double> x(line.size() + 1), y(line.size() + 1);
    for (int pass = 0; pass < 4; ++pass) {
        for (std::size_t i = 0; i < line.size(); ++i) x[i + 1] = x[i] + round[i].x, y[i + 1] = y[i] + round[i].y;
        for (int i = 1; i + 1 < count; ++i) {
            const int wide = std::min({reach, i, count - 1 - i});  // the ends stay where they are
            const auto from = static_cast<std::size_t>(i - wide), to = static_cast<std::size_t>(i + wide + 1);
            round[static_cast<std::size_t>(i)] = {static_cast<float>((x[to] - x[from]) / (2 * wide + 1)), static_cast<float>((y[to] - y[from]) / (2 * wide + 1))};
        }
    }
    if (!is_good) return round;
    // Where the round corner is on the wrong ground, go back to the sharp one, little by little.
    std::vector<float> part(line.size(), 1.0f);
    std::vector<Spot> out = round;
    std::vector<char> may_be_bad(line.size());
    for (std::size_t i = 0; i < line.size(); ++i) may_be_bad[i] = !is_good(line[i]);
    for (int tries = 0; tries < 8; ++tries) {
        bool all_good = true;
        std::vector<float> next = part;
        for (int i = 0; i < count; ++i) {
            if (may_be_bad[static_cast<std::size_t>(i)] || is_good(out[static_cast<std::size_t>(i)])) continue;
            all_good = false;
            const float here = part[static_cast<std::size_t>(i)] * (tries < 6 ? 0.6f : 0.0f);
            const int wide = reach * 2;
            for (int j = std::max(0, i - wide); j <= std::min(count - 1, i + wide); ++j) {
                const float away = static_cast<float>(std::abs(j - i)) / static_cast<float>(wide);
                next[static_cast<std::size_t>(j)] = std::min(next[static_cast<std::size_t>(j)], std::lerp(here, 1.0f, away * away * (3 - 2 * away)));
            }
        }
        if (all_good) break;
        part = std::move(next);
        for (std::size_t i = 0; i < line.size(); ++i) out[i] = between(line[i], round[i], part[i]);
    }
    return out;
}

}  // namespace animation
