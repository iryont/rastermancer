/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "voodoo.h"
#include <core/config.h>
#include <core/pixelformat.h>
#include <core/shadercompiler.h>
#include <core/systemhook.h>
#include <shaders/glidedepthpixel.h>
#include <shaders/glidepixel.h>
#include <shaders/glidestipplepixel.h>
#include <shaders/glidetext.h>
#include <shaders/glidevertex.h>
#include <shaders/glidewrittenpixel.h>

#include <bit>
#include <cmath>

// never destroyed for the same reason as the renderer
Voodoo& g_voodoo = *new Voodoo;
static StateShaders& s_stateShaders = *new StateShaders(GLIDE_TEXT);

// a shader multiplies with this number where it divides by 65535, a depth from here only equals its own one with the same calculation
static constexpr float DEPTH_SCALE = 1.0f / 65535.0f;

static PixelFormat getPixelFormat(uint format, uint colorFormat)
{
    // the formats with a depth have it above the color
    static constexpr PixelFormat FORMATS[16] = {
        {2, 0xf800, 0x07e0, 0x001f}, // GR_LFBWRITEMODE_565
        {2, 0x7c00, 0x03e0, 0x001f}, // GR_LFBWRITEMODE_555
        {2, 0x7c00, 0x03e0, 0x001f, 0x8000}, // GR_LFBWRITEMODE_1555
        {2},
        {4, 0xff0000, 0xff00, 0xff}, // GR_LFBWRITEMODE_888
        {4, 0xff0000, 0xff00, 0xff, 0xff000000}, // GR_LFBWRITEMODE_8888
        {2}, {2}, {2}, {2}, {2}, {2},
        {4, 0xf800, 0x07e0, 0x001f}, // GR_LFBWRITEMODE_565_DEPTH
        {4, 0x7c00, 0x03e0, 0x001f}, // GR_LFBWRITEMODE_555_DEPTH
        {4, 0x7c00, 0x03e0, 0x001f, 0x8000}, // GR_LFBWRITEMODE_1555_DEPTH
        {2}, // GR_LFBWRITEMODE_ZA16
    };

    PixelFormat result = FORMATS[format & 0xf];

    // a format without alpha has unused bits in its place
    const uint bits = result.red > 0xffff ? std::countl_zero(result.red) : std::countl_zero(static_cast<uint16>(result.red));
    if(colorFormat == GR_COLORFORMAT_ABGR || colorFormat == GR_COLORFORMAT_BGRA)
        std::swap(result.red, result.blue);
    if(colorFormat == GR_COLORFORMAT_RGBA || colorFormat == GR_COLORFORMAT_BGRA)
        result = {result.bytes, result.red << bits, result.green << bits, result.blue << bits, result.alpha ? (1u << bits) - 1 : 0};

    return result;
}

Voodoo::Voodoo()
{
    // Windows is just loading the library, so nothing which imports it has started yet,
    // games for Direct3D keep the real clock, because some of them compare it with the time stamps of their input
    systemhook::hookClock();
}

void __stdcall Voodoo::getResolution(uint resolution, uint* width, uint* height)
{
    static constexpr uint16 SIZES[RESOLUTION_COUNT][2] = {{320, 200}, {320, 240}, {400, 256}, {512, 384}, {640, 200}, {640, 350}, {640, 400}, {640, 480}, {800, 600}, {960, 720}, {856, 480}, {512, 256}, {1024, 768}, {1280, 1024}, {1600, 1200}, {400, 300}, {1152, 864}, {1280, 960}, {1600, 1024}, {1792, 1344}, {1856, 1392}, {1920, 1440}, {2048, 1536}, {2048, 2048}};
    if(resolution < RESOLUTION_COUNT) {
        *width = SIZES[resolution][0];
        *height = SIZES[resolution][1];
    }
}

