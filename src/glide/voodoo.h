/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef VOODOO_H
#define VOODOO_H

#include "glidestate.h"
#include "texturememory.h"
#include <core/screen.h>

#include <type_traits>
#include <vector>

enum FrameBuffer : uint8
{
    GR_BUFFER_FRONTBUFFER = 0,
    GR_BUFFER_BACKBUFFER = 1,
    GR_BUFFER_AUXBUFFER = 2,
    GR_BUFFER_DEPTHBUFFER = 3,
};

enum Origin : uint8
{
    GR_ORIGIN_UPPER_LEFT = 0,
    GR_ORIGIN_LOWER_LEFT = 1,
};

enum BlendFactor : uint8
{
    GR_BLEND_ZERO = 0x0,
    GR_BLEND_DST_COLOR = 0x2,
    GR_BLEND_ONE = 0x4,
    GR_BLEND_ALPHA_SATURATE = 0xf, // for the source
    GR_BLEND_PREFOG_COLOR = 0xf, // for the destination
};

enum CullMode : uint8
{
    GR_CULL_DISABLE = 0,
    GR_CULL_NEGATIVE = 1,
    GR_CULL_POSITIVE = 2,
};

enum LockType : uint8
{
    GR_LFB_READ_ONLY = 0,
    GR_LFB_WRITE_ONLY = 1,
    GR_LFB_NOIDLE = 0x10,
};

enum LockFormat : uint8
{
    GR_LFBWRITEMODE_565 = 0x0,
    GR_LFBWRITEMODE_1555 = 0x2,
    GR_LFBWRITEMODE_888 = 0x4,
    GR_LFBWRITEMODE_8888 = 0x5,
    GR_LFBWRITEMODE_565_DEPTH = 0xc, // this one and all above have a depth
    GR_LFBWRITEMODE_ZA16 = 0xf,
    GR_LFBWRITEMODE_ANY = 0xff,
};

enum ColorFormat : uint8
{
    GR_COLORFORMAT_ARGB = 0,
    GR_COLORFORMAT_ABGR = 1,
    GR_COLORFORMAT_RGBA = 2,
    GR_COLORFORMAT_BGRA = 3,
};

// tells a game where its locked pixels are
struct GrLfbInfo
{
    int size;
    void* data;
    uint32 stride;
    uint32 format;
    uint32 origin;
};

// corner of a triangle in pixels of the game, the values of the units are divided by w
struct Vertex
{
    struct Unit
    {
        float s, t, oow;
    };

    float x, y;
    float z, oow;
    float red, green, blue, alpha;
    Unit units[2];
    float fog;
};

struct SamplerState
{
    uint8 clampS = 1, clampT = 1;
    uint8 minFilter = 0, magFilter = 0;
    bool mipmaps = false;
    bool blendLevels = false;
};

// everything which a game can save and restore
struct State
{
    PixelState pixel = {};
    PixelValues values = {};
    TextureSource sources[2];
    SamplerState samplers[2];
    uint8 blend[4] = {GR_BLEND_ONE, GR_BLEND_ZERO, GR_BLEND_ONE, GR_BLEND_ZERO}; // source and destination of the color, then of alpha
    bool colorMask = true;
    bool alphaMask = false;
    bool depthMask = false;
    uint8 depthFunction = GR_CMP_LESS;
    uint8 cullMode = GR_CULL_DISABLE;
    uint8 renderBuffer = GR_BUFFER_BACKBUFFER;
    uint8 origin = GR_ORIGIN_UPPER_LEFT;
    uint8 lockColorFormat = GR_COLORFORMAT_ARGB;
    uint8 lockAlpha = 0xff;
    uint8 colorFormat = GR_COLORFORMAT_ARGB;
    uint16 lockDepth = 0;
    uint16 clip[4] = {}; // left, top, right and bottom
    std::array<float, 3> flatColor = {}; // of surfaces which do not take the colors of their corners
    bool usesFlatColor = false;
    bool stippled = false; // leaves some of the pixels out in a pattern
    uint32 hints = 0;
    int currentMipmaps[2] = {-1, -1}; // what guTexSource of Glide 2 has chosen for each unit
};

// emulates the graphics card, the functions of the libraries change its state and draw with it
class Voodoo
{
public:
    static constexpr uint RESOLUTION_COUNT = 24;
    static constexpr uint REFRESH_RATE_COUNT = 9;
    // revision of the chip with the frame buffer, a Voodoo 2 adds 0x100 to its number
    static constexpr int REVISION = 0x104;

    Voodoo();

    // Glide 3 gives this function to the games as it is
    static void __stdcall getResolution(uint resolution, uint* width, uint* height);

    bool open(HWND window, uint resolution, uint refreshRate, uint colorFormat, uint origin);
    void close();
    void swap(uint interval);
    void clear(uint32 color, uint alpha, uint depth);
    void flush();

    // changes a value of the state, everything which was drawn before keeps the old one
    template<typename T>
    void set(T& field, std::type_identity_t<T> value);
    void setSource(uint unit, const TextureSource& source);
    void setFogTable(const uint8* table);

