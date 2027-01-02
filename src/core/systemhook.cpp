/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "systemhook.h"
#include "config.h"
#include "screen.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <mutex>
#include <optional>
#include <psapi.h>
#include <span>
#include <vector>

static const Screen* s_screen = nullptr;
static std::recursive_mutex s_mutex; // some games ask for the mouse with another thread
static POINT s_cursorPosition = {}; // the last one which the game has set, in its own resolution
static std::optional<RECT> s_cursorClip; // set by the game in its own resolution, so it moves with the window
static bool s_cursorFree = false; // while the player uses the frame of the window
static int s_cursorCount = 0; // how often the game has shown the arrow of the mouse more than it has hidden it
static DWORD s_clockStart = 0; // from which the milliseconds of the game count
static std::array<PALETTEENTRY, 256> s_systemPalette; // which a monitor with 256 colors would have

extern "C" IMAGE_DOS_HEADER __ImageBase; // the linker puts this name at the start of the library

HMODULE systemhook::getOwnModule()
{
    return reinterpret_cast<HMODULE>(&__ImageBase);
}

static bool isScreen(HWND window)
{
    const std::lock_guard lock(s_mutex);
    return s_screen && window == s_screen->getWindow();
}

bool systemhook::isGameInBackground()
{
    if(g_config.fullscreen)
        return false;

    // the focus can also belong to another window of the game
    DWORD process = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    return process != GetCurrentProcessId();
}

static BOOL WINAPI getCursorPos(POINT* position)
{
    const std::lock_guard lock(s_mutex);
    const BOOL result = GetCursorPos(position);
    if(!result || !s_screen)
        return result;

    // a position which the game has set comes back unchanged, also when several of them share one pixel of the monitor
    const POINT place = s_screen->toMonitor(s_cursorPosition);
    *position = position->x == place.x && position->y == place.y ? s_cursorPosition : s_screen->toGame(*position);
    return TRUE;
}

BOOL WINAPI systemhook::setCursorPos(int x, int y)
{
    const std::lock_guard lock(s_mutex);
    if(!s_screen)
        return SetCursorPos(x, y);
    if(s_cursorFree || isGameInBackground())
        return TRUE;

    // a game which returns the mouse to the center again and again still notices when it moves less than a pixel
    POINT current;
    if(getCursorPos(&current) && current.x == x && current.y == y)
        return TRUE;

    s_cursorPosition = {x, y};
    const POINT place = s_screen->toMonitor(s_cursorPosition);
    return SetCursorPos(place.x, place.y);
}

void systemhook::holdCursor()
{
    const std::lock_guard lock(s_mutex);
    if(!s_cursorClip || s_cursorFree || isGameInBackground() || IsIconic(s_screen->getWindow()))
        return;

    const POINT first = s_screen->toMonitor({s_cursorClip->left, s_cursorClip->top});
    const POINT last = s_screen->toMonitor({s_cursorClip->right - 1, s_cursorClip->bottom - 1});
    const RECT area = {first.x, first.y, last.x + 1, last.y + 1};
    ClipCursor(&area);
}

void systemhook::freeCursor(bool frees)
{
    const std::lock_guard lock(s_mutex);
    if(s_cursorFree == frees)
        return;

    s_cursorFree = frees;
    if(s_cursorFree)
        ClipCursor(nullptr);
    else
        holdCursor();
}

static BOOL WINAPI clipCursor(const RECT* area)
{
    const std::lock_guard lock(s_mutex);
    if(!s_screen)
        return ClipCursor(area);

    s_cursorClip = area ? std::optional(*area) : std::nullopt;

    // in the background the mouse belongs to another program, which can hold it as well
    if(!s_cursorClip && !systemhook::isGameInBackground())
        return ClipCursor(nullptr);

    systemhook::holdCursor();
    return TRUE;
}

void systemhook::takeCursorCount()
{
    const std::lock_guard lock(s_mutex);
    int count = ShowCursor(TRUE);
    s_cursorCount += count - 1; // without this call
    while(count)
        count = ShowCursor(count < 0);
}

bool systemhook::isCursorHidden()
{
    const std::lock_guard lock(s_mutex);
    return s_cursorCount < 0;
}

static int WINAPI showCursor(BOOL show)
{
    const std::lock_guard lock(s_mutex);
    return s_cursorCount += show ? 1 : -1;
}

static BOOL WINAPI getWindowRect(HWND window, RECT* area)
{
    const std::lock_guard lock(s_mutex);
    const BOOL result = GetWindowRect(window, area);
    if(result && isScreen(window))
        *area = s_screen->getGameArea();

    return result;
}

static BOOL WINAPI getClientRect(HWND window, RECT* area)
{
    const std::lock_guard lock(s_mutex);
    const BOOL result = GetClientRect(window, area);
    if(result && isScreen(window)) {
        *area = s_screen->getGameArea();
        OffsetRect(area, -area->left, -area->top);
    }

    return result;
}

