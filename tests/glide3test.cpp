/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "glidetest.h"

#include <array>
#include <vector>

GLIDE_API void __stdcall grBufferClear(uint32, uint8, uint32);
GLIDE_API void __stdcall grAlphaBlendFunction(int, int, int, int);
GLIDE_API void __stdcall grAlphaCombine(int, int, int, int, int);
GLIDE_API void __stdcall grAlphaTestFunction(int);
GLIDE_API void __stdcall grChromakeyMode(int);
GLIDE_API void __stdcall grChromakeyValue(uint32);
GLIDE_API void __stdcall grClipWindow(uint, uint, uint, uint);
GLIDE_API void __stdcall grColorCombine(int, int, int, int, int);
GLIDE_API void __stdcall grConstantColorValue(uint32);
GLIDE_API void __stdcall grCoordinateSpace(int);
GLIDE_API void __stdcall grDepthRange(float, float);
GLIDE_API void __stdcall grDrawPoint(const void*);
GLIDE_API void __stdcall grDrawTriangle(const void*, const void*, const void*);
GLIDE_API void __stdcall grDrawVertexArray(int, uint, const void* const*);
GLIDE_API void __stdcall grDrawVertexArrayContiguous(int, uint, const void*, uint);
GLIDE_API void __stdcall grFogColorValue(uint32);
GLIDE_API void __stdcall grFogMode(int);
GLIDE_API void __stdcall grFogTable(const uint8*);
GLIDE_API uint32 __stdcall grGet(uint, uint, int*);
GLIDE_API void* __stdcall grGetProcAddress(const char*);
GLIDE_API const char* __stdcall grGetString(uint);
GLIDE_API void __stdcall grGlideGetState(void*);
GLIDE_API void __stdcall grGlideSetState(const void*);
GLIDE_API void __stdcall grGlideGetVertexLayout(void*);
GLIDE_API void __stdcall grGlideSetVertexLayout(const void*);
GLIDE_API void __stdcall grLfbWriteColorFormat(int);
GLIDE_API int __stdcall grLfbWriteRegion(int, uint, uint, int, uint, uint, int, int, const void*);
GLIDE_API void __stdcall grLoadGammaTable(uint, const uint32*, const uint32*, const uint32*);
GLIDE_API int __stdcall grQueryResolutions(const int*, int*);
GLIDE_API int __stdcall grReset(uint);
GLIDE_API void __stdcall grSstConfigPipeline(uint, uint32, uint32);
GLIDE_API int __stdcall grSstIsBusy();
GLIDE_API void __stdcall grSstOrigin(int);
GLIDE_API void __stdcall grSstPerfStats(uint32*);
GLIDE_API int __stdcall grSstVidMode(uint, void*);
GLIDE_API uint32 __stdcall grSstVideoLine();
GLIDE_API int __stdcall grSstVRetraceOn();
GLIDE_API int __stdcall grSstWinClose(int);
GLIDE_API void __stdcall grStippleMode(int);
GLIDE_API void __stdcall grStipplePattern(uint32);
GLIDE_API void __stdcall grTexCombine(int, int, int, int, int, int, int);
GLIDE_API void __stdcall grTexDownloadTablePartial(int, const void*, int, int);
GLIDE_API void __stdcall grTexFilterMode(int, int, int);
GLIDE_API void __stdcall grTexLodBiasValue(int, float);
GLIDE_API void __stdcall grTexMipMapMode(int, int, int);
GLIDE_API void __stdcall grTexMultibase(int, int);
GLIDE_API void __stdcall grTexMultibaseAddress(int, uint, uint32, uint, const GrTexInfo*);
GLIDE_API void __stdcall grVertexLayout(uint, int, int);
GLIDE_API void __stdcall grViewport(int, int, int, int);
GLIDE_API int __stdcall guEncodeRLE16(void*, const void*, uint, uint);

struct Vertex
{
    float x, y;
    uint32 color;
    float s, t;
    float w;
};

