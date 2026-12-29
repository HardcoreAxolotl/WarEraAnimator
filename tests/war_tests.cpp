// The battle card's numbers, the history of the map, and saving everything that is new.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

#include "animation/battle.hpp"
#include "animation/mix.hpp"
#include "animation/links.hpp"
#include "animation/project.hpp"
#include "animation/scene.hpp"
#include "animation/timing.hpp"
#include "animation/war_history.hpp"

using namespace animation;

static int failures = 0;
#define CHECK(what) ((what) ? void() : (void)(++failures, std::printf("%s:%d failed: %s\n", __FILE__, __LINE__, #what)))

static BattleCard three_rounds() {
    BattleCard card;
    card.rounds = {{5e6, 3e6, 301, 40}, {2e6, 9e6, 12, 302}, {4e6, 4.5e6, 250, 300}};
    card.start = 100;
    card.end = 400;
    return card;
}

static void battle_numbers() {
    const BattleCard card = three_rounds();
    const BattleState before = battle_at(card, 0), after = battle_at(card, 1000);
    CHECK(before.defender_damage == 0 && before.attacker_points == 0 && before.defender_won == 0);
    CHECK(after.round == 2 && after.attacker_points == 300 && after.defender_points == 250);
    CHECK(after.defender_won == 1 && after.attacker_won == 2);
    CHECK(std::abs(after.defender_total - 11e6) < 1 && std::abs(after.attacker_total - 16.5e6) < 1);
    BattleState last;
    for (double frame = 90; frame < 420; frame += 0.5) {  // nothing ever goes backwards, and nobody wins a round early
        const BattleState now = battle_at(card, frame);
        CHECK(now.defender_total >= last.defender_total && now.attacker_total >= last.attacker_total);
        CHECK(now.defender_won >= last.defender_won && now.attacker_won >= last.attacker_won);
        if (now.round == last.round) CHECK(now.defender_points >= last.defender_points && now.attacker_points >= last.attacker_points);
        if (now.defender_won + now.attacker_won == now.round) CHECK(now.left > 0 || frame < 100);
        last = now;
    }
    CHECK(battle_at(card, 195).defender_won == 1);  // the result stays for a moment before the next round
    CHECK(battle_at(card, 195).round == 0 && battle_at(card, 201).round == 1);

    BattleCard live = card;  // still being fought: the last round has no winner
    live.rounds = {{1, 2, 100, 40}};
    CHECK(battle_at(live, 1000).defender_won == 0 && battle_at(live, 1000).defender_points == 100);
    CHECK(battle_at(BattleCard{}, 50).round == 0);  // no rounds at all
}

