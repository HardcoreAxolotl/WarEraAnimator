#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "animation/battle.hpp"
#include "animation/path.hpp"
#include "animation/track.hpp"

namespace animation {

// ---------------------------------------------------------------- what can move

enum class Property { position, scale, rotation, opacity, color, reveal, aim, count };
inline constexpr std::size_t property_count = static_cast<std::size_t>(Property::count);

struct PropertyInfo {
    const char* name;
    int components;
    bool zero_to_one;  // the value is kept between 0 and 1
};

inline constexpr std::array<PropertyInfo, property_count> property_infos{{
    {"Position", 2, false},
    {"Scale", 2, false},
    {"Rotation", 1, false},  // degrees
    {"Opacity", 1, true},
    {"Color", 3, true},
    {"Reveal", 1, true},  // types a text letter by letter, draws the outline of a shape
    {"Aim", 1, false},    // degrees: where the turret of a unit points, compared to its body
}};

inline const PropertyInfo& info(Property property) { return property_infos[static_cast<std::size_t>(property)]; }

// The value of every property at one moment.
struct Pose {
    std::array<Value, property_count> values{};
    float fire = -1.0f;  // 0 to 1 during a "Fire" effect, otherwise below 0

    Value& operator[](Property property) { return values[static_cast<std::size_t>(property)]; }
    const Value& operator[](Property property) const { return values[static_cast<std::size_t>(property)]; }
};

// ---------------------------------------------------------------- effects: from one frame to another

enum class EffectKind {
    fade_in, slide_in, grow_in, spin_in, reveal_in,
    fade_out, slide_out, grow_out, spin_out, reveal_out,
    pulse, shake, jump, fire,
    count,
};

enum class EffectRole {
    entrance,  // the object is away before it
    exit,      // the object is away after it, until the next entrance
    accent,    // changes nothing before or after it
};

struct EffectInfo {
    const char* name;
    EffectRole role;
    const char* amount_name;  // nullptr: the effect has no amount
    float amount;
    bool has_direction;
    EaseKind ease;
};

inline constexpr std::array<EffectInfo, static_cast<std::size_t>(EffectKind::count)> effect_infos{{
    {"Fade in", EffectRole::entrance, nullptr, 0.0f, false, EaseKind::linear},
    {"Slide in", EffectRole::entrance, "Distance", 1200.0f, true, EaseKind::ease_out},
    {"Grow in", EffectRole::entrance, nullptr, 0.0f, false, EaseKind::back_out},
    {"Spin in", EffectRole::entrance, "Degrees", 360.0f, false, EaseKind::ease_out},
    {"Reveal in", EffectRole::entrance, nullptr, 0.0f, false, EaseKind::linear},
    {"Fade out", EffectRole::exit, nullptr, 0.0f, false, EaseKind::linear},
    {"Slide out", EffectRole::exit, "Distance", 1200.0f, true, EaseKind::ease_in},
    {"Shrink out", EffectRole::exit, nullptr, 0.0f, false, EaseKind::back_in},
    {"Spin out", EffectRole::exit, "Degrees", 360.0f, false, EaseKind::ease_in},
    {"Reveal out", EffectRole::exit, nullptr, 0.0f, false, EaseKind::linear},
    {"Pulse", EffectRole::accent, "Extra size", 0.25f, false, EaseKind::linear},
    {"Shake", EffectRole::accent, "Distance", 25.0f, true, EaseKind::linear},
    {"Jump", EffectRole::accent, "Height", 120.0f, false, EaseKind::linear},
    {"Fire", EffectRole::accent, nullptr, 0.0f, false, EaseKind::linear},  // only units can do it
}};

inline const EffectInfo& info(EffectKind kind) { return effect_infos[static_cast<std::size_t>(kind)]; }

struct Effect {
    EffectKind kind = EffectKind::fade_in;
    std::int32_t start = 0;
    std::int32_t end = 15;
    Ease ease;
    float amount = 0.0f;
    float direction = 180.0f;  // degrees: 0 is the right side, 90 the bottom, 180 the left side, 270 the top

