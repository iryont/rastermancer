/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "direct3d.h"
#include "device.h"
#include <core/config.h>

#include <set>

typedef std::pair<UINT, UINT> SizePair;

// returns the modes of the monitor without their refresh rates, old games take their speed from 60 Hz
static const std::vector<SizePair>& getModes()
{
    static const std::vector<SizePair> MODES = [] {
        std::set<SizePair> sizes = {{640, 480}, {800, 600}, {1024, 768}, {1280, 960}, {1280, 1024}, {1600, 1200}};
        DEVMODEW mode = {.dmSize = sizeof(mode)};
        for(DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &mode); i++) {
            if(mode.dmPelsWidth >= 640 && mode.dmPelsHeight >= 480)
                sizes.emplace(mode.dmPelsWidth, mode.dmPelsHeight);
        }

        return std::vector(sizes.begin(), sizes.end());
    }();

    return MODES;
}

static DISPLAY_DEVICEW getPrimaryDisplay()
{
    DISPLAY_DEVICEW display = {.cb = sizeof(display)};
    for(DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &display, 0); i++) {
        if(display.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE)
            break;
    }

    return display;
}

static bool isDisplayFormat(D3DFORMAT format)
{
    return format == D3DFMT_X8R8G8B8 || format == D3DFMT_R5G6B5;
}

D3DDISPLAYMODE Direct3D::getDesktopMode()
{
    DEVMODEW mode = {.dmSize = sizeof(mode)};
    EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &mode);
    return {mode.dmPelsWidth, mode.dmPelsHeight, 60, D3DFMT_X8R8G8B8};
}

HRESULT Direct3D::QueryInterface(REFIID id, void** object)
{
    return ComObject::QueryInterface(m_extended && id == IID_IDirect3D9Ex ? IID_IDirect3D9 : id, object);
}

HRESULT Direct3D::GetAdapterIdentifier(UINT adapter, DWORD, D3DADAPTER_IDENTIFIER9* identifier)
{
    if(adapter)
        return D3DERR_INVALIDCALL;

    // some games ask while one of their own libraries still loads, where Windows does not allow to open the graphics card
    const DISPLAY_DEVICEW display = getPrimaryDisplay();
    *identifier = {};
    strcpy_s(identifier->Driver, "d3d9.dll");
    WideCharToMultiByte(CP_ACP, 0, display.DeviceString, -1, identifier->Description, sizeof(identifier->Description), nullptr, nullptr);
    WideCharToMultiByte(CP_ACP, 0, display.DeviceName, -1, identifier->DeviceName, sizeof(identifier->DeviceName), nullptr, nullptr);
    swscanf_s(display.DeviceID, L"PCI\\VEN_%lx&DEV_%lx&SUBSYS_%lx&REV_%lx", &identifier->VendorId, &identifier->DeviceId, &identifier->SubSysId, &identifier->Revision);
    identifier->DriverVersion.QuadPart = 0x001f000f000a1000;
    return D3D_OK;
}

UINT Direct3D::GetAdapterModeCount(UINT adapter, D3DFORMAT format)
{
    return !adapter && isDisplayFormat(format) ? static_cast<UINT>(getModes().size()) : 0;
}

HRESULT Direct3D::EnumAdapterModes(UINT adapter, D3DFORMAT format, UINT index, D3DDISPLAYMODE* mode)
{
    if(index >= GetAdapterModeCount(adapter, format))
        return D3DERR_INVALIDCALL;

    const auto [width, height] = getModes()[index];
    *mode = {width, height, 60, format};
    return D3D_OK;
}

HRESULT Direct3D::GetAdapterDisplayMode(UINT adapter, D3DDISPLAYMODE* mode)
{
    if(adapter)
        return D3DERR_INVALIDCALL;

    *mode = getDesktopMode();
    return D3D_OK;
}

