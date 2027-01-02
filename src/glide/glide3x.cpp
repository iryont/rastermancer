/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "glide.h"
#include "texturefile.h"

// the functions which only Glide 3 has or which differ from those of Glide 2

enum VertexParameter : uint8
{
    GR_PARAM_XY = 0x01,
    GR_PARAM_Z = 0x02,
    GR_PARAM_W = 0x03,
    GR_PARAM_Q = 0x04,
    GR_PARAM_FOG_EXT = 0x05,
    GR_PARAM_A = 0x10,
    GR_PARAM_RGB = 0x20,
    GR_PARAM_PARGB = 0x30,
    GR_PARAM_ST0 = 0x40,
    GR_PARAM_ST1 = 0x41,
    GR_PARAM_Q0 = 0x50,
    GR_PARAM_Q1 = 0x51,
    GR_PARAM_COUNT = 0x52,
};

enum Primitive : uint8
{
    GR_POINTS = 0,
    GR_LINE_STRIP = 1,
    GR_LINES = 2,
    GR_POLYGON = 3,
    GR_TRIANGLE_STRIP = 4,
    GR_TRIANGLE_FAN = 5,
    GR_TRIANGLES = 6,
    GR_TRIANGLE_STRIP_CONTINUE = 7,
    GR_TRIANGLE_FAN_CONTINUE = 8,
};

enum Property : uint8
{
    GR_BITS_DEPTH = 0x01,
    GR_BITS_RGBA = 0x02,
    GR_FIFO_FULLNESS = 0x03,
    GR_FOG_TABLE_ENTRIES = 0x04,
    GR_GAMMA_TABLE_ENTRIES = 0x05,
    GR_GLIDE_STATE_SIZE = 0x06,
    GR_GLIDE_VERTEXLAYOUT_SIZE = 0x07,
    GR_IS_BUSY = 0x08,
    GR_LFB_PIXEL_PIPE = 0x09,
    GR_MAX_TEXTURE_SIZE = 0x0a,
    GR_MAX_TEXTURE_ASPECT_RATIO = 0x0b,
    GR_MEMORY_FB = 0x0c,
    GR_MEMORY_TMU = 0x0d,
    GR_MEMORY_UMA = 0x0e,
    GR_NUM_BOARDS = 0x0f,
    GR_NON_POWER_OF_TWO_TEXTURES = 0x10,
    GR_NUM_FB = 0x11,
    GR_NUM_SWAP_HISTORY_BUFFER = 0x12,
    GR_NUM_TMU = 0x13,
    GR_PENDING_BUFFERSWAPS = 0x14,
    GR_REVISION_FB = 0x15,
    GR_REVISION_TMU = 0x16,
    GR_STATS_LINES = 0x17,
    GR_STATS_PIXELS_OUT = 0x1c,
    GR_STATS_PIXELS = 0x1d,
    GR_STATS_POINTS = 0x1e,
    GR_STATS_TRIANGLES_IN = 0x1f,
    GR_STATS_TRIANGLES_OUT = 0x20,
    GR_STATS_TRIANGLES = 0x21,
    GR_SWAP_HISTORY = 0x22,
    GR_SUPPORTS_PASSTHRU = 0x23,
    GR_TEXTURE_ALIGN = 0x24,
    GR_VIDEO_POSITION = 0x25,
    GR_VIEWPORT = 0x26,
    GR_WDEPTH_MIN_MAX = 0x27,
    GR_ZDEPTH_MIN_MAX = 0x28,
    GR_VERTEX_PARAMETER = 0x29, // only for grReset
    GR_BITS_GAMMA = 0x2a,
    GR_EXTENSION = 0xa0,
    GR_HARDWARE = 0xa1,
    GR_RENDERER = 0xa2,
    GR_VENDOR = 0xa3,
    GR_VERSION = 0xa4,
};

struct GrResolution
{
    uint32 resolution, refreshRate;
    uint32 colorBuffers, auxBuffers;
};

