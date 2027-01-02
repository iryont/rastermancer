/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef SHADERTEST_H
#define SHADERTEST_H

#include "test.h"

#include <d3dcompiler.h>
#include <vector>
#include <wrl/client.h>

// translates a shader from the assembly language, the headers of Windows leave the function for it out
inline std::vector<DWORD> assemble(std::string_view source) {
    typedef HRESULT(WINAPI* AssembleFunction)(const void*, SIZE_T, const char*, const D3D_SHADER_MACRO*, ID3DInclude*, UINT, ID3DBlob**, ID3DBlob**);
    static const auto ASSEMBLE = reinterpret_cast<AssembleFunction>(GetProcAddress(LoadLibraryW(D3DCOMPILER_DLL_W), "D3DAssemble"));
    Microsoft::WRL::ComPtr<ID3DBlob> code, errors;
    if(FAILED(ASSEMBLE(source.data(), source.size(), nullptr, nullptr, nullptr, 0, &code, &errors))) {
        g_failures++;
        std::println("{}", static_cast<const char*>(errors->GetBufferPointer()));
        return {};
    }

    const auto* tokens = static_cast<const DWORD*>(code->GetBufferPointer());
    return {tokens, tokens + code->GetBufferSize() / sizeof(DWORD)};
}

#endif
