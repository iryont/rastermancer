/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "device.h"
#include "direct3d.h"
#include "query.h"

#include <algorithm>
#include <cfloat>

Device::Device(Direct3D* direct3D, const D3DDEVICE_CREATION_PARAMETERS& creation) : m_direct3D(direct3D), m_creation(creation)
{
}

Device::~Device()
{
    if(m_cursor)
        DestroyCursor(m_cursor);
}

void Device::setPrecision()
{
#ifdef _M_IX86
    // only the x87 unit with which old programs calculate, SSE keeps the settings of the game
    uint control;
    __control87_2(_PC_24 | _RC_NEAR | _MCW_EM, _MCW_PC | _MCW_RC | _MCW_EM, &control, nullptr);
#endif
}

HRESULT Device::createBuffers(D3DPRESENT_PARAMETERS* parameters)
{
    if(!g_renderer.open())
        return D3DERR_NOTAVAILABLE;

    // a window can only show one chain at a time
    m_depth = nullptr;
    for(auto& target : m_targets)
        target = nullptr;

    m_chain = nullptr;
    m_chain.attach(new SwapChain(this, *parameters, m_creation.hFocusWindow));
    if(!m_chain->isOpen())
        return D3DERR_NOTAVAILABLE;

    SetRenderTarget(0, m_chain->getBuffer());
    if(parameters->EnableAutoDepthStencil) {
        ComPtr<IDirect3DSurface9> depth;
        createSurface(parameters->BackBufferWidth, parameters->BackBufferHeight, parameters->AutoDepthStencilFormat, parameters->MultiSampleType, D3DUSAGE_DEPTHSTENCIL, D3DPOOL_DEFAULT, &depth);
        SetDepthStencilSurface(depth.Get());
    }

    return D3D_OK;
}

HRESULT Device::setIndices(IDirect3DIndexBuffer9* buffer, uint baseVertex)
{
    DeviceState& state = change({STATE_INDICES}, 0);
    state.indices = static_cast<IndexBuffer*>(buffer);
    state.baseVertex = baseVertex;
    return D3D_OK;
}

HRESULT Device::Reset(D3DPRESENT_PARAMETERS* parameters)
{
    m_state = {};
    m_state.render[D3DRS_ZENABLE] = parameters->EnableAutoDepthStencil ? D3DZB_TRUE : D3DZB_FALSE;
    m_recorded.Reset();
    m_changes = CHANGED_ALL;

    const HRESULT result = createBuffers(parameters);
    if(SUCCEEDED(result) && !(m_creation.BehaviorFlags & D3DCREATE_FPU_PRESERVE))
        setPrecision();

    return result;
}

HRESULT Device::QueryInterface(REFIID id, void** object)
{
    if(id == VideoDevice::ID) {
        *object = &m_videoDevice;
        AddRef();
        return S_OK;
    }

    // the extended interface only belongs to a device which was created with it
    return ComObject::QueryInterface(m_direct3D->isExtended() && id == IID_IDirect3DDevice9Ex ? IID_IDirect3DDevice9 : id, object);
}

HRESULT Device::GetDirect3D(IDirect3D9** direct3D)
{
    return m_direct3D.CopyTo(direct3D);
}

HRESULT Device::GetDeviceCaps(D3DCAPS9* caps)
{
    return m_direct3D->GetDeviceCaps(0, D3DDEVTYPE_HAL, caps);
}

HRESULT Device::GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS* parameters)
{
    *parameters = m_creation;
    return D3D_OK;
}

HRESULT Device::SetCursorProperties(UINT x, UINT y, IDirect3DSurface9* bitmap)
{
    D3DSURFACE_DESC desc;
    D3DLOCKED_RECT locked;
    if(!bitmap || FAILED(bitmap->GetDesc(&desc)) || desc.Format != D3DFMT_A8R8G8B8 || FAILED(bitmap->LockRect(&locked, nullptr, D3DLOCK_READONLY)))
        return D3DERR_INVALIDCALL;

    // the alpha of the colors makes the mask unnecessary
    const std::vector<uint16> mask((desc.Width + 15) / 16 * desc.Height);
    ICONINFO info = {FALSE, x, y, CreateBitmap(desc.Width, desc.Height, 1, 1, mask.data()), CreateBitmap(desc.Width, desc.Height, 1, 32, locked.pBits)};
    bitmap->UnlockRect();
    if(m_cursor)
        DestroyCursor(m_cursor);

    m_cursor = CreateIconIndirect(&info);
    DeleteObject(info.hbmMask);
    DeleteObject(info.hbmColor);
    return D3D_OK;
}

BOOL Device::ShowCursor(BOOL show)
{
    if(!m_cursor)
        return FALSE;

    return SetCursor(show ? m_cursor : nullptr) == m_cursor;
}

HRESULT Device::CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS* parameters, IDirect3DSwapChain9** chain)
{
    ComPtr<SwapChain> result;
    result.Attach(new SwapChain(this, *parameters, m_creation.hFocusWindow, getScale()));
    *chain = result->isOpen() ? result.Detach() : nullptr;
    return *chain ? D3D_OK : D3DERR_NOTAVAILABLE;
}

