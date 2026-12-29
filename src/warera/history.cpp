#include "warera/history.hpp"

#include <string>
#include <utility>

#include "warera/api.hpp"

namespace warera {

animation::WarHistory download_history(const World& world, double days) {
    const double until = animation::seconds_of(world.updated);
    if (until <= 0) throw ApiError(0, "this world file does not say when it was made");
    const double since = until - days * 86400;

    const ApiClient api;
    std::vector<animation::OwnerChange> changes;
    json question{{"limit", 100}, {"eventTypes", {"regionTransfer", "regionLiberated", "battleEnded"}}};
    for (int page = 0; page < 60; ++page) {
        const json answer = api.call("event.getEventsPaginated", question);
        double oldest = until;
        for (const json& event : answer.at("items")) {
            const double time = animation::seconds_of(event.value("createdAt", ""));
            oldest = std::min(oldest, time);
            const json data = event.value("data", json::object());
            const std::string type = data.value("type", "");
            const auto add = [&](const json& region, const json& from, const json& to) {
                if (region.is_string() && from.is_string() && to.is_string()) changes.push_back({time, region, from, to});
            };
            if (type == "regionTransfer") {
                const json countries = data.value("countries", json::array());
                if (countries.size() != 2) continue;
                for (const json& region : data.value("regions", json::array())) add(region, countries[0], countries[1]);
            } else if (type == "regionLiberated") {
                add(data.value("region", json()), data.value("fromCountry", json()), data.value("toCountry", json()));
            } else if (type == "battleEnded" && data.value("wonBy", "") == "attacker") {
                add(data.value("defenderRegion", json()), data.value("defenderCountry", json()), data.value("attackerCountry", json()));
            }
        }
        if (oldest <= since || !answer.contains("nextCursor") || answer["nextCursor"].is_null()) break;
        question["cursor"] = answer["nextCursor"];
    }
    std::map<std::string, std::string> now;
    for (const Region& region : world.regions) now[region.id] = region.owner;
    return animation::rebuild_history(std::move(changes), now, since, until);
}

}  // namespace warera
