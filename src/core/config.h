/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef CONFIG_H
#define CONFIG_H

#include "types.h"

// settings of the player, they come from rastermancer.ini beside the program of the game
struct Config
{
    bool fullscreen; // cover the whole monitor when the game wants the full screen
    uint scale; // size of the drawn image as a multiple of the resolution of the game, 0 picks the one which fills the full screen
    uint antialiasing; // samples per pixel which smooth the edges, 1 turns it off
    uint anisotropy; // samples per texture which sharpen slanted surfaces, 1 turns it off
    uint brightness; // of the picture in percent, 100 leaves it as the game draws it
    uint maxFps; // most frames per second, a number above the refresh rate of the game replaces that as well, 0 changes nothing
    bool showFps; // show in a corner how many frames per second the game draws
};

extern const Config g_config;

#endif
