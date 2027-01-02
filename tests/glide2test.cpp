/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "glidetest.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <limits>
#include <thread>

struct GrVertex
{
    struct Unit
    {
        float sow, tow, oow;
    };

    float x, y, z;
    float red, green, blue;
    float ooz, alpha, oow;
    Unit units[2];
};

GLIDE_API void __stdcall grAlphaBlendFunction(int, int, int, int);
GLIDE_API void __stdcall grAlphaTestFunction(int);
GLIDE_API void __stdcall grAlphaTestReferenceValue(uint8);
GLIDE_API void __stdcall grBufferClear(uint32, uint8, uint16);
GLIDE_API int __stdcall grBufferNumPending();
GLIDE_API void __stdcall grBufferSwap(int);
GLIDE_API void __stdcall grChromakeyMode(int);
GLIDE_API void __stdcall grChromakeyValue(uint32);
GLIDE_API void __stdcall grClipWindow(uint, uint, uint, uint);
GLIDE_API void __stdcall grColorMask(int, int);
GLIDE_API void __stdcall grConstantColorValue(uint32);
GLIDE_API void __stdcall grConstantColorValue4(float, float, float, float);
GLIDE_API void __stdcall grDepthBiasLevel(int16);
GLIDE_API void __stdcall grDisableAllEffects();
GLIDE_API void __stdcall grDrawLine(const GrVertex*, const GrVertex*);
GLIDE_API void __stdcall grDrawPoint(const GrVertex*);
GLIDE_API void __stdcall grDrawPolygonVertexList(int, const GrVertex*);
GLIDE_API void __stdcall grDrawTriangle(const GrVertex*, const GrVertex*, const GrVertex*);
GLIDE_API void __stdcall grFogColorValue(uint32);
GLIDE_API void __stdcall grFogMode(int);
GLIDE_API void __stdcall grFogTable(const uint8*);
GLIDE_API void __stdcall grGlideGetState(void*);
GLIDE_API void __stdcall grGlideGetVersion(char*);
GLIDE_API void __stdcall grGlideSetState(const void*);
GLIDE_API void __stdcall grHints(int, uint32);
GLIDE_API void __stdcall grLfbConstantAlpha(uint8);
GLIDE_API void __stdcall grLfbWriteColorFormat(int);
GLIDE_API int __stdcall grLfbWriteRegion(int, uint, uint, int, uint, uint, int, const void*);
GLIDE_API void __stdcall grRenderBuffer(int);
GLIDE_API void __stdcall grSstOrigin(int);
GLIDE_API void __stdcall grSstIdle();
GLIDE_API int __stdcall grSstQueryBoards(int*);
GLIDE_API int __stdcall grSstQueryHardware(int*);
GLIDE_API uint __stdcall grSstScreenHeight();
GLIDE_API uint __stdcall grSstScreenWidth();
GLIDE_API uint32 __stdcall grSstStatus();
GLIDE_API void __stdcall grSstWinClose();
GLIDE_API uint32 __stdcall grTexCalcMemRequired(int, int, int, int);
GLIDE_API void __stdcall grTexClampMode(int, int, int);
GLIDE_API void __stdcall grTexCombine(int, int, int, int, int, int, int);
GLIDE_API void __stdcall grTexCombineFunction(int, int);
GLIDE_API void __stdcall grTexDetailControl(int, int, uint8, float);
GLIDE_API void __stdcall grTexDownloadMipMapLevel(int, uint32, int, int, int, int, uint, const void*);
GLIDE_API void __stdcall grTexDownloadMipMapLevelPartial(int, uint32, int, int, int, int, uint, const void*, int, int);
GLIDE_API void __stdcall grTexDownloadTable(int, int, const void*);
GLIDE_API void __stdcall grTexDownloadTablePartial(int, int, const void*, int, int);
GLIDE_API void __stdcall grTexFilterMode(int, int, int);
GLIDE_API void __stdcall grTexLodBiasValue(int, float);
GLIDE_API void __stdcall grTexMipMapMode(int, int, int);
GLIDE_API uint32 __stdcall grTexMaxAddress(int);
GLIDE_API uint32 __stdcall grTexMinAddress(int);
GLIDE_API void __stdcall grTexMultibase(int, int);
GLIDE_API void __stdcall grTexMultibaseAddress(int, uint, uint32, uint, const GrTexInfo*);
GLIDE_API void __stdcall grTexNCCTable(int, int);
GLIDE_API int __stdcall gu3dfGetInfo(const char*, void*);
GLIDE_API int __stdcall gu3dfLoad(const char*, void*);
GLIDE_API void __stdcall guAlphaSource(int);
GLIDE_API void __stdcall guColorCombineFunction(int);
GLIDE_API uint16 __stdcall guEndianSwapBytes(uint16);
GLIDE_API uint32 __stdcall guEndianSwapWords(uint32);
GLIDE_API void __stdcall guFogGenerateExp(uint8*, float);
GLIDE_API void __stdcall guFogGenerateExp2(uint8*, float);
GLIDE_API void __stdcall guFogGenerateLinear(uint8*, float, float);
GLIDE_API float __stdcall guFogTableIndexToW(int);
GLIDE_API void __stdcall guMPDrawTriangle(const GrVertex*, const GrVertex*, const GrVertex*);
GLIDE_API void __stdcall guMPInit();
GLIDE_API void __stdcall guMPTexCombineFunction(int);
GLIDE_API void __stdcall guMPTexSource(int, int);
GLIDE_API int __stdcall guTexAllocateMemory(int, uint8, int, int, int, int, int, int, int, int, int, int, int, float, int);
GLIDE_API void __stdcall guTexCombineFunction(int, int);
GLIDE_API void __stdcall guTexDownloadMipMap(int, const void*, const void*);
GLIDE_API void __stdcall guTexDownloadMipMapLevel(int, int, const uint8**);
GLIDE_API int __stdcall guTexGetCurrentMipMap(int);
GLIDE_API const int* __stdcall guTexGetMipMapInfo(int);
GLIDE_API uint32 __stdcall guTexMemQueryAvail(int);
GLIDE_API void __stdcall guTexMemReset();
GLIDE_API void __stdcall guTexSource(int);

// draws a rectangle with a color, a texture spans it once or shows the part up to the given coordinate
static void drawRectangle(float left, float top, float right, float bottom, uint32 color, float ooz = 0.0f, float oow = 1.0f, float span = 256.0f)
{
    GrVertex corners[4] = {};
    for(uint i = 0; i < 4; i++) {
        const bool atRight = i == 1 || i == 2;

        GrVertex& corner = corners[i];
        corner = {
            .x = atRight ? right : left,
            .y = i > 1 ? bottom : top,
            .z = 0.0f,
            .red = static_cast<float>(color >> 16 & 0xff),
            .green = static_cast<float>(color >> 8 & 0xff),
            .blue = static_cast<float>(color & 0xff),
            .ooz = ooz,
            .alpha = static_cast<float>(color >> 24),
            .oow = oow,
        };

        corner.units[0] = {atRight ? span * oow : 0.0f, i > 1 ? span * oow : 0.0f, oow};
    }

    grDrawPolygonVertexList(4, corners);
}

static void testRasterization()
{
    guColorCombineFunction(2); // iterated color
    grBufferClear(BLUE, 0, 0);
    drawRectangle(10.0f, 10.0f, 20.0f, 20.0f, RED);

    // a pixel belongs to a shape when its center does
    check(getPixel(10, 10), 0xf800);
    check(getPixel(19, 19), 0xf800);
    check(getPixel(9, 10), 0x001f);
    check(getPixel(20, 19), 0x001f);
    check(getPixel(10, 20), 0x001f);

    const GrVertex a = {30.5f, 40.5f, 0.0f, 0.0f, 255.0f, 0.0f, 0.0f, 255.0f, 1.0f};
    GrVertex b = a;
    b.x = 50.5f;
    grDrawLine(&a, &b);
    grDrawPoint(&a);
    check(getPixel(30, 40), 0x07e0);
    check(getPixel(49, 40), 0x07e0);
    check(getPixel(40, 39), 0x001f);
    check(getPixel(40, 41), 0x001f);

    grClipWindow(100, 100, 110, 110);
    drawRectangle(90.0f, 90.0f, 200.0f, 200.0f, WHITE);
    grClipWindow(0, 0, 640, 480);
    check(getPixel(100, 100), 0xffff);
    check(getPixel(109, 109), 0xffff);
    check(getPixel(99, 100), 0x001f);
    check(getPixel(110, 109), 0x001f);

    // clip the empty range before narrowing the coordinates
    grClipWindow(65536, 0, 20, 20);
    grBufferClear(GREEN, 0, 0);
    grClipWindow(0, 0, 640, 480);
    check(getPixel(10, 10), 0xf800);

    // the corners follow each other clockwise on the screen, which makes a positive area
    grCullMode(2);
    drawRectangle(120.0f, 120.0f, 130.0f, 130.0f, WHITE);
    check(getPixel(125, 125), 0x001f);
    grCullMode(1);
    drawRectangle(120.0f, 120.0f, 130.0f, 130.0f, WHITE);
    check(getPixel(125, 125), 0xffff);
    grCullMode(0);

    grSstOrigin(1);
    drawRectangle(0.0f, 0.0f, 10.0f, 10.0f, WHITE);
    grSstOrigin(0);
    check(getPixel(5, 475), 0xffff);
    check(getPixel(5, 5), 0x001f);

    // a line without a length draws nothing, a steep one is one pixel wide and ends before its last pixel, whichever end comes first
    const GrVertex top = {200.5f, 100.0f, 0.0f, 255.0f, 255.0f, 255.0f, 0.0f, 255.0f, 1.0f};
    GrVertex bottom = top;
    grDrawLine(&top, &top);
    check(getPixel(200, 100), 0x001f);
    bottom.y = 120.0f;
    grDrawLine(&bottom, &top);
    check(getPixel(200, 100), 0xffff);
    check(getPixel(200, 119), 0xffff);
    check(getPixel(200, 120), 0x001f);
    check(getPixel(199, 110), 0x001f);
    check(getPixel(201, 110), 0x001f);

    // the side which a triangle faces comes from the coordinates of the game, also when they start at the bottom
    grSstOrigin(1);
    grCullMode(2);
    drawRectangle(140.0f, 120.0f, 150.0f, 130.0f, WHITE);
    grCullMode(0);
    grSstOrigin(0);
    check(getPixel(145, 354), 0x001f);
}

