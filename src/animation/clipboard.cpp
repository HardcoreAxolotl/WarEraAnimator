#include "animation/clipboard.hpp"

#include <map>

namespace animation {

Clipboard copy_things(const Scene& scene, const std::set<int>& ids) {
    Clipboard copied;
    for (const Object& object : scene.objects) if (ids.contains(object.id)) copied.objects.push_back(object);
    for (const Group& group : scene.groups) if (ids.contains(group.id)) copied.groups.push_back(group);
    for (const Link& link : scene.links) if (ids.contains(link.id)) copied.links.push_back(link);
    return copied;
}

std::vector<int> paste_things(Scene& scene, const Clipboard& clipboard, const char* more) {
    std::map<int, int> new_ids;
    for (const Object& object : clipboard.objects) new_ids[object.id] = scene.next_id++;
    for (const Group& group : clipboard.groups) new_ids[group.id] = scene.next_id++;
    // Something that was not copied along is still the same one, if it is still there.
    const auto now = [&](int id) {
        if (const auto found = new_ids.find(id); found != new_ids.end()) return found->second;
        return scene.find(id) || scene.find_group(id) ? id : 0;
    };
    std::vector<int> pasted;
    for (Object object : clipboard.objects) {
        object.parent = now(object.parent);
        object.follows = now(object.follows);
        object.path.from_base = now(object.path.from_base);
        object.path.to_base = now(object.path.to_base);
        object.id = new_ids.at(object.id);
        object.name += more;
        pasted.push_back(object.id);
        scene.objects.push_back(std::move(object));
    }
    for (Group group : clipboard.groups) {
        group.follows = now(group.follows);
        group.from_base = now(group.from_base);
        group.to_base = now(group.to_base);
        group.target = now(group.target);
        group.id = new_ids.at(group.id);
        group.name += more;
        pasted.push_back(group.id);
        scene.groups.push_back(std::move(group));
    }
    for (Link link : clipboard.links) {  // links to something that is gone are removed by settle_links()
        const auto target = new_ids.find(link.to);
        link.id = new_ids.at(link.id);
        if (target != new_ids.end()) link.to = target->second;
        scene.links.push_back(link);
    }
    return pasted;
}

std::vector<int> leaders_of(const Scene& scene, const std::set<int>& ids) {
    std::vector<int> leaders;
    const auto comes_along = [&](const Object& object) {
        const Object* one = &object;
        for (int steps = 0; one && steps < 100; ++steps) {
            const int next = one->follows != 0 ? one->follows : one->parent;
            if (next != object.id && ids.contains(next)) return true;
            one = next == 0 ? nullptr : scene.find(next);
        }
        return false;
    };
    for (const Object& object : scene.objects) if (ids.contains(object.id) && !comes_along(object)) leaders.push_back(object.id);
    for (const Group& group : scene.groups) if (ids.contains(group.id) && !ids.contains(group.follows)) leaders.push_back(group.id);
    return leaders;
}

}  // namespace animation
