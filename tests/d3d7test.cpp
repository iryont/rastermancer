/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "test.h"

#include <array>
#include <bit>
#define DIRECT3D_VERSION 0x0700
#include <d3d.h>
#include <vector>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

constexpr D3DCOLOR RED = 0xffff0000, GREEN = 0xff00ff00, BLUE = 0xff0000ff, WHITE = 0xffffffff, BLACK = 0xff000000;
constexpr D3DMATRIX IDENTITY = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

// the corners of a square around the center, which looks at the camera
static constexpr D3DVERTEX SQUARE[] = {
    {{-0.5f}, {0.5f}, {0.5f}, {0}, {0}, {-1}, {0}, {0}},
    {{0.5f}, {0.5f}, {0.5f}, {0}, {0}, {-1}, {1}, {0}},
    {{0.5f}, {-0.5f}, {0.5f}, {0}, {0}, {-1}, {1}, {1}},
    {{-0.5f}, {-0.5f}, {0.5f}, {0}, {0}, {-1}, {0}, {1}},
};

static ComPtr<IDirectDraw7> s_directDraw;
static ComPtr<IDirectDrawSurface7> s_target;

// the headers of the time put every number of these into a union
static constexpr D3DCOLORVALUE createColor(float red, float green, float blue, float alpha = 0.0f)
{
    return {{red}, {green}, {blue}, {alpha}};
}

static constexpr D3DVECTOR createVector(float x, float y, float z)
{
    return {{x}, {y}, {z}};
}

static constexpr DDPIXELFORMAT createFormat(DWORD bits, DWORD red, DWORD green, DWORD blue, DWORD alpha = 0)
{
    return {sizeof(DDPIXELFORMAT), DDPF_RGB | (alpha ? DDPF_ALPHAPIXELS : 0ul), 0, {bits}, {red}, {green}, {blue}, {alpha}};
}

static ComPtr<IDirectDrawSurface7> createSurface(DWORD width, DWORD height, DWORD caps, const DDPIXELFORMAT& format = createFormat(32, 0xff0000, 0xff00, 0xff), DWORD caps2 = 0)
{
    DDSURFACEDESC2 desc = {sizeof(desc)};
    desc.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT;
    desc.dwWidth = width;
    desc.dwHeight = height;
    desc.ddpfPixelFormat = format;
    desc.ddsCaps = {caps, caps2};
    ComPtr<IDirectDrawSurface7> surface;
    check(s_directDraw->CreateSurface(&desc, &surface, nullptr), DD_OK);
    return surface;
}

// creates a target with a depth buffer
static ComPtr<IDirectDrawSurface7> createTarget()
{
    const auto surface = createSurface(64, 32, DDSCAPS_OFFSCREENPLAIN | DDSCAPS_3DDEVICE | DDSCAPS_VIDEOMEMORY);
    DDPIXELFORMAT format = {sizeof(format), DDPF_ZBUFFER, 0, {16}, {0}, {0xffff}};
    const auto depth = createSurface(64, 32, DDSCAPS_ZBUFFER | DDSCAPS_VIDEOMEMORY, format);
    check(surface->AddAttachedSurface(depth.Get()), DD_OK);
    return surface;
}

template<typename T>
static void setPixels(IDirectDrawSurface7* surface, uint width, const std::vector<T>& pixels)
{
    DDSURFACEDESC2 desc = {sizeof(desc)};
    check(surface->Lock(nullptr, &desc, DDLOCK_WAIT, nullptr), DD_OK);
    for(uint i = 0; i < pixels.size(); i++)
        reinterpret_cast<T*>(static_cast<uint8*>(desc.lpSurface) + i / width * desc.lPitch)[i % width] = pixels[i];

    check(surface->Unlock(nullptr), DD_OK);
}

// compares a pixel of the target, every channel may be off by one
static void checkPixel(uint x, uint y, D3DCOLOR expected, const std::source_location& location = std::source_location::current())
{
    DDSURFACEDESC2 desc = {sizeof(desc)};
    check(s_target->Lock(nullptr, &desc, DDLOCK_WAIT | DDLOCK_READONLY, nullptr), DD_OK);
    const D3DCOLOR color = 0xff000000 | reinterpret_cast<const D3DCOLOR*>(static_cast<const uint8*>(desc.lpSurface) + y * desc.lPitch)[x];
    check(s_target->Unlock(nullptr), DD_OK);

    bool close = true;
    for(const uint shift : {0, 8, 16})
        close &= std::abs(static_cast<int>(color >> shift & 0xff) - static_cast<int>(expected >> shift & 0xff)) <= 1;

    if(!close)
        check(color, expected, location);
}

static void fill(D3DCOLOR color)
{
    DDBLTFX effects = {sizeof(effects)};
    effects.dwFillColor = color;
    check(s_target->Blt(nullptr, nullptr, nullptr, DDBLT_COLORFILL | DDBLT_WAIT, &effects), DD_OK);
}

// draws a rectangle which a texture spans once, its corners are moved to the edges of the pixels
template<typename Device>
static void drawRectangle(Device* device, float left, float top, float right, float bottom, D3DCOLOR color, float z = 0.0f, DWORD flags = 0)
{
    D3DTLVERTEX corners[4] = {};
    for(uint i = 0; i < 4; i++) {
        const bool isRight = i == 1 || i == 2;
        const bool isLower = i > 1;

        corners[i] = {
            .sx = (isRight ? right : left) - 0.5f,
            .sy = (isLower ? bottom : top) - 0.5f,
            .sz = z,
            .rhw = 1.0f,
            .color = color,
            .specular = 0,
            .tu = isRight ? 1.0f : 0.0f,
            .tv = isLower ? 1.0f : 0.0f,
        };
    }

    check(device->DrawPrimitive(D3DPT_TRIANGLEFAN, D3DFVF_TLVERTEX, corners, 4, flags), D3D_OK);
}

