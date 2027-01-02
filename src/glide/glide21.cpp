/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "glide.h"

// the functions which only Glide 2.1 has, a game sets there one by one what it passes to a lock later

GLIDE_API int __stdcall guTexGetCurrentMipMap(int unit);

// a game can ask for a pointer once and keep it for all later frames
struct Pointer
{
    int buffer = -1;
    void* data = nullptr;
};

static Pointer s_lockPointers[2]; // for reading and for writing
static uint s_lockFormat;
static uint s_lockOrigin;
static bool s_lockPipeline;

// takes over what the game has written until now and gives its pointer the current settings
static void lock(uint type)
{
    auto& [buffer, data] = s_lockPointers[type];
    if(buffer < 0)
        return;

    g_voodoo.unlock(type);

    // the depth buffer and its only format belong together, a game may name just one of them
    const bool hasDepth = buffer >= GR_BUFFER_AUXBUFFER || (type == GR_LFB_WRITE_ONLY && s_lockFormat == GR_LFBWRITEMODE_ZA16);
    GrLfbInfo info = {sizeof(info)};
    g_voodoo.lock(type, hasDepth ? GR_BUFFER_AUXBUFFER : buffer, hasDepth ? GR_LFBWRITEMODE_ZA16 : s_lockFormat, s_lockOrigin, s_lockPipeline, &info);
    data = info.data;
}

static void relock(uint type)
{
    if(g_voodoo.isLocked(type))
        lock(type);
}

static void* getPointer(uint type, int buffer)
{
    if(!g_voodoo.isLocked(type) || s_lockPointers[type].buffer != buffer) {
        s_lockPointers[type].buffer = buffer;
        lock(type);
    }

    return s_lockPointers[type].data;
}

GLIDE_API int __stdcall grSstOpen(uint resolution, uint refreshRate, uint colorFormat, uint origin, int, int bufferCount)
{
    s_lockPointers[GR_LFB_READ_ONLY] = s_lockPointers[GR_LFB_WRITE_ONLY] = {};

    // the original library starts with these settings
    s_lockFormat = GR_LFBWRITEMODE_8888;
    s_lockOrigin = origin;
    s_lockPipeline = true;
    return grSstWinOpen(nullptr, resolution, refreshRate, colorFormat, origin, bufferCount, 1);
}

#ifdef _M_IX86
// showed the logo of 3dfx, the later versions pass a place for it and only with 32 bits their name differs
GLIDE_API void __stdcall grSplash()
{
}
#endif

GLIDE_API void __stdcall grSstPassthruMode(uint)
{
    // switched the monitor between the outputs of two graphics cards
}

GLIDE_API void __stdcall grLfbBegin()
{
    // the pixels which the game has written go first, the pointer for reading shows them as well then
    lock(GR_LFB_WRITE_ONLY);
    lock(GR_LFB_READ_ONLY);
}

GLIDE_API void __stdcall grLfbEnd()
{
    // what the game has written becomes visible
    g_voodoo.unlock(GR_LFB_WRITE_ONLY);
    g_voodoo.unlock(GR_LFB_READ_ONLY);
}

GLIDE_API const void* __stdcall grLfbGetReadPtr(uint buffer)
{
    return getPointer(GR_LFB_READ_ONLY, buffer);
}

GLIDE_API void* __stdcall grLfbGetWritePtr(uint buffer)
{
    return getPointer(GR_LFB_WRITE_ONLY, buffer);
}

GLIDE_API void __stdcall grLfbBypassMode(int mode)
{
    s_lockPipeline = mode != 1;
    relock(GR_LFB_WRITE_ONLY);
}

GLIDE_API void __stdcall grLfbOrigin(uint origin)
{
    s_lockOrigin = origin;
    relock(GR_LFB_WRITE_ONLY);
    relock(GR_LFB_READ_ONLY);
}

GLIDE_API void __stdcall grLfbWriteMode(uint format)
{
    s_lockFormat = format;
    relock(GR_LFB_WRITE_ONLY);
}

GLIDE_API int __stdcall grTexGetCurrentMipMap(int unit)
{
    // the name of the function in the versions before 2.1
    return guTexGetCurrentMipMap(unit);
}

GLIDE_API void __stdcall ConvertAndDownloadRLE(int, uint32, int, int, int, int, uint, const uint8*, int, uint, uint, uint, uint, uint, uint, const uint16*)
{
    // the later versions write the name in another way
}
