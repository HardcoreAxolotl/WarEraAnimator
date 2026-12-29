// Whole attacks: who takes which land and when, and that an attack is one thing in the scene.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <map>

#include "animation/attack_plan.hpp"
#include "animation/links.hpp"
#include "animation/project.hpp"

using namespace animation;

static int failures = 0;
static const char* now_testing = "";
#define CHECK(condition) ((condition) ? void() : (++failures, void(std::printf("%s, line %d: %s\n", now_testing, __LINE__, #condition))))

// A map from letters: every letter is a region of that country, and regions next to each other share a border.
// A dot is the sea. A capital letter is the capital.
static std::vector<Land> world(const std::vector<std::string>& rows) {
    std::vector<Land> land;
    std::map<std::pair<int, int>, int> at;
    for (int y = 0; y < static_cast<int>(rows.size()); ++y) {
        for (int x = 0; x < static_cast<int>(rows[static_cast<std::size_t>(y)].size()); ++x) {
            const char letter = rows[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)];
            if (letter == '.') continue;
            const bool capital = letter < 'a';
            at[{x, y}] = static_cast<int>(land.size());
            land.push_back({.id = std::to_string(x) + "," + std::to_string(y), .owner = std::string(1, capital ? static_cast<char>(letter + 32) : letter),
                            .x = static_cast<float>(x), .y = static_cast<float>(y), .size = 1.0f + static_cast<float>((x * 7 + y * 3) % 5), .capital = capital});
        }
    }
    for (const auto& [place, index] : at) {
        for (const auto& [dx, dy] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            const auto other = at.find({place.first + dx, place.second + dy});
            if (other != at.end()) land[static_cast<std::size_t>(index)].sides.push_back({other->second, 1});
        }
    }
    return land;
}

static void sea(std::vector<Land>& land, const std::string& a, const std::string& b) {
    const auto index = [&](const std::string& id) { return static_cast<int>(std::ranges::find(land, id, &Land::id) - land.begin()); };
    land[static_cast<std::size_t>(index(a))].sides.push_back({index(b), 0});
    land[static_cast<std::size_t>(index(b))].sides.push_back({index(a), 0});
}

static std::map<std::string, int> taken_by(const std::vector<PlannedCapture>& plan) {
    std::map<std::string, int> count;
    for (const PlannedCapture& one : plan) if (!one.back) ++count[one.owner];
    return count;
}

// What has to be true for every plan.
static void check_plan(const std::vector<Land>& land, const AttackSettings& settings, const std::vector<PlannedCapture>& plan) {
    std::map<int, const PlannedCapture*> taken;
    std::int32_t last = 0;
    for (const PlannedCapture& one : plan) {
        const Land& region = land[static_cast<std::size_t>(one.region)];
        CHECK(one.frame >= last);
        last = one.frame;
        CHECK(one.length >= 1 && one.frame >= 0 && one.frame + one.length <= settings.length);
        if (one.back) {
            CHECK(taken.contains(one.region) && one.frame >= taken[one.region]->frame + taken[one.region]->length);
            CHECK(one.owner == region.owner);
            continue;
        }
        CHECK(!taken.contains(one.region));
        CHECK(std::ranges::contains(settings.attackers, one.owner) && std::ranges::contains(settings.defenders, region.owner));
        // It comes from land that is theirs by then.
        const bool from_home = land[static_cast<std::size_t>(one.from)].owner == one.owner;
        CHECK(from_home || (taken.contains(one.from) && taken[one.from]->owner == one.owner && taken[one.from]->frame + taken[one.from]->length <= one.frame));
        taken[one.region] = &one;
    }
}

static void two_countries() {
    const auto land = world({"aabbb", "aabBb", "aabbb"});
    const AttackSettings settings{.attackers = {"a"}, .defenders = {"b"}, .length = 300};
    const auto plan = plan_attack(land, settings);
    check_plan(land, settings, plan);
    CHECK(plan.size() == 9);
    CHECK(!plan.empty() && land[static_cast<std::size_t>(plan.back().region)].capital);  // it falls last
    CHECK(!plan.empty() && land[static_cast<std::size_t>(plan.front().region)].x == 2);  // it begins at the border
    CHECK(!plan.empty() && plan.back().frame + plan.back().length == 300 && plan.front().frame > 0);  // first they drive there
}

