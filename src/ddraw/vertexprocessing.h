/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef VERTEXPROCESSING_H
#define VERTEXPROCESSING_H

#include "direct3d7.h"
#include <core/types.h>

class Device;
struct DeviceState;

namespace vertexprocessing
{
    // does the work of the vertex shader in memory, for games which want to have or to keep the result,
    // they decide whether the values which it does not change are copied,
    // the clip status tells with its lowest bits which borders of the clip volume some of the positions are behind and with the next ones the same for all
    void processVertices(Device& device, bool lighting, DWORD sourceFvf, const uint8* source, DWORD fvf, uint8* destination, uint count, bool copies, DWORD* clipStatus = nullptr);
    // also tells which borders of the clip volume some and all of the positions are behind, if the game wants to know it
    void transformPositions(const DeviceState& state, DWORD count, d3d7::D3DTRANSFORMDATA& data, bool clips);
}

#endif
