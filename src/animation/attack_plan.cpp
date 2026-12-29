#include "animation/attack_plan.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <numeric>

#include "animation/random.hpp"

namespace animation {

namespace {

constexpr float sea_is_longer = 2, no_way_is_longer = 3;  // so that they rather go over land

struct Way {  // how a region is reached
    float cost = std::numeric_limits<float>::max();
    int from = -1;
    int attacker = -1;
    bool by_sea = false, first = false;
};

class Planner {
public:
    Planner(const std::vector<Land>& all_land, const AttackSettings& how) : land(all_land), settings(how), ways(all_land.size()), home(all_land.size(), -1), is_target(all_land.size()) {
        for (std::size_t i = 0; i < land.size(); ++i) {
            const auto attacker = std::ranges::find(settings.attackers, land[i].owner);
            if (attacker != settings.attackers.end()) {
                if (settings.bases.empty() || std::ranges::contains(settings.bases, land[i].id)) home[i] = static_cast<int>(attacker - settings.attackers.begin());
            } else if (std::ranges::contains(settings.defenders, land[i].owner) && (settings.regions.empty() || std::ranges::contains(settings.regions, land[i].id))) {
                is_target[i] = true;
                targets.push_back(static_cast<int>(i));
            }
        }
    }

    // The regions in the order in which they fall.
    std::vector<int> order() {
        const auto capitals = std::ranges::count_if(targets, [&](int region) { return at(region).capital; });
        const auto total = static_cast<int>(targets.size()), others = total - static_cast<int>(capitals);
        int wanted = std::clamp(static_cast<int>(std::ceil(settings.part * static_cast<float>(total) - 1e-3f)), 1, std::max(1, total));
        if (wanted < total && others > 0) wanted = std::min(wanted, others);
        if (total == 0) return {};
        std::vector<int> order = open_fronts(wanted, others > 0);
        if (order.empty()) return {};  // nobody has land to come from
        spread();
        std::vector<bool> taken(land.size());
        for (const int region : order) taken[index(region)] = true;
        const bool only_borders = settings.ending == AttackEnding::pushed_back;
        for (const bool capitals_too : {false, true}) {
            if (capitals_too && others > 0 && wanted < total && !only_borders) break;
            while (static_cast<int>(order.size()) < wanted) {
                int best = -1;
                for (const int region : targets) {
                    const Way& way = ways[index(region)];
                    if (taken[index(region)] || (at(region).capital && !capitals_too)) continue;
                    if (home[index(way.from)] < 0 && (only_borders || !taken[index(way.from)])) continue;
                    if (best < 0 || urgency(region) < urgency(best)) best = region;
                }
                if (best < 0) break;
                taken[index(best)] = true;
                order.push_back(best);
            }
            if (only_borders) break;
        }
        return order;
    }

    const Way& way_to(int region) const { return ways[index(region)]; }
    bool is_home(int region) const { return home[index(region)] >= 0; }

private:
    static std::size_t index(int region) { return static_cast<std::size_t>(region); }
    const Land& at(int region) const { return land[index(region)]; }
    float distance(int a, int b) const { return std::hypot(at(a).x - at(b).x, at(a).y - at(b).y) + 1e-4f; }

    float urgency(int region) const {
        if (settings.order == AttackOrder::biggest) return -at(region).size;
        if (settings.order == AttackOrder::random) return random_at(settings.seed, region);
        return ways[index(region)].cost;
    }

    // From this region to its neighbors, if they are still free.
    void look_around(int from, int attacker, float cost, std::pair<int, Way>& best, bool capitals_too) const {
        for (const Land::Side& side : at(from).sides) {
            if (!is_target[index(side.region)] || ways[index(side.region)].from >= 0 || (at(side.region).capital && !capitals_too)) continue;
            const float all = cost + distance(from, side.region) * (side.border > 0 ? 1 : sea_is_longer);
            if (all < best.second.cost) best = {side.region, {all, from, attacker, side.border <= 0, false}};
        }
    }

    // Where there is no way at all, they come from the nearest land anyway.
    void look_far(int from, int attacker, float cost, std::pair<int, Way>& best, bool capitals_too) const {
        for (const int region : targets) {
            if (ways[index(region)].from >= 0 || (at(region).capital && !capitals_too)) continue;
            const float all = cost + distance(from, region) * no_way_is_longer;
            if (all < best.second.cost) best = {region, {all, from, attacker, true, false}};
        }
    }

