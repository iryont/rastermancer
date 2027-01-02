/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "glide.h"
#include "texturefile.h"

#include <bit>

// the functions of Glide 2 which build on the others: ready-made combine modes, a manager for the texture memory and triangles with several passes

typedef int GrMipMapId;

constexpr GrMipMapId GR_NULL_MIPMAP_HANDLE = -1;

enum MultipassMode : uint8
{
    GR_MPTEXTURECOMBINE_ADD = 0,
    GR_MPTEXTURECOMBINE_MULTIPLY = 1,
};

struct GrMipMapInfo
{
    int board;
    int valid;
    int width, height;
    int aspectRatio;
    const void* data;
    int format;
    int mipmapMode;
    int magFilter, minFilter;
    int clampS, clampT;
    uint32 registers[2];
    uint32 lodBias;
    int smallLod, largeLod;
    int unit;
    uint32 evenOdd;
    uint32 address;
    int trilinear;
    GuNccTable nccTable;
};

// games keep pointers to the entries, so they must not move
static std::array<GrMipMapInfo, 1024> s_mipmaps;
static GrMipMapId s_mipmapCount = 0;
static uint32 s_nextAddresses[2] = {};
// the textures which guMPDrawTriangle combines and the way it does it
static GrMipMapId s_passTextures[2] = {};
static uint s_passMode = GR_MPTEXTURECOMBINE_ADD;

struct GrVertex;
GLIDE_API void __stdcall grDrawTriangle(const GrVertex* a, const GrVertex* b, const GrVertex* c);

GLIDE_API void __stdcall guColorCombineFunction(uint mode)
{
    static constexpr uint8 MODES[][5] = {
        {0, 0, GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_CONSTANT, false}, // GR_COLORCOMBINE_ZERO
        {GR_COMBINE_FUNCTION_LOCAL, 0, GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_CONSTANT, false}, // GR_COLORCOMBINE_CCRGB
        {GR_COMBINE_FUNCTION_LOCAL, 0, GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_CONSTANT, false}, // GR_COLORCOMBINE_ITRGB
        {GR_COMBINE_FUNCTION_LOCAL, 0, GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_CONSTANT, false}, // GR_COLORCOMBINE_ITRGB_DELTA0
        {GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE, GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_TEXTURE, false}, // GR_COLORCOMBINE_DECAL_TEXTURE
        {GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL, GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_TEXTURE, false}, // GR_COLORCOMBINE_TEXTURE_TIMES_CCRGB
        {GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL, GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE, false}, // GR_COLORCOMBINE_TEXTURE_TIMES_ITRGB
        {GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL, GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE, false}, // GR_COLORCOMBINE_TEXTURE_TIMES_ITRGB_DELTA0
        {GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL_ALPHA, GR_COMBINE_FACTOR_LOCAL, GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE, false}, // GR_COLORCOMBINE_TEXTURE_TIMES_ITRGB_ADD_ALPHA
        {GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL_ALPHA, GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_TEXTURE, false}, // GR_COLORCOMBINE_TEXTURE_TIMES_ALPHA
        {GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL, GR_COMBINE_FACTOR_LOCAL_ALPHA, GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE, false}, // GR_COLORCOMBINE_TEXTURE_TIMES_ALPHA_ADD_ITRGB
        {GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL, GR_COMBINE_FACTOR_ONE, GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE, false}, // GR_COLORCOMBINE_TEXTURE_ADD_ITRGB
        {GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL, GR_COMBINE_FACTOR_ONE, GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE, false}, // GR_COLORCOMBINE_TEXTURE_SUB_ITRGB
        {GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL_ADD_LOCAL, GR_COMBINE_FACTOR_TEXTURE_ALPHA, GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_ITERATED, false}, // GR_COLORCOMBINE_CCRGB_BLEND_ITRGB_ON_TEXALPHA
        {GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL, GR_COMBINE_FACTOR_LOCAL_ALPHA, GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE, false}, // GR_COLORCOMBINE_DIFF_SPEC_A
        {GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL_ALPHA, GR_COMBINE_FACTOR_LOCAL, GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE, false}, // GR_COLORCOMBINE_DIFF_SPEC_B
        {0, 0, GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_CONSTANT, true}, // GR_COLORCOMBINE_ONE
    };

    // the two modes with DELTA0 in their names, every other number ends them, also one which the function does not know
    g_voodoo.getState().usesFlatColor = mode == 3 || mode == 7;
    if(mode < std::size(MODES)) {
        const auto [function, factor, local, other, invert] = MODES[mode];
        grColorCombine(function, factor, local, other, invert);
    }
}