static void testDepth()
{
    grDepthMask(1);
    grDepthBufferFunction(4); // greater
    grDepthBufferMode(1);
    grBufferClear(BLACK, 0, 0);
    drawRectangle(0.0f, 0.0f, 10.0f, 10.0f, RED, 30000.0f);
    drawRectangle(0.0f, 0.0f, 10.0f, 10.0f, GREEN, 20000.0f);
    check(getPixel(5, 5), 0xf800);
    drawRectangle(0.0f, 0.0f, 10.0f, 10.0f, GREEN, 40000.0f);
    check(getPixel(5, 5), 0x07e0);
    check(getPixel(5, 5, 2), 40000);

    grDepthBiasLevel(-500);
    drawRectangle(0.0f, 0.0f, 10.0f, 10.0f, RED, 50000.0f);
    check(getPixel(5, 5, 2), 49500);
    grDisableAllEffects();
    grDepthBufferMode(1);
    drawRectangle(0.0f, 0.0f, 10.0f, 10.0f, GREEN, 50000.0f);
    check(getPixel(5, 5, 2), 50000);

    // compare the unsigned constant instead of adding it to the depth of the pixel
    grDepthMask(0);
    grDepthBiasLevel(-1);
    for(int mode : {3, 4}) {
        grDepthBufferMode(mode);
        grBufferClear(BLACK, 0, 0);
        drawRectangle(0.0f, 0.0f, 10.0f, 10.0f, RED);
        check(getPixel(5, 5), 0xf800);
    }

    grDepthMask(1);
    grDepthBiasLevel(0);

    // the way of the manual to clear the scene beneath a cockpit, whose depth is 0:
    // the constant is only compared with the old depth, the new one is that of the surface
    grDepthBufferMode(1);
    grBufferClear(BLACK, 0, 0xffff);
    grDepthBufferFunction(7); // always
    drawRectangle(0.0f, 0.0f, 10.0f, 10.0f, RED, 0.0f);
    grDepthBufferFunction(5); // not equal
    grDepthBufferMode(3);
    drawRectangle(0.0f, 0.0f, 20.0f, 10.0f, GREEN, 40000.0f);
    grDepthBufferMode(4);
    drawRectangle(20.0f, 0.0f, 30.0f, 10.0f, GREEN, 0.0f, 1.0f / 4.0f);
    check(getPixel(5, 5), 0xf800);
    check(getPixel(5, 5, 2), 0);
    check(getPixel(15, 5), 0x07e0);
    check(getPixel(15, 5, 2), 40000);
    check(getPixel(25, 5), 0x07e0);
    check(getPixel(25, 5, 2), 0x2000);

    // a second surface compares with the depth left by the first one
    grDepthBufferMode(3);
    grDepthBufferFunction(1);
    grDepthBiasLevel(1000);
    grBufferClear(BLACK, 0, 2000);
    drawRectangle(0.0f, 0.0f, 10.0f, 10.0f, RED, 500.0f);
    drawRectangle(0.0f, 0.0f, 10.0f, 10.0f, GREEN, 300.0f);
    check(getPixel(5, 5), 0xf800);
    check(getPixel(5, 5, 2), 500);
    grDepthBiasLevel(0);

    // some games leave the depth of a flat picture undefined, it is drawn nevertheless
    grDepthBufferMode(1);
    grDepthBufferFunction(7);
    grBufferClear(BLACK, 0, 0);

    const GrVertex corner = {0.0f, 0.0f, 0.0f, 0.0f, 255.0f, 0.0f, 1.0e-38f, 255.0f, 1.0f};
    GrVertex right = corner, bottom = corner;
    right.x = bottom.y = 20.0f;
    right.ooz = 7.5e28f;
    bottom.ooz = std::numeric_limits<float>::quiet_NaN();

    grDrawTriangle(&corner, &right, &bottom);
    for(const auto& [x, y] : {std::pair(1, 1), std::pair(17, 1), std::pair(1, 17), std::pair(9, 9)})
        check(getPixel(x, y), 0x07e0);

    // the values of the w buffer have an exponent of 4 bits and a mantissa of 12 bits
    grDepthBufferFunction(1); // less
    grDepthBufferMode(2);
    grBufferClear(BLACK, 0, 0xffff);
    drawRectangle(0.0f, 0.0f, 10.0f, 10.0f, RED, 0.0f, 1.0f / 4.0f);
    check(getPixel(5, 5, 2), 0x2000);
    drawRectangle(0.0f, 0.0f, 10.0f, 10.0f, GREEN, 0.0f, 1.0f / 8.0f);
    check(getPixel(5, 5), 0xf800);
    drawRectangle(0.0f, 0.0f, 10.0f, 10.0f, GREEN, 0.0f, 1.0f / 2.0f);
    check(getPixel(5, 5), 0x07e0);
    check(getPixel(5, 5, 2), 0x1000);

    // a clear leaves the depth alone while depth buffering is off
    grDepthBufferMode(0);
    grBufferClear(BLACK, 0, 0x1234);
    check(getPixel(5, 5, 2), 0x1000);

    // with depth testing off the alpha mask controls the shared auxiliary write bit
    grColorMask(1, 0);
    grDepthBufferMode(1);
    grBufferClear(BLACK, 0, 0x5678);
    check(getPixel(5, 5, 2), 0x1000);
    grDepthMask(1);
    grColorMask(1, 0);
    grBufferClear(BLACK, 0, 0x5678);
    check(getPixel(5, 5, 2), 0x5678);

    // an unknown mode disables the depth test, even when it would reject every pixel
    grDepthBufferFunction(0);
    grDepthBufferMode(5);
    drawRectangle(0.0f, 0.0f, 10.0f, 10.0f, GREEN);
    check(getPixel(5, 5), 0x07e0);
    grDepthBufferFunction(1);
    grDepthBufferMode(0);
    grDepthMask(0);
}

