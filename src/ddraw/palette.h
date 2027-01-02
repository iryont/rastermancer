/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef PALETTE_H
#define PALETTE_H

#include <core/comobject.h>
#include <d3d9/pixels.h>

#include <ddraw.h>

class DirectDraw;

// colors of the surfaces with 8 bits per pixel
class Palette : public ComObject<IDirectDrawPalette, IID_IDirectDrawPalette>
{
public:
    Palette(DirectDraw& directDraw, DWORD caps, const PALETTEENTRY* entries);
    ~Palette() override;

    HRESULT __stdcall GetCaps(DWORD* caps) override;
    HRESULT __stdcall GetEntries(DWORD flags, DWORD first, DWORD count, PALETTEENTRY* entries) override;
    HRESULT __stdcall Initialize(IDirectDraw*, DWORD, PALETTEENTRY*) override { return DDERR_ALREADYINITIALIZED; }
    HRESULT __stdcall SetEntries(DWORD flags, DWORD first, DWORD count, PALETTEENTRY* entries) override;

    void copyColors(const Palette& other) { setEntries(0, other.m_entries); }
    const Pixels::ColorTable& getColors() const { return m_colors; }

private:
    // sets the entries from the given one on and shows the new colors
    void setEntries(DWORD first, std::span<const PALETTEENTRY> entries);

    ComPtr<DirectDraw> m_directDraw;
    DWORD m_caps;
    std::array<PALETTEENTRY, 256> m_entries = {};
    Pixels::ColorTable m_colors; // the entries as D3DCOLOR
};

#endif