GLIDE_API void __stdcall guAlphaSource(uint mode)
{
    static constexpr uint8 MODES[][4] = {
        {GR_COMBINE_FUNCTION_LOCAL, 0, GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_CONSTANT}, // GR_ALPHASOURCE_CC_ALPHA
        {GR_COMBINE_FUNCTION_LOCAL, 0, GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_CONSTANT}, // GR_ALPHASOURCE_ITERATED_ALPHA
        {GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE, GR_COMBINE_LOCAL_CONSTANT, GR_COMBINE_OTHER_TEXTURE}, // GR_ALPHASOURCE_TEXTURE_ALPHA
        {GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL, GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE}, // GR_ALPHASOURCE_TEXTURE_ALPHA_TIMES_ITERATED_ALPHA
    };

    if(mode < std::size(MODES)) {
        const auto [function, factor, local, other] = MODES[mode];
        grAlphaCombine(function, factor, local, other, false);
    }
}

GLIDE_API void __stdcall grTexCombineFunction(int unit, uint mode)
{
    static constexpr uint8 MODES[][3] = {
        {0, 0, false}, // GR_TEXTURECOMBINE_ZERO
        {GR_COMBINE_FUNCTION_LOCAL, 0, false}, // GR_TEXTURECOMBINE_DECAL
        {GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE, false}, // GR_TEXTURECOMBINE_OTHER
        {GR_COMBINE_FUNCTION_SCALE_OTHER_ADD_LOCAL, GR_COMBINE_FACTOR_ONE, false}, // GR_TEXTURECOMBINE_ADD
        {GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_LOCAL, false}, // GR_TEXTURECOMBINE_MULTIPLY
        {GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL, GR_COMBINE_FACTOR_ONE, false}, // GR_TEXTURECOMBINE_SUBTRACT
        {GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL_ADD_LOCAL, GR_COMBINE_FACTOR_ONE | GR_COMBINE_FACTOR_DETAIL_FACTOR, false}, // GR_TEXTURECOMBINE_DETAIL
        {GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL_ADD_LOCAL, GR_COMBINE_FACTOR_DETAIL_FACTOR, false}, // GR_TEXTURECOMBINE_DETAIL_OTHER
        {GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL_ADD_LOCAL, GR_COMBINE_FACTOR_ONE | GR_COMBINE_FACTOR_LOD_FRACTION, false}, // GR_TEXTURECOMBINE_TRILINEAR_ODD
        {GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL_ADD_LOCAL, GR_COMBINE_FACTOR_LOD_FRACTION, false}, // GR_TEXTURECOMBINE_TRILINEAR_EVEN
        {0, 0, true}, // GR_TEXTURECOMBINE_ONE
    };

    if(mode < std::size(MODES)) {
        const auto [function, factor, invert] = MODES[mode];
        grTexCombine(unit, function, factor, function, factor, invert, invert);
    }
}

GLIDE_API void __stdcall guTexCombineFunction(int unit, uint mode)
{
    grTexCombineFunction(unit, mode);
}

