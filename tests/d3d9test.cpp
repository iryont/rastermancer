/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "shadertest.h"

#include <array>
#include <bit>
#include <d3d9.h>
#include <thread>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

// pretransformed vertex
struct Vertex
{
    static constexpr DWORD FVF = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_SPECULAR | D3DFVF_TEX1;

    float x, y, z, rhw;
    D3DCOLOR diffuse, specular;
    float u, v;
};

constexpr D3DCOLOR RED = 0xffff0000, GREEN = 0xff00ff00, BLUE = 0xff0000ff, WHITE = 0xffffffff, BLACK = 0xff000000;

static ComPtr<IDirect3DDevice9> s_device;
static ComPtr<IDirect3DSurface9> s_copy;

static D3DCOLOR getPixel(uint x, uint y)
{
    ComPtr<IDirect3DSurface9> target;
    check(s_device->GetRenderTarget(0, &target), D3D_OK);
    check(s_device->GetRenderTargetData(target.Get(), s_copy.Get()), D3D_OK);
    D3DLOCKED_RECT locked;
    check(s_copy->LockRect(&locked, nullptr, D3DLOCK_READONLY), D3D_OK);
    const D3DCOLOR color = *reinterpret_cast<const D3DCOLOR*>(static_cast<const uint8*>(locked.pBits) + y * locked.Pitch + x * 4);
    check(s_copy->UnlockRect(), D3D_OK);
    return color | 0xff000000;
}

// compares a pixel, every channel may be off by one
static void checkPixel(uint x, uint y, D3DCOLOR expected, const std::source_location& location = std::source_location::current())
{
    const D3DCOLOR color = getPixel(x, y);
    bool close = true;
    for(const uint shift : {0, 8, 16})
        close &= std::abs(static_cast<int>(color >> shift & 0xff) - static_cast<int>(expected >> shift & 0xff)) <= 1;

    if(!close)
        check(color, expected, location);
}

static void clear(D3DCOLOR color = BLACK)
{
    check(s_device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, color, 1.0f, 0), D3D_OK);
}

// draws a rectangle which a texture spans once, its corners are moved to the edges of the pixels
static void drawRectangle(float left, float top, float right, float bottom, D3DCOLOR diffuse, D3DCOLOR specular = 0, float z = 0.0f)
{
    const std::array<Vertex, 4> corners = {{
        {left - 0.5f, top - 0.5f, z, 1.0f, diffuse, specular, 0.0f, 0.0f},
        {right - 0.5f, top - 0.5f, z, 1.0f, diffuse, specular, 1.0f, 0.0f},
        {right - 0.5f, bottom - 0.5f, z, 1.0f, diffuse, specular, 1.0f, 1.0f},
        {left - 0.5f, bottom - 0.5f, z, 1.0f, diffuse, specular, 0.0f, 1.0f},
    }};

    check(s_device->SetFVF(Vertex::FVF), D3D_OK);
    check(s_device->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, 2, corners.data(), sizeof(Vertex)), D3D_OK);
}

static ComPtr<IDirect3DTexture9> createTexture(D3DFORMAT format, uint size, const void* pixels, uint pixelSize)
{
    ComPtr<IDirect3DTexture9> texture;
    check(s_device->CreateTexture(size, size, 1, 0, format, D3DPOOL_MANAGED, &texture, nullptr), D3D_OK);

    D3DLOCKED_RECT locked;
    check(texture->LockRect(0, &locked, nullptr, 0), D3D_OK);
    for(uint y = 0; y < size; y++)
        std::memcpy(static_cast<uint8*>(locked.pBits) + y * locked.Pitch, static_cast<const uint8*>(pixels) + y * size * pixelSize, size * pixelSize);

    check(texture->UnlockRect(0), D3D_OK);
    return texture;
}

static void testRasterization()
{
    clear(BLUE);
    drawRectangle(10, 10, 20, 20, RED);
    checkPixel(10, 10, RED);
    checkPixel(19, 19, RED);
    checkPixel(9, 10, BLUE);
    checkPixel(20, 19, BLUE);

    // a game can save and restore the vertex format through its declaration
    ComPtr<IDirect3DVertexDeclaration9> declaration;
    check(s_device->GetVertexDeclaration(&declaration), D3D_OK);
    s_device->SetFVF(D3DFVF_XYZ);
    check(s_device->SetVertexDeclaration(declaration.Get()), D3D_OK);
    DWORD fvf = 0;
    check(s_device->GetFVF(&fvf), D3D_OK);
    check(fvf, Vertex::FVF);

    // without the move by half a pixel the same pixels are covered, because their centers are at whole numbers,
    // a draw with indices never reads the vertices before the lowest one
    const std::array<Vertex, 5> triangle = {{{}, {}, {30, 30, 0, 1, GREEN}, {40, 30, 0, 1, GREEN}, {30, 40, 0, 1, GREEN}}};
    const std::array<uint16, 3> indices = {2, 3, 4};
    check(s_device->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 2, 3, 1, indices.data(), D3DFMT_INDEX16, triangle.data(), sizeof(Vertex)), D3D_OK);
    checkPixel(33, 33, GREEN);

    if(!g_hasMorePixels) {
        checkPixel(30, 30, GREEN);
        checkPixel(29, 30, BLUE);
        checkPixel(39, 30, GREEN);
        checkPixel(40, 30, BLUE);
    }

    // the viewport limits these vertices too, a clear also stays within it
    const D3DVIEWPORT9 part = {50, 50, 4, 4, 0.0f, 1.0f};
    check(s_device->SetViewport(&part), D3D_OK);
    clear(GREEN);
    drawRectangle(40, 40, 52, 52, RED);
    const D3DVIEWPORT9 whole = {0, 0, 64, 64, 0.0f, 1.0f};
    check(s_device->SetViewport(&whole), D3D_OK);
    checkPixel(49, 49, BLUE);
    checkPixel(51, 51, RED);
    checkPixel(53, 53, GREEN);
    checkPixel(54, 54, BLUE);

    // without a depth buffer a clear of the depth fails and leaves the target as it is
    ComPtr<IDirect3DSurface9> depth;
    check(s_device->GetDepthStencilSurface(&depth), D3D_OK);
    check(s_device->SetDepthStencilSurface(nullptr), D3D_OK);
    check(s_device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, RED, 1.0f, 0), D3DERR_INVALIDCALL);
    check(s_device->SetDepthStencilSurface(depth.Get()), D3D_OK);
    checkPixel(54, 54, BLUE);

    // culling looks at the direction on the screen
    s_device->SetRenderState(D3DRS_CULLMODE, D3DCULL_CW);
    drawRectangle(0, 0, 5, 5, WHITE);
    checkPixel(2, 2, BLUE);
    s_device->SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
    drawRectangle(0, 0, 5, 5, WHITE);
    checkPixel(2, 2, WHITE);

    // a point has no back, whatever the direction of the triangles is
    const Vertex point = {60, 5, 0, 1, RED};
    s_device->SetRenderState(D3DRS_CULLMODE, D3DCULL_CW);
    s_device->SetRenderState(D3DRS_POINTSIZE, std::bit_cast<DWORD>(4.0f));
    check(s_device->DrawPrimitiveUP(D3DPT_POINTLIST, 1, &point, sizeof(Vertex)), D3D_OK);
    s_device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    checkPixel(60, 5, RED);
    checkPixel(59, 4, RED);
    checkPixel(56, 5, BLUE);
    s_device->SetRenderState(D3DRS_POINTSIZE, std::bit_cast<DWORD>(1.0f));

    // a line is as wide as a pixel
    const std::array<Vertex, 2> line = {{{40, 40, 0, 1, RED}, {48, 40, 0, 1, RED}}};
    check(s_device->DrawPrimitiveUP(D3DPT_LINELIST, 1, line.data(), sizeof(Vertex)), D3D_OK);
    checkPixel(43, 40, RED);
    checkPixel(43, 39, BLUE);
    checkPixel(43, 41, BLUE);
}

