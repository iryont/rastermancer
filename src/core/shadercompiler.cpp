/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "shadercompiler.h"
#include "renderer.h"

#include <algorithm>
#include <d3dcompiler.h>
#include <format>
#include <thread>

ComPtr<ID3DBlob> shadercompiler::compile(std::string_view source, const char* function, const char* profile)
{
    ComPtr<ID3DBlob> code, errors;
    if(FAILED(D3DCompile(source.data(), source.size(), nullptr, nullptr, nullptr, function, profile, D3DCOMPILE_OPTIMIZATION_LEVEL1 | D3DCOMPILE_SKIP_VALIDATION, 0, &code, &errors)) && errors)
        OutputDebugStringA(static_cast<const char*>(errors->GetBufferPointer()));

    return code;
}

ComPtr<ID3D11PixelShader> shadercompiler::createPixelShader(std::string_view source, const char* function)
{
    ComPtr<ID3D11PixelShader> shader;
    const ComPtr<ID3DBlob> code = compile(source, function, "ps_5_0");
    if(code)
        g_renderer.getDevice()->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &shader);

    return shader;
}

ID3D11PixelShader* StateShaders::findShader(std::span<const uint32> state, const char* function)
{
    // most draw calls have the same state as the one before
    if(!m_last || !std::ranges::equal(m_last->first, state)) {
        // the list keeps its memory for the next search
        m_key.assign(state.begin(), state.end());
        const auto [entry, isNew] = m_shaders.try_emplace(m_key);
        m_last = &*entry;
        if(isNew) {
            const std::lock_guard lock(m_mutex);
            m_waiting.emplace_back(m_last, function);
            if(m_waiting.size() == 1)
                std::thread(&StateShaders::compile, this).detach();
        }
    }

    return m_last->second;
}

void StateShaders::compile()
{
    // the game needs the processor more
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    std::unique_lock lock(m_mutex);
    while(!m_waiting.empty()) {
        const auto [entry, function] = m_waiting.front();
        lock.unlock();
        std::string source = "#define STATE ";
        for(const uint32 number : entry->first)
            source += std::format("{},", number);

        entry->second = shadercompiler::createPixelShader(source.append("\n").append(m_source), function).Detach();
        lock.lock();

        // it only leaves the list now, which tells that this thread still runs
        m_waiting.pop_front();
    }
}
