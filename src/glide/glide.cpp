/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "glide.h"

#include <algorithm>
#include <cmath>

// the functions which are the same in Glide 2 and Glide 3

// the number of color buffers which the game has asked for
static int s_colorBufferCount = 2;

GLIDE_API void __stdcall grGlideInit()
{
}

GLIDE_API void __stdcall grGlideShutdown()
{
    g_voodoo.close();
}

GLIDE_API void __stdcall grErrorSetCallback(void*)
{
}

GLIDE_API void __stdcall grSstSelect(int)
{
}

GLIDE_API int __stdcall grSstWinOpen(HWND window, uint resolution, uint refreshRate, uint colorFormat, uint origin, int colorBuffers, int)
{
    const bool result = g_voodoo.open(window, resolution, refreshRate, colorFormat, origin);
    if(result) {
        glide::resetVersionState();
        s_colorBufferCount = colorBuffers;
    }

    return result;
}

GLIDE_API void __stdcall grSstOrigin(uint origin)
{
    g_voodoo.set(g_voodoo.getState().origin, origin);
}

GLIDE_API int __stdcall grSstVidMode(uint, void*)
{
    return 1;
}

GLIDE_API void __stdcall grSstConfigPipeline(uint, uint32, uint32)
{
}

GLIDE_API int __stdcall grSstIsBusy()
{
    g_voodoo.storeLocks();
    return 0;
}

GLIDE_API uint32 __stdcall grSstVideoLine()
{
    g_voodoo.storeLocks();
    return static_cast<uint32>(g_voodoo.getScreen().getBeamPosition() * g_voodoo.getHeight());
}

GLIDE_API int __stdcall grSstVRetraceOn()
{
    g_voodoo.storeLocks();
    return g_voodoo.getScreen().getBeamPosition() >= 1.0f;
}

GLIDE_API void __stdcall grSstPerfStats(uint32* counters)
{
    std::fill_n(counters, 5, 0);
}

GLIDE_API void __stdcall grBufferClear(uint32 color, uint8 alpha, uint16 depth)
{
    g_voodoo.clear(g_voodoo.toArgb(color), alpha, depth);
}

GLIDE_API void __stdcall grBufferSwap(int interval)
{
    // a negative interval does not wait either
    g_voodoo.swap(std::max(interval, 0));
}

GLIDE_API void __stdcall grRenderBuffer(uint buffer)
{
    g_voodoo.set(g_voodoo.getState().renderBuffer, buffer == GR_BUFFER_FRONTBUFFER ? GR_BUFFER_FRONTBUFFER : GR_BUFFER_BACKBUFFER);
}

GLIDE_API void __stdcall grAlphaBlendFunction(uint colorSource, uint colorDestination, uint alphaSource, uint alphaDestination)
{
    auto& blend = g_voodoo.getState().blend;
    g_voodoo.set(blend[0], colorSource);
    g_voodoo.set(blend[1], colorDestination);
    g_voodoo.set(blend[2], alphaSource == GR_BLEND_ZERO ? GR_BLEND_ZERO : GR_BLEND_ONE);
    g_voodoo.set(blend[3], alphaDestination == GR_BLEND_ONE ? GR_BLEND_ONE : GR_BLEND_ZERO);
}

GLIDE_API void __stdcall grColorCombine(uint function, uint factor, uint local, uint other, int invert)
{
    auto& pixel = g_voodoo.getState().pixel;
    g_voodoo.set(pixel.colorFunction, function);
    g_voodoo.set(pixel.colorFactor, factor);
    g_voodoo.set(pixel.colorLocal, local);
    g_voodoo.set(pixel.colorOther, other);
    g_voodoo.set(pixel.colorInvert, invert != 0);
}

GLIDE_API void __stdcall grAlphaCombine(uint function, uint factor, uint local, uint other, int invert)
{
    auto& pixel = g_voodoo.getState().pixel;
    g_voodoo.set(pixel.alphaFunction, function);
    g_voodoo.set(pixel.alphaFactor, factor);
    g_voodoo.set(pixel.alphaLocal, local);
    g_voodoo.set(pixel.alphaOther, other);
    g_voodoo.set(pixel.alphaInvert, invert != 0);
}

GLIDE_API void __stdcall grAlphaControlsITRGBLighting(int enable)
{
    g_voodoo.set(g_voodoo.getState().pixel.alphaControlsLighting, enable != 0);
}

GLIDE_API void __stdcall grAlphaTestFunction(uint function)
{
    g_voodoo.set(g_voodoo.getState().pixel.alphaTestFunction, function);
}

GLIDE_API void __stdcall grAlphaTestReferenceValue(uint8 value)
{
    g_voodoo.set(g_voodoo.getState().values.alphaTestReference, value);
}

