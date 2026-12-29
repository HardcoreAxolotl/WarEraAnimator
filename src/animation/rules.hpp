#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "animation/ground.hpp"
#include "animation/scene.hpp"

// Who may be where: no truck in the sea, and no ship on land. Everything that places or checks a unit asks here.
namespace animation {

enum class Domain { land, sea, air };

// What has to be known about a kind of unit to move it.
struct Body {
    Domain domain = Domain::land;
    float width = 0.6f;       // compared to its length
    bool likes_columns = false;  // trucks drive behind each other
    float size = 1;              // they are drawn this much bigger than Group::length says

    bool operator==(const Body&) const = default;
};
using BodyOf = std::function<Body(const std::string& unit)>;  // by its name in units.hpp

// Is there land at this place, in map units? Without it, everything counts as good ground.
using IsLand = std::function<bool(float x, float y)>;

// A unit on the map: its middle, where it looks (degrees), and how long and wide it is.
struct Footing {
    float x = 0, y = 0, heading = 0;
    float length = 1, width = 0.5f;
};

// Nose, tail and both sides are on the right ground. `is_bad`: see ground.hpp.
bool stands_well(const IsBad& is_bad, const Footing& unit);
bool can_stand(Domain domain, const IsLand& is_land, const Footing& unit);
// The nearest place where all of it fits. Nothing if there is none within 45 degrees.
std::optional<Spot> nearest_stand(Domain domain, const IsLand& is_land, Footing unit);

// Parts of a line that are on the wrong ground, as distances from its beginning. Very short ones do not count.
struct Run { float from = 0, to = 0; };
std::vector<Run> wrong_runs(const IsBad& is_bad, const std::vector<Spot>& line, float step, float shortest);

enum class ProblemKind { wrong_ground, on_its_path, cut_off };
struct Problem {
    int id = 0;               // of the object or the group
    ProblemKind kind{};
    Domain domain{};
    std::int32_t frame = 0;   // when it begins
    int path = 0;             // the id of the path that leads there, or 0
    std::string text;         // for people
};
// Everything that breaks the rules, apart from what has `allow_anywhere`.
std::vector<Problem> problems(const Scene& scene, const IsLand& is_land, const std::string& ground, const BodyOf& body_of);
// Older films had no rules. What was wrong in them stays as it was.
void allow(Scene& scene, const std::vector<Problem>& problems);

// The kind of ground that a path needs, for those that follow it. Nothing: any ground is fine.
std::optional<Domain> domain_of_path(const Scene& scene, const Object& path, const BodyOf& body_of);
// New points around the wrong ground. False if there is no other way: then nothing has changed.
bool fix_path(Scene& scene, int path, const IsLand& is_land, const BodyOf& body_of);

}  // namespace animation
