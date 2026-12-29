#include "animation/war_history.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace animation {

WarHistory rebuild_history(std::vector<OwnerChange> changes, const std::map<std::string, std::string>& now, double since, double until) {
    std::erase_if(changes, [&](const OwnerChange& change) { return change.time <= since || change.time > until || !now.contains(change.region); });
    std::ranges::stable_sort(changes, {}, &OwnerChange::time);
    std::map<std::string, std::vector<const OwnerChange*>> by_region;
    for (const OwnerChange& change : changes) {
        auto& news = by_region[change.region];
        // A battle that was won, and the change that comes from it, can both be in the news.
        const bool twice = !news.empty() && news.back()->to == change.to && news.back()->from == change.from && change.time - news.back()->time < 600;
        if (!twice && change.from != change.to) news.push_back(&change);
    }
    std::erase_if(by_region, [](const auto& one) { return one.second.empty(); });

    WarHistory history;
    for (const auto& [region, news] : by_region) {
        const std::string& today = now.at(region);
        std::string owner = news.front()->from;
        if (owner != today) history.start[region] = owner;
        for (std::size_t i = 0; i < news.size(); ++i) {
            const std::string& next = i + 1 < news.size() ? news[i + 1]->from : today;
            if (news[i]->to != owner) history.moves.push_back({news[i]->time, region, news[i]->to});
            if (next != news[i]->to) {  // it went back without any news, somewhere in between
                const double after = i + 1 < news.size() ? news[i + 1]->time : until;
                history.moves.push_back({(news[i]->time + after) / 2, region, next});
                ++history.unclear;
            }
            owner = next;
        }
    }
    std::ranges::stable_sort(history.moves, {}, &OwnerMove::time);
    return history;
}

double seconds_of(const std::string& iso) {
    int year = 0, month = 0, day = 0, hour = 0, minute = 0;
    double second = 0;
    if (std::sscanf(iso.c_str(), "%d-%d-%dT%d:%d:%lf", &year, &month, &day, &hour, &minute, &second) != 6) return 0;
    const std::chrono::year_month_day date{std::chrono::year(year), std::chrono::month(static_cast<unsigned>(month)), std::chrono::day(static_cast<unsigned>(day))};
    if (!date.ok()) return 0;
    return static_cast<double>(std::chrono::sys_days(date).time_since_epoch().count()) * 86400.0 + hour * 3600 + minute * 60 + second;
}

std::string date_text(double seconds, bool with_hour) {
    static constexpr std::array months{"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
    const auto days = static_cast<int>(std::floor(seconds / 86400.0));
    const std::chrono::year_month_day date{std::chrono::sys_days(std::chrono::days(days))};
    char text[64];
    std::snprintf(text, sizeof text, "%u %s %d", static_cast<unsigned>(date.day()), months[static_cast<unsigned>(date.month()) - 1], static_cast<int>(date.year()));
    std::string out = text;
    if (with_hour) {
        std::snprintf(text, sizeof text, ", %02d:00", static_cast<int>((seconds - days * 86400.0) / 3600.0));
        out += text;
    }
    return out;
}

}  // namespace animation
