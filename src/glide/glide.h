/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef GLIDE_H
#define GLIDE_H

#include "voodoo.h"

// the names, the parameters and their order are given by the Glide libraries of 3dfx
#define GLIDE_API extern "C" __declspec(dllexport)

// describes the levels of a texture which the game passes to the library
struct GrTexInfo
{
    int smallLod;
    int largeLod;
    int aspectRatio;
    int format;
    const void* data;
};

namespace glide
{
    // each version numbers the sizes of the levels and the aspect ratios in its own way
    TextureSource getTextureSource(uint32 address, uint evenOdd, const GrTexInfo& info);
    // sets the place of a level for grTexMultibaseAddress, whose numbers differ as well
    void setTextureBase(int unit, uint lod, uint32 address);
    // returns a bias of the levels as the card keeps it: quarters of a level in six bits, the highest one is the sign
    uint getLodBias(float bias);
    // games add this value to a coordinate to round it to a fraction of a pixel and leave it to the card to drop it
    inline float unsnap(float value) { return value >= 1 << 17 ? value - (3 << 18) : value; }
    // the card has two texture units, a game for a card with three of them also names a third one, which changes nothing
    inline bool hasUnit(int unit) { return unit == 0 || unit == 1; }
    // sets everything which a version keeps beside the card to its defaults
    void resetVersionState();
}

// the functions which others build on
GLIDE_API int __stdcall grSstVRetraceOn();
GLIDE_API uint32 __stdcall grSstVideoLine();
GLIDE_API int __stdcall grSstWinOpen(HWND window, uint resolution, uint refreshRate, uint colorFormat, uint origin, int, int);
GLIDE_API void __stdcall grAlphaBlendFunction(uint colorSource, uint colorDestination, uint alphaSource, uint alphaDestination);
GLIDE_API void __stdcall grAlphaCombine(uint function, uint factor, uint local, uint other, int invert);
GLIDE_API void __stdcall grColorCombine(uint function, uint factor, uint local, uint other, int invert);
GLIDE_API void __stdcall grTexClampMode(int unit, uint clampS, uint clampT);
GLIDE_API void __stdcall grTexCombine(int unit, uint rgbFunction, uint rgbFactor, uint alphaFunction, uint alphaFactor, int rgbInvert, int alphaInvert);
GLIDE_API void __stdcall grTexDownloadMipMap(int unit, uint32 address, uint evenOdd, const GrTexInfo* info);
GLIDE_API void __stdcall grTexDownloadMipMapLevel(int unit, uint32 address, int lod, int largeLod, int aspectRatio, int format, uint evenOdd, const void* data);
GLIDE_API void __stdcall grTexFilterMode(int unit, uint minFilter, uint magFilter);
GLIDE_API void __stdcall grTexLodBiasValue(int unit, float bias);
GLIDE_API void __stdcall grTexMipMapMode(int unit, uint mode, int blendLevels);
GLIDE_API void __stdcall grTexMultibase(int unit, int enable);
GLIDE_API void __stdcall grTexSource(int unit, uint32 address, uint evenOdd, const GrTexInfo* info);
GLIDE_API void __stdcall guGammaCorrectionRGB(float red, float green, float blue);

#endif
