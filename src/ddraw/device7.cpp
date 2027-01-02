/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "device7.h"
#include "directdraw.h"
#include <d3d9/direct3d.h>

#include <algorithm>

static uint getPrimitiveCount(d3d7::D3DPRIMITIVETYPE type, uint vertexCount)
{
    switch(type) {
        using enum d3d7::D3DPRIMITIVETYPE;
        case D3DPT_LINELIST:
            return vertexCount / 2;
        case D3DPT_LINESTRIP:
            return std::max(vertexCount, 1u) - 1;
        case D3DPT_TRIANGLELIST:
            return vertexCount / 3;
        case D3DPT_TRIANGLESTRIP:
        case D3DPT_TRIANGLEFAN:
            return std::max(vertexCount, 2u) - 2;
        default:
            return vertexCount;
    }
}

// Direct3D 9 has more than one matrix for the world, their numbers start behind the others
static D3DTRANSFORMSTATETYPE toTransform9(DWORD type)
{
    switch(type) {
        using enum d3d7::D3DTRANSFORMSTATETYPE;
        case D3DTRANSFORMSTATE_WORLD:
            return D3DTS_WORLD;
        case D3DTRANSFORMSTATE_WORLD1:
            return D3DTS_WORLD1;
        case D3DTRANSFORMSTATE_WORLD2:
            return D3DTS_WORLD2;
        case D3DTRANSFORMSTATE_WORLD3:
            return D3DTS_WORLD3;
        default:
            return static_cast<D3DTRANSFORMSTATETYPE>(type);
    }
}

// returns the state which takes the place of a light state, nothing for those which have none
static DWORD toRenderState(DWORD lightState)
{
    switch(lightState) {
        using enum d3d7::D3DLIGHTSTATETYPE;
        case D3DLIGHTSTATE_AMBIENT:
            return D3DRS_AMBIENT;
        case D3DLIGHTSTATE_FOGMODE:
            return D3DRS_FOGVERTEXMODE;
        case D3DLIGHTSTATE_FOGSTART:
            return D3DRS_FOGSTART;
        case D3DLIGHTSTATE_FOGEND:
            return D3DRS_FOGEND;
        case D3DLIGHTSTATE_FOGDENSITY:
            return D3DRS_FOGDENSITY;
        case D3DLIGHTSTATE_COLORVERTEX:
            return D3DRS_COLORVERTEX;
        default:
            return 0;
    }
}

// only one kind of device leaves the vertices to the graphics card
Device7::Device7(DirectDraw& directDraw, Surface7& target, const GUID& id, DWORD version) : m_directDraw(&directDraw), m_native(DirectDraw::createNativeDevice(id == d3d7::IID_IDirect3DTnLHalDevice ? D3DCREATE_HARDWARE_VERTEXPROCESSING : D3DCREATE_SOFTWARE_VERTEXPROCESSING)), m_id(id), m_version(version), m_interfaces(*this, *this, *this, *this)
{
    setRenderTarget(&target);
    m_native->GetTransform(D3DTS_PROJECTION, &m_projection);
    m_native->SetRenderState(D3DRS_ZENABLE, target.findAttached({DDSCAPS_ZBUFFER}) != nullptr);
    m_native->SetRenderState(D3DRS_SPECULARENABLE, version < 3);

    // every stage starts with the first coordinates
    for(uint i = 0; i < m_native->getState().stages.size(); i++)
        m_native->SetTextureStageState(i, D3DTSS_TEXCOORDINDEX, 0);

    // points always have the size of a pixel, some vertices have something else at the place of their size
    m_native->SetRenderState(D3DRS_POINTSIZE_MAX, std::bit_cast<DWORD>(1.0f));
    if(version < 7)
        setRenderState(d3d7::D3DRENDERSTATE_TEXTUREMAPBLEND, d3d7::D3DTBLEND_MODULATE);
}

Device7::~Device7()
{
    // the game can keep them longer than the device
    for(const auto& viewport : m_viewports)
        viewport->setDevice(nullptr);
}