static void testDevice(IDirect3DDevice7* device)
{
    check(device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, BLUE, 1.0f, 0), D3D_OK);
    drawRectangle(device, 10, 10, 20, 20, RED);
    checkPixel(10, 10, RED);
    checkPixel(19, 19, RED);
    checkPixel(9, 10, BLUE);
    checkPixel(20, 19, BLUE);

    // the viewport stays the same for another target
    D3DVIEWPORT7 viewport = {4, 4, 8, 8, 0.0f, 1.0f};
    check(device->SetViewport(&viewport), D3D_OK);
    const auto other = createSurface(32, 16, DDSCAPS_OFFSCREENPLAIN | DDSCAPS_3DDEVICE | DDSCAPS_VIDEOMEMORY);
    check(device->SetRenderTarget(other.Get(), 0), D3D_OK);
    check(device->SetRenderTarget(s_target.Get(), 0), D3D_OK);
    check(device->GetViewport(&viewport), D3D_OK);
    check(viewport.dwX, 4);
    check(viewport.dwWidth, 8);
    viewport = {0, 0, 64, 32, 0.0f, 1.0f};
    check(device->SetViewport(&viewport), D3D_OK);

    // a target without a depth buffer cannot clear one and keeps its image then
    const auto plain = createSurface(64, 32, DDSCAPS_OFFSCREENPLAIN | DDSCAPS_3DDEVICE | DDSCAPS_VIDEOMEMORY);
    check(device->SetRenderTarget(plain.Get(), 0), D3D_OK);
    check(device->Clear(0, nullptr, D3DCLEAR_TARGET, GREEN, 1.0f, 0), D3D_OK);
    check(device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, RED, 1.0f, 0), D3DERR_ZBUFFER_NOTPRESENT);
    check(device->SetRenderTarget(s_target.Get(), 0), D3D_OK);
    check(s_target->Blt(nullptr, plain.Get(), nullptr, DDBLT_WAIT, nullptr), DD_OK);
    checkPixel(1, 1, GREEN);

    // the depth buffer is filled with numbers of its format
    ComPtr<IDirectDrawSurface7> depth;
    DDSCAPS2 caps = {DDSCAPS_ZBUFFER};
    check(s_target->GetAttachedSurface(&caps, &depth), DD_OK);
    DDBLTFX effects = {sizeof(effects)};
    effects.dwFillDepth = 0x8000;
    check(depth->Blt(nullptr, nullptr, nullptr, DDBLT_DEPTHFILL | DDBLT_WAIT, &effects), DD_OK);
    fill(0);
    drawRectangle(device, 0, 0, 4, 4, RED, 0.499f);
    drawRectangle(device, 4, 0, 8, 4, GREEN, 0.501f);
    checkPixel(1, 1, RED);
    checkPixel(5, 1, BLACK);

    // some games look at what is drawn there and others draw to it themselves
    DDSURFACEDESC2 desc = {sizeof(desc)};
    drawRectangle(device, 0, 0, 4, 4, RED, 0.25f);
    check(depth->Lock(nullptr, &desc, DDLOCK_WAIT, nullptr), DD_OK);
    auto* const row = reinterpret_cast<WORD*>(static_cast<uint8*>(desc.lpSurface) + desc.lPitch);
    check(row[1], 0x4000);
    check(row[5], 0x8000);
    row[6] = 0x1000;
    check(depth->Unlock(nullptr), DD_OK);
    drawRectangle(device, 0, 0, 8, 4, GREEN, 0.125f);
    checkPixel(1, 1, GREEN);
    checkPixel(5, 1, GREEN);
    checkPixel(6, 1, BLACK);

    // the ends of the depth range cut off what the game has transformed itself, but only while the depth test is on
    check(device->Clear(0, nullptr, D3DCLEAR_ZBUFFER, 0, 1.0f, 0), D3D_OK);
    drawRectangle(device, 8, 0, 12, 4, RED, 1.5f);
    checkPixel(9, 1, BLACK);
    device->SetRenderState(D3DRENDERSTATE_ZENABLE, FALSE);
    drawRectangle(device, 8, 0, 12, 4, RED, 1.5f);
    checkPixel(9, 1, RED);

    DWORD block = 0, value = 0;
    device->SetRenderState(D3DRENDERSTATE_AMBIENT, 1);
    check(device->BeginStateBlock(), D3D_OK);
    device->SetRenderState(D3DRENDERSTATE_AMBIENT, 2);
    check(device->EndStateBlock(&block), D3D_OK);
    device->GetRenderState(D3DRENDERSTATE_AMBIENT, &value);
    check(value, 1);
    check(device->ApplyStateBlock(block), D3D_OK);
    device->GetRenderState(D3DRENDERSTATE_AMBIENT, &value);
    check(value, 2);
    check(device->DeleteStateBlock(block), D3D_OK);
}