static void testTextures()
{
    // number of the format, a texel and the pixel which it gives
    static constexpr uint16 FORMATS[][3] = {
        {0x0, 0xe0, 0xf800}, // GR_TEXFMT_RGB_332
        {0x1, 0xf0, 0xffff}, // GR_TEXFMT_YIQ_422
        {0x1, 0xf5, 0xf800}, // the same without green and blue
        {0x2, 0xff, 0xffff}, // GR_TEXFMT_ALPHA_8
        {0x3, 0xff, 0xffff}, // GR_TEXFMT_INTENSITY_8
        {0x4, 0x0f, 0xffff}, // GR_TEXFMT_ALPHA_INTENSITY_44
        {0x5, 0x07, 0x07e0}, // GR_TEXFMT_P_8
        {0x8, 0x001c, 0x07e0}, // GR_TEXFMT_ARGB_8332
        {0x9, 0xfff5, 0xf800}, // GR_TEXFMT_AYIQ_8422
        {0xa, 0x1234, 0x1234}, // GR_TEXFMT_RGB_565
        {0xb, 0x801f, 0x001f}, // GR_TEXFMT_ARGB_1555
        {0xc, 0x0f00, 0xf800}, // GR_TEXFMT_ARGB_4444
        {0xd, 0x00ff, 0xffff}, // GR_TEXFMT_ALPHA_INTENSITY_88
        {0xe, 0xff07, 0x07e0}, // GR_TEXFMT_AP_88
    };

    std::array<uint32, 256> palette = {};
    palette[7] = GREEN;
    grTexDownloadTable(0, 2, palette.data());

    struct
    {
        uint8 y[16];
        int16 i[4][3], q[4][3];
        uint32 packed[12];
    } ncc = {};

    // the card only knows the packed half: the last luminance is 255, the second colors take 255 of the green and of the blue away
    ncc.packed[3] = 0xff000000;
    ncc.packed[5] = 0x101 << 9;
    ncc.packed[9] = 0x101;
    grTexDownloadTable(0, 0, &ncc);

    guColorCombineFunction(4); // texture alone
    guTexCombineFunction(0, 1);
    grBufferClear(BLACK, 0, 0);
    for(const auto& [format, texel, pixel] : FORMATS) {
        std::array<uint16, 64> texels;
        texels.fill(format < 8 ? texel * 0x101 : texel);
        const GrTexInfo info = {5, 5, 3, format, texels.data()};
        check(grTexTextureMemRequired(3, &info), format < 8 ? 64 : 128);
        grTexDownloadMipMap(0, 1024, 3, &info);
        grTexSource(0, 1024, 3, &info);
        drawRectangle(0.0f, 0.0f, 16.0f, 16.0f, WHITE);
        check(getPixel(8, 8), pixel);
    }

    // the smallest texture takes eight bytes as well
    const GrTexInfo smallest = {8, 8, 3, 0, nullptr};
    check(grTexTextureMemRequired(3, &smallest), 8);

    // a level on the card is at least two texels across in each direction
    const GrTexInfo narrow = {8, 5, 0, 0xa, nullptr};
    check(grTexCalcMemRequired(8, 5, 0, 0xa), 64);
    check(grTexTextureMemRequired(1, &narrow), 24);
    check(grTexTextureMemRequired(2, &narrow), 40);
    check(grTexCalcMemRequired(8, 5, 6, 0), 32);

    // nobody reads the texels of a texture which is larger than the card allows
    const GrTexInfo large = {8, -1, 3, 0, nullptr};
    check(grTexTextureMemRequired(3, &large), 0);
    grTexDownloadMipMap(0, 0, 3, &large);
    grTexSource(0, 0, 3, &large);
    drawRectangle(0.0f, 0.0f, 16.0f, 16.0f, WHITE);
    check(getPixel(8, 8), 0);

    // both tables can hold a different conversion of the same indices
    const uint16 colors[] = {0xf0f0, 0xf0f0};
    const GrTexInfo yiq = {7, 7, 3, 1, colors};
    grTexDownloadMipMap(0, 0, 3, &yiq);
    grTexSource(0, 0, 3, &yiq);
    ncc.packed[3] = 0;
    grTexDownloadTable(0, 1, &ncc);
    grTexNCCTable(0, 1);
    drawRectangle(0.0f, 0.0f, 16.0f, 16.0f, WHITE);
    grTexNCCTable(0, 0);
    drawRectangle(16.0f, 0.0f, 32.0f, 16.0f, WHITE);
    check(getPixel(8, 8), 0);
    check(getPixel(24, 8), 0xffff);

    // only the number of the second table selects it, every other one stands for the first
    grTexNCCTable(0, 2);
    drawRectangle(0.0f, 0.0f, 16.0f, 16.0f, WHITE);
    check(getPixel(8, 8), 0xffff);

    // the card with two units sends a table to both of them, whichever one the game names, and ignores one which is missing
    ncc.packed[3] = 0xff000000;
    ncc.packed[4] = 0x101 << 9 | 0x101;
    grTexDownloadTable(1, 1, &ncc);
    grTexDownloadTable(0, 1, nullptr);
    grTexNCCTable(0, 1);
    drawRectangle(0.0f, 0.0f, 16.0f, 16.0f, WHITE);
    check(getPixel(8, 8), 0xf800);
    grTexNCCTable(0, 0);

    // a new palette also changes the textures which are in the memory already
    std::array<uint8, 64> indices;
    indices.fill(7);
    GrTexInfo info = {5, 5, 3, 5, indices.data()};
    grTexDownloadMipMap(0, 0, 3, &info);
    grTexSource(0, 0, 3, &info);
    drawRectangle(0.0f, 0.0f, 16.0f, 16.0f, WHITE);
    palette[7] = RED;
    grTexDownloadTable(0, 2, palette.data());
    drawRectangle(16.0f, 0.0f, 32.0f, 16.0f, WHITE);
    check(getPixel(8, 8), 0x07e0);
    check(getPixel(24, 8), 0xf800);

    // the units share the palette, a part of it is at the same place in the table of the game
    palette[7] = BLUE;
    grTexDownloadTablePartial(1, 2, palette.data(), 6, 8);

    // a part which ends before it starts is empty
    grTexDownloadTablePartial(1, 2, nullptr, 1, 0);
    drawRectangle(32.0f, 0.0f, 48.0f, 16.0f, WHITE);
    check(getPixel(40, 8), 0x001f);
    palette[7] = GREEN;
    grTexDownloadTablePartial(1, 3, palette.data(), 6, 8);
    drawRectangle(32.0f, 0.0f, 48.0f, 16.0f, WHITE);
    check(getPixel(40, 8), 0x07e0);

    // a texel with an alpha of its own does not take the one of the palette
    palette[7] = GREEN & 0xffffff;
    grTexDownloadTablePartial(1, 3, palette.data(), 6, 8);
    std::array<uint16, 64> alphaIndices;
    alphaIndices.fill(0xff07);
    info = {5, 5, 3, 0xe, alphaIndices.data()};
    grTexDownloadMipMap(0, 0, 3, &info);
    grTexSource(0, 0, 3, &info);
    guAlphaSource(2); // alpha of the texture
    grAlphaTestReferenceValue(0x80);
    grAlphaTestFunction(4); // greater
    drawRectangle(48.0f, 0.0f, 64.0f, 16.0f, WHITE);
    grAlphaTestFunction(7);
    check(getPixel(56, 8), 0x07e0);

    // the coordinates reach 256 on the longer side of a texture, whatever its size and shape are
    std::array<uint16, 8 * 4> halves;
    for(uint i = 0; i < halves.size(); i++)
        halves[i] = i % 8 < 4 ? 0xf800 : 0x001f;

    info = {5, 5, 2, 0xa, halves.data()};
    grTexDownloadMipMap(0, 0, 3, &info);
    grTexSource(0, 0, 3, &info);
    drawRectangle(0.0f, 0.0f, 16.0f, 16.0f, WHITE);
    check(getPixel(7, 4), 0xf800);
    check(getPixel(8, 4), 0x001f);

    // wrapping and clamping of a coordinate beyond the right edge
    grTexClampMode(0, 0, 1);
    drawRectangle(0.0f, 0.0f, 16.0f, 16.0f, WHITE, 0.0f, 1.0f, 512.0f);
    check(getPixel(9, 4), 0xf800);
    grTexClampMode(0, 1, 1);
    drawRectangle(0.0f, 0.0f, 16.0f, 16.0f, WHITE, 0.0f, 1.0f, 512.0f);
    check(getPixel(9, 4), 0x001f);

    // behind a projector the card forces both coordinates to zero
    drawRectangle(0.0f, 0.0f, 16.0f, 16.0f, WHITE, 0.0f, -1.0f);
    check(getPixel(12, 4), 0xf800);

    // a part which is copied pixel by pixel does not take over the color beside it
    grTexFilterMode(0, 1, 1);
    drawRectangle(0.0f, 0.0f, 4.0f, 4.0f, WHITE, 0.0f, 1.0f, 128.0f);
    check(getPixel(3, 1), 0xf800);
    grTexFilterMode(0, 0, 0);

    // a detail texture appears where it is enlarged as long as the game does not set anything else
    guTexCombineFunction(0, 6);
    drawRectangle(0.0f, 0.0f, 16.0f, 16.0f, WHITE, 0.0f, 1.0f, 0.125f);
    check(getPixel(4, 4) > 0, true);

    // close to the player the detail texture of a unit takes the place of the other texture
    grTexDetailControl(0, 8, 7, 1.0f);
    for(const auto& [mode, pixel] : {std::pair(6, 0xf800), std::pair(7, 0)}) {
        guTexCombineFunction(0, mode);
        drawRectangle(0.0f, 0.0f, 16.0f, 16.0f, WHITE);
        check(getPixel(4, 4), pixel);
    }

    // the bias of the mipmaps does not move the detail texture away
    std::array<uint16, 64 + 16 + 4 + 1> levels;
    levels.fill(0xf800);
    const GrTexInfo chain = {8, 5, 3, 0xa, levels.data()};
    grTexDownloadMipMap(0, 4096, 3, &chain);
    grTexSource(0, 4096, 3, &chain);
    guTexCombineFunction(0, 6);
    grTexLodBiasValue(0, 4.0f);
    drawRectangle(0.0f, 0.0f, 16.0f, 16.0f, WHITE);
    grTexLodBiasValue(0, 0.0f);
    grTexSource(0, 0, 3, &info);
    check(getPixel(4, 4), 0xf800);

    // only the low six bits of the bias and the low three of the scale reach the unit
    grTexDetailControl(0, 72, 8, 1.0f);
    guTexCombineFunction(0, 6);
    drawRectangle(0.0f, 0.0f, 16.0f, 16.0f, WHITE);
    check(getPixel(4, 4), 0);
    grTexDetailControl(0, 32, 7, 1.0f);
    drawRectangle(0.0f, 0.0f, 16.0f, 16.0f, WHITE);
    check(getPixel(4, 4), 0);
    grTexDetailControl(0, 8, 7, 1.0f);

    // the second unit has its own coordinates when the first one only passes a color on, here they do not leave the corner
    grTexDownloadMipMap(1, 0, 3, &info);
    grTexSource(1, 0, 3, &info);
    guTexCombineFunction(1, 1);
    guTexCombineFunction(0, 2);
    drawRectangle(0.0f, 0.0f, 16.0f, 16.0f, WHITE);
    check(getPixel(8, 4), 0xf800);
    grTexCombineFunction(0, 3);
    drawRectangle(0.0f, 0.0f, 16.0f, 16.0f, WHITE);
    check(getPixel(12, 4), 0x001f);
    grHints(0, 16); // separate coordinates for the second unit
    drawRectangle(0.0f, 0.0f, 16.0f, 16.0f, WHITE);
    check(getPixel(12, 4), 0xf81f);
    grHints(0, 0);
    guTexCombineFunction(0, 1);

    // a partial upload starts with the first supplied row and includes the last one
    const std::array<uint16, 8> row = {};
    grTexDownloadMipMapLevel(0, 0, 5, 5, 2, 0xa, 3, halves.data());
    grTexDownloadMipMapLevelPartial(0, 0, 5, 5, 2, 0xa, 3, row.data(), 1, 1);

    // a row after an invalid base must not overwrite the first row at address zero
    grTexDownloadMipMapLevelPartial(0, 0xfffffff0, 5, 5, 2, 0xa, 3, row.data(), 1, 1);
    drawRectangle(0.0f, 0.0f, 16.0f, 16.0f, WHITE);
    check(getPixel(3, 1), 0xf800);
    check(getPixel(3, 3), 0);
    check(getPixel(3, 5), 0xf800);
}