d3d7::D3DDEVICEDESC7 Device7::createDesc(const GUID& id)
{
    D3DCAPS9 caps;
    Direct3D(false).GetDeviceCaps(0, D3DDEVTYPE_HAL, &caps);

    // the drivers of the time could do some things more, which matter no longer or which the library does,
    // the masks leave out what Direct3D 9 has added
    d3d7::D3DPRIMCAPS primitives = {sizeof(primitives)};
    primitives.dwMiscCaps = D3DPMISCCAPS_MASKZ | D3DPMISCCAPS_CULLNONE | D3DPMISCCAPS_CULLCW | D3DPMISCCAPS_CULLCCW;
    primitives.dwRasterCaps = (caps.RasterCaps & 0x3fffff) | D3DPRASTERCAPS_DITHER | D3DPRASTERCAPS_SUBPIXEL | D3DPRASTERCAPS_ZBIAS;
    primitives.dwZCmpCaps = caps.ZCmpCaps;
    primitives.dwSrcBlendCaps = primitives.dwDestBlendCaps = caps.SrcBlendCaps & 0x1fff;
    primitives.dwAlphaCmpCaps = caps.AlphaCmpCaps;
    primitives.dwShadeCaps = caps.ShadeCaps | D3DPSHADECAPS_COLORFLATRGB | D3DPSHADECAPS_SPECULARFLATRGB | D3DPSHADECAPS_ALPHAFLATBLEND | D3DPSHADECAPS_FOGFLAT;

    primitives.dwTextureCaps =
        D3DPTEXTURECAPS_PERSPECTIVE |
        D3DPTEXTURECAPS_ALPHA |
        D3DPTEXTURECAPS_TRANSPARENCY |
        D3DPTEXTURECAPS_TEXREPEATNOTSCALEDBYSIZE |
        D3DPTEXTURECAPS_ALPHAPALETTE |
        D3DPTEXTURECAPS_PROJECTED |
        D3DPTEXTURECAPS_CUBEMAP;

    primitives.dwTextureFilterCaps =
        caps.TextureFilterCaps |
        D3DPTFILTERCAPS_NEAREST |
        D3DPTFILTERCAPS_LINEAR |
        D3DPTFILTERCAPS_MIPNEAREST |
        D3DPTFILTERCAPS_MIPLINEAR |
        D3DPTFILTERCAPS_LINEARMIPNEAREST |
        D3DPTFILTERCAPS_LINEARMIPLINEAR;

    primitives.dwTextureBlendCaps =
        D3DPTBLENDCAPS_DECAL |
        D3DPTBLENDCAPS_MODULATE |
        D3DPTBLENDCAPS_DECALALPHA |
        D3DPTBLENDCAPS_MODULATEALPHA |
        D3DPTBLENDCAPS_COPY |
        D3DPTBLENDCAPS_ADD;

    primitives.dwTextureAddressCaps = caps.TextureAddressCaps & 0x1f;

    d3d7::D3DDEVICEDESC7 desc = {};
    desc.dwDevCaps = (caps.DevCaps & ~D3DDEVCAPS_PUREDEVICE) | D3DDEVCAPS_FLOATTLVERTEX;
    if(id != d3d7::IID_IDirect3DTnLHalDevice)
        desc.dwDevCaps &= ~D3DDEVCAPS_HWTRANSFORMANDLIGHT;

    desc.dpcLineCaps = desc.dpcTriCaps = primitives;
    desc.dwDeviceRenderBitDepth = DDBD_16 | DDBD_32;
    desc.dwDeviceZBufferBitDepth = DDBD_16 | DDBD_24 | DDBD_32;

    desc.dwMinTextureWidth = desc.dwMinTextureHeight = 1;
    // some games have tables which end at the largest texture of their time
    desc.dwMaxTextureWidth = desc.dwMaxTextureHeight = desc.dwMaxTextureRepeat = desc.dwMaxTextureAspectRatio = 2048;
    desc.dwMaxAnisotropy = caps.MaxAnisotropy;

    desc.dvGuardBandLeft = caps.GuardBandLeft;
    desc.dvGuardBandTop = caps.GuardBandTop;
    desc.dvGuardBandRight = caps.GuardBandRight;
    desc.dvGuardBandBottom = caps.GuardBandBottom;

    desc.dwStencilCaps = caps.StencilCaps & 0xff;
    desc.dwFVFCaps = 8;
    desc.dwTextureOpCaps = caps.TextureOpCaps & 0xffffff;
    desc.wMaxTextureBlendStages = desc.wMaxSimultaneousTextures = 8;
    desc.dwMaxActiveLights = caps.MaxActiveLights;
    desc.dvMaxVertexW = caps.MaxVertexW;
    desc.deviceGUID = id;
    desc.wMaxUserClipPlanes = static_cast<WORD>(caps.MaxUserClipPlanes);
    desc.wMaxVertexBlendMatrices = static_cast<WORD>(caps.MaxVertexBlendMatrices);
    desc.dwVertexProcessingCaps = (caps.VertexProcessingCaps & 0x3f) | D3DVTXPCAPS_VERTEXFOG;
    return desc;
}

