#pragma once

#include <imgui.h>

#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "animation/attack_plan.hpp"
#include "animation/links.hpp"
#include "animation/clipboard.hpp"
#include "animation/history.hpp"
#include "animation/rules.hpp"
#include "animation/scene.hpp"
#include "animation/timing.hpp"
#include "demo_scene.hpp"
#include "editor/autosave.hpp"
#include "editor/map_choice.hpp"
#include "editor/settings.hpp"
#include "export.hpp"
#include "render.hpp"
#include "task.hpp"
#include "units.hpp"
#include "sound.hpp"
#include "warera/api.hpp"
#include "warera/battles.hpp"
#include "warera/history.hpp"
#include "warera/keys.hpp"
#include "warera/units.hpp"
#include "warera/world.hpp"

enum class FileAction { open, save, export_video, image, sound };

// Where the system's file window leaves its answer. See menu.cpp.
struct FileAnswer {
    std::mutex mutex;
    std::filesystem::path path;
    FileAction action{};
    std::string error;
};

struct WorldWindow {
    Task<std::string> download;
    std::vector<std::string> saved;  // names of the world files on this computer
    bool listed = false;
    bool automatic = false;  // this map was not chosen by the user
    bool wants_map = true;  // show the newest world, and download one if there is none
    std::string tried;  // the last world that was loaded, or failed to

    std::string new_owner;  // a country id. Empty: no country
    bool as_capture = false;
    int capture_length = 36;
    bool paint = false;
};

// Real battles for battle cards. See battle_inspector.cpp.
struct BattlesWindow {
    std::string country;  // only its battles, or empty for all
    Task<std::vector<warera::RealBattle>> search;
    std::vector<warera::RealBattle> found;
    bool searched = false;
    std::string chosen;  // the id of the battle that was put on a card, and of that card
    int chosen_for = 0;
    Task<std::vector<animation::Fighter>> fighters;
    int fighters_for = 0;
};

// What really happened on the map. See history_window.cpp.
struct HistoryWindow {
    Task<animation::WarHistory> download;
    std::string world;  // what it was asked for
    float days = 14;
    float asked_days = 0;
    int start = 0, end = 0;  // frames. Both 0: the whole film
};

struct Sounds {
    Task<std::shared_ptr<const animation::Samples>> loading;  // one at a time
    std::string file;
    std::map<std::string, std::string> errors;  // by file
    SoundPlayer player;
    bool told = false;  // that there are no speakers
};

struct Answer {
    std::string title;
    warera::json data;
    std::string error;
};

struct PlayersWindow {
    char name[64] = "";
    Task<std::vector<warera::json>> search_task;
    bool searched = false;
    std::vector<warera::json> found;

    warera::json player = warera::json::object();  // the chosen one
    Task<std::vector<Answer>> public_task, private_task;
    std::vector<Answer> public_answers, private_answers;
    std::string chosen_key;  // an id, or empty to let the editor choose
};

// The military units of the game. See units_window.cpp.
struct UnitsWindow {
    bool open = false;
    int replaces = 0;  // the base that gets the chosen unit. 0: a new one
    Task<std::vector<warera::RealUnit>> reading;
    std::vector<warera::RealUnit> all;  // kept until the editor closes
    warera::UnitFilter filter;
    char player[64] = "";
    Task<std::vector<warera::FoundPlayer>> player_search;
    std::vector<warera::FoundPlayer> players;
    bool players_searched = false;
    std::string member_name;  // of the one in the filter
    std::string chosen;       // the id of a unit
    Task<warera::LoadedUnit> loading;
    int loading_for = 0;
    bool at_home = false;
};

// What was last sent out of a military unit. See base_editor.cpp.
struct Sending {
    int count = 5, waves = 1;
    float seconds = 3;  // from one wave to the next
    bool riders = false;  // members of the unit ride them
};

struct ReportWindow {
    bool open = false;
    int wait = 0;  // pictures until the one that goes with the report
    char text[4096] = "";
    bool with_picture = true, with_project = true;
    std::string picture;  // a PNG of the whole window
    std::filesystem::path saved_in;  // empty while it is being written
    std::string saved_text, page, error;
};

