/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef DIRECT3DTYPES_H
#define DIRECT3DTYPES_H

#include "direct3d7.h"
#include "surfaceinterface.h"

class Device7;
class DirectDraw;

// the interfaces and types which belong to a version of Direct3D
struct Direct3DTypes1
{
    typedef ::DirectDraw DirectDraw; // both are the same for all, but the templates need them before they are defined
    typedef Device7 Device;
    typedef d3d7::IDirect3D Interface;
    typedef d3d7::IDirect3DDevice DeviceInterface;
    typedef d3d7::IDirect3DViewport Viewport;
    typedef d3d7::IDirect3DMaterial Material;
    typedef d3d7::IDirect3DTexture Texture;
    typedef d3d7::IDirect3DVertexBuffer VertexBuffer;
    typedef SurfaceTypes1 Surface;
    typedef d3d7::D3DVERTEXTYPE VertexFormat;
    typedef d3d7::LPD3DENUMDEVICESCALLBACK DeviceCallback;
    typedef d3d7::LPD3DENUMTEXTUREFORMATSCALLBACK FormatCallback;
    static constexpr const IID& ID = d3d7::IID_IDirect3D;
    static constexpr const IID& DEVICE_ID = d3d7::IID_IDirect3DDevice;
    static constexpr DWORD VERSION = 1;
};

struct Direct3DTypes2 : Direct3DTypes1
{
    typedef d3d7::IDirect3D2 Interface;
    typedef d3d7::IDirect3DDevice2 DeviceInterface;
    typedef d3d7::IDirect3DViewport2 Viewport;
    typedef d3d7::IDirect3DMaterial2 Material;
    typedef d3d7::IDirect3DTexture2 Texture;
    static constexpr const IID& ID = d3d7::IID_IDirect3D2;
    static constexpr const IID& DEVICE_ID = d3d7::IID_IDirect3DDevice2;
    static constexpr const IID& TEXTURE_ID = d3d7::IID_IDirect3DTexture2;
    static constexpr DWORD VERSION = 2;
};

struct Direct3DTypes3 : Direct3DTypes2
{
    typedef d3d7::IDirect3D3 Interface;
    typedef d3d7::IDirect3DDevice3 DeviceInterface;
    typedef d3d7::IDirect3DViewport3 Viewport;
    typedef d3d7::IDirect3DMaterial3 Material;
    typedef SurfaceTypes4 Surface;
    typedef DWORD VertexFormat;
    typedef d3d7::LPD3DENUMPIXELFORMATSCALLBACK FormatCallback;
    static constexpr const IID& ID = d3d7::IID_IDirect3D3;
    static constexpr const IID& DEVICE_ID = d3d7::IID_IDirect3DDevice3;
    static constexpr DWORD VERSION = 3;
};

struct Direct3DTypes7 : Direct3DTypes3
{
    typedef d3d7::IDirect3D7 Interface;
    typedef d3d7::IDirect3DDevice7 DeviceInterface;
    typedef IDirectDrawSurface7 Texture;
    typedef d3d7::IDirect3DVertexBuffer7 VertexBuffer;
    typedef SurfaceTypes7 Surface;
    typedef d3d7::LPD3DENUMDEVICESCALLBACK7 DeviceCallback;
    static constexpr const IID& ID = d3d7::IID_IDirect3D7;
    static constexpr const IID& DEVICE_ID = d3d7::IID_IDirect3DDevice7;
    static constexpr const IID& TEXTURE_ID = IID_IDirectDrawSurface7;
    static constexpr DWORD VERSION = 7;
};

#endif