static void testMultibase()
{
    // each of the three largest levels has a place of its own, all from 32 down share the fourth one
    std::vector<uint16> texels(256 * 256);
    const GrTexInfo info = {4, 0, 3, 10, texels.data()};
    constexpr uint16 COLORS[] = {0xf800, 0x07e0, 0x001f, 0xffe0, 0xf81f};

    const auto write = [&](uint address, int lod, int largeLod, uint16 color) {
        std::ranges::fill(texels, color);
        grTexDownloadMipMapLevel(0, address, lod, largeLod, 3, 10, 3, texels.data());
    };

    guColorCombineFunction(4); // texture alone
    grTexCombineFunction(0, 1);
    grTexMipMapMode(0, 1, 0);

    grTexMultibase(0, 1);
    grTexSource(0, 0x300000, 3, &info);
    for(int range = 1; range < 4; range++)
        grTexMultibaseAddress(0, range, 0x40000 * range, 3, &info);

    write(0x300000, 0, 0, COLORS[0]);
    for(int lod = 1; lod < 4; lod++)
        write(0x40000 * lod, lod, lod, COLORS[lod]);

    write(0x40000 * 3, 4, 3, COLORS[4]);

    const auto getLevel = [](int lod) {
        // an enlarged image shows a finer level at the same size
        const float size = static_cast<float>(256 >> lod) / std::max(getSetting("Scale"), 1u);
        drawRectangle(0.0f, 0.0f, size, size, WHITE);
        return getPixel(1, 1);
    };

    for(int lod = 0; lod < 5; lod++)
        check(getLevel(lod), COLORS[lod]);

    // a level can change after it was drawn, and the state keeps all bases
    write(0x40000 * 3, 4, 3, 0xffff);
    check(getLevel(4), 0xffff);
    std::array<uint8, 312> state;
    grGlideGetState(state.data());
    grTexMultibaseAddress(0, 0, 0x40000, 3, &info);
    grTexMultibaseAddress(0, 1, 0x80000, 3, &info);
    check(getLevel(1), COLORS[2]);
    grTexMultibase(0, 0);
    grGlideSetState(state.data());
    check(getLevel(0), COLORS[0]);
    check(getLevel(1), COLORS[1]);

    // a level after an invalid base must not wrap around to the start of the memory
    write(0, 1, 1, 0xffff);
    grTexMultibaseAddress(0, 3, 0xfffff800, 3, &info);
    check(getLevel(4), 0);

    // without them the levels follow each other again
    grTexMultibase(0, 0);
    write(0x300000, 1, 0, 0x1234);
    check(getLevel(1), 0x1234);
    grTexSource(0, 0xfffe0000, 3, &info);
    check(getLevel(1), 0);
    grTexMipMapMode(0, 0, 0);
}

static void testTextureMemory()
{
    constexpr uint BANK_SIZE = 2 << 20;
    check(grTexMinAddress(0), 0);
    check(grTexMaxAddress(1), 2 * BANK_SIZE - 8);
    check(guTexMemQueryAvail(0), 2 * BANK_SIZE);
    check(guTexAllocateMemory(0, 3, 2, 2, 10, 0, 7, 7, 3, 1, 1, 0, 0, -0.5f, 0), 0);

    // sixteen large textures would fill the first bank exactly if the small one were not already there
    for(int id = 1; id <= 16; id++)
        check(guTexAllocateMemory(0, 3, 256, 256, 10, 0, 0, 0, 3, 1, 1, 0, 0, 0.0f, 0), id);

    check(guTexMemQueryAvail(0), BANK_SIZE - 256 * 256 * 2);
    check(guTexMemQueryAvail(1), 2 * BANK_SIZE);
    check(guTexGetCurrentMipMap(0), -1);
    const uint16 colors[4] = {0xf800, 0xf800, 0xf800, 0xf800};

    // the last parameter only counts for a texture with a table of its own, some games pass anything else
    guTexDownloadMipMap(0, colors, reinterpret_cast<const void*>(1));
    const auto* next = reinterpret_cast<const uint8*>(colors);
    guTexDownloadMipMapLevel(0, 7, &next);
    check(next - reinterpret_cast<const uint8*>(colors), sizeof(colors));
    guTexSource(0);
    std::array<uint8, 312> state;
    grGlideGetState(state.data());
    guTexSource(1);
    check(guTexGetCurrentMipMap(0), 1);
    grGlideSetState(state.data());
    check(guTexGetCurrentMipMap(0), 0);
    drawRectangle(0.0f, 0.0f, 8.0f, 8.0f, WHITE);
    check(getPixel(4, 4), 0xf800);
    const int* entry = guTexGetMipMapInfo(0);
    check(entry[1], 1);

    // the data pointer and its padding take two more words on a 64-bit system
    check(entry[sizeof(void*) == 4 ? 14 : 16], 63);
    guTexMemReset();
    check(entry[1], 0);
    check(guTexGetCurrentMipMap(0), -1);
    check(guTexMemQueryAvail(0), 2 * BANK_SIZE);
}

static void testMultipass()
{
    // a yellow and a cyan texture
    constexpr uint16 COLORS[] = {0xffe0, 0x07ff};
    guTexMemReset();
    guMPInit();
    for(int i = 0; i < 2; i++) {
        const std::array<uint16, 4> texels = {COLORS[i], COLORS[i], COLORS[i], COLORS[i]};
        check(guTexAllocateMemory(0, 3, 2, 2, 10, 0, 7, 7, 3, 1, 1, 0, 0, 0.0f, 0), i);
        guTexDownloadMipMap(i, texels.data(), nullptr);
        guMPTexSource(i, i);
    }

    // the game chooses them for later
    check(guTexGetCurrentMipMap(0), -1);
    grTexDetailControl(0, 0, 0, 0.0f);

    const auto draw = [](int mode) {
        const GrVertex a = {0.0f, 0.0f, 0.0f, 64.0f, 64.0f, 64.0f, 500.0f, 255.0f, 1.0f};
        GrVertex b = a, c = a;
        b.x = c.y = 16.0f;
        grBufferClear(BLACK, 0, 0xffff);
        guMPTexCombineFunction(mode);
        guMPDrawTriangle(&a, &b, &c);
        return getPixel(2, 2);
    };

    // both added, multiplied, then with the detail factor and with the fraction of the level, which are 0 here, the last one never worked
    constexpr uint16 RESULTS[] = {0xffff, 0x07e0, 0x07ff, 0xffe0, 0x07ff, 0xffe0, 0x0000};
    guColorCombineFunction(4); // texture alone
    for(int mode = 0; mode < 7; mode++)
        check(draw(mode), RESULTS[mode]);

    check(guTexGetCurrentMipMap(0), 1);

    // the color of the surface and that of the fog are only added once, a multiplication loses the first one
    guColorCombineFunction(2); // iterated color
    check(draw(0), 0x4208);
    guColorCombineFunction(11); // texture and iterated color
    check(draw(1), 0x07e0);
    guColorCombineFunction(4); // texture alone
    grFogColorValue(0xff404040);
    grFogMode(1);
    check(draw(0), 0x4208);
    check(draw(1), 0x4208);
    grFogMode(0);

    // only the first texture passes the depth buffer
    grDepthBufferMode(1);
    grDepthBufferFunction(1);
    grDepthMask(1);
    check(draw(0), 0xffe0);
    check(getPixel(2, 2, 2), 500);
    check(draw(1), 0xffe0);
    grDepthMask(0);
    grDepthBufferMode(0);

    // the other values of the state are back afterwards
    guColorCombineFunction(2); // iterated color
    draw(1);
    drawRectangle(0.0f, 0.0f, 10.0f, 10.0f, RED);
    drawRectangle(0.0f, 0.0f, 10.0f, 10.0f, GREEN);
    check(getPixel(2, 2), 0x07e0);
    guTexMemReset();
}