HRESULT Device::GetSwapChain(UINT index, IDirect3DSwapChain9** chain)
{
    if(index)
        return D3DERR_INVALIDCALL;

    m_chain.copyTo(chain);
    return D3D_OK;
}

uint Device::getRefinement() const
{
    const PixelsDesc& desc = m_targets[0]->getPixels().getDesc();
    return desc.scale * desc.scale * desc.samples / Direct3D::getSamples(desc.multisampling);
}

// completes the description of a texture, returns nothing when the game asks for something which does not exist
static std::optional<PixelsDesc> completeDesc(PixelsDesc desc)
{
    const Format* format = format::find(desc.format);
    if(!format || !desc.width || !desc.height || !desc.depth || desc.levels > desc.getMaxLevels())
        return {};

    // the graphics card makes all smaller levels or none
    if(desc.usage & D3DUSAGE_AUTOGENMIPMAP && (desc.levels > 1 || desc.type == D3DRTYPE_VOLUMETEXTURE))
        return {};

    // it only makes those of a format which it can draw
    if(desc.usage & D3DUSAGE_AUTOGENMIPMAP && !format->isDrawable()) {
        desc.usage &= ~D3DUSAGE_AUTOGENMIPMAP;
        desc.levels = 1;
    }

    if(!desc.levels || desc.usage & D3DUSAGE_AUTOGENMIPMAP)
        desc.levels = desc.getMaxLevels();

    desc.drawable = (desc.usage & (D3DUSAGE_RENDERTARGET | D3DUSAGE_AUTOGENMIPMAP)) != 0;
    return desc;
}

HRESULT Device::CreateTexture(UINT width, UINT height, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DTexture9** texture, HANDLE*)
{
    auto desc = completeDesc({.type = D3DRTYPE_TEXTURE, .format = format, .width = width, .height = height, .levels = levels, .usage = usage, .pool = pool});
    if(desc && usage & (D3DUSAGE_RENDERTARGET | D3DUSAGE_DEPTHSTENCIL))
        desc->refine(getScale());

    *texture = desc ? new Texture(this, std::make_shared<Pixels>(*desc)) : nullptr;
    return desc ? D3D_OK : D3DERR_INVALIDCALL;
}

HRESULT Device::CreateVolumeTexture(UINT width, UINT height, UINT depth, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DVolumeTexture9** texture, HANDLE*)
{
    const auto desc = completeDesc({
        .type = D3DRTYPE_VOLUMETEXTURE,
        .format = format,
        .width = width,
        .height = height,
        .depth = depth,
        .levels = levels,
        .usage = usage,
        .pool = pool,
    });

    *texture = desc ? new VolumeTexture(this, std::make_shared<Pixels>(*desc)) : nullptr;
    return desc ? D3D_OK : D3DERR_INVALIDCALL;
}

HRESULT Device::CreateCubeTexture(UINT size, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DCubeTexture9** texture, HANDLE*)
{
    auto desc = completeDesc({.type = D3DRTYPE_CUBETEXTURE, .format = format, .width = size, .height = size, .levels = levels, .usage = usage, .pool = pool});
    if(desc && usage & D3DUSAGE_RENDERTARGET)
        desc->refine(getScale());

    *texture = desc ? new CubeTexture(this, std::make_shared<Pixels>(*desc)) : nullptr;
    return desc ? D3D_OK : D3DERR_INVALIDCALL;
}

HRESULT Device::CreateVertexBuffer(UINT size, DWORD usage, DWORD fvf, D3DPOOL pool, IDirect3DVertexBuffer9** buffer, HANDLE*)
{
    if(!size)
        return D3DERR_INVALIDCALL;

    *buffer = new VertexBuffer(this, {D3DFMT_VERTEXDATA, D3DRTYPE_VERTEXBUFFER, usage, pool, size, fvf});
    return D3D_OK;
}

HRESULT Device::CreateIndexBuffer(UINT size, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DIndexBuffer9** buffer, HANDLE*)
{
    if(!size || (format != D3DFMT_INDEX16 && format != D3DFMT_INDEX32))
        return D3DERR_INVALIDCALL;

    *buffer = new IndexBuffer(this, {format, D3DRTYPE_INDEXBUFFER, usage, pool, size});
    return D3D_OK;
}

HRESULT Device::createSurface(uint width, uint height, D3DFORMAT format, D3DMULTISAMPLE_TYPE samples, DWORD usage, D3DPOOL pool, IDirect3DSurface9** surface)
{
    const Format* description = format::find(format);
    if(!width || !height || !description)
        return D3DERR_INVALIDCALL;

    PixelsDesc desc = {
        .format = format,
        .width = width,
        .height = height,
        .usage = usage,
        .pool = pool,
        .multisampling = samples,
        .samples = Direct3D::getSamples(samples),
        .drawable = pool == D3DPOOL_DEFAULT && description->isDrawable(),
    };

    if(usage)
        desc.refine(getScale());

    *surface = new Surface(this, std::make_shared<Pixels>(desc), 0);
    return D3D_OK;
}

