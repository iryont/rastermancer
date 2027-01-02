/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "glidetest.h"

#include <array>

// Glide 2.1 shares everything with Glide 2 but the way to the frame buffer

GLIDE_API void __stdcall grBufferClear(uint32, uint8, uint16);
GLIDE_API void __stdcall grClipWindow(uint, uint, uint, uint);
GLIDE_API void __stdcall grLfbBegin();
GLIDE_API void __stdcall grLfbBypassMode(int);
GLIDE_API void __stdcall grLfbEnd();
GLIDE_API const uint16* __stdcall grLfbGetReadPtr(uint);
GLIDE_API uint16* __stdcall grLfbGetWritePtr(uint);
GLIDE_API void __stdcall grLfbOrigin(uint);
GLIDE_API void __stdcall grLfbWriteColorFormat(uint);
GLIDE_API void __stdcall grLfbWriteMode(uint);
GLIDE_API void __stdcall grSplash();
GLIDE_API int __stdcall grSstOpen(uint, uint, uint, uint, int, int);
GLIDE_API int __stdcall grTexGetCurrentMipMap(int);
GLIDE_API void __stdcall guFbReadRegion(int, int, int, int, void*, int);
GLIDE_API void __stdcall guFbWriteRegion(int, int, int, int, const void*, int);

// draws a pixel of the back buffer, whose lines are always 1024 pixels apart
static void setPixel(uint x, uint y, uint16 color)
{
    grLfbBegin();
    grLfbGetWritePtr(1)[y * 1024 + x] = color;
    grLfbEnd();
}

int main(int argc, char** argv)
{
    // the library uses the active window
    SetActiveWindow(setUp(argc, argv));
    grGlideInit();
    check(grSstOpen(7, 0, 0, 0, 0, 2), 1);
    grSplash();
    check(grTexGetCurrentMipMap(0), -1);
    grLfbWriteMode(0);
    grLfbBypassMode(1);
    grBufferClear(BLUE, 0, 0);
    setPixel(5, 6, 0xf800);
    check(getPixel(5, 6), 0xf800);
    check(getPixel(6, 6), 0x001f);
    grLfbBegin();
    check(grLfbGetReadPtr(1)[6 * 1024 + 5], 0xf800);
    grLfbEnd();

    const std::array<uint16, 4> pixels = {0xf800, 0x07e0, 0x001f, 0xffff};
    std::array<uint16, 4> copies = {};
    guFbWriteRegion(100, 200, 2, 2, pixels.data(), 4);
    guFbReadRegion(100, 200, 2, 2, copies.data(), 4);
    check(copies == pixels, true);

    // the first line can also be the lowest one
    grLfbOrigin(1);
    setPixel(7, 0, 0x07e0);
    grLfbOrigin(0);
    check(getPixel(7, 479), 0x07e0);

    // the pixels can have another format and go through the pipeline of the card
    grLfbWriteMode(1);
    grLfbBypassMode(0);
    setPixel(8, 0, 0x7c00);
    check(getPixel(8, 0), 0xf800);

    // a game can keep its pointer and only tells when it begins and ends, what it sets in between counts for the next pixels
    grLfbWriteMode(0);
    grLfbBegin();
    uint16* const back = grLfbGetWritePtr(1);
    back[9] = 0xf800;
    grLfbWriteMode(1);
    back[10] = 0x7c00;
    grLfbEnd();
    grLfbBegin();
    back[11] = 0x03e0;
    grLfbEnd();
    check(getPixel(9, 0), 0xf800);
    check(getPixel(10, 0), 0xf800);
    check(getPixel(11, 0), 0x07e0);
    grLfbWriteMode(0);
    grLfbBegin();
    back[15] = 0xf800;
    grLfbWriteColorFormat(1);
    back[9] = 0xf800;
    grLfbWriteColorFormat(0);
    grLfbEnd();
    check(getPixel(15, 0), 0xf800);
    check(getPixel(9, 0), 0x001f);
    grLfbWriteMode(1);

    // a region goes through the pointer as well, so it has the same format and covers only what was written before
    const std::array<uint16, 3> reds = {0x7c00, 0x7c00, 0x7c00};
    grLfbBegin();
    back[20] = back[21] = 0x03e0;
    guFbWriteRegion(20, 0, 3, 1, reds.data(), 6);
    back[21] = 0x001f;
    grLfbGetReadPtr(0);
    std::array<uint16, 4> front = {1, 1, 1, 1};
    guFbReadRegion(100, 200, 2, 2, front.data(), 4);
    grLfbEnd();
    check(getPixel(20, 0), 0xf800);
    check(getPixel(21, 0), 0x001f);
    check(getPixel(22, 0), 0xf800);
    check(front == std::array<uint16, 4>(), true);

    // both pointers show the same image, so what was written through one is read through the other when the game begins anew or turns the image
    grLfbBegin();
    const uint16* const shown = grLfbGetReadPtr(1);
    back[30] = 0x03e0;
    grLfbBegin();
    check(shown[30], 0x07e0);
    back[31] = 0x03e0;
    grLfbOrigin(1);
    check(shown[479 * 1024 + 31], 0x07e0);
    grLfbOrigin(0);
    grLfbEnd();

    // also when the game only asks for the pointer for reading after it has written, and it can still put back what was there before
    grLfbBegin();
    grLfbGetReadPtr(0);
    const uint16 below = back[32];
    back[32] = 0x03e0;
    check(grLfbGetReadPtr(1)[32], 0x07e0);
    back[32] = below;
    grLfbEnd();
    check(getPixel(32, 0), 0x001f);

    // the depth buffer has a single format, so naming one of them is enough
    grLfbBypassMode(1);
    grLfbBegin();
    grLfbGetWritePtr(2)[12] = 0x1234;
    grLfbEnd();
    check(getPixel(12, 0, 2), 0x1234);
    grLfbWriteMode(15);
    setPixel(13, 0, 0x5678);
    check(getPixel(13, 0, 2), 0x5678);

    // every window begins with 32 bits for a pixel, its own first line and the pipeline of the card, which knows the clip window
    check(grSstOpen(7, 0, 0, 1, 0, 2), 1);
    grBufferClear(BLUE, 0, 0);
    grClipWindow(0, 0, 15, 480);
    grLfbBegin();
    auto* const wide = reinterpret_cast<uint32*>(grLfbGetWritePtr(1));
    wide[14] = wide[15] = RED;
    grLfbEnd();
    check(getPixel(14, 479), 0xf800);
    check(getPixel(15, 479), 0x001f);
    grGlideShutdown();
    return g_failures;
}