d3d7::D3DDEVICEDESC Device7::createOldDesc(const GUID& id, bool hardware, DWORD version)
{
    // the structure has grown with the versions, one without flags describes nothing
    d3d7::D3DDEVICEDESC desc = {version == 1 ? offsetof(d3d7::D3DDEVICEDESC, dwMinTextureWidth) : version == 2 ? offsetof(d3d7::D3DDEVICEDESC, dwMaxTextureRepeat) : sizeof(desc)};
    const bool isHardware = id != d3d7::IID_IDirect3DRGBDevice;
    if(hardware != isHardware)
        return desc;

    const d3d7::D3DDEVICEDESC7 source = createDesc(id);

    desc.dwFlags =
        D3DDD_COLORMODEL |
        D3DDD_DEVCAPS |
        D3DDD_TRANSFORMCAPS |
        D3DDD_LIGHTINGCAPS |
        D3DDD_BCLIPPING |
        D3DDD_LINECAPS |
        D3DDD_TRICAPS |
        D3DDD_DEVICERENDERBITDEPTH |
        D3DDD_DEVICEZBUFFERBITDEPTH |
        D3DDD_MAXBUFFERSIZE |
        D3DDD_MAXVERTEXCOUNT;

    desc.dcmColorModel = D3DCOLOR_RGB;
    desc.dwDevCaps = source.dwDevCaps;
    desc.dtcTransformCaps = {sizeof(desc.dtcTransformCaps), D3DTRANSFORMCAPS_CLIP};
    desc.bClipping = TRUE;
    desc.dlcLightingCaps = {sizeof(desc.dlcLightingCaps), D3DLIGHTCAPS_POINT | D3DLIGHTCAPS_SPOT | D3DLIGHTCAPS_DIRECTIONAL, D3DLIGHTINGMODEL_RGB, 0};
    desc.dpcLineCaps = source.dpcLineCaps;
    desc.dpcTriCaps = source.dpcTriCaps;
    desc.dwDeviceRenderBitDepth = source.dwDeviceRenderBitDepth;
    desc.dwDeviceZBufferBitDepth = source.dwDeviceZBufferBitDepth;
    desc.dwMaxVertexCount = 1024;

    desc.dwMinTextureWidth = source.dwMinTextureWidth;
    desc.dwMinTextureHeight = source.dwMinTextureHeight;
    desc.dwMaxTextureWidth = source.dwMaxTextureWidth;
    desc.dwMaxTextureHeight = source.dwMaxTextureHeight;
    desc.dwMaxTextureRepeat = source.dwMaxTextureRepeat;
    desc.dwMaxTextureAspectRatio = source.dwMaxTextureAspectRatio;
    desc.dwMaxAnisotropy = source.dwMaxAnisotropy;

    desc.dvGuardBandLeft = source.dvGuardBandLeft;
    desc.dvGuardBandTop = source.dvGuardBandTop;
    desc.dvGuardBandRight = source.dvGuardBandRight;
    desc.dvGuardBandBottom = source.dvGuardBandBottom;

    desc.dwStencilCaps = source.dwStencilCaps;
    desc.dwFVFCaps = source.dwFVFCaps;
    desc.dwTextureOpCaps = source.dwTextureOpCaps;
    desc.wMaxTextureBlendStages = source.wMaxTextureBlendStages;
    desc.wMaxSimultaneousTextures = source.wMaxSimultaneousTextures;
    return desc;
}