// copies an area between two images in memory
static void copyPixels(Pixels& source, uint sourcePart, const D3DBOX& from, Pixels& destination, uint part, uint x, uint y)
{
    const std::lock_guard lock(g_renderer);
    const Format& format = source.getFormat();
    const D3DBOX to = {x, y, x + from.Right - from.Left, y + from.Bottom - from.Top, from.Front, from.Back};
    const uint8* in = source.getMemory(sourcePart) + source.getOffset(sourcePart, from);

    // the old pixels do not matter when all of them change
    const D3DBOX whole = destination.getBox(part);
    const bool complete = to.Right - to.Left == whole.Right && to.Bottom - to.Top == whole.Bottom;

    uint8* out = destination.getMemory(part, complete) + destination.getOffset(part, to);
    const uint size = format.getBlockCount(from.Right - from.Left) * format.blockBytes;
    for(uint slice = 0; slice < from.Back - from.Front; slice++) {
        for(uint row = 0; row < format.getBlockCount(from.Bottom - from.Top); row++)
            std::memcpy(out + slice * destination.getSlicePitch(part) + row * destination.getPitch(part), in + slice * source.getSlicePitch(sourcePart) + row * source.getPitch(sourcePart), size);
    }

    destination.setChanged(part, to);
}

HRESULT Device::UpdateSurface(IDirect3DSurface9* source, const RECT* sourceArea, IDirect3DSurface9* destination, const POINT* position)
{
    const auto* from = static_cast<Surface*>(source);
    const auto* to = static_cast<Surface*>(destination);
    if(&from->getPixels().getFormat() != &to->getPixels().getFormat())
        return D3DERR_INVALIDCALL;

    const std::lock_guard lock(g_renderer);
    const D3DBOX box = from->getBox(sourceArea);
    const POINT corner = position ? *position : POINT();

    // what the graphics card has drawn stays there, because it takes long to read it back,
    // version 8 also copies between its images and from memory onto them this way
    const bool isDrawn = from->getPixels().isDrawn(from->getPart()) || to->getPixels().isDrawn(to->getPart());
    if(source != destination && to->getPixels().getDesc().drawable && isDrawn) {
        const RECT area = {corner.x, corner.y, corner.x + static_cast<LONG>(box.Right - box.Left), corner.y + static_cast<LONG>(box.Bottom - box.Top)};
        return StretchRect(source, sourceArea, destination, &area, D3DTEXF_NONE);
    }

    copyPixels(from->getPixels(), from->getPart(), box, to->getPixels(), to->getPart(), corner.x, corner.y);
    return D3D_OK;
}

HRESULT Device::UpdateTexture(IDirect3DBaseTexture9* source, IDirect3DBaseTexture9* destination)
{
    if(!source || !destination || source->GetType() != destination->GetType())
        return D3DERR_INVALIDCALL;

    // the source can have larger levels which the destination leaves out
    Pixels& from = texture::getPixels(source);
    Pixels& to = texture::getPixels(destination);
    const uint skipped = from.getDesc().getMaxLevels() - to.getDesc().getMaxLevels();
    if(&from.getFormat() != &to.getFormat() || skipped >= from.getDesc().levels)
        return D3DERR_INVALIDCALL;

    // textures with the same number of levels can still have different proportions
    const D3DBOX first = from.getBox(skipped), whole = to.getBox(0);
    if(first.Right != whole.Right || first.Bottom != whole.Bottom || first.Back != whole.Back)
        return D3DERR_INVALIDCALL;

    const std::lock_guard lock(g_renderer);
    const uint faces = from.getPartCount() / from.getDesc().levels;
    for(uint face = 0; face < faces; face++) {
        for(uint level = 0; level < std::min(to.getDesc().levels, from.getDesc().levels - skipped); level++) {
            const uint part = face * from.getDesc().levels + level + skipped;

            // only what has changed since the last time, the textures of DirectDraw are not in the system memory and always copied as a whole
            const auto box = from.getDesc().pool == D3DPOOL_SYSTEMMEM ? from.takeChanges(part) : from.getBox(part);
            if(box)
                copyPixels(from, part, *box, to, face * to.getDesc().levels + level, box->Left, box->Top);
        }
    }

    return D3D_OK;
}

HRESULT Device::GetRenderTargetData(IDirect3DSurface9* source, IDirect3DSurface9* destination)
{
    const auto* from = static_cast<Surface*>(source);
    const auto* to = static_cast<Surface*>(destination);
    if(from->getPixels().getFormat().blockBytes != to->getPixels().getFormat().blockBytes || to->getBox().Right < from->getBox().Right || to->getBox().Bottom < from->getBox().Bottom)
        return D3DERR_INVALIDCALL;

    copyPixels(from->getPixels(), from->getPart(), from->getBox(), to->getPixels(), to->getPart(), 0, 0);
    return D3D_OK;
}