static void testFormats()
{
    // a format, a pixel in it and the color which it has
    static constexpr struct
    {
        D3DFORMAT format;
        uint size;
        uint32 pixel;
        D3DCOLOR color;
    } FORMATS[] = {
        {D3DFMT_A8R8G8B8, 4, 0xff102030, 0xff102030},
        {D3DFMT_X8R8G8B8, 4, 0x00102030, 0xff102030},
        {D3DFMT_R5G6B5, 2, 0xf81f, 0xffff00ff},
        {D3DFMT_X1R5G5B5, 2, 0x03e0, 0xff00ff00},
        {D3DFMT_A1R5G5B5, 2, 0x801f, 0xff0000ff},
        {D3DFMT_A4R4G4B4, 2, 0xf123, 0xff112233},
        {D3DFMT_L8, 1, 0x40, 0xff404040},
        {D3DFMT_A8L8, 2, 0xff40, 0xff404040},
    };

    s_device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    for(const auto& [format, size, pixel, color] : FORMATS) {
        std::array<uint8, 16 * 4> pixels;
        for(uint i = 0; i < 16; i++)
            std::memcpy(&pixels[i * size], &pixel, size);

        clear();
        s_device->SetTexture(0, createTexture(format, 4, pixels.data(), size).Get());
        drawRectangle(0, 0, 4, 4, WHITE);
        checkPixel(1, 1, color);
    }

    // a compressed block with two colors and an index for every pixel
    const std::array<uint16, 4> block = {0xf800, 0x001f, 0x4444, 0x4444};
    ComPtr<IDirect3DTexture9> texture;
    check(s_device->CreateTexture(4, 4, 1, 0, D3DFMT_DXT1, D3DPOOL_MANAGED, &texture, nullptr), D3D_OK);
    D3DLOCKED_RECT locked;
    check(texture->LockRect(0, &locked, nullptr, 0), D3D_OK);
    std::memcpy(locked.pBits, block.data(), sizeof(block));
    check(texture->UnlockRect(0), D3D_OK);
    s_device->SetTexture(0, texture.Get());
    drawRectangle(0, 0, 4, 4, WHITE);
    checkPixel(0, 0, RED);
    checkPixel(1, 0, BLUE);

    // the game changes a part of a texture which was drawn already
    const std::array<D3DCOLOR, 4> colors = {RED, GREEN, BLUE, WHITE};
    texture = createTexture(D3DFMT_A8R8G8B8, 2, colors.data(), 4);
    s_device->SetTexture(0, texture.Get());
    drawRectangle(0, 0, 2, 2, WHITE);
    checkPixel(1, 0, GREEN);
    const RECT part = {1, 0, 2, 1};
    check(texture->LockRect(0, &locked, &part, 0), D3D_OK);
    *static_cast<D3DCOLOR*>(locked.pBits) = BLACK;
    check(texture->UnlockRect(0), D3D_OK);
    drawRectangle(0, 0, 2, 2, WHITE);
    checkPixel(0, 0, RED);
    checkPixel(1, 0, BLACK);
    checkPixel(1, 1, WHITE);

    // a row ends at a multiple of 4 bytes
    check(s_device->CreateTexture(6, 2, 1, 0, D3DFMT_L8, D3DPOOL_MANAGED, &texture, nullptr), D3D_OK);
    check(texture->LockRect(0, &locked, nullptr, 0), D3D_OK);
    check(locked.Pitch, 8);
    check(texture->UnlockRect(0), D3D_OK);

    // the last block of a level reaches over its edges, the game changes only this one
    check(s_device->CreateTexture(12, 12, 2, 0, D3DFMT_DXT1, D3DPOOL_MANAGED, &texture, nullptr), D3D_OK);
    check(texture->LockRect(1, &locked, nullptr, 0), D3D_OK);
    for(uint i = 0; i < 4; i++)
        reinterpret_cast<uint64*>(static_cast<uint8*>(locked.pBits) + i / 2 * locked.Pitch)[i % 2] = 0xf800;

    check(texture->UnlockRect(1), D3D_OK);
    texture->SetLOD(1);
    s_device->SetTexture(0, texture.Get());
    drawRectangle(0, 0, 6, 6, WHITE);
    const RECT last = {4, 4, 6, 6};
    check(texture->LockRect(1, &locked, &last, 0), D3D_OK);
    *static_cast<uint64*>(locked.pBits) = 0x07e0;
    check(texture->UnlockRect(1), D3D_OK);

    // only changes of the largest level count by themselves
    check(texture->AddDirtyRect(nullptr), D3D_OK);
    drawRectangle(0, 0, 6, 6, WHITE);
    checkPixel(1, 1, RED);
    checkPixel(5, 5, GREEN);
    s_device->SetTexture(0, nullptr);
}

static void testStages()
{
    // a stage which misses its texture ends the pipeline
    s_device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_ADD);
    drawRectangle(0, 0, 4, 4, 0xff408010);
    checkPixel(1, 1, 0xff408010);

    // the alpha of a missing texture is one, only the driver of AMD makes it transparent
    s_device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
    s_device->SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
    s_device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
    drawRectangle(0, 0, 4, 4, RED);
    checkPixel(1, 1, g_usesSystemLibrary ? getPixel(1, 1) : RED);
    s_device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    s_device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_ALWAYS);

    const D3DCOLOR texel = 0x80804020;
    s_device->SetTexture(0, createTexture(D3DFMT_A8R8G8B8, 1, &texel, 4).Get());
    s_device->SetRenderState(D3DRS_TEXTUREFACTOR, 0x40c08040);

    static constexpr std::pair<D3DTEXTUREOP, D3DCOLOR> OPERATIONS[] = {
        {D3DTOP_SELECTARG1, 0xff804020},
        {D3DTOP_SELECTARG2, 0xff408010},
        {D3DTOP_MODULATE, 0xff202002},
        {D3DTOP_MODULATE2X, 0xff404004},
        {D3DTOP_ADD, 0xffc0c030},
        {D3DTOP_ADDSIGNED, 0xff404000},
        {D3DTOP_SUBTRACT, 0xff400010},
        {D3DTOP_ADDSMOOTH, 0xffa0a02e},
        {D3DTOP_BLENDTEXTUREALPHA, 0xff606018},
        {D3DTOP_BLENDFACTORALPHA, 0xff507014},
    };

    for(const auto& [operation, color] : OPERATIONS) {
        s_device->SetTextureStageState(0, D3DTSS_COLOROP, operation);
        drawRectangle(0, 0, 4, 4, 0xff408010);
        checkPixel(1, 1, color);
    }

    // the second stage goes on with the result of the first one
    s_device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    s_device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_MODULATE);
    s_device->SetTextureStageState(1, D3DTSS_COLORARG1, D3DTA_CURRENT);
    s_device->SetTextureStageState(1, D3DTSS_COLORARG2, D3DTA_TFACTOR | D3DTA_COMPLEMENT);
    drawRectangle(0, 0, 4, 4, WHITE);
    checkPixel(1, 1, 0xff202018);
    s_device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    s_device->SetTexture(0, nullptr);

    s_device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
    s_device->SetRenderState(D3DRS_SPECULARENABLE, TRUE);
    drawRectangle(0, 0, 4, 4, 0xff102030, 0xff010203);
    checkPixel(1, 1, 0xff112233);
    s_device->SetRenderState(D3DRS_SPECULARENABLE, FALSE);
}

static void testRenderStates()
{
    clear(BLUE);
    s_device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    s_device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    s_device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    s_device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG2);
    drawRectangle(0, 0, 4, 4, 0x40ff0000);
    checkPixel(1, 1, 0xff4000bf);
    s_device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);

    s_device->SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
    s_device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
    s_device->SetRenderState(D3DRS_ALPHAREF, 0x80);
    drawRectangle(10, 0, 14, 4, 0x80ffffff);
    drawRectangle(14, 0, 18, 4, 0x7fffffff);
    checkPixel(11, 1, WHITE);
    checkPixel(15, 1, BLUE);
    s_device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);

    drawRectangle(20, 0, 24, 4, RED, 0, 0.5f);
    drawRectangle(20, 0, 24, 4, GREEN, 0, 0.6f);
    checkPixel(21, 1, RED);
    drawRectangle(20, 0, 24, 4, GREEN, 0, 0.5f);
    checkPixel(21, 1, GREEN);

    // a clear limits a depth which the buffer cannot have, also when it only clears the colors
    check(s_device->Clear(0, nullptr, D3DCLEAR_TARGET, RED, 5.0f, 0), D3D_OK);
    checkPixel(21, 1, RED);
    check(s_device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, BLUE, -1.0f, 0), D3D_OK);
    drawRectangle(20, 0, 24, 4, GREEN, 0, 0.5f);
    checkPixel(21, 1, BLUE);
    clear(BLUE);

    // the stencil buffer lets the second rectangle through where the first one was
    s_device->SetRenderState(D3DRS_STENCILENABLE, TRUE);
    s_device->SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
    s_device->SetRenderState(D3DRS_STENCILREF, 3);
    drawRectangle(30, 0, 34, 4, RED);
    s_device->SetRenderState(D3DRS_STENCILFUNC, D3DCMP_EQUAL);
    drawRectangle(32, 0, 40, 4, WHITE);
    checkPixel(31, 1, RED);
    checkPixel(33, 1, WHITE);
    checkPixel(36, 1, BLUE);
    s_device->SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
    s_device->SetRenderState(D3DRS_STENCILENABLE, FALSE);

    s_device->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_GREEN);
    drawRectangle(40, 0, 44, 4, WHITE);
    checkPixel(41, 1, 0xff00ffff);
    s_device->SetRenderState(D3DRS_COLORWRITEENABLE, 0xf);

    const RECT scissor = {50, 0, 52, 4};
    s_device->SetScissorRect(&scissor);
    s_device->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
    drawRectangle(48, 0, 56, 4, WHITE);
    s_device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
    checkPixel(49, 1, BLUE);
    checkPixel(50, 1, WHITE);
    checkPixel(52, 1, BLUE);

    // colors which are stored brighter for the monitor are those of a clear as well
    s_device->SetRenderState(D3DRS_SRGBWRITEENABLE, TRUE);
    clear(0xff203040);
    s_device->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
    checkPixel(1, 1, 0xff637889);

    // the mask of the samples only counts for an image for which the game has asked for several ones
    ComPtr<IDirect3DSurface9> back, target, depth;
    check(s_device->GetRenderTarget(0, &back), D3D_OK);
    check(s_device->GetDepthStencilSurface(&depth), D3D_OK);
    check(s_device->CreateRenderTarget(64, 64, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_4_SAMPLES, 0, FALSE, &target, nullptr), D3D_OK);
    s_device->SetRenderState(D3DRS_MULTISAMPLEMASK, 0);
    clear(BLUE);
    drawRectangle(0, 0, 4, 4, RED);
    checkPixel(1, 1, RED);
    check(s_device->SetDepthStencilSurface(nullptr), D3D_OK);
    check(s_device->SetRenderTarget(0, target.Get()), D3D_OK);
    check(s_device->Clear(0, nullptr, D3DCLEAR_TARGET, GREEN, 1.0f, 0), D3D_OK);
    drawRectangle(0, 0, 4, 4, RED);
    check(s_device->StretchRect(target.Get(), nullptr, back.Get(), nullptr, D3DTEXF_NONE), D3D_OK);
    check(s_device->SetRenderTarget(0, back.Get()), D3D_OK);
    check(s_device->SetDepthStencilSurface(depth.Get()), D3D_OK);
    checkPixel(1, 1, GREEN);
    drawRectangle(0, 0, 4, 4, RED);
    checkPixel(1, 1, RED);
    s_device->SetRenderState(D3DRS_MULTISAMPLEMASK, 0xffffffff);
}

