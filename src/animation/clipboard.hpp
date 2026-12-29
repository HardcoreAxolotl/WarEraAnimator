#pragma once

#include <set>
#include <vector>

#include "animation/scene.hpp"

namespace animation {

// Objects and groups that were copied. What they have to do with each other stays so in every paste.
struct Clipboard {
    std::vector<Object> objects;
    std::vector<Group> groups;
    std::vector<Link> links;  // of these things
    bool empty() const { return objects.empty() && groups.empty(); }
};

Clipboard copy_things(const Scene& scene, const std::set<int>& ids);
// Returns the new ids, in the order of the scene. `more` is written behind the names.
std::vector<int> paste_things(Scene& scene, const Clipboard& clipboard, const char* more = "");

// Those that have to be moved to move all of them: not the ones that already come along with another one.
std::vector<int> leaders_of(const Scene& scene, const std::set<int>& ids);

}  // namespace animation
