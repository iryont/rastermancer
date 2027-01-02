/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef COMOBJECT_H
#define COMOBJECT_H

#include <atomic>
#include <tuple>
#include <unknwn.h>

// an object which belongs to a game and goes away with its last reference
template<typename Interface, const IID& Id>
class ComObject : public Interface
{
public:
    virtual ~ComObject() = default;

    HRESULT __stdcall QueryInterface(REFIID id, void** object) override {
        *object = id == Id || id == IID_IUnknown ? this : nullptr;
        if(!*object)
            return E_NOINTERFACE;

        AddRef();
        return S_OK;
    }

    ULONG __stdcall AddRef() override { return ++m_references; }

    ULONG __stdcall Release() override {
        const ULONG references = --m_references;
        if(!references)
            delete this;

        return references;
    }

private:
    std::atomic<ULONG> m_references = 1; // some games create their objects in several threads
};

namespace comobject
{
    // finds an interface among the versions which an object has, the first one also stands for the object itself
    template<typename... Versions>
    HRESULT queryInterface(std::tuple<Versions...>& versions, REFIID id, void** object) {
        auto& first = std::get<0>(versions);
        *object = id == IID_IUnknown ? &first : nullptr;

        const auto compare = [&](auto& version) {
            if(id == version.ID)
                *object = &version;
        };

        std::apply([&](auto&... all) { (compare(all), ...); }, versions);
        if(!*object)
            return E_NOINTERFACE;

        first.AddRef();
        return S_OK;
    }
}

#endif