static void testQueries()
{
    int value[2] = {-1, -1};
    check(grGet(0x01, 4, nullptr), 0);
    check(grGet(0x01, sizeof(value), value), 1);
    check(value[0], -1);
    check(grGet(0x02, 4, value), 1);
    check(grGet(0xffff, 4, value), 0);
    check(value[0], -1);

    check(grGet(0x01, 4, value), 4);
    check(value[0], 16);
    check(value[1], -1);
    check(grGet(0x05, 4, value), 4);
    check(value[0], 256);
    check(grGet(0x15, 4, value), 4);
    check(value[0], 0x104);
    check(grGet(0x12, 4, value), 4);
    check(value[0], 8);
    check(grGet(0x23, 4, value), 4);
    check(value[0], 1);
    check(grGet(0x14, 4, value), 4);
    check(value[0], 0);

    check(grReset(0x01), 0);
    check(grReset(0x29), 1);
    check(std::string(grGetString(0xffff)), "ERROR");
    check(grGetProcAddress("unknown") == nullptr, true);
    check(grGetProcAddress("grSetNumPendingBuffers") != nullptr, true);

    typedef void (__stdcall *GetSize)(uint, uint*, uint*);
    auto getSize = reinterpret_cast<GetSize>(grGetProcAddress("guQueryResolutionXYExt"));
    check(getSize != nullptr, true);
    if(getSize) {
        uint width, height;
        getSize(10, &width, &height);
        check(width, 856);
        check(height, 480);
    }

    // the original libraries still have some functions of Glide 2 beside the numbers for grGet
    uint32 counters[] = {1, 1, 1, 1, 1};
    grSstPerfStats(counters);
    check(counters[4], 0);
    check(grSstIsBusy(), 0);
    check(grSstVideoLine() < 600, true);
    check(grSstVRetraceOn() <= 1, true);
    check(grSstVidMode(0, nullptr), 1);
    grSstConfigPipeline(0, 0, 0);
    check(guEncodeRLE16(nullptr, nullptr, 0, 0), 0);
}

static void testLayout()
{
    int size = 0;
    check(grGet(0x07, sizeof(size), &size), 4);
    check(size > 0, true);
    check(std::string(grGetString(0xa3)), "3Dfx Interactive");

    const int anything[] = {-1, -1, -1, -1};
    const int bytes = grQueryResolutions(anything, nullptr);
    std::vector<int> list(bytes / sizeof(int));
    check(grQueryResolutions(anything, list.data()), bytes);
    check(list[0], 0);
    check(list[3], 1);

    // a game can ask for every refresh rate and for a mode without a depth buffer
    const std::array<int, 4> query = {7, 3, 2, 0};
    std::array<int, 4> mode = {};
    check(grQueryResolutions(query.data(), mode.data()), sizeof(mode));
    check(mode == query, true);

    // when it does not ask, a resolution is not there several times
    const int allRefresh[] = {7, -1, 2, -1};
    check(grQueryResolutions(allRefresh, nullptr), sizeof(mode));

    grReset(0x29); // vertex parameters
    grVertexLayout(0x01, 0, 0); // every vertex has a position nevertheless
    grVertexLayout(0x30, offsetof(Vertex, color), 1);
    grVertexLayout(0x40, offsetof(Vertex, s), 1);
    grColorCombine(1, 0, 0, 2, 0); // iterated color
    std::vector<uint8> saved(size + 1, 0xcd);
    grGlideGetVertexLayout(saved.data());
    check(saved[size], 0xcd);
    const Vertex point = {20, 20, RED, 0, 255, 0};
    grVertexLayout(0x20, offsetof(Vertex, s), 1);
    grDrawVertexArrayContiguous(0, 1, &point, sizeof(point));
    check(getPixel(20, 20), 0x07e0);
    grGlideSetVertexLayout(saved.data());
}

