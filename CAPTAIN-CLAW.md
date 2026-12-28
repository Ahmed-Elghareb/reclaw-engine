# Captain Claw for PS Vita

A personal fork of [ReClaw](https://github.com/eHerbaciarz/reclaw-engine) by Herbaciarz, started from version 0.4.1 alpha. The changes are on the `captain-claw` branch. The license is GPL-3.0, as in ReClaw.

## Changes from ReClaw

| Change | Where |
|---|---|
| The app is called "Captain Claw" on the Vita | `platform/vita/CMakeLists.txt` |
| The Vita build uses the pictures in `platform/vita/branding/` when they exist, and ReClaw's own when they do not | `platform/vita/CMakeLists.txt` |
| A script that makes those pictures and can put them in a finished `.vpk` | `scripts/vita_branding.py` |
| Git ignores game data, the pictures and `.vpk` files | `.gitignore` |

The app ID is still `RCLW00001`. It replaces ReClaw on the Vita and uses the same saves in `ux0:data/reclaw/save/`.

## What is not in this repository

`CLAW.REZ`, `CLAW.FEC` and the original artwork belong to the game's owners. Use the ones from your own copy, and do not commit them.

## Making the package

Make the pictures once. This needs Python with Pillow, and `claw_art.zip`:

```
python3 scripts/vita_branding.py pictures path/to/claw_art.zip
```

Then put them in a ReClaw package, from the releases page or from your own build:

```
python3 scripts/vita_branding.py vpk reclaw-vita.vpk captain-claw-vita.vpk
```

`docs/PORTY.md` (in Polish) explains how to build the engine.

## Getting new versions of ReClaw

```
git fetch upstream
git merge upstream/claw-main
```