HRESULT Device::StretchRect(IDirect3DSurface9* source, const RECT* sourceArea, IDirect3DSurface9* destination, const RECT* area, D3DTEXTUREFILTERTYPE filter)
{
    if(!source || !destination || source == destination)
        return D3DERR_INVALIDCALL;

    const std::lock_guard lock(g_renderer);
    const auto* from = static_cast<Surface*>(source);
    const auto* to = static_cast<Surface*>(destination);
    if(from->getPixels().getFormat().isDepth()) {
        from->getPixels().copyDepth(to->getPixels());
        return D3D_OK;
    }

    // the graphics card cannot draw to every format, but such a copy never changes the size
    if(!to->getPixels().getDesc().drawable) {
        if(&from->getPixels().getFormat() != &to->getPixels().getFormat())
            return D3DERR_INVALIDCALL;

        copyPixels(from->getPixels(), from->getPart(), from->getBox(sourceArea), to->getPixels(), to->getPart(), area ? area->left : 0, area ? area->top : 0);
        return D3D_OK;
    }

    const ComPtr<ID3D11ShaderResourceView> view = from->getPixels().getPartView(from->getPart());
    to->getPixels().bindTarget(to->getPart());
    g_renderer.drawQuad(filter == D3DTEXF_LINEAR ? QUAD_COPY_SMOOTH : QUAD_COPY, {.destination = to->getArea(area), .source = from->getArea(sourceArea)}, view.Get());
    devicechild::invalidateDevices();
    return D3D_OK;
}

HRESULT Device::ColorFill(IDirect3DSurface9* surface, const RECT* area, D3DCOLOR color)
{
    const auto* to = static_cast<Surface*>(surface);
    if(!to->getPixels().getDesc().drawable)
        return D3DERR_INVALIDCALL;

    const std::lock_guard lock(g_renderer);
    to->getPixels().bindTarget(to->getPart());
    g_renderer.drawQuad(QUAD_FILL, {.destination = to->getArea(area), .color = toFloat4(color)});
    devicechild::invalidateDevices();
    return D3D_OK;
}

HRESULT Device::SetRenderTarget(DWORD index, IDirect3DSurface9* surface)
{
    if(index >= TARGET_COUNT || (!index && !surface))
        return D3DERR_INVALIDCALL;

    m_targets[index] = static_cast<Surface*>(surface);
    if(!index) {
        const D3DBOX box = m_targets[0]->getBox();
        m_state.viewport = {0, 0, box.Right, box.Bottom, 0.0f, 1.0f};
        m_state.scissor = {0, 0, static_cast<LONG>(box.Right), static_cast<LONG>(box.Bottom)};
    }

    m_changes |= CHANGED_TARGETS | CHANGED_BLENDING | CHANGED_VERTEX | CHANGED_PIXEL;
    return D3D_OK;
}

HRESULT Device::GetRenderTarget(DWORD index, IDirect3DSurface9** surface)
{
    if(index >= TARGET_COUNT)
        return D3DERR_INVALIDCALL;

    m_targets[index].copyTo(surface);
    return *surface ? D3D_OK : D3DERR_NOTFOUND;
}

HRESULT Device::SetDepthStencilSurface(IDirect3DSurface9* surface)
{
    m_depth = static_cast<Surface*>(surface);
    m_changes |= CHANGED_TARGETS | CHANGED_VERTEX;
    return D3D_OK;
}

HRESULT Device::GetDepthStencilSurface(IDirect3DSurface9** surface)
{
    m_depth.copyTo(surface);
    return *surface ? D3D_OK : D3DERR_NOTFOUND;
}

DeviceState& Device::change(const StateKey& key, uint changes)
{
    if(m_recorded)
        m_recorded->add(key);

    m_changes |= changes;
    return getChangedState();
}

HRESULT Device::SetTransform(D3DTRANSFORMSTATETYPE type, const D3DMATRIX* matrix)
{
    // the projection also decides about the fog of the pixels
    change({STATE_TRANSFORM, static_cast<uint>(type)}, type == D3DTS_PROJECTION ? CHANGED_VERTEX | CHANGED_PIXEL : CHANGED_VERTEX).transforms[type] = *matrix;
    return D3D_OK;
}

HRESULT Device::GetTransform(D3DTRANSFORMSTATETYPE type, D3DMATRIX* matrix)
{
    *matrix = m_state.getTransform(type);
    return D3D_OK;
}

HRESULT Device::MultiplyTransform(D3DTRANSFORMSTATETYPE type, const D3DMATRIX* matrix)
{
    const D3DMATRIX result = devicestate::multiply(*matrix, m_state.getTransform(type));
    return SetTransform(type, &result);
}

HRESULT Device::SetViewport(const D3DVIEWPORT9* viewport)
{
    change({STATE_VIEWPORT}, CHANGED_TARGETS | CHANGED_VERTEX).viewport = *viewport;
    return D3D_OK;
}