// offsets of the values in a vertex of the game, a value which it does not have is at -1
struct Layout
{
    Layout() {
        std::ranges::fill(offsets, -1);

        // every vertex has a position, a game does not have to enable it
        offsets[GR_PARAM_XY] = 0;
    }

    int offsets[GR_PARAM_COUNT];
};

// turns the coordinates of a vertex into pixels when the game leaves that to the library
struct Transform
{
    bool enabled = false;
    float x = 0.0f, y = 0.0f, width = 0.0f, height = 0.0f;
    float nearest = 0.0f, farthest = 1.0f;
};

// vertices which the next ones of a strip or a fan belong to, a game can continue both with another call
struct History
{
    Vertex first;
    Vertex last[2]; // the ones with an even and with an odd index
    uint count = 0;
};

struct SavedState
{
    State state;
    Layout layout;
    Transform transform;
};

static Layout s_layout;
static Transform s_transform;
static History s_history;

TextureSource glide::getTextureSource(uint32 address, uint evenOdd, const GrTexInfo& info)
{
    return TextureSource::create(address, info.smallLod, info.largeLod, info.aspectRatio, info.format, evenOdd);
}

void glide::resetVersionState()
{
    s_layout = {};
    s_transform = {.width = static_cast<float>(g_voodoo.getWidth()), .height = static_cast<float>(g_voodoo.getHeight())};
    s_history = {};
}

static Vertex getVertex(const void* vertex)
{
    static constexpr float ZEROS[] = {0.0f, 0.0f};
    static constexpr float ONES[] = {1.0f};
    static constexpr float WHITE[] = {255.0f, 255.0f, 255.0f};

    // a value which the vertex does not have falls back to a more general one,
    // the coordinates of the units do not use the general Q when the library divides them by w
    const auto* data = static_cast<const uint8*>(vertex);
    const auto get = [&](uint parameter, const float* fallback) { return s_layout.offsets[parameter] < 0 ? fallback : reinterpret_cast<const float*>(data + s_layout.offsets[parameter]); };
    const float* xy = get(GR_PARAM_XY, ZEROS);
    const float* q = get(GR_PARAM_Q, ONES);
    const float* q0 = get(GR_PARAM_Q0, s_transform.enabled ? ONES : q);
    const float* q1 = get(GR_PARAM_Q1, q0);
    const float* st0 = get(GR_PARAM_ST0, ZEROS);
    const float* st1 = get(GR_PARAM_ST1, st0);
    const float* rgb = get(GR_PARAM_RGB, WHITE);

    Vertex result = {
        .x = xy[0],
        .y = xy[1],
        .z = *get(GR_PARAM_Z, ZEROS),
        .oow = *q,
        .red = rgb[0],
        .green = rgb[1],
        .blue = rgb[2],
        .alpha = *get(GR_PARAM_A, WHITE),
        .units = {{st0[0], st0[1], *q0}, {st1[0], st1[1], *q1}},
        .fog = *get(GR_PARAM_FOG_EXT, q),
    };

    if(s_transform.enabled) {
        const float oow = 1.0f / *get(GR_PARAM_W, ONES);
        result.x = s_transform.x + (result.x * oow + 1.0f) * s_transform.width / 2.0f;
        result.y = s_transform.y + (result.y * oow + 1.0f) * s_transform.height / 2.0f;
        result.z = (s_transform.nearest + (result.z * oow + 1.0f) * (s_transform.farthest - s_transform.nearest) / 2.0f) * 65535.0f;
        result.oow *= oow;
        result.fog *= oow;

        for(float* color : {&result.red, &result.green, &result.blue, &result.alpha})
            *color *= 255.0f;

        for(uint i = 0; i < 2; i++) {
            const auto& unit = g_voodoo.getState().values.units[i];
            result.units[i].s *= oow / unit.scaleS;
            result.units[i].t *= oow / unit.scaleT;
            result.units[i].oow *= oow;
        }
    } else {
        result.x = glide::unsnap(result.x);
        result.y = glide::unsnap(result.y);
    }

    if(s_layout.offsets[GR_PARAM_PARGB] >= 0) {
        const uint8* bgra = data + s_layout.offsets[GR_PARAM_PARGB];
        result.blue = bgra[0];
        result.green = bgra[1];
        result.red = bgra[2];
        result.alpha = bgra[3];
    }

    return result;
}

