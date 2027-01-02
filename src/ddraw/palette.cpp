/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "palette.h"
#include "directdraw.h"

#include <algorithm>

Palette::Palette(DirectDraw& directDraw, DWORD caps, const PALETTEENTRY* entries) : m_directDraw(&directDraw), m_caps(caps)
{
    const uint count = caps & DDPCAPS_1BIT ? 2 : caps & DDPCAPS_2BIT ? 4 : caps & DDPCAPS_4BIT ? 16 : 256;
    setEntries(0, {entries, entries ? count : 0});
}

Palette::~Palette() = default;

HRESULT Palette::GetCaps(DWORD* caps)
{
    *caps = m_caps;
    return DD_OK;
}

HRESULT Palette::GetEntries(DWORD, DWORD first, DWORD count, PALETTEENTRY* entries)
{
    if(!entries || first >= m_entries.size() || count > m_entries.size() - first)
        return DDERR_INVALIDPARAMS;

    std::copy_n(m_entries.begin() + first, count, entries);
    return DD_OK;
}

void Palette::setEntries(DWORD first, std::span<const PALETTEENTRY> entries)
{
    std::ranges::copy(entries, m_entries.begin() + first);

    // black and white belong to Windows, unless the game asks for all colors
    if((m_caps & DDPCAPS_8BIT) && !(m_caps & DDPCAPS_ALLOW256)) {
        m_entries.front() = {0, 0, 0, m_entries.front().peFlags};
        m_entries.back() = {255, 255, 255, m_entries.back().peFlags};
    }

    std::ranges::transform(m_entries, m_colors.begin(), [&](const PALETTEENTRY& entry) { return D3DCOLOR_ARGB(m_caps & DDPCAPS_ALPHA ? entry.peFlags : 0xff, entry.peRed, entry.peGreen, entry.peBlue); });
    m_directDraw->paletteChanged(*this);
}

HRESULT Palette::SetEntries(DWORD, DWORD first, DWORD count, PALETTEENTRY* entries)
{
    if(!entries || first >= m_entries.size() || count > m_entries.size() - first)
        return DDERR_INVALIDPARAMS;

    const std::lock_guard lock(g_renderer);
    setEntries(first, {entries, count});
    return DD_OK;
}