static void testTextures(IDirect3DDevice7* device)
{
    static constexpr struct
    {
        DDPIXELFORMAT format;
        WORD pixel;
        D3DCOLOR color;
    } FORMATS[] = {
        {createFormat(16, 0xf800, 0x07e0, 0x001f), 0xf81f, 0xffff00ff},
        {createFormat(16, 0x7c00, 0x03e0, 0x001f), 0x03e0, GREEN},
        {createFormat(16, 0x7c00, 0x03e0, 0x001f, 0x8000), 0x801f, BLUE},
        {createFormat(16, 0x0f00, 0x00f0, 0x000f, 0xf000), 0xf123, 0xff112233},
    };

    device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    for(const auto& [format, pixel, color] : FORMATS) {
        const auto texture = createSurface(1, 1, DDSCAPS_TEXTURE | DDSCAPS_VIDEOMEMORY, format);
        setPixels<WORD>(texture.Get(), 1, {pixel});
        check(device->SetTexture(0, texture.Get()), D3D_OK);
        drawRectangle(device, 0, 0, 4, 4, WHITE);
        checkPixel(1, 1, color);
    }

    // a texture is loaded with all of its levels, the filter between them has numbers of its own
    static constexpr D3DCOLOR COLORS[] = {RED, GREEN, BLUE, WHITE};
    const auto source = createSurface(8, 8, DDSCAPS_TEXTURE | DDSCAPS_MIPMAP | DDSCAPS_COMPLEX | DDSCAPS_SYSTEMMEMORY);
    const auto texture = createSurface(8, 8, DDSCAPS_TEXTURE | DDSCAPS_MIPMAP | DDSCAPS_COMPLEX, createFormat(32, 0xff0000, 0xff00, 0xff), DDSCAPS2_TEXTUREMANAGE);

    auto level = source;
    for(uint i = 0; i < 4; i++) {
        setPixels(level.Get(), 8 >> i, std::vector<D3DCOLOR>((8 >> i) * (8 >> i), COLORS[i]));
        ComPtr<IDirectDrawSurface7> next;
        DDSCAPS2 caps = {DDSCAPS_TEXTURE | DDSCAPS_MIPMAP};
        level->GetAttachedSurface(&caps, &next);
        level = next;
    }

    DDCOLORKEY key = {0x123456, 0x123456};
    check(source->SetColorKey(DDCKEY_SRCBLT, &key), DD_OK);
    check(device->Load(texture.Get(), nullptr, source.Get(), nullptr, 0), D3D_OK);
    key = {};
    check(texture->GetColorKey(DDCKEY_SRCBLT, &key), DD_OK);
    check(key.dwColorSpaceLowValue, 0x123456);

    check(device->SetTexture(0, texture.Get()), D3D_OK);
    device->SetTextureStageState(0, D3DTSS_MIPFILTER, D3DTFP_POINT);
    for(uint i = 0; i < 3 && !g_hasMorePixels; i++) {
        drawRectangle(device, 0, 0, static_cast<float>(8 >> i), static_cast<float>(8 >> i), WHITE);
        checkPixel(0, 0, COLORS[i]);
    }

    device->SetTextureStageState(0, D3DTSS_MIPFILTER, D3DTFP_NONE);
    ComPtr<IDirectDrawSurface7> bound;
    check(device->GetTexture(0, &bound), D3D_OK);
    check(bound == texture, true);

    // a part goes to the same place, a smaller texture leaves the larger levels out
    auto part = createSurface(4, 4, DDSCAPS_TEXTURE, createFormat(32, 0xff0000, 0xff00, 0xff), DDSCAPS2_TEXTUREMANAGE);
    RECT area = {4, 0, 8, 4};
    setPixels(part.Get(), 4, std::vector<D3DCOLOR>(16, BLACK));
    check(device->Load(part.Get(), nullptr, source.Get(), &area, 0), D3D_OK);
    check(device->SetTexture(0, part.Get()), D3D_OK);
    drawRectangle(device, 0, 0, 4, 4, WHITE);
    checkPixel(1, 1, BLACK);
    checkPixel(2, 1, GREEN);
    checkPixel(2, 2, BLACK);

    // the device keeps a texture alive which the game has released
    check(part.Reset(), 1);
    drawRectangle(device, 0, 0, 4, 4, WHITE);
    checkPixel(2, 1, GREEN);

    // a compressed image tells its whole size, a copy moves its blocks as they are
    static constexpr DDPIXELFORMAT COMPRESSED = {sizeof(COMPRESSED), DDPF_FOURCC, FOURCC_DXT1};
    const auto blocks = createSurface(8, 8, DDSCAPS_TEXTURE | DDSCAPS_SYSTEMMEMORY, COMPRESSED);
    const auto copy = createSurface(8, 8, DDSCAPS_TEXTURE | DDSCAPS_VIDEOMEMORY, COMPRESSED);
    DDSURFACEDESC2 desc = {sizeof(desc)};
    check(blocks->Lock(nullptr, &desc, DDLOCK_WAIT, nullptr), DD_OK);
    check((desc.dwFlags & (DDSD_LINEARSIZE | DDSD_PITCH)) == DDSD_LINEARSIZE, true);
    check(desc.dwLinearSize, 32);

    static constexpr DWORD FIRST_COLORS[] = {0xf800, 0x07e0, 0x001f, 0xffff};
    for(uint i = 0; i < 4; i++)
        static_cast<uint64*>(desc.lpSurface)[i] = FIRST_COLORS[i];

    check(blocks->Unlock(nullptr), DD_OK);
    check(copy->Blt(nullptr, blocks.Get(), nullptr, DDBLT_WAIT, nullptr), DD_OK);
    check(device->SetTexture(0, copy.Get()), D3D_OK);

    // a color key does not change it
    key = {0xf800, 0xf800};
    check(copy->SetColorKey(DDCKEY_SRCBLT, &key), DD_OK);
    device->SetRenderState(D3DRENDERSTATE_COLORKEYENABLE, TRUE);
    drawRectangle(device, 0, 0, 8, 8, WHITE);
    device->SetRenderState(D3DRENDERSTATE_COLORKEYENABLE, FALSE);

    for(uint i = 0; i < 4; i++)
        checkPixel(i % 2 * 4 + 1, i / 2 * 4 + 1, COLORS[i]);

    // a surface which has no blocks gets their colors
    const auto plain = createSurface(8, 8, DDSCAPS_OFFSCREENPLAIN | DDSCAPS_SYSTEMMEMORY);
    check(plain->Blt(nullptr, blocks.Get(), nullptr, DDBLT_WAIT, nullptr), DD_OK);
    fill(BLACK);
    area = {0, 0, 8, 8};
    check(s_target->Blt(&area, plain.Get(), nullptr, DDBLT_WAIT, nullptr), DD_OK);

    for(uint i = 0; i < 4; i++)
        checkPixel(i % 2 * 4 + 1, i / 2 * 4 + 1, COLORS[i]);

    // the second stage reads the first coordinates unless the game wants others
    DWORD index = 7;
    device->GetTextureStageState(1, D3DTSS_TEXCOORDINDEX, &index);
    check(index, 0);

    // every side of a cube is a surface which is attached to the first one
    const auto cube = createSurface(4, 4, DDSCAPS_TEXTURE | DDSCAPS_COMPLEX | DDSCAPS_VIDEOMEMORY, createFormat(32, 0xff0000, 0xff00, 0xff), DDSCAPS2_CUBEMAP | DDSCAPS2_CUBEMAP_ALLFACES);
    ComPtr<IDirectDrawSurface7> side;
    DDSCAPS2 caps = {DDSCAPS_TEXTURE, DDSCAPS2_CUBEMAP | DDSCAPS2_CUBEMAP_NEGATIVEY};
    check(cube->GetAttachedSurface(&caps, &side), DD_OK);
    setPixels(cube.Get(), 4, std::vector<D3DCOLOR>(16, RED));
    setPixels(side.Get(), 4, std::vector<D3DCOLOR>(16, GREEN));
    check(device->SetTexture(0, cube.Get()), D3D_OK);

    struct CubeVertex
    {
        float x, y, z, rhw;
        float u, v, w;
    };

    for(const auto& [direction, color] : {std::pair(createVector(1, 0, 0), RED), std::pair(createVector(0, -1, 0), GREEN)}) {
        const std::array<CubeVertex, 3> corners = {{
            {0, 0, 0, 1, direction.x, direction.y, direction.z},
            {8, 0, 0, 1, direction.x, direction.y, direction.z},
            {0, 8, 0, 1, direction.x, direction.y, direction.z},
        }};

        check(device->DrawPrimitive(D3DPT_TRIANGLELIST, D3DFVF_XYZRHW | D3DFVF_TEX1 | D3DFVF_TEXCOORDSIZE3(0), const_cast<CubeVertex*>(corners.data()), 3, 0), D3D_OK);
        checkPixel(1, 1, color);
    }

    check(device->SetTexture(0, nullptr), D3D_OK);
}

// the driver of today does not do this any more, so this part does not run with the library of Windows
static void testColorKeys(IDirect3DDevice7* device)
{
    DDPIXELFORMAT format = {sizeof(format), DDPF_RGB | DDPF_PALETTEINDEXED8, 0, {8}};
    std::array<PALETTEENTRY, 256> entries = {};
    entries[1] = {0xff, 0, 0};
    entries[2] = {0, 0xff, 0};
    ComPtr<IDirectDrawPalette> palette;
    check(s_directDraw->CreatePalette(DDPCAPS_8BIT | DDPCAPS_ALLOW256, entries.data(), &palette, nullptr), DD_OK);

    const auto indexed = createSurface(2, 1, DDSCAPS_TEXTURE | DDSCAPS_VIDEOMEMORY, format);
    const auto plain = createSurface(2, 1, DDSCAPS_TEXTURE | DDSCAPS_VIDEOMEMORY);
    check(indexed->SetPalette(palette.Get()), DD_OK);
    setPixels<uint8>(indexed.Get(), 2, {1, 2});
    setPixels<D3DCOLOR>(plain.Get(), 2, {RED, GREEN});

    DDCOLORKEY key = {1, 1};
    check(indexed->SetColorKey(DDCKEY_SRCBLT, &key), DD_OK);
    key = {0xff0000, 0xff0000};
    check(plain->SetColorKey(DDCKEY_SRCBLT, &key), DD_OK);

    for(IDirectDrawSurface7* texture : {indexed.Get(), plain.Get()}) {
        // the key only takes effect when the game wants it, a smooth edge does not contain its color
        fill(BLUE);
        check(device->SetTexture(0, texture), D3D_OK);
        device->SetTextureStageState(0, D3DTSS_ADDRESS, D3DTADDRESS_CLAMP);
        device->SetTextureStageState(0, D3DTSS_MAGFILTER, D3DTFG_LINEAR);
        drawRectangle(device, 0, 0, 16, 4, WHITE);
        checkPixel(1, 1, RED);
        fill(BLUE);
        device->SetRenderState(D3DRENDERSTATE_COLORKEYENABLE, TRUE);
        drawRectangle(device, 0, 0, 16, 4, WHITE);
        device->SetRenderState(D3DRENDERSTATE_COLORKEYENABLE, FALSE);
        device->SetTextureStageState(0, D3DTSS_MAGFILTER, D3DTFG_POINT);
        checkPixel(1, 1, BLUE);
        checkPixel(8, 1, GREEN);
        checkPixel(15, 1, GREEN);
    }

    // the key is also missing in pixels which the graphics card has drawn
    setPixels<D3DCOLOR>(plain.Get(), 2, {BLUE, BLUE});
    check(device->SetTexture(0, nullptr), D3D_OK);
    drawRectangle(device, 0, 0, 1, 1, RED);
    drawRectangle(device, 1, 0, 2, 1, GREEN);
    RECT area = {0, 0, 2, 1};
    check(plain->Blt(nullptr, s_target.Get(), &area, DDBLT_WAIT, nullptr), DD_OK);
    fill(WHITE);
    check(device->SetTexture(0, plain.Get()), D3D_OK);
    device->SetRenderState(D3DRENDERSTATE_COLORKEYENABLE, TRUE);
    drawRectangle(device, 0, 0, 16, 4, WHITE);
    device->SetRenderState(D3DRENDERSTATE_COLORKEYENABLE, FALSE);
    checkPixel(1, 1, WHITE);
    checkPixel(15, 1, GREEN);

    // a new color of the palette is visible at once
    entries[2] = {0xff, 0xff, 0xff};
    check(device->SetTexture(0, indexed.Get()), D3D_OK);
    check(palette->SetEntries(0, 2, 1, &entries[2]), DD_OK);
    drawRectangle(device, 0, 0, 16, 4, WHITE);
    checkPixel(15, 1, WHITE);
    check(device->SetTexture(0, nullptr), D3D_OK);
}