// An attack that is being planned. See attacks.cpp.
struct AttackWindow {
    bool open = false;
    int replaces = 0;  // the campaign that is made again, or 0
    std::int32_t start = 0;
    animation::AttackSettings settings;
    std::vector<animation::PlannedCapture> plan;  // shown on the map
    // What the plan was made for.
    std::optional<animation::AttackSettings> planned;
    std::int32_t planned_start = 0;
    animation::MapLayer planned_map;
    std::shared_ptr<const warera::World> world;
};

// Who is where they cannot be. See ground_rules.cpp.
struct Rules {
    std::vector<animation::Problem> problems;
    animation::Scene checked;                     // what they were found in
    std::shared_ptr<const warera::World> world;
    std::map<int, bool> moved;  // these go to good ground when the mouse is up. True: on all of their keys
    bool old_film = false;      // the project was made before there were rules
};

struct SettingsWindow {
    char name[64] = "", player[64] = "", secret[256] = "";
    Task<std::string> job;
    std::string message;
};

// The names of the saved keys. The keys themselves stay in the system keyring until they are used.
struct Keys {
    std::vector<warera::KeyInfo> list;
    Task<std::vector<warera::KeyInfo>> reading;
    bool asked = false;
};

// What the next click in the preview places: parts of a group, points of a path, or a new object.
enum class Placing { none, from, to, via, path, object };

// A part of the selected group or path that the mouse can drag in the preview.
enum class HandleKind { none, from, to, via, start_place, goal_place, path_point };
struct Handle {
    HandleKind kind = HandleKind::none;
    int number = 0;  // which stop, unit or point
};

struct Pictures {
    Task<std::filesystem::path> download;  // one at a time
    std::string downloading;
    std::map<std::string, std::string> errors;  // why one could not be loaded, by its name
};

// Where the right mouse button was clicked in the preview, for its menu.
struct RightClick {
    SkPoint point{};  // in the picture
    std::string region;
    std::vector<std::string> attackers;  // countries that were selected before the click
    std::vector<std::string> countries;  // and those that are now
};

// What the mouse is doing in the timeline. See timeline.cpp.
enum class TimelineDrag { none, pressed, frames, box, playhead, view };

struct Timeline {
    animation::TimeView view;
    float names = 0;             // how wide the names on the left are, in letters. 0: the usual
    std::set<int> opened, closed;  // rows of objects and groups that the user has folded or not

    // A selected frame is known by its address, like &key.frame.
    std::set<const std::int32_t*> selected;
    std::vector<animation::CopiedKey> copied;

    TimelineDrag drag = TimelineDrag::none;
    ImVec2 pressed_at;            // the mouse, and what was there
    double pressed_frame = 0;
    float pressed_y = 0;          // from the top of all rows
    std::vector<std::int32_t*> dragged;
    std::map<std::int32_t*, std::int32_t> before;  // all frames, as they were when the drag began
    std::set<const std::int32_t*> selected_before;
    bool pressed_twice = false;   // a double-click, if it does not become a drag
    int select_after = 0;         // the object to select if this turns out to be a click
    std::optional<std::int32_t> snapped_to;
    double shown_frame = -1;      // to see if the playhead has moved
    bool focused = false;         // the keyboard is for the timeline
};

// Everything the editor's windows share.
struct Editor {
    animation::Scene scene = make_demo_scene();
    animation::History history{scene};
    animation::Scene settled = scene;  // as it was when the links were last followed
    bool time_open = false;            // the window for more or less time
    float time_seconds = 1;
    Assets assets;
    std::filesystem::path data_folder;  // where the worlds are saved

    double frame = 0.0;  // in between two whole frames while playing
    bool playing = true;