bool Device7::isDevice(const GUID& id)
{
    return
        id == d3d7::IID_IDirect3DHALDevice ||
        id == d3d7::IID_IDirect3DTnLHalDevice ||
        id == d3d7::IID_IDirect3DRGBDevice ||
        id == d3d7::IID_IDirect3DMMXDevice ||
        id == d3d7::IID_IDirect3DRampDevice ||
        id == d3d7::IID_IDirect3DRefDevice;
}

HRESULT Device7::QueryInterface(REFIID id, void** object)
{
    // the device of version 1 is a part of its surface
    const HRESULT result = comobject::queryInterface(m_interfaces, id, object);
    return FAILED(result) && m_version == 1 && !isDevice(id) ? m_target->QueryInterface(id, object) : result;
}

ULONG Device7::Release()
{
    const ULONG references = --m_references;
    if(!references)
        delete this;

    return references;
}

HRESULT Device7::setRenderTarget(Surface7* target)
{
    if(!target || !target->getPixels().getDesc().drawable)
        return DDERR_INVALIDPARAMS;

    // the viewport does not start over like in Direct3D 9
    const D3DVIEWPORT9 viewport = m_native->getState().viewport;
    target->prepareDrawing();
    m_native->SetRenderTarget(0, &target->getNative());
    if(m_target)
        m_native->SetViewport(&viewport);

    m_target = target;
    updateDepth();
    return D3D_OK;
}

void Device7::updateDepth()
{
    const Surface7* depth = m_target->findAttached({DDSCAPS_ZBUFFER});
    m_native->SetDepthStencilSurface(depth ? &depth->getNative() : nullptr);
}

HRESULT Device7::clear(std::span<const D3DRECT> areas, DWORD flags, D3DCOLOR color, float z, DWORD stencil)
{
    updateDepth();

    // this only fails when the depth buffer which it shall clear is not there
    return SUCCEEDED(m_native->Clear(static_cast<DWORD>(areas.size()), areas.data(), flags, color, z, stencil)) ? D3D_OK : D3DERR_ZBUFFER_NOTPRESENT;
}

HRESULT Device7::setRenderState(DWORD type, DWORD value)
{
    // version 7 has no case, it does not know these numbers any more
    switch(m_version == 7 ? 0 : type) {
        using enum d3d7::D3DRENDERSTATETYPE;
        case D3DRENDERSTATE_TEXTUREHANDLE: {
            // a handle does not keep the texture alive
            Surface7* texture = m_directDraw->findSurface(value);
            m_native->SetTexture(0, texture ? texture->getTexture() : nullptr);
            break;
        }

        case D3DRENDERSTATE_TEXTUREMAPBLEND:
            if(value != m_native->getState().render[type] && !m_hiddenStage)
                m_hiddenStage = m_native->getState().stages[0];
            break;
        case D3DRENDERSTATE_TEXTUREADDRESS:
            setStageState(0, d3d7::D3DTSS_ADDRESS, value);
            break;
        case D3DRENDERSTATE_TEXTUREADDRESSU:
            setStageState(0, d3d7::D3DTSS_ADDRESSU, value);
            break;
        case D3DRENDERSTATE_TEXTUREADDRESSV:
            setStageState(0, d3d7::D3DTSS_ADDRESSV, value);
            break;
        case D3DRENDERSTATE_BORDERCOLOR:
            setStageState(0, d3d7::D3DTSS_BORDERCOLOR, value);
            break;
        case D3DRENDERSTATE_MIPMAPLODBIAS:
            setStageState(0, d3d7::D3DTSS_MIPMAPLODBIAS, value);
            break;
        case D3DRENDERSTATE_ANISOTROPY:
            setStageState(0, d3d7::D3DTSS_MAXANISOTROPY, value);
            break;

        // one number stands for both filters: within a level and, from the third one on, between the levels
        case D3DRENDERSTATE_TEXTUREMAG:
            setStageState(0, d3d7::D3DTSS_MAGFILTER, value % 2 ? d3d7::D3DTFG_POINT : d3d7::D3DTFG_LINEAR);
            break;
        case D3DRENDERSTATE_TEXTUREMIN:
            setStageState(0, d3d7::D3DTSS_MIPFILTER, value < d3d7::D3DFILTER_MIPNEAREST ? d3d7::D3DTFP_NONE : value < d3d7::D3DFILTER_LINEARMIPNEAREST ? d3d7::D3DTFP_POINT : d3d7::D3DTFP_LINEAR);
            setStageState(0, d3d7::D3DTSS_MINFILTER, value % 2 ? d3d7::D3DTFN_POINT : d3d7::D3DTFN_LINEAR);
            break;
        default:
            return m_native->SetRenderState(static_cast<D3DRENDERSTATETYPE>(type), value);
    }

    // the device of Direct3D 9 does not know them either and only remembers the values for the game
    m_native->getState().render[type] = value;
    updateBlending();
    return D3D_OK;
}

