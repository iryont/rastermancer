/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "glide.h"

#include <bit>
#include <cfloat>

// the functions which only Glide 2 has or which differ from those of Glide 3

struct GrVertex
{
    float x, y, z;
    float red, green, blue;
    float ooz;
    float alpha;
    float oow;
    Vertex::Unit units[2];
};

struct GrHwConfiguration
{
    struct Unit
    {
        int revision, memory;
    };

    struct Board
    {
        int type, memory, revision, unitCount, interleaved;
        Unit units[2];
    };

    int count;
    Board boards[4];
};

// a game reserves 312 bytes for the state, too few for the numbers of the pixel state as the shader reads them, so they are half as long here
struct SavedState
{
    static constexpr size_t COUNT = sizeof(PixelState) / sizeof(uint);

    std::array<uint16, COUNT> pixel;
    std::array<uint8, sizeof(State) - sizeof(PixelState)> rest; // follows the pixel state in the memory
};

static_assert(sizeof(SavedState) <= 312);

GLIDE_API void __stdcall guTexMemReset();

enum Hint : uint8
{
    GR_HINT_STWHINT = 0,
    GR_HINT_FPUPRECISION = 2,
    GR_STWHINT_W_DIFF_TMU0 = 1 << 1,
    GR_STWHINT_W_DIFF_TMU1 = 1 << 3,
    GR_STWHINT_ST_DIFF_TMU1 = 1 << 4,
};

// Glide 2 counts the sizes of a level and the aspect ratios the other way round
TextureSource glide::getTextureSource(uint32 address, uint evenOdd, const GrTexInfo& info)
{
    return TextureSource::create(address, 8 - info.smallLod, 8 - info.largeLod, 3 - info.aspectRatio, info.format, evenOdd);
}

void glide::resetVersionState()
{
    guTexMemReset();
}

static Vertex getVertex(const GrVertex& vertex)
{
    // the units share their coordinates unless a hint tells that they differ or the first one does not need any
    const State& state = g_voodoo.getState();
    const bool differs = state.hints & GR_STWHINT_ST_DIFF_TMU1 || !state.pixel.units[0].readsTexture;

    Vertex result = {
        .x = glide::unsnap(vertex.x),
        .y = glide::unsnap(vertex.y),
        .z = vertex.ooz,
        .oow = vertex.oow,
        .red = vertex.red,
        .green = vertex.green,
        .blue = vertex.blue,
        .alpha = vertex.alpha,
        .units = {vertex.units[0], differs ? vertex.units[1] : vertex.units[0]},
    };

    if(!(state.hints & GR_STWHINT_W_DIFF_TMU0))
        result.units[0].oow = vertex.oow;

    result.units[1].oow = state.hints & GR_STWHINT_W_DIFF_TMU1 ? vertex.units[1].oow : result.units[0].oow;
    if(state.usesFlatColor) {
        result.red = state.flatColor[0];
        result.green = state.flatColor[1];
        result.blue = state.flatColor[2];
    }

    return result;
}

GLIDE_API void __stdcall grGlideGetState(SavedState* result)
{
    const State& state = g_voodoo.getState();
    std::ranges::copy(std::bit_cast<std::array<uint, SavedState::COUNT>>(state.pixel), result->pixel.begin());
    std::memcpy(result->rest.data(), &state.pixel + 1, sizeof(result->rest));
}

GLIDE_API void __stdcall grGlideSetState(const SavedState* saved)
{
    g_voodoo.storeLocks();
    g_voodoo.flush();

    State& state = g_voodoo.getState();
    std::array<uint, SavedState::COUNT> numbers;
    std::ranges::copy(saved->pixel, numbers.begin());
    state.pixel = std::bit_cast<PixelState>(numbers);
    std::memcpy(&state.pixel + 1, saved->rest.data(), sizeof(saved->rest));

    // the order of the channels in an open lock belongs to the state
    g_voodoo.reloadLocks();
}

GLIDE_API void __stdcall grGlideGetVersion(char* version)
{
    strcpy_s(version, 80, "2.56");
}

GLIDE_API void __stdcall grGlideShamelessPlug(int)
{
}

