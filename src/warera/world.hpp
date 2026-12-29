#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "animation/battle.hpp"
#include "include/core/SkColor.h"
#include "include/core/SkPath.h"
#include "include/core/SkPoint.h"
#include "include/core/SkRect.h"
#include "warera/api.hpp"

// War Era's map and countries at one moment, as the server gave them. It never changes after loading:
// what the user does to it is in the scene (animation::MapLayer), so several threads can draw it at once.
namespace warera {

struct Country {
    std::string id, name, code;
    SkColor4f color;
    std::vector<std::string> wars, allies;  // country ids
    double money = 0;
    double weekly_damage = 0;
};

struct Upgrade {
    std::string kind;  // "base", "bunker" or "pacificationCenter"
    int level = 0;
};

struct Region {
    std::string id, name;
    std::string owner;        // country ids. Empty: no country
    std::string first_owner;  // when the game began
    std::vector<int> neighbors;       // indexes into World::regions. Some are on the other side of a sea
    std::vector<int> land_neighbors;  // only the ones with a border in common
    std::vector<Upgrade> upgrades;
    std::string resource;  // what is in the ground, for example "gold". Often empty
    int population = 0;
    std::string city;  // the main city
    SkPoint city_place;
    bool is_capital = false;
    SkPoint label;
    SkRect bounds;
};

// A battle that was being fought when the world was pulled.
struct Battle {
    int from = -1;  // where the attack comes from, or -1 when people rise up inside the region itself
    int region = -1;  // where the fighting is. Both are indexes into World::regions
    std::string attacker, defender;  // country ids
    animation::BattleCard card;      // its numbers at that moment. No rounds: this world file does not know them
};

// A city as it is seen at night.
struct Light {
    SkPoint place;
    float size = 0;  // 0 to 1
};

// A line of the map, shared by the regions on both sides.
struct Border {
    std::vector<SkPoint> points;
    SkRect bounds;
    int a = -1, b = -1;  // indexes into World::regions. b is -1 on a coast
};

// The whole map with corners smaller than "tolerance" (in degrees) left out.
struct Level {
    float tolerance = 0.0f;
    std::vector<SkPath> paths;  // one for each region, in the same order
    std::vector<Border> borders;
};

class World {
public:
    std::string name;     // the file it came from, without its folder
    std::string updated;  // when the server made it
    std::vector<Country> countries;  // by name
    std::vector<Region> regions;
    std::vector<Battle> battles;
    std::vector<Light> lights;
    std::vector<std::pair<int, int>> sea_routes;  // regions that are neighbors across a sea
    bool knows_capitals = false;
    bool is_old = false;  // saved before the editor kept everything it now shows
    std::vector<Level> levels;  // from exact to coarse

    int region_index(const std::string& id) const;  // -1 if there is none
    int country_index(const std::string& id) const;  // -1 if there is none
    const Country* country(const std::string& id) const;
    int region_at(SkPoint map_point) const;  // -1 at sea
    bool is_land(SkPoint map_point) const;   // much faster, and good to 1/32 of a degree
    bool at_war(const std::string& a, const std::string& b) const;
    bool are_allies(const std::string& a, const std::string& b) const;
    const Level& level_for(double pixels_per_degree) const;

private:
    friend std::shared_ptr<const World> load_world(const std::filesystem::path& file);
    void draw_land();
    void place_lights();
    std::vector<bool> land_;  // the whole world in small squares, one bit each
    std::unordered_map<std::string, int> region_indexes_;
    std::unordered_map<std::string, int> country_indexes_;
};

// Longitude and latitude to flat map units: Mercator, measured in degrees, y pointing down.
SkPoint project(double longitude, double latitude);

// Asks the server for today's world and saves it in this folder. Returns the name of the new file.
std::string download_world(const ApiClient& api, const std::filesystem::path& folder);
std::shared_ptr<const World> load_world(const std::filesystem::path& file);

}  // namespace warera
