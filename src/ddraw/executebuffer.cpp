/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "executebuffer.h"
#include "device7.h"
#include "directdraw.h"
#include "vertexprocessing.h"

// returns a record of an instruction
template<typename T>
static const T& read(const uint8* data)
{
    return *reinterpret_cast<const T*>(data);
}

ExecuteBuffer1::ExecuteBuffer1(const d3d7::D3DEXECUTEBUFFERDESC& desc) : m_size(desc.dwBufferSize)
{
    if(!(desc.dwFlags & D3DDEB_LPDATA))
        m_ownMemory.resize(m_size + MEMORY_RESERVE);

    m_memory = m_ownMemory.empty() ? static_cast<uint8*>(desc.lpData) : m_ownMemory.data();
}

HRESULT ExecuteBuffer1::Lock(d3d7::D3DEXECUTEBUFFERDESC* desc)
{
    desc->dwFlags |= D3DDEB_BUFSIZE | D3DDEB_LPDATA;
    desc->dwBufferSize = m_size;
    desc->lpData = m_memory;
    return D3D_OK;
}

HRESULT ExecuteBuffer1::SetExecuteData(d3d7::D3DEXECUTEDATA* data)
{
    std::memcpy(&m_data, data, std::min<size_t>(data->dwSize, sizeof(m_data)));
    return D3D_OK;
}

HRESULT ExecuteBuffer1::GetExecuteData(d3d7::D3DEXECUTEDATA* data)
{
    std::memcpy(data, &m_data, std::min<size_t>(data->dwSize, sizeof(m_data)));
    return D3D_OK;
}