HRESULT Direct3D::CheckDeviceType(UINT adapter, D3DDEVTYPE, D3DFORMAT display, D3DFORMAT buffer, BOOL windowed)
{
    const D3DFORMAT format = buffer == D3DFMT_UNKNOWN && windowed ? display : buffer;

    const bool drawable =
        format == D3DFMT_X8R8G8B8 ||
        format == D3DFMT_A8R8G8B8 ||
        format == D3DFMT_R5G6B5 ||
        format == D3DFMT_X1R5G5B5 ||
        format == D3DFMT_A1R5G5B5 ||
        format == D3DFMT_A2R10G10B10;

    return !adapter && isDisplayFormat(display) && drawable ? D3D_OK : D3DERR_NOTAVAILABLE;
}

HRESULT Direct3D::CheckDeviceFormat(UINT adapter, D3DDEVTYPE, D3DFORMAT, DWORD usage, D3DRESOURCETYPE resource, D3DFORMAT format)
{
    const Format* description = format::find(format);
    if(adapter || !description || !description->isOffered())
        return D3DERR_NOTAVAILABLE;

    // the graphics card makes the smaller levels of these two only
    if(usage & D3DUSAGE_AUTOGENMIPMAP && resource != D3DRTYPE_TEXTURE && resource != D3DRTYPE_CUBETEXTURE)
        return D3DERR_INVALIDCALL;

    if(description->isDepth()) {
        // nothing can read a texture with several samples per pixel
        const bool readable = resource == D3DRTYPE_TEXTURE && g_config.antialiasing <= 1;
        return usage & D3DUSAGE_RENDERTARGET || (resource != D3DRTYPE_SURFACE && !readable) ? D3DERR_NOTAVAILABLE : D3D_OK;
    }

    if(usage & D3DUSAGE_DEPTHSTENCIL)
        return D3DERR_NOTAVAILABLE;
    if(usage & D3DUSAGE_RENDERTARGET && !description->isDrawable())
        return D3DERR_NOTAVAILABLE;
    if(usage & (D3DUSAGE_QUERY_SRGBREAD | D3DUSAGE_QUERY_SRGBWRITE) && description->view == description->srgbView)
        return D3DERR_NOTAVAILABLE;

    return usage & D3DUSAGE_AUTOGENMIPMAP && !description->isDrawable() ? D3DOK_NOAUTOGEN : D3D_OK;
}

HRESULT Direct3D::CheckDeviceMultiSampleType(UINT adapter, D3DDEVTYPE, D3DFORMAT format, BOOL, D3DMULTISAMPLE_TYPE samples, DWORD* levels)
{
    if(levels)
        *levels = 1;

    const Format* description = format::find(format);
    if(adapter || !description || !g_renderer.open())
        return D3DERR_INVALIDCALL;

    UINT quality = 0;
    g_renderer.getDevice()->CheckMultisampleQualityLevels(description->isDepth() ? DXGI_FORMAT_D32_FLOAT_S8X24_UINT : description->view, getSamples(samples), &quality);
    return quality && samples != D3DMULTISAMPLE_NONMASKABLE ? D3D_OK : D3DERR_NOTAVAILABLE;
}

