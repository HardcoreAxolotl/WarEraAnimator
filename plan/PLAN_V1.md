# Phase 1 in detail: 1.1 to 1.9

Read this file at the start of a version, not the old conversations. Tick a box when it is done and tested.

## How every version is made

1. Read its chapter here, and the files it names.
2. Build it in the order of its boxes. One git commit for each finished box or two.
3. Logic without pictures goes to `src/animation/` and gets a test in `tests/`. Everything is built without warnings.
4. Look at it in the real editor, also with an old project (`load_project` must open every older version).
5. At the end: tick it in `PLAN.md`, write what is different from this plan under **Notes**, and set the tag `v1.x`.

## Rules that never change

- `draw_scene(canvas, assets, scene, frame)`: the same frame is always the same picture. Nothing is remembered or downloaded there.
- Every change of the film goes through `Editor::scene`, so one Ctrl+Z undoes one action, however big it was.
- Things on the board have a fixed size on the map. The UI layer has a fixed size on the screen.
- Looks are copied from the game's screenshots in `refrences/`, not from the example films.
- No real player's name, picture or message goes into the project, the tests or the default film.
- A key stays in the system keyring and only goes to `api2.warera.io`. What was read with one is private until "Show in film".
- `current_version` in `project.cpp` goes up by one when the file changes. New fields have a default that keeps old films as they were.

---

## 1.1 Control

**Goal:** everything that is done often takes one or two actions. Nothing gets lost.

### Autosave
- [x] `src/editor/autosave.cpp`: 20 seconds after a change, write the project to `data_folder/autosave/`, on another thread and
  first to a temporary file. A clean exit removes it. If one is there at the start: a window asks "Open what was not saved?".
- [x] The last 8 projects under Project > Open recent. Saved in `data_folder/settings.json`.

### Selecting several things
- [x] `MapChoice` keeps a list of picks (a country, or one region). Click: only this. **Ctrl+click**: add or remove a region.
  **Ctrl+Shift+click**: a whole country. The last pick is the main one, which the Inspector shows.
- [x] `Editor::others`: the ids of more selected objects and groups besides `selected_object`. Ctrl+click in the preview and
  in Objects. Move, delete, duplicate, copy, hide and lock work on all of them.
- [x] Ctrl+drag draws a box: objects and groups inside it are selected, or regions when there are none.
- [x] The Inspector for several things: how many, and what can be done with all of them.

### Right click
- [x] In the preview: a click without dragging opens a menu, dragging still moves the map.
- [x] A menu for land (owner, capture now, war, peace, alliance, a unit, group or card here, focus), for an object or
  group, and for an empty place (paste, add, whole world).
- [x] With several regions of different countries selected: "X attacks this land". It makes one `Attack` and one `Capture`.
  The clever plan for many countries comes in 1.4 and replaces what is behind the menu.

### Hotkeys and commands
- [x] `src/editor/commands.hpp`: one list of commands (name, key, when it can be used, what it does). Menus, hotkeys, help and
  Ctrl+K all read it, so they can never disagree.
- [x] F: focus on the selection (over the timeline: the whole film). Esc: select nothing. H: hide. L: lock.
  Tab: next object. T, U, G, P, C, B: add a text, unit, group, path, camera, battle card at the mouse.
  Ctrl+C, X, V, A, D. [ and ]: start and end at the playhead.
- [x] Ctrl+K: a search box for all commands, objects, countries and regions.
- [x] Settings > Hotkeys: change every key. It says when a key is already taken.

### Settings
- [x] `settings.json` in `data_folder`: hotkeys, recent projects, preview settings.
- [x] `ViewOptions` (in `render.hpp`, given to `draw_scene`, not a part of the scene): clouds, city lights, trails, smoke, shaking,
  map details, names, damage numbers. Only for the preview, unless "also in the film" is ticked.
- [x] Preview quality (full, half, a third; lower while playing) and frames per second. Presets: Fast, Balanced, Beautiful.
- [x] A small meter in the preview: how long one picture takes.

