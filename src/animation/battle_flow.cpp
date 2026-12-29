// The end result of a battle, and the graph that decides how its damage gets there.
#include <algorithm>
#include <cmath>

#include "animation/battle.hpp"

namespace animation {
namespace {

double& damage_of(BattleRound& round, bool attacks) { return attacks ? round.attacker_damage : round.defender_damage; }

}  // namespace

const std::vector<FlowPreset> flow_presets{
    {"Steady", "Both grow evenly", {{0, 0}, {1, 1}}, {{0, 0}, {1, 1}}},
    {"Late", "Quiet at first, and everything happens at the end", {{0, 0}, {0.6, 0.14}, {0.85, 0.5}, {1, 1}}, {{0, 0}, {0.6, 0.12}, {0.85, 0.48}, {1, 1}}},
    {"Early", "Most of it happens at once", {{0, 0}, {0.2, 0.6}, {0.5, 0.85}, {1, 1}}, {{0, 0}, {0.2, 0.62}, {0.5, 0.88}, {1, 1}}},
    {"Comeback", "The winner is far behind until the end", {{0, 0}, {0.35, 0.5}, {0.75, 0.9}, {1, 1}}, {{0, 0}, {0.35, 0.12}, {0.75, 0.4}, {1, 1}}},
    {"Back and forth", "They overtake each other again and again",
     {{0, 0}, {0.2, 0.28}, {0.4, 0.34}, {0.6, 0.68}, {0.8, 0.74}, {1, 1}}, {{0, 0}, {0.2, 0.1}, {0.4, 0.5}, {0.6, 0.55}, {0.8, 0.9}, {1, 1}}},
};

double result_of(const BattleCard& card, bool attacks) {
    double all = 0;
    for (const BattleRound& round : card.rounds) all += attacks ? round.attacker_damage : round.defender_damage;
    return all;
}

void set_result(BattleCard& card, bool attacks, double damage) {
    damage = std::max(0.0, damage);
    if (card.rounds.empty()) card.rounds.emplace_back();
    const double before = result_of(card, attacks);
    double others = 0;
    for (std::size_t i = 0; i + 1 < card.rounds.size(); ++i) {
        double& one = damage_of(card.rounds[i], attacks);
        one = before > 0 ? damage * (one / before) : damage / static_cast<double>(card.rounds.size());
        others += one;
    }
    damage_of(card.rounds.back(), attacks) = std::max(0.0, damage - others);
}

double flow_at(const std::vector<FlowPoint>& flow, double time) {
    if (flow.empty()) return std::clamp(time, 0.0, 1.0);
    if (time <= flow.front().time) return flow.front().part;
    if (time >= flow.back().time) return flow.back().part;
    const auto after = std::ranges::find_if(flow, [&](const FlowPoint& point) { return point.time > time; });
    const auto i = static_cast<std::size_t>(after - flow.begin()) - 1;
    const auto length = [&](std::size_t at) { return std::max(1e-9, flow[at + 1].time - flow[at].time); };
    const auto steep = [&](std::size_t at) { return (flow[at + 1].part - flow[at].part) / length(at); };
    // How steep the line is in a point: between its two sides, and flat where one side is flat. So it never overshoots.
    const auto through = [&](std::size_t at) {
        if (at == 0) return steep(0);
        if (at + 1 == flow.size()) return steep(at - 1);
        const double left = steep(at - 1), right = steep(at);
        return left * right <= 0 ? 0.0 : 2 * left * right / (left + right);
    };
    const double wide = length(i), t = (time - flow[i].time) / wide, low = flow[i].part, high = flow[i + 1].part;
    const double t2 = t * t, t3 = t2 * t;
    const double part = (2 * t3 - 3 * t2 + 1) * low + (t3 - 2 * t2 + t) * wide * through(i) + (3 * t2 - 2 * t3) * high + (t3 - t2) * wide * through(i + 1);
    return std::clamp(part, std::min(low, high), std::max(low, high));
}

std::vector<FlowPoint> usual_flow(const BattleCard& card, bool attacks) {
    BattleCard plain = card;
    plain.defender_flow.clear();
    plain.attacker_flow.clear();
    const double all = result_of(card, attacks);
    const int parts = std::max(4, static_cast<int>(card.rounds.size()) * 2);
    std::vector<FlowPoint> flow;
    for (int i = 0; i <= parts; ++i) {
        const double time = static_cast<double>(i) / parts;
        const BattleState state = battle_at(plain, frame_of_fight(plain, time));
        flow.push_back({time, all > 0 ? std::clamp((attacks ? state.attacker_total : state.defender_total) / all, 0.0, 1.0) : time});
    }
    flow.front().part = 0;
    flow.back().part = 1;
    return flow;
}

void set_part(std::vector<FlowPoint>& flow, std::size_t index, double part) {
    if (index + 1 >= flow.size()) return;  // the last one is the end result
    part = std::clamp(part, 0.0, 1.0);
    for (std::size_t i = 0; i < index; ++i) flow[i].part = std::min(flow[i].part, part);
    for (std::size_t i = index + 1; i < flow.size(); ++i) flow[i].part = std::max(flow[i].part, part);
    flow[index].part = part;
}

void use_flow(BattleCard& card, const FlowPreset& preset) {
    const double defender = result_of(card, false), attacker = result_of(card, true);
    const bool attacker_wins = attacker >= defender;
    const double most = std::max(defender, attacker), smaller = most > 0 ? std::min(defender, attacker) / most : 1;
    std::vector<FlowPoint> winner = preset.winner;
    // Steady and the like stay as they are. Only when it should be behind, the other side's numbers count.
    const bool behind = std::ranges::any_of(winner, [&](const FlowPoint& point) { return point.time < 1 && point.part < flow_at(preset.loser, point.time) * 0.7; });
    if (behind) for (std::size_t i = 0; i + 1 < winner.size(); ++i) winner[i].part *= smaller;
    (attacker_wins ? card.attacker_flow : card.defender_flow) = std::move(winner);
    (attacker_wins ? card.defender_flow : card.attacker_flow) = preset.loser;
}

}  // namespace animation
