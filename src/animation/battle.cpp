#include "animation/battle.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <utility>

namespace animation {
namespace {

constexpr double fighting = 0.9;  // the part of a round before it is decided. After that the result stays for a moment

// From 0 to 1, never backwards, and differently for every number.
double grow(double part, double number) {
    if (part <= 0 || part >= 1) return std::clamp(part, 0.0, 1.0);
    constexpr double circle = 2 * std::numbers::pi;
    const auto wave = [&](double times, double size, double shift) {
        return size * (std::sin(circle * (times * part + shift)) - std::sin(circle * shift));
    };
    return std::clamp(part + wave(1, 0.06, number * 0.37) + wave(3, 0.02, number * 0.71) + wave(7, 0.004, number * 0.13), 0.0, 1.0);
}

}  // namespace

BattleState battle_at(const BattleCard& card, double frame) {
    BattleState state;
    const int count = static_cast<int>(card.rounds.size());
    const double length = std::max(1, card.end - card.start);
    state.part = std::clamp((frame - card.start) / length, 0.0, 1.0);
    if (count == 0) return state;

    const double one = length / count;  // frames of a round
    state.round = std::min(count - 1, static_cast<int>(state.part * count));
    for (int i = 0; i <= state.round; ++i) {
        const BattleRound& round = card.rounds[static_cast<std::size_t>(i)];
        const double decided = card.start + (i + fighting) * one;
        const double part = i < state.round ? 1.0 : std::clamp(1 - (decided - frame) / (fighting * one), 0.0, 1.0);
        const double defender = round.defender_damage * grow(part, i * 4 + 1), attacker = round.attacker_damage * grow(part, i * 4 + 2);
        state.defender_total += defender;
        state.attacker_total += attacker;
        if (part >= 1 && std::max(round.defender_points, round.attacker_points) >= points_to_win) {
            ++(round.attacker_points > round.defender_points ? state.attacker_won : state.defender_won);
            state.since_round_won = frame - decided;
        }
        if (i < state.round) continue;
        state.defender_damage = defender;
        state.attacker_damage = attacker;
        state.defender_points = static_cast<int>(std::floor(round.defender_points * grow(part, i * 4 + 3) + 1e-6));
        state.attacker_points = static_cast<int>(std::floor(round.attacker_points * grow(part, i * 4 + 4) + 1e-6));
        state.left = std::max(0.0, decided - std::max(frame, static_cast<double>(card.start)));
    }
    return state;
}

std::string short_number(double number) {
    const char* letter = "";
    for (const auto& [size, name] : {std::pair{1e9, "B"}, std::pair{1e6, "M"}, std::pair{1e3, "k"}}) {
        if (number < size * 0.9995) continue;
        number /= size;
        letter = name;
        break;
    }
    char text[32];
    std::snprintf(text, sizeof text, *letter == '\0' ? "%.0f" : number < 9.995 ? "%.2f" : "%.1f", number);
    std::string out = text;
    if (out.find('.') != std::string::npos) {
        while (out.back() == '0') out.pop_back();
        if (out.back() == '.') out.pop_back();
    }
    return out + letter;
}

}  // namespace animation