HRESULT Device7::setStageState(DWORD stage, DWORD type, DWORD value)
{
    if(type == d3d7::D3DTSS_ADDRESS) {
        m_native->SetSamplerState(stage, D3DSAMP_ADDRESSU, value);
        return m_native->SetSamplerState(stage, D3DSAMP_ADDRESSV, value);
    }

    const D3DSAMPLERSTATETYPE sampler = devicestate::findSamplerState(type);
    if(!sampler) {
        // an operation of the game ends the blend mode as soon as it changes
        if(isHidden(stage, type)) {
            if(value == (*m_hiddenStage)[type])
                return D3D_OK;

            for(uint i = D3DTSS_COLOROP; i <= D3DTSS_ALPHAARG2; i++)
                m_native->SetTextureStageState(0, static_cast<D3DTEXTURESTAGESTATETYPE>(i), (*m_hiddenStage)[i]);

            m_hiddenStage.reset();
        }

        return m_native->SetTextureStageState(stage, static_cast<D3DTEXTURESTAGESTATETYPE>(type), value);
    }

    // the filters had other numbers
    if(type == d3d7::D3DTSS_MAGFILTER)
        value = value == d3d7::D3DTFG_ANISOTROPIC ? D3DTEXF_ANISOTROPIC : std::min<DWORD>(value, D3DTEXF_LINEAR);
    else if(type == d3d7::D3DTSS_MIPFILTER)
        value = value ? value - 1 : D3DTEXF_NONE;

    return m_native->SetSamplerState(stage, sampler, value);
}

HRESULT Device7::getStageState(DWORD stage, DWORD type, DWORD* value) const
{
    if(isHidden(stage, type)) {
        *value = (*m_hiddenStage)[type];
        return D3D_OK;
    }

    const D3DSAMPLERSTATETYPE sampler = type == d3d7::D3DTSS_ADDRESS ? D3DSAMP_ADDRESSU : devicestate::findSamplerState(type);
    if(!sampler)
        return m_native->GetTextureStageState(stage, static_cast<D3DTEXTURESTAGESTATETYPE>(type), value);

    const HRESULT result = m_native->GetSamplerState(stage, sampler, value);
    if(type == d3d7::D3DTSS_MAGFILTER && *value == D3DTEXF_ANISOTROPIC)
        *value = d3d7::D3DTFG_ANISOTROPIC;
    else if(type == d3d7::D3DTSS_MIPFILTER)
        ++*value;

    return result;
}

HRESULT Device7::setLightState(DWORD type, DWORD value)
{
    if(type == d3d7::D3DLIGHTSTATE_MATERIAL)
        m_material = value;

    const DWORD state = toRenderState(type);
    return state ? setRenderState(state, value) : D3D_OK;
}

HRESULT Device7::getLightState(DWORD type, DWORD* value) const
{
    const DWORD state = toRenderState(type);
    if(state)
        return getRenderState(state, value);

    *value = type == d3d7::D3DLIGHTSTATE_MATERIAL ? m_material : D3DCOLOR_RGB;
    return D3D_OK;
}

