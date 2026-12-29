#pragma once

#include <functional>
#include <vector>

// Finds ways over a part of the map: around water for tanks, around land for ships.
namespace animation {

struct Spot {
    float x = 0, y = 0;
};
float distance(Spot a, Spot b);

// True where this kind of unit should not be.
using IsBad = std::function<bool(Spot)>;

struct Box {
    float left = 0, top = 0, right = 0, bottom = 0;
    void add(Spot spot);
    void grow(float more);
};

// The area as small squares that know how far the wrong ground is. Going over it is very expensive but not
// forbidden, because sometimes there is no other way.
class Ground {
public:
    // `room` is how far they would like to stay away from the wrong ground. With `near`, only the squares close to
    // this line are used: that makes small squares possible over a big area.
    Ground(IsBad is_bad, Box box, float square, float room, const std::vector<Spot>* near = nullptr, float near_distance = 0, float wrong_price = 300);

    std::vector<Spot> way(Spot from, Spot to) const;  // with only the corners that are needed
    float cost(Spot from, Spot to) const;             // of going there in a straight line
    bool is_free(Spot from, Spot to) const;           // no wrong ground on the straight line
    bool is_bad(Spot spot) const { return is_bad_ && is_bad_(spot); }
    Spot nearest_good(Spot spot) const;               // or the spot itself, if there is nothing better
    // Everything that can be reached without touching the wrong ground.
    std::vector<Spot> reachable(Spot from) const;

private:
    int column(float x) const;
    int row(float y) const;
    std::size_t index(int x, int y) const { return static_cast<std::size_t>(y) * static_cast<std::size_t>(columns_) + static_cast<std::size_t>(x); }
    Spot middle(int x, int y) const { return {box_.left + (static_cast<float>(x) + 0.5f) * square_, box_.top + (static_cast<float>(y) + 0.5f) * square_}; }

    IsBad is_bad_;
    Box box_;
    float square_ = 1;
    float wrong_price_ = 300;
    int columns_ = 1, rows_ = 1;
    std::vector<char> bad_;
    std::vector<float> price_;  // below 0: not looked at
};

// The best way through all the stops. Looks at a bigger part of the world if there is no good way nearby.
// `wrong_price`: how many times as far they would go to stay on good ground.
std::vector<Spot> find_way(const IsBad& is_bad, const std::vector<Spot>& stops, float length, float room, float wrong_price = 300);

// The same line with round corners and the same number of points. It never cuts a corner through ground that
// `is_good` does not like, if the line itself was good there. `reach` is counted in points.
std::vector<Spot> round_corners(const std::vector<Spot>& line, int reach, const std::function<bool(Spot)>& is_good);

// `count` points with the same distance between them.
std::vector<Spot> spread_out(const std::vector<Spot>& line, std::size_t count, double& length);

}  // namespace animation