    int selected_object = 0;  // the id of an object or a group, or 0
    std::set<int> others;     // more of them that are selected too. The Inspector shows selected_object
    MapChoice map_choice;     // what is selected on the map
    animation::Clipboard clipboard;
    std::string last_unit = "Tank";  // the kind that the hotkeys add
    std::optional<SkPoint> add_at;   // where the next new thing goes, in the picture. Empty: the middle
    std::optional<SkPoint> mouse;    // in the picture, if it is over the preview
    std::optional<SkPoint> box_from; // a corner of the box that is being drawn with Ctrl
    int select_after = 0;            // one of several selected things was pressed: select only it, unless it is dragged
    RightClick right_click;
    std::optional<animation::Camera> free_view;  // the preview looks from here, and the film does not change
    Placing placing = Placing::none;
    Handle handle;  // the one that is being dragged
    int speed_point = -1;       // the same for the speed graph
    struct FlowPick {  // the chosen point in a battle's graph
        int object = 0;
        bool attacks = false;
        int point = -1;
        bool dragged = false;
        std::vector<animation::FlowPoint> before{};  // the line when the drag began
    } flow_pick;
    bool adds_to_board = true;  // the layer of new objects
    int image_for = 0;          // the object that gets the chosen file. 0: a new one
    int image_for_member = -1;  // of that military unit, or -1
    int crew_base = 0;          // the military unit whose members were last chosen as riders
    Pictures pictures;
    bool looks_through_selected = false;  // the preview shows the selected camera instead of the film
    bool show_all_rows = false;
    bool show_guides = true;
    bool removes_selected = false;  // the Delete key was pressed: done once the lists are drawn

    // What is selected in the timeline. Collected again on every draw, so call
    // forget_selection() after anything that removes keys or effects.
    std::vector<animation::Key*> selected_keys;
    std::vector<animation::Effect*> selected_effects;
    std::vector<animation::Capture*> selected_captures;
    std::vector<animation::RelationChange*> selected_relations;
    std::vector<animation::Attack*> selected_attacks;
    std::vector<animation::CameraCut*> selected_cuts;
    std::vector<animation::Sound*> selected_sounds;
    std::vector<animation::Marker*> selected_markers;
    Timeline timeline;

    std::filesystem::path project_file;    // empty until it is saved for the first time
    animation::Scene saved_scene = scene;  // to know if there are changes
    std::shared_ptr<FileAnswer> file_answer = std::make_shared<FileAnswer>();
    std::string message;  // shown in the menu bar

    Exporter exporter;
    bool export_message_shown = true;

    WorldWindow world_window;
    BattlesWindow battles_window;
    HistoryWindow history_window;
    Sounds sounds;
    PlayersWindow players_window;
    UnitsWindow units_window;
    Sending sending;
    SettingsWindow settings_window;
    ReportWindow report_window;
    Rules rules;
    AttackWindow attack_window;
    Keys keys;
    Settings settings, saved_settings;
    Autosave autosave;
    std::string changing_hotkey;  // the id of the command that waits for a new key
    bool search_open = false;
    double picture_time = 0;  // milliseconds for one picture of the preview
    bool settings_open = false;
    bool controls_open = false;  // the list of keys and mouse buttons
    double last_scroll = -10.0;  // when the mouse wheel last zoomed, in ImGui's time

    std::string wants_to_open;  // a project, once the user has agreed to forget the changes
    bool asks_to_quit = false;
    bool quit = false;

    animation::Object* object() { return scene.find(selected_object); }
    animation::Group* group() { return scene.find_group(selected_object); }
    animation::Campaign* campaign() { return scene.find_campaign(selected_object); }
    std::int32_t whole_frame() const;
    void go_to(double new_frame);  // also pauses
    void select(int id);  // only this one. 0: nothing
    void select_all(const std::vector<int>& ids);  // the last one is the main one
    void toggle(int id);  // adds it to what is selected, or takes it away
    std::set<int> selection() const;
    void forget_selection();
};

void update_editor(Editor& editor, float seconds);  // playing, keyboard shortcuts, undo

