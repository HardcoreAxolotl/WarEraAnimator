#pragma once

#include "animation/scene.hpp"
#include "include/core/SkCanvas.h"
#include "include/core/SkMatrix.h"
#include "map_art.hpp"
#include "warera/world.hpp"

// From map units to the picture, as the camera sees it at this frame.
SkMatrix map_matrix(const animation::Scene& scene, double frame);
// The same without the shaking of explosions.
SkMatrix still_map_matrix(const animation::Scene& scene, double frame);

// The sea, the land, its borders and names. It covers the whole picture. How it looks is in map_look.hpp.
void draw_map(SkCanvas& canvas, const MapArt& art, const warera::World& world, const animation::Scene& scene, double frame);

// The small cards that come with the world, where they are in the picture.
struct MapCard {
    int region = -1;                 // an index
    std::string defender, attacker;  // country ids
    animation::BattleCard card;
    SkRect box{};
};
std::vector<MapCard> map_cards(const warera::World& world, const animation::Scene& scene, double frame);

// Units have their country's color, but brighter than the land they drive over.
SkColor4f country_unit_color(const warera::World& world, const animation::MapLayer& map, const std::string& country);
// How two countries stand to each other in the game.
animation::Relation original_relation(const warera::World& world, const std::string& a, const std::string& b);
// The name in the film, which the user can change.
std::string country_film_name(const warera::World& world, const animation::MapLayer& map, const std::string& country);