static void testPrimitives()
{
    // Glide 3 uses a separate coordinate for mode one and leaves mode four disabled
    std::array<uint8, 64> fog = {};
    std::fill(fog.begin() + 4, fog.end(), 255);
    grFogTable(fog.data());
    grFogColorValue(BLUE);
    const Vertex point = {20, 20, RED, 0, 0, 0.5f};
    grVertexLayout(0x05, offsetof(Vertex, w), 1);
    grFogMode(1);
    grDrawPoint(&point);
    check(getPixel(20, 20), 0x001f);

    // a reset of the original parameters leaves the position and the separate fog coordinate enabled
    grReset(0x29);
    grVertexLayout(0x30, offsetof(Vertex, color), 1);
    grVertexLayout(0x40, offsetof(Vertex, s), 1);
    grDrawPoint(&point);
    check(getPixel(20, 20), 0x001f);
    grFogMode(4);
    grDrawPoint(&point);
    check(getPixel(20, 20), 0xf800);
    grFogMode(0);
    grVertexLayout(0x05, 0, 0);

    // two squares side by side
    const std::array<Vertex, 6> strip = {{{0, 0, RED}, {0, 10, RED}, {10, 0, RED}, {10, 10, RED}, {20, 0, RED}, {20, 10, RED}}};
    grBufferClear(0, 0, 0);

    // an unknown primitive does not submit any vertices
    grDrawVertexArrayContiguous(9, 3, strip.data(), sizeof(Vertex));
    check(getPixel(1, 1), 0);
    const void* unknown[] = {&strip[0], &strip[1], &strip[2]};
    grDrawVertexArray(0xff, 3, unknown);
    check(getPixel(1, 1), 0);

    grDrawVertexArrayContiguous(4, 6, strip.data(), sizeof(Vertex));
    for(const uint x : {1, 8, 11, 18}) {
        check(getPixel(x, 1), 0xf800);
        check(getPixel(x, 8), 0xf800);
    }

    // a pattern of 8 by 4 pixels leaves the other ones out, the highest bit of its lowest byte is the first pixel
    grBufferClear(0, 0, 0);
    grStipplePattern(0x0180);
    grStippleMode(1);
    grDrawVertexArrayContiguous(4, 6, strip.data(), sizeof(Vertex));
    grStippleMode(0);
    check(getPixel(0, 0), 0xf800);
    check(getPixel(1, 0), 0);
    check(getPixel(0, 1), 0);
    check(getPixel(7, 1), 0xf800);
    check(getPixel(8, 4), 0xf800);

    // an unknown mode disables stippling
    grStipplePattern(0);
    grStippleMode(3);
    grDrawPoint(&point);
    check(getPixel(20, 20), 0xf800);
    grStippleMode(0);

    // the card drops the value with which older games round their coordinates
    constexpr float SNAP = 3 << 18;
    const std::array<Vertex, 3> snapped = {{{SNAP + 70, SNAP + 40, GREEN}, {SNAP + 80, SNAP + 40, GREEN}, {SNAP + 70, SNAP + 50, GREEN}}};
    grDrawTriangle(&snapped[0], &snapped[1], &snapped[2]);
    check(getPixel(72, 42), 0x07e0);

    // all triangles of a strip face the same way, also when another call continues it
    const std::array<const void*, 3> rest = {&strip[3], &strip[4], &strip[5]};
    for(const int mode : {1, 2}) {
        grBufferClear(0, 0, 0);
        grCullMode(mode);
        grDrawVertexArrayContiguous(4, 3, strip.data(), sizeof(Vertex));
        grDrawVertexArray(7, 3, rest.data());

        for(const uint x : {1, 8, 11, 18})
            check(getPixel(x, x % 10), mode == 1 ? 0 : 0xf800);
    }

    grCullMode(0);

    const std::array<Vertex, 5> fan = {{{50, 50, GREEN}, {40, 40, GREEN}, {60, 40, GREEN}, {60, 60, GREEN}, {40, 60, GREEN}}};
    const std::array<const void*, 5> pointers = {&fan[0], &fan[1], &fan[2], &fan[3], &fan[4]};
    grBufferClear(0, 0, 0);
    grDrawVertexArray(5, 5, pointers.data());
    check(getPixel(50, 42), 0x07e0);
    check(getPixel(58, 50), 0x07e0);
    check(getPixel(50, 58), 0x07e0);
    check(getPixel(42, 50), 0);
}