bool Voodoo::open(HWND window, uint resolution, uint refreshRate, uint colorFormat, uint origin)
{
    static constexpr uint8 RATES[REFRESH_RATE_COUNT] = {60, 70, 72, 75, 80, 90, 100, 85, 120};

    if(resolution >= RESOLUTION_COUNT)
        return false;

    close();

    uint width = 0, height = 0;
    getResolution(resolution, &width, &height);
    if(!m_screen.open(window ? window : GetActiveWindow(), width, height, refreshRate < REFRESH_RATE_COUNT ? RATES[refreshRate] : 60, true))
        return false;

    // the drivers of the Voodoo 2 and all later cards start with this gamma, a game can set another one
    m_screen.setGamma([](uint, uint level) { return std::pow(level / 255.0f, 1.0f / 1.3f); });
    m_width = width;
    m_height = height;

    m_state = {
        .origin = static_cast<uint8>(origin),
        .colorFormat = static_cast<uint8>(colorFormat),
        .clip = {0, 0, static_cast<uint16>(width), static_cast<uint16>(height)},
    };

    m_state.pixel.colorFunction = m_state.pixel.alphaFunction = GR_COMBINE_FUNCTION_SCALE_OTHER;
    m_state.pixel.colorFactor = m_state.pixel.alphaFactor = GR_COMBINE_FACTOR_ONE;
    m_state.pixel.alphaLocal = GR_COMBINE_LOCAL_CONSTANT;
    m_state.pixel.alphaOther = GR_COMBINE_OTHER_CONSTANT;
    m_state.pixel.alphaTestFunction = GR_CMP_ALWAYS;
    m_state.values.constantColor = 0xffffffff;
    m_state.values.stipplePattern = 0xffffffff;

    for(auto& unit : m_state.values.units) {
        unit.scaleS = unit.scaleT = 1.0f / 256.0f;
        unit.detailScale = 2.0f / 255.0f;
        unit.detailMax = 1.0f;
    }

    const uint scale = m_screen.getScale();
    CD3D11_TEXTURE2D_DESC desc(DXGI_FORMAT_B8G8R8A8_UNORM, width * scale, height * scale, 1, 1, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE);
    if(g_renderer.getSamples() > 1)
        m_resolved = g_renderer.createImage(desc);

    desc.SampleDesc.Count = g_renderer.getSamples();
    for(auto& color : m_colors) {
        color = g_renderer.createImage(desc);

        // the alpha of an image counts as fully on until the game turns an alpha buffer on
        static constexpr float SOLID[] = {0.0f, 0.0f, 0.0f, 1.0f};
        g_renderer.getContext()->ClearRenderTargetView(color.target.Get(), SOLID);
    }

    desc.Format = DXGI_FORMAT_R32G8X24_TYPELESS;
    desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    m_depth = g_renderer.createImage(desc);

    // no pixel is marked yet
    g_renderer.getContext()->ClearDepthStencilView(m_depth.depthTarget.Get(), D3D11_CLEAR_STENCIL, 0.0f, 0);

    if(!m_layout) {
        static constexpr D3D11_INPUT_ELEMENT_DESC ELEMENTS[] = {
            {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, x)},
            {"DEPTH", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, z)},
            {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(Vertex, red)},
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, units[0])},
            {"TEXCOORD", 1, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, units[1])},
            {"FOG", 0, DXGI_FORMAT_R32_FLOAT, 0, offsetof(Vertex, fog)},
        };

        auto* device = g_renderer.getDevice();
        device->CreateVertexShader(GLIDEVERTEX_CODE, sizeof(GLIDEVERTEX_CODE), nullptr, &m_vertexShader);
        device->CreatePixelShader(GLIDEPIXEL_CODE, sizeof(GLIDEPIXEL_CODE), nullptr, &m_pixelShader);
        device->CreatePixelShader(GLIDEDEPTHPIXEL_CODE, sizeof(GLIDEDEPTHPIXEL_CODE), nullptr, &m_depthPixelShader);
        device->CreatePixelShader(GLIDESTIPPLEPIXEL_CODE, sizeof(GLIDESTIPPLEPIXEL_CODE), nullptr, &m_stipplePixelShader);
        device->CreatePixelShader(GLIDEWRITTENPIXEL_CODE, sizeof(GLIDEWRITTENPIXEL_CODE), nullptr, &m_writtenPixelShader);
        device->CreateInputLayout(ELEMENTS, std::size(ELEMENTS), GLIDEVERTEX_CODE, sizeof(GLIDEVERTEX_CODE), &m_layout);
    }

    return true;
}

void Voodoo::close()
{
    m_vertices.clear();
    m_locks[GR_LFB_READ_ONLY] = m_locks[GR_LFB_WRITE_ONLY] = {};
    m_width = m_height = 0;
    m_screen.close();
}

void Voodoo::swap(uint interval)
{
    storeLocks();
    flush();
    if(!m_width)
        return;

    std::swap(m_colors[GR_BUFFER_FRONTBUFFER], m_colors[GR_BUFFER_BACKBUFFER]);
    reloadLocks();
    m_screen.waitForRefresh(interval);
    m_screen.present(resolve(GR_BUFFER_FRONTBUFFER).view.Get(), interval != 0);
}

void Voodoo::clear(uint32 color, uint alpha, uint depth)
{
    if(!m_width)
        return;

    storeLocks();
    flush();
    bindTarget(m_state.renderBuffer, m_state.origin);

    CD3D11_BLEND_DESC blend(D3D11_DEFAULT);
    blend.RenderTarget[0].RenderTargetWriteMask = getWriteMask();
    g_renderer.setBlendState(blend);

    CD3D11_DEPTH_STENCIL_DESC depthDesc(D3D11_DEFAULT);
    depthDesc.DepthEnable = m_state.depthMask && m_state.pixel.depthMode != GR_DEPTHBUFFER_DISABLE;
    depthDesc.DepthFunc = D3D11_COMPARISON_ALWAYS;
    g_renderer.setDepthState(depthDesc);

    g_renderer.drawQuad(QUAD_FILL, {.destination = WHOLE_IMAGE, .color = toFloat4((color & 0xffffff) | alpha << 24), .depth = depth * DEPTH_SCALE});
    show(m_state.renderBuffer);
    reloadLocks();
}