static void testTextureFile()
{
    check(guEndianSwapBytes(0x1234), 0x3412);
    check(guEndianSwapWords(0x12345678), 0x56781234);

    // the numbers have their high byte first: the last luminance is 255, the last colors take one away from the blue
    const std::string header = "3df v1.1\nyiq\nlod range: 1 1\naspect ratio: 1 1\n";
    std::string numbers(80, '\0');
    for(const uint place : {31, 54, 55, 78, 79})
        numbers[place] = '\xff';

    std::ofstream("test.3df", std::ios::binary) << header << numbers << '\x12';

    uint8 texels[8] = {};

    struct
    {
        uint32 width, height;
        int smallLod, largeLod, aspectRatio, format;
        uint8 y[16];
        int16 i[4][3], q[4][3];
        uint32 packed[12], palette[228];
        void* data;
        uint32 size;
    } info = {.data = texels};

    check(gu3dfGetInfo("test.3df", &info), 1);
    check(info.size, 1);
    check(gu3dfLoad("test.3df", &info), 1);
    check(info.packed[3], 0xff000000);
    check(info.packed[7], 0x1ff);
    check(info.packed[11], 0x1ff);
    check(info.i[3][2], 0x1ff);
    check(info.q[3][2], 0x1ff);
    check(texels[0], 0x12);
    check(texels[1], 0);
    std::ofstream("test.3df", std::ios::binary) << "bad" << header.substr(3);
    check(gu3dfGetInfo("test.3df", &info), 0);
    std::ofstream("test.3df", std::ios::binary) << "3df v1.1\nyiq\nlod range: 1 32\naspect ratio: 16 1\n";
    check(gu3dfGetInfo("test.3df", &info), 0);
    std::filesystem::remove("test.3df");
}

static void testEffects()
{
    guColorCombineFunction(2);
    guAlphaSource(1); // iterated alpha
    grBufferClear(BLUE, 0, 0);

    // without an alpha buffer the alpha of the image counts as fully on
    grAlphaBlendFunction(3, 0, 4, 0);
    drawRectangle(10.0f, 0.0f, 20.0f, 10.0f, GREEN);
    check(getPixel(15, 5), 0x07e0);
    grAlphaBlendFunction(1, 5, 4, 0); // source alpha and one minus source alpha
    drawRectangle(0.0f, 0.0f, 10.0f, 10.0f, 0x80ff0000);
    grAlphaBlendFunction(4, 0, 4, 0);
    check(getPixel(5, 5), 0x800f);

    // unsupported alpha factors fall back to copying the source alpha
    grColorMask(1, 1);
    grAlphaBlendFunction(4, 0, 1, 5);
    drawRectangle(0.0f, 0.0f, 10.0f, 10.0f, RED);
    grAlphaBlendFunction(3, 0, 4, 0);
    drawRectangle(0.0f, 0.0f, 10.0f, 10.0f, GREEN);
    check(getPixel(5, 5), 0x07e0);

    // turning off the shared write mask also preserves the alpha used by the next blend
    grDepthMask(0);
    grBufferClear(BLUE, 0, 0);
    drawRectangle(0.0f, 0.0f, 10.0f, 10.0f, GREEN);
    check(getPixel(5, 5), 0x07e0);
    grAlphaBlendFunction(4, 0, 4, 0);
    grColorMask(1, 0);

    grAlphaTestFunction(6); // greater or equal
    grAlphaTestReferenceValue(0x80);
    drawRectangle(20.0f, 0.0f, 30.0f, 10.0f, 0x80ffffff);
    drawRectangle(30.0f, 0.0f, 40.0f, 10.0f, 0x7fffffff);
    grAlphaTestFunction(7);
    check(getPixel(25, 5), 0xffff);
    check(getPixel(35, 5), 0x001f);

    // the key is compared with the color which the combine unit takes as the other one
    guColorCombineFunction(4);
    const std::array<uint16, 4> texels = {0xf81f, 0x07e0, 0xf81f, 0x07e0};
    const GrTexInfo info = {7, 7, 3, 0xa, texels.data()};
    grTexDownloadMipMap(0, 0, 3, &info);
    grTexSource(0, 0, 3, &info);
    grChromakeyValue(0xffff00ff);
    grChromakeyMode(1);
    drawRectangle(40.0f, 0.0f, 50.0f, 10.0f, WHITE);
    grChromakeyMode(0);
    check(getPixel(42, 5), 0x001f);
    check(getPixel(47, 5), 0x07e0);

    // even one step in a palette component distinguishes a visible texel from the key
    const std::array<uint8, 4> indices = {};
    const GrTexInfo indexed = {7, 7, 3, 5, indices.data()};
    uint32 entry = 0xfffe00ff;
    grTexDownloadTablePartial(0, 2, &entry, 0, 0);
    grTexDownloadMipMap(0, 0, 3, &indexed);
    grTexSource(0, 0, 3, &indexed);
    grChromakeyMode(1);
    drawRectangle(40.0f, 0.0f, 50.0f, 10.0f, WHITE);
    grChromakeyMode(0);
    check(getPixel(42, 5), 0xf81f);

    // the card expands five bits by repeating the top three, so a red of 3 becomes 24
    const uint16 dark[] = {0x1800, 0x1800, 0x1800, 0x1800};
    const GrTexInfo muted = {7, 7, 3, 0xa, dark};
    grTexDownloadMipMap(0, 0, 3, &muted);
    grTexSource(0, 0, 3, &muted);
    grChromakeyMode(1);
    grChromakeyValue(0xff180000);
    drawRectangle(40.0f, 0.0f, 50.0f, 10.0f, WHITE);
    check(getPixel(42, 5), 0xf81f);
    grChromakeyValue(0xff190000);
    drawRectangle(40.0f, 0.0f, 50.0f, 10.0f, WHITE);
    check(getPixel(42, 5), 0x1800);
    grChromakeyMode(0);

    guColorCombineFunction(1);
    grConstantColorValue(GREEN);
    grConstantColorValue4(0.0f, 300.0f, 0.0f, 0.0f);
    drawRectangle(50.0f, 0.0f, 60.0f, 10.0f, WHITE);
    check(getPixel(55, 5), 0x07e0);

    // a surface with a single color ignores the ones of its corners, and the card limits it
    guColorCombineFunction(3);
    drawRectangle(80.0f, 0.0f, 90.0f, 10.0f, WHITE);
    check(getPixel(85, 5), 0xf800);

    // a number which the function does not know still ends the mode with the single color
    guColorCombineFunction(99);
    drawRectangle(80.0f, 0.0f, 90.0f, 10.0f, GREEN);
    check(getPixel(85, 5), 0x07e0);

    // a table entry holds a density and only the low six bits of the increase to the next one
    std::array<uint8, 64> table = {};
    std::fill(table.begin() + 5, table.end(), 255);
    guColorCombineFunction(2);
    grFogTable(table.data());
    grFogColorValue(RED);
    grFogMode(2);
    drawRectangle(60.0f, 0.0f, 70.0f, 10.0f, BLUE, 0.0f, 1.0f / guFogTableIndexToW(5));
    drawRectangle(70.0f, 0.0f, 80.0f, 10.0f, BLUE, 0.0f, 0.5f / guFogTableIndexToW(4) + 0.5f / guFogTableIndexToW(5));
    check(getPixel(65, 5), 0xf800);
    check(getPixel(75, 5) & 0xf800, 0x2000);

    // the last factor of the destination is the color before the fog, which a second pass for the light needs
    grBufferClear(WHITE, 0, 0);
    grAlphaBlendFunction(0, 15, 4, 0);
    drawRectangle(60.0f, 0.0f, 70.0f, 10.0f, BLUE, 0.0f, 1.0f / guFogTableIndexToW(5));
    grAlphaBlendFunction(4, 0, 4, 0);
    grFogMode(0);
    check(getPixel(65, 5), 0x001f);

    // a modifier alone leaves fog disabled
    grFogMode(0x100);
    drawRectangle(60.0f, 0.0f, 70.0f, 10.0f, BLUE);
    check(getPixel(65, 5), 0x001f);
    grFogMode(0);

    guFogGenerateLinear(table.data(), guFogTableIndexToW(0), guFogTableIndexToW(63));
    check(table[0], 0);
    check(table[63], 255);
    guFogGenerateExp(table.data(), 0.5f);
    check(table[0], 100);
    guFogGenerateExp2(table.data(), 0.5f);
    check(table[0], 56);

    grFogMode(1); // iterated alpha
    drawRectangle(60.0f, 0.0f, 70.0f, 10.0f, BLUE);
    check(getPixel(65, 5), 0xf800);
    grFogMode(3); // iterated z
    drawRectangle(60.0f, 0.0f, 70.0f, 10.0f, BLUE, 65535.0f);
    check(getPixel(65, 5), 0xf800);
    grFogMode(0x203); // leave out the fog color
    drawRectangle(60.0f, 0.0f, 70.0f, 10.0f, BLUE, 65535.0f);
    check(getPixel(65, 5), 0);

    // four is not a fog source in Glide 2
    grFogMode(4);
    drawRectangle(60.0f, 0.0f, 70.0f, 10.0f, BLUE);
    check(getPixel(65, 5), 0x001f);
    grFogMode(0);
}