static void testCopies(IDirect3DDevice7* device)
{
    // the image of a target can be copied, also to another format and back
    fill(0);
    drawRectangle(device, 0, 0, 4, 4, RED);
    const auto other = createSurface(8, 8, DDSCAPS_OFFSCREENPLAIN | DDSCAPS_VIDEOMEMORY, createFormat(16, 0xf800, 0x07e0, 0x001f));
    RECT area = {0, 0, 8, 8};
    check(other->Blt(nullptr, s_target.Get(), &area, DDBLT_WAIT, nullptr), DD_OK);
    area = {16, 0, 24, 8};
    check(s_target->Blt(&area, other.Get(), nullptr, DDBLT_WAIT, nullptr), DD_OK);
    checkPixel(19, 3, RED);
    checkPixel(20, 3, BLACK);

    // a game which writes all pixels again gets them, also when it has read the same ones before
    checkPixel(1, 1, RED);
    drawRectangle(device, 0, 0, 4, 4, BLUE);

    DDSURFACEDESC2 desc = {sizeof(desc)};
    check(s_target->Lock(nullptr, &desc, DDLOCK_WAIT | DDLOCK_DISCARDCONTENTS, nullptr), DD_OK);
    for(uint y = 0; y < desc.dwHeight; y++)
        std::fill_n(reinterpret_cast<D3DCOLOR*>(static_cast<uint8*>(desc.lpSurface) + y * desc.lPitch), desc.dwWidth, RED);

    check(s_target->Unlock(nullptr), DD_OK);
    drawRectangle(device, 8, 0, 9, 1, GREEN);
    checkPixel(1, 1, RED);

    // a part which it writes again leaves the rest as the device has drawn it
    drawRectangle(device, 0, 0, 4, 4, BLUE);
    area = {0, 0, 2, 1};
    check(s_target->Lock(&area, &desc, DDLOCK_WAIT | DDLOCK_DISCARDCONTENTS, nullptr), DD_OK);
    std::fill_n(static_cast<D3DCOLOR*>(desc.lpSurface), 2, GREEN);
    check(s_target->Unlock(&area), DD_OK);
    checkPixel(1, 0, GREEN);
    checkPixel(3, 3, BLUE);
    fill(0);
    drawRectangle(device, 0, 0, 4, 4, RED);

    // a sprite with a color key goes over the image, what is drawn after it comes to the front,
    // the byte without a color can have any value
    const auto sprite = createSurface(2, 1, DDSCAPS_OFFSCREENPLAIN | DDSCAPS_VIDEOMEMORY);
    setPixels<D3DCOLOR>(sprite.Get(), 2, {0x12ff00ff, 0x00ff00});
    DDCOLORKEY key = {0xff00ff, 0xff00ff};
    check(sprite->SetColorKey(DDCKEY_SRCBLT, &key), DD_OK);
    check(s_target->BltFast(0, 0, sprite.Get(), nullptr, DDBLTFAST_SRCCOLORKEY | DDBLTFAST_WAIT), DD_OK);
    checkPixel(0, 0, RED);
    checkPixel(1, 0, GREEN);
    drawRectangle(device, 1, 0, 2, 1, BLUE);
    checkPixel(1, 0, BLUE);

    // the key of the target tells which of its pixels change
    key = {0x0000ff, 0x0000ff};
    area = {0, 0, 2, 1};
    check(s_target->SetColorKey(DDCKEY_DESTBLT, &key), DD_OK);
    check(s_target->Blt(&area, sprite.Get(), nullptr, DDBLT_KEYDEST | DDBLT_WAIT, nullptr), DD_OK);
    checkPixel(0, 0, RED);
    checkPixel(1, 0, GREEN);
}

static void testTransformation(IDirect3DDevice7* device, IDirect3DVertexBuffer7* source, IDirect3DVertexBuffer7* result)
{
    // a larger object has shorter normals, a light reaches less of it unless the device corrects them
    D3DMATRIX matrix = IDENTITY;
    matrix._11 = matrix._22 = matrix._33 = 2.0f;
    check(device->SetTransform(D3DTRANSFORMSTATE_WORLD, &matrix), D3D_OK);
    for(const auto& [corrects, flags, color, u] : {std::tuple(FALSE, 0, 0xff404020, 1.0f), std::tuple(TRUE, D3DPV_DONOTCOPYDATA, 0xff808040, 7.0f)}) {
        D3DTLVERTEX* vertices = nullptr;
        device->SetRenderState(D3DRENDERSTATE_NORMALIZENORMALS, corrects);
        check(result->Lock(DDLOCK_WAIT, reinterpret_cast<void**>(&vertices), nullptr), D3D_OK);
        vertices[0].tu = 7.0f;
        check(result->Unlock(), D3D_OK);
        check(result->ProcessVertices(D3DVOP_TRANSFORM | D3DVOP_LIGHT, 0, 1, source, 3, device, flags), D3D_OK);
        check(result->Lock(DDLOCK_WAIT | DDLOCK_READONLY, reinterpret_cast<void**>(&vertices), nullptr), D3D_OK);
        check(vertices[0].sx, 64.0f);
        check(vertices[0].color, color);
        check(vertices[0].tu, u);
        check(result->Unlock(), D3D_OK);
    }

    device->SetRenderState(D3DRENDERSTATE_NORMALIZENORMALS, FALSE);
    matrix = IDENTITY;
    check(device->SetTransform(D3DTRANSFORMSTATE_WORLD, &matrix), D3D_OK);
}

