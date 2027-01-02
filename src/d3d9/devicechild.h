/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef DEVICECHILD_H
#define DEVICECHILD_H

#include <core/types.h>

#include <atomic>
#include <cstring>
#include <d3d9.h>
#include <map>
#include <memory>
#include <utility>
#include <vector>

struct GuidLess
{
    bool operator()(const GUID& a, const GUID& b) const { return std::memcmp(&a, &b, sizeof(GUID)) < 0; }
};

// an object which the game can also know by the interface of an earlier version of Direct3D
struct Wrappable
{
    std::shared_ptr<void> wrapper;
};

namespace devicechild
{
    // makes the devices hand their whole state to the graphics card again before they draw, needed after everything else that uses the card
    void invalidateDevices();
}

// something which the device can keep alive
class Usable : public Wrappable
{
public:
    virtual void keep() = 0;
    virtual void drop() = 0;
    virtual IUnknown* getUnknown() = 0;
};

// an object which a device has created, it lives until neither the game nor the device uses it,
// only the references of the game keep the device alive, all of them together count as one use
template<typename Interface>
class DeviceChild : public Interface, public Usable
{
public:
    DeviceChild(IDirect3DDevice9* device) : m_device(device) { m_device->AddRef(); }
    virtual ~DeviceChild() = default;

    HRESULT __stdcall QueryInterface(REFIID id, void** object) override {
        *object = isInterface(id) ? this : nullptr;
        if(!*object)
            return E_NOINTERFACE;

        AddRef();
        return S_OK;
    }
    ULONG __stdcall AddRef() override {
        if(!m_references++) {
            keep();
            m_device->AddRef();
        }

        return m_references;
    }
    ULONG __stdcall Release() override {
        const ULONG references = --m_references;
        if(!references) {
            IDirect3DDevice9* const device = m_device;
            drop();
            device->Release();
        }

        return references;
    }
    HRESULT __stdcall GetDevice(IDirect3DDevice9** device) override {
        *device = m_device;
        m_device->AddRef();
        return D3D_OK;
    }

    // references of the device
    void keep() override { m_uses++; }
    void drop() override {
        if(!--m_uses)
            delete this;
    }
    IUnknown* getUnknown() override { return this; }

protected:
    virtual bool isInterface(REFIID id) const { return id == __uuidof(Interface) || id == __uuidof(IUnknown); }

    IDirect3DDevice9* m_device;

private:
    std::atomic<ULONG> m_references = 1; // some games load in a thread of its own
    std::atomic<ULONG> m_uses = 1;
};

// adds what textures, surfaces and buffers have in common
template<typename Interface>
class Resource : public DeviceChild<Interface>
{
public:
    using DeviceChild<Interface>::DeviceChild;

    HRESULT __stdcall SetPrivateData(REFGUID id, const void* data, DWORD size, DWORD) override {
        const auto* bytes = static_cast<const uint8*>(data);
        m_privateData[id].assign(bytes, bytes + size);
        return D3D_OK;
    }
    HRESULT __stdcall GetPrivateData(REFGUID id, void* data, DWORD* size) override {
        const auto entry = m_privateData.find(id);
        if(entry == m_privateData.end())
            return D3DERR_NOTFOUND;

        const DWORD available = std::exchange(*size, static_cast<DWORD>(entry->second.size()));
        if(!data)
            return D3D_OK;
        if(available < *size)
            return D3DERR_MOREDATA;

        std::memcpy(data, entry->second.data(), *size);
        return D3D_OK;
    }
    HRESULT __stdcall FreePrivateData(REFGUID id) override { return m_privateData.erase(id) ? D3D_OK : D3DERR_NOTFOUND; }

    // the driver decides about the place of a resource, so the priority only gets remembered
    DWORD __stdcall SetPriority(DWORD priority) override { return std::exchange(m_priority, priority); }
    DWORD __stdcall GetPriority() override { return m_priority; }
    void __stdcall PreLoad() override { }

protected:
    bool isInterface(REFIID id) const override { return id == __uuidof(IDirect3DResource9) || DeviceChild<Interface>::isInterface(id); }

private:
    std::map<GUID, std::vector<uint8>, GuidLess> m_privateData;
    DWORD m_priority = 0;
};

// pointer for the references of the device
template<typename T>
class Use
{
public:
    Use(T* object = nullptr) : m_object(object) {
        if(m_object)
            m_object->keep();
    }
    Use(const Use& other) : Use(other.m_object) { }
    ~Use() {
        if(m_object)
            m_object->drop();
    }

    Use& operator=(Use other) {
        std::swap(m_object, other.m_object);
        return *this;
    }
    // takes over an object which was just created
    void attach(T* object) {
        *this = object;
        object->Release();
    }
    bool operator==(const Use&) const = default;
    explicit operator bool() const { return m_object != nullptr; }
    T* operator->() const { return m_object; }
    T* get() const { return m_object; }
    // hands the object to the game, which gets a reference of its own
    template<typename I>
    void copyTo(I** object) const {
        *object = m_object;
        if(m_object)
            m_object->AddRef();
    }

private:
    T* m_object;
};

#endif
