#include "warera/battles.hpp"

#include <utility>

namespace warera {
animation::BattleCard battle_numbers(const json& in) {
    const json& defender = in.at("defender");
    const json& attacker = in.at("attacker");
    animation::BattleCard card;
    card.defender = defender.value("country", "");
    card.attacker = attacker.value("country", "");
    card.defender_bounty = static_cast<float>(defender.value("moneyPer1kDamages", 0.0));
    card.attacker_bounty = static_cast<float>(attacker.value("moneyPer1kDamages", 0.0));
    for (const json& round : in.value("roundsHistory", json::array())) {
        card.rounds.push_back({.defender_damage = round.value("defenderDamages", 0.0),
                               .attacker_damage = round.value("attackerDamages", 0.0),
                               .defender_points = static_cast<int>(round.value("defenderPoints", 0.0)),
                               .attacker_points = static_cast<int>(round.value("attackerPoints", 0.0))});
    }
    // The round of this moment is not in that list yet.
    if (in.value("isActive", false) && in.contains("currentRound") && in["currentRound"].is_object() && in["currentRound"].value("isActive", true)) {
        const json& now = in["currentRound"];
        const json a = now.value("defender", json::object()), b = now.value("attacker", json::object());
        card.rounds.push_back({.defender_damage = a.value("damages", 0.0),
                               .attacker_damage = b.value("damages", 0.0),
                               .defender_points = static_cast<int>(a.value("points", 0.0)),
                               .attacker_points = static_cast<int>(b.value("points", 0.0))});
    }
    return card;
}

static RealBattle read_battle(const json& in) {
    RealBattle battle{.id = in.at("_id"),
                      .region = in.at("defender").value("region", ""),
                      .defender = in.at("defender").value("country", ""),
                      .attacker = in.at("attacker").value("country", ""),
                      .active = in.value("isActive", false),
                      .began = in.value("createdAt", ""),
                      .card = battle_numbers(in)};
    for (const animation::BattleRound& round : battle.card.rounds) battle.damage += round.defender_damage + round.attacker_damage;
    return battle;
}

std::vector<RealBattle> find_battles(const std::string& country) {
    const ApiClient api;
    std::vector<RealBattle> battles;
    for (const bool active : {true, false}) {
        json question{{"isActive", active}, {"limit", active ? 100 : 60}};
        if (!country.empty()) question["countryId"] = country;
        const json answer = api.call("battle.getBattles", question);
        for (const json& battle : answer.at("items")) battles.push_back(read_battle(battle));
    }
    std::erase_if(battles, [](const RealBattle& battle) { return battle.card.rounds.empty(); });
    return battles;
}

std::vector<animation::Fighter> best_fighters(const std::string& battle, bool units) {
    const ApiClient api;
    const char* kind = units ? "mu" : "user";
    std::vector<animation::Fighter> fighters;
    std::vector<json> questions;
    for (const bool attacks : {false, true}) {
        const json answer = api.call("battleRanking.getRanking", {{"battleId", battle}, {"dataType", "damage"}, {"type", kind}, {"side", attacks ? "attacker" : "defender"}});
        int count = 0;
        // The documentation calls the list "rankings", and the server "items".
        for (const json& one : answer.contains("items") ? answer["items"] : answer.value("rankings", json::array())) {
            if (!one.contains(kind) || !one[kind].is_string() || count++ >= 5) continue;
            fighters.push_back({.name = "?", .damage = one.value("value", 0.0), .attacks = attacks});
            questions.push_back({{units ? "muId" : "userId", one[kind]}});
        }
    }
    if (questions.empty()) return fighters;
    const std::vector<json> names = api.call_many(units ? "mu.getById" : "user.getUserLite", questions);
    for (std::size_t i = 0; i < fighters.size() && i < names.size(); ++i) {
        if (names[i].is_object()) fighters[i].name = names[i].value(units ? "name" : "username", "?");
    }
    return fighters;
}

}  // namespace warera