static void everyone_gets_the_nearest() {
    const auto land = world({"accccccb", "accccccb", "accccccb"});
    const AttackSettings settings{.attackers = {"a", "b"}, .defenders = {"c"}};
    const auto plan = plan_attack(land, settings);
    check_plan(land, settings, plan);
    CHECK(plan.size() == 18);
    for (const PlannedCapture& one : plan) CHECK(one.owner == (land[static_cast<std::size_t>(one.region)].x < 3.5f ? "a" : "b"));
}

static void five_against_one() {
    const auto land = world({".aab.", "exxxb", "exXxb", "dxxxc", ".ddc."});
    const AttackSettings settings{.attackers = {"a", "b", "c", "d", "e"}, .defenders = {"x"}};
    const auto plan = plan_attack(land, settings);
    check_plan(land, settings, plan);
    const auto count = taken_by(plan);
    CHECK(plan.size() == 9 && count.size() == 5);
    CHECK(std::ranges::count_if(plan, &PlannedCapture::first) == 5);
}

static void too_little_land() {
    // a has two borders with x, b has one and c has none at all.
    const auto land = world({"aa...", "axxb.", ".....", "c...."});
    const AttackSettings settings{.attackers = {"c", "b", "a"}, .defenders = {"x"}};
    auto plan = plan_attack(land, settings);
    check_plan(land, settings, plan);
    CHECK((taken_by(plan) == std::map<std::string, int>{{"a", 1}, {"b", 1}}));
    AttackSettings half = settings;
    half.part = 0.5f;
    plan = plan_attack(land, half);
    CHECK((taken_by(plan) == std::map<std::string, int>{{"a", 1}}));
}

static void only_a_part() {
    const auto land = world({"abbbbB"});
    AttackSettings settings{.attackers = {"a"}, .defenders = {"b"}, .part = 0.6f};
    const auto plan = plan_attack(land, settings);
    check_plan(land, settings, plan);
    CHECK(plan.size() == 3);
    for (const PlannedCapture& one : plan) CHECK(!land[static_cast<std::size_t>(one.region)].capital);
    settings.part = 0;  // at least one
    CHECK(plan_attack(land, settings).size() == 1);
}

static void behind_the_capital() {
    const auto land = world({"aBbb"});
    const AttackSettings settings{.attackers = {"a"}, .defenders = {"b"}};
    const auto plan = plan_attack(land, settings);
    check_plan(land, settings, plan);
    CHECK(plan.size() == 3 && land[static_cast<std::size_t>(plan.back().region)].capital);
}

static void islands() {
    auto land = world({"abb..b", "......", "b....."});  // nothing leads to the last one
    sea(land, "2,0", "5,0");
    const AttackSettings settings{.attackers = {"a"}, .defenders = {"b"}};
    const auto plan = plan_attack(land, settings);
    check_plan(land, settings, plan);
    CHECK(plan.size() == 4);
    for (const PlannedCapture& one : plan) {
        const Land& region = land[static_cast<std::size_t>(one.region)];
        CHECK(one.by_sea == (region.id == "5,0" || region.id == "0,2"));
        if (region.id == "5,0") CHECK(land[static_cast<std::size_t>(one.from)].id == "2,0");
    }
}

static void a_country_without_a_border() {
    const auto land = world({"a.bb", "....", "ccc."});
    const AttackSettings settings{.attackers = {"a"}, .defenders = {"b"}};
    const auto plan = plan_attack(land, settings);
    check_plan(land, settings, plan);
    CHECK(plan.size() == 2 && plan[0].by_sea && land[static_cast<std::size_t>(plan[0].region)].id == "2,0");
    CHECK(plan.size() == 2 && !plan[1].by_sea);
}

