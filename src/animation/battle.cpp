#include "animation/battle.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <numbers>
#include <string>
#include <system_error>
#include <utility>

namespace animation {
namespace {

constexpr double fighting = 0.9;  // the part of a round before it is decided. After that the result stays for a moment

// From 0 to 1, never backwards, and differently for every number.
double grow(double part, double number) {
    if (part <= 0 || part >= 1) return std::clamp(part, 0.0, 1.0);
    constexpr double circle = 2 * std::numbers::pi;
    const auto wave = [&](double times, double size, double shift) {
        return size * (std::sin(circle * (times * part + shift)) - std::sin(circle * shift));
    };
    return std::clamp(part + wave(1, 0.06, number * 0.37) + wave(3, 0.02, number * 0.71) + wave(7, 0.004, number * 0.13), 0.0, 1.0);
}

}  // namespace

double fight_time(const BattleCard& card, double frame) {
    const auto count = static_cast<double>(std::max<std::size_t>(1, card.rounds.size()));
    const double at = std::clamp((frame - card.start) / std::max(1, card.end - card.start), 0.0, 1.0) * count;
    const double round = std::min(count - 1, std::floor(at));
    return (round + std::min(1.0, (at - round) / fighting)) / count;
}

double frame_of_fight(const BattleCard& card, double time) {
    const auto count = static_cast<double>(std::max<std::size_t>(1, card.rounds.size()));
    const double at = std::clamp(time, 0.0, 1.0) * count, round = std::max(0.0, std::ceil(at - 1e-9) - 1);
    return card.start + (round + (at - round) * fighting) * std::max(1, card.end - card.start) / count;
}

BattleState battle_at(const BattleCard& card, double frame) {
    BattleState state;
    const int count = static_cast<int>(card.rounds.size());
    const double length = std::max(1, card.end - card.start);
    state.part = std::clamp((frame - card.start) / length, 0.0, 1.0);
    if (count == 0) return state;

    const double one = length / count;  // frames of a round
    state.round = std::min(count - 1, static_cast<int>(state.part * count));
    for (int i = 0; i <= state.round; ++i) {
        const BattleRound& round = card.rounds[static_cast<std::size_t>(i)];
        const double decided = card.start + (i + fighting) * one;
        const double part = i < state.round ? 1.0 : std::clamp(1 - (decided - frame) / (fighting * one), 0.0, 1.0);
        // One side: its damage in this round, and how much of its points it has. A graph decides both.
        struct Side { double damage, points; };
        const auto side = [&](const std::vector<FlowPoint>& flow, bool attacks, double usual, int number) -> Side {
            if (flow.size() < 2) return {usual * grow(part, i * 4 + number), grow(part, i * 4 + number + 2)};
            const double from = i == 0 ? 0.0 : flow_at(flow, static_cast<double>(i) / count), to = flow_at(flow, static_cast<double>(i + 1) / count);
            const double now = flow_at(flow, (i + part) / count);
            return {result_of(card, attacks) * (now - from), part >= 1 ? 1.0 : to - from > 1e-9 ? (now - from) / (to - from) : part};
        };
        const Side left = side(card.defender_flow, false, round.defender_damage, 1), right = side(card.attacker_flow, true, round.attacker_damage, 2);
        const double defender = left.damage, attacker = right.damage;
        state.defender_total += defender;
        state.attacker_total += attacker;
        if (part >= 1 && std::max(round.defender_points, round.attacker_points) >= points_to_win) {
            ++(round.attacker_points > round.defender_points ? state.attacker_won : state.defender_won);
            state.since_round_won = frame - decided;
        }
        if (i < state.round) continue;
        state.defender_damage = defender;
        state.attacker_damage = attacker;
        // Nobody has all points before the round is decided.
        const auto points = [&](int all, double share) {
            const int now = static_cast<int>(std::floor(all * share + 1e-6));
            return part < 1 && all >= points_to_win ? std::min(now, points_to_win - 1) : now;
        };
        state.defender_points = points(round.defender_points, left.points);
        state.attacker_points = points(round.attacker_points, right.points);
        state.left = std::max(0.0, decided - std::max(frame, static_cast<double>(card.start)));
    }
    return state;
}

namespace {

struct Size { double size; const char* name; };
constexpr Size sizes[]{{1e33, "Dc"}, {1e30, "No"}, {1e27, "Oc"}, {1e24, "Sp"}, {1e21, "Sx"}, {1e18, "Qi"}, {1e15, "Qa"}, {1e12, "T"}, {1e9, "B"}, {1e6, "M"}, {1e3, "k"}};

// `digits`: after the point. Below 0: two for small numbers and one for others.
std::string write_number(double number, int digits, double nearly) {
    char text[40];
    if (number >= 1e36) {  // nobody has a letter for this
        std::snprintf(text, sizeof text, "%.6g", number);
        std::string out = text;
        if (const auto plus = out.find('+'); plus != std::string::npos) out.erase(plus, 1);
        return out;
    }
    const char* letter = "";
    for (const auto& [size, name] : sizes) {
        if (number < size * nearly) continue;  // 999999 is 1M, and not 1000k
        number /= size;
        letter = name;
        break;
    }
    std::snprintf(text, sizeof text, "%.*f", *letter == '\0' ? 0 : digits >= 0 ? digits : number < 9.995 ? 2 : 1, number);
    std::string out = text;
    if (out.find('.') != std::string::npos) {
        while (out.back() == '0') out.pop_back();
        if (out.back() == '.') out.pop_back();
    }
    return out + letter;
}

}  // namespace

std::string short_number(double number) { return write_number(number, -1, 0.9995); }
std::string exact_number(double number) { return write_number(number, 3, 0.9999995); }

std::optional<double> read_number(const std::string& text) {
    std::string digits, letters;
    for (const char letter : text) {
        if (std::isspace(static_cast<unsigned char>(letter))) continue;
        const bool exponent = (letter == 'e' || letter == 'E') && letters.empty() && !digits.empty();
        if (letters.empty() && (std::isdigit(static_cast<unsigned char>(letter)) || letter == '.' || letter == ',' || exponent)) digits += letter;
        else letters += static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
    }
    // One comma without three digits behind it is a point: 4,5M. All others only make a long number easier to read.
    const auto comma = digits.find(',');
    if (comma != std::string::npos && digits.find(',', comma + 1) == std::string::npos && digits.find('.') == std::string::npos && digits.size() - comma != 4) digits[comma] = '.';
    std::erase(digits, ',');
    double number = 0;
    const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), number);
    if (digits.empty() || error != std::errc{} || end != digits.data() + digits.size()) return std::nullopt;
    if (!letters.empty()) {
        const auto found = std::ranges::find_if(sizes, [&](const Size& size) {
            std::string name = size.name;
            for (char& letter : name) letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
            return name == letters;
        });
        if (found == std::end(sizes)) return std::nullopt;
        number *= found->size;
    }
    return std::isfinite(number) ? std::optional(number) : std::nullopt;
}

}  // namespace animation
