#pragma once

#include <functional>
#include <optional>

#include "animation/ground.hpp"
#include "animation/rules.hpp"
#include "animation/scene.hpp"

// A military unit on the board. Paths and groups can begin or end there: then units come out of it one after another,
// or drive in and are gone. How that looks at any moment is decided by March::shown() and Scene::out_of_base().
namespace animation {

// Where a ship of this length lies when it belongs to a base here. Nothing if the sea is too far away.
using Shore = std::function<std::optional<Spot>(Spot base, float length)>;

// Puts the ends of paths and groups at their bases, wherever those are now. Call it after every change.
void connect_bases(Scene& scene, const BodyOf& body_of, const Shore& shore);

// Puts a member in every unit of the group, as long as there are any. Those who ride nothing else yet come first.
void seat_members(const Scene& scene, Group& group, const Object& base);

std::vector<UnitMember> made_up_members(int count, int seed);

}  // namespace animation