static void chosen_regions_and_bases() {
    const auto land = world({"abb", "abb", "abb"});
    const AttackSettings settings{.attackers = {"a"}, .defenders = {"b"}, .regions = {"1,1"}, .bases = {"0,2"}};
    const auto plan = plan_attack(land, settings);
    check_plan(land, settings, plan);
    CHECK(plan.size() == 1 && land[static_cast<std::size_t>(plan[0].region)].id == "1,1" && land[static_cast<std::size_t>(plan[0].from)].id == "0,2");
    AttackSettings normal = settings;
    normal.bases = {};
    CHECK(plan_attack(land, normal).at(0).from == plan_attack(land, normal).at(0).region - 1);  // over the border they share
}

static void orders() {
    const auto land = world({"abbbbb", "abbbbb", "abbbbb", "abbbbb"});
    AttackSettings settings{.attackers = {"a"}, .defenders = {"b"}, .order = AttackOrder::random, .seed = 4};
    const auto plan = plan_attack(land, settings);
    check_plan(land, settings, plan);
    CHECK(plan == plan_attack(land, settings));  // the same seed twice
    settings.seed = 5;
    CHECK(plan != plan_attack(land, settings));
    settings.order = AttackOrder::biggest;
    const auto big = plan_attack(land, settings);
    check_plan(land, settings, big);
    // Of those it could take next, always the biggest.
    for (const PlannedCapture& one : big) {
        for (const PlannedCapture& other : big) {
            const bool was_free = land[static_cast<std::size_t>(other.from)].owner == "a" ||
                                  std::ranges::any_of(big, [&](const PlannedCapture& before) { return before.region == other.from && before.frame + before.length <= one.frame; });
            if (was_free && other.frame > one.frame && !one.first) CHECK(land[static_cast<std::size_t>(one.region)].size >= land[static_cast<std::size_t>(other.region)].size);
        }
    }
}

static void pushed_and_taken_back() {
    const auto land = world({"abbb", "abbb"});
    AttackSettings settings{.attackers = {"a"}, .defenders = {"b"}, .ending = AttackEnding::taken_back};
    auto plan = plan_attack(land, settings);
    check_plan(land, settings, plan);
    CHECK(plan.size() == 12 && std::ranges::count_if(plan, &PlannedCapture::back) == 6);
    CHECK(plan.size() == 12 && plan.back().region == plan.front().region);  // the last one is the first to be free again
    settings.ending = AttackEnding::pushed_back;
    plan = plan_attack(land, settings);
    check_plan(land, settings, plan);
    CHECK(plan.size() == 2);  // they do not get past the border
}

static void nothing_to_do() {
    const auto land = world({"ab"});
    CHECK(plan_attack(land, {}).empty());
    CHECK(plan_attack(land, {.attackers = {"a"}, .defenders = {}}).empty());
    CHECK(plan_attack(land, {.attackers = {"z"}, .defenders = {"b"}}).empty());  // it has no land to come from
    CHECK(plan_attack(land, {.attackers = {"a"}, .defenders = {"a"}}).empty());
    CHECK(plan_attack({}, {.attackers = {"a"}, .defenders = {"b"}}).empty());
    const AttackSettings quick{.attackers = {"a"}, .defenders = {"b"}, .length = 1};
    CHECK(plan_attack(land, quick).size() == 1);
}

static void a_push_changes_no_owner() {
    MapLayer map;
    map.captures.push_back({.frame = 10, .length = 20, .region = "r", .owner = "x", .pushed_back = true});
    CHECK(map.owner_at("r", "y", 100) == "y");
    map.captures.front().pushed_back = false;
    CHECK(map.owner_at("r", "y", 100) == "x");
}

static Scene war() {
    Scene scene;
    scene.length = 500;
    scene.map.captures.push_back({.frame = 150, .length = 40, .region = "r", .owner = "x", .pushed_back = true});
    scene.map.captures.push_back({.frame = 20, .length = 5, .region = "q", .owner = "x"});
    scene.map.attacks.push_back({.start = 120, .region = "r", .attacker = "x"});
    scene.map.relations.push_back({.frame = 100, .a = "x", .b = "y"});
    const int tanks = scene.add_group("Tank").id;
    scene.find_group(tanks)->depart = 110;
    scene.find_group(tanks)->arrive = 150;
    give_ids(scene);
    Campaign campaign{.id = scene.next_id++, .name = "War", .start = 100, .settings = {.attackers = {"x"}, .defenders = {"y"}, .part = 0.5f, .order = AttackOrder::random, .ending = AttackEnding::pushed_back, .seed = 7, .jets = false}};
    campaign.things = {scene.map.captures.front().id, scene.map.attacks.front().id, scene.map.relations.front().id, tanks};
    scene.campaigns.push_back(campaign);
    for (const int id : campaign.things) CHECK(link(scene, {id}, {{campaign.id}}));
    return scene;
}