HRESULT Direct3D::GetDeviceCaps(UINT adapter, D3DDEVTYPE, D3DCAPS9* caps)
{
    if(adapter)
        return D3DERR_INVALIDCALL;

    const DWORD filters =
        D3DPTFILTERCAPS_MINFPOINT |
        D3DPTFILTERCAPS_MINFLINEAR |
        D3DPTFILTERCAPS_MINFANISOTROPIC |
        D3DPTFILTERCAPS_MIPFPOINT |
        D3DPTFILTERCAPS_MIPFLINEAR |
        D3DPTFILTERCAPS_MAGFPOINT |
        D3DPTFILTERCAPS_MAGFLINEAR;

    const DWORD comparisons =
        D3DPCMPCAPS_NEVER |
        D3DPCMPCAPS_LESS |
        D3DPCMPCAPS_EQUAL |
        D3DPCMPCAPS_LESSEQUAL |
        D3DPCMPCAPS_GREATER |
        D3DPCMPCAPS_NOTEQUAL |
        D3DPCMPCAPS_GREATEREQUAL |
        D3DPCMPCAPS_ALWAYS;

    const DWORD blends =
        D3DPBLENDCAPS_ZERO |
        D3DPBLENDCAPS_ONE |
        D3DPBLENDCAPS_SRCCOLOR |
        D3DPBLENDCAPS_INVSRCCOLOR |
        D3DPBLENDCAPS_SRCALPHA |
        D3DPBLENDCAPS_INVSRCALPHA |
        D3DPBLENDCAPS_DESTALPHA |
        D3DPBLENDCAPS_INVDESTALPHA |
        D3DPBLENDCAPS_DESTCOLOR |
        D3DPBLENDCAPS_INVDESTCOLOR |
        D3DPBLENDCAPS_SRCALPHASAT |
        D3DPBLENDCAPS_BOTHSRCALPHA |
        D3DPBLENDCAPS_BOTHINVSRCALPHA |
        D3DPBLENDCAPS_BLENDFACTOR;

    const DWORD addresses =
        D3DPTADDRESSCAPS_WRAP |
        D3DPTADDRESSCAPS_MIRROR |
        D3DPTADDRESSCAPS_CLAMP |
        D3DPTADDRESSCAPS_BORDER |
        D3DPTADDRESSCAPS_INDEPENDENTUV |
        D3DPTADDRESSCAPS_MIRRORONCE;

    *caps = {};
    caps->DeviceType = D3DDEVTYPE_HAL;
    caps->Caps = D3DCAPS_READ_SCANLINE;
    caps->Caps2 = D3DCAPS2_FULLSCREENGAMMA | D3DCAPS2_DYNAMICTEXTURES | D3DCAPS2_CANAUTOGENMIPMAP | D3DCAPS2_CANMANAGERESOURCE;
    caps->Caps3 = D3DCAPS3_ALPHA_FULLSCREEN_FLIP_OR_DISCARD | D3DCAPS3_COPY_TO_VIDMEM | D3DCAPS3_COPY_TO_SYSTEMMEM;

    caps->PresentationIntervals =
        D3DPRESENT_INTERVAL_IMMEDIATE |
        D3DPRESENT_INTERVAL_ONE |
        D3DPRESENT_INTERVAL_TWO |
        D3DPRESENT_INTERVAL_THREE |
        D3DPRESENT_INTERVAL_FOUR;

    caps->CursorCaps = D3DCURSORCAPS_COLOR;

    caps->DevCaps =
        D3DDEVCAPS_EXECUTESYSTEMMEMORY |
        D3DDEVCAPS_EXECUTEVIDEOMEMORY |
        D3DDEVCAPS_TLVERTEXSYSTEMMEMORY |
        D3DDEVCAPS_TLVERTEXVIDEOMEMORY |
        D3DDEVCAPS_TEXTUREVIDEOMEMORY |
        D3DDEVCAPS_DRAWPRIMTLVERTEX |
        D3DDEVCAPS_CANRENDERAFTERFLIP |
        D3DDEVCAPS_TEXTURENONLOCALVIDMEM |
        D3DDEVCAPS_DRAWPRIMITIVES2 |
        D3DDEVCAPS_DRAWPRIMITIVES2EX |
        D3DDEVCAPS_HWTRANSFORMANDLIGHT |
        D3DDEVCAPS_HWRASTERIZATION |
        D3DDEVCAPS_PUREDEVICE;

    caps->PrimitiveMiscCaps =
        D3DPMISCCAPS_MASKZ |
        D3DPMISCCAPS_CULLNONE |
        D3DPMISCCAPS_CULLCW |
        D3DPMISCCAPS_CULLCCW |
        D3DPMISCCAPS_COLORWRITEENABLE |
        D3DPMISCCAPS_CLIPTLVERTS |
        D3DPMISCCAPS_TSSARGTEMP |
        D3DPMISCCAPS_BLENDOP |
        D3DPMISCCAPS_INDEPENDENTWRITEMASKS |
        D3DPMISCCAPS_PERSTAGECONSTANT |
        D3DPMISCCAPS_FOGANDSPECULARALPHA |
        D3DPMISCCAPS_SEPARATEALPHABLEND |
        D3DPMISCCAPS_MRTINDEPENDENTBITDEPTHS |
        D3DPMISCCAPS_MRTPOSTPIXELSHADERBLENDING |
        D3DPMISCCAPS_FOGVERTEXCLAMPED;

    caps->RasterCaps =
        D3DPRASTERCAPS_ZTEST |
        D3DPRASTERCAPS_FOGVERTEX |
        D3DPRASTERCAPS_FOGTABLE |
        D3DPRASTERCAPS_MIPMAPLODBIAS |
        D3DPRASTERCAPS_FOGRANGE |
        D3DPRASTERCAPS_ANISOTROPY |
        D3DPRASTERCAPS_WFOG |
        D3DPRASTERCAPS_ZFOG |
        D3DPRASTERCAPS_COLORPERSPECTIVE |
        D3DPRASTERCAPS_SCISSORTEST |
        D3DPRASTERCAPS_SLOPESCALEDEPTHBIAS |
        D3DPRASTERCAPS_DEPTHBIAS;

    caps->ZCmpCaps = caps->AlphaCmpCaps = comparisons;
    caps->SrcBlendCaps = caps->DestBlendCaps = blends;
    caps->ShadeCaps = D3DPSHADECAPS_COLORGOURAUDRGB | D3DPSHADECAPS_SPECULARGOURAUDRGB | D3DPSHADECAPS_ALPHAGOURAUDBLEND | D3DPSHADECAPS_FOGGOURAUD;

    caps->TextureCaps =
        D3DPTEXTURECAPS_PERSPECTIVE |
        D3DPTEXTURECAPS_ALPHA |
        D3DPTEXTURECAPS_TEXREPEATNOTSCALEDBYSIZE |
        D3DPTEXTURECAPS_PROJECTED |
        D3DPTEXTURECAPS_CUBEMAP |
        D3DPTEXTURECAPS_VOLUMEMAP |
        D3DPTEXTURECAPS_MIPMAP |
        D3DPTEXTURECAPS_MIPVOLUMEMAP |
        D3DPTEXTURECAPS_MIPCUBEMAP;

    caps->TextureFilterCaps = caps->CubeTextureFilterCaps = caps->VolumeTextureFilterCaps = filters;
    caps->StretchRectFilterCaps = D3DPTFILTERCAPS_MINFPOINT | D3DPTFILTERCAPS_MINFLINEAR | D3DPTFILTERCAPS_MAGFPOINT | D3DPTFILTERCAPS_MAGFLINEAR;
    caps->VertexTextureFilterCaps = D3DPTFILTERCAPS_MINFPOINT | D3DPTFILTERCAPS_MAGFPOINT;
    caps->TextureAddressCaps = caps->VolumeTextureAddressCaps = addresses;
    caps->LineCaps = D3DLINECAPS_TEXTURE | D3DLINECAPS_ZTEST | D3DLINECAPS_BLEND | D3DLINECAPS_ALPHACMP | D3DLINECAPS_FOG;

    caps->MaxTextureWidth = caps->MaxTextureHeight = 8192;
    caps->MaxVolumeExtent = 2048;
    caps->MaxTextureRepeat = 8192;
    caps->MaxTextureAspectRatio = 8192;
    caps->MaxAnisotropy = 16;
    caps->MaxVertexW = 1e10f;
    caps->GuardBandLeft = caps->GuardBandTop = -32768.0f;
    caps->GuardBandRight = caps->GuardBandBottom = 32768.0f;

    caps->StencilCaps =
        D3DSTENCILCAPS_KEEP |
        D3DSTENCILCAPS_ZERO |
        D3DSTENCILCAPS_REPLACE |
        D3DSTENCILCAPS_INCRSAT |
        D3DSTENCILCAPS_DECRSAT |
        D3DSTENCILCAPS_INVERT |
        D3DSTENCILCAPS_INCR |
        D3DSTENCILCAPS_DECR |
        D3DSTENCILCAPS_TWOSIDED;

    caps->FVFCaps = D3DFVFCAPS_PSIZE | 8;

    caps->TextureOpCaps =
        D3DTEXOPCAPS_DISABLE |
        D3DTEXOPCAPS_SELECTARG1 |
        D3DTEXOPCAPS_SELECTARG2 |
        D3DTEXOPCAPS_MODULATE |
        D3DTEXOPCAPS_MODULATE2X |
        D3DTEXOPCAPS_MODULATE4X |
        D3DTEXOPCAPS_ADD |
        D3DTEXOPCAPS_ADDSIGNED |
        D3DTEXOPCAPS_ADDSIGNED2X |
        D3DTEXOPCAPS_SUBTRACT |
        D3DTEXOPCAPS_ADDSMOOTH |
        D3DTEXOPCAPS_BLENDDIFFUSEALPHA |
        D3DTEXOPCAPS_BLENDTEXTUREALPHA |
        D3DTEXOPCAPS_BLENDFACTORALPHA |
        D3DTEXOPCAPS_BLENDTEXTUREALPHAPM |
        D3DTEXOPCAPS_BLENDCURRENTALPHA |
        D3DTEXOPCAPS_MODULATEALPHA_ADDCOLOR |
        D3DTEXOPCAPS_MODULATECOLOR_ADDALPHA |
        D3DTEXOPCAPS_MODULATEINVALPHA_ADDCOLOR |
        D3DTEXOPCAPS_MODULATEINVCOLOR_ADDALPHA |
        D3DTEXOPCAPS_BUMPENVMAP |
        D3DTEXOPCAPS_BUMPENVMAPLUMINANCE |
        D3DTEXOPCAPS_DOTPRODUCT3 |
        D3DTEXOPCAPS_MULTIPLYADD |
        D3DTEXOPCAPS_LERP;

    caps->MaxTextureBlendStages = caps->MaxSimultaneousTextures = 8;

    caps->VertexProcessingCaps =
        D3DVTXPCAPS_TEXGEN |
        D3DVTXPCAPS_TEXGEN_SPHEREMAP |
        D3DVTXPCAPS_MATERIALSOURCE7 |
        D3DVTXPCAPS_DIRECTIONALLIGHTS |
        D3DVTXPCAPS_POSITIONALLIGHTS |
        D3DVTXPCAPS_LOCALVIEWER;

    caps->MaxActiveLights = 8;
    caps->MaxUserClipPlanes = 6;
    caps->MaxVertexBlendMatrices = 4;
    caps->MaxPointSize = 256.0f;
    caps->MaxPrimitiveCount = 0x555555;
    caps->MaxVertexIndex = 0xffffff;
    caps->MaxStreams = VertexDeclaration::STREAM_COUNT;
    caps->MaxStreamStride = VertexDeclaration::LARGEST_STRIDE;

    caps->VertexShaderVersion = D3DVS_VERSION(3, 0);
    caps->MaxVertexShaderConst = 256;
    caps->PixelShaderVersion = D3DPS_VERSION(3, 0);
    caps->PixelShader1xMaxValue = 65504.0f;

    caps->DevCaps2 = D3DDEVCAPS2_STREAMOFFSET | D3DDEVCAPS2_CAN_STRETCHRECT_FROM_TEXTURES | D3DDEVCAPS2_VERTEXELEMENTSCANSHARESTREAMOFFSET;
    caps->NumberOfAdaptersInGroup = 1;

    caps->DeclTypes =
        D3DDTCAPS_UBYTE4 |
        D3DDTCAPS_UBYTE4N |
        D3DDTCAPS_SHORT2N |
        D3DDTCAPS_SHORT4N |
        D3DDTCAPS_USHORT2N |
        D3DDTCAPS_USHORT4N |
        D3DDTCAPS_FLOAT16_2 |
        D3DDTCAPS_FLOAT16_4;

    caps->NumSimultaneousRTs = 4;
    caps->VS20Caps = {D3DVS20CAPS_PREDICATION, 24, 32, 4};

    caps->PS20Caps = {
        .Caps =
            D3DPS20CAPS_ARBITRARYSWIZZLE |
            D3DPS20CAPS_GRADIENTINSTRUCTIONS |
            D3DPS20CAPS_PREDICATION |
            D3DPS20CAPS_NODEPENDENTREADLIMIT |
            D3DPS20CAPS_NOTEXINSTRUCTIONLIMIT,
        .DynamicFlowControlDepth = 24,
        .NumTemps = 32,
        .StaticFlowControlDepth = 4,
        .NumInstructionSlots = 512,
    };

    caps->MaxVShaderInstructionsExecuted = caps->MaxPShaderInstructionsExecuted = 65535;
    caps->MaxVertexShader30InstructionSlots = caps->MaxPixelShader30InstructionSlots = 32768;
    return D3D_OK;
}