// waits for the answer of a query, which some drivers never give
static HRESULT getData(IDirect3DQuery9* query, auto& data)
{
    HRESULT result = S_FALSE;
    for(uint i = 0; i < 100 && result == S_FALSE; i++) {
        Sleep(15);
        result = query->GetData(&data, sizeof(data), D3DGETDATA_FLUSH);
    }

    return result;
}

static void testQueries()
{
    ComPtr<IDirect3DQuery9> query;
    check(s_device->CreateQuery(D3DQUERYTYPE_OCCLUSION, &query), D3D_OK);
    clear();
    check(query->Issue(D3DISSUE_BEGIN), D3D_OK);
    uint64 count = ~0ull;
    check(query->GetData(&count, sizeof(count), 0), S_FALSE);
    drawRectangle(0, 0, 8, 8, RED);
    check(query->Issue(D3DISSUE_END), D3D_OK);

    // a second end does not matter
    check(query->Issue(D3DISSUE_END), D3D_OK);

    // the library can draw more samples than the game has pixels, a driver which does not count them lets it take one for visible
    const HRESULT answer = getData(query.Get(), count);
    if(answer == S_FALSE || count == 1)
        std::println("the driver does not answer how many pixels are visible");
    else
        check(count, 64);

    if(!g_usesSystemLibrary)
        check(answer, S_OK);

    // a time is the one at the end of its query, not the one when the game asks for it
    std::array<ComPtr<IDirect3DQuery9>, 2> queries;
    for(auto& time : queries) {
        check(s_device->CreateQuery(D3DQUERYTYPE_TIMESTAMP, &time), D3D_OK);
        check(time->Issue(D3DISSUE_END), D3D_OK);
    }

    std::array<uint64, 2> times = {};
    check(getData(queries[1].Get(), times[1]), S_OK);
    check(getData(queries[0].Get(), times[0]), S_OK);
    check(times[0] <= times[1], true);
}

static void testFog()
{
    s_device->SetRenderState(D3DRS_FOGENABLE, TRUE);
    s_device->SetRenderState(D3DRS_FOGCOLOR, WHITE);

    // the alpha of the specular color tells how much of the image is left
    drawRectangle(0, 0, 4, 4, BLACK, 0x40000000);
    checkPixel(1, 1, 0xffbfbfbf);

    s_device->SetRenderState(D3DRS_FOGTABLEMODE, D3DFOG_LINEAR);
    s_device->SetRenderState(D3DRS_FOGSTART, std::bit_cast<DWORD>(0.0f));
    s_device->SetRenderState(D3DRS_FOGEND, std::bit_cast<DWORD>(1.0f));
    clear();

    // the fog depends on the depth when the projection has no perspective, the driver of AMD does not know that it starts without one
    const D3DMATRIX identity = {{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}}};
    if(g_usesSystemLibrary)
        s_device->SetTransform(D3DTS_PROJECTION, &identity);

    drawRectangle(0, 0, 4, 4, BLACK, 0, 0.25f);
    checkPixel(1, 1, 0xff404040);
    s_device->SetRenderState(D3DRS_FOGTABLEMODE, D3DFOG_NONE);

    // a shader which does not write to the fog leaves nothing of the image
    ComPtr<IDirect3DVertexShader9> shader;
    check(s_device->CreateVertexShader(assemble("vs_1_1\ndcl_position v0\ndcl_color v5\nmov oPos, v0\nmov oD0, v5").data(), &shader), D3D_OK);
    s_device->SetVertexShader(shader.Get());
    s_device->SetFVF(D3DFVF_XYZ | D3DFVF_DIFFUSE);

    static constexpr struct
    {
        float x, y, z;
        D3DCOLOR color;
    } CORNERS[] = {{-1, 1, 0, RED}, {1, 1, 0, RED}, {-1, -1, 0, RED}};

    check(s_device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, CORNERS, sizeof(CORNERS[0])), D3D_OK);
    checkPixel(1, 1, WHITE);
    s_device->SetVertexShader(nullptr);
    s_device->SetRenderState(D3DRS_FOGENABLE, FALSE);
}

static void testTransform()
{
    struct Lit
    {
        float x, y, z;
        float nx, ny, nz;
    };

    struct Colored
    {
        float x, y, z;
        D3DCOLOR diffuse, specular;
    };

    // the camera looks along z, the image reaches from -1 to 1
    const std::array<Lit, 4> square = {{{-1, 1, 5, 0, 0, -1}, {1, 1, 5, 0, 0, -1}, {-1, -1, 5, 0, 0, -1}, {1, -1, 5, 0, 0, -1}}};
    ComPtr<IDirect3DVertexBuffer9> vertices;
    check(s_device->CreateVertexBuffer(sizeof(square), 0, D3DFVF_XYZ | D3DFVF_NORMAL, D3DPOOL_MANAGED, &vertices, nullptr), D3D_OK);
    void* data = nullptr;
    check(vertices->Lock(0, 0, &data, 0), D3D_OK);
    std::memcpy(data, square.data(), sizeof(square));
    check(vertices->Unlock(), D3D_OK);
    const std::array<uint16, 6> list = {0, 1, 2, 2, 1, 3};
    ComPtr<IDirect3DIndexBuffer9> indices;
    check(s_device->CreateIndexBuffer(sizeof(list), 0, D3DFMT_INDEX16, D3DPOOL_MANAGED, &indices, nullptr), D3D_OK);
    check(indices->Lock(0, 0, &data, 0), D3D_OK);
    std::memcpy(data, list.data(), sizeof(list));
    check(indices->Unlock(), D3D_OK);

    const D3DMATRIX half = {{{0.5f, 0, 0, 0, 0, 0.5f, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}}};
    const D3DMATRIX projection = {{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0.1f, 0, 0, 0, 0, 1}}};
    s_device->SetTransform(D3DTS_WORLD, &half);
    s_device->SetTransform(D3DTS_PROJECTION, &projection);
    const D3DMATERIAL9 material = {.Diffuse = {1.0f, 0.5f, 0.25f, 1.0f}, .Ambient = {0.5f, 0.5f, 0.5f, 1.0f}, .Emissive = {0.0f, 0.0f, 0.25f, 0.0f}};
    s_device->SetMaterial(&material);
    s_device->SetRenderState(D3DRS_AMBIENT, 0xff202020);

    // the light comes from the camera with an angle of 60 degrees
    const D3DLIGHT9 light = {.Type = D3DLIGHT_DIRECTIONAL, .Diffuse = {1.0f, 1.0f, 1.0f, 1.0f}, .Direction = {0.8660254f, 0.0f, 0.5f}};
    s_device->SetLight(0, &light);
    s_device->LightEnable(0, TRUE);
    s_device->SetFVF(D3DFVF_XYZ | D3DFVF_NORMAL);
    s_device->SetStreamSource(0, vertices.Get(), 0, sizeof(Lit));
    s_device->SetIndices(indices.Get());
    clear();
    check(s_device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, 4, 0, 2), D3D_OK);
    checkPixel(32, 32, 0xff8f4f6f);
    checkPixel(17, 17, 0xff8f4f6f);
    checkPixel(14, 32, BLACK);
    checkPixel(49, 32, BLACK);

    // scaling along z makes the normals four times as long until the game asks to normalize them
    D3DMATRIX scaled = half;
    scaled._33 = 0.25f;
    s_device->SetTransform(D3DTS_WORLD, &scaled);
    check(s_device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, 4, 0, 2), D3D_OK);
    checkPixel(32, 32, 0xffffffcf);
    s_device->SetRenderState(D3DRS_NORMALIZENORMALS, TRUE);
    check(s_device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, 4, 0, 2), D3D_OK);
    checkPixel(32, 32, 0xff8f4f6f);
    s_device->SetRenderState(D3DRS_NORMALIZENORMALS, FALSE);
    s_device->SetTransform(D3DTS_WORLD, &half);
    clear();

    // fog which depends on the distance to the camera
    s_device->SetRenderState(D3DRS_LIGHTING, FALSE);
    s_device->SetRenderState(D3DRS_FOGENABLE, TRUE);
    s_device->SetRenderState(D3DRS_FOGCOLOR, 0xff000000);
    s_device->SetRenderState(D3DRS_FOGVERTEXMODE, D3DFOG_LINEAR);
    s_device->SetRenderState(D3DRS_FOGSTART, std::bit_cast<DWORD>(0.0f));
    s_device->SetRenderState(D3DRS_FOGEND, std::bit_cast<DWORD>(10.0f));
    check(s_device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, 4, 0, 2), D3D_OK);
    checkPixel(32, 32, 0xff808080);
    s_device->SetRenderState(D3DRS_FOGVERTEXMODE, D3DFOG_NONE);
    s_device->SetRenderState(D3DRS_FOGENABLE, FALSE);

    // w already counts when the matrix of the world changes it
    const D3DMATRIX divided = {{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 2}}};
    s_device->SetTransform(D3DTS_WORLD, &divided);
    clear();
    check(s_device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, 4, 0, 2), D3D_OK);
    checkPixel(17, 32, WHITE);
    checkPixel(14, 32, BLACK);
    s_device->SetTransform(D3DTS_WORLD, &half);

    // a plane of the world cuts the right half off
    const std::array<float, 4> plane = {-1.0f, 0.0f, 0.0f, 0.0f};
    s_device->SetClipPlane(0, plane.data());
    s_device->SetRenderState(D3DRS_CLIPPLANEENABLE, 1);
    clear();
    check(s_device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, 4, 0, 2), D3D_OK);
    s_device->SetRenderState(D3DRS_CLIPPLANEENABLE, 0);
    checkPixel(28, 32, WHITE);
    checkPixel(36, 32, BLACK);

    // vertices without weights only take the first matrix, those with a weight of zero the second one while the game blends
    const D3DMATRIX moved = {{{0.5f, 0, 0, 0, 0, 0.5f, 0, 0, 0, 0, 1, 0, 0.5f, 0, 0, 1}}};
    s_device->SetTransform(D3DTS_WORLD1, &moved);
    s_device->SetRenderState(D3DRS_VERTEXBLEND, D3DVBF_1WEIGHTS);
    clear();
    check(s_device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, 4, 0, 2), D3D_OK);
    checkPixel(17, 32, WHITE);

    s_device->SetFVF(D3DFVF_XYZB1);
    const std::array<float, 16> weighted = {-1, 1, 5, 0, 1, 1, 5, 0, -1, -1, 5, 0, 1, -1, 5, 0};
    for(const auto& [blend, x] : {std::pair(D3DVBF_1WEIGHTS, 60u), std::pair(D3DVBF_0WEIGHTS, 17u)}) {
        s_device->SetRenderState(D3DRS_VERTEXBLEND, blend);
        clear();
        check(s_device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, weighted.data(), 16), D3D_OK);
        checkPixel(x, 32, WHITE);
    }

    s_device->SetRenderState(D3DRS_VERTEXBLEND, D3DVBF_DISABLE);
    s_device->LightEnable(0, FALSE);
    s_device->SetRenderState(D3DRS_LIGHTING, TRUE);

    // the lighting only replaces the second color with highlights when the game wants them
    const std::array<Colored, 3> triangle = {{{-1, 1, 5, WHITE, 0xff102030}, {3, 1, 5, WHITE, 0xff102030}, {-1, -3, 5, WHITE, 0xff102030}}};
    s_device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    s_device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_SPECULAR);
    s_device->SetFVF(D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_SPECULAR);
    check(s_device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, triangle.data(), sizeof(Colored)), D3D_OK);
    checkPixel(32, 32, 0xff102030);
    s_device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
    s_device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
}