HRESULT Device7::setTexture(DWORD stage, Surface7* texture)
{
    m_textures[stage] = texture;
    const HRESULT result = m_native->SetTexture(stage, texture ? texture->getTexture() : nullptr);
    updateBlending();
    return result;
}

Surface7* Device7::getTexture(DWORD stage) const
{
    const auto& texture = m_native->getState().textures[stage].use;
    return texture ? static_cast<Surface7*>(texture->wrapper.get()) : nullptr;
}

void Device7::updateBlending()
{
    if(!m_hiddenStage)
        return;

    // the first argument is the texture and the second one the color of the vertices
    const Surface7* texture = getTexture(0);
    DWORD color = D3DTOP_MODULATE, alpha = D3DTOP_SELECTARG2;
    switch(m_native->getState().render[d3d7::D3DRENDERSTATE_TEXTUREMAPBLEND]) {
        using enum d3d7::D3DTEXTUREBLEND;
        case D3DTBLEND_DECAL:
        case D3DTBLEND_DECALMASK:
        case D3DTBLEND_COPY:
            color = alpha = D3DTOP_SELECTARG1;
            break;
        case D3DTBLEND_MODULATE:
        case D3DTBLEND_MODULATEMASK:
            if(texture && texture->hasAlpha())
                alpha = D3DTOP_SELECTARG1;
            break;
        case D3DTBLEND_DECALALPHA:
            color = D3DTOP_BLENDTEXTUREALPHA;
            break;
        case D3DTBLEND_MODULATEALPHA:
            alpha = D3DTOP_MODULATE;
            break;
        case D3DTBLEND_ADD:
            color = D3DTOP_ADD;
            break;
    }

    m_native->SetTextureStageState(0, D3DTSS_COLOROP, color);
    m_native->SetTextureStageState(0, D3DTSS_ALPHAOP, alpha);
    for(const D3DTEXTURESTAGESTATETYPE argument : {D3DTSS_COLORARG1, D3DTSS_ALPHAARG1})
        m_native->SetTextureStageState(0, argument, D3DTA_TEXTURE);
    for(const D3DTEXTURESTAGESTATETYPE argument : {D3DTSS_COLORARG2, D3DTSS_ALPHAARG2})
        m_native->SetTextureStageState(0, argument, D3DTA_DIFFUSE);
}

HRESULT Device7::setTransform(DWORD type, const D3DMATRIX* matrix)
{
    if(type == d3d7::D3DTRANSFORMSTATE_PROJECTION && m_version < 7) {
        m_projection = *matrix;
        updateProjection();
        return D3D_OK;
    }

    const HRESULT result = m_native->SetTransform(toTransform9(type), matrix);
    if(type == d3d7::D3DTRANSFORMSTATE_WORLD && m_viewport)
        updateLights();

    return result;
}

HRESULT Device7::getTransform(DWORD type, D3DMATRIX* matrix) const
{
    if(type != d3d7::D3DTRANSFORMSTATE_PROJECTION || m_version == 7)
        return m_native->GetTransform(toTransform9(type), matrix);

    *matrix = m_projection;
    return D3D_OK;
}

HRESULT Device7::multiplyTransform(DWORD type, const D3DMATRIX* matrix)
{
    D3DMATRIX current;
    getTransform(type, &current);
    const D3DMATRIX result = devicestate::multiply(*matrix, current);
    return setTransform(type, &result);
}

void Device7::updateProjection()
{
    const D3DMATRIX projection = m_viewport ? devicestate::multiply(m_projection, m_viewport->getClipMatrix()) : m_projection;
    m_native->SetTransform(D3DTS_PROJECTION, &projection);
}

HRESULT Device7::addViewport(Viewport3* viewport)
{
    viewport->setDevice(this);
    m_viewports.push_back(viewport);
    return D3D_OK;
}

