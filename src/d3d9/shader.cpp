/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "shader.h"
#include <core/shadercompiler.h>

#include <format>

VertexShader::VertexShader(IDirect3DDevice9* device, const DWORD* function, const InputList& inputs) : Shader(device)
{
    m_code = std::async(std::launch::async, shadercompiler::compile, shader::translate(function, m_info, inputs), "main", "vs_5_0");
}

std::span<const BYTE> VertexShader::getCode() const
{
    const auto& code = m_code.get();
    return code ? std::span(static_cast<const BYTE*>(code->GetBufferPointer()), code->GetBufferSize()) : std::span<const BYTE>();
}

ID3D11VertexShader* VertexShader::getNative()
{
    if(!m_native)
        g_renderer.getDevice()->CreateVertexShader(getCode().data(), getCode().size(), nullptr, &m_native);

    return m_native.Get();
}

PixelShader::PixelShader(IDirect3DDevice9* device, const DWORD* function) : Shader(device)
{
    m_natives[0] = std::async(std::launch::async, shadercompiler::createPixelShader, shader::translate(function, m_info), "main");
}

ID3D11PixelShader* PixelShader::getNative(bool comparesDepth)
{
    if(comparesDepth && !m_natives[1].valid()) {
        ShaderInfo info;
        m_natives[1] = std::async(std::launch::async, shadercompiler::createPixelShader, std::format("#define COMPARES_DEPTH\n{}", shader::translate(m_info.function.data(), info)), "main");
    }

    return m_natives[comparesDepth].get().Get();
}