static void testShaders()
{
    struct Corner
    {
        float x, y, z;
        D3DCOLOR color;
        float u, v;
    };

    // shaders of all versions and the color which they give in the middle of the right half
    static constexpr struct
    {
        const char* vertex;
        const char* pixel;
        D3DCOLOR color;
    } CASES[] = {
        // the constants of both shaders have the same numbers, the ones of the first shader move the square to the right
        {"vs_1_1\ndcl_position v0\ndcl_color v5\nadd oPos, v0, c0\nmov oD0, v5", "ps_1_1\nmul r0, v0, c0", 0xff008000},
        {"vs_1_1\ndcl_position v0\ndcl_texcoord v7\nmov oPos, v0\nmov oT0, v7", "ps_1_1\ntex t0\nmov r0, t0", GREEN},
        {"vs_1_1\ndcl_position v0\ndcl_color v5\nmov oPos, v0\nmov a0.x, c0.x\nmov oD0, c[a0.x + 1]", "ps_1_1\nmov r0, v0", 0xffbf4080},

        // both instructions of a pair read the old value of r0
        {"vs_1_1\ndcl_position v0\nmov oPos, v0", "ps_1_1\ndef c2, 0, 0, 1, 0\nmov r0, c2\nmov r0.rgb, c0\n+mov r0.a, r0.b\nmov r0.rgb, r0.a", WHITE},

        // the constants of the first pixel shaders are limited to the range from -1 to 1
        {"vs_1_1\ndcl_position v0\nmov oPos, v0", "ps_1_1\ndef c2, 2, 0.5, 0, 1\nmov_d2 r0.rgb, c2\nmov r0.a, c2.a", 0xff804000},

        // the first version of this instruction also returns the exponent and the mantissa of three
        {"vs_1_1\ndef c5, 3, 0, 0, 0\ndef c6, 0.5, 0.5, 0, 1\ndcl_position v0\nmov oPos, v0\nlogp r0, c5.x\nmul oD0, r0, c6", "ps_1_1\nmov r0, v0", 0xff80bf00},

        // the second phase reads the texture at coordinates which the first one has moved
        {"vs_1_1\ndcl_position v0\ndcl_texcoord v7\nmov oPos, v0\nmov oT0, v7", "ps_1_4\ntexcrd r0.rgb, t0\nadd r0.rgb, r0, c1\nphase\ntexld r0, r0", WHITE},

        // the colors are limited at the corners, not in between
        {"vs_1_1\ndcl_position v0\nmov oPos, v0\nadd oD0, v0.x, v0.x", "ps_2_0\ndef c5, 0, 1, 0, 1\ndef c6, 0.875, 1, 0, 0\ndcl v0\nsub r0, v0, c6.x\nmov r1, c5\ncmp r0, r0, c6.y, r1\nmov oC0, r0", GREEN},

        // the number -2 is no instruction
        {"vs_2_0\ndefi i0, 3, 0, 1, 0\ndefi i1, 0, 0, -2, 0\ndef c10, 0.25, 0.125, 0, 0\ndcl_position v0\nmov oPos, v0\nmov r0, c10.z\nrep i0\nadd r0, r0, c10\nendrep\nmov oD0, r0", "ps_2_0\ndcl v0\nmov oC0, v0", 0xffbf6000},
        {"vs_3_0\ndcl_position v0\ndcl_texcoord v1\ndcl_position o0\ndcl_texcoord3 o1\nmov o0, v0\nmov o1, v1", "ps_3_0\ndef c2, 0.5, 1, 0, 0\ndcl_texcoord3 v0.xy\ndcl_2d s0\ntexld r0, v0, s0\nif_gt v0.x, c2.x\nadd r0, r0, c2.yzzz\nendif\nmov oC0, r0", 0xffffff00},
        {"vs_3_0\ndef c5, 1, 1, 0, 0\ndcl_position v0\ndcl_position o0\ndcl_normal o1\ndcl_binormal o2\nmov o0, v0\nmov o1, c5\nmov o2, c5.zxzz", "ps_3_0\ndcl_normal v0\ndcl_binormal v1\nmov r0, v0\nsub r0, r0, v1\nmov oC0, r0", RED},

        // the last coordinates do not disturb each other, the sampler exchanges green and blue
        {"vs_3_0\ndcl_position v0\ndcl_texcoord v1\ndcl_position o0\ndcl_texcoord14 o1\ndcl_texcoord15 o2\nmov o0, v0\nmov o1, v1\nmov o2, c0.y", "ps_3_0\ndcl_texcoord14 v0.xy\ndcl_texcoord15 v1\ndcl_2d s0\ntexld r0, v0, s0.xzyw\nadd oC0, r0, v1", BLUE},

        // the pixel shader gets the fog like every other value
        {"vs_3_0\ndef c5, 0.25, 0.5, 0.75, 1\ndcl_position v0\ndcl_position o0\ndcl_fog o1\nmov o0, v0\nmov o1, c5", "ps_3_0\ndcl_fog v0\nmov oC0, v0", 0xff4080bf},

        // the texture of the vertex shader only has red, the other channels are one
        {"vs_3_0\ndcl_position v0\ndcl_position o0\ndcl_color o1\ndcl_2d s0\nmov o0, v0\ntexldl o1, c1, s0", "ps_3_0\ndcl_color v0\nmov oC0, v0", 0xff80ffff},
    };

    // the upper half of the texture is red and green, the lower one blue and white
    const std::array<D3DCOLOR, 4> colors = {RED, GREEN, BLUE, WHITE};

    const std::array<Corner, 4> square = {{
        {-1, 1, 0, 0xffff8040, 0, 0},
        {1, 1, 0, 0xffff8040, 1, 0},
        {-1, -1, 0, 0xffff8040, 0, 1},
        {1, -1, 0, 0xffff8040, 1, 1},
    }};

    const std::array<float, 8> vertexConstants = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    const std::array<float, 4> indexed = {0.75f, 0.25f, 0.5f, 1.0f};
    const std::array<float, 8> pixelConstants = {0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.5f, 0.0f, 0.0f};

    s_device->SetVertexShaderConstantF(0, vertexConstants.data(), 2);
    s_device->SetVertexShaderConstantF(2, indexed.data(), 1);
    s_device->SetPixelShaderConstantF(0, pixelConstants.data(), 2);

    s_device->SetTexture(0, createTexture(D3DFMT_A8R8G8B8, 2, colors.data(), 4).Get());
    const float half = 0.5f;
    s_device->SetTexture(D3DVERTEXTEXTURESAMPLER0, createTexture(D3DFMT_R32F, 1, &half, 4).Get());
    s_device->SetFVF(D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1);

    for(const auto& [vertex, pixel, color] : CASES) {
        ComPtr<IDirect3DVertexShader9> vertexShader;
        ComPtr<IDirect3DPixelShader9> pixelShader;
        check(s_device->CreateVertexShader(assemble(vertex).data(), &vertexShader), D3D_OK);
        check(s_device->CreatePixelShader(assemble(pixel).data(), &pixelShader), D3D_OK);
        s_device->SetVertexShader(vertexShader.Get());
        s_device->SetPixelShader(pixelShader.Get());
        clear();
        check(s_device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, square.data(), sizeof(Corner)), D3D_OK);
        checkPixel(48, 16, color);
    }

    // a bias does not cut off what touches the front of the volume
    s_device->SetRenderState(D3DRS_DEPTHBIAS, std::bit_cast<DWORD>(-0.5f));
    clear();
    check(s_device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, square.data(), sizeof(Corner)), D3D_OK);
    checkPixel(48, 16, std::rbegin(CASES)->color);
    s_device->SetRenderState(D3DRS_DEPTHBIAS, 0);

    // the channels which a format does not have are one
    const uint16 zero = 0;
    s_device->SetVertexShader(nullptr);
    s_device->SetTexture(0, createTexture(D3DFMT_V8U8, 1, &zero, 2).Get());
    ComPtr<IDirect3DPixelShader9> pixelShader;
    check(s_device->CreatePixelShader(assemble("ps_1_1\ntex t0\nmov r0, t0").data(), &pixelShader), D3D_OK);
    s_device->SetPixelShader(pixelShader.Get());
    drawRectangle(0, 0, 4, 4, WHITE);
    checkPixel(1, 1, BLUE);
    s_device->SetPixelShader(nullptr);
    s_device->SetTexture(0, nullptr);
    s_device->SetTexture(D3DVERTEXTEXTURESAMPLER0, nullptr);
}

