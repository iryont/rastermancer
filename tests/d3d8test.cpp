/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "shadertest.h"
#include <d3d8/d3d8.h>

#include <array>

using Microsoft::WRL::ComPtr;

IDirect3D8* __stdcall Direct3DCreate8(UINT version);

// pretransformed vertex
struct Vertex
{
    static constexpr DWORD FVF = D3DFVF_XYZRHW | D3DFVF_DIFFUSE;

    float x, y, z, rhw;
    D3DCOLOR color;
};

constexpr D3DCOLOR RED = 0xffff0000, GREEN = 0xff00ff00, BLUE = 0xff0000ff, BLACK = 0xff000000;

static ComPtr<IDirect3DDevice8> s_device;
static ComPtr<IDirect3DSurface8> s_back, s_copy;

static D3DCOLOR getPixel(IDirect3DSurface8* surface, uint x, uint y)
{
    D3DLOCKED_RECT locked;
    check(surface->LockRect(&locked, nullptr, D3DLOCK_READONLY), D3D_OK);
    const D3DCOLOR color = *reinterpret_cast<const D3DCOLOR*>(static_cast<const uint8*>(locked.pBits) + y * locked.Pitch + x * 4);
    check(surface->UnlockRect(), D3D_OK);
    return color | 0xff000000;
}

static D3DCOLOR getPixel(uint x, uint y)
{
    check(s_device->CopyRects(s_back.Get(), nullptr, 0, s_copy.Get(), nullptr), D3D_OK);
    return getPixel(s_copy.Get(), x, y);
}

static void clear(D3DCOLOR color = BLACK)
{
    check(s_device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, color, 1.0f, 0), D3D_OK);
}

static void drawRectangle(float left, float top, float right, float bottom, D3DCOLOR color, float z = 0.0f)
{
    const std::array<Vertex, 4> corners = {{
        {left - 0.5f, top - 0.5f, z, 1.0f, color},
        {right - 0.5f, top - 0.5f, z, 1.0f, color},
        {left - 0.5f, bottom - 0.5f, z, 1.0f, color},
        {right - 0.5f, bottom - 0.5f, z, 1.0f, color},
    }};

    check(s_device->SetVertexShader(Vertex::FVF), D3D_OK);
    check(s_device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, corners.data(), sizeof(Vertex)), D3D_OK);
}

static void testInformation(IDirect3D8* direct3D)
{
    // the capabilities start like those of Direct3D 9, some of their bits only exist here
    D3DCAPS9 caps = {};
    check(direct3D->GetDeviceCaps(0, D3DDEVTYPE_HAL, reinterpret_cast<D3DCAPS8*>(&caps)), D3D_OK);
    check(caps.Caps2 & D3DCAPS2_CANRENDERWINDOWED, D3DCAPS2_CANRENDERWINDOWED);
    check(caps.RasterCaps & D3DPRASTERCAPS_ZBIAS, D3DPRASTERCAPS_ZBIAS);
    check(caps.VertexShaderVersion, D3DVS_VERSION(1, 1));
    check(caps.PixelShaderVersion, D3DPS_VERSION(1, 4));
    check(caps.DevCaps2, 0);

    struct
    {
        D3DADAPTER_IDENTIFIER8 identifier;
        DWORD guard;
    } adapter = {{}, 0x12345678};

    check(sizeof(adapter.identifier), 1068);

    // some games ask while one of their own libraries still loads, where Windows holds this lock and does not allow to open the graphics card,
    // the library of Windows would wait for another thread forever
    const HMODULE system = GetModuleHandleW(L"ntdll.dll");
    const auto lockLoader = reinterpret_cast<LONG(__stdcall*)(ULONG, ULONG*, ULONG_PTR*)>(GetProcAddress(system, "LdrLockLoaderLock"));
    const auto unlockLoader = reinterpret_cast<LONG(__stdcall*)(ULONG, ULONG_PTR)>(GetProcAddress(system, "LdrUnlockLoaderLock"));

    ULONG_PTR cookie = 0;
    if(!g_usesSystemLibrary)
        lockLoader(0, nullptr, &cookie);

    check(direct3D->GetAdapterIdentifier(0, 0, &adapter.identifier), D3D_OK);
    if(!g_usesSystemLibrary)
        unlockLoader(0, cookie);

    check(adapter.guard, 0x12345678);
    check(std::string(adapter.identifier.description) != "", true);
    check(adapter.identifier.vendorId != 0, true);

    D3DDISPLAYMODE mode;
    check(direct3D->EnumAdapterModes(0, 0, &mode), D3D_OK);
    check(mode.Width, 640);
    check(mode.Format, D3DFMT_X8R8G8B8);
    check(direct3D->EnumAdapterModes(0, direct3D->GetAdapterModeCount(0) - 1, &mode), D3D_OK);
    check(direct3D->EnumAdapterModes(0, direct3D->GetAdapterModeCount(0), &mode), D3DERR_INVALIDCALL);
}