    bool operator==(const Effect&) const = default;
};

Effect make_effect(EffectKind kind, std::int32_t start);  // with the usual settings of its kind

// ---------------------------------------------------------------- motion that never stops

enum class MotionKind {
    swing,   // smoothly back and forth
    wiggle,  // random, but the same every time the film plays
    drift,   // at a steady speed, "amount" per second
    count,
};

inline constexpr std::array<const char*, static_cast<std::size_t>(MotionKind::count)> motion_names{
    "Swing", "Wiggle", "Drift",
};

struct Motion {
    MotionKind kind = MotionKind::swing;
    Property property = Property::position;
    Value amount{};
    float speed = 1.0f;   // swings per second, or new random values per second
    float offset = 0.0f;  // 0 to 1: where in the swing to start. For a wiggle, which random motion

    bool operator==(const Motion&) const = default;
};

// ---------------------------------------------------------------- objects and the scene

enum class Shape { rectangle, ellipse, triangle, text, unit, image, player, path, camera, battle, base, count };
inline constexpr std::array<const char*, static_cast<std::size_t>(Shape::count)> shape_names{
    "Rectangle", "Ellipse", "Triangle", "Text", "Unit", "Image", "Player", "Path", "Camera", "Battle", "Base",
};

// A player or a military unit of the game, as they were when they were added. All of it is public.
struct PlayerCard {
    std::string id, name;
    std::string picture;  // its address on War Era's server, or empty
    std::string country;  // an id
    bool is_unit = false;
    int members = 0;  // of a unit
    int level = 0;
    double weekly_damage = 0, total_damage = 0;
    bool show_name = true, show_flag = true, show_level = true, show_damage = false;

    bool operator==(const PlayerCard&) const = default;
};

// Who is in a military unit, and what it has built. Its name, picture and country are in a PlayerCard.
struct UnitMember {
    std::string name;
    int level = 1;
    double damage = 0;  // of this week
    bool commander = false;
    std::string picture{};  // an address or a file, or empty
    bool operator==(const UnitMember&) const = default;
};

// A member who rides a unit. A copy, so it stays when the base is deleted.
struct Rider {
    std::string name, picture;  // without a name: nobody
    bool operator==(const Rider&) const = default;
};

struct MilitaryUnit {
    std::vector<UnitMember> people;
    int headquarters = 1, dormitories = 1;  // levels. The base on the map grows with them
    std::string type;  // like in the game: "State Army"
    std::string announcement;
    bool show_announcement = false;  // above the base
    bool operator==(const MilitaryUnit&) const = default;
};

struct Object {
    Object();

    int id = 0;
    // Everything is in one of two layers. On the board it stays at its place on the map when the camera moves,
    // measured in map_units. In the UI layer it stays on the screen, measured in ui units: see Scene::ui_width().
    bool on_map = false;
    Value anchor{};  // in the UI: the point its position is measured from. 0, 0 is the top left and 1, 1 the bottom right
    int parent = 0;  // the id of the object this one moves along with, or 0

    int follows = 0;  // the id of a path, or 0. Its position is then measured from its place on the path
    std::int32_t follow_delay = 0;  // frames behind the first one
    float follow_side = 0;          // to the right of the path
    std::string name;

    // The object exists from "start" up to "end". An end below 0 means until the film ends.
    std::int32_t start = 0;
    std::int32_t end = -1;
    bool hidden = false;  // not in the film at all, until it is shown again
    bool locked = false;  // the mouse cannot select or move it in the preview
    bool allow_anywhere = false;  // a unit that may leave its own kind of ground: see rules.hpp
    bool exists_at(double frame) const { return !hidden && frame >= start && (end < 0 || frame < end); }

    Shape shape = Shape::rectangle;
    std::string unit;  // which one, by its name in units.hpp
    std::string image;  // a file
    PlayerCard player;  // also of a base
    MilitaryUnit army;  // of a base
    Rider rider;  // of a unit
    bool rider_name = true;
    BattleCard battle;
    Path path;
    Track view;  // of a camera: see Camera::value()
    bool face_travel = false;  // turns itself to where its position keys are taking it
    bool trail = false;        // a unit leaves tracks, foam or smoke behind it
    float made_at_zoom = 0.0f;  // on the map: grows slower than the map does. See steady_size(). 0: grows with it
    std::string text = "Text";
    float width = 200.0f;   // for a unit, its length
    float height = 200.0f;  // for a text, the size of its letters
    float corner = 0.0f;    // rounded corners of a rectangle
    float outline = 0.0f;
    Value outline_color{};