static void testClipCoordinates()
{
    // the viewport starts with the whole screen
    std::array<int, 4> viewport = {};
    check(grGet(0x26, sizeof(viewport), viewport.data()), sizeof(viewport));
    check(viewport == std::array<int, 4>{0, 0, 640, 480}, true);

    // the library divides by w, the viewport turns the range from -1 to 1 into pixels
    const std::array<Vertex, 3> triangle = {{{-2, -2, BLUE, 0, 0, 2}, {6, -2, BLUE, 0, 0, 2}, {-2, 6, BLUE, 0, 0, 2}}};
    grBufferClear(0, 0, 0);
    grVertexLayout(0x03, offsetof(Vertex, w), 1);
    grCoordinateSpace(1);
    grDrawTriangle(&triangle[0], &triangle[1], &triangle[2]);
    check(getPixel(639, 479), 0x001f);

    // a common factor cancels when dividing by w, even when it resembles a rounding offset
    auto scaled = triangle;
    for(auto& vertex : scaled) {
        vertex.x *= 131072;
        vertex.y *= 131072;
        vertex.w *= 131072;
    }

    grBufferClear(0, 0, 0);
    grDrawTriangle(&scaled[0], &scaled[1], &scaled[2]);
    check(getPixel(639, 479), 0x001f);

    grBufferClear(0, 0, 0);
    grViewport(100, 100, 50, 50);
    grDepthRange(0.0f, 1.0f);
    int size = 0;
    check(grGet(0x06, 4, &size), 4);
    std::vector<uint8> state(size + 1, 0xcd);
    grGlideGetState(state.data());
    check(state[size], 0xcd);
    grViewport(0, 0, 20, 20);
    grCoordinateSpace(0);
    grReset(0x29);
    grGlideSetState(state.data());
    grGet(0x26, sizeof(viewport), viewport.data());
    check(viewport == std::array<int, 4>{100, 100, 50, 50}, true);
    grDrawTriangle(&triangle[0], &triangle[1], &triangle[2]);
    grCoordinateSpace(0);
    grVertexLayout(0x03, 0, 0);
    check(getPixel(100, 100), 0x001f);
    check(getPixel(149, 149), 0x001f);
    check(getPixel(99, 100), 0);
}

static void testDepth()
{
    // the w buffer takes 1 / w from the parameter Q, and from W when the library divides by it
    grDepthMask(1);
    grDepthBufferFunction(7); // always
    grDepthBufferMode(2);
    const std::array<Vertex, 3> divided = {{{0, 0, RED, 0, 0, 0.25f}, {20, 0, RED, 0, 0, 0.25f}, {0, 20, RED, 0, 0, 0.25f}}};
    grVertexLayout(0x04, offsetof(Vertex, w), 1);
    grDrawTriangle(&divided[0], &divided[1], &divided[2]);
    grVertexLayout(0x04, 0, 0);
    check(getPixel(5, 5, 2), 0x2000);

    const std::array<Vertex, 3> undivided = {{{-8, -8, RED, 0, 0, 8}, {8, -8, RED, 0, 0, 8}, {-8, 8, RED, 0, 0, 8}}};
    grVertexLayout(0x03, offsetof(Vertex, w), 1);
    grCoordinateSpace(1);
    grViewport(0, 0, 20, 20);
    grDrawTriangle(&undivided[0], &undivided[1], &undivided[2]);
    grCoordinateSpace(0);
    grVertexLayout(0x03, 0, 0);
    check(getPixel(5, 5, 2), 0x3000);
    grDepthBufferMode(0);
}