**Tests:** picks (add, remove, last one), hotkey text to key and back, settings file with nonsense in it, deleting several.
**Done when:** a region can be captured with two clicks, and a killed editor gets its project back.

**Notes (what is different, and what later versions can use):**
- F, W and the search look around with `Editor::free_view`, so the film's camera never changes by accident. "Move the camera here"
  makes it real. Steering the picture without a free view still moves the film's camera, as before.
- `ViewOptions` is in `animation/view_options.hpp`. `leave_out(scene, options)` makes a smaller scene, so `draw_scene` knows nothing
  about it. Smoke belongs to the trails switch.
- Everything for several things is in `actions.cpp`. New commands only need a line in `commands.cpp`.
- 1.4 replaces what `attack_now()` does. The menu in `right_click.cpp` can stay.
- The preview is only drawn again when the scene, the frame or the settings have changed.
- `hidden` and `locked` are in the project file (version 6). Hidden things are not in the exported film either.

---

## 1.2 Ground rules

**Goal:** no truck in the sea and no ship on land, wherever it comes from.

- [x] `World::is_land` is good to an eighth of a degree. For places close to a coast, ask the real shape of the region.
- [x] `animation/ground.hpp`: `can_stand(domain, place)` for the whole unit, not only its middle. The one rule that all use.
- [x] Single units, units placed by hand, keys and drawn paths are checked. `problems(scene)` gives a list: what, where, which frame.
- [x] While dragging: a bad place is red, and on release the unit goes to the nearest good place.
- [x] A path shows its bad parts in red. "Fix the path" puts new points around them with `find_way`.
- [x] No way at all: vehicles stop at the shore and the Inspector says why. Never through the sea.
- [x] Lakes and narrow water: small gaps may be crossed by a bridge (setting per group: "May cross small water").
- [x] Landing ship: a new unit. A land group whose way crosses the sea can "go by ship": drive to the coast, sail, unload.
- [x] `allow_anywhere` on objects and groups, for jokes. Older projects get it for what is already wrong, so they look the same.

**Tests:** places near coasts, islands, a path over a bay, no way, landing. All with a small made-up map.
**Done when:** `problems()` is empty for the default film, and dragging a tank into the sea is impossible without the switch.

**Also in this version (asked for along the way):**
- [x] The Settings window cannot be docked any more.
- [x] "Report an issue" in the menu bar (F8): the words, a picture of the editor and a copy of the project in `issues/` of the
  data folder. A button opens GitHub's page for a new issue with only the words in it.
- [x] A loaded world brings its battles as cards, with their real rounds, points and damage (World > What the map shows > Battle cards).

**Notes (what is different, and what later versions can use):**
- The rules are in `animation/rules.hpp`, not in `ground.hpp`: `can_stand`, `nearest_stand`, `problems`, `fix_path`, `allow`.
- `World::is_land` now has squares of 1/32 of a degree, made from the exact shapes. That is quick enough to ask everywhere.
- A rock or a puddle that is smaller than the unit is not a problem.
- `March` can have a voyage: one March to the coast, one for the ships, one from the beach on. `ships()`, `ship_at()` and `is_carried()`
  tell 1.5 and 1.6 what is at sea. A group that may sail does so when the way over land is more than 3.5 times as far.
- `keep_on_ground(editor, id)` after anything that moves a unit: it is put on good ground when the mouse is up.
- A path is not moved while it is dragged, because other things may follow it too. It turns red, and "Fix the path" repairs it.
- Projects are version 7. In older ones `allow()` marks what was wrong. A group that had "Drive around water" switched off may now
  be anywhere, so its units no longer move to the shore at the goal.
- World files are version 4: with the numbers of the battles. Older ones have none, so they show marks and a hint but no cards.

---

## 1.3 Time

**Goal:** move one thing, and everything that belongs to it moves too.