template<typename F>
static void drawVertices(uint mode, uint count, const F& getAddress)
{
    if(mode > GR_TRIANGLE_FAN_CONTINUE)
        return;

    if(mode != GR_TRIANGLE_STRIP_CONTINUE && mode != GR_TRIANGLE_FAN_CONTINUE)
        s_history.count = 0;

    for(uint index = 0; index < count; index++) {
        const uint i = s_history.count++;
        const Vertex vertex = getVertex(getAddress(index));
        const Vertex& previous = s_history.last[1 - i % 2];
        if(i == 0)
            s_history.first = vertex;

        switch(mode) {
            case GR_POINTS:
                g_voodoo.drawPoint(vertex);
                break;
            case GR_LINE_STRIP:
                if(i > 0)
                    g_voodoo.drawLine(previous, vertex);
                break;
            case GR_LINES:
                if(i % 2 == 1)
                    g_voodoo.drawLine(previous, vertex);
                break;
            case GR_TRIANGLES:
                if(i % 3 == 2)
                    g_voodoo.drawTriangle(s_history.last[i % 2], previous, vertex);
                break;
            case GR_TRIANGLE_STRIP:
            case GR_TRIANGLE_STRIP_CONTINUE:
                // taking the vertex with the even index first makes all triangles face the same way
                if(i > 1)
                    g_voodoo.drawTriangle(s_history.last[0], s_history.last[1], vertex);
                break;
            default:
                if(i > 1)
                    g_voodoo.drawTriangle(s_history.first, previous, vertex);
                break;
        }

        s_history.last[i % 2] = vertex;
    }
}

GLIDE_API void __stdcall grGlideGetState(SavedState* result)
{
    *result = {g_voodoo.getState(), s_layout, s_transform};
}

GLIDE_API void __stdcall grGlideSetState(const SavedState* value)
{
    g_voodoo.storeLocks();
    g_voodoo.flush();

    g_voodoo.getState() = value->state;
    s_layout = value->layout;
    s_transform = value->transform;

    // the order of the channels in an open lock belongs to the state
    g_voodoo.reloadLocks();
}

GLIDE_API void __stdcall grGlideGetVertexLayout(Layout* result)
{
    *result = s_layout;
}

GLIDE_API void __stdcall grGlideSetVertexLayout(const Layout* value)
{
    s_layout = *value;
}