static void testVertices(IDirect3D7* direct3D, IDirect3DDevice7* device)
{
    fill(0);
    D3DLIGHT7 light = {};
    light.dltType = D3DLIGHT_DIRECTIONAL;
    light.dcvDiffuse = light.dcvSpecular = createColor(1.0f, 1.0f, 1.0f);
    light.dvDirection = createVector(0.0f, 0.0f, 1.0f);
    D3DMATERIAL7 material = {};
    material.diffuse = createColor(0.5f, 0.5f, 0.25f, 1.0f);
    material.specular = createColor(0.0f, 1.0f, 0.0f);
    material.power = 20.0f;
    device->SetLight(0, &light);
    device->LightEnable(0, TRUE);
    device->SetMaterial(&material);
    device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    check(device->DrawPrimitive(D3DPT_TRIANGLEFAN, D3DFVF_VERTEX, const_cast<D3DVERTEX*>(SQUARE), 4, 0), D3D_OK);
    checkPixel(32, 16, 0xff808040);
    checkPixel(16, 8, 0xff808040);
    checkPixel(15, 8, BLACK);
    checkPixel(48, 23, BLACK);

    // a buffer has two vertices before the square, the indices count from the first corner on
    std::array<WORD, 6> indices = {0, 1, 2, 0, 2, 3};
    D3DVERTEXBUFFERDESC desc = {sizeof(desc), 0, D3DFVF_VERTEX, 6};
    ComPtr<IDirect3DVertexBuffer7> buffer, processed;
    void* data = nullptr;
    check(direct3D->CreateVertexBuffer(&desc, &buffer, 0), D3D_OK);
    check(buffer->Lock(DDLOCK_WAIT, &data, nullptr), D3D_OK);
    std::memset(data, 0, 2 * sizeof(D3DVERTEX));
    std::memcpy(static_cast<D3DVERTEX*>(data) + 2, SQUARE, sizeof(SQUARE));
    check(buffer->Unlock(), D3D_OK);
    fill(0);
    check(device->DrawPrimitiveVB(D3DPT_TRIANGLEFAN, buffer.Get(), 2, 4, 0), D3D_OK);
    checkPixel(32, 16, 0xff808040);
    fill(0);
    check(device->DrawIndexedPrimitiveVB(D3DPT_TRIANGLELIST, buffer.Get(), 2, 4, indices.data(), 6, 0), D3D_OK);
    checkPixel(32, 16, 0xff808040);

    // the library transforms and lights vertices for a game which wants to have the result, the fog is the alpha of the highlight
    desc.dwFVF = D3DFVF_TLVERTEX;
    device->SetRenderState(D3DRENDERSTATE_SPECULARENABLE, TRUE);
    device->SetRenderState(D3DRENDERSTATE_FOGENABLE, TRUE);
    device->SetRenderState(D3DRENDERSTATE_FOGVERTEXMODE, D3DFOG_LINEAR);
    device->SetRenderState(D3DRENDERSTATE_FOGSTART, std::bit_cast<DWORD>(0.0f));
    device->SetRenderState(D3DRENDERSTATE_FOGEND, std::bit_cast<DWORD>(1.0f));
    check(direct3D->CreateVertexBuffer(&desc, &processed, 0), D3D_OK);
    check(processed->ProcessVertices(D3DVOP_TRANSFORM | D3DVOP_LIGHT, 1, 4, buffer.Get(), 2, device, 0), D3D_OK);
    device->SetRenderState(D3DRENDERSTATE_SPECULARENABLE, FALSE);
    device->SetRenderState(D3DRENDERSTATE_FOGENABLE, FALSE);
    check(processed->Lock(DDLOCK_WAIT | DDLOCK_READONLY, &data, nullptr), D3D_OK);
    const D3DTLVERTEX corner = static_cast<const D3DTLVERTEX*>(data)[2];
    check(processed->Unlock(), D3D_OK);
    check(corner.sx, 48.0f);
    check(corner.sy, 8.0f);
    check(corner.sz, 0.5f);
    check(corner.rhw, 1.0f);
    check(corner.color, 0xff808040);
    check(corner.specular, 0x80001800);
    check(corner.tu, 1.0f);
    testTransformation(device, buffer.Get(), processed.Get());

    // the values of a vertex can also come from different places
    std::array<D3DVECTOR, 4> positions;
    std::array<D3DCOLOR, 4> colors;
    for(uint i = 0; i < 4; i++) {
        positions[i] = createVector(SQUARE[i].x, SQUARE[i].y, SQUARE[i].z);
        colors[i] = 0xff112233;
    }

    D3DDRAWPRIMITIVESTRIDEDDATA strided = {};
    strided.position = {positions.data(), sizeof(D3DVECTOR)};
    strided.diffuse = {colors.data(), sizeof(D3DCOLOR)};
    device->SetRenderState(D3DRENDERSTATE_LIGHTING, FALSE);
    check(device->DrawPrimitiveStrided(D3DPT_TRIANGLEFAN, D3DFVF_XYZ | D3DFVF_DIFFUSE, &strided, 4, 0), D3D_OK);
    checkPixel(32, 16, 0xff112233);
}