GLIDE_API void __stdcall grChromakeyMode(uint mode)
{
    // the range of Glide 3 has a switch of its own
    auto& chromakeyMode = g_voodoo.getState().pixel.chromakeyMode;
    g_voodoo.set(chromakeyMode, (chromakeyMode & CHROMAKEY_RANGE) | (mode == 1 ? CHROMAKEY_COLOR : 0));
}

GLIDE_API void __stdcall grChromakeyValue(uint32 color)
{
    g_voodoo.set(g_voodoo.getState().values.chromakeyValue, g_voodoo.toArgb(color));
}

GLIDE_API void __stdcall grClipWindow(uint left, uint top, uint right, uint bottom)
{
    auto& clip = g_voodoo.getState().clip;
    right = std::min(right, g_voodoo.getWidth());
    bottom = std::min(bottom, g_voodoo.getHeight());
    g_voodoo.set(clip[0], std::min(left, right));
    g_voodoo.set(clip[1], std::min(top, bottom));
    g_voodoo.set(clip[2], right);
    g_voodoo.set(clip[3], bottom);
}

GLIDE_API void __stdcall grColorMask(int color, int alpha)
{
    auto& state = g_voodoo.getState();
    g_voodoo.set(state.colorMask, color != 0);

    // the auxiliary buffer holds either depths or alpha and has one write mask for both, with three color buffers the card has none
    if(state.pixel.depthMode == GR_DEPTHBUFFER_DISABLE && s_colorBufferCount != 3) {
        g_voodoo.set(state.alphaMask, alpha != 0);
        g_voodoo.set(state.depthMask, alpha != 0);
    }
}

GLIDE_API void __stdcall grCullMode(uint mode)
{
    // needs no flush, a triangle which faces away is never added
    g_voodoo.getState().cullMode = mode;
}

GLIDE_API void __stdcall grConstantColorValue(uint32 color)
{
    g_voodoo.set(g_voodoo.getState().values.constantColor, g_voodoo.toArgb(color));
}

GLIDE_API void __stdcall grDepthBiasLevel(int16 level)
{
    g_voodoo.set(g_voodoo.getState().values.depthBias, level);
}

GLIDE_API void __stdcall grDepthBufferFunction(uint function)
{
    g_voodoo.set(g_voodoo.getState().depthFunction, function);
}

GLIDE_API void __stdcall grDepthBufferMode(uint mode)
{
    g_voodoo.set(g_voodoo.getState().pixel.depthMode, mode <= GR_DEPTHBUFFER_WBUFFER_COMPARE_TO_BIAS ? mode : GR_DEPTHBUFFER_DISABLE);
}

GLIDE_API void __stdcall grDepthMask(int mask)
{
    g_voodoo.set(g_voodoo.getState().depthMask, mask != 0);
}

GLIDE_API void __stdcall grDitherMode(uint)
{
    // the image has 8 bits per channel and needs no dithering
}

GLIDE_API void __stdcall grFogColorValue(uint32 color)
{
    g_voodoo.set(g_voodoo.getState().values.fogColor, g_voodoo.toArgb(color));
}

GLIDE_API void __stdcall grFogTable(const uint8* table)
{
    g_voodoo.setFogTable(table);
}

GLIDE_API void __stdcall grDisableAllEffects()
{
    auto& state = g_voodoo.getState();
    grAlphaBlendFunction(GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO);
    g_voodoo.set(state.pixel.alphaTestFunction, GR_CMP_ALWAYS);
    grChromakeyMode(0);
    grDepthBiasLevel(0);
    g_voodoo.set(state.pixel.depthMode, GR_DEPTHBUFFER_DISABLE);
    g_voodoo.set(state.pixel.fogMode, 0);
}

GLIDE_API uint32 __stdcall grTexMinAddress(int)
{
    return 0;
}

GLIDE_API uint32 __stdcall grTexMaxAddress(int)
{
    return TextureMemory::SIZE - 8;
}

GLIDE_API uint32 __stdcall grTexCalcMemRequired(int smallLod, int largeLod, int aspectRatio, int format)
{
    return glide::getTextureSource(0, GR_MIPMAPLEVELMASK_BOTH, {smallLod, largeLod, aspectRatio, format}).getSize();
}

GLIDE_API uint32 __stdcall grTexTextureMemRequired(uint evenOdd, const GrTexInfo* info)
{
    return glide::getTextureSource(0, evenOdd, *info).getSize();
}

GLIDE_API void __stdcall grTexSource(int unit, uint32 address, uint evenOdd, const GrTexInfo* info)
{
    if(!glide::hasUnit(unit))
        return;

    TextureSource source = glide::getTextureSource(address, evenOdd, *info);
    source.settings = g_voodoo.getState().sources[unit].settings;
    g_voodoo.setSource(unit, source);
}