HRESULT Device::GetViewport(D3DVIEWPORT9* viewport)
{
    *viewport = m_state.viewport;
    return D3D_OK;
}

HRESULT Device::SetMaterial(const D3DMATERIAL9* material)
{
    if(m_recorded || std::memcmp(&m_state.material, material, sizeof(*material)) != 0)
        change({STATE_MATERIAL}, m_state.render[D3DRS_LIGHTING] ? CHANGED_VERTEX : 0).material = *material;

    return D3D_OK;
}

HRESULT Device::GetMaterial(D3DMATERIAL9* material)
{
    *material = m_state.material;
    return D3D_OK;
}

HRESULT Device::SetLight(DWORD index, const D3DLIGHT9* light)
{
    change({STATE_LIGHT, index}, m_state.render[D3DRS_LIGHTING] ? CHANGED_VERTEX : 0).lights[index].desc = *light;
    return D3D_OK;
}

HRESULT Device::GetLight(DWORD index, D3DLIGHT9* light)
{
    if(!m_state.lights.contains(index))
        return D3DERR_INVALIDCALL;

    *light = m_state.lights[index].desc;
    return D3D_OK;
}

HRESULT Device::LightEnable(DWORD index, BOOL enable)
{
    change({STATE_LIGHT_ENABLED, index}, m_state.render[D3DRS_LIGHTING] ? CHANGED_VERTEX : 0).lights[index].enabled = enable;
    return D3D_OK;
}

HRESULT Device::GetLightEnable(DWORD index, BOOL* enable)
{
    if(!m_state.lights.contains(index))
        return D3DERR_INVALIDCALL;

    *enable = m_state.lights[index].enabled ? 128 : 0; // the value of Windows
    return D3D_OK;
}

HRESULT Device::SetClipPlane(DWORD index, const float* plane)
{
    if(index >= m_state.clipPlanes.size())
        return D3DERR_INVALIDCALL;

    change({STATE_CLIP_PLANE, index}, CHANGED_VERTEX).clipPlanes[index] = {plane[0], plane[1], plane[2], plane[3]};
    return D3D_OK;
}

HRESULT Device::GetClipPlane(DWORD index, float* plane)
{
    if(index >= m_state.clipPlanes.size())
        return D3DERR_INVALIDCALL;

    std::memcpy(plane, &m_state.clipPlanes[index], sizeof(float4));
    return D3D_OK;
}

uint Device::getChanges(D3DRENDERSTATETYPE type)
{
    // those which games change most often, the others do not need to be told apart
    switch(type) {
        case D3DRS_ALPHABLENDENABLE:
        case D3DRS_SRCBLEND:
        case D3DRS_DESTBLEND:
            return CHANGED_BLENDING;
        case D3DRS_ZENABLE: // also decides whether transformed vertices are cut
            return CHANGED_DEPTH | CHANGED_VERTEX;
        case D3DRS_ZWRITEENABLE:
        case D3DRS_ZFUNC:
        case D3DRS_STENCILREF:
            return CHANGED_DEPTH;
        case D3DRS_CULLMODE:
            return CHANGED_RASTERIZER;
        case D3DRS_ALPHATESTENABLE:
        case D3DRS_ALPHAREF:
        case D3DRS_ALPHAFUNC:
        case D3DRS_TEXTUREFACTOR:
        case D3DRS_FOGCOLOR:
            return CHANGED_PIXEL;
        case D3DRS_LIGHTING:
        case D3DRS_AMBIENT:
        case D3DRS_CLIPPING:
            return CHANGED_VERTEX;
        case D3DRS_SPECULARENABLE:
        case D3DRS_FOGENABLE:
            return CHANGED_VERTEX | CHANGED_PIXEL;
        case D3DRS_SCISSORTESTENABLE:
        case D3DRS_SRGBWRITEENABLE:
            return CHANGED_TARGETS;
        default:
            return CHANGED_BLENDING | CHANGED_DEPTH | CHANGED_RASTERIZER | CHANGED_VERTEX | CHANGED_PIXEL;
    }
}

HRESULT Device::SetRenderState(D3DRENDERSTATETYPE type, DWORD value)
{
    if(type < m_state.render.size() && (m_recorded || m_state.render[type] != value))
        change({STATE_RENDER, static_cast<uint>(type)}, getChanges(type)).render[type] = value;

    return D3D_OK;
}

HRESULT Device::GetRenderState(D3DRENDERSTATETYPE type, DWORD* value)
{
    if(type >= m_state.render.size())
        return D3DERR_INVALIDCALL;

    *value = m_state.render[type];
    return D3D_OK;
}

HRESULT Device::CreateStateBlock(D3DSTATEBLOCKTYPE type, IDirect3DStateBlock9** block)
{
    *block = new StateBlock(*this, type);
    return D3D_OK;
}

