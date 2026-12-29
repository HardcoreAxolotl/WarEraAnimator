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

#include "animation/history.hpp"
#include "animation/scene.hpp"
#include "animation/timing.hpp"
#include "demo_scene.hpp"
#include "editor/map_choice.hpp"
#include "export.hpp"
#include "render.hpp"
#include "task.hpp"
#include "units.hpp"
#include "sound.hpp"
#include "warera/api.hpp"
#include "warera/battles.hpp"
#include "warera/history.hpp"
#include "warera/keys.hpp"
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
};

// Everything the editor's windows share.
struct Editor {
    animation::Scene scene = make_demo_scene();
    animation::History history{scene};
    Assets assets;
    std::filesystem::path data_folder;  // where the worlds are saved

    double frame = 0.0;  // in between two whole frames while playing
    bool playing = true;

    int selected_object = 0;  // the id of an object or a group, or 0
    MapChoice map_choice;     // what is selected on the map
    Placing placing = Placing::none;
    Handle handle;  // the one that is being dragged
    int speed_point = -1;       // the same for the speed graph
    bool adds_to_board = true;  // the layer of new objects
    int image_for = 0;          // the object that gets the chosen file. 0: a new one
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
    SettingsWindow settings_window;
    Keys keys;
    bool settings_open = false;
    bool controls_open = false;  // the list of keys and mouse buttons
    double last_scroll = -10.0;  // when the mouse wheel last zoomed, in ImGui's time

    bool asks_to_quit = false;
    bool quit = false;

    animation::Object* object() { return scene.find(selected_object); }
    animation::Group* group() { return scene.find_group(selected_object); }
    std::int32_t whole_frame() const;
    void go_to(double new_frame);  // also pauses
    void select(int id);
    void forget_selection();
};

void update_editor(Editor& editor, float seconds);  // playing, keyboard shortcuts, undo

void undo(Editor& editor);
void redo(Editor& editor);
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
void show_history(Editor& editor);                          // a part of the World window

bool is_sound_file(const std::filesystem::path& file);
void ask_sound(Editor& editor);         // opens the system's file window
void add_sound(Editor& editor, const std::filesystem::path& file);
void update_sounds(Editor& editor);     // loads what the scene needs, and plays it
bool sounds_ready(const Editor& editor);
void show_sound(Editor& editor, animation::Sound& sound);
bool is_picture_file(const std::filesystem::path& file);
void ask_image(Editor& editor, int object);  // opens the system's file window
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
void duplicate_selected(Editor& editor);
void remove_selected(Editor& editor);
void show_film(Editor& editor);  // size, speed and background
void show_interface_size();
void show_controls(Editor& editor);

void show_menu(Editor& editor);
void show_toolbar(Editor& editor);
void show_status(Editor& editor);  // the line at the bottom
void show_timeline(Editor& editor);
bool cancel_timeline_drag(Editor& editor);       // puts everything back. False if nothing was dragged
void jump_to_key(Editor& editor, bool forward);  // of the selected object, or of everything
void show_objects(Editor& editor);
void show_inspector(Editor& editor);
void show_easing(Editor& editor);
void show_world(Editor& editor);
void show_players(Editor& editor);
void show_settings(Editor& editor);
void show_preview(Editor& editor, ImTextureID picture);