static void testFrameBuffer(HWND window)
{
    grBufferClear(BLACK, 0, 0);
    const std::array<uint16, 4> pixels = {0xf800, 0x07e0, 0x001f, 0xffff};
    check(grLfbWriteRegion(1, 100, 200, 0, 2, 2, 4, pixels.data()), 1);
    std::array<uint16, 4> copies = {};
    check(grLfbReadRegion(1, 100, 200, 2, 2, 4, copies.data()), 1);
    check(copies == pixels, true);

    // only the pixels which the game touches change
    guColorCombineFunction(2);
    drawRectangle(0.0f, 0.0f, 10.0f, 10.0f, 0xff123456);
    GrLfbInfo info = {sizeof(info)};
    check(grLfbLock(2, 1, 0, 0, 0, &info), 0);
    check(grLfbUnlock(2, 1), 0);

    // a read accepts the auxiliary buffer, not the separate number for depth
    uint16 sample = 0x5678;
    check(grLfbReadRegion(3, 0, 0, 1, 1, 2, &sample), 0);
    check(sample, 0x5678);

    const int locked = grLfbLock(0, 3, 0xff, 0, 0, &info);
    check(locked, 0);
    if(locked)
        grLfbUnlock(0, 3);

    info.format = 0xabcdef;
    check(grLfbLock(0x10, 1, 0xff, 0, 0, &info), 1);
    check(info.format, 0xabcdef);
    check(info.stride, 2048);
    uint16 unused = 0;
    check(grLfbReadRegion(1, 0, 0, 1, 1, 2, &unused), 0);
    check(grLfbLock(0, 0, 0xff, 0, 0, &info), 0);
    check(grLfbUnlock(0, 0), 0);
    check(grLfbUnlock(0, -1), 0);
    check(grLfbUnlock(0, 1), 1);
    check(grLfbLock(1, 1, 0, 0, 0, &info), 1);
    check(grLfbLock(1, 0, 0, 0, 0, &info), 0);
    check(grLfbWriteRegion(1, 0, 0, 0, 1, 1, 2, pixels.data()), 0);
    auto* line = reinterpret_cast<uint16*>(static_cast<uint8*>(info.data) + 5 * info.stride);
    line[5] = 0xffff;
    check(grLfbUnlock(1, 1), 1);
    check(getPixel(5, 5), 0xffff);
    check(getPixel(4, 5), 0x11aa);

    // the real card has the same address for both locks, so some games write through the pointer of the one for reading
    for(const int first : {0, 1}) {
        GrLfbInfo readInfo = {sizeof(readInfo)};
        check(grLfbLock(0, 1, 0xff, 0, 0, &readInfo), 1);
        check(grLfbLock(1, 1, 0xff, 0, 0, &info), 1);
        const uint x = 6 + first;
        static_cast<uint16*>(readInfo.data)[x] = 0xf800;
        check(grLfbUnlock(first, 1), 1);
        check(grLfbUnlock(!first, 1), 1);
        check(getPixel(x, 0), 0xf800);
    }

    // the pixel pipeline only belongs to a lock for writing, so nothing cuts such a pixel off
    grClipWindow(0, 0, 4, 4);
    check(grLfbLock(0, 1, 0xff, 0, 1, &info), 1);
    static_cast<uint16*>(info.data)[8] = 0x001f;
    check(grLfbUnlock(0, 1), 1);
    grClipWindow(0, 0, 640, 480);
    check(getPixel(8, 0), 0x001f);

    // a lock with the origin at the bottom starts with the lowest line
    check(grLfbLock(1, 1, 0, 1, 0, &info), 1);
    static_cast<uint16*>(info.data)[3] = 0xf800;
    check(grLfbUnlock(1, 1), 1);
    check(getPixel(3, 479), 0xf800);

    // the original also starts there when the game leaves the choice to it, although the manual tells the opposite
    check(grLfbLock(1, 1, 0, 0xff, 0, &info), 1);
    check(info.origin, 1);
    static_cast<uint16*>(info.data)[5] = 0xf800;
    check(grLfbUnlock(1, 1), 1);
    check(getPixel(5, 479), 0xf800);

    // a lock has its own origin for clipping as well
    grClipWindow(0, 0, 32, 1);
    check(grLfbLock(1, 1, 0, 1, 1, &info), 1);
    static_cast<uint16*>(info.data)[4] = 0x07e0;
    check(grLfbUnlock(1, 1), 1);
    check(getPixel(4, 479), 0x07e0);
    grClipWindow(0, 0, 640, 480);

    // also when their new color is a transparent one
    check(grLfbLock(1, 1, 2, 0, 0, &info), 1);
    static_cast<uint16*>(info.data)[8] = 0x7c1f;
    check(grLfbUnlock(1, 1), 1);
    check(getPixel(8, 0), 0xf81f);

    // a write through the pixel pipeline can fail the alpha test or match the chroma key
    grAlphaTestReferenceValue(127);
    grAlphaTestFunction(4);
    grLfbConstantAlpha(100);
    check(grLfbLock(1, 1, 0, 0, 1, &info), 1);
    static_cast<uint16*>(info.data)[20] = 0xf800;
    check(grLfbUnlock(1, 1), 1);
    check(getPixel(20, 0), 0);
    grLfbConstantAlpha(255);
    grChromakeyValue(GREEN);
    grChromakeyMode(1);
    grDepthBufferMode(1);
    grDepthMask(1);
    grDepthBufferFunction(7);
    grLfbConstantDepth(1234);
    check(grLfbLock(1, 1, 0, 0, 1, &info), 1);
    static_cast<uint16*>(info.data)[21] = 0x07e0;
    static_cast<uint16*>(info.data)[22] = 0x001f;
    check(grLfbUnlock(1, 1), 1);
    check(getPixel(21, 0), 0);
    check(getPixel(22, 0), 0x001f);
    check(getPixel(22, 0, 2), 1234);

    // when a pixel has a depth of its own, that decides about both of them
    grDepthBufferFunction(1); // less
    check(grLfbLock(1, 1, 12, 0, 1, &info), 1);
    static_cast<uint32*>(info.data)[22] = 2000 << 16 | 0xf800;
    static_cast<uint32*>(info.data)[23] = 500 << 16 | 0xf800;
    check(grLfbUnlock(1, 1), 1);
    check(getPixel(22, 0), 0x001f);
    check(getPixel(22, 0, 2), 1234);
    check(getPixel(23, 0), 0xf800);
    check(getPixel(23, 0, 2), 500);

    // some modes compare the constant depth instead and still store the one of the pixel
    const auto writePixel = [&](uint x, uint16 depth, uint16 color) {
        check(grLfbLock(1, 1, 12, 0, 1, &info), 1);
        static_cast<uint32*>(info.data)[x] = depth << 16 | color;
        check(grLfbUnlock(1, 1), 1);
        return getPixel(x, 0);
    };

    grDepthBufferMode(3);
    grLfbConstantDepth(100);
    check(writePixel(23, 2000, 0xffff), 0xffff);
    check(getPixel(23, 0, 2), 2000);
    grLfbConstantDepth(3000);
    check(writePixel(23, 50, 0xf800), 0xffff);
    check(getPixel(23, 0, 2), 2000);

    // the depth is the fraction of 1 / w for a depth buffer with w and for the table of the fog, whose other modes take the depth or the alpha
    grDepthBufferMode(2);
    grDepthBufferFunction(7); // always
    check(writePixel(24, 0x8000, 0x001f), 0x001f);
    check(getPixel(24, 0, 2), 0x1000);

    std::array<uint8, 64> fog = {};
    fog[4] = 255; // where 1 / w is 0.5
    grFogTable(fog.data());
    grFogColorValue(RED);

    for(int mode = 1; mode < 4; mode++) {
        grFogMode(mode);
        check(writePixel(24 + mode, mode == 3 ? 0xffff : 0x8000, 0x001f), 0xf800);
    }

    grDepthMask(0);
    grDisableAllEffects();

    // the order of the channels which the game chooses does not change what it reads
    grLfbWriteColorFormat(1);
    check(grLfbWriteRegion(1, 100, 200, 0, 1, 1, 2, pixels.data()), 1);
    check(getPixel(100, 200), 0x001f);
    check(grLfbLock(1, 1, 0, 0, 0, &info), 1);
    uint16* const blue = reinterpret_cast<uint16*>(static_cast<uint8*>(info.data) + 200 * info.stride) + 100;
    check(*blue, 0xf800);
    *blue = 0x001f;
    check(grLfbUnlock(1, 1), 1);
    check(getPixel(100, 200), 0xf800);
    grLfbWriteColorFormat(0);

    const uint16 depth = 0x4321;
    check(grLfbLock(1, 1, 15, 0, 0, &info), 0);
    check(grLfbLock(1, 2, 0, 0, 0, &info), 0);
    check(grLfbLock(1, 1, 3, 0, 0, &info), 0);
    check(grLfbLock(1, 2, 0xff, 0, 0, &info), 1);
    check(info.format, 15);
    check(grLfbUnlock(1, 2), 1);
    check(grLfbWriteRegion(1, 7, 7, 15, 1, 1, 2, &depth), 0);
    check(grLfbWriteRegion(2, 7, 7, 15, 1, 1, 2, &depth), 1);
    check(getPixel(7, 7, 2), 0x4321);
    const uint32 colorAndDepth = 0x1234f800;
    check(grLfbWriteRegion(1, 7, 7, 12, 1, 1, 4, &colorAndDepth), 1);
    check(getPixel(7, 7), 0xf800);
    check(getPixel(7, 7, 2), 0x1234);

    // a write without an alpha component leaves the alpha plane untouched
    grColorMask(1, 1);
    const uint32 noAlpha = 0x00ff0000;
    check(grLfbWriteRegion(1, 30, 30, 5, 1, 1, 4, &noAlpha), 1);
    check(grLfbWriteRegion(1, 30, 30, 0, 1, 1, 2, &depth), 1);
    grAlphaBlendFunction(3, 0, 4, 0);
    drawRectangle(30.0f, 30.0f, 31.0f, 31.0f, GREEN);
    grAlphaBlendFunction(4, 0, 4, 0);
    grColorMask(1, 0);
    check(getPixel(30, 30), 0);

    // every color can be written, a region ends at the edge of the image
    const uint32 transparent = 0x00ff00ff;
    check(grLfbWriteRegion(1, 639, 479, 5, 1, 1, 4, &transparent), 1);
    check(getPixel(639, 479), 0xf81f);
    check(grLfbWriteRegion(1, 639, 479, 0, 2, 2, 4, pixels.data()), 1);
    check(getPixel(639, 479), 0xf800);
    check(grLfbWriteRegion(1, 640, 0, 0, 1, 1, 2, pixels.data()), 0);

    grBufferSwap(0);
    check(getPixel(5, 5, 0), 0xffff);

    // the front buffer is visible without a swap
    grRenderBuffer(0);
    checkWindowPixel(window, 320, 240, GREEN, [] { grBufferClear(GREEN, 0, 0); });

    // the card makes the picture brighter than its memory as long as the game sets no gamma,
    // the test with the setting has the value 150, which makes 0xb3 of 0x96
    checkWindowPixel(window, 320, 240, getSetting("Brightness") ? 0xffb3b3b3 : 0xff969696, [] { grBufferClear(0xff808080, 0, 0); });
    check(getPixel(320, 240, 0), 0x8410);

    // the number of frames per second is only in the window, all digits have a dot in their lower right corner
    checkWindowPixel(window, 7, 11, getSetting("ShowFPS") ? 0xffffff00 : GREEN, [] { grBufferClear(GREEN, 0, 0); });
    check(getPixel(7, 11, 0), 0x07e0);

    // the scene of some games begins at the center of the first pixel, a refined image does not show that the half before it is empty
    if(getSetting("Scale") > 1) {
        checkWindowPixel(window, 0, 240, GREEN, [] {
            grBufferClear(RED, 0, 0);
            drawRectangle(0.5f, 0.5f, 640.5f, 480.5f, GREEN);
            grSstIdle();
        });
    }

    grRenderBuffer(1);
}