GLIDE_API void __stdcall grTexDownloadMipMap(int unit, uint32 address, uint evenOdd, const GrTexInfo* info)
{
    if(!glide::hasUnit(unit))
        return;

    g_voodoo.writeTexture(unit, glide::getTextureSource(address, evenOdd, *info), info->data);
}

GLIDE_API void __stdcall grTexDownloadMipMapLevel(int unit, uint32 address, int lod, int largeLod, int aspectRatio, int format, uint evenOdd, const void* data)
{
    if(!glide::hasUnit(unit))
        return;

    const TextureSource texture = glide::getTextureSource(address, evenOdd, {lod, largeLod, aspectRatio, format});
    g_voodoo.writeTextureLevel(unit, texture, texture.smallLod, data, 0, texture.getHeight(texture.smallLod) - 1);
}

GLIDE_API int __stdcall grTexDownloadMipMapLevelPartial(int unit, uint32 address, int lod, int largeLod, int aspectRatio, int format, uint evenOdd, const void* data, int first, int last)
{
    if(!glide::hasUnit(unit))
        return 0;

    const TextureSource texture = glide::getTextureSource(address, evenOdd, {lod, largeLod, aspectRatio, format});
    g_voodoo.writeTextureLevel(unit, texture, texture.smallLod, data, first, last);
    return 1;
}

GLIDE_API void __stdcall grTexClampMode(int unit, uint clampS, uint clampT)
{
    if(!glide::hasUnit(unit))
        return;

    auto& sampler = g_voodoo.getState().samplers[unit];

    // the card repeats a texture in every mode which it does not know
    g_voodoo.set(sampler.clampS, clampS < 3 ? clampS : 0);
    g_voodoo.set(sampler.clampT, clampT < 3 ? clampT : 0);
}

GLIDE_API void __stdcall grTexFilterMode(int unit, uint minFilter, uint magFilter)
{
    if(!glide::hasUnit(unit))
        return;

    auto& sampler = g_voodoo.getState().samplers[unit];
    g_voodoo.set(sampler.minFilter, minFilter == 1);
    g_voodoo.set(sampler.magFilter, magFilter == 1);
}

GLIDE_API void __stdcall grTexMipMapMode(int unit, uint mode, int blendLevels)
{
    if(!glide::hasUnit(unit))
        return;

    auto& sampler = g_voodoo.getState().samplers[unit];
    g_voodoo.set(sampler.mipmaps, mode != 0);
    g_voodoo.set(sampler.blendLevels, blendLevels != 0);
    const auto& source = g_voodoo.getState().sources[unit];
    g_voodoo.set(g_voodoo.getState().values.units[unit].maxLod, mode ? source.largeLod - source.smallLod : 0);
}

uint glide::getLodBias(float bias)
{
    // Glide adds half a step before truncating, even for a negative bias
    return static_cast<int>(bias * 4.0f + 0.5f) & 63;
}

GLIDE_API void __stdcall grTexLodBiasValue(int unit, float bias)
{
    if(!glide::hasUnit(unit))
        return;

    // the six bits have a sign
    const int quarters = static_cast<int>(glide::getLodBias(bias) ^ 32) - 32;
    g_voodoo.set(g_voodoo.getState().values.units[unit].lodBias, quarters * 0.25f);
}

GLIDE_API void __stdcall grTexDetailControl(int unit, int bias, uint8 scale, float max)
{
    if(!glide::hasUnit(unit))
        return;

    auto& state = g_voodoo.getState().values.units[unit];

    // the detail register holds a signed six-bit bias, three bits of shift and an eight-bit limit
    g_voodoo.set(state.detailBias, static_cast<float>(((bias & 63) ^ 32) - 32));
    g_voodoo.set(state.detailScale, (1 << (scale & 7)) / 255.0f);
    g_voodoo.set(state.detailMax, (static_cast<int>(max * 255.0f) & 255) / 255.0f);
}

// tells whether a function of a unit needs the texture of the unit
static bool hasLocal(uint function, uint factor)
{
    const uint source = factor & ~GR_COMBINE_FACTOR_ONE;
    return function && (function != GR_COMBINE_FUNCTION_SCALE_OTHER || (source && source != GR_COMBINE_FACTOR_OTHER_ALPHA));
}

GLIDE_API void __stdcall grTexCombine(int unit, uint rgbFunction, uint rgbFactor, uint alphaFunction, uint alphaFactor, int rgbInvert, int alphaInvert)
{
    if(!glide::hasUnit(unit))
        return;

    auto& state = g_voodoo.getState().pixel.units[unit];
    g_voodoo.set(state.rgbFunction, rgbFunction);
    g_voodoo.set(state.rgbFactor, rgbFactor);
    g_voodoo.set(state.alphaFunction, alphaFunction);
    g_voodoo.set(state.alphaFactor, alphaFactor);
    g_voodoo.set(state.rgbInvert, rgbInvert != 0);
    g_voodoo.set(state.alphaInvert, alphaInvert != 0);
    state.readsTexture = hasLocal(rgbFunction, rgbFactor) || hasLocal(alphaFunction, alphaFactor);
}