static void flow_of_a_battle() {
    BattleCard card = three_rounds();
    set_result(card, false, 158000);
    set_result(card, true, 157400);
    CHECK(result_of(card, false) == 158000 && result_of(card, true) == 157400);
    CHECK(card.rounds[0].defender_damage > card.rounds[1].defender_damage);  // the rounds keep their share
    card.defender_flow = {{0, 0}, {0.25, 10.0 / 158}, {0.5, 45.0 / 158}, {0.75, 53.6 / 158}, {1, 1}};
    const auto now = [&](double time) { return battle_at(card, frame_of_fight(card, time)); };
    CHECK(std::abs(now(0.25).defender_total - 10000) < 1 && std::abs(now(0.5).defender_total - 45000) < 1 && std::abs(now(0.75).defender_total - 53600) < 1);
    CHECK(battle_at(card, 0).defender_total == 0 && std::abs(battle_at(card, 1000).defender_total - 158000) < 1e-6);
    CHECK(std::abs(battle_at(card, 1000).attacker_total - 157400) < 1e-6);  // the other side has no graph yet

    for (const FlowPreset& preset : flow_presets) {
        use_flow(card, preset);
        BattleState last;
        for (double frame = 90; frame < 420; frame += 0.5) {
            const BattleState state = battle_at(card, frame);
            CHECK(state.defender_total >= last.defender_total - 1e-6 && state.attacker_total >= last.attacker_total - 1e-6);
            CHECK(state.defender_total <= 158000 + 1e-6 && state.attacker_total <= 157400 + 1e-6);
            if (state.round == last.round) CHECK(state.defender_points >= last.defender_points && state.attacker_points >= last.attacker_points);
            if (state.left > 0) CHECK(state.defender_won + state.attacker_won == state.round);
            last = state;
        }
        CHECK(last.defender_won == 1 && last.attacker_won == 2 && last.attacker_points == 300 && last.defender_points == 250);
        CHECK(std::abs(last.defender_total - 158000) < 1e-6 && std::abs(last.attacker_total - 157400) < 1e-6);
        CHECK(std::abs(last.defender_damage) <= 158000);
    }
    use_flow(card, *std::ranges::find(flow_presets, std::string("Comeback"), &FlowPreset::name));
    CHECK(now(0.6).attacker_total > now(0.6).defender_total * 1.2);  // the winner is far behind
    set_result(card, false, 1e12);                                 // also when it wins by a lot
    use_flow(card, *std::ranges::find(flow_presets, std::string("Comeback"), &FlowPreset::name));
    CHECK(now(0.6).attacker_total > now(0.6).defender_total);

    // Starting a graph hardly changes what was there.
    const BattleCard before = three_rounds();
    BattleCard drawn = before;
    drawn.defender_flow = usual_flow(before, false);
    drawn.attacker_flow = usual_flow(before, true);
    for (double frame = 100; frame <= 400; frame += 10) CHECK(std::abs(battle_at(drawn, frame).attacker_total - battle_at(before, frame).attacker_total) < 16.5e6 * 0.06);
    CHECK(std::abs(frame_of_fight(before, 1) - 390) < 1e-9 && std::abs(frame_of_fight(before, 0) - 100) < 1e-9);
    for (const double time : {0.1, 0.3, 0.62, 0.99}) CHECK(std::abs(fight_time(before, frame_of_fight(before, time)) - time) < 1e-9);

    // One typed number pushes the others out of its way, and never the ends.
    std::vector<FlowPoint> flow{{0, 0}, {0.3, 0.2}, {0.6, 0.4}, {1, 1}};
    set_part(flow, 1, 0.7);
    CHECK((flow == std::vector<FlowPoint>{{0, 0}, {0.3, 0.7}, {0.6, 0.7}, {1, 1}}));
    set_part(flow, 2, 0.1);
    CHECK((flow == std::vector<FlowPoint>{{0, 0}, {0.3, 0.1}, {0.6, 0.1}, {1, 1}}));
    BattleCard empty;
    set_result(empty, true, 5);
    CHECK(result_of(empty, true) == 5 && result_of(BattleCard{}, false) == 0 && usual_flow(BattleCard{}, false).size() >= 2);
}

static void short_numbers() {
    CHECK(short_number(0) == "0" && short_number(999) == "999" && short_number(9970) == "9.97k");
    CHECK(short_number(60.4e6) == "60.4M" && short_number(44e6) == "44M" && short_number(115500) == "115.5k");
    CHECK(short_number(999999) == "1M" && short_number(1.02e9) == "1.02B" && short_number(6.9e6) == "6.9M");
    CHECK(short_number(3.2e12) == "3.2T" && short_number(4.56e15) == "4.56Qa" && short_number(1e18) == "1Qi" && short_number(7.5e33) == "7.5Dc");
    CHECK(short_number(999.9999e12) == "1Qa" && short_number(2.5e36) == "2.5e36");
    CHECK(exact_number(4125000) == "4.125M" && exact_number(4.125e12) == "4.125T" && exact_number(850) == "850" && exact_number(999999.99) == "1M" && exact_number(0) == "0");
}