    void writeTexture(uint unit, const TextureSource& texture, const void* levels);
    void writeTextureLevel(uint unit, const TextureSource& texture, uint lod, const void* data, uint firstRow, uint lastRow);
    void writeTextureTable(uint table, const void* data, int first, int last);

    void drawPoint(const Vertex& a);
    // an extension of Glide 3 lets the first texture run across the line
    void drawLine(const Vertex& a, const Vertex& b, bool crossesTexture = false);
    void drawTriangle(const Vertex& a, const Vertex& b, const Vertex& c);

    bool lock(uint type, uint buffer, uint format, uint origin, bool pixelPipeline, GrLfbInfo* info);
    // fails when the lock belongs to another buffer, a negative number stands for the locked one
    bool unlock(uint type, int buffer = -1);
    bool isLocked(uint access) const { return m_locks[access].active; }
    // draws what the game has written into its locks until now with the state of this moment, some games never release them
    void storeLocks();
    // copies the image into the open locks again after it has changed
    void reloadLocks();
    // reads from the locked pixels or writes into them, as the game can do it itself
    bool copyLocked(uint access, uint x, uint y, uint width, uint height, int stride, uint8* data);
    // the pixels of a color buffer have the order of channels which the color format tells
    bool readRegion(uint buffer, uint x, uint y, uint format, uint colorFormat, uint width, uint height, int stride, uint8* data);
    // leaves out the pixels which are equal to the original ones
    bool writeRegion(uint buffer, uint x, uint y, uint format, uint width, uint height, bool pixelPipeline, int stride, const uint8* data, const uint8* original = nullptr);

    // returns a color which has the order of channels chosen by the game as ARGB
    uint32 toArgb(uint32 color) const;
    State& getState() { return m_state; }
    Screen& getScreen() { return m_screen; }
    uint getWidth() const { return m_width; }
    uint getHeight() const { return m_height; }

private:
    struct Lock
    {
        bool active = false;
        uint buffer, format;
        bool pixelPipeline;
        uint firstRow; // place of the upper row in the data
        int stride; // negative when the data starts with the lower row
        std::vector<uint8> data; // stays for the next lock, like the one below
        std::vector<uint8> original;
    };

    void addVertices(std::initializer_list<Vertex> vertices);
    // the stencil buffer marks pixels between two passes
    void drawVertices(std::span<const Vertex> vertices, D3D11_COMPARISON_FUNC markFunction, D3D11_STENCIL_OP markOperation);
    // draws pixels which the game writes through the pixel pipeline, without an image of their depths all have the constant one
    void drawPixels(uint buffer, uint origin, uint x, uint y, const Image& colors, const Image& depths);
    void bindTarget(uint buffer, uint origin);
    void bindTests(D3D11_COMPARISON_FUNC markFunction, D3D11_STENCIL_OP markOperation);
    void bindTextures();
    // copies the image into the memory which the game sees
    bool loadLock(uint access);
    // changes a bit of the pixels which the game has written into a lock, or of all, so whatever it writes there next counts as new:
    // the same pixel as well as the one from before
    void markKnown(Lock& lock, bool all);
    // makes an image out of pixels with 32 bits
    static Image createPixels(DXGI_FORMAT format, const void* pixels, uint width, uint height);
    // shows what was drawn into a buffer when that is the front one, a game does not swap the buffers for it
    void show(uint buffer);
    // returns the image of a color buffer with one sample per pixel
    const Image& resolve(uint buffer);
    float4 getArea(uint x, uint y, uint width, uint height) const;
    uint8 getWriteMask() const { return (m_state.colorMask ? D3D11_COLOR_WRITE_ENABLE_ALL & ~D3D11_COLOR_WRITE_ENABLE_ALPHA : 0) | (m_state.alphaMask && m_state.depthMask ? D3D11_COLOR_WRITE_ENABLE_ALPHA : 0); }

    Screen m_screen;
    State m_state;
    uint m_width = 0, m_height = 0;
    float2 m_fogTable[64] = {}; // density and increase
    TextureMemory m_memories[2];
    std::vector<Vertex> m_vertices;
    StreamBuffer m_buffer = D3D11_BIND_VERTEX_BUFFER;
    Image m_colors[2]; // front and back
    Image m_resolved;
    Image m_depth;
    Lock m_locks[2] = {}; // for reading and for writing
    bool m_locksCovered = false; // the game has drawn a surface since their pixels were stored or loaded
    ID3D11ShaderResourceView* m_writtenPixels[2] = {}; // take the place of the textures in drawPixels
    ComPtr<ID3D11VertexShader> m_vertexShader;
    ComPtr<ID3D11PixelShader> m_pixelShader;
    ComPtr<ID3D11PixelShader> m_depthPixelShader;
    ComPtr<ID3D11PixelShader> m_stipplePixelShader;
    ComPtr<ID3D11PixelShader> m_writtenPixelShader;
    ComPtr<ID3D11InputLayout> m_layout;
};

template<typename T>
void Voodoo::set(T& field, std::type_identity_t<T> value) {
    if(field == value)
        return;

    flush();
    field = value;
}

extern Voodoo& g_voodoo;

#endif