static void testSurfaces()
{
    // the image of a target can be used as a texture
    ComPtr<IDirect3DTexture9> texture;
    ComPtr<IDirect3DSurface9> level, back;
    check(s_device->CreateTexture(64, 64, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &texture, nullptr), D3D_OK);
    check(texture->GetSurfaceLevel(0, &level), D3D_OK);
    check(s_device->GetRenderTarget(0, &back), D3D_OK);
    check(s_device->SetRenderTarget(0, level.Get()), D3D_OK);
    clear(GREEN);
    drawRectangle(0, 0, 32, 64, RED);
    check(s_device->SetRenderTarget(0, back.Get()), D3D_OK);
    clear();
    s_device->SetTexture(0, texture.Get());
    s_device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    drawRectangle(0, 0, 8, 8, WHITE);
    s_device->SetTexture(0, nullptr);
    s_device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
    checkPixel(1, 1, RED);
    checkPixel(6, 1, GREEN);

    ComPtr<IDirect3DSwapChain9> chain;
    check(back->GetContainer(IID_PPV_ARGS(&chain)), D3D_OK);

    const RECT area = {16, 16, 32, 32};
    check(s_device->StretchRect(level.Get(), nullptr, back.Get(), &area, D3DTEXF_POINT), D3D_OK);
    checkPixel(16, 20, RED);
    checkPixel(31, 20, GREEN);
    checkPixel(32, 20, BLACK);
    check(s_device->ColorFill(level.Get(), &area, BLUE), D3D_OK);
    check(s_device->StretchRect(level.Get(), nullptr, back.Get(), nullptr, D3DTEXF_POINT), D3D_OK);
    checkPixel(15, 16, RED);
    checkPixel(16, 16, BLUE);

    // a target which is still bound as a texture can already be drawn to in the next pass
    s_device->SetTexture(0, texture.Get());
    s_device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    drawRectangle(0, 0, 8, 8, WHITE);
    ComPtr<IDirect3DPixelShader9> secondTarget;
    check(s_device->CreatePixelShader(assemble("ps_2_0\ndef c0, 1, 0, 0, 1\nmov oC0, c0\nmov oC1, c2").data(), &secondTarget), D3D_OK);
    check(s_device->SetRenderTarget(1, level.Get()), D3D_OK);
    s_device->SetPixelShader(secondTarget.Get());
    const float red[] = {1.0f, 0.0f, 0.0f, 1.0f}, green[] = {0.0f, 1.0f, 0.0f, 1.0f};
    s_device->SetPixelShaderConstantF(2, red, 1);
    drawRectangle(0, 0, 64, 64, WHITE);
    s_device->SetPixelShaderConstantF(2, green, 1);
    drawRectangle(0, 0, 64, 64, WHITE);

    // a shader which does not write to the second target leaves its pixels as they are
    ComPtr<IDirect3DPixelShader9> firstOnly;
    check(s_device->CreatePixelShader(assemble("ps_2_0\ndef c0, 1, 0, 0, 1\nmov oC0, c0").data(), &firstOnly), D3D_OK);
    s_device->SetPixelShader(firstOnly.Get());
    drawRectangle(0, 0, 64, 64, WHITE);
    check(s_device->SetRenderTarget(1, nullptr), D3D_OK);
    s_device->SetPixelShader(nullptr);
    clear();
    s_device->SetTexture(0, texture.Get());
    drawRectangle(0, 0, 8, 8, WHITE);
    checkPixel(1, 1, GREEN);
    s_device->SetTexture(0, nullptr);
    s_device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);

    // what the game writes comes before everything which is drawn after it
    ComPtr<IDirect3DSurface9> target;
    D3DLOCKED_RECT locked;
    const RECT line = {0, 1, 8, 2};
    check(s_device->CreateRenderTarget(64, 64, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, TRUE, &target, nullptr), D3D_OK);
    check(s_device->SetRenderTarget(0, target.Get()), D3D_OK);
    clear();
    drawRectangle(0, 0, 4, 4, RED);
    check(target->LockRect(&locked, &line, 0), D3D_OK);
    std::fill_n(static_cast<D3DCOLOR*>(locked.pBits), 8, GREEN);
    check(target->UnlockRect(), D3D_OK);
    drawRectangle(2, 0, 4, 4, BLUE);
    checkPixel(1, 0, RED);
    checkPixel(1, 1, GREEN);
    checkPixel(3, 1, BLUE);

    // what the game has written into a new target is there when it draws the rest without a clear
    check(s_device->CreateRenderTarget(64, 64, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, TRUE, &target, nullptr), D3D_OK);
    check(target->LockRect(&locked, nullptr, 0), D3D_OK);
    for(uint y = 0; y < 64; y++)
        std::fill_n(reinterpret_cast<D3DCOLOR*>(static_cast<uint8*>(locked.pBits) + y * locked.Pitch), 64, GREEN);

    check(target->UnlockRect(), D3D_OK);
    check(s_device->SetRenderTarget(0, target.Get()), D3D_OK);
    drawRectangle(0, 0, 4, 4, RED);
    checkPixel(1, 1, RED);
    checkPixel(5, 1, GREEN);

    // the alpha which a format does not have is one, whatever the game draws
    check(s_device->CreateTexture(64, 64, 1, D3DUSAGE_RENDERTARGET, D3DFMT_R5G6B5, D3DPOOL_DEFAULT, &texture, nullptr), D3D_OK);
    check(texture->GetSurfaceLevel(0, &level), D3D_OK);
    check(s_device->SetRenderTarget(0, level.Get()), D3D_OK);
    clear(0x00ff0000);
    check(s_device->SetRenderTarget(0, back.Get()), D3D_OK);
    s_device->SetTexture(0, texture.Get());
    s_device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    s_device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE | D3DTA_ALPHAREPLICATE);
    drawRectangle(0, 0, 8, 8, BLACK);
    checkPixel(1, 1, WHITE);
    s_device->SetTexture(0, nullptr);
    s_device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
    s_device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);

    // a smaller level goes to an even smaller area, it is drawn with the upper left part of the depth buffer
    check(s_device->CreateTexture(64, 64, 2, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &texture, nullptr), D3D_OK);
    check(texture->GetSurfaceLevel(1, &level), D3D_OK);
    clear();
    drawRectangle(0, 0, 16, 64, WHITE, 0, 0.5f);
    check(s_device->SetRenderTarget(0, level.Get()), D3D_OK);
    check(s_device->Clear(0, nullptr, D3DCLEAR_TARGET, BLUE, 1.0f, 0), D3D_OK);
    drawRectangle(0, 0, 32, 32, RED, 0, 0.6f);
    check(s_device->SetRenderTarget(0, back.Get()), D3D_OK);
    check(s_device->StretchRect(level.Get(), nullptr, back.Get(), &area, D3DTEXF_POINT), D3D_OK);

    // a level of a texture does not become larger and has a depth buffer of its own then
    if(!g_hasMorePixels)
        checkPixel(20, 20, BLUE);

    checkPixel(28, 20, RED);
    checkPixel(32, 20, BLACK);
}