void Voodoo::flush()
{
    // a game may draw without a window, there is nothing to draw into then
    if(!m_width)
        m_vertices.clear();

    if(m_vertices.empty())
        return;

    if(m_state.depthMask && m_state.pixel.depthMode >= GR_DEPTHBUFFER_ZBUFFER_COMPARE_TO_BIAS) {
        // these modes compare the bias with the old depth, but the new one is that of the surface:
        // the first pass marks the pixels where the bias passes and the second one writes their depth,
        // a triangle at a time, because the next one already compares with it
        const State state = m_state;
        for(size_t i = 0; i < m_vertices.size(); i += 3) {
            const auto triangle = std::span(m_vertices).subspan(i, 3);
            m_state.depthMask = false;
            drawVertices(triangle, D3D11_COMPARISON_ALWAYS, D3D11_STENCIL_OP_REPLACE);

            // both follow the ordinary modes in the same order
            m_state.pixel.depthMode -= GR_DEPTHBUFFER_ZBUFFER_COMPARE_TO_BIAS - GR_DEPTHBUFFER_ZBUFFER;
            m_state.values.depthBias = 0;
            m_state.colorMask = m_state.alphaMask = false;
            m_state.depthFunction = GR_CMP_ALWAYS;
            m_state.depthMask = true;
            drawVertices(triangle, D3D11_COMPARISON_EQUAL, D3D11_STENCIL_OP_ZERO);
            m_state = state;
        }
    } else
        drawVertices(m_vertices, D3D11_COMPARISON_ALWAYS, D3D11_STENCIL_OP_KEEP);

    m_vertices.clear();
    show(m_state.renderBuffer);
}

void Voodoo::drawVertices(std::span<const Vertex> vertices, D3D11_COMPARISON_FUNC markFunction, D3D11_STENCIL_OP markOperation)
{
    Frame frame = {
        .resolution = {static_cast<float>(m_width), static_cast<float>(m_height)},
        .origin = {0.0f, 1.0f},
        .scale = static_cast<float>(m_screen.getScale()),
        .scaleLod = std::log2(static_cast<float>(m_screen.getScale())),
    };

    std::memcpy(frame.fogTable, m_fogTable, sizeof(m_fogTable));
    if(m_state.origin == GR_ORIGIN_LOWER_LEFT)
        frame.origin = {frame.resolution.y, -1.0f};

    auto* context = g_renderer.getContext();
    bindTarget(m_state.renderBuffer, m_state.origin);
    bindTests(markFunction, markOperation);
    g_renderer.setConstants(0, m_state.pixel);
    g_renderer.setConstants(1, m_state.values);
    g_renderer.setConstants(2, frame);

    context->IASetInputLayout(m_layout.Get());
    context->VSSetShader(m_vertexShader.Get(), nullptr, 0);
    if(m_writtenPixels[0]) {
        context->PSSetShaderResources(0, 2, m_writtenPixels);
        context->PSSetShader(m_writtenPixelShader.Get(), nullptr, 0);
    } else {
        bindTextures();

        // only w needs a depth of its own for every pixel, which the graphics card draws slower
        const bool usesW = m_state.pixel.depthMode == GR_DEPTHBUFFER_WBUFFER;
        ID3D11PixelShader* shader = m_state.stippled ? m_stipplePixelShader.Get() : s_stateShaders.getShader(m_state.pixel, usesW ? "glidedepthpixel" : "glidepixel");
        if(!shader)
            shader = usesW ? m_depthPixelShader.Get() : m_pixelShader.Get();

        context->PSSetShader(shader, nullptr, 0);
    }

    const uint stride = sizeof(Vertex);
    const uint offset = m_buffer.write(std::as_bytes(vertices));
    ID3D11Buffer* const buffer = m_buffer.getBuffer();
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->IASetVertexBuffers(0, 1, &buffer, &stride, &offset);
    context->Draw(static_cast<uint>(vertices.size()), 0);
}

void Voodoo::drawPixels(uint buffer, uint origin, uint x, uint y, const Image& colors, const Image& depths)
{
    const State state = m_state;
    m_state.renderBuffer = buffer;
    m_state.origin = origin;
    // while a game writes pixels, the card keeps their constant depth in the place of the bias, and these modes compare with it
    m_state.values.depthBias = m_state.pixel.depthMode >= GR_DEPTHBUFFER_ZBUFFER_COMPARE_TO_BIAS ? m_state.lockDepth : 0;
    m_state.values.constantColor = UNCHANGED_COLOR;
    if(!m_state.stippled)
        m_state.values.stipplePattern = 0xffffffff;

    Vertex corners[4];
    for(uint i = 0; i < 4; i++) {
        const uint column = i & 1 ? colors.width : 0;
        const uint row = i >> 1 ? colors.height : 0;

        corners[i] = {
            .x = static_cast<float>(x + column),
            .y = static_cast<float>(origin == GR_ORIGIN_LOWER_LEFT ? m_height - y - row : y + row),
            .z = depths.view ? 0.0f : m_state.lockDepth,
            .units = {{static_cast<float>(column), static_cast<float>(row)}},
        };
    }

    addVertices({corners[0], corners[1], corners[2], corners[1], corners[2], corners[3]});
    m_writtenPixels[0] = colors.view.Get();
    m_writtenPixels[1] = depths.view.Get();
    flush();

    m_writtenPixels[0] = m_writtenPixels[1] = nullptr;
    m_state = state;
}