GLIDE_API void __stdcall grHints(uint type, uint32 hints)
{
    if(type == GR_HINT_STWHINT)
        g_voodoo.getState().hints = hints;
#ifdef _M_IX86
    // the game means its own calculations: they are faster with single precision, and double precision also turns their exceptions off
    if(type == GR_HINT_FPUPRECISION) {
        uint control;
        __control87_2(hints ? _PC_53 | _MCW_EM : _PC_24, hints ? _MCW_PC | _MCW_EM : _MCW_PC, &control, nullptr);
    }
#endif
}

GLIDE_API int __stdcall grSstQueryHardware(GrHwConfiguration* configuration)
{
    const int memory = TextureMemory::SIZE >> 20;
    *configuration = {1, {{.memory = 4, .revision = Voodoo::REVISION, .unitCount = 2, .units = {{1, memory}, {1, memory}}}}};
    return 1;
}

GLIDE_API int __stdcall grSstQueryBoards(GrHwConfiguration* configuration)
{
    configuration->count = 1;
    return 1;
}

GLIDE_API void __stdcall grSstWinClose()
{
    g_voodoo.close();
}

GLIDE_API int __stdcall grSstControl(uint)
{
    return 1;
}

GLIDE_API int __stdcall grSstDetectResources()
{
    return 1;
}

GLIDE_API void __stdcall grSstIdle()
{
    g_voodoo.storeLocks();
    g_voodoo.flush();
}

GLIDE_API uint32 __stdcall grSstStatus()
{
    // the lowest bits tell how much room the command queue has, the next one is off while the beam returns
    return 0x0ffff03f | (grSstVRetraceOn() ? 0 : 0x40);
}

GLIDE_API uint32 __stdcall grSstScreenWidth()
{
    const RECT area = g_voodoo.getScreen().getGameArea();
    return area.right - area.left;
}

GLIDE_API uint32 __stdcall grSstScreenHeight()
{
    const RECT area = g_voodoo.getScreen().getGameArea();
    return area.bottom - area.top;
}

GLIDE_API void __stdcall grSstResetPerfStats()
{
}

GLIDE_API void __stdcall grTriStats(uint32* processed, uint32* drawn)
{
    *processed = *drawn = 0;
}

GLIDE_API void __stdcall grResetTriStats()
{
}

GLIDE_API int __stdcall grBufferNumPending()
{
    g_voodoo.storeLocks();
    return 0;
}

GLIDE_API void __stdcall grConstantColorValue4(float, float red, float green, float blue)
{
    // despite its name this is not the color of grConstantColorValue
    g_voodoo.getState().flatColor = {red, green, blue};
}

GLIDE_API void __stdcall grFogMode(uint mode)
{
    // iterated alpha has another number in Glide 3
    if((mode & 0xff) == 1)
        mode += GR_FOG_WITH_ITERATED_ALPHA_EXT - 1;
    else if((mode & 0xff) > GR_FOG_WITH_ITERATED_Z)
        mode = 0;

    g_voodoo.set(g_voodoo.getState().pixel.fogMode, mode);
}

GLIDE_API void __stdcall grGammaCorrectionValue(float value)
{
    guGammaCorrectionRGB(value, value, value);
}

GLIDE_API void __stdcall grDrawPoint(const GrVertex* a)
{
    g_voodoo.drawPoint(getVertex(*a));
}

GLIDE_API void __stdcall grDrawLine(const GrVertex* a, const GrVertex* b)
{
    g_voodoo.drawLine(getVertex(*a), getVertex(*b));
}

GLIDE_API void __stdcall grDrawTriangle(const GrVertex* a, const GrVertex* b, const GrVertex* c)
{
    g_voodoo.drawTriangle(getVertex(*a), getVertex(*b), getVertex(*c));
}

GLIDE_API void __stdcall grDrawPolygon(int count, const int* indices, const GrVertex* vertices)
{
    for(int i = 2; i < count; i++)
        grDrawTriangle(&vertices[indices[0]], &vertices[indices[i - 1]], &vertices[indices[i]]);
}

