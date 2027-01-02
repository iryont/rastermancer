/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef TEXTUREFILE_H
#define TEXTUREFILE_H

#include "texturememory.h"

// describes a .3df file, which the tools of 3dfx make out of a picture
struct Gu3dfInfo
{
    uint32 width, height;
    int smallLod, largeLod;
    int aspectRatio;
    int format;
    // the format decides which of the tables is used
    union
    {
        GuNccTable nccTable;
        uint32 palette[256];
    };
    void* data;
    uint32 size;
};

namespace texturefile
{
    // fills in the description with the sizes and the aspect ratio as logarithms,
    // the levels only get read when the game has provided the memory for them
    bool read(const char* path, Gu3dfInfo* info, bool readLevels);
}

#endif