void Voodoo::setSource(uint unit, const TextureSource& source)
{
    if(m_state.sources[unit] == source)
        return;

    // the longer side of a texture always spans 256 units, whatever size its largest level has
    flush();
    m_state.sources[unit] = source;
    m_state.pixel.units[unit].evenOdd = source.evenOdd;

    auto& values = m_state.values.units[unit];
    values.largeLod = source.largeLod;
    values.maxLod = m_state.samplers[unit].mipmaps ? source.largeLod - source.smallLod : 0;
    values.scaleS = (1 << std::max<int>(-source.aspect, 0)) / 256.0f;
    values.scaleT = (1 << std::max<int>(source.aspect, 0)) / 256.0f;
}

void Voodoo::setFogTable(const uint8* table)
{
    flush();
    for(uint i = 0; i < std::size(m_fogTable); i++) {
        // the card only keeps the low six bits of the increase to the next entry
        const uint increase = (table[std::min(i + 1, 63u)] - table[i]) & 63;
        m_fogTable[i] = {table[i] / 255.0f, increase / 255.0f};
    }
}

void Voodoo::writeTexture(uint unit, const TextureSource& texture, const void* levels)
{
    const auto* data = static_cast<const uint8*>(levels);
    if(texture.evenOdd == GR_MIPMAPLEVELMASK_BOTH) {
        // the levels are contiguous, so look for overlapping textures only once
        flush();
        m_memories[unit].write(texture.address, {data, texture.getDataSize()});
        return;
    }

    // the game passes every level, also those which belong to the other unit
    for(int lod = texture.largeLod; lod >= texture.smallLod; lod--) {
        writeTextureLevel(unit, texture, lod, data, 0, texture.getHeight(lod) - 1);
        data += texture.getSize(lod);
    }
}

void Voodoo::writeTextureLevel(uint unit, const TextureSource& texture, uint lod, const void* data, uint firstRow, uint lastRow)
{
    if(!texture.hasLevel(lod))
        return;

    flush();
    const uint pitch = texture.getPitch(lod);
    m_memories[unit].write(texture.getAddress(lod) + firstRow * pitch, {static_cast<const uint8*>(data), (lastRow - firstRow + 1) * pitch});
}

void Voodoo::writeTextureTable(uint table, const void* data, int first, int last)
{
    flush();

    // the card with two units sends a table to both of them, whichever one the game names
    for(auto& memory : m_memories)
        memory.writeTable(table, data, first, last);
}

void Voodoo::addVertices(std::initializer_list<Vertex> vertices)
{
    // what the game has written into an open lock before a surface lies below it
    if(!m_locksCovered) {
        storeLocks();
        m_locksCovered = true;
    }

    m_vertices.insert(m_vertices.end(), vertices);
}

void Voodoo::drawPoint(const Vertex& a)
{
    Vertex corners[4] = {a, a, a, a};
    for(uint i = 0; i < 4; i++) {
        corners[i].x = std::floor(a.x) + (i & 1);
        corners[i].y = std::floor(a.y) + (i >> 1);
    }

    addVertices({corners[0], corners[1], corners[2], corners[1], corners[2], corners[3]});
}

void Voodoo::drawLine(const Vertex& a, const Vertex& b, bool crossesTexture)
{
    // a line is one pixel wide, which is more than one pixel of an enlarged image
    const bool flat = std::abs(b.x - a.x) >= std::abs(b.y - a.y);
    Vertex corners[4] = {a, a, b, b};
    for(uint i = 0; i < 4; i++) {
        (flat ? corners[i].y : corners[i].x) += i & 1 ? 0.5f : -0.5f;
        if(crossesTexture)
            corners[i].units[0] = {i & 1 ? 256.0f : 0.0f, 0.0f, corners[i].units[0].oow};
    }

    addVertices({corners[0], corners[1], corners[2], corners[1], corners[2], corners[3]});
}

void Voodoo::drawTriangle(const Vertex& a, const Vertex& b, const Vertex& c)
{
    const float area = (a.x - b.x) * (b.y - c.y) - (b.x - c.x) * (a.y - b.y);
    if((m_state.cullMode == GR_CULL_POSITIVE && area > 0.0f) || (m_state.cullMode == GR_CULL_NEGATIVE && area < 0.0f))
        return;

    // a scene in space has no pictures which are copied pixel by pixel, so it can be drawn faster
    const bool isFlat = a.units[0].oow == b.units[0].oow && a.units[0].oow == c.units[0].oow;
    set(m_state.pixel.keepsTexels, isFlat && m_screen.getScale() > 1);
    addVertices({a, b, c});
}

static bool canWrite(uint buffer, uint format)
{
    if(buffer == GR_BUFFER_AUXBUFFER || buffer == GR_BUFFER_DEPTHBUFFER)
        return format == GR_LFBWRITEMODE_ZA16;

    return buffer <= GR_BUFFER_BACKBUFFER && (format <= GR_LFBWRITEMODE_1555 || format == GR_LFBWRITEMODE_888 || format == GR_LFBWRITEMODE_8888 || (format >= GR_LFBWRITEMODE_565_DEPTH && format < GR_LFBWRITEMODE_ZA16));
}