static void numbers_can_be_typed() {
    CHECK(read_number("4.125M") == 4125000.0 && read_number(" 3 t ") == 3e12 && read_number("2qa") == 2e15 && read_number("1.5Dc") == 1.5e33);
    CHECK(read_number("4125k") == 4125000.0 && read_number("4,125,000") == 4125000.0 && read_number("4,5M") == 4500000.0 && read_number("5e9") == 5e9 && read_number("12") == 12.0);
    CHECK(!read_number("") && !read_number("many") && !read_number("5 apples") && !read_number("-3M") && !read_number("nan") && !read_number("1e999"));
    for (const double number : {1.0, 999.0, 1250.0, 4125000.0, 7.77e14, 3.5e29, 2.5e36}) CHECK(std::abs(*read_number(exact_number(number)) / number - 1) < 1e-9);
}

static void it_gets_dark() {
    const Night night{.on = true, .hour = 0, .speed = 1};
    CHECK(darkness_at(night, 0, 0) == 1 && darkness_at(night, 12, 0) == 0);
    CHECK(darkness_at(night, 0, 180) == 0 && darkness_at(night, 0, -180) == 0);
    const Night evening{.on = true, .hour = 18.5f, .speed = 1};
    CHECK(darkness_at(evening, 0, 30) > darkness_at(evening, 0, 0) && darkness_at(evening, 0, 0) > darkness_at(evening, 0, -30));
    CHECK(std::abs(darkness_at(night, 24, 10) - darkness_at(night, 0, 10)) < 1e-4);
}

static std::string owner_after(const WarHistory& history, const std::string& region, const std::string& today, double time) {
    std::string owner = history.start.contains(region) ? history.start.at(region) : today;
    for (const OwnerMove& move : history.moves) if (move.region == region && move.time <= time) owner = move.owner;
    return owner;
}

static void history_of_the_map() {
    const std::map<std::string, std::string> now{{"x", "C"}, {"y", "A"}, {"z", "D"}};
    const std::vector<OwnerChange> news{  // as the server sends it, newest first
        {50, "x", "B", "C"}, {40, "y", "A", "B"},  // B won y, but A still has it today
        {30, "z", "A", "B"},                       // B won z, and it went to D without any news
        {20, "x", "A", "B"}, {5, "x", "Z", "A"}, {60, "gone", "A", "B"}, {99, "x", "C", "Q"}};
    const WarHistory history = rebuild_history(news, now, 10, 90);
    CHECK(owner_after(history, "x", "C", 10) == "A");
    CHECK(owner_after(history, "x", "C", 25) == "B");
    CHECK(owner_after(history, "x", "C", 90) == "C");
    CHECK(owner_after(history, "y", "A", 45) == "B" && owner_after(history, "y", "A", 66) == "A");
    CHECK(owner_after(history, "z", "D", 20) == "A" && owner_after(history, "z", "D", 31) == "B" && owner_after(history, "z", "D", 90) == "D");
    CHECK(history.moves.size() == 6 && history.unclear == 2);
    for (std::size_t i = 1; i < history.moves.size(); ++i) CHECK(history.moves[i - 1].time <= history.moves[i].time);
}

static void the_same_news_twice() {
    const WarHistory history = rebuild_history({{1000, "x", "A", "B"}, {1060, "x", "A", "B"}}, {{"x", "B"}}, 0, 5000);
    CHECK(history.moves.size() == 1 && history.unclear == 0);
}

