/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef WRAPPER8_H
#define WRAPPER8_H

#include "d3d8.h"
#include <core/renderer.h>

#include <memory>

// shows an object of Direct3D 9 to the game as one of Direct3D 8, both share their references and end together
template<typename Interface, typename T, typename I>
class Wrapper8 : public Interface
{
public:
    typedef Interface Interface8;
    typedef T Native;
    typedef I NativeInterface;

    Wrapper8(Native* native) : m_native(native) { }
    virtual ~Wrapper8() = default;

    HRESULT __stdcall QueryInterface(REFIID id, void** object) override {
        *object = isInterface(id) ? this : nullptr;
        if(!*object)
            return E_NOINTERFACE;

        AddRef();
        return S_OK;
    }
    ULONG __stdcall AddRef() override { return m_native->AddRef(); }
    ULONG __stdcall Release() override { return m_native->Release(); }

    Native* getNative() const { return m_native; }

protected:
    virtual bool isInterface(REFIID id) const { return id == __uuidof(Interface) || id == __uuidof(IUnknown); }

    Native* m_native;
};

namespace wrapper8
{
    // returns the wrapper of an object, it is created when the game sees the object for the first time
    template<typename T>
    T* wrap(typename T::NativeInterface* object) {
        if(!object)
            return nullptr;

        const std::lock_guard lock(g_renderer);
        auto* native = static_cast<typename T::Native*>(object);
        if(!native->wrapper)
            native->wrapper = std::make_shared<T>(native);

        return static_cast<T*>(native->wrapper.get());
    }

    template<typename T, typename Interface>
    typename T::Native* unwrap(Interface* wrapper) { return wrapper ? static_cast<T*>(wrapper)->getNative() : nullptr; }
}

// takes the place of the result of a function of Direct3D 9 and gives the game the wrapper of what the function returns
template<typename T>
class Wrapped
{
public:
    Wrapped(typename T::Interface8** result) : m_result(result) { }
    ~Wrapped() { *m_result = wrapper8::wrap<T>(m_native); }

    operator typename T::NativeInterface**() { return &m_native; }

private:
    typename T::Interface8** m_result;
    typename T::NativeInterface* m_native = nullptr;
};

#endif
