#pragma once

#include <functional>
#include <memory>
#include <vector>

#include "animation/ground.hpp"
#include "animation/rules.hpp"
#include "animation/scene.hpp"
#include "animation/traffic.hpp"

// The commander of a group. It decides where every unit of the group is at any moment. A group that stops at
// its goal is planned like this:
//
//   1. It looks for a way from the start to the goal, through the places in between. Ships avoid land, and tanks
//      avoid water (see ground.hpp and rules.hpp). If there is no way, they stop at the shore. Or they take ships:
//      then there is one March to the coast, one for the ships, and one for the way after that.
//   2. Everyone gets a place to start and a place to stop that is on good ground and can be reached. Who goes
//      where is chosen so that the ways are short, because then they do not cross.
//   3. Everyone gets a lane of their own: from their first place onto the way, beside the others, and from there
//      to their last place. Where the way is narrow, the lanes come together.
//   4. They drive it once, and wait for each other where it gets crowded (see traffic.hpp). That is written down.
//
// So nobody ever leaves their lane, however many there are. Groups that do not stop (jets that circle, missiles)
// fly in formation, and need no lanes.
//
// Any frame can be asked for, in any order.
namespace animation {

struct Stand {
    float x = 0, y = 0;
    float heading = 0;    // degrees
    float speed = 0;      // 1 is the usual speed of the group
    float travelled = 0;  // how far along the way, in unit lengths
};

// A place in a formation, in unit lengths from its middle.
struct Slot {
    float forward = 0, side = 0;
};
std::vector<Slot> make_formation(Formation formation, int count, float width);

// A path that was drawn by the user, in map units.
struct Route {
    std::vector<Value> points;
    SpeedGraph speed;

    bool operator==(const Route&) const = default;
};
// The path that this group follows, if there is one. `group` gets its times and its ends.
std::optional<Route> route_of(const Scene& scene, Group& group);

class March {
public:
    March(const Group& group, const Body& body, const IsLand& is_land, std::optional<Route> route = {});

    // Units that are drawn bigger than Body::size right now also stand farther apart.
    Stand at(int member, double frame, float size) const;

    // With a military unit at one of the ends: 0 while it is inside, 1 outside, and in between at the gate.
    float shown(int member, double frame, float size) const;

    // The way of the middle of the group. `part` goes from 0 (the start) to 1 (the goal).
    Value way(double part) const;
    double arrival(int member) const;     // the frame when this unit is there
    double progress(double frame) const;  // how much of the way is done
    Value start_place(int member, float size) const;
    Value end_place(int member, float size) const;

    bool is_cut_off() const { return cut_off_; }  // there is no way to the goal, so they stop where the way ends
    const std::vector<Spot>& missing_way() const { return rest_of_way_; }  // the part that they cannot go
    bool is_on_bridge(Spot place) const;
    // Every bridge as a line, in map units.
    std::vector<std::vector<Spot>> all_bridges() const;

    // Landing ships, if the group needs them.
    int ships() const;
    float ship_length() const;  // compared to one of its units
    Stand ship_at(int ship, double frame, float size) const;
    bool is_carried(int member, double frame) const;  // on a ship, or on its way onto it or off it

private:
    using Place = Spot;
    struct Offset { float x = 0, y = 0; };  // in unit lengths, not turned

    void find_way(const Body& body);
    void stop_at_shore(std::vector<Spot>& corners);  // cuts off the way where the water is too wide
    bool take_ships(const Body& body, const IsLand& is_land);
    Stand crossing(int member, double frame, float size) const;
    Stand on_deck(int member, double frame, float size) const;
    void give_places(const Body& body);
    void leave_one_by_one();  // out of a base, in waves
    double along(int member, double frame, float size) const;  // on the way, in map units. Below 0: not out yet
    void make_lanes(const Body& body, bool last_to_the_edge);
    std::vector<Spot> find_room(const std::vector<Spot>& wanted, const std::vector<Spot>& taken, Spot middle, float heading, float room, float extent) const;
    bool fits(Spot place, float heading) const;  // the whole unit is on good ground
    Place on_way(double distance) const;
    Place direction(double distance) const;  // has length 1
    Place marching(int member, double distance, float size) const;
    Place place(int member, double frame, float size) const;
    Place spread(int member, Place place, double time, float size) const;
    double distance_at(int member, double frame) const;
    double driven(double time) const;         // from 0 to 1
    double traffic_time(double frame) const;  // the clock of the traffic, which the speed graph makes faster and slower

    Group group_;
    std::optional<Route> route_;
    IsBad is_bad_;          // empty if every ground is good
    float unit_ = 1;        // the length of one unit, in map units
    bool stops_ = true;     // they stop at the goal
    bool settles_ = false;  // they fly to a place of their own at the end
    std::vector<Place> way_;  // the same distance between all of them
    double way_length_ = 0;
    double look_ahead_ = 3;  // points of the way: wide groups turn more slowly
    float circle_ = 0;  // radius
    std::vector<Slot> slots_;      // in the marching formation
    std::vector<Offset> camp_;     // where everyone stops, from the goal
    std::vector<double> delay_;    // frames
    double longest_delay_ = 0;
    float facing_ = 0;

    bool cut_off_ = false;
    float body_width_ = 0.6f;
    std::vector<std::vector<Spot>> bridges_;
    std::vector<Spot> rest_of_way_;  // when it is cut off: the water, and the way behind it
    float water_ = 0;                // how much of that is water
    struct Voyage {
        std::shared_ptr<const March> before, ships, after;
        std::int32_t boards = 0, sails = 0, lands = 0, drives = 0;  // the frames when these begin
    };
    std::optional<Voyage> voyage_;

    std::vector<Lane> lanes_;  // from the start of the way, in unit lengths
    std::optional<Traffic> traffic_;
    std::vector<Place> centers_;  // of the group, at even steps of the traffic's clock
};

// Making a March takes a moment, so the ones that were just used are kept. Several threads may ask at once.
// `ground` must change when is_land changes, for example the name of the world.
std::shared_ptr<const March> march_of(const Group& group, const Body& body, const IsLand& is_land, const std::string& ground,
                                      const std::optional<Route>& route = {});

}  // namespace animation
