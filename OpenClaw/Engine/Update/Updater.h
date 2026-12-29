#pragma once

// Options > Check for updates (Captain Claw on the PS Vita): the newest build
// from the project's releases on GitHub, without a computer. How it works:
// UpdateCore.h. Only in builds made with RECLAW_UPDATER.

struct SDL_Renderer;

namespace Updater
{
#if defined(RECLAW_UPDATER)
    inline bool Available() { return true; }
    // On start, before the game opens its files: puts a downloaded update in
    // place and starts the game again.
    void FinishPending();
    // The screens: looking, what was found, downloading.
    void RunMenu(SDL_Renderer* pRenderer);
#else
    inline bool Available() { return false; }
    inline void FinishPending() {}
    inline void RunMenu(SDL_Renderer*) {}
#endif
}
