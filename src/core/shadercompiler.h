/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef SHADERCOMPILER_H
#define SHADERCOMPILER_H

#include "types.h"

#include <atomic>
#include <d3d11.h>
#include <deque>
#include <map>
#include <mutex>
#include <span>
#include <string_view>
#include <vector>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace shadercompiler
{
    // compile a function of a shader from its text, both return nothing when that fails
    ComPtr<ID3DBlob> compile(std::string_view source, const char* function, const char* profile);
    ComPtr<ID3D11PixelShader> createPixelShader(std::string_view source, const char* function);
}

// pixel shaders for games which do not bring their own ones, each of them is compiled for a single state of the game,
// so it draws several times faster than the general shader, which looks at the state again for every pixel,
// but to compile one takes longer than a picture, therefore another thread does it while the general one still draws
class StateShaders
{
public:
    // the source is the one of the general shader, it takes the state from the macro STATE when there is one
    StateShaders(std::string_view source) : m_source(source) { }

    // returns the shader for a state, which is a structure of numbers with 32 bits, or nothing while it is not ready,
    // the function is always the same one for a state
    template<typename T>
    ID3D11PixelShader* getShader(const T& state, const char* function) { return findShader({reinterpret_cast<const uint32*>(&state), sizeof(T) / sizeof(uint32)}, function); }

private:
    typedef std::map<std::vector<uint32>, std::atomic<ID3D11PixelShader*>> ShaderMap;

    ID3D11PixelShader* findShader(std::span<const uint32> state, const char* function);
    // compiles all shaders which wait, runs in a thread of its own and ends with the last one
    void compile();

    std::string_view m_source;
    std::vector<uint32> m_key; // the state which is searched
    ShaderMap m_shaders;
    ShaderMap::value_type* m_last = nullptr; // the entry which was asked for last
    std::deque<std::pair<ShaderMap::value_type*, const char*>> m_waiting; // entries without a shader and their functions
    std::mutex m_mutex; // of the list, both threads change it
};

#endif
