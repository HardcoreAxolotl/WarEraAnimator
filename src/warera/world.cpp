#include "warera/world.hpp"

#include "warera/battles.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <map>
#include <numbers>
#include <random>
#include <set>
#include <stdexcept>
#include <string_view>
#include <utility>

#include "include/core/SkBitmap.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPathBuilder.h"
#include "map_look.hpp"

namespace warera {
namespace {

constexpr int file_version = 4;  // 1 had no upgrades and resources, 2 no wars, 3 no numbers of battles

constexpr int land_detail = 32;  // squares per degree, for World::is_land: about 3 km each

using Line = std::vector<SkPoint>;

SkColor4f color_of(const json& country) {
    const auto scheme = map_look::schemes.find(country.value("scheme", ""));
    SkColor4f color = scheme == map_look::schemes.end() ? map_look::no_country : scheme->second;
    const std::string accent = country.value("mapAccent", "normal");
    const float light = accent == "light" ? map_look::light_accent : accent == "dark" ? map_look::dark_accent : 1.0f;
    for (float* part : {&color.fR, &color.fG, &color.fB}) *part = std::min(1.0f, *part * light);
    return color;
}

// ---------------------------------------------------------------- lines

// Every border is stored once, as a first point and then steps from the point before.
std::vector<Line> decode_lines(const json& topology) {
    const json& transform = topology.at("transform");
    const double scale_x = transform.at("scale").at(0), scale_y = transform.at("scale").at(1);
    const double move_x = transform.at("translate").at(0), move_y = transform.at("translate").at(1);
    std::vector<Line> lines;
    for (const json& steps : topology.at("arcs")) {
        long long x = 0, y = 0;  // every line starts again from zero
        Line line;
        for (const json& step : steps) {
            x += step.at(0).get<long long>();
            y += step.at(1).get<long long>();
            line.push_back(project(x * scale_x + move_x, y * scale_y + move_y));
        }
        lines.push_back(std::move(line));
    }
    return lines;
}

float distance_to_segment(SkPoint p, SkPoint a, SkPoint b) {
    const SkVector along = b - a;
    const float length = along.dot(along);
    const float t = length > 0.0f ? std::clamp((p - a).dot(along) / length, 0.0f, 1.0f) : 0.0f;
    return (p - (a + along * t)).length();
}

// Leaves out points that change the line by less than the tolerance (Douglas-Peucker). It works on
// lines and not on regions, so neighbors still fit together without gaps.
Line simplify(const Line& line, float tolerance) {
    if (line.size() < 3 || tolerance <= 0.0f) return line;
    std::vector<bool> keep(line.size(), false);
    keep.front() = keep.back() = true;
    const bool ring = line.front() == line.back();
    // A small island must stay an island, and not become a line.
    if (ring && line.size() > 4) keep[line.size() / 3] = keep[line.size() * 2 / 3] = true;

    std::vector<std::pair<std::size_t, std::size_t>> parts;
    std::size_t before = 0;
    for (std::size_t i = 1; i < line.size(); ++i) {
        if (keep[i]) parts.emplace_back(std::exchange(before, i), i);
    }
    while (!parts.empty()) {
        const auto [first, last] = parts.back();
        parts.pop_back();
        float biggest = tolerance;
        std::size_t farthest = 0;
        for (std::size_t i = first + 1; i < last; ++i) {
            const float distance = distance_to_segment(line[i], line[first], line[last]);
            if (distance > biggest) {
                biggest = distance;
                farthest = i;
            }
        }
        if (farthest == 0) continue;
        keep[farthest] = true;
        parts.emplace_back(first, farthest);
        parts.emplace_back(farthest, last);
    }
    Line out;
    for (std::size_t i = 0; i < line.size(); ++i) {
        if (keep[i]) out.push_back(line[i]);
    }
    return out;
}

// A negative number means "walk this line backwards", and its real index is ~i.
std::size_t line_index(int index) { return static_cast<std::size_t>(index < 0 ? ~index : index); }

Line join_ring(const std::vector<Line>& lines, const json& indexes) {
    Line ring;
    for (const int index : indexes) {
        Line part = lines.at(line_index(index));
        if (index < 0) std::ranges::reverse(part);
        // It starts where the last one ended.
        ring.insert(ring.end(), part.begin() + (ring.empty() || part.empty() ? 0 : 1), part.end());
    }
    return ring;
}

SkPath region_path(const std::vector<Line>& lines, const json& shape) {
    SkPathBuilder builder;
    builder.setFillType(SkPathFillType::kEvenOdd);  // so that holes stay holes
    const auto add_polygon = [&](const json& rings) {
        for (const json& indexes : rings) builder.addPolygon(join_ring(lines, indexes), true);
    };
    if (shape.at("type") == "Polygon") add_polygon(shape.at("arcs"));
    else for (const json& rings : shape.at("arcs")) add_polygon(rings);
    return builder.detach();
}

Level make_level(const std::vector<Line>& exact, const json& shapes, float tolerance) {
    Level level{.tolerance = tolerance, .paths = {}, .borders = {}};
    std::vector<Line> lines;
    for (const Line& line : exact) lines.push_back(simplify(line, tolerance));

    std::vector<std::set<int>> users(lines.size());
    for (int region = 0; region < static_cast<int>(shapes.size()); ++region) {
        level.paths.push_back(region_path(lines, shapes[region]));
        level.paths.back().getBounds();  // Skia remembers it, and threads must not all do that at once
        const std::function<void(const json&)> visit = [&](const json& value) {
            if (value.is_array()) for (const json& inner : value) visit(inner);
            else users.at(line_index(value.get<int>())).insert(region);
        };
        visit(shapes[region].at("arcs"));
    }
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (users[i].empty()) continue;  // belongs to another layer of the file
        Border border{.points = std::move(lines[i]), .bounds = {}, .a = *users[i].begin(), .b = -1};
        if (users[i].size() > 1) border.b = *std::next(users[i].begin());
        border.bounds = SkRect::BoundsOrEmpty(border.points);
        level.borders.push_back(std::move(border));
    }
    return level;
}

}  // namespace

