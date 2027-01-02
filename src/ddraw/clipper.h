/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef CLIPPER_H
#define CLIPPER_H

#include <core/comobject.h>

#include <ddraw.h>
#include <vector>

// limits the copies to a surface to the visible part of a window or to a list of areas
class Clipper : public ComObject<IDirectDrawClipper, IID_IDirectDrawClipper>
{
public:
    HRESULT __stdcall GetClipList(RECT* area, RGNDATA* list, DWORD* size) override;
    HRESULT __stdcall GetHWnd(HWND* window) override;
    HRESULT __stdcall Initialize(IDirectDraw*, DWORD) override { return DDERR_ALREADYINITIALIZED; }
    HRESULT __stdcall IsClipListChanged(BOOL* changed) override;
    HRESULT __stdcall SetClipList(RGNDATA* list, DWORD flags) override;
    HRESULT __stdcall SetHWnd(DWORD flags, HWND window) override;

    // returns the parts which may change, of an area or of everything
    std::vector<RECT> clip(const RECT* area = nullptr) const;
    HWND getWindow() const { return m_window; }

private:
    HWND m_window = nullptr;
    std::vector<RECT> m_areas;
};

#endif
