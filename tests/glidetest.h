/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef GLIDETEST_H
#define GLIDETEST_H

#include "test.h"

#define GLIDE_API extern "C" __declspec(dllimport)

struct GrTexInfo
{
    int smallLod, largeLod, aspectRatio, format;
    const void* data;
};

struct GrLfbInfo
{
    int size;
    void* data;
    uint32 stride, format, origin;
};

GLIDE_API void __stdcall grCullMode(int);
GLIDE_API void __stdcall grDepthBufferFunction(int);
GLIDE_API void __stdcall grDepthBufferMode(int);
GLIDE_API void __stdcall grDepthMask(int);
GLIDE_API void __stdcall grGlideInit();
GLIDE_API void __stdcall grGlideShutdown();
GLIDE_API void __stdcall grLfbConstantDepth(uint16);
GLIDE_API int __stdcall grLfbLock(int, int, int, int, int, GrLfbInfo*);
GLIDE_API int __stdcall grLfbReadRegion(int, uint, uint, uint, uint, uint, void*);
GLIDE_API int __stdcall grLfbUnlock(int, int);
GLIDE_API int __stdcall grSstWinOpen(HWND, int, int, int, int, int, int);
GLIDE_API void __stdcall grTexDownloadMipMap(int, uint32, uint, const GrTexInfo*);
GLIDE_API void __stdcall grTexSource(int, uint32, uint, const GrTexInfo*);
GLIDE_API uint32 __stdcall grTexTextureMemRequired(uint, const GrTexInfo*);

constexpr uint32 RED = 0xffff0000, GREEN = 0xff00ff00, BLUE = 0xff0000ff, WHITE = 0xffffffff, BLACK = 0xff000000;

// reads a pixel of the back buffer or of another buffer, 2 is the one with the depths
inline uint16 getPixel(uint x, uint y, int buffer = 1) {
    uint16 pixel = 0;
    check(grLfbReadRegion(buffer, x, y, 1, 1, sizeof(pixel), &pixel), 1);
    return pixel;
}

#endif