// a game in a window believes that it begins in the corner of the monitor, where both positions are the same
static BOOL WINAPI clientToScreen(HWND window, POINT* position)
{
    return isScreen(window) || ClientToScreen(window, position);
}

static BOOL WINAPI screenToClient(HWND window, POINT* position)
{
    return isScreen(window) || ScreenToClient(window, position);
}

// the place and the size of that window belong to the player
static BOOL WINAPI setWindowPos(HWND window, HWND after, int x, int y, int width, int height, UINT flags)
{
    return SetWindowPos(window, after, x, y, width, height, isScreen(window) ? flags | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER : flags);
}

static BOOL WINAPI moveWindow(HWND window, int x, int y, int width, int height, BOOL repaints)
{
    return isScreen(window) || MoveWindow(window, x, y, width, height, repaints);
}

// the size also belongs to the player when a game restores its window with the focus or minimizes itself without it,
// which would hide it beside another program
static BOOL WINAPI showWindow(HWND window, int command)
{
    const bool keepsSize = command == SW_SHOW || command == SW_SHOWNA || command == SW_HIDE;
    return (!keepsSize && isScreen(window) && IsWindowVisible(window)) || ShowWindow(window, command);
}

// some games minimize themselves with the command of the frame, which they give to this function without sending it
template<WNDPROC F>
static LRESULT CALLBACK defWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    const bool minimizes = message == WM_SYSCOMMAND && (wParam & 0xfff0) == SC_MINIMIZE;
    return minimizes && isScreen(window) ? 0 : F(window, message, wParam, lParam);
}

static int WINAPI getSystemMetrics(int index)
{
    const std::lock_guard lock(s_mutex);
    if(!s_screen || (index != SM_CXSCREEN && index != SM_CYSCREEN))
        return GetSystemMetrics(index);

    const RECT area = s_screen->getGameArea();
    return index == SM_CXSCREEN ? area.right - area.left : area.bottom - area.top;
}

// returns the modules of the game, the libraries of Windows and this one go on with the truth
static std::vector<HMODULE> getGameModules()
{
    wchar_t path[MAX_PATH] = {}, windows[MAX_PATH] = {};
    const UINT length = GetSystemWindowsDirectoryW(windows, MAX_PATH);
    windows[length] = L'\\';

    std::vector<HMODULE> modules(1024);
    DWORD size = 0;
    EnumProcessModules(GetCurrentProcess(), modules.data(), static_cast<DWORD>(modules.size() * sizeof(HMODULE)), &size);
    modules.resize(std::min<size_t>(size / sizeof(HMODULE), modules.size()));

    std::erase_if(modules, [&](HMODULE module) {
        GetModuleFileNameW(module, path, MAX_PATH);
        return module == systemhook::getOwnModule() || _wcsnicmp(path, windows, length + 1) == 0;
    });

    return modules;
}

// returns the libraries which a module imports, an entry without a name is the last one
static const IMAGE_IMPORT_DESCRIPTOR* getImports(HMODULE module)
{
    static constexpr IMAGE_IMPORT_DESCRIPTOR NOTHING = {};
    const auto* const base = reinterpret_cast<const uint8*>(module);
    const auto* header = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const IMAGE_DATA_DIRECTORY& directory = header->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    return directory.Size ? reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + directory.VirtualAddress) : &NOTHING;
}

typedef std::pair<void*, void*> Replacement; // a function of Windows and ours

// lets a module of the game call our functions or those of Windows, a table in its memory has the addresses of those which it uses
static void replaceImports(HMODULE module, std::span<const Replacement> replacements, bool restores)
{
    auto* const base = reinterpret_cast<uint8*>(module);
    for(const auto* library = getImports(module); library->Name; library++) {
        for(auto* function = reinterpret_cast<void**>(base + library->FirstThunk); *function; function++) {
            const auto entry = std::ranges::find(replacements, *function, restores ? &Replacement::second : &Replacement::first);
            DWORD protection = 0;
            if(entry == replacements.end() || !VirtualProtect(function, sizeof(*function), PAGE_READWRITE, &protection))
                continue;

            *function = restores ? entry->first : entry->second;
            VirtualProtect(function, sizeof(*function), protection, &protection);
        }
    }
}

static bool importsThisLibrary(HMODULE module)
{
    for(const auto* library = getImports(module); library->Name; library++) {
        const char* const name = reinterpret_cast<const char*>(module) + library->Name;
        if(GetModuleHandleA(name) == systemhook::getOwnModule())
            return true;
    }

    return false;
}

static DWORD WINAPI getTickCount()
{
    return GetTickCount() - s_clockStart;
}

