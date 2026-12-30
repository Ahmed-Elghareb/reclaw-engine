#pragma once

// The original game's title screen: a parchment map with the "Captain Claw"
// title (STATES/ATTRACT/SCREENS/TITLE.PCX) unrolls from the middle to both
// sides, stays for a moment, rolls up again and the main menu appears.
//
// The rolls are drawn procedurally from the paper texture of the original
// (STATES/ROLLER/SCREENS/PAPER.PCX) with cylinder shading; sounds are the
// original UNROLL / TITLE / ROLLUP effects. Everything comes from the game's
// own data - if any of it is missing the screen is simply skipped.
//
// Blocking; A skips to the rolled-up phase, B / + skips it entirely.

#include <functional>

struct SDL_Renderer;

namespace TitleScroll
{
    // whileOpen: slow work (building the menu), done once while the open map
    // stands still on the screen, so nothing stops between the map rolling up
    // and the menu unrolling. Not called when the title is not shown.
    void Play(SDL_Renderer* pRenderer, std::function<void()> whileOpen = nullptr);

    // The main menu unrolling after the title (drawn over each frame of the
    // menu until it is open; UNROLL sound).
    void StartMenuUnroll();
    void RenderMenuUnroll(SDL_Renderer* pRenderer);
}