GLIDE_API uint32 __stdcall grGet(uint property, uint size, int* values)
{
    if(!values)
        return 0;

    const auto write = [&](std::initializer_list<int> result) -> uint32 {
        const uint resultSize = static_cast<uint>(result.size() * sizeof(int));

        // Voodoo 2 recognizes the query but leaves the buffer alone unless its size matches exactly
        if(size != resultSize)
            return 1;

        std::ranges::copy(result, values);
        return resultSize;
    };

    switch(property) {
        case GR_BITS_DEPTH:
            return write({16});
        case GR_BITS_RGBA:
            return write({5, 6, 5, 0});
        case GR_BITS_GAMMA:
        case GR_NUM_SWAP_HISTORY_BUFFER:
        case GR_TEXTURE_ALIGN:
            return write({8});
        case GR_FIFO_FULLNESS:
            return write({0, 0});
        case GR_SWAP_HISTORY:
            return write({0, 0, 0, 0, 0, 0, 0, 0});
        case GR_FOG_TABLE_ENTRIES:
            return write({64});
        case GR_GAMMA_TABLE_ENTRIES:
        case GR_MAX_TEXTURE_SIZE:
            return write({256});
        case GR_GLIDE_STATE_SIZE:
            return write({sizeof(SavedState)});
        case GR_GLIDE_VERTEXLAYOUT_SIZE:
            return write({sizeof(Layout)});
        case GR_MAX_TEXTURE_ASPECT_RATIO:
            return write({3});
        case GR_MEMORY_FB:
        case GR_MEMORY_TMU:
            return write({TextureMemory::SIZE});
        case GR_LFB_PIXEL_PIPE:
        case GR_SUPPORTS_PASSTHRU:
        case GR_NUM_BOARDS:
        case GR_NUM_FB:
        case GR_REVISION_TMU:
            return write({1});
        case GR_NUM_TMU:
            return write({2});
        case GR_REVISION_FB:
            return write({Voodoo::REVISION});
        case GR_VIDEO_POSITION:
            return write({static_cast<int>(grSstVideoLine()), 0});
        case GR_VIEWPORT:
            return write({
                static_cast<int>(s_transform.x),
                static_cast<int>(s_transform.y),
                static_cast<int>(s_transform.width),
                static_cast<int>(s_transform.height),
            });
        case GR_WDEPTH_MIN_MAX:
            return write({0, 0xffff});
        case GR_ZDEPTH_MIN_MAX:
            return write({0xffff, 0});
        case GR_IS_BUSY:
        case GR_PENDING_BUFFERSWAPS:
            g_voodoo.storeLocks();
            return write({0});
        case GR_MEMORY_UMA:
        case GR_NON_POWER_OF_TWO_TEXTURES:
        case GR_STATS_POINTS:
        case GR_STATS_TRIANGLES_IN:
        case GR_STATS_TRIANGLES_OUT:
            return write({0});
        default:
            // the counters of the pixels lie between these two
            return property >= GR_STATS_LINES && property <= GR_STATS_PIXELS_OUT ? write({0}) : 0;
    }
}

GLIDE_API const char* __stdcall grGetString(uint property)
{
    switch(property) {
        case GR_EXTENSION:
            return "CHROMARANGE TEXCHROMA TEXMIRROR PALETTE6666 FOGCOORD RESOLUTION";
        case GR_HARDWARE:
            return "Voodoo2";
        case GR_RENDERER:
            return "Glide";
        case GR_VENDOR:
            return "3Dfx Interactive";
        case GR_VERSION:
            return "3.10";
        default:
            return "ERROR";
    }
}

GLIDE_API int __stdcall grQueryResolutions(const GrResolution* query, GrResolution* results)
{
    // a value out of its range, usually -1, leaves the choice to the library, it answers with the usual refresh rate and a depth buffer then,
    // so a game does not list the same resolution several times
    const uint32 refreshRate = query->refreshRate < Voodoo::REFRESH_RATE_COUNT ? query->refreshRate : 0;
    const uint32 auxBuffers = query->auxBuffers < 2 ? query->auxBuffers : 1;
    int size = 0;
    for(uint32 resolution = 0; resolution < Voodoo::RESOLUTION_COUNT; resolution++) {
        if(query->resolution < Voodoo::RESOLUTION_COUNT && query->resolution != resolution)
            continue;

        for(const uint32 colorBuffers : {2, 3}) {
            if(query->colorBuffers >= 2 && query->colorBuffers <= 3 && query->colorBuffers != colorBuffers)
                continue;

            if(results)
                *results++ = {resolution, refreshRate, colorBuffers, auxBuffers};

            size += sizeof(GrResolution);
        }
    }

    return size;
}

GLIDE_API int __stdcall grReset(uint what)
{
    if(what != GR_VERTEX_PARAMETER)
        return what == GR_STATS_POINTS || what == GR_STATS_LINES || what == GR_STATS_PIXELS || what == GR_STATS_TRIANGLES;

    // the extension for a separate fog coordinate survives the reset
    const int fog = s_layout.offsets[GR_PARAM_FOG_EXT];
    s_layout = {};
    s_layout.offsets[GR_PARAM_FOG_EXT] = fog;
    return 1;
}

GLIDE_API void __stdcall grEnable(uint)
{
}

GLIDE_API void __stdcall grDisable(uint)
{
}

GLIDE_API int __stdcall grSelectContext(int)
{
    return 1;
}