    // The final value of a property: its track, plus the motions, plus the effects.
    std::array<Track, property_count> tracks;
    std::vector<Motion> motions;
    std::list<Effect> effects;  // a list for the same reason as Track::keys

    Track& track(Property property) { return tracks[static_cast<std::size_t>(property)]; }
    const Track& track(Property property) const { return tracks[static_cast<std::size_t>(property)]; }

    bool operator==(const Object&) const = default;
};

// ---------------------------------------------------------------- the map

// Where the film looks at the map: the point in the middle of the picture, and pixels per degree.
struct Camera {
    double x = 0.0;
    double y = -20.0;
    double zoom = 3.55;

    // In a track, the zoom is a logarithm: then zooming looks equally fast far away and close by.
    static Camera from(const Value& value);
    Value value() const;
    bool operator==(const Camera&) const = default;
};

// Positions and sizes of objects on the map are measured in hundredths of a degree.
inline constexpr float map_units = 100.0f;

// A region that changes hands during the film.
struct Capture {
    std::int32_t frame = 0;
    std::int32_t length = 36;  // frames until the new color has filled the region
    std::string region;
    std::string owner;  // a country id, or empty for no country
    int id = 0;         // see links.hpp
    bool pushed_back = false;  // the color floods in and goes out again: the owner stays the same

    bool operator==(const Capture&) const = default;
};

// How big something on the map is drawn, compared to its size there. Without this a tank that looks good on
// a map of Europe would cover the whole picture when the camera flies down to a city.
float steady_size(double zoom, double made_at_zoom);

// ---------------------------------------------------------------- countries

enum class Relation { neutral, war, ally, count };
inline constexpr std::array<const char*, static_cast<std::size_t>(Relation::count)> relation_names{"Neutral", "War", "Allies"};

// From this frame on, two countries stand differently to each other than in the real world.
struct RelationChange {
    std::int32_t frame = 0;
    std::string a, b;  // country ids. a is the one who did it
    Relation relation = Relation::war;
    bool announce = true;  // tell it in the film. Not if it is so from the very start
    int id = 0;

    bool operator==(const RelationChange&) const = default;
};

// An attack that is made up for the film. It looks like the real ones.
struct Attack {
    std::int32_t start = 0;
    std::int32_t end = -1;  // below 0: until the region is taken, or the film ends
    std::string from, region;  // region ids. "from" may be empty
    std::string attacker;      // a country id
    int id = 0;

    bool operator==(const Attack&) const = default;
};

// ---------------------------------------------------------------- whole attacks

enum class AttackOrder { nearest, biggest, random, count };
inline constexpr std::array<const char*, static_cast<std::size_t>(AttackOrder::count)> attack_order_names{"From the border", "Big ones first", "Random"};

enum class AttackEnding { wins, pushed_back, taken_back, count };
inline constexpr std::array<const char*, static_cast<std::size_t>(AttackEnding::count)> attack_ending_names{"They keep the land", "Pushed back at the border", "Taken back later"};

struct AttackSettings {
    std::vector<std::string> attackers, defenders;  // country ids
    std::vector<std::string> regions;               // only these. Empty: all land of the defenders
    std::vector<std::string> bases;                 // region ids where it comes from. Empty: all land of the attackers
    std::int32_t length = 240;                      // frames, from the declaration of war to the last capture
    float part = 1;                                 // of the land, 0 to 1. The capital only falls with everything
    AttackOrder order = AttackOrder::nearest;
    AttackEnding ending = AttackEnding::wins;
    int seed = 1;  // for everything that looks random
    bool tanks = true, ships = true, jets = true, cards = true;  // what is seen on the map
    bool operator==(const AttackSettings&) const = default;
};

// An attack that was made in one go. Its captures, groups and cards are things of their own, linked to it.
struct Campaign {
    int id = 0;
    std::string name = "Attack";
    std::int32_t start = 0;
    AttackSettings settings;  // to make it again
    std::vector<int> things;  // the ids of everything that was made for it
    bool operator==(const Campaign&) const = default;
};

struct CountryLook {
    std::string name;  // empty: the real one
    bool own_color = false;
    Value color{};
    bool glow = false;  // a bright line around its land