// compares pixels several times as fast as memcmp, whose version for 32 bits only looks at four bytes at once
static bool isEqual(const uint8* now, const uint8* before, uint size)
{
    const auto* numbers = reinterpret_cast<const uint16*>(now);
    const auto* others = reinterpret_cast<const uint16*>(before);
    uint16 difference = 0;
    for(uint i = 0; i < size / sizeof(uint16); i++)
        difference |= numbers[i] ^ others[i];

    return !difference;
}

bool Voodoo::lock(uint type, uint buffer, uint format, uint origin, bool pixelPipeline, GrLfbInfo* info)
{
    const uint access = type & ~GR_LFB_NOIDLE;
    if(access > GR_LFB_WRITE_ONLY || m_locks[access].active)
        return false;
    if(access == GR_LFB_READ_ONLY && buffer > GR_BUFFER_AUXBUFFER)
        return false;

    if(access == GR_LFB_READ_ONLY || format == GR_LFBWRITEMODE_ANY)
        format = buffer >= GR_BUFFER_AUXBUFFER ? GR_LFBWRITEMODE_ZA16 : GR_LFBWRITEMODE_565;

    if(!canWrite(buffer, format))
        return false;

    // the drivers take every other number for the bottom, also the one which leaves the choice to them
    if(origin)
        origin = GR_ORIGIN_LOWER_LEFT;

    // the lines of the real card are at least 1024 pixels apart and some games rely on it
    const int stride = static_cast<int>(std::max(m_width, 1024u) * getPixelFormat(format, m_state.lockColorFormat).bytes);
    const bool flipped = origin == GR_ORIGIN_LOWER_LEFT;

    Lock& lock = m_locks[access];
    lock = {
        .buffer = buffer,
        .format = format,
        .pixelPipeline = pixelPipeline && access == GR_LFB_WRITE_ONLY,
        .firstRow = flipped ? (m_height - 1) * stride : 0,
        .stride = flipped ? -stride : stride,
        .data = std::move(lock.data),
        .original = std::move(lock.original),
    };

    // room for the largest format, so the memory never moves: a game of Glide 2.1 keeps its pointer when it changes the format
    lock.data.reserve(std::max(m_width, 1024u) * sizeof(uint32) * m_height);
    lock.data.resize(stride * m_height);
    if(!loadLock(access))
        return false;

    lock.active = true;
    m_locksCovered = false;

    info->data = lock.data.data();
    info->stride = stride;
    info->origin = origin;
    if(access == GR_LFB_WRITE_ONLY)
        info->format = format;

    return true;
}

bool Voodoo::unlock(uint type, int buffer)
{
    const uint access = type & ~GR_LFB_NOIDLE;
    if(access > GR_LFB_WRITE_ONLY)
        return false;

    Lock& lock = m_locks[access];
    if(!lock.active || (buffer >= 0 && lock.buffer != static_cast<uint>(buffer)))
        return false;

    lock.active = false;

    // most games only change a few rows
    const uint rowSize = m_width * getPixelFormat(lock.format, m_state.lockColorFormat).bytes;
    const auto getPlace = [&](uint row) { return static_cast<int>(lock.firstRow) + static_cast<int>(row) * lock.stride; };
    const auto isUnchanged = [&](uint row) { return isEqual(&lock.data[getPlace(row)], &lock.original[getPlace(row)], rowSize); };

    uint first = 0, end = m_height;
    while(first < end && isUnchanged(first))
        first++;
    while(end > first && isUnchanged(end - 1))
        end--;

    return first == end || writeRegion(lock.buffer, 0, first, lock.format, m_width, end - first, lock.pixelPipeline, lock.stride, &lock.data[getPlace(first)], &lock.original[getPlace(first)]);
}

void Voodoo::storeLocks()
{
    m_locksCovered = false;
    for(const uint access : {GR_LFB_READ_ONLY, GR_LFB_WRITE_ONLY}) {
        Lock& lock = m_locks[access];
        if(!lock.active)
            continue;

        unlock(access);
        lock.active = true;
        markKnown(lock, false);
        lock.original = lock.data;
    }
}

void Voodoo::markKnown(Lock& lock, bool all)
{
    // the lowest bit of a color, because the alpha below it can have a single one
    const uint alpha = getPixelFormat(lock.format, m_state.lockColorFormat).alpha;
    const uint bit = alpha & 1 ? alpha + 1 : 1;
    const std::span now(reinterpret_cast<uint16*>(lock.data.data()), lock.data.size() / sizeof(uint16));
    const std::span before(reinterpret_cast<const uint16*>(lock.original.data()), now.size());
    std::ranges::transform(now, before, now.begin(), [=](uint16 pixel, uint16 last) { return all || pixel != last ? pixel ^ bit : pixel; });
}