static void testPalette()
{
    // a palette component of three becomes zero in six bits
    const uint32 entry = 0x03ffffff;
    grTexDownloadTablePartial(3, &entry, 0, 0);
    const uint8 index = 0;
    const GrTexInfo info = {0, 0, 0, 5, &index};
    grTexDownloadMipMap(0, 0, 3, &info);
    grTexSource(0, 0, 3, &info);
    grTexCombine(0, 1, 0, 1, 0, 0, 0);
    grAlphaCombine(3, 8, 0, 1, 0);
    grAlphaTestFunction(4);
    grBufferClear(0, 0, 0);
    const Vertex point = {10, 10, RED};
    grDrawVertexArrayContiguous(0, 1, &point, sizeof(point));
    check(getPixel(10, 10), 0);
    grAlphaTestFunction(7);
}

static void testFrameBuffer()
{
    // a region always starts from the top, even while triangles use the lower left
    grBufferClear(0, 0, 0);
    grSstOrigin(1);
    grClipWindow(0, 0, 20, 8);
    const uint32 pixels[] = {RED, GREEN};
    check(grLfbWriteRegion(1, 0, 7, 5, 1, 2, 1, 4, pixels), 1);
    check(getPixel(0, 7), 0xf800);
    check(getPixel(0, 8), 0);
    grSstOrigin(0);
    grClipWindow(0, 0, 640, 480);
    grLfbWriteColorFormat(2);
    const uint32 blue = 0x0000ffff;
    check(grLfbWriteRegion(1, 0, 0, 4, 1, 1, 0, 4, &blue), 1);
    check(getPixel(0, 0), 0x001f);
    grLfbWriteColorFormat(0);

    // a write through the pixel pipeline also has a color before fog
    grBufferClear(WHITE, 0, 0);
    grFogColorValue(BLUE);
    grFogMode(3);
    grAlphaBlendFunction(4, 15, 4, 0);
    const uint32 colorAndDepth = 0xfffff800;
    check(grLfbWriteRegion(1, 0, 0, 12, 1, 1, 1, 4, &colorAndDepth), 1);
    grAlphaBlendFunction(4, 0, 4, 0);
    grFogMode(0);
    check(getPixel(0, 0), 0xf81f);

    // the pattern counts there as well
    grStipplePattern(0x20);
    grStippleMode(1);
    check(grLfbWriteRegion(1, 2, 0, 5, 2, 1, 1, 8, pixels), 1);
    check(grLfbWriteRegion(1, 2, 1, 5, 2, 1, 0, 8, pixels), 1);
    grStippleMode(0);
    check(getPixel(2, 0), 0xf800);
    check(getPixel(3, 0), 0xffff);
    check(getPixel(3, 1), 0x07e0);

    // depths alone take their color from a constant one
    const uint16 depth = 4567;
    grConstantColorValue(BLUE);
    grDepthBufferMode(1);
    grDepthBufferFunction(4); // greater
    grDepthMask(1);
    grBufferClear(WHITE, 0, 0);
    check(grLfbWriteRegion(2, 4, 0, 15, 1, 1, 1, 2, &depth), 1);
    check(getPixel(4, 0), 0x001f);
    check(getPixel(4, 0, 2), depth);
    grConstantColorValue(RED);
    check(grLfbWriteRegion(2, 4, 0, 15, 1, 1, 1, 2, &depth), 1);
    check(getPixel(4, 0), 0x001f);

    // a constant depth must compare equal to the same value from a clear or a direct write
    const uint16 same = 257;
    grBufferClear(BLACK, 0, same);
    check(grLfbWriteRegion(2, 1, 0, 15, 1, 1, 0, 2, &same), 1);
    grDepthBufferFunction(2); // equal
    grLfbConstantDepth(same);
    check(grLfbWriteRegion(1, 0, 0, 5, 2, 1, 1, 8, pixels), 1);
    check(getPixel(0, 0), 0xf800);
    check(getPixel(1, 0), 0x07e0);
    grDepthBufferMode(0);
    grDepthMask(0);

    // a game can wait for the card or the beam between writes to the same pixel
    grBufferClear(BLACK, 0, 0);
    grAlphaBlendFunction(4, 4, 4, 0);
    GrLfbInfo info = {sizeof(info)};
    check(grLfbLock(1, 1, 0, 0, 1, &info), 1);
    auto* const line = static_cast<uint16*>(info.data);
    int status[2];
    line[0] = 0xf800;
    check(grGet(0x08, 4, status), 4); // GR_IS_BUSY
    line[0] = 0x07e0;
    check(grGet(0x25, 8, status), 8); // GR_VIDEO_POSITION
    line[0] = 0x001f;
    check(grGet(0x14, 4, status), 4); // GR_PENDING_BUFFERSWAPS
    line[0] = 0;
    check(grLfbUnlock(1, 1), 1);
    check(getPixel(0, 0), 0xffff);
    grAlphaBlendFunction(4, 0, 4, 0);

    // red in the old order and blue in the saved one have the same bits
    int size = 0;
    check(grGet(0x06, 4, &size), 4);
    std::vector<uint8> state(size);
    grGlideGetState(state.data());
    grBufferClear(RED, 0, 0);
    grLfbWriteColorFormat(1);
    check(grLfbLock(1, 1, 0, 0, 1, &info), 1);
    grGlideSetState(state.data());
    static_cast<uint16*>(info.data)[0] = 0x001f;
    check(grLfbUnlock(1, 1), 1);
    check(getPixel(0, 0), 0x001f);
}

