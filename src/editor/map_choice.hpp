#pragma once

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// One thing on the map: a whole country, or one region of it.
struct MapPick {
    std::string country;  // an id. Land without a country has an empty one
    std::string region;   // an id, or empty: the whole country
    bool operator==(const MapPick&) const = default;
};

// What is selected on the map. The last pick is the main one: the Inspector shows it.
struct MapChoice {
    std::optional<std::string> country;
    std::string region;
    std::vector<MapPick> others;  // picked before it, with Ctrl
    std::string card{};           // the region whose battle card was clicked, or empty

    // A click on `clicked`, which belongs to `owner` now. Both are empty at sea.
    void click(const std::string& clicked, const std::string& owner, bool is_double);
    void toggle(const MapPick& pick);  // adds it, or takes it away
    void add(const MapPick& pick) { if (!contains(pick)) toggle(pick); }
    std::vector<MapPick> all() const;  // the main one is the last
    bool contains(const MapPick& pick) const { return std::ranges::contains(all(), pick); }
    bool operator==(const MapChoice&) const = default;
};

inline void MapChoice::click(const std::string& clicked, const std::string& owner, bool is_double) {
    if (clicked.empty()) {
        *this = {};
        return;
    }
    const bool was_alone = others.empty();
    card.clear();
    others.clear();
    const bool wants_region = is_double || (was_alone && country == owner) || owner.empty();
    country = owner;
    region = wants_region ? clicked : "";
}

inline std::vector<MapPick> MapChoice::all() const {
    std::vector<MapPick> picks = others;
    if (country) picks.push_back({*country, region});
    return picks;
}

inline void MapChoice::toggle(const MapPick& pick) {
    std::vector<MapPick> picks = all();
    if (std::erase(picks, pick) == 0) picks.push_back(pick);
    *this = {};
    if (picks.empty()) return;
    country = picks.back().country;
    region = picks.back().region;
    picks.pop_back();
    others = std::move(picks);
}