bool Voodoo::loadLock(uint access)
{
    Lock& lock = m_locks[access];

    // the order of the channels which the game has chosen only matters for writing
    const uint colorFormat = access == GR_LFB_READ_ONLY ? GR_COLORFORMAT_ARGB : m_state.lockColorFormat;
    if(!readRegion(lock.buffer, 0, 0, lock.format, colorFormat, m_width, m_height, lock.stride, lock.data.data() + lock.firstRow))
        return false;

    // many games write the same pixels in every frame, over surfaces of which an open lock does not know
    if(access == GR_LFB_WRITE_ONLY && lock.active)
        markKnown(lock, true);

    // the real card has the same address for both locks, so some games write through the pointer of the one for reading
    lock.original = lock.data;
    return true;
}

void Voodoo::reloadLocks()
{
    for(const uint access : {GR_LFB_READ_ONLY, GR_LFB_WRITE_ONLY}) {
        if(isLocked(access))
            loadLock(access);
    }
}

bool Voodoo::copyLocked(uint access, uint x, uint y, uint width, uint height, int stride, uint8* data)
{
    Lock& lock = m_locks[access];
    if(!lock.active || x >= m_width || y >= m_height)
        return false;

    const uint bytes = getPixelFormat(lock.format, m_state.lockColorFormat).bytes;
    const uint rowSize = std::min(width, m_width - x) * bytes;
    height = std::min(height, m_height - y);
    for(uint row = 0; row < height; row++) {
        uint8* const pixels = &lock.data[lock.firstRow + static_cast<int>(y + row) * lock.stride + x * bytes];
        uint8* const copy = data + static_cast<int>(row) * stride;
        if(access == GR_LFB_READ_ONLY)
            std::memcpy(copy, pixels, rowSize);
        else
            std::memcpy(pixels, copy, rowSize);
    }

    return true;
}

bool Voodoo::readRegion(uint buffer, uint x, uint y, uint format, uint colorFormat, uint width, uint height, int stride, uint8* data)
{
    if(x >= m_width || y >= m_height || !width || !height)
        return false;

    storeLocks();
    flush();
    width = std::min(width, m_width - x);
    height = std::min(height, m_height - y);

    const bool depth = format == GR_LFBWRITEMODE_ZA16;
    const QuadShader shader = !depth ? QUAD_COPY_SMOOTH : g_renderer.getSamples() > 1 ? QUAD_READ_DEPTH_SAMPLES : QUAD_COPY;
    ID3D11ShaderResourceView* const view = depth ? g_renderer.getDepthView(m_depth) : resolve(buffer).view.Get();
    ID3D11Texture2D* const staging = g_renderer.readImage(shader, view, getArea(x, y, width, height), depth ? DXGI_FORMAT_R16_UNORM : DXGI_FORMAT_B8G8R8A8_UNORM, width, height);

    auto* context = g_renderer.getContext();
    D3D11_MAPPED_SUBRESOURCE mapped;
    if(FAILED(context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)))
        return false;

    const PixelFormat pixelFormat = getPixelFormat(format, colorFormat);
    for(uint row = 0; row < height; row++) {
        const auto* source = static_cast<const uint8*>(mapped.pData) + row * mapped.RowPitch;
        uint8* destination = data + static_cast<int>(row) * stride;
        if(depth)
            std::memcpy(destination, source, width * sizeof(uint16));
        else
            pixelFormat.encode({reinterpret_cast<const uint32*>(source), width}, destination);
    }

    context->Unmap(staging, 0);
    return true;
}

