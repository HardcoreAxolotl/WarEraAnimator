# War Era Animator: the plan

**Goal:** make War Era content that is fun to watch. Every version must make a new kind of film possible.

Versions are built in this order, because each one uses the systems of those before it.
Current version: **1.5.1** (git tag `v1.5.1`). The details of 1.1 to 1.9 are in [PLAN_V1.md](PLAN_V1.md).

## Phase 1: the systems

| Version | What it builds | Built on | Done |
| --- | --- | --- | --- |
| 1.0 | Map, groups, paths, cameras, battle cards, night, sound files, export | | yes |
| 1.1 Control | Autosave, selecting several things, right click, hotkeys, Ctrl+K, settings | 1.0 | yes |
| 1.2 Ground rules | Vehicles stay on land, at sea or in the air. Landing ships | 1.1 right click | yes |
| 1.3 Time | One list of events, "start after", markers, snapping | 1.1 selection | yes |
| 1.4 Attacks | Region against region, many countries against one, pushed back | 1.1, 1.2, 1.3 | yes |
| 1.5 Military units | Load or create an MU, place it, spawn units from it along paths | 1.2, 1.3, 1.4 | yes |
| 1.6 Battles | Cards that add up real hits, misses, sinking, new units, weather | 1.4, 1.5 | |
| 1.7 Game windows | Chat, announcements, notices, mouse, event cards, MU page | 1.3, 1.5 | |
| 1.8 Sound | Automatic effects, sound waves, voice recording | 1.3, 1.6, 1.7 | |
| 1.9 Finish | Speed, bugs, help, export choices, a new default film | all of it | |

## Phase 2: the content maker

| Version | What it builds | Built on |
| --- | --- | --- |
| 2.0 Fast films | Ready-made scenes, own templates, several scenes in one film, phone and wide | phase 1 |
| 2.1 World History | A period becomes a film of event cards and changing land, for the selected regions | 1.1, 1.3, 1.7 |
| 2.2 Stories | Rise and fall of a country, graphs, weekly recap, real battles as scenes | 1.6, 2.0, 2.1 |
| 2.3 Money and politics | Market, companies, elections, parties, alliances | 1.7, 2.2 |
| 2.4 Player mode: screen | The game's PC and phone layouts, filled in with a key | 1.5, 1.6, 1.7 |
| 2.5 Player mode: pages | MU, battles, market, companies, inventory, profile, country | 2.3, 2.4 |
| 2.6 Player mode: made up | Fake players and MUs, asking for help, level-ups | 2.5 |
| 2.7 Fun | Memes, freeze frames, slow motion, breaking news, "3 hours later" | everything |
| 2.8 Series and sharing | Intros, endings, subtitles, thumbnails, short clips | 2.0, 2.7 |
| 2.9 Huge optimization | Graphics card export, smooth preview, long films, less memory | everything |

## Phase 3: the big ones

The text engine (letter effects, full Hebrew, Lua), then 3D. The text engine waits until the user says so.

## Decided for later versions

- **World History (2.1):** only event cards and changing land. No vehicles, players or MUs. The speed can be set, and the
  length of the film is shown before anything is loaded. The user said 1 hour = 1 minute; a week is then almost 3 hours of
  video, so it was asked whether 1 hour = 1 second was meant. Without an answer it starts at 1 second.
- **Player mode (2.4 to 2.6):** a real player needs a key, a made-up one does not. A key belongs to one player, so of others
  only the public part is shown. PC and phone have different layouts. Every part can be changed, moved and hidden.
  War Era's server gives no chats, notifications or requests for help: those are written by hand.
- **Screenshots still needed before 2.4.** PC and phone: inside a battle, inventory, profile and skills, notifications,
  a country page, the window of a region. Phone only: MU, Market, Battles, Companies, an open chat.
