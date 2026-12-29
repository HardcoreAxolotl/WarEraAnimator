#include "animation/march.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <list>
#include <mutex>
#include <numbers>
#include <queue>
#include <ranges>
#include <tuple>
#include <utility>

namespace animation {
namespace {

// ---------------------------------------------------------------- how groups behave

constexpr float gap_behind = 1.45f;  // from one unit to the next one behind it, in unit lengths
constexpr float gap_beside = 0.55f;  // free space between two units side by side
constexpr float most_while_rolling = 40;  // degrees between where a unit drives and where it looks
constexpr double time_to_turn = 4.0;       // on the spot, in the time that one length usually takes
constexpr double longest_wait = 0.16;  // the last one leaves this much later than the first one
constexpr double leaves_formation = 0.55;  // from here on everyone heads for their own place
constexpr double joins_formation = 0.40;   // until here, for units that start somewhere else
constexpr float ship_size = 3.1f;      // a landing ship compared to a tank
constexpr float ship_width = 0.46f;    // compared to its own length, like in units.hpp
constexpr double ship_speed = 1.7;     // compared to driving
constexpr double time_to_load = 0.11;  // the part of the whole time for driving onto the ships, and again for driving off
// Where they stand on the deck, in ship lengths. The first ones are in front.
constexpr std::array<Slot, 4> deck{Slot{0.14f, -0.105f}, Slot{0.14f, 0.105f}, Slot{-0.21f, -0.105f}, Slot{-0.21f, 0.105f}};

// ----------------------------------------------------------------

constexpr float gate = 0.9f;             // so far from the middle of a base they are fully there, in unit lengths
constexpr double most_waiting = 0.75;  // the last wave leaves after this part of the time, or it could not arrive

constexpr double pi = std::numbers::pi;

double smooth(double t) {
    t = std::clamp(t, 0.0, 1.0);
    return t * t * t * (t * (t * 6.0 - 15.0) + 10.0);
}

float random_at(int number) {
    auto n = static_cast<std::uint32_t>(number) * 0x9E3779B1u;
    n = (n ^ (n >> 15)) * 0x2C1B3C6Du;
    n = (n ^ (n >> 12)) * 0x297A2D39u;
    return static_cast<float>((n ^ (n >> 15)) & 0xFFFFFF) / 16777215.0f;
}

// Gives every unit one of the places, so that all the ways together (squared) are as short as possible. Then
// they do not cross. This is the "Hungarian algorithm": cost[unit][place], and the answer is a place for each unit.
std::vector<int> share_out(const std::vector<std::vector<double>>& cost) {
    const std::size_t n = cost.size();
    constexpr double far = std::numeric_limits<double>::max();
    std::vector<double> of_unit(n + 1, 0), of_place(n + 1, 0);
    std::vector<std::size_t> unit_at(n + 1, 0), came_from(n + 1, 0);
    for (std::size_t unit = 1; unit <= n; ++unit) {
        unit_at[0] = unit;
        std::size_t place = 0;
        std::vector<double> least(n + 1, far);
        std::vector<bool> used(n + 1, false);
        do {
            used[place] = true;
            const std::size_t here = unit_at[place];
            double step = far;
            std::size_t next = 0;
            for (std::size_t j = 1; j <= n; ++j) {
                if (used[j]) continue;
                const double price = cost[here - 1][j - 1] - of_unit[here] - of_place[j];
                if (price < least[j]) {
                    least[j] = price;
                    came_from[j] = place;
                }
                if (least[j] < step) {
                    step = least[j];
                    next = j;
                }
            }
            for (std::size_t j = 0; j <= n; ++j) {
                if (used[j]) {
                    of_unit[unit_at[j]] += step;
                    of_place[j] -= step;
                } else {
                    least[j] -= step;
                }
            }
            place = next;
        } while (unit_at[place] != 0);
        for (; place != 0; place = came_from[place]) unit_at[place] = unit_at[came_from[place]];
    }
    std::vector<int> answer(n, 0);
    for (std::size_t j = 1; j <= n; ++j) answer[unit_at[j] - 1] = static_cast<int>(j - 1);
    return answer;
}

// Trucks drive in one column, unless that would be longer than half of the way.
Formation usual_march(const Body& body, int count, float way) {
    if (body.likes_columns && static_cast<float>(count) * gap_behind > way * 0.5f && count > 4) return Formation::two_columns;
    return body.domain == Domain::land && body.likes_columns ? Formation::column
           : body.domain == Domain::land                     ? Formation::two_columns
                                                             : Formation::wedge;
}

Formation usual_camp(const Body& body, int count) {
    if (body.domain == Domain::air) return Formation::wedge;
    if (body.likes_columns) return Formation::block;
    return count > 8 && body.domain == Domain::land ? Formation::block : Formation::line;
}

}  // namespace

std::vector<Slot> make_formation(Formation formation, int count, float width) {
    const float beside = width + gap_beside;
    std::vector<Slot> slots;
    for (int i = 0; i < count; ++i) {
        const auto number = static_cast<float>(i);
        const int row = (i + 1) / 2;              // 0, 1, 1, 2, 2 ...
        const float hand = i % 2 == 0 ? -1.0f : 1.0f;
        Slot slot;
        switch (formation) {
            case Formation::column: slot = {-number * gap_behind, 0}; break;
            case Formation::two_columns: slot = {-static_cast<float>(i / 2) * gap_behind, hand * beside / 2}; break;
            case Formation::line: slot = {0, number * beside}; break;
            case Formation::echelon: slot = {-number * 0.75f, number * beside}; break;
            case Formation::block: {
                const int across = static_cast<int>(std::ceil(std::sqrt(static_cast<float>(count) * gap_behind / beside)));
                const int rows = (count + across - 1) / across;
                const int in_row = i / across == rows - 1 ? count - (rows - 1) * across : across;
                slot = {-static_cast<float>(i / across) * gap_behind,
                        (static_cast<float>(i % across) - static_cast<float>(in_row - 1) / 2) * beside};
                break;
            }
            case Formation::ring: {
                // Corner to corner, a unit needs this much room, whichever way the ring runs past it.
                const float room = std::hypot(1.0f, width) + 0.45f;
                const float radius = count < 2 ? 0.0f : room / (2 * std::sin(static_cast<float>(pi) / static_cast<float>(std::max(count, 2))));
                const float angle = 2 * static_cast<float>(pi) * number / static_cast<float>(count);
                slot = {std::cos(angle) * radius, std::sin(angle) * radius};
                break;
            }
            case Formation::loose: {
                // A sunflower, with every seed moved a little.
                const float angle = number * 2.39996f;
                const float radius = 1.05f * std::sqrt(number + 0.3f) * std::max(1.0f, beside);
                slot = {std::cos(angle) * radius + 0.12f * (random_at(i) - 0.5f), std::sin(angle) * radius + 0.12f * (random_at(i + 500) - 0.5f)};
                break;
            }
            default: slot = {-static_cast<float>(row) * 0.85f, hand * static_cast<float>(row) * beside}; break;  // a wedge
        }
        slots.push_back(slot);
    }
    Slot middle;
    for (const Slot& slot : slots) {
        middle.forward += slot.forward / static_cast<float>(count);
        middle.side += slot.side / static_cast<float>(count);
    }
    for (Slot& slot : slots) {
        slot.forward -= middle.forward;
        slot.side -= middle.side;
    }
    return slots;
}

std::optional<Route> route_of(const Scene& scene, Group& group) {
    const Object* path = scene.path_of(group.follows);
    if (!path || !scene.on_board(*path) || path->path.points.size() < 2) return std::nullopt;
    group.depart = path->path.depart;
    group.arrive = path->path.arrive;
    group.from_base = path->path.from_base;
    group.to_base = path->path.to_base;
    Route route{.points = {}, .speed = path->path.speed};
    Object walker;  // walks along the path at a steady pace, to see where it goes
    walker.follows = path->id;
    Scene still;
    still.frames_per_second = scene.frames_per_second;
    still.objects.push_back(*path);
    Object& copy = still.objects.back();
    copy.parent = 0;
    copy.path.speed = {};
    copy.path.after = AfterLast::stay;
    copy.path.depart = 0;
    copy.path.arrive = 400;
    // The path itself does not move while the group is on it.
    const Pose pose = pose_at(*path, path->path.depart, scene.frames_per_second);
    for (std::size_t i = 0; i < property_count; ++i) {
        copy.tracks[i].keys.clear();
        copy.tracks[i].base = pose.values[i];
    }
    copy.motions.clear();
    copy.effects.clear();
    for (int i = 0; i <= 400; ++i) {
        const auto place = still.path_place(walker, i);
        route.points.push_back({place->x, place->y});
    }
    group.from = route.points.front();
    group.to = route.points.back();
    return route;
}

double March::driven(double time) const {
    if (!route_) return time;
    // It keeps the speed that it had at the end, or gets it before the start.
    if (time < 0) return time * std::max(0.3f, route_->speed.speed_at(0));
    return route_->speed.distance_at(time) + std::max(0.0, time - 1) * std::max(0.3f, route_->speed.speed_at(1));
}

March::March(const Group& group, const Body& body, const IsLand& is_land, std::optional<Route> route) : group_(group), route_(std::move(route)) {
    group_.count = std::clamp(group_.count, 1, 200);
    group_.length = std::max(group_.length, 0.001f);
    group_.arrive = std::max(group_.arrive, group_.depart + 1);
    // Missiles hit a base, everybody else goes into it.
    if (group_.after == AfterArrival::explode) group_.to_base = 0;
    if (group_.to_base != 0) group_.after = body.domain == Domain::air ? AfterArrival::fly_on : AfterArrival::stand;
    if (group_.from_base != 0) group_.from_places.clear();
    if (group_.to_base != 0) group_.to_places.clear();
    if (group_.from_base != 0 || group_.to_base != 0) group_.march = Formation::column;  // the gate is narrow
    stops_ = group_.after == AfterArrival::stand;
    settles_ = group_.after == AfterArrival::explode;
    body_width_ = body.width;
    unit_ = group_.length * std::max(body.size, 0.001f);
    // Without a rule, and without wanting to go around it, all ground is good.
    if (!group_.allow_anywhere) group_.find_way = true;
    if (is_land && body.domain != Domain::air && group_.find_way) {
        is_bad_ = [&is_land, on_land = body.domain == Domain::land](Spot spot) { return is_land(spot.x, spot.y) != on_land; };
    }
    std::vector<Spot> stops{{group_.from[0], group_.from[1]}};
    for (const Value& place : group_.via) stops.push_back({place[0], place[1]});
    stops.push_back({group_.to[0], group_.to[1]});
    float straight = 0;
    for (std::size_t i = 1; i < stops.size(); ++i) straight += distance(stops[i - 1], stops[i]) / unit_;
    slots_ = make_formation(group_.march == Formation::automatic ? usual_march(body, group_.count, straight) : group_.march, group_.count, body.width);
    for (Slot& slot : slots_) slot = {slot.forward * group_.spacing, slot.side * group_.spacing};
    find_way(body);
    if (cut_off_ && take_ships(body, is_land)) {
        is_bad_ = nullptr;
        return;
    }
    if (cut_off_ && std::exchange(group_.by_ship, false)) {  // ships cannot do it. Maybe there is a long way over land
        cut_off_ = false;
        rest_of_way_.clear();
        bridges_.clear();
        water_ = 0;
        find_way(body);
    }
    if (cut_off_) group_.to_places.clear();  // they are on the other side
    if (cut_off_) group_.to_base = 0;
    if (group_.from_base != 0) leave_one_by_one();
    give_places(body);
    if (stops_) {
        make_lanes(body, false);
        if (traffic_->squeezed() > 0 && group_.to_base == 0) {
            // The first ones were in the way of the last ones. Share out the places in another way.
            auto before = std::tuple{std::move(lanes_), std::move(traffic_), std::move(centers_), camp_};
            make_lanes(body, true);
            if (traffic_->squeezed() >= std::get<1>(before)->squeezed()) std::tie(lanes_, traffic_, centers_, camp_) = std::move(before);
        }
    }
    is_bad_ = nullptr;  // is_land does not live longer than this
}

// ---------------------------------------------------------------- the way

void March::find_way(const Body& body) {
    float half = 0;  // how wide the formation is, to one side
    for (const Slot& slot : slots_) half = std::max(half, std::abs(slot.side));
    std::vector<Place> stops{{group_.from[0], group_.from[1]}};
    for (const Value& place : group_.via) stops.push_back({place[0], place[1]});
    stops.push_back({group_.to[0], group_.to[1]});
    if (route_) stops = route_->points | std::views::transform([](const Value& point) { return Place{point[0], point[1]}; }) | std::ranges::to<std::vector>();
    if (group_.after == AfterArrival::circle) {
        // The way ends on the edge of the circle, and there it already points along it.
        circle_ = group_.length * std::max(2.6f, half * 1.8f);
        const Place before = route_ ? stops.front() : stops[stops.size() - 2];
        Place& goal = stops.back();
        const float x = goal.x - before.x, y = goal.y - before.y;
        const float length = std::max(std::hypot(x, y), 0.001f);
        if (!route_) goal = {goal.x + y / length * circle_, goal.y - x / length * circle_};
    }
    const bool searches = !route_ && group_.find_way && is_bad_;
    std::vector<Place> corners = stops;
    if (searches) {
        const float room = unit_ * std::min(half + 0.8f, 5.0f);
        const bool can_sail = group_.by_ship && stops_ && body.domain == Domain::land;  // then nobody drives around a whole sea
        const auto too_wide = [&](const std::vector<Place>& line) {
            return std::ranges::any_of(wrong_runs(is_bad_, line, 0.1f * unit_, 0.5f * unit_), [&](const Run& run) { return run.to - run.from > group_.bridge; });
        };
        // With bridges, water costs little. But if that leads over too much of it, stay on land after all.
        if (group_.bridge > 0) corners = animation::find_way(is_bad_, stops, unit_, room, 6);
        if (group_.bridge <= 0 || too_wide(corners)) corners = animation::find_way(is_bad_, stops, unit_, room, can_sail ? 3.5f : 300);
        if (!group_.allow_anywhere) stop_at_shore(corners);
    }

    // Many points with the same distance between them, then round off the corners.
    double length = 0;
    spread_out(corners, 2, length);
    const auto points = static_cast<std::size_t>(std::clamp(length / unit_ * 8, 400.0, 3200.0)) + 1;
    const std::vector<Place> sharp = spread_out(corners, points, way_length_);
    way_ = sharp;
    // A wide formation needs a wide corner, or the units on the inside would have to go backwards.
    const auto count = static_cast<double>(points);
    const double wide = half * group_.length * 1.7 / std::max(way_length_, 1e-3) * count;
    const int reach = std::clamp(static_cast<int>(wide), static_cast<int>(route_ ? 2 : count * 0.03), static_cast<int>(count * 0.165));
    look_ahead_ = std::max(3.0, reach * 0.5);
    const auto find_bridges = [&] {
        if (!searches || group_.bridge <= 0) return;
        for (const Run& run : wrong_runs(is_bad_, way_, 0.05f * unit_, 0.3f * unit_)) {
            std::vector<Spot> line;
            for (int i = 0; i <= 12; ++i) line.push_back(on_way(std::lerp(run.from - 0.25f * unit_, run.to + 0.25f * unit_, static_cast<float>(i) / 12)));
            bridges_.push_back(std::move(line));
        }
    };
    if (corners.size() <= 2) {
        find_bridges();
        return;
    }
    std::function<bool(Spot)> is_good;
    if (is_bad_ && group_.find_way) {
        is_good = [this](Spot spot) {
            const float side = 0.3f * unit_;
            return !is_bad_(spot) && !is_bad_({spot.x + side, spot.y}) && !is_bad_({spot.x - side, spot.y}) && !is_bad_({spot.x, spot.y + side}) && !is_bad_({spot.x, spot.y - side});
        };
    }
    way_ = spread_out(round_corners(sharp, reach, is_good), points, way_length_);
    find_bridges();
}

void March::stop_at_shore(std::vector<Spot>& corners) {
    const std::vector<Run> runs = wrong_runs(is_bad_, corners, 0.1f * unit_, 0.5f * unit_);
    const auto is_too_wide = [&](const Run& run) { return run.to - run.from > group_.bridge; };
    const auto first = std::ranges::find_if(runs, is_too_wide);
    if (first == runs.end()) return;
    cut_off_ = true;
    for (const Run& run : runs) if (is_too_wide(run)) water_ = std::max(water_, run.to - first->from);
    const float shore = first->from;
    std::vector<Spot> before{corners.front()};
    float so_far = 0;
    for (std::size_t i = 1; i < corners.size(); ++i) {
        const float far = distance(corners[i - 1], corners[i]);
        if (rest_of_way_.empty() && so_far + far >= shore) {
            const float part = far > 0 ? (shore - so_far) / far : 0;
            const Spot edge{std::lerp(corners[i - 1].x, corners[i].x, part), std::lerp(corners[i - 1].y, corners[i].y, part)};
            before.push_back(edge);
            rest_of_way_.push_back(edge);
        }
        if (rest_of_way_.empty()) before.push_back(corners[i]);
        else rest_of_way_.push_back(corners[i]);
        so_far += far;
    }
    // Not with the nose in the water.
    float back = 0.8f * unit_;
    while (before.size() > 1 && back > 0) {
        const Spot end = before.back(), last = before[before.size() - 2];
        const float far = distance(last, end);
        if (far <= back) {
            before.pop_back();
        } else {
            before.back() = {std::lerp(end.x, last.x, back / far), std::lerp(end.y, last.y, back / far)};
        }
        back -= far;
    }
    if (before.size() < 2) before.push_back(before.back());
    corners = std::move(before);
}

bool March::is_on_bridge(Spot place) const {
    if (voyage_) return voyage_->before->is_on_bridge(place) || voyage_->after->is_on_bridge(place);
    return std::ranges::any_of(bridges_, [&](const std::vector<Spot>& line) { return std::ranges::any_of(line, [&](Spot spot) { return distance(spot, place) < 0.6f * unit_ + distance(line[0], line[1]); }); });
}

std::vector<std::vector<Spot>> March::all_bridges() const {
    if (!voyage_) return bridges_;
    std::vector<std::vector<Spot>> all = voyage_->before->bridges_;
    all.insert(all.end(), voyage_->after->bridges_.begin(), voyage_->after->bridges_.end());
    return all;
}

// ---------------------------------------------------------------- out of a base

// They stand in a column that begins in the base and goes back from there. Nobody sees it: whoever has not come out
// yet is not shown. A pause between two waves is a hole in the column. What flies simply leaves later.
void March::leave_one_by_one() {
    const int waves = std::clamp(group_.waves, 1, group_.count), each = (group_.count + waves - 1) / waves;
    const double time = group_.arrive - group_.depart, gap = gap_behind * std::max(1.0f, group_.spacing), length = std::max(way_length_ / unit_, 1.0);
    // From the first one of a wave to the first one of the next, compared to the whole time.
    const double pause = std::min(static_cast<double>(std::max(0, group_.wave_gap)) / time, most_waiting / std::max(1, waves - 1));
    if (stops_) {
        // The whole column has to drive past the gate in time, so a longer one drives faster, and needs a longer hole.
        const double column = length + (each - 1) * gap + 5;  // and speeding up takes some time too
        const double hole = std::max(each * gap, pause * column / (1 - pause * (waves - 1)));
        // The first wave speeds up in front of the gate, the others come through it with full speed.
        const double lost = std::min(std::clamp(0.1 * length, 1.2, 8.0) - 0.5, hole - each * gap);
        for (int i = 0; i < group_.count; ++i) slots_[static_cast<std::size_t>(i)] = {static_cast<float>(-(i % each * gap + i / each * hole - (i >= each ? lost : 0.0))), 0};
        return;
    }
    const double one = std::min(gap / length, most_waiting / std::max(1, group_.count));
    delay_.clear();
    for (int i = 0; i < group_.count; ++i) {
        slots_[static_cast<std::size_t>(i)] = {};
        delay_.push_back(time * (i % each * one + i / each * std::max(pause, each * one)));
    }
    longest_delay_ = std::ranges::max(delay_);
    if (const double most = most_waiting * time; longest_delay_ > most) {
        for (double& delay : delay_) delay *= most / longest_delay_;
        longest_delay_ = most;
    }
}

double March::along(int member, double frame, float size) const {
    if (!traffic_) return distance_at(member, frame) + slots_[static_cast<std::size_t>(member)].forward * group_.length * size;
    const Lane& lane = lanes_[static_cast<std::size_t>(member)];
    const float index = std::clamp(traffic_->done(member, traffic_time(frame)) / lane.step, 0.0f, static_cast<float>(lane.along.size() - 1));
    const std::size_t i = std::min(static_cast<std::size_t>(index), lane.along.size() - 2);
    return std::lerp(lane.along[i], lane.along[i + 1], index - static_cast<float>(i)) * unit_;
}

float March::shown(int member, double frame, float size) const {
    if (voyage_) return frame <= voyage_->boards ? voyage_->before->shown(member, frame, size) : frame >= voyage_->drives ? voyage_->after->shown(member, frame, size) : 1.0f;
    if (group_.from_base == 0 && group_.to_base == 0) return 1;
    const double now = along(std::clamp(member, 0, group_.count - 1), frame, size), reach = std::min(static_cast<double>(gate * unit_), 0.45 * way_length_);
    double out = 1;
    if (group_.from_base != 0) out = std::min(out, now / std::max(reach, 1e-6) - 0.02);
    if (group_.to_base != 0) out = std::min(out, (way_length_ - now) / std::max(reach, 1e-6));
    return out >= 0.98 ? 1.0f : static_cast<float>(std::max(0.0, out));
}

// ---------------------------------------------------------------- over the sea

bool March::take_ships(const Body& body, const IsLand& is_land) {
    const std::int32_t time = group_.arrive - group_.depart;
    if (!group_.by_ship || body.domain != Domain::land || !stops_ || rest_of_way_.size() < 2 || time < 12) return false;
    // Where the water ends.
    double rest = 0;
    spread_out(rest_of_way_, 2, rest);
    float so_far = 0;
    Spot landing = rest_of_way_.back();
    for (std::size_t i = 1; i < rest_of_way_.size(); ++i) {
        const float far = distance(rest_of_way_[i - 1], rest_of_way_[i]);
        if (so_far + far >= water_ && far > 0) {
            const float part = (water_ - so_far) / far;
            landing = {std::lerp(rest_of_way_[i - 1].x, rest_of_way_[i].x, part), std::lerp(rest_of_way_[i - 1].y, rest_of_way_[i].y, part)};
            break;
        }
        so_far += far;
    }
    const Spot leaving = rest_of_way_.front();

    Voyage voyage;
    const double load = std::max(1.0, std::floor(time * time_to_load));
    const double first = way_length_, sea = water_ / ship_speed, last = std::max(0.0, rest - water_);
    const double each = (time - 2 * load) / std::max(first + sea + last, 1e-6);
    voyage.boards = group_.depart + std::max(1, static_cast<std::int32_t>(first * each));
    voyage.sails = voyage.boards + static_cast<std::int32_t>(load);
    voyage.lands = std::min(group_.arrive - static_cast<std::int32_t>(load) - 1, voyage.sails + std::max(1, static_cast<std::int32_t>(sea * each)));
    voyage.drives = voyage.lands + static_cast<std::int32_t>(load);
    if (voyage.lands <= voyage.sails) return false;

    Group leg = group_;
    leg.by_ship = false;
    leg.to_base = 0;
    leg.to_places.clear();
    leg.to = {way_.back().x, way_.back().y};
    leg.arrive = voyage.boards;
    leg.camp = Formation::block;
    leg.face_ahead = true;
    // A place in between belongs to the side of the sea that it is closer to.
    std::erase_if(leg.via, [&](const Value& via) { return distance({via[0], via[1]}, way_.back()) > distance({via[0], via[1]}, landing); });
    voyage.before = std::make_shared<const March>(leg, body, is_land);

    leg = group_;
    leg.by_ship = false;
    leg.from_base = 0;
    leg.from_places.clear();
    std::erase_if(leg.via, [&](const Value& via) { return distance({via[0], via[1]}, way_.back()) <= distance({via[0], via[1]}, landing); });
    const Spot inland = [&] {  // a bit away from the beach, so there is room for them
        std::vector<Spot> all = rest_of_way_;
        const auto even = spread_out(all, 200, rest);
        const double wanted = std::min(rest, water_ + 2.0 * unit_);
        return even[static_cast<std::size_t>(std::clamp(wanted / std::max(rest, 1e-6) * 199, 0.0, 199.0))];
    }();
    leg.from = {inland.x, inland.y};
    leg.depart = voyage.drives;
    voyage.after = std::make_shared<const March>(leg, body, is_land);
    if (voyage.after->is_cut_off()) return false;

    Group fleet = group_;
    fleet.by_ship = false;
    fleet.from_base = fleet.to_base = 0;
    fleet.bridge = 0;
    fleet.find_way = true;
    fleet.via.clear();
    fleet.from_places.clear();
    fleet.to_places.clear();
    fleet.count = (group_.count + static_cast<int>(deck.size()) - 1) / static_cast<int>(deck.size());
    fleet.length = group_.length * ship_size;
    fleet.from = {leaving.x, leaving.y};
    fleet.to = {landing.x, landing.y};
    fleet.depart = voyage.sails;
    fleet.arrive = voyage.lands;
    fleet.march = Formation::line;
    fleet.camp = Formation::line;
    fleet.spacing = 1;
    fleet.face_ahead = true;
    voyage.ships = std::make_shared<const March>(fleet, Body{.domain = Domain::sea, .width = ship_width, .size = body.size}, is_land);
    if (voyage.ships->is_cut_off()) return false;  // it was only a lake
    voyage_ = std::move(voyage);
    cut_off_ = false;
    return true;
}

int March::ships() const { return voyage_ ? voyage_->ships->group_.count : 0; }
float March::ship_length() const { return ship_size; }
Stand March::ship_at(int ship, double frame, float size) const { return voyage_->ships->at(ship, frame, size); }
bool March::is_carried(int, double frame) const { return voyage_ && frame > voyage_->boards && frame < voyage_->drives; }

Stand March::on_deck(int member, double frame, float size) const {
    const Stand ship = ship_at(member / static_cast<int>(deck.size()), frame, size);
    const Slot& slot = deck[static_cast<std::size_t>(member) % deck.size()];
    const float length = group_.length * size * ship_size, angle = ship.heading * static_cast<float>(pi) / 180;
    const float c = std::cos(angle), s = std::sin(angle);
    Stand stand = ship;
    stand.x += (slot.forward * c - slot.side * s) * length;
    stand.y += (slot.forward * s + slot.side * c) * length;
    stand.speed = 0;
    return stand;
}

Stand March::crossing(int member, double frame, float size) const {
    const Voyage& voyage = *voyage_;
    if (frame <= voyage.boards) return voyage.before->at(member, frame, size);
    const float driven = voyage.before->at(member, voyage.boards, size).travelled;
    if (frame >= voyage.drives) {
        Stand stand = voyage.after->at(member, frame, size);
        stand.travelled += driven;
        return stand;
    }
    if (frame >= voyage.sails && frame <= voyage.lands) {
        Stand stand = on_deck(member, frame, size);
        stand.travelled = driven;
        return stand;
    }
    // Onto the ship over its stern, or off it over its bow, one row after the other.
    const bool boards = frame < voyage.sails;
    const Stand from = boards ? voyage.before->at(member, voyage.boards, size) : on_deck(member, voyage.lands, size);
    const Stand to = boards ? on_deck(member, voyage.sails, size) : voyage.after->at(member, voyage.drives, size);
    const Stand ship = ship_at(member / static_cast<int>(deck.size()), boards ? voyage.sails : voyage.lands, size);
    const float length = group_.length * size * ship_size, angle = ship.heading * static_cast<float>(pi) / 180;
    const float side = deck[static_cast<std::size_t>(member) % deck.size()].side * length, along = (boards ? -0.62f : 0.62f) * length;
    const Spot gate{ship.x + std::cos(angle) * along - std::sin(angle) * side, ship.y + std::sin(angle) * along + std::cos(angle) * side};
    const std::vector<Spot> line{{from.x, from.y}, gate, {to.x, to.y}};
    const float first = distance(line[0], line[1]), all = std::max(first + distance(line[1], line[2]), 1e-4f);
    const auto walk = [&](float far) {
        far = std::clamp(far, 0.0f, all);
        const std::size_t i = far <= first ? 0 : 1;
        const float part = i == 0 ? far / std::max(first, 1e-4f) : (far - first) / std::max(all - first, 1e-4f);
        return Spot{std::lerp(line[i].x, line[i + 1].x, part), std::lerp(line[i].y, line[i + 1].y, part)};
    };
    const double time = boards ? voyage.sails - voyage.boards : voyage.drives - voyage.lands;
    const double done = (frame - (boards ? voyage.boards : voyage.lands)) / time;
    const double late = 0.35 * static_cast<double>(static_cast<std::size_t>(member) % deck.size()) / static_cast<double>(deck.size() - 1);
    const float far = all * static_cast<float>(smooth((done - late) / 0.65));
    const Spot now = walk(far), behind = walk(far - 0.4f * unit_), ahead = walk(far + 0.4f * unit_);
    Stand stand{.x = now.x, .y = now.y};
    const float going = distance(behind, ahead) > 1e-4f ? std::atan2(ahead.y - behind.y, ahead.x - behind.x) * 180.0f / static_cast<float>(pi) : from.heading;
    // It turns while it starts and while it stops.
    const float turn = std::min(1.2f * unit_, 0.4f * all);
    const auto leaves = static_cast<float>(smooth(far / turn)), arrives = static_cast<float>(smooth(1 - (all - far) / turn));
    stand.heading = from.heading + std::remainder(going - from.heading, 360.0f) * leaves;
    stand.heading += std::remainder(to.heading - stand.heading, 360.0f) * arrives;
    stand.speed = far > 0.001f * all && far < 0.999f * all ? 0.8f : 0.0f;
    stand.travelled = driven + (boards ? far - all : far) / (group_.length * size);
    return stand;
}

March::Place March::direction(double distance) const {
    if (way_length_ < 1e-6) return {1, 0};
    const double last = static_cast<double>(way_.size() - 1);
    if (distance > way_length_ && circle_ > 0) {
        const Place end = direction(way_length_);
        const double angle = (distance - way_length_) / circle_;
        const auto c = static_cast<float>(std::cos(angle)), s = static_cast<float>(std::sin(angle));
        return {end.x * c - end.y * s, end.x * s + end.y * c};
    }
    // Looks a few points back and ahead, so that it turns slowly.
    const double at = std::clamp(distance / way_length_, 0.0, 1.0) * last;
    const auto look = [&](double index) {
        index = std::clamp(index, 0.0, last);
        const auto i = std::min(static_cast<std::size_t>(index), way_.size() - 2);
        const auto t = static_cast<float>(index - static_cast<double>(i));
        return Place{std::lerp(way_[i].x, way_[i + 1].x, t), std::lerp(way_[i].y, way_[i + 1].y, t)};
    };
    const Place a = look(at - look_ahead_), b = look(at + look_ahead_);
    const float length = std::max(std::hypot(b.x - a.x, b.y - a.y), 1e-6f);
    return {(b.x - a.x) / length, (b.y - a.y) / length};
}

March::Place March::on_way(double distance) const {
    if (distance <= 0 || way_length_ < 1e-6) {  // straight on, in front of the start and after the goal
        const Place ahead = direction(0);
        const auto d = static_cast<float>(distance);
        if (circle_ <= 0 || distance <= 0) return {way_.front().x + ahead.x * d, way_.front().y + ahead.y * d};
    }
    if (distance > way_length_) {
        const Place ahead = direction(way_length_), end = way_.back();
        const double more = distance - way_length_;
        if (circle_ <= 0) return {end.x + ahead.x * static_cast<float>(more), end.y + ahead.y * static_cast<float>(more)};
        const double angle = more / circle_;
        const auto forward = static_cast<float>(std::sin(angle)) * circle_, side = static_cast<float>(1.0 - std::cos(angle)) * circle_;
        return {end.x + ahead.x * forward - ahead.y * side, end.y + ahead.y * forward + ahead.x * side};
    }
    const double at = distance / way_length_ * static_cast<double>(way_.size() - 1);
    const auto i = std::min(static_cast<std::size_t>(at), way_.size() - 2);
    const auto t = static_cast<float>(at - static_cast<double>(i));
    return {std::lerp(way_[i].x, way_[i + 1].x, t), std::lerp(way_[i].y, way_[i + 1].y, t)};
}

// ---------------------------------------------------------------- places

bool March::fits(Spot place, float heading) const { return stands_well(is_bad_, {place.x, place.y, heading, unit_, unit_ * body_width_ * 0.3f}); }

// Places that are taken, or on the wrong ground, or cannot be reached, move to the nearest one that is fine.
std::vector<Spot> March::find_room(const std::vector<Spot>& wanted, const std::vector<Spot>& taken, Spot middle, float heading, float room, float extent) const {
    std::vector<Spot> found = wanted, used = taken;
    const auto is_taken = [&](Spot spot, float space) { return std::ranges::any_of(used, [&](Spot other) { return distance(spot, other) < space; }); };
    Box box{middle.x, middle.y, middle.x, middle.y};
    box.grow(extent + 9 * unit_);
    const Ground ground(is_bad_, box, std::max(0.3f * unit_, (box.right - box.left) / 130), unit_);
    std::vector<Spot> near;
    std::vector<char> can_be_reached;
    if (is_bad_) near = ground.reachable(ground.nearest_good(middle));
    // Between two squares that can both be reached there is no water, so close to one is good enough.
    const float close = std::max(0.3f * unit_, (box.right - box.left) / 130) * 0.8f;
    const auto is_connected = [&](Spot spot) { return !is_bad_ || std::ranges::any_of(near, [&](Spot other) { return std::abs(other.x - spot.x) < close && std::abs(other.y - spot.y) < close; }); };
    std::vector<std::size_t> homeless;
    for (std::size_t i = 0; i < wanted.size(); ++i) {
        if (!is_taken(wanted[i], room) && fits(wanted[i], heading) && is_connected(wanted[i])) used.push_back(wanted[i]);
        else homeless.push_back(i);
    }
    if (homeless.empty()) return found;
    if (!is_bad_) {  // only somebody else is in the way: look around in a growing spiral
        for (int i = 0; i < 6000; ++i) {
            const double turn = i * 2.39996, far = 0.34 * std::sqrt(i) * unit_;
            near.push_back({static_cast<float>(std::cos(turn) * far), static_cast<float>(std::sin(turn) * far)});
        }
    }
    for (const std::size_t i : homeless) {
        float closest = std::numeric_limits<float>::max();
        for (const float more : {1.35f, 1.15f, 1.0f}) {  // with enough space to drive between them, if there is any
            for (const Spot& one : near) {
                const Spot spot = is_bad_ ? one : Spot{wanted[i].x + one.x, wanted[i].y + one.y};
                // Close to where it wanted to be, and to the others.
                const float far = distance(spot, wanted[i]) + 0.5f * distance(spot, middle);
                if (far >= closest || is_taken(spot, room * more) || !fits(spot, heading)) continue;
                closest = far;
                found[i] = spot;
            }
            if (closest < std::numeric_limits<float>::max()) break;
        }
        used.push_back(found[i]);
    }
    return found;
}

void March::give_places(const Body& body) {
    const int count = group_.count;
    if (!delay_.empty()) {
        // Out of a base: that is known already.
    } else if (body.domain != Domain::air || settles_) {
        // The first ones leave first, or the ones behind would drive into them.
        const auto [last, first] = std::ranges::minmax(slots_, {}, &Slot::forward);
        const float long_way = first.forward - last.forward;
        longest_delay_ = count > 1 && long_way > 0.01f && !settles_ ? longest_wait * (group_.arrive - group_.depart) : 0.0;
        for (const Slot& slot : slots_) delay_.push_back(long_way > 0.01f ? longest_delay_ * (first.forward - slot.forward) / long_way : 0.0);
    } else {
        delay_.assign(static_cast<std::size_t>(count), 0.0);
    }

    const Place ahead = direction(way_length_);
    facing_ = group_.face_ahead ? static_cast<float>(std::atan2(ahead.y, ahead.x) * 180.0 / pi) : group_.facing;
    const double angle = facing_ * pi / 180.0;
    const auto c = static_cast<float>(std::cos(angle)), s = static_cast<float>(std::sin(angle));

    if (group_.to_base != 0) {
        // Into the base and on, so that the last one gets in too. The first one drives farthest.
        std::vector<int> order;
        for (int i = 0; i < count; ++i) order.push_back(i);
        std::ranges::stable_sort(order, std::ranges::greater{}, [&](int i) { return slots_[static_cast<std::size_t>(i)].forward; });
        camp_.assign(static_cast<std::size_t>(count), Offset{});
        const Spot end = way_.back();
        for (int rank = 0; rank < count; ++rank) {
            const float far = 0.3f + static_cast<float>(count - 1 - rank) * gap_behind;
            camp_[static_cast<std::size_t>(order[static_cast<std::size_t>(rank)])] = {(end.x - group_.to[0]) / unit_ + ahead.x * far, (end.y - group_.to[1]) / unit_ + ahead.y * far};
        }
        return;
    }
    std::vector<int> free_units;
    std::vector<Spot> taken, wanted;
    for (const auto& [member, place] : group_.to_places) if (member < count) taken.push_back({place[0], place[1]});
    for (int i = 0; i < count; ++i) if (!group_.to_places.contains(i)) free_units.push_back(i);
    float extent = 0;
    // The middle of the camp is the goal, or the shore if that is in the water.
    const Spot goal = is_bad_ && group_.find_way && !circle_ ? way_.back() : Spot{group_.to[0], group_.to[1]};
    std::vector<Spot> all;
    for (const Slot& slot : make_formation(group_.camp == Formation::automatic ? usual_camp(body, count) : group_.camp, count, body.width)) {
        const float forward = slot.forward * group_.spacing * unit_, side = slot.side * group_.spacing * unit_;
        all.push_back({goal.x + forward * c - side * s, goal.y + forward * s + side * c});
        extent = std::max(extent, std::hypot(forward, side));
    }
    const float room = std::max(1.02f, body.width + 0.35f) * std::min(1.0f, group_.spacing) * unit_;
    // Leave out the ones that are closest to a place that the user has given.
    for (const Spot& by_hand : taken) all.erase(std::ranges::min_element(all, {}, [&](Spot spot) { return distance(spot, by_hand); }));
    wanted = find_room(all, taken, goal, facing_, room, extent);

    camp_.assign(static_cast<std::size_t>(count), Offset{});
    if (free_units.empty()) return;
    // Who goes where.
    std::vector<std::vector<double>> cost(wanted.size(), std::vector<double>(wanted.size(), 0.0));
    for (std::size_t i = 0; i < free_units.size(); ++i) {
        const Slot& slot = slots_[static_cast<std::size_t>(free_units[i])];
        const Offset arrives{ahead.x * slot.forward - ahead.y * slot.side, ahead.y * slot.forward + ahead.x * slot.side};
        for (std::size_t j = 0; j < wanted.size(); ++j) {
            const double x = (wanted[j].x - goal.x) / unit_ - arrives.x, y = (wanted[j].y - goal.y) / unit_ - arrives.y;
            cost[i][j] = x * x + y * y;
        }
    }
    const std::vector<int> spot_of = share_out(cost);
    for (std::size_t i = 0; i < free_units.size(); ++i) {
        const Spot spot = wanted[static_cast<std::size_t>(spot_of[i])];
        camp_[static_cast<std::size_t>(free_units[i])] = {(spot.x - group_.to[0]) / unit_, (spot.y - group_.to[1]) / unit_};
    }
}

// ---------------------------------------------------------------- lanes

void March::make_lanes(const Body& body, bool last_to_the_edge) {
    traffic_.reset();
    lanes_.assign(static_cast<std::size_t>(group_.count), Lane{});
    centers_.clear();
    const int count = group_.count;
    const auto length = static_cast<float>(way_length_ / unit_);  // from here on, everything along the way is in unit lengths
    const bool careful = is_bad_ && group_.find_way;
    const IsBad is_bad = careful ? is_bad_ : IsBad{};

    // How much room there is to the left and the right of the way.
    float half = 0, front = 0;
    for (const Slot& slot : slots_) half = std::max(half, std::abs(slot.side)), front = std::max(front, slot.forward);
    std::array<std::vector<float>, 2> fits_beside;
    for (std::size_t hand = 0; hand < 2; ++hand) {
        std::vector<float>& parts = fits_beside[hand];
        parts.assign(way_.size(), 1.0f);
        if (!careful || half < 0.01f) continue;
        const float sign = hand == 0 ? -1.0f : 1.0f;
        for (std::size_t i = 0; i < way_.size(); ++i) {
            const Place ahead = direction(way_length_ * static_cast<double>(i) / static_cast<double>(way_.size() - 1));
            if (is_bad_(way_[i])) {  // there is no other way here, so it does not matter. But a bridge is narrow
                if (!bridges_.empty()) parts[i] = 0;
                continue;
            }
            float free = 0;
            const float edge = 0.5f * body.width + 0.1f;
            while (free < half + edge) {
                const float side = sign * (free + 0.2f) * unit_;
                if (is_bad_({way_[i].x - ahead.y * side, way_[i].y + ahead.x * side})) break;
                free += 0.2f;
            }
            parts[i] = std::clamp((free - edge) / half, 0.0f, 1.0f);
        }
        // They come together before the narrow place and not in it.
        const int reach = std::max(2, static_cast<int>(2.5f / std::max(length, 1.0f) * static_cast<float>(way_.size())));
        std::vector<float> least = parts;
        for (int i = 0; i < static_cast<int>(parts.size()); ++i) {
            for (int j = std::max(0, i - reach); j <= std::min(static_cast<int>(parts.size()) - 1, i + reach); ++j) {
                least[static_cast<std::size_t>(i)] = std::min(least[static_cast<std::size_t>(i)], parts[static_cast<std::size_t>(j)]);
            }
        }
        double sum = 0;
        std::vector<double> sums{0};
        for (const float part : least) sums.push_back(sum += part);
        for (int i = 0; i < static_cast<int>(parts.size()); ++i) {
            const int from = std::max(0, i - reach), to = std::min(static_cast<int>(parts.size()), i + reach + 1);
            parts[static_cast<std::size_t>(i)] = static_cast<float>((sums[static_cast<std::size_t>(to)] - sums[static_cast<std::size_t>(from)]) / (to - from));
        }
    }
    const auto beside = [&](float along, float side) {  // a place on the way, or in front of it or behind it
        const double far = static_cast<double>(along) * unit_;
        const auto i = static_cast<std::size_t>(std::clamp(along / std::max(length, 1e-3f), 0.0f, 1.0f) * static_cast<float>(way_.size() - 1));
        side *= fits_beside[side < 0 ? 0 : 1][i] * unit_;
        const Place middle = on_way(far), ahead = direction(far);
        return Spot{middle.x - ahead.y * side, middle.y + ahead.x * side};
    };

    // Where everyone starts. In their formation, but the first ones not farther than a part of the way.
    const Place start = way_.front(), first_ahead = direction(0);
    const float start_heading = std::atan2(first_ahead.y, first_ahead.x) * 180.0f / static_cast<float>(pi);
    // If there is not enough room behind the start, the first ones may stand farther along the way.
    const float needed = front - std::ranges::min_element(slots_, {}, &Slot::forward)->forward;
    float room_behind = 0;
    while (room_behind < needed && !(is_bad && is_bad({start.x - first_ahead.x * room_behind * unit_, start.y - first_ahead.y * room_behind * unit_}))) room_behind += 0.5f;
    const float part = room_behind >= needed + std::min(0.0f, 0.35f * length - front) - front ? 0.35f : 0.5f;
    const float back = std::min(0.0f, part * length - front);
    std::vector<Spot> wanted, taken;
    std::vector<int> free_units;
    float extent = 0;
    for (int i = 0; i < count; ++i) {
        const Slot& slot = slots_[static_cast<std::size_t>(i)];
        if (const auto by_hand = group_.from_places.find(i); by_hand != group_.from_places.end()) {
            taken.push_back({by_hand->second[0], by_hand->second[1]});
            continue;
        }
        free_units.push_back(i);
        wanted.push_back(beside(slot.forward + back, slot.side));
        extent = std::max(extent, distance(wanted.back(), start));
    }
    const float room = std::max(1.02f, body.width + 0.35f) * std::min(1.0f, group_.spacing) * unit_;
    const bool from_base = group_.from_base != 0, to_base = group_.to_base != 0;  // inside, the ground does not matter
    const std::vector<Spot> places = from_base ? wanted : find_room(wanted, taken, start, start_heading, room, extent);
    std::vector<Spot> starts(static_cast<std::size_t>(count));
    std::vector<char> in_line(static_cast<std::size_t>(count), 0);
    for (std::size_t i = 0; i < free_units.size(); ++i) {
        starts[static_cast<std::size_t>(free_units[i])] = places[i];
        in_line[static_cast<std::size_t>(free_units[i])] = distance(places[i], wanted[i]) < 0.01f * unit_;
    }
    for (const auto& [member, place] : group_.from_places) if (member < count) starts[static_cast<std::size_t>(member)] = {place[0], place[1]};

    // Ground around the start and around the goal, for the ways to and from the road.
    const auto ground_around = [&](bool at_goal) {
        const Spot middle = at_goal ? way_.back() : start;
        Box box{middle.x, middle.y, middle.x, middle.y};
        for (int i = 0; i < count; ++i) {
            const Value end = at_goal ? end_place(i, body.size) : Value{starts[static_cast<std::size_t>(i)].x, starts[static_cast<std::size_t>(i)].y};
            box.add({end[0], end[1]});
        }
        box.grow(std::max(10 * unit_, 0.4f * std::max(box.right - box.left, box.bottom - box.top)));
        return Ground(is_bad, box, std::max(0.25f * unit_, std::max(box.right - box.left, box.bottom - box.top) / 150), 0.8f * unit_);
    };
    const Ground start_ground = ground_around(false), goal_ground = ground_around(true);

    // Others that stand still: at the goal the ones that are already there, at the start the ones that leave later.
    struct Parked { Spot at; float c, s; };
    const auto park = [&](Spot at, float heading) { return Parked{at, std::cos(heading * static_cast<float>(pi) / 180), std::sin(heading * static_cast<float>(pi) / 180)}; };
    const auto touches = [&](const std::vector<Parked>& others, Spot spot) {  // when it is not known where it is heading
        return std::ranges::any_of(others, [&](const Parked& other) {
            const float x = (spot.x - other.at.x) / unit_, y = (spot.y - other.at.y) / unit_;
            const float front = (x * other.c + y * other.s) / 1.12f, side = (y * other.c - x * other.s) / (body.width + 0.25f);
            return front * front + side * side < 1;
        });
    };
    const auto crowd = [&](const std::vector<Parked>& others, Spot from, Spot to) {  // how many steps of this line touch somebody
        const float far = distance(from, to) / unit_;
        if (others.empty() || far < 0.01f) return 0;
        const Footprint here{{from.x / unit_, from.y / unit_}, {(to.x - from.x) / unit_ / far, (to.y - from.y) / unit_ / far}};
        const int steps = 1 + static_cast<int>(far * 3);
        int sum = 0;
        for (const Parked& other : others) {
            const Footprint there{{other.at.x / unit_, other.at.y / unit_}, {other.c, other.s}};
            const float x = there.at.x - here.at.x, y = there.at.y - here.at.y;
            const float along = x * here.direction.x + y * here.direction.y, beside = std::abs(y * here.direction.x - x * here.direction.y);
            if (beside > 1.2f || along < -1.2f || along > far + 1.2f) continue;
            for (int i = 0; i <= steps; ++i) {
                const float t = far * static_cast<float>(i) / static_cast<float>(steps);
                sum += apart({{here.at.x + here.direction.x * t, here.at.y + here.direction.y * t}, here.direction}, there, body.width) < 0.95f;
            }
        }
        return sum;
    };
    std::vector<Parked> parked, waiting;
    std::vector<int> order;
    for (int i = 0; i < count; ++i) order.push_back(i);

    // Where to join the way, or to leave it: not a long way around, but not across it either.
    const auto connect = [&](const Ground& ground, const std::vector<Parked>& others, Spot spot, float side, float from, float to, bool joins) {
        float best = joins ? from : to, least = std::numeric_limits<float>::max();
        for (int i = 0; i <= 60; ++i) {
            const float along = std::lerp(from, to, static_cast<float>(i) / 60);
            const Spot gate = beside(along, side);
            float price = 1.12f * ground.cost(spot, gate) / unit_ + (joins ? -along : along) + 3.0f * static_cast<float>(crowd(others, spot, gate));
            // Not back to where it came from.
            const Spot ahead = direction(static_cast<double>(along) * unit_);
            const float far = std::max(distance(spot, gate), 1e-3f), forward = ((spot.x - gate.x) * ahead.x + (spot.y - gate.y) * ahead.y) / far * (joins ? -1.0f : 1.0f);
            if (far > 0.1f * unit_) price += 4.0f * std::max(0.0f, 0.4f - forward);
            if (price < least) least = price, best = along;
        }
        return best;
    };
    const auto way_between = [&](const Ground& ground, const std::vector<Parked>& others, Spot from, Spot to) {
        const bool is_free = ground.is_free(from, to);
        if (crowd(others, from, to) == 0) return is_free ? std::vector<Spot>{from, to} : ground.way(from, to);
        Box box{from.x, from.y, from.x, from.y};
        box.add(to);
        box.grow(6 * unit_);
        const float square = std::max(0.25f * unit_, std::max(box.right - box.left, box.bottom - box.top) / 90);
        return Ground([&](Spot spot) { return (is_bad && is_bad(spot)) || touches(others, spot); }, box, square, 0.4f * unit_).way(from, to);
    };

    // First how far everyone joins, because that is also the order in which they drive.
    std::vector<float> joining(static_cast<std::size_t>(count)), first_along(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
        const auto n = static_cast<std::size_t>(i);
        const Slot& slot = slots_[n];
        joining[n] = std::clamp(slot.forward + back, 0.0f, length);
        if (!in_line[n]) {
            const float most = group_.from_places.contains(i) ? 0.5f * length : std::min(std::max(0.4f * length, joining[n] + 3), distance(starts[n], start) / unit_ + 4);
            joining[n] = connect(start_ground, {}, starts[n], slot.side, 0, most, true);
        }
        first_along[n] = in_line[n] ? slot.forward + back : joining[n] - distance(starts[n], beside(joining[n], slot.side)) / unit_;
    }
    std::ranges::stable_sort(order, std::ranges::greater{}, [&](int i) { return first_along[static_cast<std::size_t>(i)]; });
    // Whoever is locked in between others has to wait until those have left.
    std::vector<int> leaving;
    std::vector<int> left = order;
    while (!left.empty()) {
        std::size_t next = 0;
        int least = std::numeric_limits<int>::max();
        for (std::size_t n = 0; n < left.size() && least > 0; ++n) {
            std::vector<Parked> others;
            for (const int other : left) if (other != left[n]) others.push_back(park(starts[static_cast<std::size_t>(other)], start_heading));
            const auto unit = static_cast<std::size_t>(left[n]);
            const float side = slots_[unit].side;
            // Out of the crowd, and then some way along the road.
            int crowded = crowd(others, starts[unit], beside(joining[unit], side));
            for (int step = 0; step < 4; ++step) crowded += crowd(others, beside(joining[unit] + static_cast<float>(step), side), beside(joining[unit] + static_cast<float>(step + 1), side));
            if (crowded < least) least = crowded, next = n;
        }
        leaving.push_back(left[next]);
        left.erase(left.begin() + static_cast<std::ptrdiff_t>(next));
    }
    order = std::move(leaving);
    for (const int i : order) waiting.push_back(park(starts[static_cast<std::size_t>(i)], start_heading));

    if (last_to_the_edge) {
        // Backwards: the last one gets a place that can be left easily while all others are still there, and so on.
        std::vector<int> spots;  // the units that have these places now
        for (const int i : order) if (!group_.to_places.contains(i)) spots.push_back(i);
        const std::vector<Offset> camp = camp_;
        std::vector<int> all;
        for (int i = 0; i < count; ++i) all.push_back(i);
        const auto place_of = [&](int i) { const Value place = end_place(i, body.size); return Spot{place[0], place[1]}; };
        std::vector<Spot> places_now;
        for (const int i : all) places_now.push_back(place_of(i));
        const Place ahead = direction(way_length_), finish = way_.back();
        for (const int unit : order | std::views::reverse) {
            const Slot& slot = slots_[static_cast<std::size_t>(unit)];
            int best = group_.to_places.contains(unit) ? unit : -1;
            float least = std::numeric_limits<float>::max();
            if (best < 0) {
                const Spot arrives{finish.x + (ahead.x * slot.forward - ahead.y * slot.side) * unit_, finish.y + (ahead.y * slot.forward + ahead.x * slot.side) * unit_};
                for (const int spot : spots) {
                    std::vector<Parked> others;
                    for (const int other : all) if (other != spot) others.push_back(park(places_now[static_cast<std::size_t>(other)], facing_));
                    const Spot at = places_now[static_cast<std::size_t>(spot)];
                    int crowded = std::numeric_limits<int>::max();
                    for (int step = 0; step <= 12 && crowded > 0; ++step) {
                        const float along = length - std::min(0.5f * length, distance(at, finish) / unit_ + 6) * static_cast<float>(step) / 12;
                        const Spot gate = beside(along, slot.side);
                        if (goal_ground.is_free(at, gate)) crowded = std::min(crowded, crowd(others, at, gate));
                    }
                    const float price = 100.0f * static_cast<float>(std::min(crowded, 1000)) + distance(at, arrives) / unit_;
                    if (price < least) least = price, best = spot;
                }
                std::erase(spots, best);
                camp_[static_cast<std::size_t>(unit)] = camp[static_cast<std::size_t>(best)];
            }
            std::erase(all, best);
        }
    }

    for (const int i : order) {
        waiting.erase(waiting.begin());  // the first one is this one
        const Slot& slot = slots_[static_cast<std::size_t>(i)];
        const Spot from = starts[static_cast<std::size_t>(i)];
        const Value end = end_place(i, body.size);
        const Spot to{end[0], end[1]};
        const float joins = joining[static_cast<std::size_t>(i)];
        const float first = std::max(joins, group_.to_places.contains(i) ? 0.5f * length : std::max(0.5f * length, length - distance(to, way_.back()) / unit_ - 8));
        const float leaves = to_base ? std::max(joins, length) : std::max(joins, connect(goal_ground, parked, to, slot.side, std::min(first, length), length, false));

        std::vector<Spot> line;
        std::vector<float> along;
        const auto add = [&](const std::vector<Spot>& points, float at, bool arriving) {
            // `at` is where these points touch the way.
            float rest = 0;
            for (std::size_t n = 1; n < points.size(); ++n) rest += distance(points[n - 1], points[n]) / unit_;
            float so_far = 0;
            for (std::size_t n = 0; n < points.size(); ++n) {
                if (n > 0) so_far += distance(points[n - 1], points[n]) / unit_;
                line.push_back(points[n]);
                along.push_back(arriving ? at - (rest - so_far) : at + so_far);
            }
        };
        add(from_base ? std::vector<Spot>{from, beside(joins, slot.side)} : way_between(start_ground, waiting, from, beside(joins, slot.side)), joins, true);
        const int steps = static_cast<int>((leaves - joins) * 8);
        for (int n = 1; n < steps; ++n) {
            const float at = std::lerp(joins, leaves, static_cast<float>(n) / static_cast<float>(steps));
            line.push_back(beside(at, slot.side));
            along.push_back(at);
        }
        add(to_base ? std::vector<Spot>{beside(leaves, slot.side), to} : way_between(goal_ground, parked, beside(leaves, slot.side), to), leaves, false);

        // Even steps, round corners, and even steps again.
        Lane lane;
        lane.place = slot.forward + back;
        lane.order = static_cast<int>(parked.size());
        lane.facing = {std::cos(facing_ * static_cast<float>(pi) / 180), std::sin(facing_ * static_cast<float>(pi) / 180)};
        double long_way = 0;
        spread_out(line, 2, long_way);
        const std::size_t points = std::max<std::size_t>(9, static_cast<std::size_t>(long_way / unit_ * 8) + 2);
        std::vector<Spot> even = spread_out(line, points, long_way);
        std::vector<double> at{0};
        for (std::size_t n = 1; n < line.size(); ++n) at.push_back(at.back() + distance(line[n - 1], line[n]));
        std::size_t next = 1;
        for (std::size_t n = 0; n < points; ++n) {
            const double far = long_way * static_cast<double>(n) / static_cast<double>(points - 1);
            while (next + 1 < line.size() && at[next] < far) ++next;
            const double step = at[next] - at[next - 1];
            lane.along.push_back(std::lerp(along[next - 1], along[next], static_cast<float>(step > 0 ? std::clamp((far - at[next - 1]) / step, 0.0, 1.0) : 0.0)));
        }
        std::function<bool(Spot)> is_good;
        const Spot middle_of_camp = way_.back();
        const float edge = 0.08f * unit_;  // between two points the lane is straight, and that cuts the corners a bit
        is_good = [&, edge](Spot spot) {
            if (careful && (is_bad_(spot) || is_bad_({spot.x + edge, spot.y}) || is_bad_({spot.x - edge, spot.y}) || is_bad_({spot.x, spot.y + edge}) || is_bad_({spot.x, spot.y - edge}))) return false;
            return !(distance(spot, middle_of_camp) < 30 * unit_ && touches(parked, spot));
        };
        const int reach = std::min(10, static_cast<int>(points) / 4);
        even = spread_out(round_corners(even, reach, is_good), points, long_way);
        for (const Spot& spot : even) lane.points.push_back({(spot.x - start.x) / unit_, (spot.y - start.y) / unit_});
        lane.step = std::max(1e-4f, static_cast<float>(long_way / unit_) / static_cast<float>(points - 1));
        lanes_[static_cast<std::size_t>(i)] = std::move(lane);
        parked.push_back(park(to, facing_));
    }
    traffic_.emplace(lanes_, body.width, length);
    for (int i = 0; i < count; ++i) {
        const Lane& lane = lanes_[static_cast<std::size_t>(i)];
        const Spot last = lane.direction(lane.length());
        const float turn = std::remainder(facing_ - std::atan2(last.y, last.x) * 180.0f / static_cast<float>(pi), 360.0f);
        if (std::abs(turn) > most_while_rolling) traffic_->wait_until(traffic_->arrives(i) + time_to_turn);
    }
    constexpr int moments = 400;
    for (int n = 0; n <= moments; ++n) {
        Place middle;
        for (int i = 0; i < count; ++i) {
            const Lane& lane = lanes_[static_cast<std::size_t>(i)];
            const Spot spot = lane.at(traffic_->done(i, traffic_->total() * n / moments));
            middle.x += spot.x / static_cast<float>(count), middle.y += spot.y / static_cast<float>(count);
        }
        centers_.push_back({start.x + middle.x * unit_, start.y + middle.y * unit_});
    }
}

// ---------------------------------------------------------------- any moment

double March::traffic_time(double frame) const {
    const double part = std::clamp((frame - group_.depart) / (group_.arrive - group_.depart), 0.0, 1.0);
    return traffic_->total() * (route_ ? route_->speed.distance_at(part) : part);
}

// When units are drawn bigger than planned, the whole group grows around its middle.
March::Place March::spread(int member, Place place, double time, float size) const {
    const float more = size * group_.length / unit_ - 1;
    if (more <= 0.001f || centers_.empty()) return place;
    if (group_.from_base != 0 || group_.to_base != 0) {
        // Their column has no middle: some of it is still in the base. Only where they stop they need more room.
        if (group_.to_base != 0) return place;
        const double part = traffic_->done(member, time) / std::max(lanes_[static_cast<std::size_t>(member)].length(), 1e-4f);
        const float grow = more * static_cast<float>(smooth((part - 0.6) / 0.4));
        return {place.x + (place.x - centers_.back().x) * grow, place.y + (place.y - centers_.back().y) * grow};
    }
    const double part = std::clamp(time / traffic_->total(), 0.0, 1.0) * static_cast<double>(centers_.size() - 1);
    const std::size_t i = std::min(static_cast<std::size_t>(part), centers_.size() - 2);
    const auto t = static_cast<float>(part - static_cast<double>(i));
    const Place middle{std::lerp(centers_[i].x, centers_[i + 1].x, t), std::lerp(centers_[i].y, centers_[i + 1].y, t)};
    // But the places that the user has chosen stay where they are.
    double strength = 1;
    const double done = traffic_->done(member, time) / std::max(lanes_[static_cast<std::size_t>(member)].length(), 1e-4f);
    if (group_.from_places.contains(member)) strength *= smooth(done / 0.4);
    if (group_.to_places.contains(member)) strength *= 1 - smooth((done - 0.6) / 0.4);
    const float grow = more * static_cast<float>(strength);
    return {place.x + (place.x - middle.x) * grow, place.y + (place.y - middle.y) * grow};
}

double March::distance_at(int member, double frame) const {
    const double time = group_.arrive - group_.depart - longest_delay_;
    const double done = (frame - group_.depart - delay_[static_cast<std::size_t>(member)]) / time;
    return way_length_ * driven(done);
}

March::Place March::marching(int member, double distance, float size) const {
    const Slot& slot = slots_[static_cast<std::size_t>(member)];
    const float length = group_.length * size;
    distance += slot.forward * length;
    const Place middle = on_way(distance), ahead = direction(distance);
    return {middle.x - ahead.y * slot.side * length, middle.y + ahead.x * slot.side * length};
}

March::Place March::place(int member, double frame, float size) const {
    if (traffic_) {
        const double time = traffic_time(frame);
        const Spot spot = lanes_[static_cast<std::size_t>(member)].at(traffic_->done(member, time));
        return spread(member, {way_.front().x + spot.x * unit_, way_.front().y + spot.y * unit_}, time, size);
    }
    const double distance = distance_at(member, frame);
    Place now = marching(member, distance, size);
    // Up to here it is about time and not about distance: also a very short way needs time to change places.
    const double time = group_.arrive - group_.depart - longest_delay_;
    double done = (frame - group_.depart - delay_[static_cast<std::size_t>(member)]) / time;
    // A path that was drawn by hand is followed almost to its end, however slow the start is.
    if (route_) done = std::clamp(driven(done), 0.0, 1.0);
    const double leaves = route_ ? 0.75 : leaves_formation;
    const auto mix = [&](Place other, double part) {
        const auto t = static_cast<float>(part);
        now = {std::lerp(now.x, other.x, t), std::lerp(now.y, other.y, t)};
    };
    if (const auto start = group_.from_places.find(member); start != group_.from_places.end()) {
        mix({start->second[0], start->second[1]}, 1.0 - smooth(done / joins_formation));
    }
    if (settles_) {
        const Value end = end_place(member, size);
        Place goal{end[0], end[1]};
        // It does not slow down: the place it flies to comes along until the last moment.
        const Place finish = marching(member, way_length_, size);
        goal = {goal.x + now.x - finish.x, goal.y + now.y - finish.y};
        mix(goal, smooth((done - leaves) / (1.0 - leaves)));
    }
    return now;
}

Stand March::at(int member, double frame, float size) const {
    member = std::clamp(member, 0, group_.count - 1);
    if (voyage_) return crossing(member, frame, size);
    const Place now = place(member, frame, size);
    const Place before = place(member, frame - 1.0, size), after = place(member, frame + 1.0, size);
    const float x = after.x - before.x, y = after.y - before.y;
    const double usual = std::max(way_length_ / (group_.arrive - group_.depart), group_.length * 0.002);

    Stand stand{.x = now.x, .y = now.y};
    stand.speed = static_cast<float>(std::hypot(x, y) / 2 / usual);
    stand.travelled = static_cast<float>(distance_at(member, frame) / (group_.length * size));

    if (traffic_) {
        const Lane& lane = lanes_[static_cast<std::size_t>(member)];
        const float done = traffic_->done(member, traffic_time(frame)), rest = lane.length() - done;
        const Spot ahead = lane.direction(done);
        const float going = std::atan2(ahead.y, ahead.x) * 180.0f / static_cast<float>(pi);
        // Close to its place it turns to where it will look.
        const float turn_in = std::min(2.5f, 0.5f * lane.length());
        const auto turned = static_cast<float>(1.0 - smooth(rest / std::max(turn_in, 1e-3f)));
        // It can turn a bit while it rolls. If that is not enough, the rest comes when it has stopped.
        const float turn = std::remainder(facing_ - going, 360.0f), rolling = std::clamp(turn, -most_while_rolling, most_while_rolling);
        const double stopped = traffic_time(frame) - traffic_->arrives(member);
        stand.heading = going + rolling * turned + (turn - rolling) * static_cast<float>(smooth(stopped / time_to_turn));
        stand.travelled = done * unit_ / (group_.length * size);
        return stand;
    }

    // A unit looks where it goes. When it hardly moves, it turns to the way it will leave, or wants to stand.
    const double leaves = group_.depart + delay_[static_cast<std::size_t>(member)];
    float still = facing_;
    if (frame < (group_.depart + group_.arrive) / 2.0) {
        const Place start = place(member, leaves, size);
        const Place soon = place(member, leaves + 0.16 * (group_.arrive - group_.depart), size);
        if (std::hypot(soon.x - start.x, soon.y - start.y) > group_.length * 0.001f) {
            still = static_cast<float>(std::atan2(soon.y - start.y, soon.x - start.x) * 180.0 / pi);
        }
    }
    const double moves = smooth(stand.speed / 0.5);
    const float going = moves > 0 ? static_cast<float>(std::atan2(y, x) * 180.0 / pi) : still;
    stand.heading = still + std::remainder(going - still, 360.0f) * static_cast<float>(moves);
    return stand;
}

Value March::way(double part) const {
    if (voyage_) {
        const double before = voyage_->before->way_length_, sea = voyage_->ships->way_length_, after = voyage_->after->way_length_;
        const double far = std::clamp(part, 0.0, 1.0) * (before + sea + after);
        if (far <= before) return voyage_->before->way(far / std::max(before, 1e-6));
        if (far <= before + sea) return voyage_->ships->way((far - before) / std::max(sea, 1e-6));
        return voyage_->after->way((far - before - sea) / std::max(after, 1e-6));
    }
    const Place place = on_way(std::clamp(part, 0.0, 1.0) * way_length_);
    return {place.x, place.y};
}

double March::arrival(int member) const {
    if (voyage_) return voyage_->after->arrival(member);
    if (traffic_) {
        const double wanted = traffic_->arrives(std::clamp(member, 0, group_.count - 1));
        double early = group_.depart, late = group_.arrive;
        for (int i = 0; i < 40; ++i) (traffic_time((early + late) / 2) < wanted ? early : late) = (early + late) / 2;
        return late;
    }
    return group_.arrive - longest_delay_ + delay_[static_cast<std::size_t>(std::clamp(member, 0, group_.count - 1))];
}

double March::progress(double frame) const {
    if (voyage_) {
        const double before = voyage_->before->way_length_, sea = voyage_->ships->way_length_, after = voyage_->after->way_length_;
        const double far = frame <= voyage_->sails ? before * voyage_->before->progress(frame)
                           : frame <= voyage_->drives ? before + sea * voyage_->ships->progress(frame) : before + sea + after * voyage_->after->progress(frame);
        return std::clamp(far / std::max(before + sea + after, 1e-6), 0.0, 1.0);
    }
    if (traffic_) return std::clamp(traffic_->leader(traffic_time(frame)) * unit_ / std::max(way_length_, 1e-6), 0.0, 1.0);
    const double done = (frame - group_.depart) / (group_.arrive - group_.depart);
    return std::clamp(driven(done), 0.0, 1.0);
}

Value March::start_place(int member, float size) const {
    if (voyage_) return voyage_->before->start_place(member, size);
    if (const auto by_hand = group_.from_places.find(member); by_hand != group_.from_places.end()) return by_hand->second;
    member = std::clamp(member, 0, group_.count - 1);
    const Place place = traffic_ ? this->place(member, group_.depart, size) : marching(member, 0.0, size);
    return {place.x, place.y};
}

Value March::end_place(int member, float size) const {
    if (voyage_) return voyage_->after->end_place(member, size);
    if (const auto by_hand = group_.to_places.find(member); by_hand != group_.to_places.end()) return by_hand->second;
    member = std::clamp(member, 0, group_.count - 1);
    if (traffic_) {
        const Place place = this->place(member, group_.arrive, size);
        return {place.x, place.y};
    }
    const Offset& spot = camp_[static_cast<std::size_t>(member)];
    return {group_.to[0] + spot.x * group_.length * size, group_.to[1] + spot.y * group_.length * size};
}

std::shared_ptr<const March> march_of(const Group& group, const Body& body, const IsLand& is_land, const std::string& ground,
                                      const std::optional<Route>& route) {
    struct Known {
        Group group;
        Body body;
        std::string ground;
        std::optional<Route> route;
        std::shared_ptr<const March> march;
    };
    static std::mutex mutex;
    static std::list<Known> known;  // the last used one first
    // Things that do not change where anyone goes must not make a new one.
    Group plan = group;
    plan.name.clear();
    plan.country.clear();
    plan.color = {};
    plan.riders.clear();
    plan.rider_names = true;
    plan.start = plan.end = plan.target = plan.losses = plan.fight_start = plan.fight_end = 0;
    plan.trails = plan.flags = plan.route = plan.numbers = plan.hidden = plan.locked = false;
    {
        const std::scoped_lock lock(mutex);
        const auto found = std::ranges::find_if(known, [&](const Known& one) { return one.group == plan && one.body == body && one.ground == ground && one.route == route; });
        if (found != known.end()) {
            known.splice(known.begin(), known, found);
            return known.front().march;
        }
    }
    auto march = std::make_shared<const March>(plan, body, is_land, route);
    const std::scoped_lock lock(mutex);
    known.push_front({std::move(plan), body, ground, route, march});
    if (known.size() > 64) known.pop_back();
    return march;
}

}  // namespace animation