bool Voodoo::writeRegion(uint buffer, uint x, uint y, uint format, uint width, uint height, bool pixelPipeline, int stride, const uint8* data, const uint8* original)
{
    // a game cannot write a region while it holds the lock for writing, but the end of a lock can, and the one for reading may end first
    if((!original && isLocked(GR_LFB_WRITE_ONLY)) || !canWrite(buffer, format) || x >= m_width || y >= m_height || !width || !height)
        return false;

    flush();
    if(buffer != GR_BUFFER_FRONTBUFFER)
        buffer = GR_BUFFER_BACKBUFFER;

    width = std::min(width, m_width - x);
    height = std::min(height, m_height - y);

    const PixelFormat pixelFormat = getPixelFormat(format, m_state.lockColorFormat);
    const bool hasColor = format != GR_LFBWRITEMODE_ZA16;
    const bool hasDepth = format >= GR_LFBWRITEMODE_565_DEPTH;

    // the pixel pipeline takes the alpha and the color from constants when the format does not have them,
    // such a channel is fully on after it was decoded and lets them pass
    const uint32 constants = m_state.lockAlpha << 24 | (hasColor ? 0xffffff : m_state.values.constantColor & 0xffffff);

    // stays as large as it once was, because new memory costs more time than the pixels
    static std::vector<uint32> pixels;
    pixels.resize(std::max(pixels.size(), static_cast<size_t>(width) * height));
    Image colorImage, depthImage;
    if(hasColor || pixelPipeline) {
        for(uint row = 0; row < height; row++) {
            const int offset = static_cast<int>(row) * stride;
            const auto colors = std::span(pixels).subspan(row * width, width);
            if(original && isEqual(data + offset, original + offset, width * pixelFormat.bytes)) {
                std::ranges::fill(colors, UNCHANGED_COLOR);
                continue;
            }

            pixelFormat.decode(data + offset, colors, true);
            if(pixelPipeline && !pixelFormat.alpha) {
                for(uint32& color : colors)
                    color &= constants;
            }

            if(original)
                pixelformat::markUnchanged(data + offset, original + offset, pixelFormat.bytes, UNCHANGED_COLOR, colors);
        }

        colorImage = createPixels(DXGI_FORMAT_B8G8R8A8_UNORM, pixels.data(), width, height);
    }

    if(hasDepth) {
        // the depth is the upper half of a pixel unless it stands alone, the pixel pipeline takes it as it is
        const uint step = pixelFormat.bytes / sizeof(uint16);
        const float scale = pixelPipeline ? 1.0f : DEPTH_SCALE;
        for(uint row = 0; row < height; row++) {
            const int offset = static_cast<int>(row) * stride;
            const auto* values = reinterpret_cast<const uint16*>(data + offset) + step - 1;
            const auto depths = std::span(pixels).subspan(row * width, width);
            for(uint column = 0; column < width; column++)
                depths[column] = std::bit_cast<uint32>(values[column * step] * scale);

            if(original && !pixelPipeline)
                pixelformat::markUnchanged(data + offset, original + offset, pixelFormat.bytes, std::bit_cast<uint32>(UNCHANGED_DEPTH), depths);
        }

        depthImage = createPixels(DXGI_FORMAT_R32_FLOAT, pixels.data(), width, height);
    }

    if(pixelPipeline) {
        // the clip window counts from the first row of a lock, which is the lowest one when its rows go upwards
        drawPixels(buffer, original && stride < 0 ? GR_ORIGIN_LOWER_LEFT : GR_ORIGIN_UPPER_LEFT, x, y, colorImage, depthImage);
        return true;
    }

    const Quad quad = {.destination = getArea(x, y, width, height), .source = WHOLE_IMAGE, .color = toFloat4(UNCHANGED_COLOR)};
    g_renderer.clearState();
    if(hasColor) {
        // a direct copy only writes alpha when both the pixel and the buffer have it
        if(!pixelFormat.alpha || !m_state.alphaMask) {
            CD3D11_BLEND_DESC blend(D3D11_DEFAULT);
            blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL & ~D3D11_COLOR_WRITE_ENABLE_ALPHA;
            g_renderer.setBlendState(blend);
        }

        g_renderer.setTarget(m_colors[buffer]);
        g_renderer.drawQuad(original ? QUAD_COPY_CHANGED : QUAD_COPY, quad, colorImage.view.Get());
    }

    if(hasDepth) {
        CD3D11_DEPTH_STENCIL_DESC depth(D3D11_DEFAULT);
        depth.DepthFunc = D3D11_COMPARISON_ALWAYS;
        g_renderer.setDepthState(depth);
        g_renderer.setTarget(nullptr, m_depth.depthTarget.Get(), m_depth.width, m_depth.height);
        g_renderer.drawQuad(QUAD_COPY_DEPTH, quad, depthImage.view.Get());
    }

    show(buffer);
    return true;
}

uint32 Voodoo::toArgb(uint32 color) const
{
    switch(m_state.colorFormat) {
        case GR_COLORFORMAT_ABGR:
            return std::rotr(std::byteswap(color), 8);
        case GR_COLORFORMAT_RGBA:
            return std::rotr(color, 8);
        case GR_COLORFORMAT_BGRA:
            return std::byteswap(color);
        default:
            return color;
    }
}

void Voodoo::bindTarget(uint buffer, uint origin)
{
    g_renderer.setTarget(m_colors[buffer], m_depth);
    CD3D11_RASTERIZER_DESC rasterizer(D3D11_DEFAULT);
    rasterizer.CullMode = D3D11_CULL_NONE;
    rasterizer.ScissorEnable = TRUE;
    // the card limits a depth instead of cutting the triangle
    rasterizer.DepthClipEnable = FALSE;
    g_renderer.setRasterizerState(rasterizer);

    const int scale = m_screen.getScale();
    const auto [left, top, right, bottom] = m_state.clip;
    CD3D11_RECT clip(left * scale, top * scale, right * scale, bottom * scale);
    if(origin == GR_ORIGIN_LOWER_LEFT)
        clip = CD3D11_RECT(clip.left, m_height * scale - clip.bottom, clip.right, m_height * scale - clip.top);

    g_renderer.getContext()->RSSetScissorRects(1, &clip);
}

