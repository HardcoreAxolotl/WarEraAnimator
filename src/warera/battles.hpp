#pragma once

#include <string>
#include <vector>

#include "animation/battle.hpp"
#include "warera/api.hpp"
#include "warera/world.hpp"

// Real battles, to put on a battle card. Everything here is public. Call it from a Task: it waits for the server.
namespace warera {

struct RealBattle {
    std::string id;
    std::string region, defender, attacker;  // ids
    bool active = false;
    std::string began;                 // "2026-12-29T09:42:08.951Z"
    double damage = 0;                 // of both sides together
    animation::BattleCard card;        // its numbers. Without a title, and without fighters
};

// Rounds, points, damage and bounties, from what the server says about a battle.
animation::BattleCard battle_numbers(const json& battle);

// The newest ones, and those that are still being fought come first. `country`: only its battles, or empty for all.
std::vector<RealBattle> find_battles(const std::string& country);

// The five who did the most damage on each side. `units`: military units instead of players.
std::vector<animation::Fighter> best_fighters(const std::string& battle, bool units);

}  // namespace warera
