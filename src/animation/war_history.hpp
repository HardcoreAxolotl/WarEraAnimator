#pragma once

#include <map>
#include <string>
#include <vector>

// Who owned which region at any moment, worked out from the news and from the map of today.
namespace animation {

// What the news says: at this time (seconds since 1970) the region went from one country to another.
struct OwnerChange {
    double time = 0;
    std::string region, from, to;
};

struct OwnerMove {
    double time = 0;
    std::string region, owner;  // who has it from now on
    bool operator==(const OwnerMove&) const = default;
};

struct WarHistory {
    std::map<std::string, std::string> start;  // only the regions that belonged to someone else than today
    std::vector<OwnerMove> moves;              // oldest first
    int unclear = 0;                           // how many of the moves were not in the news: their time is a guess
};

// Conquered land can go back to its first country without any news, days later. The next news about a region says who
// owned it by then, so such a move is put halfway between the two. In the end the map is always the one of `now`.
WarHistory rebuild_history(std::vector<OwnerChange> changes, const std::map<std::string, std::string>& now, double since, double until);

double seconds_of(const std::string& iso);  // "2026-12-29T09:42:08.951Z", in seconds since 1970. 0 if it is no date
std::string date_text(double seconds, bool with_hour);  // "29 December 2026"

}  // namespace animation