// reads a depth of a quarter and compares it with a half, the edge beside it is a mixture when the filter is smooth
static void testDepthTexture(IDirect3D9* direct3D, D3DFORMAT format, uint result, uint edge)
{
    // nothing can read several samples per pixel
    if(FAILED(direct3D->CheckDeviceFormat(0, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8, D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_TEXTURE, format)))
        return;

    ComPtr<IDirect3DTexture9> texture;
    ComPtr<IDirect3DSurface9> depth, old;
    check(s_device->CreateTexture(64, 64, 1, D3DUSAGE_DEPTHSTENCIL, format, D3DPOOL_DEFAULT, &texture, nullptr), D3D_OK);
    check(texture->GetSurfaceLevel(0, &depth), D3D_OK);
    check(s_device->GetDepthStencilSurface(&old), D3D_OK);
    check(s_device->SetDepthStencilSurface(depth.Get()), D3D_OK);
    clear();
    drawRectangle(0, 0, 32, 64, WHITE, 0, 0.25f);
    check(s_device->SetDepthStencilSurface(old.Get()), D3D_OK);
    clear();
    s_device->SetTexture(0, texture.Get());
    s_device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);

    // the third coordinate is the depth of the place which looks for its shadow
    static constexpr float CORNERS[4][7] = {
        {-0.5f, -0.5f, 0, 1, 0.25f, 0, 0.5f},
        {63.5f, -0.5f, 0, 1, 0.75f, 0, 0.5f},
        {-0.5f, 63.5f, 0, 1, 0.25f, 1, 0.5f},
        {63.5f, 63.5f, 0, 1, 0.75f, 1, 0.5f},
    };

    check(s_device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1 | D3DFVF_TEXCOORDSIZE3(0)), D3D_OK);
    ComPtr<IDirect3DPixelShader9> shader;
    check(s_device->CreatePixelShader(assemble("ps_2_0\ndcl t0.xyz\ndcl_2d s0\ntexld r0, t0, s0\nmov oC0, r0").data(), &shader), D3D_OK);
    for(IDirect3DPixelShader9* const pixelShader : {static_cast<IDirect3DPixelShader9*>(nullptr), shader.Get()}) {
        s_device->SetPixelShader(pixelShader);
        for(const D3DTEXTUREFILTERTYPE filter : {D3DTEXF_LINEAR, D3DTEXF_POINT}) {
            s_device->SetSamplerState(0, D3DSAMP_MINFILTER, filter);
            s_device->SetSamplerState(0, D3DSAMP_MAGFILTER, filter);
            clear();
            check(s_device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, CORNERS, sizeof(CORNERS[0])), D3D_OK);
            check(getPixel(8, 8) >> 16 & 0xff, result);
            check(getPixel(48, 8) >> 16 & 0xff, 0xff);

            // an image with more pixels has other places in the middle of a pixel
            if(!g_hasMorePixels)
                check(getPixel(31, 8) >> 16 & 0xff, filter == D3DTEXF_LINEAR ? edge : result);
        }
    }

    // the depth texture can still be bound when the next pass draws into it again
    s_device->SetPixelShader(nullptr);
    check(s_device->SetDepthStencilSurface(depth.Get()), D3D_OK);
    clear();
    drawRectangle(0, 0, 64, 64, WHITE, 0, 0.25f);
    check(s_device->SetDepthStencilSurface(old.Get()), D3D_OK);
    s_device->SetTexture(0, texture.Get());
    clear();
    check(s_device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1 | D3DFVF_TEXCOORDSIZE3(0)), D3D_OK);
    check(s_device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, CORNERS, sizeof(CORNERS[0])), D3D_OK);
    check(getPixel(48, 8) >> 16 & 0xff, result);
    s_device->SetTexture(0, nullptr);
    s_device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
}

static void testMipmaps()
{
    s_device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    s_device->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_POINT);

    // the graphics card makes the smaller levels again whenever the largest one changes
    ComPtr<IDirect3DTexture9> texture;
    check(s_device->CreateTexture(64, 64, 2, D3DUSAGE_AUTOGENMIPMAP, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &texture, nullptr), D3DERR_INVALIDCALL);
    check(s_device->CreateTexture(64, 64, 0, D3DUSAGE_AUTOGENMIPMAP, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &texture, nullptr), D3D_OK);

    check(texture->GetLevelCount(), 1);
    s_device->SetTexture(0, texture.Get());
    for(const D3DCOLOR color : {RED, GREEN}) {
        D3DLOCKED_RECT locked;
        check(texture->LockRect(0, &locked, nullptr, 0), D3D_OK);
        for(uint y = 0; y < 64; y++)
            std::fill_n(reinterpret_cast<D3DCOLOR*>(static_cast<uint8*>(locked.pBits) + y * locked.Pitch), 64, color);

        check(texture->UnlockRect(0), D3D_OK);
        drawRectangle(0, 0, 4, 4, WHITE);
        checkPixel(1, 1, color);
    }

    // an update leaves the levels out which are too large
    ComPtr<IDirect3DTexture9> source;
    check(s_device->CreateTexture(1, 16, 0, 0, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &source, nullptr), D3D_OK);
    for(uint i = 0; i < source->GetLevelCount(); i++) {
        D3DLOCKED_RECT locked;
        check(source->LockRect(i, &locked, nullptr, 0), D3D_OK);
        for(uint y = 0; y < 16u >> i; y++)
            *reinterpret_cast<D3DCOLOR*>(static_cast<uint8*>(locked.pBits) + y * locked.Pitch) = i == 1 ? BLUE : RED;

        check(source->UnlockRect(i), D3D_OK);
    }

    check(s_device->CreateTexture(1, 8, 0, 0, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &texture, nullptr), D3D_OK);
    check(s_device->UpdateTexture(source.Get(), texture.Get()), D3D_OK);
    s_device->SetTexture(0, texture.Get());
    drawRectangle(0, 0, 8, 8, WHITE);
    checkPixel(4, 4, BLUE);
    check(s_device->UpdateTexture(texture.Get(), source.Get()), D3DERR_INVALIDCALL);

    // disabling the mip filter also disables the sampler's limit on the largest level
    s_device->SetSamplerState(0, D3DSAMP_MAXMIPLEVEL, 1);
    drawRectangle(0, 0, 8, 8, WHITE);
    checkPixel(4, 4, RED);
    s_device->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    drawRectangle(0, 0, 8, 8, WHITE);
    checkPixel(4, 4, BLUE);
    s_device->SetSamplerState(0, D3DSAMP_MAXMIPLEVEL, 0);

    // the next one only copies what has changed since then
    ComPtr<IDirect3DSurface9> surface;
    check(texture->GetSurfaceLevel(0, &surface), D3D_OK);
    ComPtr<IDirect3DSurface9> plain;
    check(s_device->CreateOffscreenPlainSurface(1, 8, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &plain, nullptr), D3D_OK);

    D3DLOCKED_RECT locked;
    check(plain->LockRect(&locked, nullptr, 0), D3D_OK);
    for(uint y = 0; y < 8; y++)
        *reinterpret_cast<D3DCOLOR*>(static_cast<uint8*>(locked.pBits) + y * locked.Pitch) = GREEN;

    check(plain->UnlockRect(), D3D_OK);
    check(s_device->UpdateSurface(plain.Get(), nullptr, surface.Get(), nullptr), D3D_OK);
    check(s_device->UpdateTexture(source.Get(), texture.Get()), D3D_OK);
    drawRectangle(0, 0, 8, 8, WHITE);
    checkPixel(4, 4, GREEN);

    // a texture which gets smaller has a filter of its own, also without other levels
    std::array<D3DCOLOR, 16> columns;
    for(uint i = 0; i < columns.size(); i++)
        columns[i] = i % 2 ? 0xfffefefe : BLACK;

    texture = createTexture(D3DFMT_A8R8G8B8, 4, columns.data(), sizeof(D3DCOLOR));
    s_device->SetTexture(0, texture.Get());
    s_device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    drawRectangle(0, 0, 2, 2, WHITE);

    if(!g_hasMorePixels)
        checkPixel(1, 1, 0xff7f7f7f);

    s_device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
    s_device->SetTexture(0, nullptr);
    s_device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
}

// a picture which is copied pixel by pixel stays the same with every filter, however many pixels the library draws
static void testPictures()
{
    // the image of the first texture comes from the device itself
    std::array<D3DCOLOR, 16> halves;
    for(uint i = 0; i < halves.size(); i++)
        halves[i] = i % 4 < 2 ? RED : GREEN;

    const ComPtr<IDirect3DTexture9> loaded = createTexture(D3DFMT_A8R8G8B8, 4, halves.data(), sizeof(D3DCOLOR));
    ComPtr<IDirect3DTexture9> drawn;
    ComPtr<IDirect3DSurface9> level, back;
    check(s_device->CreateTexture(4, 4, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &drawn, nullptr), D3D_OK);
    check(drawn->GetSurfaceLevel(0, &level), D3D_OK);
    check(s_device->GetRenderTarget(0, &back), D3D_OK);
    check(s_device->SetRenderTarget(0, level.Get()), D3D_OK);
    clear(GREEN);
    drawRectangle(0, 0, 2, 4, RED);
    check(s_device->SetRenderTarget(0, back.Get()), D3D_OK);

    ComPtr<IDirect3DPixelShader9> shader;
    check(s_device->CreatePixelShader(assemble("ps_2_0\ndcl t0.xy\ndcl_2d s0\ntexld r0, t0, s0\nmov oC0, r0").data(), &shader), D3D_OK);
    s_device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    for(const D3DSAMPLERSTATETYPE filter : {D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER})
        s_device->SetSamplerState(0, filter, D3DTEXF_LINEAR);

    const std::pair<IDirect3DTexture9*, IDirect3DPixelShader9*> draws[] = {{drawn.Get(), nullptr}, {drawn.Get(), shader.Get()}, {loaded.Get(), nullptr}};
    for(const auto& [texture, pixelShader] : draws) {
        s_device->SetTexture(0, texture);
        s_device->SetPixelShader(pixelShader);

        // some games move the corners by a half and others the coordinates
        for(const float move : {0.0f, 0.5f}) {
            const float x = move - 0.5f, u = move / 4;

            const std::array<Vertex, 4> corners = {{
                {x, x, 0, 1, WHITE, 0, u, u},
                {x + 2, x, 0, 1, WHITE, 0, u + 0.5f, u},
                {x + 2, x + 4, 0, 1, WHITE, 0, u + 0.5f, u + 1},
                {x, x + 4, 0, 1, WHITE, 0, u, u + 1},
            }};

            clear(BLUE);
            check(s_device->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, 2, corners.data(), sizeof(Vertex)), D3D_OK);
            checkPixel(0, 0, RED);
            checkPixel(1, 3, RED);
            checkPixel(2, 3, BLUE);
            checkPixel(1, 4, BLUE);
        }
    }

    for(const D3DSAMPLERSTATETYPE filter : {D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER})
        s_device->SetSamplerState(0, filter, D3DTEXF_POINT);

    s_device->SetTexture(0, nullptr);
    s_device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
}