void undo(Editor& editor);
void redo(Editor& editor);
void new_project(Editor& editor);
void save_project(Editor& editor);
void ask_open(Editor& editor);  // these open the system's file window
void ask_save_as(Editor& editor);
void ask_export(Editor& editor);
void open_project(Editor& editor, const std::filesystem::path& file);
void save_project_as(Editor& editor, const std::filesystem::path& file);

void use_world(Editor& editor, const std::string& name);  // the map of the film from now on
void update_world(Editor& editor);                        // loads the world that the scene asks for
// Changes the owner in the way that is chosen in the World window: from the start, or captured now.
void give_region(Editor& editor, const std::string& region, const std::string& owner);
void pull_world(Editor& editor);
void show_tab(const char* window);  // brings a docked window to the front, but keeps the keyboard and mouse where they are
void read_keys(Editor& editor);  // once, on another thread
// The diamond that adds or removes a key on this frame.
void show_key_button(Editor& editor, animation::Track& track);

bool input_text(const char* label, std::string& text);
// A list of all countries with a search box. True when one was chosen. `nobody` stands for an empty id.
bool show_country_choice(Editor& editor, const char* label, std::string& chosen, const char* nobody);
void show_when(Editor& editor);        // do changes count from the start, or from the playhead
void show_map_choice(Editor& editor);  // the Inspector for a country or a region
void show_group(Editor& editor, animation::Group& group);  // and for a group

animation::Group& add_group(Editor& editor, const units::UnitInfo& unit);
animation::AfterArrival usual_after_arrival(const std::string& unit);
void move_handle(animation::Group& group, Handle handle, SkVector moved);  // in map units
animation::Object& add_object(Editor& editor, animation::Shape shape, const std::string& name);  // in the chosen layer
void add_camera(Editor& editor);  // at the place the preview shows now
void show_camera(Editor& editor, animation::Object& camera);  // its Inspector
void show_effects(Editor& editor, animation::Object& object);
void show_cuts(Editor& editor);                               // when the film uses which camera
void show_cut(Editor& editor, animation::CameraCut& cut);
void cut_to(Editor& editor, int camera);                      // at the playhead
ImU32 camera_color(const Editor& editor, int camera);
bool move_camera(Editor& editor, double x, double y, double zoom);  // the one that is being looked through
void draw_cameras(Editor& editor, ImVec2 corner, float scale);
void add_image(Editor& editor, const std::filesystem::path& file);
void set_image(Editor& editor, animation::Object& object, const std::filesystem::path& file);  // and its shape
void add_player(Editor& editor, const warera::json& player);
void add_military_unit(Editor& editor, const warera::json& unit);
animation::BattleCard make_battle(Editor& editor);          // about what is selected on the map
void show_battle(Editor& editor, animation::Object& object);  // its Inspector
// The cards that come with the world are only drawn. This makes them cards of the film, with the same numbers.
bool own_card(Editor& editor, const std::string& region);
std::string card_at(const Editor& editor, SkPoint point);  // the region of the card here, or nothing
bool has_map_card(const Editor& editor, const std::string& region);
void own_all_cards(Editor& editor);  // that can be seen now
void show_battle_flow(Editor& editor, animation::Object& object);  // the end result, and the graph of how it gets there
void show_map_card(Editor& editor, int region);  // in the Inspector of a region
void show_history(Editor& editor);                          // a part of the World window

bool is_sound_file(const std::filesystem::path& file);
void ask_sound(Editor& editor);         // opens the system's file window
void add_sound(Editor& editor, const std::filesystem::path& file);
void update_sounds(Editor& editor);     // loads what the scene needs, and plays it
bool sounds_ready(const Editor& editor);
void show_sound(Editor& editor, animation::Sound& sound);
bool is_picture_file(const std::filesystem::path& file);
void ask_image(Editor& editor, int object, int member = -1);  // opens the system's file window. `member`: of a base, and not its sign
void update_pictures(Editor& editor);        // loads what the scene needs
bool pictures_ready(const Editor& editor);