    bool operator==(const CountryLook&) const = default;
};

// Day and night go over the map from east to west.
struct Night {
    bool on = false;
    float hour = 17.0f;  // at the first frame, in Greenwich
    float speed = 1.0f;  // hours of the game in a second of the film. 0: the sun stands still
    bool lights = true;  // cities
    bool operator==(const Night&) const = default;
};

// How dark it is there, from 0 to 1. `longitude` in degrees: every 15 to the west, the sun is an hour later.
float darkness_at(const Night& night, double seconds, double longitude);

// A date on the screen, for a film that shows what really happened.
struct Calendar {
    bool shown = false, with_hour = false;
    double from = 0, to = 0;         // seconds since 1970
    std::int32_t start = 0, end = 0;  // the frames of these two moments
    bool operator==(const Calendar&) const = default;
};

struct MapLayer {
    std::string world;  // the saved world it shows (a file name), or empty
    bool shown = true;
    bool country_names = true;
    bool region_names = true;  // when the camera is near
    bool capitals = true;
    bool details = true;       // what was built in a region, and what is in the ground
    bool cut_off_land = true;  // dots on land that cannot reach its capital
    bool sea_lines = true;     // the grid and the sea routes
    bool clouds = true;        // and the dark corners
    bool battles = true;  // the ones that were being fought when the world was pulled
    bool battle_cards = true;  // with their rounds, points and damage
    std::set<std::string> own_cards;  // regions whose card from the world was made a card of the film's own
    float things = 1.0f;  // makes everything that stands on the board bigger or smaller, but not the board

    // Changes to the real world. The world file itself is never changed.
    std::map<std::string, std::string> start_owners;  // region id to country id, from the first frame on
    std::list<Capture> captures;                      // a list for the same reason as Track::keys
    std::list<RelationChange> relations;
    std::list<Attack> attacks;
    std::map<std::string, CountryLook> looks;  // by country id
    Night night;
    Calendar calendar;

    // Who owns the region at this frame. `original` is the owner in the world file.
    // How two countries stand to each other. `original` is what the world file says.
    Relation relation_at(const std::string& a, const std::string& b, Relation original, double frame) const;
    // Nothing is added if it already is so. At frame 0 it was always so.
    void set_relation(const std::string& a, const std::string& b, Relation original, Relation wanted, std::int32_t frame);
    const std::string& owner_at(const std::string& region, const std::string& original, double frame) const;

    bool operator==(const MapLayer&) const = default;
};

// ---------------------------------------------------------------- groups of units that travel together

enum class Formation { automatic, column, two_columns, line, wedge, echelon, block, ring, loose, count };
inline constexpr std::array<const char*, static_cast<std::size_t>(Formation::count)> formation_names{
    "Automatic", "Column", "Two columns", "Line", "Wedge", "Echelon", "Block", "Ring", "Loose",
};

enum class AfterArrival { stand, circle, fly_on, explode, count };
inline constexpr std::array<const char*, static_cast<std::size_t>(AfterArrival::count)> after_arrival_names{
    "Stay there", "Circle around it", "Keep going", "Explode there",
};

// Everything the user decides about a group. Where each unit is at a moment follows from it: see march.hpp.
struct Group {
    int id = 0;
    std::string name = "Group";
    std::string unit = "Tank";
    int count = 6;
    std::string country;  // an id: the units get its color and flag. Empty: `color`
    Value color{0.34f, 0.44f, 0.17f, 1.0f};
    float length = 100.0f;       // of one unit, in map units
    float made_at_zoom = 0.0f;   // see steady_size()

    std::int32_t start = 0;  // the group exists from here
    std::int32_t end = -1;   // up to here. Below 0: until the film ends
    std::int32_t depart = 0;
    std::int32_t arrive = 90;

