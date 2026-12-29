#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "animation/scene.hpp"

// Who takes which land, in which order and when. Only numbers: what a war looks like is made in editor/attacks.cpp.
namespace animation {

struct Land {
    struct Side {
        int region = -1;   // an index
        float border = 0;  // how long the border is. 0: it is on the other side of a sea
    };
    std::string id, owner;  // at the moment when the attack begins
    float x = 0, y = 0;     // its middle
    float size = 0;
    bool capital = false;   // of the country that owns it
    std::vector<Side> sides;
};

struct PlannedCapture {
    int region = -1, from = -1;  // indexes. It comes from there, which belongs to the same country by then
    std::string owner;           // the new one
    std::int32_t frame = 0, length = 1;  // the frame counts from the beginning of the attack
    bool by_sea = false;
    bool first = false;  // where this attacker begins: a front
    bool back = false;   // the old owner takes it back
    bool operator==(const PlannedCapture&) const = default;
};

// In the order in which they happen. The same settings always give the same plan.
// Every region goes to the attacker with the shortest way to it, but everyone gets some land first. Those with the
// longest border choose first, so they are the ones who take part when there is too little for all.
std::vector<PlannedCapture> plan_attack(const std::vector<Land>& land, const AttackSettings& settings);

}  // namespace animation