HRESULT ExecuteBuffer1::execute(Device7& device)
{
    const uint8* const source = m_memory + m_data.dwVertexOffset;
    const uint8* position = m_memory + m_data.dwInstructionOffset;
    const uint8* const end = position + m_data.dwInstructionLength;
    std::vector<d3d7::D3DTLVERTEX> vertices(m_data.dwVertexCount); // the processed ones, which nothing cuts at the ends of the depth range
    std::vector<WORD> indices;
    DWORD& status = m_data.dsStatus.dwStatus;

    while(position < end) {
        const auto& instruction = read<d3d7::D3DINSTRUCTION>(position);
        if(instruction.bOpcode == d3d7::D3DOP_EXIT)
            break;

        const uint8* const start = position;
        const uint8* data = start + sizeof(instruction);
        position = data + instruction.bSize * instruction.wCount;
        for(uint i = 0; i < instruction.wCount; i++, data += instruction.bSize) {
            switch(instruction.bOpcode) {
                using enum d3d7::D3DOPCODE;
                case D3DOP_POINT: {
                    const auto& points = read<d3d7::D3DPOINT>(data);
                    device.draw(d3d7::D3DPT_POINTLIST, D3DFVF_TLVERTEX, vertices.data() + points.wFirst, points.wCount, D3DDP_DONOTCLIP);
                    break;
                }

                case D3DOP_LINE: {
                    const auto& line = read<d3d7::D3DLINE>(data);
                    indices.insert(indices.end(), {line.v1, line.v2});
                    break;
                }

                case D3DOP_TRIANGLE: {
                    const auto& triangle = read<d3d7::D3DTRIANGLE>(data);
                    indices.insert(indices.end(), {triangle.v1, triangle.v2, triangle.v3});
                    break;
                }

                case D3DOP_STATETRANSFORM: {
                    const auto& state = read<d3d7::D3DSTATE>(data);
                    device.useMatrix(state.dtstTransformStateType, state.dwArg[0]);
                    break;
                }

                case D3DOP_STATELIGHT: {
                    const auto& state = read<d3d7::D3DSTATE>(data);
                    device.setLightState(state.dlstLightStateType, state.dwArg[0]);
                    break;
                }

                case D3DOP_STATERENDER: {
                    const auto& state = read<d3d7::D3DSTATE>(data);
                    device.setRenderState(state.drstRenderStateType, state.dwArg[0]);
                    break;
                }

                case D3DOP_MATRIXLOAD: {
                    const auto& operation = read<d3d7::D3DMATRIXLOAD>(data);
                    device.setMatrix(operation.hDestMatrix, device.findMatrix(operation.hSrcMatrix));
                    break;
                }

                case D3DOP_MATRIXMULTIPLY: {
                    const auto& operation = read<d3d7::D3DMATRIXMULTIPLY>(data);
                    const D3DMATRIX* a = device.findMatrix(operation.hSrcMatrix1);
                    const D3DMATRIX* b = device.findMatrix(operation.hSrcMatrix2);
                    if(a && b) {
                        const D3DMATRIX product = devicestate::multiply(*a, *b);
                        device.setMatrix(operation.hDestMatrix, &product);
                    }
                    break;
                }

                case D3DOP_PROCESSVERTICES: {
                    const auto& operation = read<d3d7::D3DPROCESSVERTICES>(data);
                    const DWORD kind = operation.dwFlags & D3DPROCESSVERTICES_OPMASK;
                    if(vertices.size() < operation.wDest + operation.dwCount)
                        vertices.resize(operation.wDest + operation.dwCount);

                    auto* const destination = reinterpret_cast<uint8*>(&vertices[operation.wDest]);

                    // the three kinds of vertices have the same size
                    const uint8* const first = source + operation.wStart * sizeof(d3d7::D3DTLVERTEX);
                    if(kind == D3DPROCESSVERTICES_COPY)
                        std::memcpy(destination, first, operation.dwCount * sizeof(d3d7::D3DTLVERTEX));
                    else {
                        const DWORD fvf = kind == D3DPROCESSVERTICES_TRANSFORMLIGHT ? D3DFVF_VERTEX : D3DFVF_LVERTEX;
                        vertexprocessing::processVertices(device.getNative(), device.prepareLighting(fvf, 0), fvf, first, D3DFVF_TLVERTEX, destination, operation.dwCount, true, &status);
                    }
                    break;
                }

                case D3DOP_TEXTURELOAD: {
                    const auto& operation = read<d3d7::D3DTEXTURELOAD>(data);
                    Surface7* destination = device.getDirectDraw().findSurface(operation.hDestTexture);
                    Surface7* texture = device.getDirectDraw().findSurface(operation.hSrcTexture);
                    if(destination && texture)
                        destination->load(*texture);
                    break;
                }

                case D3DOP_BRANCHFORWARD: {
                    const auto& branch = read<d3d7::D3DBRANCH>(data);
                    if(((status & branch.dwMask) == branch.dwValue) != (branch.bNegate != 0))
                        position = branch.dwOffset ? start + branch.dwOffset : end;
                    break;
                }

                case D3DOP_SETSTATUS: {
                    const auto& operation = read<d3d7::D3DSTATUS>(data);
                    if(operation.dwFlags & D3DSETSTATUS_STATUS)
                        status = operation.dwStatus;
                    break;
                }
            }
        }

        if(!indices.empty()) {
            // most instructions only use a small part of the vertices
            const auto [first, last] = std::ranges::minmax(indices);
            for(WORD& index : indices)
                index -= first;

            const auto type = instruction.bOpcode == d3d7::D3DOP_LINE ? d3d7::D3DPT_LINELIST : d3d7::D3DPT_TRIANGLELIST;
            if(last < vertices.size())
                device.draw(type, D3DFVF_TLVERTEX, &vertices[first], last - first + 1, D3DDP_DONOTCLIP, indices);

            indices.clear();
        }
    }

    // some games only show the part which has changed, that can be the whole viewport
    const D3DVIEWPORT9& viewport = device.getNative().getState().viewport;

    m_data.dsStatus.drExtent = {
        .x1 = static_cast<LONG>(viewport.X),
        .y1 = static_cast<LONG>(viewport.Y),
        .x2 = static_cast<LONG>(viewport.X + viewport.Width),
        .y2 = static_cast<LONG>(viewport.Y + viewport.Height),
    };

    return D3D_OK;
}