GLIDE_API int __stdcall grSstWinClose(int)
{
    if(!g_voodoo.getWidth())
        return 0;

    g_voodoo.close();
    return 1;
}

GLIDE_API void __stdcall grSetNumPendingBuffers(int)
{
}

GLIDE_API void __stdcall grStippleMode(uint mode)
{
    // the second mode turns the pattern by one bit for every pixel, whose order inside of the card nobody knows, so it looks like the first one
    g_voodoo.set(g_voodoo.getState().stippled, mode == 1 || mode == 2);
}

GLIDE_API void __stdcall grStipplePattern(uint32 pattern)
{
    g_voodoo.set(g_voodoo.getState().values.stipplePattern, pattern);
}

GLIDE_API void __stdcall grFlush()
{
    g_voodoo.storeLocks();
    g_voodoo.flush();
}

GLIDE_API void __stdcall grFinish()
{
    grFlush();
}

GLIDE_API void __stdcall grCoordinateSpace(uint space)
{
    s_transform.enabled = space != 0;
}

GLIDE_API void __stdcall grViewport(int x, int y, int width, int height)
{
    s_transform.x = static_cast<float>(x);
    s_transform.y = static_cast<float>(y);
    s_transform.width = static_cast<float>(width);
    s_transform.height = static_cast<float>(height);
}

GLIDE_API void __stdcall grDepthRange(float nearest, float farthest)
{
    s_transform.nearest = nearest;
    s_transform.farthest = farthest;
}

GLIDE_API void __stdcall grVertexLayout(uint parameter, int offset, uint mode)
{
    if(mode && (parameter == GR_PARAM_RGB || parameter == GR_PARAM_A))
        s_layout.offsets[GR_PARAM_PARGB] = -1;
    if(parameter < GR_PARAM_COUNT)
        s_layout.offsets[parameter] = mode || parameter == GR_PARAM_XY ? offset : -1;
}

GLIDE_API void __stdcall grDrawPoint(const void* a)
{
    g_voodoo.drawPoint(getVertex(a));
}

GLIDE_API void __stdcall grDrawLine(const void* a, const void* b)
{
    g_voodoo.drawLine(getVertex(a), getVertex(b));
}

GLIDE_API void __stdcall grDrawTriangle(const void* a, const void* b, const void* c)
{
    g_voodoo.drawTriangle(getVertex(a), getVertex(b), getVertex(c));
}

GLIDE_API void __stdcall grAADrawTriangle(const void* a, const void* b, const void* c, int, int, int)
{
    grDrawTriangle(a, b, c);
}

GLIDE_API void __stdcall grDrawVertexArray(uint mode, uint count, const void* const* vertices)
{
    drawVertices(mode, count, [&](uint index) { return vertices[index]; });
}

GLIDE_API void __stdcall grDrawVertexArrayContiguous(uint mode, uint count, const uint8* vertices, uint stride)
{
    drawVertices(mode, count, [&](uint index) { return vertices + index * stride; });
}

GLIDE_API void __stdcall grFogMode(uint mode)
{
    // the Glide 3 drivers expose a name for iterated alpha but do not enable fog for it
    g_voodoo.set(g_voodoo.getState().pixel.fogMode, (mode & 0xff) <= GR_FOG_WITH_ITERATED_Z ? mode : 0);
}

GLIDE_API void __stdcall grLoadGammaTable(uint count, const uint32* red, const uint32* green, const uint32* blue)
{
    if(!count)
        return;

    const uint32* const tables[] = {red, green, blue};
    g_voodoo.getScreen().setGamma([&](uint channel, uint level) { return tables[channel][level * (count - 1) / 255] / 255.0f; });
}

GLIDE_API int __stdcall grLfbWriteRegion(uint buffer, uint x, uint y, uint format, uint width, uint height, int pixelPipeline, int stride, const uint8* data)
{
    return g_voodoo.writeRegion(buffer, x, y, format, width, height, pixelPipeline, stride, data);
}

GLIDE_API void __stdcall grTexDownloadTablePartial(uint table, const void* data, int first, int last)
{
    g_voodoo.writeTextureTable(table, data, first, last);
}