    // Everyone takes one region first. The longest border chooses first, and then who is nearest.
    std::vector<int> open_fronts(int most, bool has_others) {
        const std::size_t count = settings.attackers.size();
        std::vector<float> border(count), nearest(count, std::numeric_limits<float>::max());
        std::vector<std::vector<int>> homes(count);
        for (std::size_t i = 0; i < land.size(); ++i) {
            if (home[i] < 0) continue;
            const auto attacker = static_cast<std::size_t>(home[i]);
            homes[attacker].push_back(static_cast<int>(i));
            for (const Land::Side& side : land[i].sides) if (is_target[index(side.region)]) border[attacker] += side.border;
            for (const int region : targets) nearest[attacker] = std::min(nearest[attacker], distance(static_cast<int>(i), region));
        }
        std::vector<std::size_t> turns(count);
        std::iota(turns.begin(), turns.end(), std::size_t{0});
        std::ranges::stable_sort(turns, [&](std::size_t a, std::size_t b) { return border[a] != border[b] ? border[a] > border[b] : nearest[a] < nearest[b]; });
        std::vector<int> fronts;
        for (const std::size_t attacker : turns) {
            if (static_cast<int>(fronts.size()) >= most) break;
            std::pair<int, Way> best{-1, {}};
            for (const int from : homes[attacker]) look_around(from, static_cast<int>(attacker), 0, best, !has_others);
            if (best.first < 0) for (const int from : homes[attacker]) look_far(from, static_cast<int>(attacker), 0, best, !has_others);
            if (best.first < 0) continue;
            best.second.first = true;
            ways[index(best.first)] = best.second;
            fronts.push_back(best.first);
            for (const int from : homes[attacker]) sources.push_back(from);
        }
        sources.insert(sources.end(), fronts.begin(), fronts.end());
        return fronts;
    }

    // From all fronts at once, always the region with the shortest way.
    void spread() {
        for (std::size_t left = targets.size(); left > 0; --left) {
            std::pair<int, Way> best{-1, {}};
            const auto look = [&](auto&& how) {
                for (const int from : sources) {
                    const bool own = home[index(from)] >= 0;
                    (this->*how)(from, own ? home[index(from)] : ways[index(from)].attacker, own ? 0 : ways[index(from)].cost, best, true);
                }
            };
            look(&Planner::look_around);
            if (best.first < 0) look(&Planner::look_far);
            if (best.first < 0) return;
            // The capital falls last, so whoever is behind it is reached past it.
            if (home[index(best.second.from)] < 0 && at(best.second.from).capital) best.second.from = ways[index(best.second.from)].from;
            ways[index(best.first)] = best.second;
            sources.push_back(best.first);
        }
    }

    const std::vector<Land>& land;
    const AttackSettings& settings;
    std::vector<Way> ways;
    std::vector<int> home;  // the number of the attacker that can come from here, or -1
    std::vector<bool> is_target;
    std::vector<int> targets;
    std::vector<int> sources;
};

}  // namespace

std::vector<PlannedCapture> plan_attack(const std::vector<Land>& land, const AttackSettings& settings) {
    Planner planner(land, settings);
    const std::vector<int> order = planner.order();
    if (order.empty()) return {};

    // First without frames: every capture takes 1, and waits for the one that it comes from.
    const auto fronts = std::ranges::count_if(order, [&](int region) { return planner.way_to(region).first; });
    const double pace = 1.0 / (1.5 * static_cast<double>(fronts) + 0.5);  // not all at once
    std::map<int, double> begins;
    double end = 0;
    int waiting = 0;
    for (const int region : order) {
        const auto before = begins.find(planner.way_to(region).from);
        double begin = before == begins.end() ? 0 : before->second + 1;
        if (!planner.way_to(region).first) begin = std::max(begin, ++waiting * pace);
        if (land[static_cast<std::size_t>(region)].capital && order.size() > 1 && region != order.front()) begin = std::max(begin, end);
        begins[region] = begin;
        end = std::max(end, begin + 1);
    }

    // Then in the time that there is. Before the first capture they have to get there.
    const std::int32_t length = std::max(1, settings.length);
    const bool goes_back = settings.ending == AttackEnding::taken_back;
    const double lead = std::min(length * 0.25, 75.0), last = goes_back ? length * 0.55 : length;
    const auto longest = std::max<std::int32_t>(12, length / 4);
    const auto make = [&](int region, double from, double to, bool back) {
        const Way& way = planner.way_to(region);
        const auto stop = static_cast<std::int32_t>(std::lround(to));
        const std::int32_t start = std::clamp(static_cast<std::int32_t>(std::lround(from)), std::max(0, stop - longest), std::max(0, length - 1));
        return PlannedCapture{.region = region, .from = way.from, .owner = back ? land[static_cast<std::size_t>(region)].owner : settings.attackers[static_cast<std::size_t>(way.attacker)],
                              .frame = start, .length = std::max(1, stop - start), .by_sea = way.by_sea, .first = way.first, .back = back};
    };
    std::vector<PlannedCapture> plan;
    const double step = (last - lead) / end, back_step = length * 0.35 / end;
    for (const int region : order) plan.push_back(make(region, lead + begins[region] * step, lead + (begins[region] + 1) * step, false));
    if (goes_back) for (const int region : order) plan.push_back(make(region, length - (begins[region] + 1) * back_step, length - begins[region] * back_step, true));
    std::ranges::stable_sort(plan, {}, &PlannedCapture::frame);
    return plan;
}

}  // namespace animation