static void testStateBlock()
{
    ComPtr<IDirect3DStateBlock9> recorded, everything;
    s_device->SetRenderState(D3DRS_AMBIENT, 1);
    check(s_device->CreateStateBlock(D3DSBT_ALL, &everything), D3D_OK);
    check(s_device->BeginStateBlock(), D3D_OK);
    s_device->SetRenderState(D3DRS_AMBIENT, 2);
    check(s_device->EndStateBlock(&recorded), D3D_OK);

    // recording does not change the state itself
    DWORD value = 0;
    s_device->GetRenderState(D3DRS_AMBIENT, &value);
    check(value, 1);
    check(recorded->Apply(), D3D_OK);
    s_device->GetRenderState(D3DRS_AMBIENT, &value);
    check(value, 2);

    // a block recorded without a declaration leaves the current one alone
    s_device->SetVertexDeclaration(nullptr);
    check(s_device->CreateStateBlock(D3DSBT_ALL, &recorded), D3D_OK);
    s_device->SetFVF(Vertex::FVF);
    check(recorded->Apply(), D3D_OK);
    s_device->GetFVF(&value);
    check(value, Vertex::FVF);

    // a block with everything also takes a matrix back which was not set yet
    D3DMATRIX matrix = {};
    s_device->SetTransform(D3DTS_TEXTURE5, &matrix);
    check(everything->Apply(), D3D_OK);
    s_device->GetRenderState(D3DRS_AMBIENT, &value);
    check(value, 1);
    s_device->GetTransform(D3DTS_TEXTURE5, &matrix);
    check(matrix._11, 1.0f);

    // turning a light on leaves the light itself alone
    D3DLIGHT9 light = {.Type = D3DLIGHT_POINT, .Range = 7.0f};
    s_device->SetLight(5, &light);
    s_device->LightEnable(5, FALSE);
    check(s_device->BeginStateBlock(), D3D_OK);
    s_device->LightEnable(5, TRUE);
    check(s_device->EndStateBlock(&recorded), D3D_OK);
    check(recorded->Apply(), D3D_OK);
    BOOL enabled = FALSE;
    s_device->GetLight(5, &light);
    s_device->GetLightEnable(5, &enabled);
    check(light.Range, 7.0f);
    check(enabled != FALSE, true);

    // a light which the device does not have is one which is off
    check(s_device->BeginStateBlock(), D3D_OK);
    s_device->LightEnable(6, TRUE);
    check(s_device->EndStateBlock(&recorded), D3D_OK);
    check(recorded->Capture(), D3D_OK);
    check(recorded->Apply(), D3D_OK);
    enabled = FALSE;
    s_device->GetLightEnable(6, &enabled);
    check(enabled, FALSE);

    // capturing an undefined light replaces its recorded description with the default one
    check(s_device->BeginStateBlock(), D3D_OK);
    s_device->SetLight(7, &light);
    check(s_device->EndStateBlock(&recorded), D3D_OK);
    check(recorded->Capture(), D3D_OK);
    check(recorded->Apply(), D3D_OK);
    check(s_device->GetLight(7, &light), D3D_OK);
    check(light.Type, D3DLIGHT_DIRECTIONAL);

    // even a complete block leaves lights created after it alone
    check(everything->Apply(), D3D_OK);
    check(s_device->GetLightEnable(5, &enabled), D3D_OK);
    check(enabled != FALSE, true);
    check(everything->Capture(), D3D_OK);
    s_device->LightEnable(5, FALSE);
    check(everything->Apply(), D3D_OK);
    check(s_device->GetLightEnable(5, &enabled), D3D_OK);
    check(enabled, FALSE);
}

static void testSecondDevice(IDirect3D9* direct3D, D3DPRESENT_PARAMETERS parameters)
{
    // the devices do not disturb each other, although the graphics card is the same
    ComPtr<IDirect3DDevice9> other;
    checkPrecision(true, [&] { check(direct3D->CreateDevice(0, D3DDEVTYPE_HAL, parameters.hDeviceWindow, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters, &other), D3D_OK); });
    checkPrecision(true, [&] { check(other->Reset(&parameters), D3D_OK); });
    clear();
    drawRectangle(0, 0, 4, 4, RED);
    check(other->Clear(0, nullptr, D3DCLEAR_TARGET, WHITE, 1.0f, 0), D3D_OK);
    drawRectangle(2, 0, 6, 4, GREEN);
    checkPixel(1, 1, RED);
    checkPixel(5, 1, GREEN);
    checkPixel(7, 1, BLACK);

    // software processing also cuts transformed vertices at the end of the depth range while the depth test is on
    const ComPtr<IDirect3DDevice9> first = s_device;
    const ComPtr<IDirect3DSurface9> firstCopy = s_copy;
    checkPrecision(false, [&] { check(direct3D->CreateDevice(0, D3DDEVTYPE_HAL, parameters.hDeviceWindow, D3DCREATE_SOFTWARE_VERTEXPROCESSING | D3DCREATE_FPU_PRESERVE, &parameters, &s_device), D3D_OK); });
    check(s_device->CreateOffscreenPlainSurface(64, 64, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &s_copy, nullptr), D3D_OK);
    check(s_device->BeginScene(), D3D_OK);
    clear();
    drawRectangle(0, 0, 4, 4, RED, 0, 1.5f);
    checkPixel(1, 1, BLACK);
    s_device->SetRenderState(D3DRS_ZENABLE, FALSE);
    drawRectangle(0, 0, 4, 4, RED, 0, 1.5f);
    checkPixel(1, 1, RED);
    check(s_device->EndScene(), D3D_OK);
    s_copy = firstCopy;
    s_device = first;
}

static void testThreads()
{
    // the renderers of Windows for films refuse a device without this interface
    constexpr GUID VIDEO_DEVICE = {0x694036ac, 0x542a, 0x4a3a, {0x9a, 0x32, 0x53, 0xbc, 0x20, 0x00, 0x2c, 0x1b}};
    ComPtr<IUnknown> videoDevice;
    check(s_device->QueryInterface(VIDEO_DEVICE, &videoDevice), S_OK);

    // they copy their images with another thread while the one of the game draws
    ComPtr<IDirect3DSurface9> from, to, back;
    check(s_device->CreateRenderTarget(16, 16, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &from, nullptr), D3D_OK);
    check(s_device->CreateRenderTarget(16, 16, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &to, nullptr), D3D_OK);
    check(s_device->GetRenderTarget(0, &back), D3D_OK);

    std::thread film([&] {
        for(D3DCOLOR i = 0; i < 100; i++) {
            s_device->ColorFill(from.Get(), nullptr, BLACK | i);
            s_device->StretchRect(from.Get(), nullptr, to.Get(), nullptr, D3DTEXF_POINT);
        }
    });

    for(uint i = 0; i < 100; i++) {
        clear(GREEN);
        drawRectangle(0, 0, 4, 4, RED);
        checkPixel(1, 1, RED);
        checkPixel(20, 20, GREEN);
    }

    film.join();
    check(s_device->StretchRect(to.Get(), nullptr, back.Get(), nullptr, D3DTEXF_POINT), D3D_OK);
    checkPixel(32, 32, BLACK | 99);

    // the game can draw something which another thread has not finished yet, the rest arrives after the lock
    const D3DCOLOR pixels[] = {RED, RED, RED, RED};
    const auto texture = createTexture(D3DFMT_A8R8G8B8, 2, pixels, 4);
    s_device->SetTexture(0, texture.Get());
    s_device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    D3DLOCKED_RECT locked;
    check(texture->LockRect(0, &locked, nullptr, 0), D3D_OK);
    drawRectangle(0, 0, 8, 8, WHITE);
    static_cast<D3DCOLOR*>(locked.pBits)[0] = BLUE;
    check(texture->UnlockRect(0), D3D_OK);
    drawRectangle(0, 0, 8, 8, WHITE);
    checkPixel(1, 1, BLUE);
    checkPixel(6, 6, RED);
    s_device->SetTexture(0, nullptr);
    s_device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);

    ComPtr<IDirect3DVertexBuffer9> buffer;
    Vertex* vertices = nullptr;
    check(s_device->CreateVertexBuffer(3 * sizeof(Vertex), 0, Vertex::FVF, D3DPOOL_MANAGED, &buffer, nullptr), D3D_OK);
    check(buffer->Lock(0, 0, reinterpret_cast<void**>(&vertices), 0), D3D_OK);
    std::fill_n(vertices, 3, Vertex{0.0f, 0.0f, 0.0f, 1.0f, GREEN, 0, 0.0f, 0.0f});
    check(s_device->SetStreamSource(0, buffer.Get(), 0, sizeof(Vertex)), D3D_OK);
    check(s_device->SetFVF(Vertex::FVF), D3D_OK);
    check(s_device->DrawPrimitive(D3DPT_TRIANGLELIST, 0, 1), D3D_OK);
    vertices[1].x = vertices[2].y = 32.0f;
    check(buffer->Unlock(), D3D_OK);
    check(s_device->DrawPrimitive(D3DPT_TRIANGLELIST, 0, 1), D3D_OK);
    checkPixel(10, 10, GREEN);
}