// returns a function which a game can only reach by its name
template<typename F>
static F* getFunction(const char* name)
{
    auto* const function = reinterpret_cast<F*>(grGetProcAddress(name));
    check(function != nullptr, true);
    return function;
}

static void testExtensions()
{
    check(std::string(grGetString(0xa0)), "CHROMARANGE TEXCHROMA TEXMIRROR PALETTE6666 FOGCOORD RESOLUTION");

    auto* const setMode = getFunction<void __stdcall(int)>("grChromaRangeModeExt");
    auto* const setRange = getFunction<void __stdcall(uint32, uint32, int)>("grChromaRangeExt");
    auto* const setTextureMode = getFunction<void __stdcall(int, int)>("grTexChromaModeExt");
    auto* const setTextureRange = getFunction<void __stdcall(int, uint32, uint32, int)>("grTexChromaRangeExt");
    auto* const downloadTable = getFunction<void __stdcall(int, int, const void*)>("grTexDownloadTableExt");
    auto* const getText = getFunction<const char* __stdcall(const char*)>("grGetRegistryOrEnvironmentStringExt");
    auto* const drawLine = getFunction<void __stdcall(const void*, const void*)>("grDrawTextureLineExt");

    if(g_failures)
        return;

    // a pixel is left out when all its channels lie between those of two colors, which may have any order
    const auto draw = [](uint32 color) {
        const Vertex point = {12, 12, color};
        grBufferClear(BLUE, 0, 0);
        grDrawPoint(&point);
        return getPixel(12, 12);
    };

    grColorCombine(3, 8, 0, 0, 0); // iterated color as the other one
    setRange(0xff40a010, 0xff80600f, 0);
    setMode(1);
    check(draw(0xff408010), 0x001f);
    check(draw(0xff80a00f), 0x001f);
    check(draw(0xff818010), 0x8402);
    check(draw(0xff608011), 0x6402);

    // it does not need the color key and that one does not need the range
    grChromakeyMode(1);
    setMode(0);
    check(draw(0xff408010), 0x4402);
    check(draw(0xff40a010), 0x001f);
    grChromakeyMode(0);
    check(draw(0xff40a010), 0x4502);

    // a unit makes the texels in its own range transparent before it blends them
    std::array<uint16, 8 * 8> texels;
    for(uint i = 0; i < texels.size(); i++)
        texels[i] = i & 4 ? 0x07e0 : 0xf800;

    const GrTexInfo info = {3, 3, 0, 0xa, texels.data()};
    grTexDownloadMipMap(0, 0, 3, &info);
    grTexSource(0, 0, 3, &info);
    grTexFilterMode(0, 1, 1);
    grTexCombine(0, 1, 0, 1, 0, 0, 0);
    grColorCombine(3, 8, 0, 1, 0); // texture alone
    grAlphaCombine(3, 8, 0, 1, 0);
    grAlphaBlendFunction(4, 5, 4, 0);

    const auto drawTexture = [](uint x) {
        const std::array<Vertex, 4> square = {{{0, 0, WHITE, 0, 0}, {16, 0, WHITE, 256, 0}, {16, 16, WHITE, 256, 256}, {0, 16, WHITE, 0, 256}}};
        grBufferClear(BLUE, 0, 0);
        grDrawVertexArrayContiguous(5, 4, square.data(), sizeof(Vertex));
        return getPixel(x, 8);
    };

    check(drawTexture(14), 0x07e0);
    setTextureRange(0, 0xff10ff10, 0xff00f000, 0);
    check(drawTexture(14), 0x07e0);
    setTextureMode(0, 1);
    check(drawTexture(2), 0xf800);
    check(drawTexture(14), 0x001f);
    check(drawTexture(8) & 0x07e0, 0);
    setTextureMode(0, 0);
    check(drawTexture(14), 0x07e0);
    grAlphaBlendFunction(4, 0, 4, 0);
    grTexFilterMode(0, 0, 0);

    // a line takes the width of the texture across its single pixel
    std::ranges::fill(texels, 0xf800);
    std::fill_n(texels.begin() + 2, 4, 0x07e0);
    grTexDownloadMipMap(0, 0, 3, &info);
    grVertexLayout(0x40, 0, 0);
    grBufferClear(BLUE, 0, 0);
    const Vertex left = {20.5f, 30.5f, WHITE}, right = {30.5f, 30.5f, WHITE}, down = {20.5f, 40.5f, WHITE};
    drawLine(&left, &right);
    drawLine(&down, &left);
    check(getPixel(25, 30), 0x07e0);
    check(getPixel(20, 35), 0x07e0);
    grVertexLayout(0x40, offsetof(Vertex, s), 1);

    // an older function names the unit, but both get the table
    std::array<uint32, 256> palette = {GREEN};
    downloadTable(1, 2, palette.data());
    const uint8 index = 0;
    const GrTexInfo paletteInfo = {0, 0, 0, 5, &index};
    grTexDownloadMipMap(0, 0, 3, &paletteInfo);
    grTexSource(0, 0, 3, &paletteInfo);
    check(draw(WHITE), 0x07e0);

    SetEnvironmentVariableA("RASTERMANCER_TEST", "1");
    check(std::string(getText("RASTERMANCER_TEST")), "1");
    check(getText("RASTERMANCER_NOTHING") == nullptr, true);
}