    Value from{}, to{};      // in map units, like the position of an object on the map
    std::vector<Value> via;  // places it passes on the way
    int follows = 0;  // the id of a path on the board, or 0. It then says the way, the times and the speed
    // The ids of military units, or 0. They come out of the first one, one after another, and vanish in the other.
    int from_base = 0, to_base = 0;
    int waves = 1;                // out of a base, `count` units come in this many waves
    std::int32_t wave_gap = 90;   // frames from one wave to the next
    std::vector<Rider> riders;    // for every unit. There can be fewer of them, or more
    bool rider_names = true;
    bool find_way = true;    // ships go around land, and tanks around water
    float bridge = 0;        // they may cross water that is not wider than this, in map units
    bool by_ship = false;    // a land group takes ships where there is no way over land

    Formation march = Formation::automatic;
    Formation camp = Formation::automatic;
    float spacing = 1.0f;
    bool face_ahead = true;  // at the end, look the way it came. Otherwise towards `facing`
    float facing = 0.0f;     // degrees
    AfterArrival after = AfterArrival::stand;
    // Units that the user has placed by hand, by their number. The others find a place by themselves.
    std::map<int, Value> from_places, to_places;

    bool trails = true;
    bool flags = false;
    bool route = false;  // a line along the way, dashed where they have not been yet

    int target = 0;  // the id of the group it shoots at, or 0
    std::int32_t fight_start = 90;
    std::int32_t fight_end = 180;
    bool numbers = false;  // the damage of every shot, above whoever it hits
    float hit = 40000;     // about how much that is
    int losses = 0;  // how many of its own units are destroyed during the fight

    bool hidden = false;  // not in the film at all, until it is shown again
    bool locked = false;  // the mouse cannot select or move it in the preview
    bool allow_anywhere = false;  // a unit that may leave its own kind of ground: see rules.hpp
    bool exists_at(double frame) const { return !hidden && frame >= start && (end < 0 || frame < end); }
    bool operator==(const Group&) const = default;
};

// From this frame on, the film looks through another camera.
struct CameraCut {
    std::int32_t frame = 0;
    int camera = 0;        // the id of a camera object
    std::int32_t fly = 0;  // frames that it takes to get there. 0: a hard cut
    Ease ease{.kind = EaseKind::ease_in_out};
    int id = 0;

    bool operator==(const CameraCut&) const = default;
};

// The editor can look through a camera that is not used at this moment. It is not a part of the film, so it does
// not count when two scenes are compared.
struct LookThrough {
    int camera = 0;
    std::optional<Camera> free;  // or from a place where there is no camera at all
    bool operator==(const LookThrough&) const { return true; }
};

// ---------------------------------------------------------------- sound
enum class SoundKind { music, effect, voice, count };
inline constexpr std::array<const char*, static_cast<std::size_t>(SoundKind::count)> sound_kind_names{"Music", "Effect", "Voice"};

struct Sound {
    std::string file;
    SoundKind kind = SoundKind::music;  // music and effects get quieter while a voice speaks
    std::int32_t start = 0, end = 30;   // frames
    float volume = 1.0f;
    float skip = 0;                     // seconds at the beginning of the file that are left out
    float fade_in = 0, fade_out = 0;    // seconds
    int id = 0;
    bool operator==(const Sound&) const = default;
};

// ---------------------------------------------------------------- time
// A name for a moment of the film. Only the editor shows it.
struct Marker {
    std::int32_t frame = 0;
    std::string name = "Marker";
    Value color{0.95f, 0.72f, 0.25f, 1.0f};
    int id = 0;
    bool operator==(const Marker&) const = default;
};

// Most things have only one time. A group also has its fight, a battle card too, and a path has its travel.
enum class Part { whole, fight, travel, count };
inline constexpr std::array<const char*, static_cast<std::size_t>(Part::count)> part_names{"Whole", "Fight", "Travel"};

// "This starts `offset` frames after that." See links.hpp.
struct Link {
    int id = 0;  // what is linked
    Part part = Part::whole;
    int to = 0;  // and to what. 0: the film itself
    Part to_part = Part::whole;
    bool to_end = false;
    std::int32_t offset = 0;
    bool operator==(const Link&) const = default;
};

struct Scene {
    int width = 1280;
    int height = 720;
    std::int32_t length = 120;  // frames
    double frames_per_second = 30.0;
    Value background{0.055f, 0.094f, 0.173f, 1.0f};
    MapLayer map;                 // behind all objects
    std::list<CameraCut> cuts;    // a list for the same reason as Track::keys. Before the first one: the first camera
    LookThrough look_through;
    float shake = 1.0f;           // how much the camera shakes when something explodes. 0: not at all
    std::list<Sound> sounds;      // a list for the same reason as Track::keys
    std::list<Marker> markers;    // the same
    std::vector<Link> links;
    std::list<Campaign> campaigns;  // the same
    std::list<Group> groups;      // behind the objects. A list for the same reason as Track::keys
    std::deque<Object> objects;  // from back to front. A deque, so that adding one never moves the others in memory
    int next_id = 1;