GLIDE_API void __stdcall grTexMultibase(int unit, int enable)
{
    if(!glide::hasUnit(unit))
        return;

    g_voodoo.set(g_voodoo.getState().sources[unit].settings.multibase, enable != 0);
}

void glide::setTextureBase(int unit, uint lod, uint32 address)
{
    if(!hasUnit(unit) || lod < 5 || lod > 8)
        return;

    // the level 8 is that of 256, which lies at the address of the texture itself
    auto& source = g_voodoo.getState().sources[unit];
    g_voodoo.set(lod == 8 ? source.address : source.settings.bases[7 - lod], address);
}

GLIDE_API int __stdcall grLfbLock(uint type, uint buffer, uint format, uint origin, int pixelPipeline, GrLfbInfo* info)
{
    return g_voodoo.lock(type, buffer, format, origin, pixelPipeline, info);
}

GLIDE_API int __stdcall grLfbUnlock(uint type, uint buffer)
{
    return buffer <= GR_BUFFER_DEPTHBUFFER && g_voodoo.unlock(type, buffer);
}

GLIDE_API int __stdcall grLfbReadRegion(uint buffer, uint x, uint y, uint width, uint height, uint stride, uint8* data)
{
    if(buffer > GR_BUFFER_AUXBUFFER || g_voodoo.isLocked(GR_LFB_READ_ONLY))
        return 0;

    // the order of the channels which the game has chosen only matters for writing
    const bool depth = buffer == GR_BUFFER_AUXBUFFER;
    return g_voodoo.readRegion(buffer, x, y, depth ? GR_LFBWRITEMODE_ZA16 : GR_LFBWRITEMODE_565, GR_COLORFORMAT_ARGB, width, height, stride, data);
}

GLIDE_API void __stdcall grLfbConstantAlpha(uint8 alpha)
{
    g_voodoo.getState().lockAlpha = alpha;
}

GLIDE_API void __stdcall grLfbConstantDepth(uint16 depth)
{
    g_voodoo.getState().lockDepth = depth;
}

GLIDE_API void __stdcall grLfbWriteColorFormat(uint format)
{
    // what the game has written into an open lock still has the old order
    g_voodoo.storeLocks();
    g_voodoo.getState().lockColorFormat = format;
    g_voodoo.reloadLocks();
}

GLIDE_API void __stdcall grLfbWriteColorSwizzle(int, int)
{
    // only matters for processors with the other byte order
}

GLIDE_API void __stdcall grCheckForRoom(int)
{
}

GLIDE_API void __stdcall grSplash(float, float, float, float, uint)
{
}

GLIDE_API int __stdcall guEncodeRLE16(void*, const void*, uint, uint)
{
    // packs an image for grLfbWriteRegion, but no version of that function can read it
    return 0;
}

GLIDE_API void __stdcall guGammaCorrectionRGB(float red, float green, float blue)
{
    const float gamma[] = {red, green, blue};
    g_voodoo.getScreen().setGamma([&](uint channel, uint level) { return std::pow(level / 255.0f, 1.0f / gamma[channel]); });
}

GLIDE_API float __stdcall guFogTableIndexToW(int index)
{
    return std::exp2(3.0f + (index >> 2)) / (8 - (index & 3));
}

// the curve gives the density of the fog from 0 to 1 for a value of w
template<typename F>
static void generateFog(uint8* table, const F& curve)
{
    for(int i = 0; i < 64; i++)
        table[i] = static_cast<uint8>(std::clamp(curve(guFogTableIndexToW(i)), 0.0f, 1.0f) * 255.0f);
}

GLIDE_API void __stdcall guFogGenerateExp(uint8* table, float density)
{
    const float end = 1.0f - std::exp(-density * guFogTableIndexToW(63));
    generateFog(table, [&](float w) { return (1.0f - std::exp(-density * w)) / end; });
}

GLIDE_API void __stdcall guFogGenerateExp2(uint8* table, float density)
{
    const auto curve = [&](float w) { return 1.0f - std::exp(-density * w * density * w); };
    const float end = curve(guFogTableIndexToW(63));
    generateFog(table, [&](float w) { return curve(w) / end; });
}

GLIDE_API void __stdcall guFogGenerateLinear(uint8* table, float nearW, float farW)
{
    generateFog(table, [&](float w) { return (w - nearW) / (farW - nearW); });
}