HRESULT Device::BeginStateBlock()
{
    if(m_recorded)
        return D3DERR_INVALIDCALL;

    m_recorded.Attach(new StateBlock(*this));
    return D3D_OK;
}

HRESULT Device::EndStateBlock(IDirect3DStateBlock9** block)
{
    if(!m_recorded)
        return D3DERR_INVALIDCALL;

    *block = m_recorded.Detach();
    return D3D_OK;
}

HRESULT Device::GetClipStatus(D3DCLIPSTATUS9* status)
{
    *status = {0, 0xffffffff};
    return D3D_OK;
}

// returns the place of a sampler in the state, those of the vertex shader follow the ones of the pixel shader
static uint getSamplerIndex(DWORD sampler)
{
    return sampler >= D3DVERTEXTEXTURESAMPLER0 ? sampler - D3DVERTEXTEXTURESAMPLER0 + 16 : sampler;
}

HRESULT Device::GetTexture(DWORD sampler, IDirect3DBaseTexture9** texture)
{
    const uint index = getSamplerIndex(sampler);
    if(index >= DeviceState::SAMPLER_COUNT)
        return D3DERR_INVALIDCALL;

    *texture = m_state.textures[index].texture;
    if(*texture)
        (*texture)->AddRef();

    return D3D_OK;
}

// tells whether the pixel shader and its constants stay the same when one texture takes the place of the other
static bool areAlike(const Pixels& a, const Pixels& b)
{
    return
        &a.getFormat() == &b.getFormat() &&
        a.getDesc().type == b.getDesc().type &&
        a.hasColorKey() == b.hasColorKey() &&
        a.getDesc().isRefined() == b.getDesc().isRefined();
}

HRESULT Device::SetTexture(DWORD sampler, IDirect3DBaseTexture9* texture)
{
    const uint index = getSamplerIndex(sampler);
    if(index >= DeviceState::SAMPLER_COUNT)
        return D3DERR_INVALIDCALL;

    IDirect3DBaseTexture9* const last = m_state.textures[index].texture;
    if(m_recorded || last != texture) {
        const bool keepsSampler = last && texture && last->GetLOD() == texture->GetLOD();
        const bool keepsShader = last && texture && areAlike(texture::getPixels(last), texture::getPixels(texture));
        change({STATE_TEXTURE, index}, (keepsSampler ? 0 : CHANGED_SAMPLERS) | (keepsShader ? 0 : CHANGED_PIXEL)).textures[index] = texture;
    }

    return D3D_OK;
}

HRESULT Device::GetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD* value)
{
    if(stage >= m_state.stages.size() || type >= m_state.stages[0].size())
        return D3DERR_INVALIDCALL;

    *value = m_state.stages[stage][type];
    return D3D_OK;
}

HRESULT Device::SetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD value)
{
    if(stage >= m_state.stages.size() || type >= m_state.stages[0].size())
        return D3DERR_INVALIDCALL;

    const bool movesCoordinates = type == D3DTSS_TEXCOORDINDEX || type == D3DTSS_TEXTURETRANSFORMFLAGS;
    if(m_recorded || m_state.stages[stage][type] != value)
        change({STATE_STAGE, stage, static_cast<uint>(type)}, movesCoordinates ? CHANGED_VERTEX | CHANGED_PIXEL : CHANGED_PIXEL).stages[stage][type] = value;

    return D3D_OK;
}

HRESULT Device::GetSamplerState(DWORD sampler, D3DSAMPLERSTATETYPE type, DWORD* value)
{
    const uint index = getSamplerIndex(sampler);
    if(index >= DeviceState::SAMPLER_COUNT || type >= m_state.samplers[0].size())
        return D3DERR_INVALIDCALL;

    *value = m_state.samplers[index][type];
    return D3D_OK;
}

HRESULT Device::SetSamplerState(DWORD sampler, D3DSAMPLERSTATETYPE type, DWORD value)
{
    const uint index = getSamplerIndex(sampler);
    if(index >= DeviceState::SAMPLER_COUNT || type >= m_state.samplers[0].size())
        return D3DERR_INVALIDCALL;

    if(m_recorded || m_state.samplers[index][type] != value)
        change({STATE_SAMPLER, index, static_cast<uint>(type)}, type == D3DSAMP_MAGFILTER ? CHANGED_SAMPLERS | CHANGED_PIXEL : CHANGED_SAMPLERS).samplers[index][type] = value;

    return D3D_OK;
}

HRESULT Device::ValidateDevice(DWORD* passes)
{
    *passes = 1;
    return D3D_OK;
}

HRESULT Device::SetPaletteEntries(UINT number, const PALETTEENTRY* entries)
{
    const std::lock_guard lock(g_renderer);
    std::transform(entries, entries + 256, m_palettes[number].begin(), [](const PALETTEENTRY& entry) { return entry.peFlags << 24 | entry.peRed << 16 | entry.peGreen << 8 | entry.peBlue; });
    return D3D_OK;
}