SkPoint project(double longitude, double latitude) {
    using std::numbers::pi;
    latitude = std::clamp(latitude, -84.0, 84.0) * pi / 180.0;
    return {static_cast<float>(longitude), static_cast<float>(-std::log(std::tan(pi / 4 + latitude / 2)) * 180.0 / pi)};
}

// ---------------------------------------------------------------- looking things up

int World::region_index(const std::string& id) const {
    const auto found = region_indexes_.find(id);
    return found == region_indexes_.end() ? -1 : found->second;
}

int World::country_index(const std::string& id) const {
    const auto found = country_indexes_.find(id);
    return found == country_indexes_.end() ? -1 : found->second;
}

const Country* World::country(const std::string& id) const {
    const int index = country_index(id);
    return index < 0 ? nullptr : &countries[static_cast<std::size_t>(index)];
}

int World::region_at(SkPoint p) const {
    for (std::size_t i = 0; i < regions.size(); ++i) {
        if (regions[i].bounds.contains(p.x(), p.y()) && levels.front().paths[i].contains(p.x(), p.y())) return static_cast<int>(i);
    }
    return -1;
}

constexpr int land_side = 360 * land_detail;

bool World::is_land(SkPoint p) const {
    const auto x = static_cast<int>(std::floor((p.x() + 180.0f) * land_detail)), y = static_cast<int>(std::floor((p.y() + 180.0f) * land_detail));
    if (x < 0 || y < 0 || x >= land_side || y >= land_side) return false;
    return land_[static_cast<std::size_t>(y) * land_side + static_cast<std::size_t>(x)];
}