static void testOpenLocks(HWND window)
{
    // some games never release a lock and write the same pixels into it in every frame,
    // they lie over the surfaces which the game has drawn before and below the others
    guColorCombineFunction(2); // iterated color
    GrLfbInfo info = {sizeof(info)};
    check(grLfbLock(1, 1, 0, 0, 0, &info), 1);

    auto* const pixels = static_cast<uint16*>(info.data);
    for(uint frame = 0; frame < 4; frame++) {
        pixels[3] = pixels[4] = 0xf800;
        drawRectangle(4.0f, 0.0f, 6.0f, 1.0f, BLUE);
        pixels[5] = 0x07e0;
        grBufferSwap(0);
        check(getPixel(3, 0, 0), 0xf800);
        check(getPixel(4, 0, 0), 0x001f);
        check(getPixel(5, 0, 0), 0x07e0);
    }

    // what the card has taken over stays in the memory of the game, which writes it once more over a new surface
    // and puts back what was there before, like a game which moves a pointer of its own
    const uint16 below = pixels[5];
    pixels[5] = 0xffff;
    grSstIdle();
    drawRectangle(5.0f, 0.0f, 6.0f, 1.0f, BLUE);
    pixels[5] = 0xffff;
    check(getPixel(5, 0), 0xffff);
    pixels[5] = below;
    check(getPixel(5, 0), below);

    // the same holds for every surface which follows after the game has waited, the pixels lie below it
    pixels[10] = pixels[11] = 0xf800;
    drawRectangle(10.0f, 0.0f, 11.0f, 1.0f, BLUE);
    check(getPixel(10, 0), 0x001f);
    check(getPixel(11, 0), 0xf800);

    // nothing stays from what they have written before the image is cleared
    pixels[6] = 0xffff;
    grBufferClear(BLACK, 0, 0);
    check(getPixel(6, 0), 0);
    pixels[6] = 0xffff;
    check(getPixel(6, 0), 0xffff);

    // changing the order of the channels or restoring a saved state keeps what was written before
    pixels[7] = 0xf800;
    check(getPixel(7, 0), 0xf800);
    std::array<uint8, 312> state;
    grGlideGetState(state.data());
    pixels[8] = 0xf800;
    grLfbWriteColorFormat(1);
    pixels[7] = 0xf800;
    grGlideSetState(state.data());
    pixels[9] = 0xf800;
    check(getPixel(7, 0), 0x001f);
    check(getPixel(8, 0), 0xf800);
    check(getPixel(9, 0), 0xf800);

    // a lock for reading shows the current image all the time
    GrLfbInfo readInfo = {sizeof(readInfo)};
    check(grLfbLock(0, 1, 0xff, 0, 0, &readInfo), 1);
    const auto* const shown = static_cast<const uint16*>(readInfo.data);
    check(shown[6], 0xffff);
    grBufferClear(GREEN, 0, 0);
    check(shown[6], 0x07e0);
    grBufferSwap(0);
    check(shown[5], 0x07e0);
    check(grLfbUnlock(0, 1), 1);
    check(grLfbUnlock(1, 1), 1);

    // what a game writes through its pointer lies below the next surface and is there at the next swap as well
    check(grLfbLock(0, 1, 0xff, 0, 0, &readInfo), 1);
    static_cast<uint16*>(readInfo.data)[12] = 0xf800;
    drawRectangle(12.0f, 0.0f, 13.0f, 1.0f, BLUE);
    static_cast<uint16*>(readInfo.data)[13] = 0xf800;
    grBufferSwap(0);
    check(grLfbUnlock(0, 1), 1);
    check(getPixel(12, 0, 0), 0x001f);
    check(getPixel(13, 0, 0), 0xf800);

    // a saved state can change the order too, so the same word now writes another color
    grBufferClear(RED, 0, 0);
    grLfbWriteColorFormat(1);
    check(grLfbLock(1, 1, 0, 0, 0, &info), 1);
    grGlideSetState(state.data());
    static_cast<uint16*>(info.data)[0] = 0x001f;
    check(grLfbUnlock(1, 1), 1);
    check(getPixel(0, 0), 0x001f);

    // a change of channel order only counts for the next pixels
    grBufferClear(BLACK, 0, 0);
    check(grLfbLock(1, 1, 5, 0, 1, &info), 1);
    auto* const colors = static_cast<uint32*>(info.data);
    colors[7] = RED;
    grLfbWriteColorFormat(1);
    colors[8] = RED;
    check(grLfbUnlock(1, 1), 1);
    check(getPixel(7, 0), 0xf800);
    check(getPixel(8, 0), 0x001f);
    grLfbWriteColorFormat(0);

    // a game can wait for the swaps between two writes to the same pixel
    grAlphaBlendFunction(4, 4, 4, 0);
    check(grLfbLock(1, 1, 0, 0, 1, &info), 1);
    auto* const line = static_cast<uint16*>(info.data);
    line[9] = 0xf800;
    check(grBufferNumPending(), 0);
    line[9] = 0x001f;
    check(grLfbUnlock(1, 1), 1);
    check(getPixel(9, 0), 0xf81f);
    grAlphaBlendFunction(4, 0, 4, 0);

    // a game can put back an opaque pixel when only its lowest bit, the alpha, changed
    grLfbWriteColorFormat(2);
    grBufferClear(BLACK, 255, 0);
    check(grLfbLock(1, 1, 2, 0, 1, &info), 1);
    auto* const rgba = static_cast<uint16*>(info.data);
    const uint16 black = rgba[0];
    rgba[0] = black ^ 1;
    grSstIdle();
    drawRectangle(0.0f, 0.0f, 2.0f, 2.0f, RED);
    rgba[0] = black;
    check(grLfbUnlock(1, 1), 1);
    check(getPixel(0, 0), 0);
    grLfbWriteColorFormat(0);

    // in the front buffer the pixels are visible as soon as the game waits for the card
    grRenderBuffer(0);
    grBufferClear(BLACK, 0, 0);
    grRenderBuffer(1);
    check(grLfbLock(1, 0, 0, 0, 0, &info), 1);

    checkWindowPixel(window, 320, 240, GREEN, [&] {
        for(uint y = 200; y < 280; y++)
            std::fill_n(reinterpret_cast<uint16*>(static_cast<uint8*>(info.data) + y * info.stride), 640, 0x07e0);

        grSstIdle();
    });

    check(grLfbUnlock(1, 0), 1);
}

