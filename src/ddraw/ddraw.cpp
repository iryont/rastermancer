/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "directdraw.h"

// the functions which the library exports, their names are in ddraw.def

HRESULT __stdcall DirectDrawCreateEx(GUID*, void** object, REFIID id, IUnknown*)
{
    const std::lock_guard lock(g_renderer);

    // the reference of the object itself goes over to the interface
    auto* directDraw = new DirectDraw;
    const HRESULT result = directDraw->QueryInterface(id, object);
    directDraw->Release();
    return result;
}

HRESULT __stdcall DirectDrawCreate(GUID* driver, IDirectDraw** object, IUnknown* outer)
{
    return DirectDrawCreateEx(driver, reinterpret_cast<void**>(object), IID_IDirectDraw, outer);
}

HRESULT __stdcall DirectDrawCreateClipper(DWORD, IDirectDrawClipper** clipper, IUnknown*)
{
    *clipper = new Clipper;
    return DD_OK;
}

HRESULT __stdcall DirectDrawEnumerateA(LPDDENUMCALLBACKA callback, void* context)
{
    char description[] = "Primary Display Driver", name[] = "display";
    callback(nullptr, description, name, context);
    return DD_OK;
}

HRESULT __stdcall DirectDrawEnumerateW(LPDDENUMCALLBACKW callback, void* context)
{
    wchar_t description[] = L"Primary Display Driver", name[] = L"display";
    callback(nullptr, description, name, context);
    return DD_OK;
}

HRESULT __stdcall DirectDrawEnumerateExA(LPDDENUMCALLBACKEXA callback, void* context, DWORD)
{
    char description[] = "Primary Display Driver", name[] = "display";
    callback(nullptr, description, name, context, nullptr);
    return DD_OK;
}

HRESULT __stdcall DirectDrawEnumerateExW(LPDDENUMCALLBACKEXW callback, void* context, DWORD)
{
    wchar_t description[] = L"Primary Display Driver", name[] = L"display";
    callback(nullptr, description, name, context, nullptr);
    return DD_OK;
}