HRESULT Device::GetPaletteEntries(UINT number, PALETTEENTRY* entries)
{
    const std::lock_guard lock(g_renderer);
    std::ranges::transform(m_palettes[number], entries, [](uint32 color) { return PALETTEENTRY(color >> 16 & 0xff, color >> 8 & 0xff, color & 0xff, color >> 24); });
    return D3D_OK;
}

HRESULT Device::SetCurrentTexturePalette(UINT number)
{
    change({STATE_PALETTE}, 0).palette = number;
    return D3D_OK;
}

HRESULT Device::GetCurrentTexturePalette(UINT* number)
{
    *number = m_state.palette;
    return D3D_OK;
}

HRESULT Device::SetScissorRect(const RECT* area)
{
    change({STATE_SCISSOR}, CHANGED_TARGETS).scissor = *area;
    return D3D_OK;
}

HRESULT Device::GetScissorRect(RECT* area)
{
    *area = m_state.scissor;
    return D3D_OK;
}

HRESULT Device::CreateVertexDeclaration(const D3DVERTEXELEMENT9* elements, IDirect3DVertexDeclaration9** declaration)
{
    *declaration = new VertexDeclaration(this, elements);
    return D3D_OK;
}

HRESULT Device::SetVertexDeclaration(IDirect3DVertexDeclaration9* declaration)
{
    auto* const next = static_cast<VertexDeclaration*>(declaration);
    const VertexDeclaration* const last = m_state.declaration.get();
    if(m_recorded || last != next) {
        // only vertices which are transformed already ignore the viewport
        const bool keepsViewport = last && next && last->isTransformed() == next->isTransformed();
        change({STATE_DECLARATION}, CHANGED_LAYOUT | CHANGED_VERTEX | (keepsViewport ? 0 : CHANGED_TARGETS)).declaration = next;
    }

    return D3D_OK;
}

HRESULT Device::GetVertexDeclaration(IDirect3DVertexDeclaration9** declaration)
{
    m_state.declaration.copyTo(declaration);
    return D3D_OK;
}

HRESULT Device::SetFVF(DWORD fvf)
{
    if(!fvf || (!m_recorded && m_state.getFvf() == fvf))
        return D3D_OK;

    return SetVertexDeclaration(&getDeclaration(fvf));
}

VertexDeclaration& Device::getDeclaration(DWORD fvf)
{
    auto& declaration = m_declarations[fvf];
    if(!declaration)
        declaration.attach(new VertexDeclaration(this, fvf));

    return *declaration.get();
}

HRESULT Device::GetFVF(DWORD* fvf)
{
    *fvf = m_state.getFvf();
    return D3D_OK;
}

HRESULT Device::CreateVertexShader(const DWORD* function, IDirect3DVertexShader9** shader)
{
    if(!function || (*function & 0xffff0000) != 0xfffe0000)
        return D3DERR_INVALIDCALL;

    *shader = new VertexShader(this, function);
    return D3D_OK;
}

HRESULT Device::SetVertexShader(IDirect3DVertexShader9* shader)
{
    if(m_recorded || m_state.vertexShader.get() != shader)
        change({STATE_VERTEX_SHADER}, CHANGED_LAYOUT | CHANGED_VERTEX).vertexShader = static_cast<VertexShader*>(shader);

    return D3D_OK;
}

HRESULT Device::GetVertexShader(IDirect3DVertexShader9** shader)
{
    m_state.vertexShader.copyTo(shader);
    return D3D_OK;
}

HRESULT Device::CreatePixelShader(const DWORD* function, IDirect3DPixelShader9** shader)
{
    if(!function || (*function & 0xffff0000) != 0xffff0000)
        return D3DERR_INVALIDCALL;

    *shader = new PixelShader(this, function);
    return D3D_OK;
}

HRESULT Device::SetPixelShader(IDirect3DPixelShader9* shader)
{
    if(m_recorded || m_state.pixelShader.get() != shader)
        change({STATE_PIXEL_SHADER}, CHANGED_PIXEL).pixelShader = static_cast<PixelShader*>(shader);

    return D3D_OK;
}

HRESULT Device::GetPixelShader(IDirect3DPixelShader9** shader)
{
    m_state.pixelShader.copyTo(shader);
    return D3D_OK;
}

template<typename T, size_t N>
HRESULT Device::setConstants(StateKind kind, std::array<T, N>& values, uint start, const void* data, uint count)
{
    if(start > N || count > N - start)
        return D3DERR_INVALIDCALL;

    if(m_recorded) {
        for(uint i = 0; i < count; i++)
            m_recorded->add({kind, start + i});
    }

    std::memcpy(values.data() + start, data, count * sizeof(T));

    // the kinds of the vertex shader come first
    m_changes |= kind <= STATE_VERTEX_BOOLEAN ? CHANGED_VERTEX : CHANGED_PIXEL;
    return D3D_OK;
}

template<typename T, size_t N>
static HRESULT getConstants(const std::array<T, N>& values, uint start, void* data, uint count)
{
    if(start > N || count > N - start)
        return D3DERR_INVALIDCALL;

    std::memcpy(data, values.data() + start, count * sizeof(T));
    return D3D_OK;
}