// the versions before 7 have objects for the viewport, the lights and the material
static void testOldDevice(IDirect3D3* direct3D, HWND window)
{
    ComPtr<IDirectDrawSurface4> surface;
    ComPtr<IDirect3DDevice3> device;
    ComPtr<IDirect3DViewport3> viewport;
    check(s_target->QueryInterface(IID_IDirectDrawSurface4, &surface), S_OK);

    // the older versions leave the calculations of a game alone, only the library of today's Windows changes them after this flag
    checkPrecision(false, [&] { check(direct3D->CreateDevice(IID_IDirect3DHALDevice, surface.Get(), &device, nullptr), D3D_OK); });
    check(s_directDraw->SetCooperativeLevel(window, DDSCL_NORMAL | DDSCL_FPUSETUP), DD_OK);
    checkPrecision(g_usesSystemLibrary, [&] { check(direct3D->CreateDevice(IID_IDirect3DHALDevice, surface.Get(), device.ReleaseAndGetAddressOf(), nullptr), D3D_OK); });

    check(direct3D->CreateViewport(&viewport, nullptr), D3D_OK);
    check(device->AddViewport(viewport.Get()), D3D_OK);
    D3DVIEWPORT2 volume = {sizeof(volume), 0, 0, 64, 32, -2.0f, 2.0f, 4.0f, 4.0f, 0.0f, 1.0f};
    check(viewport->SetViewport2(&volume), D3D_OK);
    check(device->SetCurrentViewport(viewport.Get()), D3D_OK);

    device->SetRenderState(D3DRENDERSTATE_CULLMODE, D3DCULL_NONE);
    device->SetRenderState(D3DRENDERSTATE_ZENABLE, FALSE);
    D3DMATRIX matrix = IDENTITY;
    for(const D3DTRANSFORMSTATETYPE type : {D3DTRANSFORMSTATE_WORLD, D3DTRANSFORMSTATE_VIEW, D3DTRANSFORMSTATE_PROJECTION})
        device->SetTransform(type, &matrix);

    check(device->BeginScene(), D3D_OK);

    // without a material nothing is lit, the clip volume of the viewport is twice as large as the usual one
    const auto draw = [&](DWORD flags = 0) {
        fill(0);
        check(device->DrawPrimitive(D3DPT_TRIANGLEFAN, D3DFVF_VERTEX, const_cast<D3DVERTEX*>(SQUARE), 4, flags), D3D_OK);
    };

    draw();
    checkPixel(32, 16, WHITE);
    checkPixel(24, 12, WHITE);
    checkPixel(23, 12, BLACK);
    checkPixel(24, 20, BLACK);

    ComPtr<IDirect3DMaterial3> material;
    ComPtr<IDirect3DLight> light;
    D3DMATERIAL desc = {sizeof(desc)};
    desc.diffuse = createColor(1.0f, 0.5f, 0.25f, 1.0f);
    desc.specular = createColor(0.0f, 0.0f, 1.0f);
    desc.emissive = createColor(0.0f, 0.0f, 0.125f);
    desc.dwRampSize = 1;
    D3DMATERIALHANDLE handle = 0;
    check(direct3D->CreateMaterial(&material, nullptr), D3D_OK);
    check(material->SetMaterial(&desc), D3D_OK);
    check(material->GetHandle(device.Get(), &handle), D3D_OK);
    check(device->SetLightState(D3DLIGHTSTATE_MATERIAL, handle), D3D_OK);
    draw();
    checkPixel(32, 16, 0xff000020);
    draw(D3DDP_DONOTLIGHT);
    checkPixel(32, 16, WHITE);

    // the strength of a light depends on what is left of its range, a material without a power has no highlights
    D3DLIGHT2 lamp = {sizeof(lamp)};
    lamp.dltType = D3DLIGHT_POINT;
    lamp.dcvColor = createColor(1.0f, 1.0f, 1.0f);
    lamp.dvPosition = createVector(0.0f, 0.0f, -0.5f);
    lamp.dvRange = 4.0f;
    lamp.dvAttenuation1 = 1.0f;
    lamp.dwFlags = D3DLIGHT_ACTIVE;
    device->SetRenderState(D3DRENDERSTATE_SPECULARENABLE, TRUE);
    check(direct3D->CreateLight(&light, nullptr), D3D_OK);
    check(light->SetLight(reinterpret_cast<D3DLIGHT*>(&lamp)), D3D_OK);
    check(viewport->AddLight(light.Get()), D3D_OK);
    draw();
    checkPixel(32, 16, 0xff904844);
    lamp.dwFlags = 0;
    check(light->SetLight(reinterpret_cast<D3DLIGHT*>(&lamp)), D3D_OK);
    draw();
    checkPixel(32, 16, 0xff000020);

    // the material of the background gives the viewport its color
    D3DRECT area = {{0}, {0}, {64}, {32}};
    check(viewport->SetBackground(handle), D3D_OK);
    check(viewport->Clear(1, &area, D3DCLEAR_TARGET), D3D_OK);
    checkPixel(1, 1, 0xffff7f3f);

    // this clear still fills the target when the depth buffer which it shall clear as well is missing
    ComPtr<IDirectDrawSurface7> depth;
    DDSCAPS2 caps = {DDSCAPS_ZBUFFER};
    check(s_target->GetAttachedSurface(&caps, &depth), DD_OK);
    check(s_target->DeleteAttachedSurface(0, depth.Get()), DD_OK);
    fill(0);
    check(viewport->Clear(1, &area, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER), D3D_OK);
    checkPixel(1, 1, 0xffff7f3f);
    check(s_target->AddAttachedSurface(depth.Get()), DD_OK);

    // unlike a device, a viewport clears nothing when it gets no areas
    fill(0);
    check(viewport->Clear(0, nullptr, D3DCLEAR_TARGET), D3D_OK);
    check(viewport->Clear2(0, nullptr, D3DCLEAR_TARGET, RED, 1.0f, 0), D3D_OK);
    checkPixel(1, 1, BLACK);

    // a game of these versions can tell that it has clipped its vertices itself, the depth range cuts nothing off then
    device->SetRenderState(D3DRENDERSTATE_ZENABLE, TRUE);
    check(viewport->Clear2(1, &area, D3DCLEAR_ZBUFFER, 0, 1.0f, 0), D3D_OK);
    drawRectangle(device.Get(), 0, 0, 4, 4, RED, 1.5f);
    checkPixel(1, 1, BLACK);
    drawRectangle(device.Get(), 0, 0, 4, 4, RED, 1.5f, D3DDP_DONOTCLIP);
    checkPixel(1, 1, RED);
    device->SetRenderState(D3DRENDERSTATE_ZENABLE, FALSE);

    // the blend mode belongs to the first stage, a texture with an alpha channel replaces the one of the vertices
    const D3DCOLOR texel = 0x80804020;
    const auto texture = createSurface(1, 1, DDSCAPS_TEXTURE | DDSCAPS_VIDEOMEMORY, createFormat(32, 0xff0000, 0xff00, 0xff, 0xff000000));
    setPixels<D3DCOLOR>(texture.Get(), 1, {texel});

    ComPtr<IDirect3DTexture2> old;
    ComPtr<IDirect3DDevice2> older;
    check(texture->QueryInterface(IID_IDirect3DTexture2, &old), S_OK);
    check(device->QueryInterface(IID_IDirect3DDevice2, &older), S_OK);
    check(old->GetHandle(older.Get(), &handle), D3D_OK);

    device->SetRenderState(D3DRENDERSTATE_TEXTUREHANDLE, handle);
    device->SetRenderState(D3DRENDERSTATE_SPECULARENABLE, FALSE);
    device->SetRenderState(D3DRENDERSTATE_SRCBLEND, D3DBLEND_SRCALPHA);
    device->SetRenderState(D3DRENDERSTATE_DESTBLEND, D3DBLEND_ZERO);
    device->SetRenderState(D3DRENDERSTATE_ALPHABLENDENABLE, TRUE);

    for(const auto& [mode, color] : {std::pair(D3DTBLEND_DECAL, 0xff402010), std::pair(D3DTBLEND_MODULATE, 0xff401004), std::pair(D3DTBLEND_DECALALPHA, 0xff30180c), std::pair(D3DTBLEND_MODULATEALPHA, 0xff100401), std::pair(D3DTBLEND_ADD, 0xff403018)}) {
        device->SetRenderState(D3DRENDERSTATE_TEXTUREMAPBLEND, mode);
        drawRectangle(device.Get(), 0, 0, 4, 4, 0x40ff8040);
        checkPixel(1, 1, color);
    }

    device->SetRenderState(D3DRENDERSTATE_TEXTUREHANDLE, 0);
    device->SetRenderState(D3DRENDERSTATE_ALPHABLENDENABLE, FALSE);

    // another viewport calculates positions without taking the place of the current one
    ComPtr<IDirect3DViewport3> second, current;
    check(direct3D->CreateViewport(&second, nullptr), D3D_OK);
    check(device->AddViewport(second.Get()), D3D_OK);
    volume.dwWidth = 32;
    check(second->SetViewport2(&volume), D3D_OK);
    D3DLVERTEX point = {};
    point.x = 3.0f;
    D3DTLVERTEX position = {};
    D3DTRANSFORMDATA transform = {sizeof(transform), &point, sizeof(point), &position, sizeof(position)};
    DWORD offscreen = 1;
    check(second->TransformVertices(1, &transform, D3DTRANSFORM_UNCLIPPED, &offscreen), D3D_OK);
    check(position.sx, 40.0f);
    check(offscreen, 0);
    check(device->GetCurrentViewport(&current), D3D_OK);
    check(current == viewport, true);

    // an image with other proportions fills the whole texture
    const auto wide = createSurface(8, 4, DDSCAPS_TEXTURE | DDSCAPS_SYSTEMMEMORY);
    const auto tall = createSurface(4, 8, DDSCAPS_TEXTURE | DDSCAPS_VIDEOMEMORY);
    setPixels(wide.Get(), 8, std::vector<D3DCOLOR>(32, GREEN));
    ComPtr<IDirect3DTexture2> source;
    check(wide->QueryInterface(IID_IDirect3DTexture2, &source), S_OK);
    check(tall->QueryInterface(IID_IDirect3DTexture2, &old), S_OK);
    check(old->Load(source.Get()), D3D_OK);
    check(s_target->BltFast(0, 0, tall.Get(), nullptr, DDBLTFAST_WAIT), DD_OK);
    checkPixel(3, 7, GREEN);

    // the operations of the stages take the place of the blend mode when the game changes them
    const auto opaque = createSurface(1, 1, DDSCAPS_TEXTURE | DDSCAPS_VIDEOMEMORY);
    setPixels<D3DCOLOR>(opaque.Get(), 1, {texel});
    check(opaque->QueryInterface(IID_IDirect3DTexture2, &old), S_OK);

    device->SetRenderState(D3DRENDERSTATE_TEXTUREMAPBLEND, D3DTBLEND_MODULATE);
    check(device->SetTexture(0, old.Get()), D3D_OK);
    for(const auto& [colorOperation, alphaOperation, color] : {std::tuple(D3DTOP_MODULATE, D3DTOP_SELECTARG1, 0xff200802), std::tuple(D3DTOP_ADD, D3DTOP_MODULATE, 0xff403018)}) {
        device->SetTextureStageState(0, D3DTSS_COLOROP, colorOperation);
        device->SetTextureStageState(0, D3DTSS_ALPHAOP, alphaOperation);
        device->SetRenderState(D3DRENDERSTATE_ALPHABLENDENABLE, TRUE);
        drawRectangle(device.Get(), 0, 0, 4, 4, 0x40ff8040);
        checkPixel(1, 1, color);
    }

    device->SetRenderState(D3DRENDERSTATE_ALPHABLENDENABLE, FALSE);
    check(device->SetTexture(0, nullptr), D3D_OK);
    device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);

    // the vertices can also come one after another
    check(device->Begin(D3DPT_TRIANGLELIST, D3DFVF_XYZ, 0), D3D_OK);
    for(uint i = 0; i < 3; i++)
        check(device->Vertex(const_cast<D3DVERTEX*>(&SQUARE[i])), D3D_OK);

    fill(0);
    check(device->End(0), D3D_OK);
    checkPixel(36, 14, WHITE);
    check(device->EndScene(), D3D_OK);

    // a viewport can live longer than the device
    device.Reset();
    older.Reset();
    viewport->SetViewport2(&volume);
}

