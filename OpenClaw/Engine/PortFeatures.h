#pragma once
// RECLAW_VITA_TEST: a PC build with the PS Vita's choices below, for trying them.
#if defined(__vita__) || defined(RECLAW_VITA_TEST)
#define RECLAW_LIKE_VITA 1
#endif
// ReClaw: what each console port turns on, in one place (instead of the same
// list of platforms repeated through the engine). Included by SharedDefines.h.

// Actors that only animate or wait to be touched (scenery, pickups) are not
// updated, and their physics bodies switched off, when far from the screen.
#if defined(__vita__) || defined(__3DS__) || defined(__PSL1GHT__) || defined(RECLAW_PS2) || defined(RECLAW_PSP) || defined(RECLAW_WII)
#define RECLAW_PAUSE_FAR_SCENERY 1
#endif

// Ordinary enemies far from the screen wait too (bodies switched off); the
// "far" margin is half a screen instead of a whole one (the CPU is the limit).
#if defined(__3DS__) || defined(__PSL1GHT__) || defined(RECLAW_PS2) || defined(RECLAW_PSP) || defined(RECLAW_WII)
#define RECLAW_PAUSE_FAR_ENEMIES 1
#endif

// Own WAV decoder (SDL's resampler took 15-225 ms a sound on these CPUs),
// decoded sizes estimated from the header, slow file loads logged. PS2 too:
// SDL_mixer kept a buffer 4x the WAV for every 8-bit sound (twice the PCM).
#if defined(RECLAW_LIKE_VITA) || defined(__3DS__) || defined(__PSL1GHT__) || defined(RECLAW_PS2) || defined(RECLAW_PSP) || defined(RECLAW_WII)
#define RECLAW_FAST_WAV 1
#endif

// reclaw.log and the saves are written to the memory card by threads of their
// own: the game stood still for every line and at every checkpoint flag.
#if defined(RECLAW_LIKE_VITA) || defined(__3DS__)
#define RECLAW_ASYNC_FILES 1
#endif

// Ambient sounds get quieter with the distance through their channel's volume,
// not SDL_mixer's distance effect (that one waits for the audio thread).
#if defined(RECLAW_LIKE_VITA) || defined(__3DS__) || defined(__PSL1GHT__)
#define RECLAW_AMBIENT_BY_VOLUME 1
#endif

// The sounds and pictures every level shares (Claw's, treasure, explosions) are
// read with the level, not from the memory card when first needed (~5 MB).
#if defined(RECLAW_LIKE_VITA)
#define RECLAW_PRELOAD_SHARED 1
#endif

// Quick save and quick load are on for everyone. There is no L2 / R2: hold R and
// press triangle (save) or square (load). No rewind: it copies the whole level's
// state four times a second.
#if defined(RECLAW_LIKE_VITA)
#define RECLAW_QUICK_SAVE_COMBO 1
#endif

// The sword cursor is not drawn before the right stick or the touch screen is used:
// it lay in the top left corner until then. (The stick starts it in the middle.)
#if defined(RECLAW_LIKE_VITA) || defined(__ANDROID__)
#define RECLAW_CURSOR_WHEN_USED 1
#endif

// Only a menu's first page is built with it, the others when they are opened. On
// the Vita the title map stood still for 4.8 s, 1.7 s of it for the language page.
// (RECLAW_LOWMEM also drops them again when they are left; here they are kept)
#if defined(RECLAW_LIKE_VITA) || defined(RECLAW_LOWMEM)
#define RECLAW_LAZY_MENU 1
#endif

// Box2D with its recommended solver iterations (8 / 3 instead of 10 / 8).
#if defined(__vita__) || defined(__3DS__) || defined(__PSL1GHT__) || defined(RECLAW_PS2) || defined(RECLAW_PSP) || defined(RECLAW_WII)
#define RECLAW_LIGHT_PHYSICS 1
#endif

// Smoothing and view zoom through SDL's own (GPU) renderer; the 3DS and PS3
// do them in their GPU layers (RECLAW_GPU). Not on PS2, Dreamcast and Wii:
// the level is 1:1 there (448 / 480 rows) and more of it would cost speed.
#if defined(__SWITCH__) || defined(__vita__) || defined(__WIIU__) || defined(__PS4__)
#define RECLAW_SDL_SMOOTH 1
#define RECLAW_SDL_VIEW_ZOOM 1
#endif
// Steam Deck, PortMaster handhelds, PlayStation Classic: the same as on the
// consoles (always full screen: no fullscreen switch, no resolutions).
#if defined(OPENCLAW_STEAMDECK) || defined(OPENCLAW_PORTMASTER)
#define RECLAW_LINUX_HANDHELD 1
#define RECLAW_SDL_SMOOTH 1
#define RECLAW_SDL_VIEW_ZOOM 1
#endif
// PSP: the view zoom only (the screen shows 272 of the level's 480 rows, at
// 70 % 388). At the normal view the level is 1:1, so there is nothing to
// smooth; zoomed out the pictures are sampled smoothly by themselves (plain
// sampling would drop whole rows of pixels).
#if defined(RECLAW_PSP)
#define RECLAW_SDL_VIEW_ZOOM 1
#define RECLAW_SMOOTH_WHEN_ZOOMED 1
#endif
// PS2, Dreamcast, Wii: a 4:3 picture already, no 4:3 / widescreen choice.
#if defined(RECLAW_PS2) || defined(RECLAW_DREAMCAST) || defined(RECLAW_WII)
#define RECLAW_ONLY_43 1
#endif
// PC (Windows, Linux, macOS): smoothing (off by default - sharp pixels as in
// the original) and the view zoom, also on the + / - keys like the original's
// play area.
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__) && \
    (defined(_WIN32) || defined(__linux__) || defined(__APPLE__)) && !defined(RECLAW_SDL_SMOOTH)
#define RECLAW_SDL_SMOOTH 1
#define RECLAW_SDL_SMOOTH_DEFAULT_OFF 1
#define RECLAW_SDL_VIEW_ZOOM 1
#define RECLAW_VIEW_ZOOM_KEYS 1
// Options > Graphics > fullscreen on / off (the browser has its own)
#define RECLAW_DESKTOP_FULLSCREEN 1
#endif
// Android: the on-screen controls (TouchPad), and the view zoom as on PC: in
// Options > Graphics, on + / - of a keyboard and on two on-screen buttons. On
// a phone's small screen also closer than the original's view (120, 140 %).
// Smoothing as on the Switch. (RECLAW_TOUCH_TEST: the same on a PC, for trying.)
#if defined(__ANDROID__) || defined(RECLAW_TOUCH_TEST)
#define RECLAW_TOUCH_UI 1
#define RECLAW_VIEW_ZOOM_CLOSER 1
#ifndef RECLAW_SDL_VIEW_ZOOM
#define RECLAW_SDL_SMOOTH 1
#define RECLAW_SDL_VIEW_ZOOM 1
#define RECLAW_VIEW_ZOOM_KEYS 1
#endif
#endif