GLIDE_API GrMipMapId __stdcall guTexAllocateMemory(int unit, uint8 evenOdd, int width, int height, int format, int mipmapMode, int smallLod, int largeLod, int aspectRatio, int clampS, int clampT, int minFilter, int magFilter, float lodBias, int trilinear)
{
    if(!glide::hasUnit(unit))
        return GR_NULL_MIPMAP_HANDLE;

    const uint32 size = glide::getTextureSource(0, evenOdd, {smallLod, largeLod, aspectRatio, format}).getSize();

    // a texture cannot straddle the two banks of the unit
    constexpr uint BANK_SIZE = 2 << 20;
    if(s_nextAddresses[unit] < BANK_SIZE && s_nextAddresses[unit] + size > BANK_SIZE)
        s_nextAddresses[unit] = BANK_SIZE;

    if(s_mipmapCount == static_cast<int>(s_mipmaps.size()) || s_nextAddresses[unit] + size > TextureMemory::SIZE)
        return GR_NULL_MIPMAP_HANDLE;

    s_mipmaps[s_mipmapCount] = {
        .valid = true,
        .width = width,
        .height = height,
        .aspectRatio = aspectRatio,
        .format = format,
        .mipmapMode = mipmapMode,
        .magFilter = magFilter,
        .minFilter = minFilter,
        .clampS = clampS,
        .clampT = clampT,
        .lodBias = glide::getLodBias(lodBias),
        .smallLod = smallLod,
        .largeLod = largeLod,
        .unit = unit,
        .evenOdd = evenOdd,
        .address = s_nextAddresses[unit],
        .trilinear = trilinear,
    };

    s_nextAddresses[unit] += size;
    return s_mipmapCount++;
}

GLIDE_API GrMipMapInfo* __stdcall guTexGetMipMapInfo(GrMipMapId id)
{
    return id < 0 || id >= s_mipmapCount ? nullptr : &s_mipmaps[id];
}

GLIDE_API int __stdcall guTexChangeAttributes(GrMipMapId id, int width, int height, int format, int mipmapMode, int smallLod, int largeLod, int aspectRatio, int clampS, int clampT, int minFilter, int magFilter)
{
    GrMipMapInfo* const info = guTexGetMipMapInfo(id);
    if(!info)
        return 0;

    // the game passes -1 for the values which stay
    const auto change = [](int& field, int value) { field = value == -1 ? field : value; };
    change(info->width, width);
    change(info->height, height);
    change(info->format, format);
    change(info->mipmapMode, mipmapMode);
    change(info->smallLod, smallLod);
    change(info->largeLod, largeLod);
    change(info->aspectRatio, aspectRatio);
    change(info->clampS, clampS);
    change(info->clampT, clampT);
    change(info->minFilter, minFilter);
    change(info->magFilter, magFilter);
    return 1;
}

static bool isYiq(int format)
{
    return format == GR_TEXFMT_YIQ_422 || format == GR_TEXFMT_AYIQ_8422;
}

GLIDE_API void __stdcall guTexDownloadMipMap(GrMipMapId id, const void* data, const GuNccTable* nccTable)
{
    GrMipMapInfo* const info = guTexGetMipMapInfo(id);
    if(!info)
        return;

    const GrTexInfo texture = {info->smallLod, info->largeLod, info->aspectRatio, info->format, data};
    info->data = data;

    // for the other formats the pointer can be anything
    if(nccTable && isYiq(info->format))
        info->nccTable = *nccTable;

    grTexDownloadMipMap(info->unit, info->address, info->evenOdd, &texture);
}

GLIDE_API void __stdcall guTexDownloadMipMapLevel(GrMipMapId id, int lod, const uint8** data)
{
    const GrMipMapInfo* const info = guTexGetMipMapInfo(id);
    if(!info)
        return;

    grTexDownloadMipMapLevel(info->unit, info->address, lod, info->largeLod, info->aspectRatio, info->format, info->evenOdd, *data);
    const TextureSource level = glide::getTextureSource(0, info->evenOdd, {lod, lod, info->aspectRatio, info->format});
    *data += level.getSize(level.smallLod);
}

