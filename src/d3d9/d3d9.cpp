/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "direct3d.h"

// the functions which the library exports, their names are in d3d9.def

IDirect3D9* __stdcall Direct3DCreate9(UINT)
{
    return new Direct3D(false);
}

HRESULT __stdcall Direct3DCreate9Ex(UINT, IDirect3D9Ex** direct3D)
{
    *direct3D = new Direct3D(true);
    return D3D_OK;
}

// D3DX, which is a part of many games, looks for these functions by their names

void* __stdcall Direct3DShaderValidatorCreate9()
{
    // checks the shaders which a game compiles, without such an object they are not checked
    return nullptr;
}

void __cdecl DebugSetLevel(DWORD)
{
}

void __cdecl DebugSetMute(BOOL)
{
}

// marks for debuggers

int __stdcall D3DPERF_BeginEvent(D3DCOLOR, const wchar_t*)
{
    return 0;
}

int __stdcall D3DPERF_EndEvent()
{
    return 0;
}

DWORD __stdcall D3DPERF_GetStatus()
{
    return 0;
}

BOOL __stdcall D3DPERF_QueryRepeatFrame()
{
    return FALSE;
}

void __stdcall D3DPERF_SetMarker(D3DCOLOR, const wchar_t*)
{
}

void __stdcall D3DPERF_SetOptions(DWORD)
{
}

void __stdcall D3DPERF_SetRegion(D3DCOLOR, const wchar_t*)
{
}