void show_path(Editor& editor, animation::Object& object);         // the Inspector for a path
void show_speed_graph(Editor& editor, animation::Object& object);  // of a path
void follow_path(Editor& editor, animation::Object& object, int path);
void add_path_point(Editor& editor, animation::Object& object, SkPoint point);
bool drag_path(Editor& editor, ImVec2 corner, float scale);
void draw_paths(Editor& editor, ImVec2 corner, float scale);

bool place_click(Editor& editor, SkPoint point);                // a click while something is being placed
bool drag_handles(Editor& editor, ImVec2 corner, float scale);  // true if the mouse is busy with one
void draw_handles(Editor& editor, ImVec2 corner, float scale);

void show_add_button(Editor& editor, ImVec2 size);  // with the menu of everything that can be added
void show_add_menu(Editor& editor);
// They go to `add_at` if it is set.
void add_text(Editor& editor);
void add_unit(Editor& editor, const units::UnitInfo& unit);
void add_last_unit(Editor& editor);
void add_last_group(Editor& editor);
void add_path(Editor& editor);
void add_battle(Editor& editor);

// See base_editor.cpp: military units on the board, and what comes out of them.
animation::Object& add_base(Editor& editor, const warera::LoadedUnit* real = nullptr);  // without a real one it is made up
void show_base(Editor& editor, animation::Object& base);  // its Inspector
void show_send_menu(Editor& editor, int base);            // lines for the right mouse button
void send_units(Editor& editor, int base, const units::UnitInfo& unit);  // the next click says where to
void send_path(Editor& editor, int base);
void attack_from(Editor& editor, const animation::Object& base);
void show_base_choice(Editor& editor, const char* label, int& id, const char* nobody);
void show_waves(const Editor& editor, animation::Group& group);
void update_bases(Editor& editor);  // the ends of paths and groups stay at their bases
const animation::Object* base_at(const Editor& editor, SkPoint point);  // at this point of the picture, or nullptr
const animation::Object* base_in(const Editor& editor, const std::string& region, const std::string& country);
bool is_at_coast(const Editor& editor, const animation::Object& base);
// An end of a path or a group was put at this point: connects it to the base there, or takes it away from its base.
void attach_end(Editor& editor, int& end, int other_end, SkPoint point);
// See riders.cpp: members who ride units.
void show_riders(Editor& editor, animation::Group& group);
void show_rider(Editor& editor, animation::Object& unit);
void change_riders(Editor& editor, const animation::Rider& before, const animation::Rider& after);  // wherever they ride
// See units_window.cpp.
void open_units_window(Editor& editor, int replaces = 0);
void show_units_window(Editor& editor);
void load_unit(Editor& editor, const std::string& id, int replaces = 0, bool at_home = false);

// See actions.cpp. "Selected" is every selected object and group.
void duplicate_selected(Editor& editor);
void remove_selected(Editor& editor);
void copy_selected(Editor& editor);
void paste_copied(Editor& editor, std::optional<SkPoint> place);  // around this point of the picture
void hide_selected(Editor& editor);  // or shows them again
void lock_selected(Editor& editor);
void set_times(Editor& editor, bool start);  // they appear, or disappear, at the playhead
void select_everything(Editor& editor);
void select_next(Editor& editor, int step);
void move_in_list(Editor& editor, int step);  // 1: one step to the front, -1: one step back
// By a distance in the picture. `whole`: with all its keys, and not only at this frame.
void move_things(Editor& editor, const std::set<int>& ids, SkVector moved, bool whole);
SkRect box_of(const Editor& editor, int id);  // in the picture. Empty if it is not there
SkPoint map_place(const Editor& editor, SkPoint point);  // from the picture to the map
void focus_selected(Editor& editor);
void look_at_world(Editor& editor);

// Regions are indexes into World::regions here. All of this happens at the playhead.
std::string owner_now(const Editor& editor, int region);
bool is_picked(const Editor& editor, const MapPick& pick, int region);
std::vector<int> picked_regions(const Editor& editor);
std::vector<std::string> picked_countries(const Editor& editor);
std::string nearest_land(const Editor& editor, const std::string& country, int target);  // a region id
void relate_now(Editor& editor, const std::string& a, const std::string& b, animation::Relation relation);
void capture_now(Editor& editor, const std::vector<int>& regions, const std::string& owner);
void attack_now(Editor& editor, const std::string& attacker, const std::vector<int>& regions);  // and wins