HRESULT Device::SetVertexShaderConstantF(UINT start, const float* data, UINT count)
{
    return setConstants(STATE_VERTEX_FLOAT, getChangedState().vertexConstants.floats, start, data, count);
}

HRESULT Device::GetVertexShaderConstantF(UINT start, float* data, UINT count)
{
    return getConstants(m_state.vertexConstants.floats, start, data, count);
}

HRESULT Device::SetVertexShaderConstantI(UINT start, const int* data, UINT count)
{
    return setConstants(STATE_VERTEX_INTEGER, getChangedState().vertexConstants.integers, start, data, count);
}

HRESULT Device::GetVertexShaderConstantI(UINT start, int* data, UINT count)
{
    return getConstants(m_state.vertexConstants.integers, start, data, count);
}

HRESULT Device::SetVertexShaderConstantB(UINT start, const BOOL* data, UINT count)
{
    return setConstants(STATE_VERTEX_BOOLEAN, getChangedState().vertexConstants.booleans, start, data, count);
}

HRESULT Device::GetVertexShaderConstantB(UINT start, BOOL* data, UINT count)
{
    return getConstants(m_state.vertexConstants.booleans, start, data, count);
}

HRESULT Device::SetPixelShaderConstantF(UINT start, const float* data, UINT count)
{
    return setConstants(STATE_PIXEL_FLOAT, getChangedState().pixelConstants.floats, start, data, count);
}

HRESULT Device::GetPixelShaderConstantF(UINT start, float* data, UINT count)
{
    return getConstants(m_state.pixelConstants.floats, start, data, count);
}

HRESULT Device::SetPixelShaderConstantI(UINT start, const int* data, UINT count)
{
    return setConstants(STATE_PIXEL_INTEGER, getChangedState().pixelConstants.integers, start, data, count);
}

HRESULT Device::GetPixelShaderConstantI(UINT start, int* data, UINT count)
{
    return getConstants(m_state.pixelConstants.integers, start, data, count);
}

HRESULT Device::SetPixelShaderConstantB(UINT start, const BOOL* data, UINT count)
{
    return setConstants(STATE_PIXEL_BOOLEAN, getChangedState().pixelConstants.booleans, start, data, count);
}

HRESULT Device::GetPixelShaderConstantB(UINT start, BOOL* data, UINT count)
{
    return getConstants(m_state.pixelConstants.booleans, start, data, count);
}

HRESULT Device::SetStreamSource(UINT index, IDirect3DVertexBuffer9* buffer, UINT offset, UINT stride)
{
    if(index >= m_state.streams.size())
        return D3DERR_INVALIDCALL;

    Stream& stream = change({STATE_STREAM, index}, 0).streams[index];
    stream.buffer = static_cast<VertexBuffer*>(buffer);
    stream.offset = offset;
    stream.stride = stride;
    return D3D_OK;
}

HRESULT Device::GetStreamSource(UINT index, IDirect3DVertexBuffer9** buffer, UINT* offset, UINT* stride)
{
    if(index >= m_state.streams.size())
        return D3DERR_INVALIDCALL;

    const Stream& stream = m_state.streams[index];
    stream.buffer.copyTo(buffer);
    *offset = stream.offset;
    *stride = stream.stride;
    return D3D_OK;
}

HRESULT Device::SetStreamSourceFreq(UINT index, UINT frequency)
{
    if(index >= m_state.streams.size())
        return D3DERR_INVALIDCALL;

    change({STATE_STREAM_FREQUENCY, index}, CHANGED_LAYOUT).streams[index].frequency = frequency;
    return D3D_OK;
}

HRESULT Device::GetStreamSourceFreq(UINT index, UINT* frequency)
{
    if(index >= m_state.streams.size())
        return D3DERR_INVALIDCALL;

    *frequency = m_state.streams[index].frequency;
    return D3D_OK;
}

HRESULT Device::GetIndices(IDirect3DIndexBuffer9** buffer)
{
    m_state.indices.copyTo(buffer);
    return D3D_OK;
}

HRESULT Device::CreateQuery(D3DQUERYTYPE type, IDirect3DQuery9** query)
{
    if(!Query::isSupported(type))
        return D3DERR_NOTAVAILABLE;

    // a game passes nothing to find out whether the type is supported
    if(query)
        *query = new Query(this, type);

    return D3D_OK;
}

HRESULT Device::GetGPUThreadPriority(INT* priority)
{
    *priority = 0;
    return D3D_OK;
}

HRESULT Device::GetMaximumFrameLatency(UINT* latency)
{
    *latency = 3;
    return D3D_OK;
}

HRESULT Device::GetDisplayModeEx(UINT, D3DDISPLAYMODEEX* mode, D3DDISPLAYROTATION* rotation)
{
    return m_direct3D->GetAdapterDisplayModeEx(0, mode, rotation);
}
