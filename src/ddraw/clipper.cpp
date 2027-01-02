/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "clipper.h"
#include <core/renderer.h>

#include <algorithm>
#include <span>

HRESULT Clipper::GetClipList(RECT* area, RGNDATA* list, DWORD* size)
{
    const std::lock_guard lock(g_renderer);
    if(!m_window && m_areas.empty())
        return DDERR_NOCLIPLIST;

    const std::vector<RECT> areas = clip(area);
    const DWORD needed = static_cast<DWORD>(sizeof(RGNDATAHEADER) + areas.size() * sizeof(RECT));
    const DWORD available = std::exchange(*size, needed);
    if(!list)
        return DD_OK;
    if(available < needed)
        return DDERR_REGIONTOOSMALL;

    list->rdh = {sizeof(RGNDATAHEADER), RDH_RECTANGLES, static_cast<DWORD>(areas.size()), static_cast<DWORD>(areas.size() * sizeof(RECT)), {}};
    std::ranges::copy(areas, reinterpret_cast<RECT*>(list->Buffer));
    for(const RECT& part : areas)
        UnionRect(&list->rdh.rcBound, &list->rdh.rcBound, &part);

    return DD_OK;
}

HRESULT Clipper::GetHWnd(HWND* window)
{
    *window = m_window;
    return DD_OK;
}

HRESULT Clipper::IsClipListChanged(BOOL* changed)
{
    // Windows keeps reporting a change even after GetClipList
    *changed = TRUE;
    return DD_OK;
}

HRESULT Clipper::SetClipList(RGNDATA* list, DWORD)
{
    const std::lock_guard lock(g_renderer);
    if(m_window)
        return DDERR_CLIPPERISUSINGHWND;

    m_areas.clear();
    if(list) {
        const RECT* areas = reinterpret_cast<const RECT*>(list->Buffer);
        m_areas.assign(areas, areas + list->rdh.nCount);
    }

    return DD_OK;
}

HRESULT Clipper::SetHWnd(DWORD, HWND window)
{
    const std::lock_guard lock(g_renderer);
    m_window = window;
    m_areas.clear();
    return DD_OK;
}

std::vector<RECT> Clipper::clip(const RECT* area) const
{
    RECT window = {};
    std::span<const RECT> parts = m_areas;
    if(m_window) {
        GetClientRect(m_window, &window);
        MapWindowPoints(m_window, nullptr, reinterpret_cast<POINT*>(&window), 2);
        parts = {&window, 1};
    }

    std::vector<RECT> result;
    for(RECT part : parts) {
        if(!area || IntersectRect(&part, &part, area))
            result.push_back(part);
    }

    return result;
}