GLIDE_API void __stdcall grDrawPolygonVertexList(int count, const GrVertex* vertices)
{
    for(int i = 2; i < count; i++)
        grDrawTriangle(&vertices[0], &vertices[i - 1], &vertices[i]);
}

GLIDE_API void __stdcall grDrawPlanarPolygon(int count, const int* indices, const GrVertex* vertices)
{
    grDrawPolygon(count, indices, vertices);
}

GLIDE_API void __stdcall grDrawPlanarPolygonVertexList(int count, const GrVertex* vertices)
{
    grDrawPolygonVertexList(count, vertices);
}

// the settings of the player decide about smooth edges, so the functions for them are the ordinary ones

GLIDE_API void __stdcall grAADrawPoint(const GrVertex* a)
{
    grDrawPoint(a);
}

GLIDE_API void __stdcall grAADrawLine(const GrVertex* a, const GrVertex* b)
{
    grDrawLine(a, b);
}

GLIDE_API void __stdcall grAADrawTriangle(const GrVertex* a, const GrVertex* b, const GrVertex* c, int, int, int)
{
    grDrawTriangle(a, b, c);
}

GLIDE_API void __stdcall grAADrawPolygon(int count, const int* indices, const GrVertex* vertices)
{
    grDrawPolygon(count, indices, vertices);
}

GLIDE_API void __stdcall grAADrawPolygonVertexList(int count, const GrVertex* vertices)
{
    grDrawPolygonVertexList(count, vertices);
}

// the clip window already cuts everything off which these functions would

GLIDE_API void __stdcall guDrawTriangleWithClip(const GrVertex* a, const GrVertex* b, const GrVertex* c)
{
    grDrawTriangle(a, b, c);
}

GLIDE_API void __stdcall guAADrawTriangleWithClip(const GrVertex* a, const GrVertex* b, const GrVertex* c)
{
    grDrawTriangle(a, b, c);
}

GLIDE_API void __stdcall guDrawPolygonVertexListWithClip(int count, const GrVertex* vertices)
{
    grDrawPolygonVertexList(count, vertices);
}

GLIDE_API int __stdcall grLfbWriteRegion(uint buffer, uint x, uint y, uint format, uint width, uint height, int stride, const uint8* data)
{
    return g_voodoo.writeRegion(buffer, x, y, format, width, height, false, stride, data);
}

// in Glide 2.1 both copy through the pointer for which the game has asked

GLIDE_API void __stdcall guFbReadRegion(int x, int y, int width, int height, uint8* data, int stride)
{
    if(!g_voodoo.copyLocked(GR_LFB_READ_ONLY, x, y, width, height, stride, data))
        g_voodoo.readRegion(GR_BUFFER_BACKBUFFER, x, y, GR_LFBWRITEMODE_565, GR_COLORFORMAT_ARGB, width, height, stride, data);
}

GLIDE_API void __stdcall guFbWriteRegion(int x, int y, int width, int height, const uint8* data, int stride)
{
    if(!g_voodoo.copyLocked(GR_LFB_WRITE_ONLY, x, y, width, height, stride, const_cast<uint8*>(data)))
        grLfbWriteRegion(GR_BUFFER_BACKBUFFER, x, y, GR_LFBWRITEMODE_565, width, height, stride, data);
}

GLIDE_API void __stdcall grTexDownloadTablePartial(int, uint table, const void* data, int first, int last)
{
    g_voodoo.writeTextureTable(table, data, first, last);
}

GLIDE_API void __stdcall grTexDownloadTable(int unit, uint table, const void* data)
{
    grTexDownloadTablePartial(unit, table, data, 0, 255);
}

GLIDE_API void __stdcall grTexMultibaseAddress(int unit, uint range, uint32 address, uint, const GrTexInfo*)
{
    glide::setTextureBase(unit, 8 - range, address);
}

GLIDE_API void __stdcall grTexNCCTable(int unit, uint table)
{
    if(!glide::hasUnit(unit))
        return;

    g_voodoo.set(g_voodoo.getState().sources[unit].settings.nccTable, table == GR_TEXTABLE_NCC1);
}