- [x] `animation/events.hpp`: `events_of(scene)` gives everything that happens, with its frame, place, countries and what made it:
  wars, attacks, captures, shots, losses, arrivals, explosions, starts and ends of objects, markers. Never saved, always worked out.
- [x] `Marker{name, frame, color}` in the scene. M sets one at the playhead. They are shown above the timeline.
- [x] `Link`: "starts 0.5 s after [the end of that]". `settle_links(scene)` writes the frames after every change, so drawing
  does not know about links. Circles are refused with a message.
- [x] Linked things show a small chain in the timeline. Dragging one changes its distance.
- [x] Snapping to markers, events and other ends. "Insert time here" and "Take time away" for the whole film.
- [x] Notices (`announcements.cpp`) and shaking (`shake.cpp`) read `events_of`, so all times come from one place.

**Tests:** chains of links, circles, removing what was linked to, inserting time, events of the default film.
**Done when:** moving the war declaration of the default film moves the attack, its card and its sound.

**Notes (what is different, and what later versions can use):**
- Everything with a time has an id now, from the same `next_id`: captures, relations, attacks, sounds, camera keys and markers too.
  `give_ids(scene)` gives them. Code that makes such a thing does not have to: `settle_links` does it before the next picture.
- `animation/links.hpp`: a `Thing` is an id and a part (the whole, its fight, its travel). A `Link` says how many frames after another
  one it starts. Moving a linked thing yourself only changes its distance. 1.4 can link what one attack makes with `link()`.
- `settle_links(scene, before)` compares with `Editor::settled`. Code that moves everything itself (inserting time, undo, opening)
  sets `settled = scene` after it.
- `all_frames(scene)` lists every frame in a film. New things with a time belong in there, in `span_of` and in `start_of`.
- `events_of(scene, only(...), can_fire)`: no places are in it, only the region or the id. Shots need `can_fire`. 1.8 can hang sounds on it.
- Things that are in the timeline but not in the Inspector (captures, wars, attacks, sounds, markers) show their link in the Easing window.
- Projects are version 8.