GLIDE_API void __stdcall grTexDownloadTable(uint table, const void* data)
{
    grTexDownloadTablePartial(table, data, 0, 255);
}

GLIDE_API void __stdcall grTexMultibaseAddress(int unit, uint range, uint32 address, uint, const GrTexInfo*)
{
    glide::setTextureBase(unit, 5 + range, address);
}

GLIDE_API void __stdcall grTexNCCTable(uint table)
{
    for(auto& source : g_voodoo.getState().sources)
        g_voodoo.set(source.settings.nccTable, table == GR_TEXTABLE_NCC1);
}

// the functions of the extensions, a game asks for them by their names

static void __stdcall grChromaRangeModeExt(uint mode)
{
    auto& chromakeyMode = g_voodoo.getState().pixel.chromakeyMode;
    g_voodoo.set(chromakeyMode, (chromakeyMode & CHROMAKEY_COLOR) | (mode == 1 ? CHROMAKEY_RANGE : 0));
}

static void __stdcall grChromaRangeExt(uint32 first, uint32 last, uint)
{
    // the key is one end of the range
    auto& values = g_voodoo.getState().values;
    g_voodoo.set(values.chromakeyValue, g_voodoo.toArgb(first));
    g_voodoo.set(values.chromakeyRange, g_voodoo.toArgb(last));
}

static void __stdcall grTexChromaModeExt(int unit, uint mode)
{
    if(glide::hasUnit(unit))
        g_voodoo.set(g_voodoo.getState().sources[unit].settings.hasChromaRange, mode == 1);
}

static void __stdcall grTexChromaRangeExt(int unit, uint32 first, uint32 last, uint)
{
    if(glide::hasUnit(unit))
        g_voodoo.set(g_voodoo.getState().sources[unit].settings.chromaRange, {g_voodoo.toArgb(first), g_voodoo.toArgb(last)});
}

static void __stdcall grTexDownloadTableExt(int, uint table, const void* data)
{
    grTexDownloadTable(table, data);
}

static void __stdcall grDrawTextureLineExt(const void* a, const void* b)
{
    g_voodoo.drawLine(getVertex(a), getVertex(b), true);
}

static const char* __stdcall grGetRegistryOrEnvironmentStringExt(const char* name)
{
    static char text[32767]; // the longest one which Windows has
    return GetEnvironmentVariableA(name, text, sizeof(text)) ? text : nullptr;
}

GLIDE_API void* __stdcall grGetProcAddress(const char* name)
{
    static const std::map<std::string_view, void*> FUNCTIONS = {
        {"grChromaRangeExt", reinterpret_cast<void*>(grChromaRangeExt)},
        {"grChromaRangeModeExt", reinterpret_cast<void*>(grChromaRangeModeExt)},
        {"grDrawTextureLineExt", reinterpret_cast<void*>(grDrawTextureLineExt)},
        {"grGetRegistryOrEnvironmentStringExt", reinterpret_cast<void*>(grGetRegistryOrEnvironmentStringExt)},
        {"grSetNumPendingBuffers", reinterpret_cast<void*>(grSetNumPendingBuffers)},
        {"grTexChromaModeExt", reinterpret_cast<void*>(grTexChromaModeExt)},
        {"grTexChromaRangeExt", reinterpret_cast<void*>(grTexChromaRangeExt)},
        {"grTexDownloadTableExt", reinterpret_cast<void*>(grTexDownloadTableExt)},
        {"guQueryResolutionXYExt", reinterpret_cast<void*>(Voodoo::getResolution)},
    };

    const auto function = FUNCTIONS.find(name);
    return function == FUNCTIONS.end() ? nullptr : function->second;
}

GLIDE_API int __stdcall gu3dfGetInfo(const char* path, Gu3dfInfo* info)
{
    return texturefile::read(path, info, false);
}

GLIDE_API int __stdcall gu3dfLoad(const char* path, Gu3dfInfo* info)
{
    return texturefile::read(path, info, true);
}
