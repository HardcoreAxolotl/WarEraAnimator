// Selecting, copying, hiding, and what the preview leaves out.
#include <cstdio>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <thread>

#include "animation/clipboard.hpp"
#include "animation/project.hpp"
#include "animation/view_options.hpp"
#include "editor/autosave.hpp"
#include "editor/hotkeys.hpp"
#include "editor/map_choice.hpp"
#include "editor/report.hpp"
#include "editor/settings.hpp"

using namespace animation;

static int failures = 0;
#define CHECK(condition)                                                          \
    do {                                                                          \
        if (!(condition)) {                                                       \
            std::printf("%s:%d failed: %s\n", __FILE__, __LINE__, #condition);    \
            ++failures;                                                           \
        }                                                                         \
    } while (false)

static void ctrl_click_adds_and_takes_away() {
    MapChoice choice;
    choice.click("paris", "fr", false);
    CHECK(choice.country == "fr" && choice.region.empty());
    choice.toggle({"de", "berlin"});
    CHECK(choice.all().size() == 2 && choice.region == "berlin");
    choice.toggle({"it", ""});
    choice.toggle({"it", ""});  // twice is nothing, and the one before is the main one again
    CHECK(choice.all().size() == 2 && choice.region == "berlin");
    choice.toggle({"fr", ""});
    CHECK(choice.others.empty() && choice.country == "de");
    choice.toggle({"de", "berlin"});
    CHECK(choice == MapChoice{});
}

static void a_plain_click_selects_only_one() {
    MapChoice choice;
    choice.click("paris", "fr", false);
    choice.toggle({"de", "berlin"});
    choice.click("munich", "de", false);  // several were selected, so this is a first click
    CHECK(choice.others.empty() && choice.country == "de" && choice.region.empty());
    choice.click("munich", "de", false);
    CHECK(choice.region == "munich");
    choice.click("", "", false);
    CHECK(!choice.country);
}

static void copies_keep_what_they_have_to_do_with_each_other() {
    Scene scene;
    const int path = scene.add(Shape::path, "Path").id, tank = scene.add(Shape::unit, "Tank").id, text = scene.add(Shape::text, "Text").id;
    scene.find(tank)->follows = path;
    scene.find(text)->parent = tank;
    const int a = scene.add_group("Tank").id, b = scene.add_group("Tank").id;
    scene.find_group(a)->target = b;
    const Clipboard both = copy_things(scene, {path, tank, a, b});
    const std::vector<int> pasted = paste_things(scene, both, " copy");
    CHECK(pasted.size() == 4);
    CHECK(scene.find(pasted[1])->follows == pasted[0] && scene.find(pasted[1])->name == "Tank copy");
    CHECK(scene.find_group(pasted[2])->target == pasted[3]);
    // Alone, it still follows the old path. But not one that is gone.
    const Clipboard alone = copy_things(scene, {tank});
    CHECK(scene.find(paste_things(scene, alone)[0])->follows == path);
    scene.remove(path);
    CHECK(scene.find(paste_things(scene, alone)[0])->follows == 0);
}

static void only_the_leaders_are_moved() {
    Scene scene;
    const int path = scene.add(Shape::path, "Path").id, tank = scene.add(Shape::unit, "Tank").id, text = scene.add(Shape::text, "Text").id;
    scene.find(tank)->follows = path;
    scene.find(text)->parent = tank;
    CHECK(leaders_of(scene, {path, tank, text}) == std::vector{path});
    CHECK(leaders_of(scene, {path, text}) == std::vector{path});  // also over somebody who is not selected
    CHECK(leaders_of(scene, {text}) == std::vector{text});
    scene.find(path)->parent = text;  // a circle must not hang the editor
    leaders_of(scene, {path});
}

static void hidden_and_locked_are_saved() {
    Scene scene;
    Object& object = scene.add(Shape::text, "Text");
    object.hidden = true;
    CHECK(!object.exists_at(10));
    scene.add_group("Tank").locked = true;
    const auto file = std::filesystem::temp_directory_path() / "war_era_animator_control.json";
    save_project(scene, file);
    CHECK(load_project(file) == scene);
    std::filesystem::remove(file);
}

static void the_preview_only_leaves_things_out() {
    Scene scene;
    scene.map.clouds = false;
    scene.add_group("Tank").trails = true;
    CHECK(leave_out(scene, {}) == scene);
    ViewOptions options;
    options.trails = options.shaking = false;
    const Scene quick = leave_out(scene, options);
    CHECK(!quick.map.clouds && !quick.groups.front().trails && quick.shake == 0 && quick.map.details);
}

static void a_free_view_is_not_a_change() {
    Scene scene, same = scene;
    scene.look_through.free = Camera{.x = 10, .y = 5, .zoom = 77};
    CHECK(scene.camera_at(0).zoom == 77 && scene == same);
}

static void keys_and_their_names() {
    CHECK(key_text(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_S) == "Ctrl+Shift+S");
    CHECK(key_from("Ctrl+Shift+S") == (ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_S));
    for (int key = ImGuiKey_NamedKey_BEGIN; key < ImGuiKey_GamepadStart; ++key) {
        CHECK(key_from(key_text(key)) == key);
        CHECK(key_from(key_text(ImGuiMod_Alt | key)) == (ImGuiMod_Alt | key));
    }
    CHECK(key_from("") == 0 && key_text(0).empty());
    CHECK(!key_from("Ctrl+Banana") && !key_from("Ctrl+"));
}

static void broken_settings_are_no_problem() {
    CHECK(settings_from("") == Settings{});
    CHECK(settings_from("{ this is not json") == Settings{});
    CHECK(settings_from("[1, 2]") == Settings{});
    const Settings odd = settings_from(R"({"quality": 900, "quality_playing": "low", "frames_per_second": -1e300, "view": {"clouds": 3, "trails": false}, "recent": [1, "a.json"], "hotkeys": {"focus": 7, "hide": "J"}, "map_sizes": {"Tank": 1.5, "Jet": "big", "Text": 1e9, "Truck": -2}, "screen_sizes": 4})");
    CHECK(odd.map_sizes == (std::map<std::string, float>{{"Tank", 1.5f}, {"Text", biggest_size}}) && odd.screen_sizes.empty());
    CHECK(odd.quality == 3 && odd.quality_playing == 1 && odd.frames_per_second == 0);
    CHECK(odd.view.clouds && !odd.view.trails);
    CHECK(odd.recent == std::vector<std::string>{"a.json"});
    CHECK(odd.hotkeys.size() == 1 && odd.hotkeys.at("hide") == "J");
    CHECK(settings_from(to_text(odd)) == odd);
}

static void recent_projects() {
    Settings settings;
    for (int i = 0; i < 12; ++i) settings.opened(std::to_string(i));
    settings.opened("6");
    CHECK(settings.recent.size() == 8 && settings.recent[0] == "6" && settings.recent[1] == "11");
    CHECK(std::ranges::count(settings.recent, "6") == 1);
}

static void a_killed_editor_gets_its_project_back() {
    const auto folder = std::filesystem::temp_directory_path() / "war_era_animator_autosave";
    std::filesystem::remove_all(folder);
    Scene saved, changed;
    changed.add(Shape::text, "Not saved");
    const auto files = [&] { return std::distance(std::filesystem::directory_iterator(folder), {}); };
    {
        Autosave autosave;
        autosave.start(folder);
        CHECK(autosave.lost.empty());
        autosave.update(changed, saved, "/films/war.json", 0);
        autosave.update(changed, saved, "/films/war.json", 19);
        CHECK(files() == 0);
        autosave.update(changed, saved, "/films/war.json", 21);
        for (int i = 0; i < 500 && files() < 2; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }  // killed: nobody calls end()
    Autosave next;
    next.start(folder);
    CHECK(next.lost.size() == 1);
    if (next.lost.size() != 1) return;
    CHECK(next.lost[0].project == "/films/war.json");
    CHECK(load_project(next.lost[0].file) == changed);
    next.take(0);
    CHECK(files() == 2);
    next.update(saved, saved, "", 0);  // saved, so there is nothing to rescue
    CHECK(files() == 0);
    // The file of an editor that is still running is not touched. Process 1 always runs.
    std::ofstream(folder / "1.json") << "{}";
    std::ofstream(folder / "notes.json") << "{}";
    Autosave other;
    other.start(folder);
    CHECK(other.lost.empty());
    other.end();
    CHECK(files() == 2);
    std::filesystem::remove_all(folder);
}

static void a_report_has_everything_in_one_folder() {
    const auto folder = std::filesystem::temp_directory_path() / "war_era_animator_issues";
    std::filesystem::remove_all(folder);
    Scene scene;
    scene.add(Shape::text, "Title");
    const Report report{.text = "The window can be docked", .facts = {{"Frame", "12"}}, .project = &scene, .picture = "png"};
    const auto first = write_report(report, folder, "today"), second = write_report(report, folder, "today");
    CHECK(first != second);  // the second one does not overwrite the first
    CHECK(load_project(first / "project.json") == scene && std::filesystem::file_size(first / "window.png") == 3);
    CHECK(to_text(report).contains("The window can be docked") && to_text(report).contains("- Frame: 12"));
    const std::string page = new_issue_page({.text = "A & B\nmore", .facts = {{"Selected", "secret name"}}, .project = nullptr, .picture = ""});
    CHECK(page.contains("/issues/new?title=A%20%26%20B&body=A%20%26%20B%0Amore") && !page.contains("secret"));
    const auto small = write_report({.text = "Only words", .facts = {}, .project = nullptr, .picture = ""}, folder, "today");
    CHECK(std::distance(std::filesystem::directory_iterator(small), {}) == 1);
    std::filesystem::remove_all(folder);
}

int main() {
    a_report_has_everything_in_one_folder();
    keys_and_their_names();
    broken_settings_are_no_problem();
    recent_projects();
    a_killed_editor_gets_its_project_back();
    ctrl_click_adds_and_takes_away();
    a_plain_click_selects_only_one();
    copies_keep_what_they_have_to_do_with_each_other();
    only_the_leaders_are_moved();
    hidden_and_locked_are_saved();
    the_preview_only_leaves_things_out();
    a_free_view_is_not_a_change();
    std::printf("%d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
