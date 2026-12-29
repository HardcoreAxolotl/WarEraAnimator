#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// A battle between two countries, as a film plays it. How its card looks is in battle_card.hpp.
namespace animation {

inline constexpr int points_to_win = 300;  // a round. The game's own rule

struct BattleRound {
    double defender_damage = 0, attacker_damage = 0;
    int defender_points = 0, attacker_points = 0;  // at its end
    bool operator==(const BattleRound&) const = default;
};

struct Fighter {  // a player, a military unit or a country
    std::string name;
    double damage = 0;
    bool attacks = false;
    bool operator==(const Fighter&) const = default;
};

struct BattleCard {
    std::string title;               // usually the name of the region
    std::string defender, attacker;  // country ids. The defender is on the left, like in the game
    std::string resource;            // what is in the ground there, or empty
    std::vector<BattleRound> rounds;
    std::vector<Fighter> fighters;   // the best ones of both sides
    float defender_bounty = 0, attacker_bounty = 0;  // what is paid for damage. 0: nothing is shown
    // From its first shot to its last, in frames of the film. All rounds take equally long.
    std::int32_t start = 0, end = 300;
    bool small = false;  // like the ones on the game's map: no title and no clock
    bool show_clock = true, show_fighters = false, show_graph = false;
    bool operator==(const BattleCard&) const = default;
};

struct BattleState {
    int round = 0;  // the one that is being fought, from 0
    double defender_damage = 0, attacker_damage = 0;  // in this round
    double defender_total = 0, attacker_total = 0;    // in all rounds until now
    int defender_points = 0, attacker_points = 0;
    int defender_won = 0, attacker_won = 0;  // rounds
    double since_round_won = 1e9;            // frames
    double left = 0;                         // frames until this round is decided
    double part = 0;                         // of the whole battle, 0 to 1
};

// The numbers at this moment. They grow unevenly, so the two sides overtake each other, and end exactly at the given ones.
BattleState battle_at(const BattleCard& card, double frame);

std::string short_number(double number);  // like the game: 999, 9.97k, 60.4M, 44M. After T come Qa, Qi, Sx, Sp, Oc, No and Dc
std::string exact_number(double number);  // the same with up to three digits after the point: 4.125M
std::optional<double> read_number(const std::string& text);  // "4.125M", "3 t" or "4,125,000". Nothing if it is not a number

}  // namespace animation
