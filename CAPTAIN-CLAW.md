# Captain Claw for PS Vita

A personal fork of [ReClaw](https://github.com/eHerbaciarz/reclaw-engine) by Herbaciarz, started from version 0.4.1 alpha. The changes are on the `captain-claw` branch. The license is GPL-3.0, as in ReClaw.

## Changes from ReClaw

| Change | Where |
|---|---|
| The app is called "Captain Claw" on the Vita | `platform/vita/CMakeLists.txt` |
| The Vita build uses the pictures in `platform/vita/branding/` when they exist, and ReClaw's own when they do not | `platform/vita/CMakeLists.txt` |
| A script that makes those pictures and can put them in a finished `.vpk` | `scripts/vita_branding.py` |
| Menu text has a shadow from the start (Options > Graphics > Font: Shaded). ReClaw starts with Classic. A font already chosen on the console is kept | `OpenClaw/Engine/UserInterface/GameFont.cpp` |
| The menu over a paused movie follows the same font setting: a shadow with Shaded and ReClaw, none with Classic | `OpenClaw/Engine/Video/Native/MovieMenu.cpp` |
| Options > Check for updates: downloads the newest build from this project's releases and restarts the game | `OpenClaw/Engine/Update/`, `Build_Release/ASSETS/MENU.xml` |
| Quick save and quick load in a level: hold R, then triangle saves and square loads. See below | `OpenClaw/ActorController.cpp`, `OpenClaw/Engine/SaveState/` |
| The main menu is built while the title map is open. ReClaw built it after the map had rolled up, and the closed rolls stood still meanwhile | `OpenClaw/Engine/UserInterface/TitleScroll.cpp` |
| The sword cursor is drawn only once the right stick or the touch screen has been used. ReClaw left it in the top left corner until then | `RECLAW_CURSOR_WHEN_USED` in `OpenClaw/Engine/PortFeatures.h` |
| Only a menu's first page is built with it; the others are built when first opened | `RECLAW_LAZY_MENU` in `OpenClaw/Engine/PortFeatures.h` |
| Subtitle files on the memory card are looked for only where a folder for them exists, not at every new sound | `OpenClaw/Engine/UserInterface/Subtitles.cpp` |
| Fixes for stutter that ReClaw has only on the 3DS and PS3: `reclaw.log` and the saves are written in the background, sounds are decoded faster, ambient sounds do not wait for the audio thread. New here: the sounds and pictures all levels share are loaded with the level | `OpenClaw/Engine/PortFeatures.h` lists the switches |
| GitHub builds only the Vita package from this branch, and publishes each build as a release | `.github/workflows/vita.yml`, `ports.yml`, `switch.yml` |
| Git ignores game data, the pictures and `.vpk` files | `.gitignore` |

The app ID is still `RCLW00001`. It replaces ReClaw on the Vita and uses the same saves in `ux0:data/reclaw/save/`.

## Quick save

There is one quick save. It holds the whole level: Claw, enemies, treasure, score, lives and ammunition. It stays in memory, so it is gone after leaving the level or closing the game. The game's own saves at the checkpoint flags work as before. Saving is refused while Claw is dying, and quick save is off in races, boss modes and custom levels with scripts. Loading works while Claw is dying too: the life is not lost (in ReClaw the old fall went on after the load and took it).

ReClaw's rewind is off on the Vita. It copies the level's state four times a second.

To try the Vita's choices in a computer build, compile with `-DRECLAW_VITA_TEST`.

## What is not in this repository

`CLAW.REZ`, `CLAW.FEC` and the original artwork belong to the game's owners. Use the ones from your own copy, and do not commit them.

## Making the package

Make the pictures once. This needs Python with Pillow, and `claw_art.zip`:

```
python3 scripts/vita_branding.py pictures path/to/claw_art.zip
```

Every push to `captain-claw` that changes the code builds a package on GitHub. Open the Actions tab, choose the newest "Vita" run and download `captain-claw-vita` under Artifacts. The zip holds `captain-claw-build.vpk`, which still has ReClaw's pictures, because the artwork is not in the repository. Put yours in:

```
python3 scripts/vita_branding.py vpk captain-claw-build.vpk captain-claw-vita.vpk
```

This also works with `reclaw-vita.vpk` from ReClaw's releases page, but that one has none of the code changes above.

`docs/PORTY.md` (in Polish) explains how to build the engine.

## Updates on the Vita

Each build is published as a release called `build-<number>`. In the game, Options > Check for updates looks at the newest one, downloads only the files that changed and starts the game again with them. It does not touch the saves, the game data, the icon or the launch page. After changing the icon, the launch page or the name, install the `.vpk` again.

The releases are public. They hold the engine and ReClaw's own files, never `CLAW.REZ` or the pictures from `branding/`.

The game accepts files only from GitHub (it checks the certificate) and only when they match the list in `update.txt`. The replacing is done on the next start. If the Vita is switched off while the program itself is being swapped, install the `.vpk` again.

`tests/update/run.py` tests the downloading and replacing on a computer.

## Getting new versions of ReClaw

```
git fetch upstream
git merge upstream/claw-main
```