    // These return references into "objects": adding or removing an object makes them invalid.
    Object& add(Shape shape, std::string name);
    Object& duplicate(int id);
    void remove(int id);
    Object* find(int id);
    const Object* find(int id) const;
    // Moves an object onto the map or off it, without a jump in the picture at this frame.
    void set_on_map(Object& object, bool on_map, double frame) const;  // only this one. Better use set_layer()
    // The UI layer is always 720 units high (or wide, for a phone), so it looks the same in films of all sizes.
    float ui_scale() const { return static_cast<float>(width < height ? width : height) / 720.0f; }
    float ui_width() const { return static_cast<float>(width) / ui_scale(); }
    float ui_height() const { return static_cast<float>(height) / ui_scale(); }
    Camera camera_at(double frame) const;
    // The one that is looked through, or nullptr if there is none. `film`: also when the editor shows another one.
    const Object* live_camera(double frame, bool film = false) const;
    Camera view_of(const Object& camera, double frame) const;

    void set_anchor(Object& object, float x, float y) const;  // it stays where it is
    void resize(int new_width, int new_height);               // the size of the film. The camera sees the same place

    struct PathPlace { float x = 0, y = 0, heading = 0; };
    // Where the path takes this object, in the coordinates that the path's own position is measured in.
    std::optional<PathPlace> path_place(const Object& object, double frame) const;
    // Where an object is in its layer, with everything it moves along with. On the board that is in map units.
    struct MapPlace { float x = 0, y = 0, heading = 0, scale = 1; };
    MapPlace map_place(const Object& object, double frame) const;
    // 0: still inside the base where its path begins, or in the one where it ends. 1: outside. In between: at the gate.
    float out_of_base(const Object& object, double frame) const;
    Value from_object(const Object& object, Value point, double frame) const;  // from its own coordinates to the layer
    std::optional<Value> to_object(const Object& object, Value point, double frame) const;  // nothing if it is squashed flat
    const Object* path_of(int id) const;  // nullptr if this is not a path
    // The object that decides where this one is: the path it follows or its parent. nullptr if there is none.
    const Object* leader(const Object& object) const;
    bool on_board(const Object& object) const;
    bool can_follow(int follower, int path) const;  // nothing may end up following itself
    void follow(Object& object, int path, double frame);    // 0: lets go
    void attach(Object& object, int parent, double frame);  // moves along with it from now on. 0: lets go
    void detach(Object& object, double frame) const;        // it stays where it is
    void set_layer(Object& object, bool board, double frame);   // what follows it, or its path, comes along

    Group& add_group(std::string unit);
    Group* find_group(int id);
    const Group* find_group(int id) const;
    Campaign* find_campaign(int id);
    const Campaign* find_campaign(int id) const;
    void remove_campaign(int id, bool with_things = true);
    bool can_parent(int child, int parent) const;  // false if it would make a circle

    bool operator==(const Scene&) const = default;
};

// Its place, its size, and all distances in it.
void scale_object(Object& object, float scale);

Pose pose_at(const Object& object, double frame, double frames_per_second);

}  // namespace animation