static void testStates()
{
    // many games never set a texture, their colors arrive with the states of the beginning
    clear(BLUE);
    drawRectangle(0, 0, 4, 4, RED, 0.5f);
    check(getPixel(1, 1), RED);
    check(getPixel(5, 1), BLUE);

    // the bias brings a surface a little closer
    drawRectangle(0, 0, 4, 4, GREEN, 0.500001f);
    check(getPixel(1, 1), RED);
    s_device->SetRenderState(D3DRS_ZBIAS, 16);
    drawRectangle(0, 0, 4, 4, GREEN, 0.500001f);
    check(getPixel(1, 1), GREEN);
    DWORD value = 0;
    s_device->GetRenderState(D3DRS_ZBIAS, &value);
    check(value, 16);
    s_device->SetRenderState(D3DRS_ZBIAS, 0);

    // the samplers are a part of the stages
    s_device->SetTextureStageState(1, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
    s_device->GetTextureStageState(1, D3DTSS_ADDRESSW, &value);
    check(value, D3DTADDRESS_CLAMP);
    s_device->GetTextureStageState(1, D3DTSS_ADDRESSU, &value);
    check(value, D3DTADDRESS_WRAP);

    DWORD block = 0;
    s_device->SetRenderState(D3DRS_AMBIENT, 1);
    check(s_device->CreateStateBlock(D3DSBT_ALL, &block), D3D_OK);
    s_device->SetRenderState(D3DRS_AMBIENT, 2);
    check(s_device->ApplyStateBlock(block), D3D_OK);
    s_device->GetRenderState(D3DRS_AMBIENT, &value);
    check(value, 1);
    check(s_device->DeleteStateBlock(block), D3D_OK);
}

static void testSurfaces()
{
    // a texture stays the same object and shares its references with its levels
    ComPtr<IDirect3DTexture8> texture, container;
    ComPtr<IDirect3DSurface8> level, again;
    ComPtr<IDirect3DBaseTexture8> bound;
    check(s_device->CreateTexture(16, 8, 0, 0, D3DFMT_DXT1, D3DPOOL_MANAGED, &texture), D3D_OK);
    check(texture->GetSurfaceLevel(1, &level), D3D_OK);
    check(texture->GetSurfaceLevel(1, &again), D3D_OK);
    check(level == again, true);
    check(level->GetContainer(__uuidof(IDirect3DTexture8), &container), D3D_OK);
    check(container == texture, true);
    check(s_device->SetTexture(0, texture.Get()), D3D_OK);
    check(s_device->GetTexture(0, &bound), D3D_OK);
    check(bound.Get() == texture.Get(), true);
    check(s_device->SetTexture(0, nullptr), D3D_OK);
    D3DSURFACE_DESC8 desc;
    check(level->GetDesc(&desc), D3D_OK);
    check(desc.width, 8);
    check(desc.size, 16);
    bound.Reset();
    container.Reset();
    level.Reset();
    again.Reset();
    check(texture.Reset(), 0);

    // parts of a surface keep their places unless the game tells others
    ComPtr<IDirect3DSurface8> image;
    clear();
    drawRectangle(1, 1, 3, 3, RED);
    check(s_device->CreateImageSurface(8, 8, D3DFMT_X8R8G8B8, &image), D3D_OK);
    const RECT part = {1, 1, 3, 3};
    const POINT position = {5, 0};
    check(s_device->CopyRects(s_back.Get(), &part, 1, image.Get(), nullptr), D3D_OK);
    check(s_device->CopyRects(s_back.Get(), &part, 1, image.Get(), &position), D3D_OK);
    check(getPixel(image.Get(), 1, 1), RED);
    check(getPixel(image.Get(), 6, 1), RED);
    check(getPixel(image.Get(), 4, 1), BLACK);

    // a copy from memory lands on what the graphics card has drawn
    check(s_device->CopyRects(image.Get(), &part, 1, s_back.Get(), &position), D3D_OK);
    check(getPixel(6, 1), RED);
    check(getPixel(4, 1), BLACK);

    // a new target or depth buffer lets the viewport start over
    ComPtr<IDirect3DSurface8> depth;
    check(s_device->GetDepthStencilSurface(&depth), D3D_OK);
    D3DVIEWPORT9 viewport = {1, 2, 3, 4, 0.0f, 1.0f};
    s_device->SetViewport(&viewport);
    check(s_device->SetRenderTarget(nullptr, depth.Get()), D3D_OK);
    s_device->GetViewport(&viewport);
    check(viewport.Width, 64);
}

static void testShaders()
{
    // position, 4 bytes which nobody reads and a color, the declaration also sets the constant 2
    struct Corner
    {
        float x, y, z;
        float unused;
        D3DCOLOR color;
    };

    static constexpr DWORD DECLARATION[] = {0x20000000, 0x40020000, 0x50010000, 0x40040005, 0x82000002, 0x3f800000, 0x3f800000, 0, 0x3f800000, 0xffffffff};
    std::vector<DWORD> function = assemble("vs_1_1\ndcl_position v0\ndcl_color v5\nadd oPos, v0, c0\nmul oD0, v5, c2");

    // the functions of this version do not contain the declarations, which take three numbers each
    function.erase(function.begin() + 1, function.begin() + 7);

    DWORD vertexShader = 0, pixelShader = 0, handle = 0;
    check(s_device->CreateVertexShader(DECLARATION, function.data(), &vertexShader, 0), D3D_OK);
    check(vertexShader & 1, 1);
    check(s_device->CreatePixelShader(assemble("ps_1_1\nadd r0, v0, c0").data(), &pixelShader), D3D_OK);
    check(pixelShader != 0, true);
    DWORD size = 0;
    check(s_device->GetVertexShaderFunction(vertexShader, nullptr, &size), D3D_OK);
    check(size, static_cast<DWORD>(function.size() * sizeof(DWORD)));
    check(s_device->GetVertexShaderDeclaration(vertexShader, nullptr, &size), D3D_OK);
    check(size, sizeof(DECLARATION));

    // the indices count from the second square on, which has another color
    const std::array<Corner, 8> corners = {{
        {},
        {},
        {},
        {},
        {-1, 1, 0, 0, 0xffff80ff},
        {1, 1, 0, 0, 0xffff80ff},
        {-1, -1, 0, 0, 0xffff80ff},
        {1, -1, 0, 0, 0xffff80ff},
    }};

    const std::array<uint16, 6> list = {0, 1, 2, 2, 1, 3};
    ComPtr<IDirect3DVertexBuffer8> vertices;
    ComPtr<IDirect3DIndexBuffer8> indices;
    BYTE* data = nullptr;
    check(s_device->CreateVertexBuffer(sizeof(corners), 0, 0, D3DPOOL_MANAGED, &vertices), D3D_OK);
    check(vertices->Lock(0, 0, &data, 0), D3D_OK);
    std::memcpy(data, corners.data(), sizeof(corners));
    check(vertices->Unlock(), D3D_OK);
    check(s_device->CreateIndexBuffer(sizeof(list), 0, D3DFMT_INDEX16, D3DPOOL_MANAGED, &indices), D3D_OK);
    check(indices->Lock(0, 0, &data, 0), D3D_OK);
    std::memcpy(data, list.data(), sizeof(list));
    check(indices->Unlock(), D3D_OK);

    const std::array<float, 4> offset = {1.0f, 0.0f, 0.0f, 0.0f};
    const std::array<float, 4> blue = {0.0f, 0.0f, 1.0f, 0.0f};
    s_device->SetVertexShaderConstant(0, offset.data(), 1);
    s_device->SetPixelShaderConstant(0, blue.data(), 1);
    check(s_device->SetVertexShader(vertexShader), D3D_OK);
    check(s_device->SetPixelShader(pixelShader), D3D_OK);
    check(s_device->SetStreamSource(0, vertices.Get(), sizeof(Corner)), D3D_OK);
    check(s_device->SetIndices(indices.Get(), 4), D3D_OK);
    clear();
    check(s_device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 4, 0, 2), D3D_OK);
    check(getPixel(48, 32), 0xffff80ff);
    check(getPixel(16, 32), BLACK);
    s_device->GetVertexShader(&handle);
    check(handle, vertexShader);
    s_device->GetPixelShader(&handle);
    check(handle, pixelShader);

    // the number which is added to the indices belongs to the state
    DWORD block = 0;
    ComPtr<IDirect3DIndexBuffer8> bound;
    UINT base = 0;
    check(s_device->CreateStateBlock(D3DSBT_ALL, &block), D3D_OK);
    check(s_device->SetIndices(nullptr, 0), D3D_OK);
    check(s_device->ApplyStateBlock(block), D3D_OK);
    check(s_device->GetIndices(&bound, &base), D3D_OK);
    check(bound == indices, true);
    check(base, 4);
    check(s_device->DeleteStateBlock(block), D3D_OK);

    // an indexed draw from the memory of the game clears both parts of the index state
    check(s_device->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, 4, 2, list.data(), D3DFMT_INDEX16, corners.data() + 4, sizeof(Corner)), D3D_OK);
    check(s_device->GetIndices(&bound, &base), D3D_OK);
    check(bound == nullptr, true);
    check(base, 0);

    check(s_device->SetPixelShader(0), D3D_OK);
    check(s_device->SetVertexShader(0), D3D_OK);
    s_device->GetVertexShader(&handle);
    check(handle, 0);
    check(s_device->SetVertexShader(D3DFVF_XYZ), D3D_OK);
    s_device->GetVertexShader(&handle);
    check(handle, D3DFVF_XYZ);
    s_device->SetStreamSource(0, nullptr, 0);
    s_device->SetIndices(nullptr, 0);
    check(s_device->DeletePixelShader(pixelShader), D3D_OK);
    check(s_device->DeleteVertexShader(vertexShader), D3D_OK);
}