// See attacks.cpp: whole attacks. Several countries can attack several others.
bool start_campaign(Editor& editor, const animation::AttackSettings& settings, std::int32_t start, int replaces = 0);  // 0: a new one
void finish_campaign(Editor& editor, animation::Campaign campaign, int first_id);  // of what was made since then
void plan_campaign(Editor& editor, const std::vector<std::string>& attackers, const std::vector<std::string>& defenders, const std::vector<std::string>& regions);
void show_attack_window(Editor& editor);
void draw_attack_plan(SkCanvas& canvas, const Editor& editor);  // on top of the picture, while it is being planned
void show_campaign(Editor& editor, int id);                     // its Inspector

bool has_ground(const Editor& editor);  // there is a map, so there are rules
std::vector<animation::Problem> find_problems(const Editor& editor);
void keep_on_ground(Editor& editor, int id, bool whole = false);  // call this after moving an object or a group
void stand_well(Editor& editor, animation::Group& group);  // the same, at once and without a message
void update_rules(Editor& editor);
void draw_bad_places(Editor& editor, ImVec2 corner, float scale);  // red, while they are dragged
void fix_path(Editor& editor, int path);
void show_problem(Editor& editor, int id);  // in the Inspector: what is wrong with it, and what can be done
void show_problem_list(Editor& editor);     // in the status bar

// See links.cpp: what starts together with what.
void update_links(Editor& editor);  // whatever follows something that was moved goes along
std::string moment_name(const Editor& editor, animation::Moment moment);
std::string link_text(const Editor& editor, const animation::Link& link);  // "0.50 s after: Egypt attacks Fezzan"
void show_link(Editor& editor, animation::Thing thing, const char* name);  // in the Inspector
void show_link_choice(Editor& editor, animation::Thing thing);             // the list, in a menu
void add_marker(Editor& editor);  // at the playhead
void show_marker(Editor& editor, animation::Marker& marker);
void ask_time(Editor& editor);  // insert time at the playhead, or take some away
void show_time_window(Editor& editor);

// See sizes.cpp. How big new things are is in the settings.
void set_usual_size(const Editor& editor, animation::Object& object);
void set_usual_size(const Editor& editor, animation::Group& group);
void show_usual_size(Editor& editor, animation::Object& object);  // in the Inspector: "Make new ones this big"
void show_usual_size(Editor& editor, animation::Group& group);
void show_size_settings(Editor& editor);

void draw_map_choice(SkCanvas& canvas, const Editor& editor);  // the selected countries and regions, on top of the picture

void start_report(Editor& editor);
void show_report(Editor& editor);

void open_right_click(Editor& editor, SkPoint point);
void show_right_click(Editor& editor);  // its menus
void show_thing_menu(Editor& editor, bool title = true);   // the lines for the selected objects and groups
void show_film(Editor& editor);  // size, speed and background
void show_interface_size();
void show_controls(Editor& editor);

void show_menu(Editor& editor);
void show_toolbar(Editor& editor);
void show_status(Editor& editor);  // the line at the bottom
void show_timeline(Editor& editor);
bool cancel_timeline_drag(Editor& editor);       // puts everything back. False if nothing was dragged
enum class TimelineCommand { copy, paste, remove, select_all, focus };
bool timeline_command(Editor& editor, TimelineCommand command);  // false: it was not meant for the timeline
void jump_to_key(Editor& editor, bool forward);  // of the selected object, or of everything
void show_objects(Editor& editor);
void show_inspector(Editor& editor);
void show_easing(Editor& editor);
void show_world(Editor& editor);
void show_players(Editor& editor);
void show_settings(Editor& editor);
void show_preview(Editor& editor, ImTextureID picture);
