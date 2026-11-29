# OpenAokHD 1.7

**A native Android port of *Age of Empires II: HD Edition*, running from your own HD data.**

Built on the [OpenAoK](https://github.com/Zaydme/openaok) engine, with the interface and controls rebuilt for Android touch screens and 16:9 / 18:9 phones.

![OpenAokHD 1.7 in game](screenshots/hud-1080.jpg)

## New in 1.7

### DE-style separated HUD

- Dark-glass top bar, selection panel, command panel and control-group panel.
- The whole HUD scales from an 864-height reference on 1080p screens; text, icons, buttons and hit boxes scale with it.
- A 5×3 square command grid fills the right panel.
- Control groups sit between the selection panel and the command panel, in two 4×2 rows.
- The minimap button rail is centred between the minimap well and the selection panel.
- The same layout and full functionality are kept at 864 / 768 / 600 / 1080.
- Drawing rectangles and touch hit boxes share one set of coordinates.

### HD main menu

- The HD wooden-house, banner, shield and parchment main menu.
- Single player, tutorial, history, multiplayer, map editor, options, mod manager and exit.
- Chinese labels and descriptions laid out for the 800×600 logical menu and wider windows.

![HD main menu](screenshots/hd-main-menu.jpg)

## Features

- HD `Data/*.drs` data: graphics, interface, sounds, terrain and strings.
- Official HD AI:
  - the standard AI from `gamedata.drs`;
  - scenario-embedded `.per` scripts;
  - DLC campaign AI compilation and execution;
  - automatic fallback to the standard AI when a scenario has no usable rules.
- Campaigns and DLC campaigns:
  - scenario triggers, objectives, diplomacy and AI Script Goal;
  - DLC scenario descriptions and sketch illustrations;
  - fixes for campaign crashes and the main-menu freeze on exit.
- Touch controls:
  - tap, box select and long press;
  - Shift add/remove from control groups;
  - complete hit areas for commands, groups, top bar, minimap and selection paging.
- Chinese interface and in-game text, with CJK-aware wrapping.

## Building

Requirements: Android SDK, NDK 28, JDK 21 and CMake.

```sh
cd android
./gradlew assembleRelease
```

The app needs a copy of *Age of Empires II: HD Edition* that you own. Convert the data on a PC or Mac:

```sh
python3 android/package.py --hd "<Steam>/steamapps/common/Age2HD"
```

Copy the generated `OpenAoK-data` folder to the device, then choose it in the app and grant access. No game data is included in this repository.

The desktop build still follows upstream OpenAoK:

```sh
./build.sh
cd build && ./OpenAoK
```

## Layout

```text
src/           engine and interface
src/ai/        AI script parser and runtime
src/ecs/       simulation, triggers, units and buildings
src/rendering/ HUD and world renderer
src/screens/   main menu, campaigns and options
tools/         data conversion and checks
docs/          documentation and 1.7 notes
android/       Android project and packaging
third_party/   third-party sources
```

## Version

- Version name: `1.7`
- Version code: `381`
- Release APK: `OpenAokHD-1.7.apk`
- Changelog: [CHANGELOG-1.7.md](CHANGELOG-1.7.md)

## Licence

The code follows the repository's `LICENSE`. Game data, graphics, sounds and text remain the property of Microsoft / Xbox Game Studios; no game data is distributed here.

Not affiliated with, endorsed by or sponsored by Microsoft or Xbox Game Studios.