static void testState()
{
    std::array<uint8, 312 + 4> state;
    state.fill(0xcd);
    grConstantColorValue(GREEN);
    grGlideGetState(state.data());
    check(state[312], 0xcd);
    grConstantColorValue(RED);
    grGlideSetState(state.data());
    guColorCombineFunction(1);
    drawRectangle(0.0f, 0.0f, 10.0f, 10.0f, WHITE);
    check(getPixel(5, 5), 0x07e0);

#ifdef _M_IX86
    // a hint changes the precision with which the game itself calculates, and only double precision turns the exceptions off
    uint control;
    __control87_2(0, _EM_ZERODIVIDE, &control, nullptr);
    for(const auto& [hint, expected] : {std::pair(0, _PC_24), std::pair(1, _PC_53 | _EM_ZERODIVIDE)}) {
        grHints(2, hint);
        __control87_2(0, 0, &control, nullptr);
        check(control & (_MCW_PC | _EM_ZERODIVIDE), expected);
    }
#endif

    // some games wait until the beam of the monitor returns, a bit of the status is off then
    uint32 last = grSstStatus() & 0x40;
    uint changes = 0;
    for(const ULONGLONG end = GetTickCount64() + 200; GetTickCount64() < end;) {
        const uint32 status = grSstStatus() & 0x40;
        changes += status != last;
        last = status;
    }

    // it returns about twelve times at 60 Hz, a setting can make the monitor faster, but not slower
    check(changes > 17 * std::max(60u, getSetting("MaxFPS")) / 60, true);

    // a negative interval does not wait either
    const ULONGLONG start = GetTickCount64();
    grBufferSwap(-1);
    check(GetTickCount64() - start < 1000, true);

    // a limit also counts for a game which does not wait for the monitor
    checkLimit(true, [](uint) { grBufferSwap(0); });
}

static void testUnits()
{
    // a game may name a third texture unit as the cards with three of them have it, nothing else changes then
    grBufferClear(BLUE, 0, 0);
    guColorCombineFunction(1);
    grConstantColorValue(GREEN);
    grTexCombine(2, 0, 0, 0, 0, 0, 0);
    grTexClampMode(2, 1, 1);
    grTexFilterMode(2, 0, 0);
    grTexMipMapMode(2, 0, 0);
    grTexLodBiasValue(2, 0.0f);
    grTexDetailControl(2, 0, 1, 1.0f);
    drawRectangle(0.0f, 0.0f, 10.0f, 10.0f, WHITE);
    check(getPixel(5, 5), 0x07e0);
}

static void testColorFormat(HWND window)
{
    std::array<uint8, 312> state;
    grGlideGetState(state.data());

    // a window with another order of the channels, which does not count for the pixels that the game writes itself
    check(grSstWinOpen(window, 7, 0, 1, 0, 2, 1), 1);
    grBufferClear(BLUE, 0, 0);
    const uint16 pixel = 0x001f;
    check(grLfbWriteRegion(1, 0, 0, 0, 1, 1, sizeof(pixel), &pixel), 1);
    check(getPixel(0, 0), 0x001f);
    check(getPixel(1, 0), 0xf800);
    grGlideSetState(state.data());
    grBufferClear(BLUE, 0, 0);
    check(getPixel(1, 0), 0x001f);
}

static void testThreeBuffers(HWND window)
{
    // the color mask takes the mask of the depth along while there is no depth buffer, but not with three color buffers
    check(grSstWinOpen(window, 7, 0, 0, 0, 3, 1), 1);
    grDepthMask(1);
    grColorMask(1, 0);
    grDepthBufferFunction(7);
    grDepthBufferMode(1);
    guColorCombineFunction(2);
    drawRectangle(0.0f, 0.0f, 10.0f, 10.0f, RED, 20000.0f);
    check(getPixel(5, 5, 2), 20000);
    grSstWinClose();
}

// a game for the full screen gets a window which belongs to the player, but Windows has to tell it about a full screen,
// the desktop of this thread is one of its own which nobody sees
static void testWindowed()
{
    check(hideDesktop(), true);
    const HWND window = CreateWindowExW(0, L"Test", L"Test", WS_POPUP | WS_VISIBLE, 0, 0, 300, 200, nullptr, nullptr, nullptr, nullptr);
    check(ShowCursor(FALSE), -1);
    check(grSstWinOpen(window, 7, 0, 0, 0, 2, 1), 1);
    const RECT monitor = {0, 0, 640, 480};
    RECT area;
    GetWindowRect(window, &area);
    check(EqualRect(&area, &monitor), TRUE);
    GetClientRect(window, &area);
    check(EqualRect(&area, &monitor), TRUE);
    check(GetSystemMetrics(SM_CXSCREEN), 640);
    POINT position = {5, 7};
    ClientToScreen(window, &position);
    check(position.x, 5);
    ScreenToClient(window, &position);
    check(position.y, 7);

    // the game can neither move nor minimize it, and one which the player has maximized stays so
    WINDOWPLACEMENT before = {sizeof(before)}, after = {sizeof(after)};
    GetWindowPlacement(window, &before);
    MoveWindow(window, 10, 10, 640, 480, FALSE);
    SetWindowPos(window, HWND_TOPMOST, 20, 20, 640, 480, 0);
    ShowWindow(window, SW_MINIMIZE);
    DefWindowProcA(window, WM_SYSCOMMAND, SC_MINIMIZE, 0);
    DefWindowProcW(window, WM_SYSCOMMAND, SC_MINIMIZE, 0);
    GetWindowPlacement(window, &after);
    check(after.showCmd, before.showCmd);
    check(EqualRect(&after.rcNormalPosition, &before.rcNormalPosition), TRUE);
    check(GetWindowLongW(window, GWL_EXSTYLE) & WS_EX_TOPMOST, 0);
    SendMessageW(window, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
    ShowWindow(window, SW_RESTORE);
    check(IsZoomed(window), TRUE);
    check(ShowCursor(TRUE), 0);

    // without a screen Windows tells the truth again
    grGlideShutdown();
    check(GetSystemMetrics(SM_CXSCREEN) > 640, true);
    ShowWindow(window, SW_MINIMIZE);
    check(IsIconic(window), TRUE);
    DestroyWindow(window);

    // a game without a window would not notice that somebody closes the one of the library
    grGlideInit();
    check(grSstWinOpen(nullptr, 7, 0, 0, 0, 2, 1), 1);
    const HWND own = FindWindowW(L"Static", L"Rastermancer");
    SendMessageW(own, WM_SYSCOMMAND, SC_CLOSE, 0);
    check(IsWindow(own), TRUE);
    grGlideShutdown();
    check(IsWindow(own), FALSE);
}

// players send this file when something does not work, and the name of a folder could tell who they are
static void testReport()
{
    const std::filesystem::path path = std::filesystem::path(g_settings).replace_filename("rastermancer-report.txt");
    std::ifstream file(path);
    const std::string text(std::istreambuf_iterator<char>(file), {});
    check(text.starts_with("Rastermancer"), true);
    check(text.contains("glide2x.dll: first picture"), true);
    check(text.contains(path.parent_path().filename().string()), false);
}

#ifdef _M_X64
// DOSBox-X looks for the names of the library with 32 bits, the build makes them out of the parameters
static void testNames()
{
    const HMODULE library = GetModuleHandleA("glide2x.dll");

    const std::pair<const char*, const char*> names[] = {
        {"grGlideInit", "_grGlideInit@0"},
        {"grErrorSetCallback", "_grErrorSetCallback@4"},
        {"guGammaCorrectionRGB", "_guGammaCorrectionRGB@12"},
        {"grSstWinOpen", "_grSstWinOpen@28"},
        {"grTexDownloadMipMapLevelPartial", "_grTexDownloadMipMapLevelPartial@40"},
    };

    for(const auto& [name, oldName] : names) {
        const FARPROC function = GetProcAddress(library, oldName);
        check(function && function == GetProcAddress(library, name), true);
    }
}
#endif

int main(int argc, char** argv)
{
    const HWND window = setUp(argc, argv);
    std::array<char, 80> version = {};
    grGlideGetVersion(version.data());
    check(std::string(version.data()), "2.56");

    // the board count can be queried before initialization and only writes the first word
    std::array<int, 38> hardware;
    hardware.fill(-1);
    check(grSstQueryBoards(hardware.data()), 1);
    check(hardware[0], 1);
    check(hardware[1], -1);
    grGlideInit();
#ifdef _M_X64
    testNames();
#endif
    check(grSstQueryHardware(hardware.data()), 1);

    // the card with two units names itself after the older one, only its revision is higher
    check(hardware[1], 0);
    check(hardware[3], 0x104);
    check(hardware[4], 2);
    check(hardware[7], 4);
    check(hardware[9], 4);
    check(hardware[36], 0);
    check(hardware[37], -1);
    check(grSstWinOpen(window, 7, 0, 0, 0, 2, 1), 1);
    testRasterization();
    testDepth();
    testTextures();
    testMultibase();
    testTextureMemory();
    testMultipass();
    testTextureFile();
    testEffects();
    testFrameBuffer(window);
    testOpenLocks(window);
    testState();
    testUnits();
    check(grSstWinOpen(window, 0xff, 0, 0, 0, 2, 1), 0);
    check(grSstScreenWidth(), 640);
    testColorFormat(window);

    grSstWinClose();
    check(grSstScreenWidth(), 640);
    check(grSstScreenHeight(), 480);
    testThreeBuffers(window);

    // a lock does not outlive the window
    check(grSstWinOpen(window, 7, 0, 0, 0, 2, 1), 1);
    GrLfbInfo info = {sizeof(info)};
    check(grLfbLock(1, 1, 0, 0, 0, &info), 1);
    grGlideShutdown();
    check(grLfbUnlock(1, 1), 0);

    // a game may go on drawing after its window is gone, nothing happens then
    drawRectangle(0.0f, 0.0f, 10.0f, 10.0f, WHITE);
    guColorCombineFunction(2);
    grBufferClear(BLACK, 0, 0);
    grBufferSwap(1);
    check(grLfbLock(1, 1, 0, 0, 0, &info), 0);

    grGlideInit();
    std::thread(testWindowed).join();
    testReport();
    return g_failures;
}
