#include "warera/units.hpp"

#include <cmath>
#include <cstdlib>
#include <stdexcept>

namespace warera {

using Pointer = json::json_pointer;

// Fields that a unit does not have are left out by the server, or are null.
static double number(const json& in, const char* path) {
    const Pointer pointer(path);
    return in.contains(pointer) && in[pointer].is_number() ? in[pointer].get<double>() : 0;
}
static std::string text(const json& in, const char* name) { return in.contains(name) && in[name].is_string() ? in[name].get<std::string>() : ""; }

// "stateArmy" -> "State Army", like the game shows it.
static std::string title(const std::string& word) {
    std::string out;
    for (const char c : word) {
        if (std::isupper(static_cast<unsigned char>(c)) && !out.empty()) out += ' ';
        out += out.empty() ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : c;
    }
    return out;
}

RealUnit read_unit(const json& in) {
    RealUnit unit{.id = text(in, "_id"), .name = text(in, "name"), .picture = text(in, "avatarUrl"), .country = text(in, "country"), .region = text(in, "region"),
                  .type = title(text(in, "type")), .members = {}, .commanders = {},
                  .level = static_cast<int>(number(in, "/leveling/level")),
                  .headquarters = static_cast<int>(number(in, "/activeUpgradeLevels/headquarters")),
                  .dormitories = static_cast<int>(number(in, "/activeUpgradeLevels/dormitories")),
                  .weekly = number(in, "/rankings/muWeeklyDamages/value"), .total = number(in, "/rankings/muDamages/value")};
    const auto add_all = [](std::vector<std::string>& to, const json& list) {
        if (list.is_array()) for (const json& one : list) if (one.is_string() && !std::ranges::contains(to, one.get<std::string>())) to.push_back(one.get<std::string>());
    };
    if (in.contains("members")) add_all(unit.members, in["members"]);
    if (const std::string owner = text(in, "user"); !owner.empty()) unit.commanders.push_back(owner);
    for (const char* role : {"/roles/managers", "/roles/commanders"}) if (in.contains(Pointer(role))) add_all(unit.commanders, in[Pointer(role)]);
    return unit;
}

static std::vector<RealUnit> read_pages(json question) {
    const ApiClient api;
    std::vector<RealUnit> units;
    question["limit"] = 100;
    for (int page = 0; page < 200; ++page) {  // or a mistake of the server would never end
        const json answer = api.call("mu.getManyPaginated", question);
        for (const json& one : answer.at("items")) if (one.is_object()) units.push_back(read_unit(one));
        const std::string next = text(answer, "nextCursor");
        if (next.empty() || answer.at("items").empty()) break;
        question["cursor"] = next;
    }
    return units;
}

std::vector<RealUnit> all_units() { return read_pages(json::object()); }
std::vector<RealUnit> units_of(const std::string& player) { return read_pages({{"memberId", player}}); }

LoadedUnit load_unit(const std::string& id) {
    const ApiClient api;
    const RealUnit unit = read_unit(api.call("mu.getById", {{"muId", id}}));
    LoadedUnit loaded{.card = {}, .army = {.people = {}, .headquarters = unit.headquarters, .dormitories = unit.dormitories, .type = unit.type, .announcement = ""}, .region = unit.region};
    animation::PlayerCard& card = loaded.card;
    card.is_unit = true;
    card.id = unit.id;
    card.name = unit.name.empty() ? "?" : unit.name;
    card.picture = unit.picture;
    card.country = unit.country;
    card.members = static_cast<int>(unit.members.size());
    card.level = unit.level;
    card.weekly_damage = unit.weekly;
    card.total_damage = unit.total;
    std::vector<json> questions;
    for (const std::string& member : unit.members) questions.push_back({{"userId", member}});
    if (questions.empty()) return loaded;
    const std::vector<json> players = api.call_many("user.getUserLite", questions);
    for (std::size_t i = 0; i < players.size() && i < unit.members.size(); ++i) {
        if (!players[i].is_object()) continue;  // this one could not be read
        loaded.army.people.push_back({.name = text(players[i], "username"), .level = static_cast<int>(number(players[i], "/leveling/level")),
                                      .damage = number(players[i], "/rankings/weeklyUserDamages/value"), .commander = std::ranges::contains(unit.commanders, unit.members[i]), .picture = text(players[i], "avatarUrl")});
    }
    std::ranges::stable_sort(loaded.army.people, std::ranges::greater{}, &animation::UnitMember::damage);
    return loaded;
}

std::vector<FoundPlayer> find_players(const std::string& name) {
    const ApiClient api;
    std::vector<json> questions;
    for (const json& id : api.call("search.searchAnything", {{"searchText", name}}).value("userIds", json::array())) questions.push_back({{"userId", id}});
    std::vector<FoundPlayer> found;
    if (questions.empty()) return found;
    for (const json& player : api.call_many("user.getUserLite", questions)) if (player.is_object()) found.push_back({text(player, "_id"), text(player, "username"), text(player, "mu")});
    return found;
}

}  // namespace warera
