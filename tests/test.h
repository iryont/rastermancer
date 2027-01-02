/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef TEST_H
#define TEST_H

#include <core/types.h>

#include <atomic>
#include <cfloat>
#include <chrono>
#include <filesystem>
#include <format>
#include <print>
#include <source_location>
#include <string>
#include <thread>
#include <windows.h>

inline int g_failures = 0;

// tells that the test checks itself with the library of Windows instead of testing ours
inline bool g_usesSystemLibrary = false;

// tells that the settings let the library draw more pixels than the game knows, which changes the edges
inline bool g_hasMorePixels = false;

// path of the settings which the library reads
inline std::string g_settings;

// returns the value of a setting which an argument of the program has selected, 0 when there is none
inline uint getSetting(const char* name) { return GetPrivateProfileIntA("Rastermancer", name, 0, g_settings.c_str()); }

template<typename T>
void check(const T& actual, const std::type_identity_t<T>& expected, const std::source_location& location = std::source_location::current()) {
    if(actual == expected)
        return;

    g_failures++;
    if constexpr(std::is_integral_v<T> || std::is_enum_v<T>)
        std::println("{}({}): got {:#x} instead of {:#x}", location.file_name(), location.line(), static_cast<uint64>(actual), static_cast<uint64>(expected));
    else
        std::println("{}({}): got {} instead of {}", location.file_name(), location.line(), actual, expected);
}

// checks a pixel which a window shows after the given function has changed it,
// the system keeps the image of a window which nobody can see only for a while after somebody has asked for it,
// so this can take several attempts, which wait longer and longer
template<typename F>
void checkWindowPixel(HWND window, int x, int y, uint32 expected, const F& change, const std::source_location& location = std::source_location::current()) {
    const HDC desktop = GetDC(nullptr);
    const HDC context = CreateCompatibleDC(desktop);
    const HBITMAP bitmap = CreateCompatibleBitmap(desktop, x + 1, y + 1);
    SelectObject(context, bitmap);

    uint32 color = 0;
    for(uint i = 0; i < 20 && color != expected; i++) {
        Sleep(10 * i);
        PrintWindow(window, context, PW_CLIENTONLY | PW_RENDERFULLCONTENT);
        change();
        PrintWindow(window, context, PW_CLIENTONLY | PW_RENDERFULLCONTENT);
        const COLORREF pixel = GetPixel(context, x, y);
        color = 0xff000000 | GetRValue(pixel) << 16 | GetGValue(pixel) << 8 | GetBValue(pixel);
    }

    DeleteDC(context);
    DeleteObject(bitmap);
    ReleaseDC(nullptr, desktop);
    check(color, expected, location);
}

// checks whether the setting MaxFPS holds back a game which shows one frame after the other
template<typename F>
void checkLimit(bool limited, const F& draw, const std::source_location& location = std::source_location::current()) {
    const uint limit = getSetting("MaxFPS");
    if(!limit)
        return;

    // there are five pauses between six frames
    const auto start = std::chrono::steady_clock::now();
    for(uint i = 0; i < 6; i++)
        draw(i);

    check(std::chrono::steady_clock::now() - start >= std::chrono::milliseconds(5000) / limit, limited, location);
}

// checks whether a function changes the calculations of this thread to single precision, to the nearest number and without errors,
// only programs with 32 bits have the unit for it, and the newer instructions keep their own way of rounding
template<typename F>
void checkPrecision([[maybe_unused]] bool changes, const F& function, [[maybe_unused]] const std::source_location& location = std::source_location::current()) {
#ifdef _M_IX86
    constexpr uint MASK = _MCW_PC | _MCW_RC | _MCW_EM, EXACT = _PC_64 | _RC_CHOP | _EM_INEXACT | _EM_UNDERFLOW | _EM_DENORMAL;
    uint control, newer;
    __control87_2(EXACT, MASK, &control, nullptr);
    __control87_2(_RC_CHOP, _MCW_RC, nullptr, &newer);
    function();
    __control87_2(_CW_DEFAULT, 0, &control, &newer);
    check(control & MASK, changes ? _PC_24 | _MCW_EM : EXACT, location);
    check(newer & _MCW_RC, _RC_CHOP, location);
    __control87_2(_CW_DEFAULT, MASK, &control, &newer);
#else
    function();
#endif
}

// gives this thread a desktop which nobody sees and no other test shares, because one finds a window by its name
inline bool hideDesktop() { return SetThreadDesktop(CreateDesktopW(std::format(L"rastermancer test {}", GetCurrentProcessId()).c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr)); }

// runs a function in another thread, as some games do it with their screen, while this one gets the messages of its window
template<typename F>
void runInThread(const F& function) {
    std::atomic<bool> done = false;
    const HDESK desktop = GetThreadDesktop(GetCurrentThreadId());

    std::thread thread([&] {
        SetThreadDesktop(desktop);
        function();
        done = true;
    });

    for(MSG message; !done;)
        PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE);

    thread.join();
}

// writes the arguments of the program, which look like Scale=2, to the settings and creates a window outside of the desktop,
// the libraries are loaded when the test calls them for the first time and find the settings then,
// an argument which is the name of a library selects the one of Windows
inline HWND setUp(int argc, char** argv) {
    wchar_t program[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, program, MAX_PATH);
    g_settings = std::filesystem::path(program).replace_filename("rastermancer.ini").string();

    WritePrivateProfileStringA("Rastermancer", nullptr, nullptr, g_settings.c_str());
    WritePrivateProfileStringA("Rastermancer", "FullScreen", "0", g_settings.c_str());
    for(int i = 1; i < argc; i++) {
        const std::string argument = argv[i];
        const size_t split = argument.find('=');
        if(split == std::string::npos) {
            g_usesSystemLibrary = LoadLibraryExA(argv[i], nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32) != nullptr;
            check(g_usesSystemLibrary, true);
        } else {
            WritePrivateProfileStringA("Rastermancer", argument.substr(0, split).c_str(), argument.substr(split + 1).c_str(), g_settings.c_str());
            g_hasMorePixels |= argument.substr(split) != "=1";
        }
    }

    const WNDCLASSW type = {.lpfnWndProc = DefWindowProcW, .lpszClassName = L"Test"};
    RegisterClassW(&type);
    return CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, type.lpszClassName, L"Test", WS_POPUP | WS_VISIBLE, -10000, 0, 640, 480, nullptr, nullptr, nullptr, nullptr);
}

#endif