// the first version draws with instructions, which are in the same memory as the vertices
static void testExecuteBuffer(IDirect3D* direct3D)
{
    // it knows 172 bytes of each description, the memory behind the result belongs to the game
    static constexpr DWORD DESC_SIZE = 172;
    std::array<DWORD, sizeof(D3DFINDDEVICERESULT) / sizeof(DWORD)> memory;
    memory.fill(7);
    auto* const result = reinterpret_cast<D3DFINDDEVICERESULT*>(memory.data());
    result->dwSize = offsetof(D3DFINDDEVICERESULT, ddHwDesc) + 2 * DESC_SIZE;
    D3DFINDDEVICESEARCH search = {sizeof(search), D3DFDS_GUID, FALSE, 0, IID_IDirect3DHALDevice};
    check(direct3D->FindDevice(&search, result), D3D_OK);
    check(memory[(result->dwSize - DESC_SIZE) / sizeof(DWORD)], DESC_SIZE);
    check(memory[result->dwSize / sizeof(DWORD)], 7);

    ComPtr<IDirectDrawSurface> surface;
    ComPtr<IDirect3DDevice> device;
    ComPtr<IDirect3DViewport> viewport;
    ComPtr<IDirect3DExecuteBuffer> buffer;
    check(s_target->QueryInterface(IID_IDirectDrawSurface, &surface), S_OK);
    check(surface->QueryInterface(IID_IDirect3DHALDevice, &device), S_OK);
    check(direct3D->CreateViewport(&viewport, nullptr), D3D_OK);
    check(device->AddViewport(viewport.Get()), D3D_OK);
    D3DVIEWPORT area = {sizeof(area), 0, 0, 64, 32, 32.0f, 16.0f, 1.0f, 1.0f, 0.0f, 1.0f};
    check(viewport->SetViewport(&area), D3D_OK);

    D3DMATRIX matrix = IDENTITY;
    D3DMATRIXHANDLE identity = 0, half = 0;
    check(device->CreateMatrix(&identity), D3D_OK);
    check(device->CreateMatrix(&half), D3D_OK);
    check(device->SetMatrix(identity, &matrix), D3D_OK);
    matrix._11 = 0.5f;
    check(device->SetMatrix(half, &matrix), D3D_OK);

    D3DEXECUTEBUFFERDESC desc = {sizeof(desc), D3DDEB_BUFSIZE, 0, 1024};
    check(device->CreateExecuteBuffer(&desc, &buffer, nullptr), D3D_OK);
    check(buffer->Lock(&desc), D3D_OK);

    auto* const vertices = static_cast<D3DLVERTEX*>(desc.lpData);
    for(uint i = 0; i < 4; i++)
        vertices[i] = {{SQUARE[i].x}, {SQUARE[i].y}, {SQUARE[i].z}, 0, {0xff00ffff}, {0}, {0.0f}, {0.0f}};

    const DWORD instructions = 4 * sizeof(D3DLVERTEX);
    uint8* position = static_cast<uint8*>(desc.lpData) + instructions;

    const auto add = [&]<typename T>(BYTE opcode, const std::vector<T>& units) {
        *reinterpret_cast<D3DINSTRUCTION*>(position) = {opcode, sizeof(T), static_cast<WORD>(units.size())};
        std::memcpy(position + sizeof(D3DINSTRUCTION), units.data(), units.size() * sizeof(T));
        position += sizeof(D3DINSTRUCTION) + units.size() * sizeof(T);
    };

    typedef std::pair<DWORD, DWORD> StatePair;

    add(D3DOP_STATETRANSFORM, std::vector<StatePair>{
        {D3DTRANSFORMSTATE_WORLD, half},
        {D3DTRANSFORMSTATE_VIEW, identity},
        {D3DTRANSFORMSTATE_PROJECTION, identity},
    });

    add(D3DOP_STATERENDER, std::vector<StatePair>{{D3DRENDERSTATE_CULLMODE, D3DCULL_NONE}, {D3DRENDERSTATE_ZENABLE, FALSE}});

    // the first branch leaves out the larger world, the second one everything that follows
    const std::vector<StatePair> larger = {{D3DTRANSFORMSTATE_WORLD, identity}};
    const std::vector<D3DPROCESSVERTICES> processing = {{D3DPROCESSVERTICES_TRANSFORM, 0, 0, 4, 0}};
    const std::vector<std::array<WORD, 4>> triangles = {{0, 1, 2, 0}, {0, 2, 3, 0}};
    add(D3DOP_BRANCHFORWARD, std::vector<D3DBRANCH>{{0, 0, FALSE, 2 * sizeof(D3DINSTRUCTION) + sizeof(D3DBRANCH) + sizeof(StatePair)}});
    add(D3DOP_STATETRANSFORM, larger);
    const auto drawing = static_cast<DWORD>(position - static_cast<uint8*>(desc.lpData));
    add(D3DOP_SETSTATUS, std::vector<D3DSTATUS>{{D3DSETSTATUS_ALL, D3DSTATUS_DEFAULT, {{2048}, {2048}, {0}, {0}}}});
    add(D3DOP_PROCESSVERTICES, processing);
    add(D3DOP_TRIANGLE, triangles);
    add(D3DOP_BRANCHFORWARD, std::vector<D3DBRANCH>{{0, 0, FALSE, 0}});
    add(D3DOP_STATETRANSFORM, larger);
    add(D3DOP_PROCESSVERTICES, processing);
    add(D3DOP_TRIANGLE, triangles);
    add(D3DOP_EXIT, std::vector<DWORD>());
    const auto length = static_cast<DWORD>(position - static_cast<uint8*>(desc.lpData));
    check(buffer->Unlock(), D3D_OK);

    // the second time a part of the buffer draws, the matrix of the world has changed in the meantime
    for(const auto& [start, left] : {std::pair(instructions, 24), std::pair(drawing, 16)}) {
        D3DEXECUTEDATA data = {sizeof(data), 0, 4, start, length - start};
        check(buffer->SetExecuteData(&data), D3D_OK);
        fill(0);
        check(device->BeginScene(), D3D_OK);
        check(device->Execute(buffer.Get(), viewport.Get(), D3DEXECUTE_CLIPPED), D3D_OK);
        check(device->EndScene(), D3D_OK);
        checkPixel(left, 8, 0xff00ffff);
        checkPixel(63 - left, 23, 0xff00ffff);
        checkPixel(left - 1, 8, BLACK);
        checkPixel(64 - left, 23, BLACK);

        // no vertex is behind a border of the clip volume
        check(buffer->GetExecuteData(&data), D3D_OK);
        check(data.dsStatus.dwStatus & (D3DSTATUS_CLIPUNIONALL | D3DSTATUS_CLIPINTERSECTIONALL), 0);
        matrix = IDENTITY;
        check(device->SetMatrix(half, &matrix), D3D_OK);
    }

    // vertices without a color are white as long as there is no material
    check(buffer->Lock(&desc), D3D_OK);
    auto& operation = *reinterpret_cast<D3DPROCESSVERTICES*>(static_cast<uint8*>(desc.lpData) + drawing + 2 * sizeof(D3DINSTRUCTION) + sizeof(D3DSTATUS));
    check(operation.dwCount, 4);
    operation.dwFlags = D3DPROCESSVERTICES_TRANSFORMLIGHT;
    check(buffer->Unlock(), D3D_OK);
    check(device->BeginScene(), D3D_OK);
    check(device->Execute(buffer.Get(), viewport.Get(), D3DEXECUTE_CLIPPED), D3D_OK);
    check(device->EndScene(), D3D_OK);
    checkPixel(32, 16, WHITE);
}