int main(int argc, char** argv)
{
    const HWND window = setUp(argc, argv);
    ComPtr<IDirect3D8> direct3D;
    direct3D.Attach(Direct3DCreate8(220));
    testInformation(direct3D.Get());

    // a game which leaves the number of back buffers open gets to know it
    D3DPRESENT_PARAMETERS8 parameters = {
        .width = 64,
        .height = 64,
        .format = D3DFMT_X8R8G8B8,
        .swapEffect = D3DSWAPEFFECT_COPY,
        .window = window,
        .windowed = TRUE,
        .enableDepth = TRUE,
        .depthFormat = D3DFMT_D24S8,
    };

    checkPrecision(true, [&] { check(direct3D->CreateDevice(0, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters, &s_device), D3D_OK); });
    check(parameters.count, 1);
    check(s_device->GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &s_back), D3D_OK);
    check(s_device->CreateImageSurface(64, 64, D3DFMT_X8R8G8B8, &s_copy), D3D_OK);
    s_device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    s_device->SetRenderState(D3DRS_LIGHTING, FALSE);

    check(s_device->BeginScene(), D3D_OK);
    testStates();
    testSurfaces();
    testShaders();
    clear(GREEN);
    check(s_device->EndScene(), D3D_OK);
    const auto present = [](uint = 0) { check(s_device->Present(nullptr, nullptr, nullptr, nullptr), D3D_OK); };
    checkWindowPixel(window, 320, 240, GREEN, present);
    checkLimit(true, present);

    // nothing keeps the device alive when the game has released everything
    s_back.Reset();
    s_copy.Reset();
    check(s_device.Reset(), 0);
    check(direct3D.Reset(), 0);
    return g_failures;
}
