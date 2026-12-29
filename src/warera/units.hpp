#pragma once

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

#include "animation/scene.hpp"
#include "warera/api.hpp"

// The military units of the game. The server can only search them by name or by member, so the editor reads the
// whole list once and looks through it itself.
namespace warera {

struct RealUnit {
    std::string id, name, picture, country, region, type;
    std::vector<std::string> members, commanders;  // the ids of players
    int level = 0, headquarters = 0, dormitories = 0;
    double weekly = 0, total = 0;  // damage
};

enum class UnitOrder { weekly, total, members, level, name };

struct UnitFilter {
    std::string name, country;
    std::string member;  // the id of a player
    int fewest = 0, most = 0;  // members. 0: any number
    int level = 0;
    double weekly = 0;  // at least this much damage
    UnitOrder order = UnitOrder::weekly;
};

inline std::string lower(std::string text) {
    std::ranges::transform(text, text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

// The indexes of those that fit, the first one is the best.
inline std::vector<std::size_t> find_units(const std::vector<RealUnit>& units, const UnitFilter& filter) {
    std::vector<std::size_t> found;
    const std::string name = lower(filter.name);
    for (std::size_t i = 0; i < units.size(); ++i) {
        const RealUnit& unit = units[i];
        const int members = static_cast<int>(unit.members.size());
        if (!filter.country.empty() && unit.country != filter.country) continue;
        if (!filter.member.empty() && !std::ranges::contains(unit.members, filter.member)) continue;
        if (members < filter.fewest || (filter.most > 0 && members > filter.most) || unit.level < filter.level || unit.weekly < filter.weekly) continue;
        if (!name.empty() && lower(unit.name).find(name) == std::string::npos) continue;
        found.push_back(i);
    }
    const auto worth = [&](std::size_t i) {
        const RealUnit& unit = units[i];
        switch (filter.order) {
            case UnitOrder::total: return unit.total;
            case UnitOrder::members: return static_cast<double>(unit.members.size());
            case UnitOrder::level: return static_cast<double>(unit.level);
            default: return unit.weekly;
        }
    };
    if (filter.order == UnitOrder::name) std::ranges::stable_sort(found, {}, [&](std::size_t i) { return lower(units[i].name); });
    else std::ranges::stable_sort(found, std::ranges::greater{}, worth);
    return found;
}

RealUnit read_unit(const json& in);        // an answer of mu.getById or mu.getManyPaginated
std::vector<RealUnit> all_units();         // more than 2000: this takes a few seconds
std::vector<RealUnit> units_of(const std::string& player);  // by the id of a member

// A unit as it is kept in a film, with everyone who is in it.
struct LoadedUnit {
    animation::PlayerCard card;
    animation::MilitaryUnit army;
    std::string region;  // its home
};
LoadedUnit load_unit(const std::string& id);

struct FoundPlayer {
    std::string id, name, unit;  // the id of their unit, or empty
};
std::vector<FoundPlayer> find_players(const std::string& name);

}  // namespace warera
