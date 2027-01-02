/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef SYSTEMHOOK_H
#define SYSTEMHOOK_H

#include <windows.h>

class Screen;

// takes the place of functions of Windows for the modules of the game
namespace systemhook
{
    // returns the library to which this code belongs
    HMODULE getOwnModule();
    // makes the functions of Windows tell the game its own resolution as long as a screen covers the monitor or has a window,
    // where the mouse and the window have another one, without a screen they tell the truth again
    void hookSystem(const Screen* newScreen);
    void unhookSystem(const Screen* oldScreen);
    // after 24.8 days the milliseconds since the start of Windows are negative in a number with a sign, and some games wait for ever then,
    // so the count starts anew for the modules of the game which import this library
    void hookClock();
    // some games with 256 colors take their palette from Windows, which only has one while the monitor has 256 colors as well,
    // so it answers them like such a monitor as long as they have this mode
    void hookPalette(bool enable);
    // moves the mouse to a position in the resolution of the game
    BOOL WINAPI setCursorPos(int x, int y);
    // tells whether the player uses another program beside a game in a window, which must not take the mouse away then
    bool isGameInBackground();
    // keeps the mouse in the area which the game has chosen, whose place on the monitor changes with the window
    void holdCursor();
    // lets the player have the mouse for the frame of the window or gives it back to the game
    void freeCursor(bool frees);
    // Windows hides the arrow of the mouse in all windows of a thread, also over their frames and while the game pauses,
    // so what the game has counted with ShowCursor moves into a counter of its own, in the thread of its window
    void takeCursorCount();
    // tells whether the game wants to have the arrow hidden
    bool isCursorHidden();
}

#endif