// The exact shapes, one strip after another: the whole world at once would need much more memory.
void World::draw_land() {
    constexpr int strip = 480;
    land_.assign(static_cast<std::size_t>(land_side) * land_side, false);
    std::vector<unsigned char> pixels(static_cast<std::size_t>(land_side) * strip);
    SkBitmap bitmap;
    bitmap.installPixels(SkImageInfo::MakeA8(land_side, strip), pixels.data(), land_side);
    for (int top = 0; top < land_side; top += strip) {
        std::ranges::fill(pixels, 0);
        SkCanvas canvas(bitmap);
        canvas.translate(0, static_cast<float>(-top));
        canvas.scale(land_detail, land_detail);
        canvas.translate(180, 180);
        const SkRect seen = SkRect::MakeLTRB(-180, static_cast<float>(top) / land_detail - 180, 180, static_cast<float>(top + strip) / land_detail - 180);
        for (const SkPath& region : levels.front().paths) if (SkRect::Intersects(region.getBounds(), seen)) canvas.drawPath(region, SkPaint());
        for (std::size_t i = 0; i < pixels.size(); ++i) if (pixels[i] > 127) land_[static_cast<std::size_t>(top) * land_side + i] = true;
    }
}

// 3 to 11 in every region, always at the same places. The biggest is the main city.
void World::place_lights() {
    std::minstd_rand numbers(7);  // the same on every computer, other than the distributions of <random>
    const auto random = [&] { return static_cast<float>(numbers() % 10007) / 10007.0f; };
    for (std::size_t i = 0; i < regions.size(); ++i) {
        const Region& region = regions[i];
        lights.push_back({region.city_place, 1});
        const int wanted = 2 + static_cast<int>(random() * 9);
        for (int k = 0; k < wanted; ++k) {
            const SkPoint place{std::lerp(region.bounds.left(), region.bounds.right(), random()), std::lerp(region.bounds.top(), region.bounds.bottom(), random())};
            const float size = random();
            if (levels[2].paths[i].contains(place.x(), place.y())) lights.push_back({place, size * size * 0.8f});
        }
    }
}

static bool has(const std::vector<std::string>& list, const std::string& id) { return std::ranges::contains(list, id); }

bool World::at_war(const std::string& a, const std::string& b) const {
    const Country* one = country(a);
    return one && has(one->wars, b);
}

bool World::are_allies(const std::string& a, const std::string& b) const {
    const Country* one = country(a);
    return one && has(one->allies, b);
}

const Level& World::level_for(double pixels_per_degree) const {
    // The coarsest one whose mistakes are too small to see.
    const Level* best = &levels.front();
    for (const Level& level : levels) {
        if (level.tolerance * pixels_per_degree < 0.6) best = &level;
    }
    return *best;
}

// ---------------------------------------------------------------- downloading, saving, loading