static void testSplitTexture()
{
    // sizes and aspect ratios are logarithms, the even levels are in the first unit and the odd ones in the second
    std::vector<uint16> texels(16 * 16 + 8 * 8, 0xf800);
    std::fill_n(texels.begin() + 16 * 16, 8 * 8, 0x001f);
    const GrTexInfo info = {3, 4, 0, 0xa, texels.data()};
    check(grTexTextureMemRequired(1, &info), 16 * 16 * 2);
    check(grTexTextureMemRequired(2, &info), 8 * 8 * 2);

    // the card does not have this aspect ratio
    const GrTexInfo narrow = {0, 8, 4, 0, nullptr};
    check(grTexTextureMemRequired(3, &narrow), 0);
    for(int unit = 0; unit < 2; unit++) {
        grTexDownloadMipMap(unit, 0, unit + 1, &info);
        grTexSource(unit, 0, unit + 1, &info);
        grTexMipMapMode(unit, 1, 1);
    }

    // the units blend by the fraction of the level: this square needs the one halfway between both
    grColorCombine(3, 8, 0, 1, 0); // texture alone
    grTexCombine(1, 1, 0, 1, 0, 0, 0);
    grTexCombine(0, 7, 5, 7, 5, 0, 0);

    const auto drawSquare = [](float size) {
        const std::array<Vertex, 4> square = {{{0, 0, RED, 0, 0}, {size, 0, RED, 256, 0}, {size, size, RED, 256, 256}, {0, size, RED, 0, 256}}};
        grBufferClear(0, 0, 0);
        grDrawVertexArrayContiguous(5, 4, square.data(), sizeof(Vertex));
        return getPixel(1, 1);
    };

    const auto isHalfway = [](uint16 pixel) { return std::abs((pixel >> 11) - 16) <= 2 && std::abs((pixel & 0x1f) - 16) <= 2; };
    check(isHalfway(drawSquare(16.0f / 1.41421356f)), true);

    // everything which is even smaller has the color of the smallest level
    check(drawSquare(4.0f), 0x001f);

    // a disabled mipmap fixes the LOD used by the combiner as well
    for(int unit = 0; unit < 2; unit++)
        grTexMipMapMode(unit, 0, 0);

    check(drawSquare(4.0f), 0xf800);
    for(int unit = 0; unit < 2; unit++)
        grTexMipMapMode(unit, 1, 1);

    // a bias of half a level has the same effect as the smaller square
    grTexLodBiasValue(0, 0.5f);
    grTexLodBiasValue(1, 0.5f);
    check(isHalfway(drawSquare(16.0f)), true);

    // the six-bit bias wraps at sixteen levels
    grTexLodBiasValue(0, 16.0f);
    grTexLodBiasValue(1, 16.0f);
    check(drawSquare(16.0f), 0xf800);
    grTexLodBiasValue(0, 0.39f);
    grTexLodBiasValue(1, 0.39f);
    check(isHalfway(drawSquare(16.0f)), true);
    grTexLodBiasValue(0, 0.0f);

    // the ranges of the levels with a base of their own start with the smallest ones here
    std::ranges::fill(texels, 0x07e0);
    grTexDownloadMipMap(0, 0x10000, 1, &info);
    grTexCombine(0, 1, 0, 1, 0, 0, 0);
    grTexMultibaseAddress(0, 0, 0x10000, 1, &info);
    check(drawSquare(16.0f), 0xf800);
    grTexMultibase(0, 1);
    check(drawSquare(16.0f), 0x07e0);
    grTexMultibase(0, 0);
    check(drawSquare(16.0f), 0xf800);
}

int main(int argc, char** argv)
{
    const HWND window = setUp(argc, argv);
    grGlideInit();
    testQueries();
    check(grSstWinClose(0), 0);

    // a game may draw and change the state before it has a window, nothing happens then
    const Vertex early = {};
    grDrawTriangle(&early, &early, &early);
    grColorCombine(1, 0, 0, 2, 0);
    grBufferClear(0, 0, 0);
    const int context = grSstWinOpen(window, 7, 0, 0, 0, 2, 1);
    check(context != 0, true);
    testLayout();
    testPrimitives();
    testClipCoordinates();
    testDepth();
    testFrameBuffer();
    testPalette();
    testExtensions();
    testSplitTexture();

    // a gamma table without entries changes nothing and reads none
    grLoadGammaTable(0, nullptr, nullptr, nullptr);
    check(grSstWinClose(context), 1);
    check(grSstWinClose(context), 0);
    grGlideShutdown();
    return g_failures;
}
