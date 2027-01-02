/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "d3d8.h"
#include "direct3d8.h"

// the functions which the library exports, their names are in d3d8.def

IDirect3D8* __stdcall Direct3DCreate8(UINT)
{
    return wrapper8::wrap<Direct3D8>(new Direct3D(false));
}

HRESULT __stdcall ValidatePixelShader(const DWORD*, const D3DCAPS8*, BOOL, char**)
{
    return D3D_OK;
}

HRESULT __stdcall ValidateVertexShader(const DWORD*, const DWORD*, const D3DCAPS8*, BOOL, char**)
{
    return D3D_OK;
}

void __cdecl DebugSetMute(BOOL)
{
}