void Voodoo::bindTests(D3D11_COMPARISON_FUNC markFunction, D3D11_STENCIL_OP markOperation)
{
    // two of the factors stand for the color of the other side
    static constexpr D3D11_BLEND SOURCES[] = {
        D3D11_BLEND_ZERO,
        D3D11_BLEND_SRC_ALPHA,
        D3D11_BLEND_DEST_COLOR,
        D3D11_BLEND_DEST_ALPHA,
        D3D11_BLEND_ONE,
        D3D11_BLEND_INV_SRC_ALPHA,
        D3D11_BLEND_INV_DEST_COLOR,
        D3D11_BLEND_INV_DEST_ALPHA,
    };

    static constexpr D3D11_BLEND DESTINATIONS[] = {
        D3D11_BLEND_ZERO,
        D3D11_BLEND_SRC_ALPHA,
        D3D11_BLEND_SRC_COLOR,
        D3D11_BLEND_DEST_ALPHA,
        D3D11_BLEND_ONE,
        D3D11_BLEND_INV_SRC_ALPHA,
        D3D11_BLEND_INV_SRC_COLOR,
        D3D11_BLEND_INV_DEST_ALPHA,
    };

    const auto [colorSource, colorDestination, alphaSource, alphaDestination] = m_state.blend;
    CD3D11_BLEND_DESC blend(D3D11_DEFAULT);
    auto& target = blend.RenderTarget[0];
    target.BlendEnable = TRUE;
    target.SrcBlend = colorSource == GR_BLEND_ALPHA_SATURATE ? D3D11_BLEND_SRC_ALPHA_SAT : SOURCES[colorSource & 7];
    // the color before the fog is the second output of the shader
    target.DestBlend = colorDestination == GR_BLEND_PREFOG_COLOR ? D3D11_BLEND_SRC1_COLOR : DESTINATIONS[colorDestination & 7];
    target.SrcBlendAlpha = alphaSource == GR_BLEND_ONE ? D3D11_BLEND_ONE : D3D11_BLEND_ZERO;
    target.DestBlendAlpha = alphaDestination == GR_BLEND_ONE ? D3D11_BLEND_ONE : D3D11_BLEND_ZERO;
    target.RenderTargetWriteMask = getWriteMask();
    g_renderer.setBlendState(blend);

    CD3D11_DEPTH_STENCIL_DESC depth(D3D11_DEFAULT);
    depth.DepthEnable = m_state.pixel.depthMode != GR_DEPTHBUFFER_DISABLE;
    // both libraries have the functions in the same order, Glide starts with 0
    depth.DepthFunc = static_cast<D3D11_COMPARISON_FUNC>(m_state.depthFunction + 1);
    depth.DepthWriteMask = m_state.depthMask ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
    depth.StencilEnable = markOperation != D3D11_STENCIL_OP_KEEP;
    depth.FrontFace.StencilFunc = depth.BackFace.StencilFunc = markFunction;
    depth.FrontFace.StencilPassOp = depth.BackFace.StencilPassOp = markOperation;
    g_renderer.setDepthState(depth, 1);
}

void Voodoo::bindTextures()
{
    static constexpr D3D11_TEXTURE_ADDRESS_MODE MODES[] = {D3D11_TEXTURE_ADDRESS_WRAP, D3D11_TEXTURE_ADDRESS_CLAMP, D3D11_TEXTURE_ADDRESS_MIRROR};

    ID3D11ShaderResourceView* views[2] = {};
    for(uint i = 0; i < 2; i++) {
        if(!m_state.pixel.units[i].readsTexture)
            continue;

        const TextureSource& source = m_state.sources[i];
        const SamplerState& sampler = m_state.samplers[i];
        const bool anisotropic = sampler.minFilter && g_config.anisotropy > 1;
        CD3D11_SAMPLER_DESC desc(D3D11_DEFAULT);
        desc.Filter = anisotropic ? D3D11_FILTER_ANISOTROPIC : D3D11_ENCODE_BASIC_FILTER(sampler.minFilter, sampler.magFilter, sampler.mipmaps && sampler.blendLevels, D3D11_FILTER_REDUCTION_TYPE_STANDARD);
        desc.MaxAnisotropy = g_config.anisotropy;
        desc.AddressU = MODES[sampler.clampS];
        desc.AddressV = MODES[sampler.clampT];

        // a single level only counts as reduced when a part of the next one belongs to the range
        if(!sampler.mipmaps)
            desc.MaxLOD = anisotropic ? 0.0f : 0.25f;

        g_renderer.setSampler(i, desc);
        if(source.evenOdd)
            views[i] = m_memories[i].getImage(source).view.Get();
    }

    g_renderer.getContext()->PSSetShaderResources(0, 2, views);
}

Image Voodoo::createPixels(DXGI_FORMAT format, const void* pixels, uint width, uint height)
{
    const D3D11_SUBRESOURCE_DATA level = {pixels, width * 4};
    return g_renderer.createImage(CD3D11_TEXTURE2D_DESC(format, width, height, 1, 1, D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_IMMUTABLE), &level);
}

void Voodoo::show(uint buffer)
{
    if(buffer == GR_BUFFER_FRONTBUFFER)
        m_screen.present(resolve(GR_BUFFER_FRONTBUFFER).view.Get(), false);
}

const Image& Voodoo::resolve(uint buffer)
{
    const Image& color = m_colors[buffer];
    if(g_renderer.getSamples() == 1)
        return color;

    g_renderer.getContext()->ResolveSubresource(m_resolved.texture.Get(), 0, color.texture.Get(), 0, DXGI_FORMAT_B8G8R8A8_UNORM);
    return m_resolved;
}

float4 Voodoo::getArea(uint x, uint y, uint width, uint height) const
{
    const float w = static_cast<float>(m_width);
    const float h = static_cast<float>(m_height);
    return {x / w, y / h, (x + width) / w, (y + height) / h};
}