GLIDE_API void __stdcall guTexSource(GrMipMapId id)
{
    const GrMipMapInfo* const info = guTexGetMipMapInfo(id);
    if(!info)
        return;

    const GrTexInfo texture = {info->smallLod, info->largeLod, info->aspectRatio, info->format};
    g_voodoo.getState().currentMipmaps[info->unit] = id;

    // a texture of the manager has a single base
    grTexMultibase(info->unit, false);
    grTexSource(info->unit, info->address, info->evenOdd, &texture);
    grTexClampMode(info->unit, info->clampS, info->clampT);
    grTexFilterMode(info->unit, info->minFilter, info->magFilter);
    grTexMipMapMode(info->unit, info->mipmapMode, info->trilinear);
    grTexLodBiasValue(info->unit, info->lodBias * 0.25f);

    if(isYiq(info->format)) {
        g_voodoo.writeTextureTable(GR_TEXTABLE_NCC0, &info->nccTable, 0, 255);
        g_voodoo.set(g_voodoo.getState().sources[info->unit].settings.nccTable, GR_TEXTABLE_NCC0);
    }
}

// a card with a single unit combines two textures by drawing a triangle once for each of them

GLIDE_API void __stdcall guMPInit()
{
    s_passTextures[0] = s_passTextures[1] = GR_NULL_MIPMAP_HANDLE;
    s_passMode = GR_MPTEXTURECOMBINE_ADD;
}

GLIDE_API void __stdcall guMPTexSource(int unit, GrMipMapId id)
{
    if(glide::hasUnit(unit))
        s_passTextures[unit] = id;
}

GLIDE_API void __stdcall guMPTexCombineFunction(uint mode)
{
    s_passMode = mode;
}

GLIDE_API void __stdcall guMPDrawTriangle(const GrVertex* a, const GrVertex* b, const GrVertex* c)
{
    // the part of its texture which each pass leaves to the other one
    static constexpr uint8 FACTORS[][2] = {
        {0, 0}, // GR_MPTEXTURECOMBINE_ADD
        {0, 0}, // GR_MPTEXTURECOMBINE_MULTIPLY
        {GR_COMBINE_FACTOR_ONE | GR_COMBINE_FACTOR_DETAIL_FACTOR, GR_COMBINE_FACTOR_DETAIL_FACTOR}, // GR_MPTEXTURECOMBINE_DETAIL0
        {GR_COMBINE_FACTOR_DETAIL_FACTOR, GR_COMBINE_FACTOR_ONE | GR_COMBINE_FACTOR_DETAIL_FACTOR}, // GR_MPTEXTURECOMBINE_DETAIL1
        {GR_COMBINE_FACTOR_ONE | GR_COMBINE_FACTOR_LOD_FRACTION, GR_COMBINE_FACTOR_LOD_FRACTION}, // GR_MPTEXTURECOMBINE_TRILINEAR0
        {GR_COMBINE_FACTOR_LOD_FRACTION, GR_COMBINE_FACTOR_ONE | GR_COMBINE_FACTOR_LOD_FRACTION}, // GR_MPTEXTURECOMBINE_TRILINEAR1
    };

    if(s_passMode >= std::size(FACTORS))
        return;

    PixelState& pixel = g_voodoo.getState().pixel;
    const PixelState last = pixel;
    const auto [colorSource, colorDestination, alphaSource, alphaDestination] = g_voodoo.getState().blend;

    const auto selectTexture = [&](uint pass) {
        guTexSource(s_passTextures[pass]);
        const uint factor = FACTORS[s_passMode][pass];
        grTexCombine(0, GR_COMBINE_FUNCTION_SCALE_MINUS_LOCAL_ADD_LOCAL, factor, GR_COMBINE_FUNCTION_SCALE_MINUS_LOCAL_ADD_LOCAL, factor, false, false);
    };

    // the local color and that of the fog are only added once, the other pass leaves them out and just scales the other color
    const auto leaveColorsOut = [&] {
        const bool hasOther = pixel.colorFunction >= GR_COMBINE_FUNCTION_SCALE_OTHER && pixel.colorFunction < GR_COMBINE_FUNCTION_SCALE_MINUS_LOCAL_ADD_LOCAL;
        g_voodoo.set(pixel.colorFunction, hasOther ? GR_COMBINE_FUNCTION_SCALE_OTHER : 0);
        g_voodoo.set(pixel.fogMode, pixel.fogMode | GR_FOG_ADD2);
    };

    const bool multiplies = s_passMode == GR_MPTEXTURECOMBINE_MULTIPLY;

    selectTexture(0);
    if(multiplies)
        leaveColorsOut();

    grDrawTriangle(a, b, c);
    selectTexture(1);

    // the original compares the depth with a wrong number in all further passes, which lets none of their pixels through
    if(!pixel.depthMode) {
        if(multiplies) {
            grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER, GR_COMBINE_FACTOR_ONE, GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE, false);
            g_voodoo.set(pixel.fogMode, 0);
            grAlphaBlendFunction(GR_BLEND_DST_COLOR, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
            grDrawTriangle(a, b, c);

            // now only the color of the fog is missing
            g_voodoo.set(pixel.fogMode, last.fogMode | GR_FOG_MULT2);
        } else
            leaveColorsOut();

        grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ONE, GR_BLEND_ONE, GR_BLEND_ONE);
        if(!multiplies || last.fogMode & 0xff)
            grDrawTriangle(a, b, c);
    }

    grColorCombine(last.colorFunction, last.colorFactor, last.colorLocal, last.colorOther, last.colorInvert);
    g_voodoo.set(pixel.fogMode, last.fogMode);
    grAlphaBlendFunction(colorSource, colorDestination, alphaSource, alphaDestination);
}