std::string download_world(const ApiClient& api, const std::filesystem::path& folder) {
    const json map = api.call("map.getMapData");
    const json names = api.call("region.getRegionsObject");
    const json countries = api.call("country.getAllCountries");
    json battles = json::array();
    json question{{"isActive", true}, {"limit", 100}};
    for (int page = 0; page < 10; ++page) {
        const json answer = api.call("battle.getBattles", question);
        for (const json& battle : answer.at("items")) battles.push_back(battle);
        if (!answer.contains("nextCursor") || answer["nextCursor"].is_null()) break;
        question["cursor"] = answer["nextCursor"];
    }

    // Keep what the editor uses: a tenth of what the server sends about every region.
    json out{{"version", file_version}, {"updated", map.at("updatedAt")}, {"countries", json::array()}};
    for (const json& country : countries) {
        json& kept = out["countries"].emplace_back();
        for (const char* field : {"_id", "name", "code", "scheme", "mapAccent", "warsWith", "allies", "money"}) {
            if (country.contains(field)) kept[field] = country[field];
        }
        const json rankings = country.value("rankings", json::object());
        if (rankings.contains("weeklyCountryDamages")) kept["weekly_damage"] = rankings["weeklyCountryDamages"].value("value", 0.0);
    }
    out["map"] = {{"transform", map.at("map").at("transform")}, {"arcs", map.at("map").at("arcs")}};
    json& shapes = out["map"]["regions"] = json::array();
    for (const json& shape : map.at("map").at("objects").at("regions").at("geometries")) {
        const json& facts = shape.at("properties");
        const std::string id = facts.at("regionId");
        json& kept = shapes.emplace_back(json{{"type", shape.at("type")}, {"arcs", shape.at("arcs")}, {"id", id}});
        for (const char* field : {"regionCode", "countryId", "initialCountryId", "position", "neighbors", "population"}) {
            if (facts.contains(field) && !facts[field].is_null()) kept[field] = facts[field];
        }
        const json more = names.contains(id) ? names[id] : json::object();
        kept["name"] = more.value("name", "");
        kept["city"] = more.value("mainCity", "");
        kept["is_capital"] = more.value("isCapital", false);
        if (more.contains("position")) kept["city_position"] = more["position"];
        if (more.contains("strategicResource") && more["strategicResource"].is_string()) kept["resource"] = more["strategicResource"];
        // Not "upgradesV2": that one also has old buildings, which the game does not show.
        const json built = more.value("activeUpgradeLevels", json::object());
        for (const auto& [kind, level] : built.items()) {
            if (level.is_number_integer() && level > 0) kept["upgrades"].push_back({{"kind", kind}, {"level", level}});
        }
    }
    out["battles"] = json::array();
    for (const json& battle : battles) {
        const json& attacker = battle.at("attacker");
        const json& defender = battle.at("defender");
        json& kept = out["battles"].emplace_back(json{{"from", attacker.value("region", "")},
                                                      {"region", defender.value("region", "")},
                                                      {"attacker", attacker.value("country", "")},
                                                      {"defender", defender.value("country", "")}});
        const animation::BattleCard card = battle_numbers(battle);
        kept["bounties"] = {card.defender_bounty, card.attacker_bounty};
        kept["rounds"] = json::array();
        for (const animation::BattleRound& round : card.rounds) {
            kept["rounds"].push_back({round.defender_damage, round.attacker_damage, round.defender_points, round.attacker_points});
        }
    }

    // "2026-12-29T10:30:05.123Z" becomes "world 2026-12-29 10-30-05.json"
    std::string name = "world " + out["updated"].get<std::string>().substr(0, 19) + ".json";
    std::ranges::replace(name, 'T', ' ');
    std::ranges::replace(name, ':', '-');
    std::ranges::replace(name, '/', '-');
    std::filesystem::create_directories(folder);
    const std::filesystem::path unfinished = folder / (name + ".tmp");
    {
        std::ofstream stream(unfinished);
        stream << out.dump();
        stream.close();
        if (!stream) throw std::runtime_error("cannot write " + unfinished.string());
    }
    std::filesystem::rename(unfinished, folder / name);
    return name;
}