HRESULT Device7::deleteViewport(Viewport3* viewport)
{
    if(viewport == m_viewport)
        m_viewport = nullptr;

    viewport->setDevice(nullptr);
    return std::erase_if(m_viewports, [&](const ComPtr<Viewport3>& entry) { return entry.Get() == viewport; }) ? D3D_OK : DDERR_INVALIDPARAMS;
}

HRESULT Device7::setCurrentViewport(Viewport3* viewport)
{
    if(!viewport || !std::ranges::contains(m_viewports, viewport, &ComPtr<Viewport3>::Get))
        return DDERR_INVALIDPARAMS;

    if(std::exchange(m_viewport, viewport) != viewport)
        viewportChanged(*viewport);

    return D3D_OK;
}

void Device7::viewportChanged(const Viewport3& viewport)
{
    if(&viewport != m_viewport)
        return;

    const D3DVIEWPORT9 native = viewport.toViewport9();
    m_native->SetViewport(&native);
    updateProjection();

    // the lights of the last viewport go off
    for(auto& [index, light] : m_native->getState().lights)
        light.enabled = false;

    updateLights();
}

void Device7::updateLights()
{
    DWORD index = 0;
    for(const auto& light : m_viewport->getLights()) {
        const D3DLIGHT9 desc = light->toLight9(m_native->getState().getTransform(D3DTS_WORLD));
        m_native->SetLight(index, &desc);
        m_native->LightEnable(index++, light->isActive());
    }
}

DWORD Device7::prepareLighting(DWORD fvf, DWORD flags)
{
    if(m_version == 7)
        return m_native->getState().render[D3DRS_LIGHTING];

    // the old versions only light vertices with a normal, and only when there is a material
    const bool canLight = fvf & D3DFVF_NORMAL && !(flags & D3DDP_DONOTLIGHT);
    const D3DMATERIAL9* material = canLight ? m_directDraw->findMaterial(m_material) : nullptr;
    if(material)
        m_native->SetMaterial(material);

    return material != nullptr;
}

void Device7::prepare(DWORD fvf, DWORD flags)
{
    const DeviceState& state = m_native->getState();
    for(uint i = 0; i < state.stages.size(); i++) {
        if(Surface7* texture = getTexture(i))
            texture->prepareTexture(state.render[d3d7::D3DRENDERSTATE_COLORKEYENABLE]);
    }

    m_native->SetFVF(fvf);
    m_native->SetRenderState(D3DRS_LIGHTING, prepareLighting(fvf, flags));

    // the versions before 7 let a game tell with every call that it has clipped its vertices itself
    if(m_version < 7)
        m_native->SetRenderState(D3DRS_CLIPPING, !(flags & D3DDP_DONOTCLIP));
}

HRESULT Device7::draw(d3d7::D3DPRIMITIVETYPE type, DWORD fvf, const void* vertices, DWORD vertexCount, DWORD flags, std::span<const WORD> indices)
{
    prepare(fvf, flags);
    const uint stride = m_native->getDeclaration(fvf).getStride();
    const auto native = static_cast<D3DPRIMITIVETYPE>(type);
    if(indices.data())
        return m_native->DrawIndexedPrimitiveUP(native, 0, vertexCount, getPrimitiveCount(type, static_cast<uint>(indices.size())), indices.data(), D3DFMT_INDEX16, vertices, stride);

    return m_native->DrawPrimitiveUP(native, getPrimitiveCount(type, vertexCount), vertices, stride);
}

HRESULT Device7::drawStrided(d3d7::D3DPRIMITIVETYPE type, DWORD fvf, const d3d7::D3DDRAWPRIMITIVESTRIDEDDATA& data, DWORD vertexCount, DWORD flags, std::span<const WORD> indices)
{
    // the values of a vertex come from different places
    const VertexDeclaration& declaration = m_native->getDeclaration(fvf);
    const uint stride = declaration.getStride();
    std::vector<uint8> vertices(vertexCount * stride);

    const auto copy = [&](const d3d7::D3DDP_PTRSTRIDE& source, uint usage, uint index) {
        const D3DVERTEXELEMENT9* element = declaration.findElement(usage, index);
        for(DWORD i = 0; element && i < vertexCount; i++)
            std::memcpy(&vertices[i * stride + element->Offset], static_cast<const uint8*>(source.lpvData) + i * source.dwStride, VertexDeclaration::getSize(element->Type));
    };

    copy(data.position, D3DDECLUSAGE_POSITION, 0);
    copy(data.normal, D3DDECLUSAGE_NORMAL, 0);
    copy(data.diffuse, D3DDECLUSAGE_COLOR, 0);
    copy(data.specular, D3DDECLUSAGE_COLOR, 1);

    for(uint i = 0; i < std::size(data.textureCoords); i++)
        copy(data.textureCoords[i], D3DDECLUSAGE_TEXCOORD, i);

    return draw(type, fvf, vertices.data(), vertexCount, flags, indices);
}