GLIDE_API GrMipMapId __stdcall guTexGetCurrentMipMap(int unit)
{
    if(!glide::hasUnit(unit))
        return GR_NULL_MIPMAP_HANDLE;

    return g_voodoo.getState().currentMipmaps[unit];
}

GLIDE_API uint32 __stdcall guTexMemQueryAvail(int unit)
{
    if(!glide::hasUnit(unit))
        return 0;

    return TextureMemory::SIZE - s_nextAddresses[unit];
}

GLIDE_API void __stdcall guTexMemReset()
{
    std::fill_n(s_mipmaps.begin(), s_mipmapCount, GrMipMapInfo{});
    s_mipmapCount = 0;
    for(uint unit = 0; unit < 2; unit++) {
        g_voodoo.getState().currentMipmaps[unit] = GR_NULL_MIPMAP_HANDLE;
        s_nextAddresses[unit] = 0;
    }
}

// Glide 2 counts the sizes of a level and the aspect ratios the other way round
static bool readFile(const char* path, Gu3dfInfo* info, bool readLevels)
{
    if(!texturefile::read(path, info, readLevels))
        return false;

    info->smallLod = 8 - info->smallLod;
    info->largeLod = 8 - info->largeLod;
    info->aspectRatio = 3 - info->aspectRatio;
    return true;
}

GLIDE_API int __stdcall gu3dfGetInfo(const char* path, Gu3dfInfo* info)
{
    return readFile(path, info, false);
}

GLIDE_API int __stdcall gu3dfLoad(const char* path, Gu3dfInfo* info)
{
    return readFile(path, info, true);
}

GLIDE_API void __stdcall ConvertAndDownloadRle(int, uint32, int, int, int, int, uint, const uint8*, int, uint, uint, uint, uint, uint, uint, const uint16*)
{
    // reads a format of a single tool, no game is known to use it
}

// the library of the developers could record a film

GLIDE_API void __stdcall guMovieSetName(const char*)
{
}

GLIDE_API void __stdcall guMovieStart()
{
}

GLIDE_API void __stdcall guMovieStop()
{
}

GLIDE_API uint16* __stdcall guTexCreateColorMipMap()
{
    // every level has a color of its own, which shows a developer where it is used
    static constexpr uint16 COLORS[] = {0xf800, 0x07e0, 0x001f, 0xffff, 0x0000};
    static std::vector<uint16> texels;
    if(texels.empty()) {
        for(uint level = 0; level <= 8; level++)
            texels.insert(texels.end(), (256 >> level) * (256 >> level), COLORS[level % std::size(COLORS)]);
    }

    return texels.data();
}

GLIDE_API uint32 __stdcall guEndianSwapWords(uint32 value)
{
    return std::rotl(value, 16);
}

GLIDE_API uint16 __stdcall guEndianSwapBytes(uint16 value)
{
    return std::byteswap(value);
}