static void mixing() {
    const auto ones = [](std::size_t moments, float value) { return std::make_shared<const Samples>(moments * 2, value); };
    Sound music{.file = "m", .kind = SoundKind::music, .start = 30, .end = 90};  // 1 to 3 seconds
    const std::vector<Clip> alone{{&music, ones(10 * sound_rate, 0.5f)}};
    const Samples all = mix(alone, 30, 0, 4 * sound_rate);
    const auto at = [&](const Samples& samples, double seconds) { return samples[static_cast<std::size_t>(seconds * sound_rate) * 2]; };
    CHECK(at(all, 0.9) == 0 && at(all, 1.1) == 0.5f && at(all, 2.9) == 0.5f && at(all, 3.1) == 0);

    music.fade_in = 1;
    CHECK(std::abs(at(mix(alone, 30, 0, 4 * sound_rate), 1.5) - 0.25f) < 0.001f);
    music.fade_in = 0;
    const std::vector<Clip> brief{{&music, ones(sound_rate, 0.5f)}};  // the file ends before the sound does
    CHECK(at(mix(brief, 30, 0, 4 * sound_rate), 1.9) == 0.5f && at(mix(brief, 30, 0, 4 * sound_rate), 2.1) == 0);

    // Music gives way to a voice, and comes back.
    Sound voice{.file = "v", .kind = SoundKind::voice, .start = 60, .end = 66};
    music.end = 200;
    const std::vector<Clip> both{{&music, ones(10 * sound_rate, 0.5f)}, {&voice, ones(sound_rate, 0.1f)}};
    const Samples spoken = mix(both, 30, 0, 5 * sound_rate);
    CHECK(at(spoken, 1.5) == 0.5f && std::abs(at(spoken, 2.1) - 0.3f) < 0.01f && at(spoken, 4) == 0.5f);
    // Cut into pieces it is still the same.
    bool same = true;
    for (std::int64_t first = 0; first < 5 * sound_rate; first += 7351) {
        const Samples part = mix(both, 30, first, std::min<std::int64_t>(7351, 5 * sound_rate - first));
        for (std::size_t i = 0; i < part.size(); ++i) same &= std::abs(part[i] - spoken[static_cast<std::size_t>(first) * 2 + i]) < 1e-5f;
    }
    CHECK(same);
    const std::vector<Clip> loud(8, {&music, ones(10 * sound_rate, 0.5f)});
    CHECK(std::ranges::all_of(mix(loud, 30, 0, 4 * sound_rate), [](float value) { return std::abs(value) <= 1; }));
}

static void dates() {
    CHECK(seconds_of("1970-01-02T00:00:01.500Z") == 86401.5);
    CHECK(seconds_of("nonsense") == 0 && seconds_of("2026-13-40T00:00:00Z") == 0);
    CHECK(date_text(seconds_of("2026-12-29T09:42:08.951Z"), true) == "29 December 2026, 09:00");
    CHECK(date_text(seconds_of("2024-02-29T23:59:59.000Z"), false) == "29 February 2024");
}

static void saved_and_opened() {
    Scene scene;
    Object& object = scene.add(Shape::battle, "Battle");
    object.battle = three_rounds();
    object.battle.title = "Gaza Strip";
    object.battle.defender = "d";
    object.battle.attacker = "a";
    object.battle.resource = "diamonds";
    object.battle.fighters = {{"Somebody", 5e5, true}, {"Else", 7, false}};
    object.battle.defender_bounty = 0.5f;
    object.battle.small = object.battle.show_graph = object.battle.show_fighters = true;
    object.battle.show_clock = false;
    use_flow(object.battle, flow_presets[3]);
    Object& unit = scene.add(Shape::player, "Unit");
    unit.player.is_unit = true;
    unit.player.members = 19;
    scene.shake = 0.5f;
    scene.map.night = {.on = true, .hour = 3, .speed = 2, .lights = false};
    scene.map.calendar = {.shown = true, .with_hour = true, .from = 1.5e9, .to = 1.6e9, .start = 10, .end = 90};
    scene.sounds.push_back({.file = "/a/b.wav", .kind = SoundKind::voice, .start = 5, .end = 50, .volume = 0.7f, .skip = 1.5f, .fade_in = 0.2f, .fade_out = 0.3f});
    Group& group = scene.add_group("Tank");
    group.numbers = true;
    group.hit = 1234;
    const auto file = std::filesystem::temp_directory_path() / "war_tests_project.json";
    give_ids(scene);  // or loading would do it
    save_project(scene, file);
    CHECK(load_project(file) == scene);
    std::filesystem::remove(file);

    const auto frames = moments(scene, 0);
    for (const std::int32_t frame : {5, 50, 100}) CHECK(std::ranges::find(frames, frame) != frames.end());
}

int main() {
    battle_numbers();
    history_of_the_map();
    dates();
    the_same_news_twice();
    mixing();
    flow_of_a_battle();
    short_numbers();
    numbers_can_be_typed();
    it_gets_dark();
    saved_and_opened();
    std::printf("%d failures\n", failures);
    return failures != 0;
}