HRESULT Device7::drawBuffer(d3d7::D3DPRIMITIVETYPE type, VertexBuffer7& buffer, DWORD start, DWORD vertexCount, DWORD flags, std::span<const WORD> indices)
{
    prepare(buffer.getFvf(), flags);
    const auto native = static_cast<D3DPRIMITIVETYPE>(type);
    m_native->SetStreamSource(0, &buffer.getNative(), 0, m_native->getDeclaration(buffer.getFvf()).getStride());
    if(indices.data())
        return m_native->drawIndexed(native, start, indices);

    return m_native->DrawPrimitive(native, start, getPrimitiveCount(type, vertexCount));
}

HRESULT Device7::begin(d3d7::D3DPRIMITIVETYPE type, DWORD fvf, DWORD flags, std::vector<uint8> vertices)
{
    m_batch = {type, fvf, flags, m_native->getDeclaration(fvf).getStride(), std::move(vertices)};
    return D3D_OK;
}

HRESULT Device7::addVertex(const void* vertex)
{
    const auto* data = static_cast<const uint8*>(vertex);
    m_batch.vertices.insert(m_batch.vertices.end(), data, data + m_batch.stride);
    return D3D_OK;
}

HRESULT Device7::addIndex(WORD index)
{
    m_batch.indices.push_back(index);
    return D3D_OK;
}

HRESULT Device7::end()
{
    const auto count = static_cast<DWORD>(m_batch.vertices.size() / m_batch.stride);
    const std::span<const WORD> indices = m_batch.indices.empty() ? std::span<const WORD>() : m_batch.indices;
    return draw(m_batch.type, m_batch.fvf, m_batch.vertices.data(), count, m_batch.flags, indices);
}

HRESULT Device7::createMatrix(DWORD* handle)
{
    *handle = ++m_lastHandle;
    m_matrices[*handle] = {};
    return D3D_OK;
}

const D3DMATRIX* Device7::findMatrix(DWORD handle) const
{
    const auto matrix = m_matrices.find(handle);
    return matrix == m_matrices.end() ? nullptr : &matrix->second;
}

HRESULT Device7::setMatrix(DWORD handle, const D3DMATRIX* matrix)
{
    if(!matrix || !m_matrices.contains(handle))
        return DDERR_INVALIDPARAMS;

    m_matrices[handle] = *matrix;
    for(const auto& [transform, used] : m_usedMatrices) {
        if(used == handle)
            setTransform(transform, matrix);
    }

    return D3D_OK;
}

void Device7::useMatrix(DWORD transform, DWORD handle)
{
    if(const D3DMATRIX* matrix = findMatrix(handle)) {
        m_usedMatrices[transform] = handle;
        setTransform(transform, matrix);
    }
}

HRESULT Device7::addStateBlock(IDirect3DStateBlock9* block, DWORD* handle)
{
    *handle = ++m_lastHandle;
    m_blocks[*handle] = static_cast<StateBlock*>(block);
    return D3D_OK;
}

HRESULT Device7::applyStateBlock(DWORD handle)
{
    const auto block = m_blocks.find(handle);
    return block == m_blocks.end() ? D3DERR_INVALIDCALL : block->second->Apply();
}

HRESULT Device7::captureStateBlock(DWORD handle)
{
    const auto block = m_blocks.find(handle);
    return block == m_blocks.end() ? D3DERR_INVALIDCALL : block->second->Capture();
}