**1.3.1 (issues #1 and #2 on GitHub):**
- [x] Selected countries can always be seen: a tint and a border, also with Guides off and when the camera is inside a country.
  It is drawn by `draw_map_choice`, after the film's picture, so it is never in an exported film.
- [x] The preview says so when "Paint regions" is on, because then a click does not select. Escape or Stop ends it.
- [x] Settings > Sizes: how big new things are, for every kind, on the map and on the screen. `sizes.cpp` is the only place that
  knows the size of a new thing. "Make new ones this big" in the Inspector, and one button to resize a whole film.
- [x] The default film shows what is new since 1.2: a landing with ships, markers and links. Every version from now on adds its
  own features to it (`demo_scene.cpp`), and `problems()` stays empty for it.

---

## 1.4 Attacks

**Goal:** a whole war with a few clicks.

- [x] `animation/attack_plan.hpp`: `plan_attack(world, attackers, targets, settings)`. A pure function: owners in, a list of captures
  with frames out. The land spreads from the border, over neighbors and sea links.
- [x] Many against one: every region goes to the attacker with the shortest way to it. Not enough land for all: those with the
  longest border take part, until nothing is left. The capital falls last.
- [x] Settings: how long, how much of the land (a part or all), order (from the border, big first, random but fixed),
  with tanks, ships, jets, cards.
- [x] Region against region: one attack arc, one capture, from the shared border or over the sea.
- [x] Pushed back: `Capture::pushed_back`. The color floods in and goes out again. Also "taken back later".
- [x] An attack is one thing in the scene (`Campaign`, with an id): its captures, groups and cards can be changed, moved and removed together.
- [x] A window before it is made: a small list of what will happen and a preview of the colors on the map.

- [x] The cards that come with a loaded world can be changed (they were only drawn before): click one and "Change this card",
  double-click it, or "Make the cards in the picture my own" in the World window. `MapLayer::own_cards` hides the drawn one.
- [x] The default film shows an attack that is pushed back: Algeria against Fezzan.

How it is built: `animation/attack_plan.cpp` decides who takes what and when, and `editor/attacks.cpp` makes the captures, tanks,
ships, jets and cards. All of them are linked to the campaign (1.3), so moving it moves everything. Project files are version 9 now.

**Tests:** two countries, five against one, not enough land, islands, a country without a border, the same seed twice.
**Done when:** Ctrl+click on three countries, right click on a fourth, and a believable war plays.

**1.4.1:** big numbers are written as 4.125M everywhere, with letters far above T: Qa, Qi, Sx, Sp, Oc, No, Dc. `ui::big_number` is the
field for them: drag it, or type "3T". `read_number` and `exact_number` are in `animation/battle.cpp`.

**1.4.2:** every battle card has an end result for each side and a graph of how the damage gets there. The lines are `defender_flow` and
`attacker_flow` in `BattleCard` (`animation/battle_flow.cpp`), the graph is in `editor/battle_flow.cpp`. With a graph, the rounds keep
their points and get their damage from the lines. Without one, everything is as before. Project files are version 10 now.

---

## 1.5 Military units

**Goal:** an MU is a thing on the board that armies come out of.

- [x] `MilitaryUnit{name, picture, country, members, commanders, managers, levels of the buildings, type, announcement}`. In the
  scene, so that a project works without the internet.
- [x] Load: a search with filters (country, name, a member, size, level, damage). `mu.getManyPaginated` takes `search` and `memberId`; the
  rest is filtered here. Members are read in batches of 20. Choosing a player offers their own MU with everyone in it.
- [x] Create: everything by hand, with a button for made-up members.
- [x] `Shape::base`: drawn in `base_art.hpp`, with the picture, name and flag. It grows with the levels of its buildings.
- [x] **A path that begins at a base** (`Path::from_base`): whatever moves on it comes out of the base. Before its turn a unit is
  not there at all. It drives out of the gate, small and faded for the first part. Moving the base moves the start of the path.
- [x] A path that ends at a base: units drive in and are gone.
- [x] Right click on a base > Send units: what, how many, and a click for where to. Waves: "5 tanks, every 3 seconds, 4 times".
- [x] Several paths from one base. Ships only from a base at the coast. Units get the country's color and flag.
- [x] Attacks (1.4) can start from a base.

**As it was built:** managers and the owner count as commanders ("Leads"). The server cannot filter by country, so the whole list (more
than 2000 units) is read once and filtered here (`warera/units.hpp`). Whoever has not come out yet stands in a column that begins in the
base and goes back from there; `March::shown()` says who can be seen. Waves are holes in that column. `connect_bases()` keeps the ends of
paths and groups at their bases. One base can send at most 60 units at once.

**1.5.1:** members ride units: `Group::riders` and `Object::rider`, drawn by `rider_art.hpp` with their picture, and their name if wanted.
`seat_members()` fills a group, first with those who ride nothing else.

**Tests:** nobody is seen before their turn, nobody drives through another at the gate, waves, moving the base, the filters.
**Done when:** a base, one path and one wave take less than ten seconds to make.

---

## 1.6 Battles

**Goal:** what the card says is what the map shows.

- [ ] `Shot` becomes a public list (`shots_of(scene, group)`): when, from whom, at whom, hit or miss, how much. All from the seed.
- [ ] A card can be linked to groups: its damage is the sum of their hits, scaled to a wanted total. The line flashes on a hit.
- [ ] Aim where the target will be. A miss splashes in the sea or bursts on land. Numbers that would overlap move aside.
- [ ] Ships sink in 2.6 seconds: they turn, shrink, fade, with rings. The last shot gets a bigger number.
- [ ] Health bars above units (off by default).
- [ ] New units in `units.hpp`: artillery, submarine, drone, infantry, bomber, aircraft carrier. Each with its own way to shoot.
- [ ] Weather over the map: rain, snow, fog, sandstorm. Per region or everywhere, with a start and an end.
- [ ] The winner: a flag that pops up in the region, and confetti.

**Tests:** the sum of the hits is the number on the card at every frame, no shots from the dead, misses.
**Done when:** the card of the default film gets its numbers from its tanks.

---

## 1.7 Game windows

**Goal:** the game's own windows, exactly like in the screenshots. Phase 2 is built from these pieces.

- [ ] `src/game_ui.hpp`: the pieces all windows use: panel, title, button, tab, bar, badge, round picture, level, number with an icon.
  Colors and sizes are measured in `refrences/16` to `20` and `13` to `15`.
- [ ] Simple right-to-left text for these windows: direction per message, numbers and names keep their order. This is not the
  text engine. It needs a font with Hebrew letters (Noto Sans Hebrew, OFL).
- [ ] **Chat:** `Chat{tabs}`, `Message{at, who, text, hearts, quote, picture, announcement}`, `Typing{from, until, text, send}`.
  Global, country, MU and private. New ones push the old ones up. Tabs change at a time, red dots for unread ones.
- [ ] Write it as text: `Name: message`, `(wait 2)`, `Name types: ...`, `Name deletes`, `♥ 31`. The times follow from the length.
- [ ] People of a film: a list with name, picture, country and level, used by chat, cards and later by player mode.
- [ ] Announcement: in the chat (gold frame), and in the middle over a dark picture with CLOSE.
- [ ] Notices with an icon, two flags and a line of text, for every event of 1.3. The bell counts them.
- [ ] Event cards for 2.1: war, peace, battle, land, alliance, pact, revolt, president, bankruptcy, resource.
- [ ] The mouse: an object with places and clicks. Buttons know when they are clicked.
- [ ] The MU page: banner, members, rankings, buildings, help bars that fill, announcement, recruitment.
- [ ] Bars and stock that count up when a group arrives.

**Tests:** how high the messages are at a frame, letters while typing (Hebrew too), text to chat, the order of mixed lines.
**Done when:** a private chat can be written as text in one minute and looks like the game.

---

## 1.8 Sound

**Goal:** a film sounds right without searching for a single file.

- [ ] `animation/synth.hpp`: shots, explosions, engines, jets, splashes, whoosh, chat clicks, made from formulas. Always the same.
- [ ] Automatic sound: `sounds_of(events_of(scene))`. Left and right from the place in the picture, quieter when far away,
  and not more than 12 at once. A slider for each kind, and off for older projects.
- [ ] The wave of each sound in the timeline. Trim it by its ends, cut it at the playhead.
- [ ] Record a voice with SDL's microphone, straight to the playhead. Saved next to the project.
- [ ] Find the beat of the music: markers on it, and snapping to them.
- [ ] Music that gets quieter for explosions too. Volume over time with keys.

**Tests:** the same samples however the film is cut, the beat of a made-up song, no sound from outside the film.
**Done when:** the default film sounds complete with only its music as a file.

---

## 1.9 Finish

**Goal:** phase 1 is something you would give to a friend.

- [ ] Measure: preview and export of the default film, 100 units, 800 captures, and a 10 minute film. Write the numbers down here.
  Fix whatever is slowest. (The big rebuild is 2.9.)
- [ ] The still parts of the map are drawn once and used again until the camera or an owner changes.
- [ ] Export: quality, a part of the film, a small file for chat apps, one frame as PNG, a picture without a background.
- [ ] Go through every window with an empty project, a big one, and at 80% and 200% text size.
- [ ] Every older project version is opened by a test, from files in `tests/projects/`.
- [ ] Help: a first-steps tour of one minute, and a page about every kind of object.
- [ ] A new default film that uses attacks, an MU, a chat and automatic sound.
- [ ] README: how to build it, what it can do, licences.

**Done when:** no known bugs, and a new film of 30 seconds takes less than ten minutes to make.

---

## Notes

What turned out different from the plan, by version.