std::shared_ptr<const World> load_world(const std::filesystem::path& file) {
    std::ifstream stream(file);
    if (!stream) throw std::runtime_error("cannot open the world file " + file.string());
    const json in = json::parse(stream);
    const int version = in.at("version");
    if (version < 1 || version > file_version) throw std::runtime_error("this world file is from another version of the editor");

    auto world = std::make_shared<World>();
    world->name = file.filename().string();
    world->updated = in.at("updated");
    world->is_old = version < file_version;
    for (const json& country : in.at("countries")) {
        world->countries.push_back({.id = country.at("_id"),
                                    .name = country.at("name"),
                                    .code = country.value("code", ""),
                                    .color = color_of(country),
                                    .wars = country.value("warsWith", std::vector<std::string>{}),
                                    .allies = country.value("allies", std::vector<std::string>{}),
                                    .money = country.value("money", 0.0),
                                    .weekly_damage = country.value("weekly_damage", 0.0)});
    }
    std::ranges::sort(world->countries, {}, &Country::name);
    for (std::size_t i = 0; i < world->countries.size(); ++i) {
        world->country_indexes_[world->countries[i].id] = static_cast<int>(i);
    }

    const json& shapes = in.at("map").at("regions");
    const std::vector<Line> lines = decode_lines(in.at("map"));
    for (const float tolerance : {0.0f, 0.02f, 0.06f, 0.16f, 0.35f}) world->levels.push_back(make_level(lines, shapes, tolerance));

    world->draw_land();

    for (std::size_t i = 0; i < shapes.size(); ++i) world->region_indexes_[shapes[i].at("id")] = static_cast<int>(i);
    for (std::size_t i = 0; i < shapes.size(); ++i) {
        const json& shape = shapes[i];
        Region region;
        region.id = shape.at("id");
        region.name = shape.value("name", "");
        if (region.name.empty()) region.name = shape.value("regionCode", region.id);
        region.owner = shape.value("countryId", "");
        region.first_owner = shape.value("initialCountryId", region.owner);
        region.population = shape.value("population", 0);
        region.bounds = world->levels.front().paths[i].getBounds();
        region.label = shape.contains("position") ? project(shape["position"].at(0), shape["position"].at(1))
                                                  : region.bounds.center();
        region.city = shape.value("city", "");
        region.is_capital = shape.value("is_capital", false);
        world->knows_capitals |= region.is_capital;
        region.resource = shape.value("resource", "");
        for (const json& upgrade : shape.value("upgrades", json::array())) {
            region.upgrades.push_back({upgrade.at("kind"), upgrade.at("level")});
        }
        region.city_place = shape.contains("city_position")
                                ? project(shape["city_position"].at(0), shape["city_position"].at(1))
                                : region.label;
        for (const std::string& id : shape.value("neighbors", std::vector<std::string>{})) {
            if (const int index = world->region_index(id); index >= 0) region.neighbors.push_back(index);
        }
        world->regions.push_back(std::move(region));
    }
    world->place_lights();
    for (const Border& border : world->levels.front().borders) {
        if (border.b < 0) continue;
        for (const auto& [here, there] : {std::pair{border.a, border.b}, std::pair{border.b, border.a}}) {
            std::vector<int>& list = world->regions[static_cast<std::size_t>(here)].land_neighbors;
            if (!std::ranges::contains(list, there)) list.push_back(there);
        }
    }
    for (int a = 0; a < static_cast<int>(world->regions.size()); ++a) {
        const Region& region = world->regions[static_cast<std::size_t>(a)];
        for (const int b : region.neighbors) {
            const Region& other = world->regions[static_cast<std::size_t>(b)];
            // The ones that go around the back of the world would cross the whole map.
            if (a < b && !std::ranges::contains(region.land_neighbors, b) && std::abs(region.label.x() - other.label.x()) < 180.0f) {
                world->sea_routes.emplace_back(a, b);
            }
        }
    }
    for (const json& battle : in.value("battles", json::array())) {
        const int region = world->region_index(battle.at("region"));
        if (region < 0) continue;
        const Region& place = world->regions[static_cast<std::size_t>(region)];
        Battle& kept = world->battles.emplace_back(Battle{.from = world->region_index(battle.at("from")),
                                                          .region = region,
                                                          .attacker = battle.at("attacker"),
                                                          .defender = battle.at("defender"),
                                                          .card = {}});
        animation::BattleCard& card = kept.card;
        card.title = place.name;
        card.resource = place.resource;
        card.defender = kept.defender;
        card.attacker = kept.attacker;
        if (battle.contains("bounties")) {
            card.defender_bounty = battle["bounties"].at(0);
            card.attacker_bounty = battle["bounties"].at(1);
        }
        for (const json& round : battle.value("rounds", json::array())) {
            card.rounds.push_back({.defender_damage = round.at(0), .attacker_damage = round.at(1), .defender_points = round.at(2), .attacker_points = round.at(3)});
        }
    }
    return world;
}

}  // namespace warera