static void testStreaming()
{
    // a game fills its buffers piece by piece and locks the whole of them for each one
    static constexpr uint COUNT = 3;
    ComPtr<IDirect3DVertexBuffer9> vertices;
    ComPtr<IDirect3DIndexBuffer9> indices;
    check(s_device->CreateVertexBuffer(COUNT * 4 * sizeof(Vertex), D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY, Vertex::FVF, D3DPOOL_DEFAULT, &vertices, nullptr), D3D_OK);
    check(s_device->CreateIndexBuffer(COUNT * 6 * sizeof(uint16), D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_DEFAULT, &indices, nullptr), D3D_OK);

    s_device->SetFVF(Vertex::FVF);
    s_device->SetStreamSource(0, vertices.Get(), 0, sizeof(Vertex));
    s_device->SetIndices(indices.Get());
    for(const bool indexed : {false, true}) {
        const D3DCOLOR color = indexed ? GREEN : RED;
        clear();
        for(uint i = 0; i < COUNT; i++) {
            const DWORD flags = i ? D3DLOCK_NOOVERWRITE : D3DLOCK_DISCARD;
            void* data = nullptr;
            check(vertices->Lock(0, 0, &data, flags), D3D_OK);
            for(uint j = 0; j < 4; j++)
                static_cast<Vertex*>(data)[i * 4 + j] = {i * 8 + (j & 1) * 4 - 0.5f, (j >> 1) * 4 - 0.5f, 0, 1, color};

            check(vertices->Unlock(), D3D_OK);
            check(indices->Lock(0, 0, &data, flags), D3D_OK);
            for(uint j = 0; j < 6; j++)
                static_cast<uint16*>(data)[i * 6 + j] = static_cast<uint16>(i * 4 + (j < 3 ? j : 6 - j));

            check(indices->Unlock(), D3D_OK);
            check(indexed ? s_device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, COUNT * 4, i * 6, 2) : s_device->DrawPrimitive(D3DPT_TRIANGLESTRIP, i * 4, 2), D3D_OK);
        }

        for(uint i = 0; i < COUNT; i++)
            checkPixel(i * 8 + 1, 2, color);
    }

    // everything is there when a call uses all pieces
    clear();
    check(s_device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, COUNT * 4, 0, COUNT * 2), D3D_OK);
    for(uint i = 0; i < COUNT; i++)
        checkPixel(i * 8 + 1, 2, GREEN);

    s_device->SetIndices(nullptr);

    // a draw from the memory of the game takes the buffer away, but not the number of instances
    s_device->SetStreamSourceFreq(0, D3DSTREAMSOURCE_INDEXEDDATA | 2);
    drawRectangle(0, 0, 4, 4, RED);
    UINT frequency = 0;
    s_device->GetStreamSourceFreq(0, &frequency);
    check(frequency, D3DSTREAMSOURCE_INDEXEDDATA | 2);
    s_device->SetStreamSourceFreq(0, 1);
}

static void testNothing()
{
    // some games draw without a single primitive, also before everything else
    const Vertex vertex = {};
    const uint16 index = 0;
    check(s_device->SetFVF(Vertex::FVF), D3D_OK);
    s_device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 0, &vertex, sizeof(Vertex));
    s_device->DrawIndexedPrimitiveUP(D3DPT_TRIANGLEFAN, 0, 0, 0, &index, D3DFMT_INDEX16, &vertex, sizeof(Vertex));
}

// the image of a full screen covers an empty window of the game which is as large as itself, but no dialog,
// the desktop of this thread is one of its own which nobody sees
static void testFullscreen(IDirect3D9* direct3D)
{
    check(hideDesktop(), true);
    const auto createWindow = [](LONG width, LONG height, HWND owner) { return CreateWindowExW(0, L"Test", L"Test", WS_POPUP | WS_VISIBLE, 0, 0, width, height, owner, nullptr, nullptr, nullptr); };
    const HWND window = createWindow(640, 480, nullptr);

    D3DPRESENT_PARAMETERS parameters = {
        .BackBufferWidth = 640,
        .BackBufferHeight = 480,
        .BackBufferFormat = D3DFMT_X8R8G8B8,
        .BackBufferCount = 1,
        .SwapEffect = D3DSWAPEFFECT_DISCARD,
        .hDeviceWindow = window,
        .Windowed = FALSE,
    };

    ComPtr<IDirect3DDevice9> fullscreen;
    check(direct3D->CreateDevice(0, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters, &fullscreen), D3D_OK);

    const auto isVisible = [&](HWND front) {
        check(fullscreen->Present(nullptr, nullptr, nullptr, nullptr), D3D_OK);
        for(MSG message; PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE);)
            DispatchMessageW(&message);

        const BOOL result = IsWindowVisible(front);
        DestroyWindow(front);
        return result;
    };

    check(isVisible(createWindow(640, 480, window)), FALSE);
    check(isVisible(createWindow(300, 200, window)), TRUE);
    const HWND dialog = createWindow(640, 480, window);
    CreateWindowExW(0, L"Button", L"OK", WS_CHILD | WS_VISIBLE, 10, 10, 100, 30, dialog, nullptr, nullptr, nullptr);
    check(isVisible(dialog), TRUE);
}

int main(int argc, char** argv)
{
    const HWND window = setUp(argc, argv);
    ComPtr<IDirect3D9> direct3D;
    direct3D.Attach(Direct3DCreate9(D3D_SDK_VERSION));
    for(const char* const name : {"DebugSetLevel", "DebugSetMute", "Direct3DShaderValidatorCreate9"})
        check(GetProcAddress(GetModuleHandleA("d3d9.dll"), name) != nullptr, true);

    D3DPRESENT_PARAMETERS parameters = {
        .BackBufferWidth = 64,
        .BackBufferHeight = 64,
        .BackBufferFormat = D3DFMT_A8R8G8B8,
        .BackBufferCount = 1,
        .SwapEffect = D3DSWAPEFFECT_COPY,
        .hDeviceWindow = window,
        .Windowed = TRUE,
        .EnableAutoDepthStencil = TRUE,
        .AutoDepthStencilFormat = D3DFMT_D24S8,
    };

    check(direct3D->CheckDeviceFormat(0, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8, D3DUSAGE_AUTOGENMIPMAP, D3DRTYPE_TEXTURE, D3DFMT_A8R8G8B8), D3D_OK);
    check(direct3D->CheckDeviceFormat(0, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8, D3DUSAGE_AUTOGENMIPMAP, D3DRTYPE_VOLUMETEXTURE, D3DFMT_A8R8G8B8), D3DERR_INVALIDCALL);
    for(const D3DFORMAT format : {D3DFMT_R8G8B8, D3DFMT_R3G3B2, D3DFMT_A8R3G3B2, D3DFMT_X4R4G4B4})
        check(direct3D->CheckDeviceFormat(0, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8, 0, D3DRTYPE_TEXTURE, format), D3DERR_NOTAVAILABLE);

    check(direct3D->CreateDevice(0, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_MULTITHREADED, &parameters, &s_device), D3D_OK);

    // only the question for these formats is answered with no, a game which does not ask can still have them
    for(const D3DFORMAT format : {D3DFMT_R8G8B8, D3DFMT_R3G3B2, D3DFMT_A8R3G3B2, D3DFMT_X4R4G4B4}) {
        ComPtr<IDirect3DTexture9> texture;
        check(s_device->CreateTexture(4, 4, 1, 0, format, D3DPOOL_SCRATCH, &texture, nullptr), D3D_OK);
    }

    check(s_device->CreateOffscreenPlainSurface(64, 64, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &s_copy, nullptr), D3D_OK);
    s_device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
    s_device->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    s_device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);

    check(s_device->BeginScene(), D3D_OK);
    testNothing();
    testRasterization();
    testFormats();
    testStages();
    testRenderStates();
    testQueries();
    testFog();
    testTransform();
    testShaders();
    testSurfaces();
    testMipmaps();
    testPictures();

    // drivers have added a format whose depth a game can read, the ordinary ones compare it instead
    testDepthTexture(direct3D.Get(), static_cast<D3DFORMAT>(MAKEFOURCC('I', 'N', 'T', 'Z')), 0x40, 0x70);
    testDepthTexture(direct3D.Get(), D3DFMT_D24S8, 0, 0x40);
    testStateBlock();
    testSecondDevice(direct3D.Get(), parameters);
    testStreaming();
    testThreads();

    // a part of the image fills the window
    clear(RED);
    drawRectangle(0, 0, 16, 16, GREEN);
    check(s_device->EndScene(), D3D_OK);
    const RECT part = {0, 0, 32, 32};
    const auto present = [&](uint = 0) { check(s_device->Present(&part, nullptr, nullptr, nullptr), D3D_OK); };
    checkWindowPixel(window, 310, 230, GREEN, present);
    checkWindowPixel(window, 330, 230, RED, present);
    checkLimit(true, present);

    // nothing keeps the device alive when the game has released everything
    s_copy.Reset();
    check(s_device.Reset(), 0);

    // the library of Windows would change the resolution of the monitor
    if(!g_usesSystemLibrary)
        std::thread(testFullscreen, direct3D.Get()).join();

    // the library itself stays when a game unloads it, one which is loaded again would create a device of its own each time
    direct3D.Reset();
    if(!g_usesSystemLibrary) {
        FreeLibrary(GetModuleHandleW(L"d3d9.dll"));
        check(GetModuleHandleW(L"d3d9.dll") != nullptr, true);
    }

    return g_failures;
}