void systemhook::hookClock()
{
    static constexpr DWORD DAY = 24 * 60 * 60 * 1000;
    static const Replacement REPLACEMENTS[] = {{&GetTickCount, &getTickCount}};

    // a game which starts now may still run when the count becomes negative
    if(GetTickCount() < 24 * DAY)
        return;

    // keeps the time within the day, because games also begin their random numbers with it
    s_clockStart = GetTickCount() / DAY * DAY;

    // the modules which import this library start after it, the others may have read the clock before
    for(const HMODULE module : getGameModules()) {
        if(importsThisLibrary(module))
            replaceImports(module, REPLACEMENTS, false);
    }
}

// Windows keeps the first and the last ten places of the palette for its own colors
static void resetPalette()
{
    const auto own = static_cast<HPALETTE>(GetStockObject(DEFAULT_PALETTE));
    s_systemPalette = {};
    GetPaletteEntries(own, 0, 10, &s_systemPalette[0]);
    GetPaletteEntries(own, 10, 10, &s_systemPalette[246]);
}

static UINT WINAPI realizePalette(HDC context)
{
    // the palette of an image in memory does not change the monitor
    if(GetObjectType(context) != OBJ_DC)
        return RealizePalette(context);

    const std::lock_guard lock(s_mutex);
    const auto last = s_systemPalette;
    std::array<PALETTEENTRY, 256> entries;
    const UINT count = GetPaletteEntries(static_cast<HPALETTE>(GetCurrentObject(context, OBJ_PAL)), 0, 256, entries.data());
    resetPalette();

    uint place = 10;
    for(const PALETTEENTRY& entry : std::span(entries).first(count)) {
        // an entry can also name a place of the monitor instead of a color
        if(entry.peFlags & PC_EXPLICIT)
            continue;

        const auto isEqual = [&](const PALETTEENTRY& color) { return color.peRed == entry.peRed && color.peGreen == entry.peGreen && color.peBlue == entry.peBlue; };

        // a color which is there already shares its place, unless the game does not want it
        const bool isShared = !(entry.peFlags & (PC_NOCOLLAPSE | PC_RESERVED)) && std::ranges::any_of(s_systemPalette, isEqual);
        if(!isShared && place < 246)
            s_systemPalette[place++] = {entry.peRed, entry.peGreen, entry.peBlue};
    }

    // a game draws its image again when this is not zero
    return std::memcmp(&last, &s_systemPalette, sizeof(last)) ? place - 10 : 0;
}

static UINT WINAPI getSystemPaletteEntries(HDC, UINT first, UINT count, PALETTEENTRY* entries)
{
    if(!entries)
        return 256;

    const std::lock_guard lock(s_mutex);
    const auto rest = std::span(s_systemPalette).subspan(std::min(first, 256u));
    count = std::min(count, static_cast<UINT>(rest.size()));
    std::ranges::copy(rest.first(count), entries);
    return count;
}

void systemhook::hookPalette(bool enable)
{
    static const Replacement REPLACEMENTS[] = {{&RealizePalette, &realizePalette}, {&GetSystemPaletteEntries, &getSystemPaletteEntries}};
    static bool isHooked = false;
    const std::lock_guard lock(s_mutex);
    if(std::exchange(isHooked, enable) == enable)
        return;

    resetPalette();

    for(const HMODULE module : getGameModules())
        replaceImports(module, REPLACEMENTS, !enable);
}

void systemhook::hookSystem(const Screen* newScreen)
{
    const std::lock_guard lock(s_mutex);
    const bool wasHooked = s_screen != nullptr;
    s_screen = newScreen;

    // what the game has done with the mouse belongs to its last resolution
    if(s_cursorClip && !g_config.fullscreen && !isGameInBackground())
        ClipCursor(nullptr);

    s_cursorClip.reset();
    s_cursorPosition = {};
    s_cursorFree = false;
    if(wasHooked == (s_screen != nullptr))
        return;

    static const Replacement REPLACEMENTS[] = {
        {&GetCursorPos, &getCursorPos},
        {&SetCursorPos, &setCursorPos},
        {&ClipCursor, &clipCursor},
        {&GetWindowRect, &getWindowRect},
        {&GetClientRect, &getClientRect},
        {&GetSystemMetrics, &getSystemMetrics},
        {&ClientToScreen, &clientToScreen},
        {&ScreenToClient, &screenToClient},
        {&SetWindowPos, &setWindowPos},
        {&MoveWindow, &moveWindow},
        {&ShowWindow, &showWindow},
        {&DefWindowProcA, &defWindowProc<DefWindowProcA>},
        {&DefWindowProcW, &defWindowProc<DefWindowProcW>},
        {&ShowCursor, &showCursor},
    };

    const std::span used(REPLACEMENTS, g_config.fullscreen ? 6 : std::size(REPLACEMENTS)); // only the first six are wrong in a full screen as well
    for(const HMODULE module : getGameModules())
        replaceImports(module, used, !s_screen);
}

void systemhook::unhookSystem(const Screen* oldScreen)
{
    const std::lock_guard lock(s_mutex);
    if(s_screen == oldScreen)
        hookSystem(nullptr);
}