static void it_is_one_thing() {
    Scene scene = war();
    const int id = scene.campaigns.front().id;
    CHECK(span_of(scene, {id})->start == 100 && span_of(scene, {id})->end == 500);  // the attack on "r" has no end
    const Scene before = scene;
    scene.campaigns.front().start = 130;
    settle_links(scene, before);
    CHECK(scene.map.captures.front().frame == 180 && scene.map.attacks.front().start == 150 && scene.map.relations.front().frame == 130);
    CHECK(scene.groups.front().depart == 140 && scene.groups.front().arrive == 180);
    CHECK(scene.map.captures.back().frame == 20);  // not a part of it

    Scene loose = scene;
    loose.remove_campaign(id, false);
    CHECK(loose.campaigns.empty() && loose.map.captures.size() == 2);
    scene.remove_campaign(id);
    CHECK(scene.campaigns.empty() && scene.groups.empty() && scene.map.captures.size() == 1 && scene.map.attacks.empty() && scene.map.relations.empty());
}

static void a_big_one_moves_quickly() {
    Scene scene;
    scene.length = 500;
    Campaign campaign{.start = 100, .settings = {}, .things = {}};
    for (int i = 0; i < 800; ++i) {
        scene.map.captures.push_back({.frame = 100 + i, .region = std::to_string(i), .owner = "x"});
        scene.map.attacks.push_back({.start = 100 + i, .end = 120 + i, .region = std::to_string(i), .attacker = "x"});
    }
    give_ids(scene);
    for (int id = 1; id < scene.next_id; ++id) campaign.things.push_back(id);
    campaign.id = scene.next_id++;
    for (const int id : campaign.things) scene.links.push_back({.id = id, .to = campaign.id, .offset = *frame_of(scene, {{id}}) - 100});
    scene.campaigns.push_back(campaign);
    const Scene before = scene;
    scene.campaigns.front().start = 107;
    const auto began = std::chrono::steady_clock::now();
    settle_links(scene, before);
    CHECK(std::chrono::steady_clock::now() - began < std::chrono::seconds(2));
    CHECK(scene.map.captures.back().frame == 906 && scene.map.attacks.back().start == 906 && scene.map.attacks.back().end == 926);
}

static void an_empty_one_goes_away() {
    Scene scene = war();
    const Scene before = scene;
    scene.map.captures.clear();
    settle_links(scene, before);
    CHECK(scene.campaigns.size() == 1 && scene.campaigns.front().things.size() == 3);
    scene.map.attacks.clear();
    scene.map.relations.clear();
    scene.groups.clear();
    settle_links(scene, before);
    CHECK(scene.campaigns.empty());
}

static void it_is_saved() {
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "war-era-attack-test.json";
    Scene scene = war();
    save_project(scene, file);
    CHECK(load_project(file) == scene);
    std::filesystem::remove(file);
}

#define RUN(test) (now_testing = #test, test())

int main() {
    RUN(two_countries);
    RUN(everyone_gets_the_nearest);
    RUN(five_against_one);
    RUN(too_little_land);
    RUN(only_a_part);
    RUN(behind_the_capital);
    RUN(islands);
    RUN(a_country_without_a_border);
    RUN(chosen_regions_and_bases);
    RUN(orders);
    RUN(pushed_and_taken_back);
    RUN(nothing_to_do);
    RUN(a_push_changes_no_owner);
    RUN(it_is_one_thing);
    RUN(a_big_one_moves_quickly);
    RUN(an_empty_one_goes_away);
    RUN(it_is_saved);
    std::printf("%d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
