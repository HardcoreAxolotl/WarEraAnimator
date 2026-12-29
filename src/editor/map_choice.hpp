#pragma once

#include <optional>
#include <string>

// What is selected on the map: a whole country, or one region of it.
struct MapChoice {
    std::optional<std::string> country;  // an id. Land without a country has an empty one
    std::string region;                  // an id, or empty: the whole country

    // A click on `clicked`, which belongs to `owner` now. Both are empty at sea.
    void click(const std::string& clicked, const std::string& owner, bool is_double);
    bool operator==(const MapChoice&) const = default;
};

inline void MapChoice::click(const std::string& clicked, const std::string& owner, bool is_double) {
    if (clicked.empty()) {
        *this = {};
        return;
    }
    const bool wants_region = is_double || country == owner || owner.empty();
    country = owner;
    region = wants_region ? clicked : "";
}