HRESULT Direct3D::CreateDevice(UINT adapter, D3DDEVTYPE type, HWND window, DWORD flags, D3DPRESENT_PARAMETERS* parameters, IDirect3DDevice9** result)
{
    *result = nullptr;
    if(adapter || !parameters)
        return D3DERR_INVALIDCALL;

    ComPtr<Device> device;
    device.Attach(new Device(this, {adapter, type, window, flags}));
    const HRESULT error = device->Reset(parameters);
    if(SUCCEEDED(error))
        *result = device.Detach();

    return error;
}

HRESULT Direct3D::EnumAdapterModesEx(UINT adapter, const D3DDISPLAYMODEFILTER* filter, UINT index, D3DDISPLAYMODEEX* mode)
{
    D3DDISPLAYMODE plain;
    const HRESULT error = EnumAdapterModes(adapter, filter->Format, index, &plain);
    if(SUCCEEDED(error))
        *mode = {sizeof(*mode), plain.Width, plain.Height, plain.RefreshRate, plain.Format, D3DSCANLINEORDERING_PROGRESSIVE};

    return error;
}

HRESULT Direct3D::GetAdapterDisplayModeEx(UINT, D3DDISPLAYMODEEX* mode, D3DDISPLAYROTATION* rotation)
{
    const D3DDISPLAYMODE plain = getDesktopMode();
    if(mode)
        *mode = {sizeof(*mode), plain.Width, plain.Height, plain.RefreshRate, plain.Format, D3DSCANLINEORDERING_PROGRESSIVE};
    if(rotation)
        *rotation = D3DDISPLAYROTATION_IDENTITY;

    return D3D_OK;
}

HRESULT Direct3D::CreateDeviceEx(UINT adapter, D3DDEVTYPE type, HWND window, DWORD flags, D3DPRESENT_PARAMETERS* parameters, D3DDISPLAYMODEEX*, IDirect3DDevice9Ex** device)
{
    IDirect3DDevice9* created = nullptr;
    const HRESULT error = CreateDevice(adapter, type, window, flags, parameters, &created);
    *device = static_cast<IDirect3DDevice9Ex*>(created);
    return error;
}

HRESULT Direct3D::GetAdapterLUID(UINT, LUID* id)
{
    if(!g_renderer.open())
        return D3DERR_NOTAVAILABLE;

    ComPtr<IDXGIDevice> device;
    ComPtr<IDXGIAdapter> adapter;
    DXGI_ADAPTER_DESC desc = {};
    g_renderer.getDevice()->QueryInterface(IID_PPV_ARGS(&device));
    device->GetAdapter(&adapter);
    adapter->GetDesc(&desc);
    *id = desc.AdapterLuid;
    return D3D_OK;
}