// this part changes the display mode, so it does not run with the library of Windows
static void testFullscreen(IDirect3D7* direct3D, HWND window)
{
    check(s_directDraw->SetCooperativeLevel(window, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN), DD_OK);
    check(s_directDraw->SetDisplayMode(640, 480, 16, 0, 0), DD_OK);
    DDSURFACEDESC2 desc = {sizeof(desc)};
    desc.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT;
    desc.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX | DDSCAPS_3DDEVICE;
    desc.dwBackBufferCount = 1;
    ComPtr<IDirectDrawSurface7> front, back;
    ComPtr<IDirect3DDevice7> device;
    check(s_directDraw->CreateSurface(&desc, &front, nullptr), DD_OK);
    DDSCAPS2 caps = {DDSCAPS_BACKBUFFER};
    check(front->GetAttachedSurface(&caps, &back), DD_OK);
    check(direct3D->CreateDevice(IID_IDirect3DTnLHalDevice, back.Get(), &device), D3D_OK);

    // the device draws to the back buffer, whatever image that has after a flip
    checkWindowPixel(window, 320, 240, GREEN, [&] {
        for(const D3DCOLOR color : {RED, GREEN}) {
            check(device->Clear(0, nullptr, D3DCLEAR_TARGET, BLUE, 1.0f, 0), D3D_OK);
            drawRectangle(device.Get(), 0, 0, 640, 480, color);
            check(front->Flip(nullptr, DDFLIP_WAIT), DD_OK);
        }
    });

    // the brightness of the monitor starts neutral, a game can take it away
    ComPtr<IDirectDrawGammaControl> gamma;
    DDGAMMARAMP ramp;
    check(front->QueryInterface(IID_IDirectDrawGammaControl, &gamma), S_OK);
    check(gamma->GetGammaRamp(0, &ramp), DD_OK);
    check(ramp.green[255], 0xffff);
    ramp = {};
    checkWindowPixel(window, 320, 240, BLACK, [&] { check(gamma->SetGammaRamp(0, &ramp), DD_OK); });
    check(s_directDraw->RestoreDisplayMode(), DD_OK);
}

int main(int argc, char** argv)
{
    const HWND window = setUp(argc, argv);
    check(DirectDrawCreateEx(nullptr, &s_directDraw, IID_IDirectDraw7, nullptr), DD_OK);
    check(s_directDraw->SetCooperativeLevel(window, DDSCL_NORMAL), DD_OK);
    ComPtr<IDirect3D7> direct3D;
    ComPtr<IDirect3DDevice7> device;
    check(s_directDraw->QueryInterface(IID_IDirect3D7, &direct3D), S_OK);

    // a game cannot ask for both ways at once, such a call counts for nothing
    check(s_directDraw->SetCooperativeLevel(window, DDSCL_NORMAL | DDSCL_FPUSETUP | DDSCL_FPUPRESERVE), DDERR_INVALIDPARAMS);

    // a device changes the calculations of the game unless that forbids it
    s_target = createTarget();
    checkPrecision(true, [&] { check(direct3D->CreateDevice(IID_IDirect3DHALDevice, s_target.Get(), &device), D3D_OK); });
    check(s_directDraw->SetCooperativeLevel(window, DDSCL_NORMAL | DDSCL_FPUPRESERVE), DD_OK);
    check(s_directDraw->SetCooperativeLevel(window, DDSCL_NORMAL), DD_OK);
    checkPrecision(false, [&] { check(direct3D->CreateDevice(IID_IDirect3DHALDevice, s_target.Get(), device.ReleaseAndGetAddressOf()), D3D_OK); });

    // the targets only have more pixels than the game knows in full screen
    if(g_hasMorePixels) {
        check(s_directDraw->SetCooperativeLevel(window, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN), DD_OK);
        check(s_directDraw->SetDisplayMode(64, 32, 32, 0, 0), DD_OK);
    }

    // a target can be filled before there is a device
    s_target = createTarget();
    fill(RED);
    checkPixel(1, 1, RED);

    check(direct3D->CreateDevice(IID_IDirect3DHALDevice, s_target.Get(), &device), D3D_OK);
    device->SetRenderState(D3DRENDERSTATE_CULLMODE, D3DCULL_NONE);
    check(device->BeginScene(), D3D_OK);

    testDevice(device.Get());
    testTextures(device.Get());
    testCopies(device.Get());
    testVertices(direct3D.Get(), device.Get());

    if(!g_usesSystemLibrary)
        testColorKeys(device.Get());

    check(device->EndScene(), D3D_OK);
    check(device.Reset(), 0);
    if(!g_usesSystemLibrary)
        testFullscreen(direct3D.Get(), window);

    // the object for the old versions is another one
    ComPtr<IDirectDraw> old;
    ComPtr<IDirect3D3> third;
    ComPtr<IDirect3D> first;
    s_target.Reset();
    check(DirectDrawCreate(nullptr, &old, nullptr), DD_OK);
    check(old->SetCooperativeLevel(window, DDSCL_NORMAL), DD_OK);
    check(old->QueryInterface(IID_IDirectDraw7, &s_directDraw), S_OK);
    check(old->QueryInterface(IID_IDirect3D3, &third), S_OK);
    check(old->QueryInterface(IID_IDirect3D, &first), S_OK);
    s_target = createTarget();
    testOldDevice(third.Get(), window);
    testExecuteBuffer(first.Get());
    s_target.Reset();
    s_directDraw.Reset();
    return g_failures;
}
