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
| GitHub builds only the Vita package from this branch | `.github/workflows/vita.yml`, `ports.yml`, `switch.yml` |
| Git ignores game data, the pictures and `.vpk` files | `.gitignore` |

The app ID is still `RCLW00001`. It replaces ReClaw on the Vita and uses the same saves in `ux0:data/reclaw/save/`.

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

## Getting new versions of ReClaw

```
git fetch upstream
git merge upstream/claw-main
```
