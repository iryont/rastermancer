/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "test.h"
#include <core/config.h>
#include <core/screen.h>

#include <thread>
#include <windowsx.h>

// checks what a game learns about its window and the mouse while its image covers the monitor,
// everything happens on a desktop of its own which nobody sees

static POINT s_lastCursorPosition = {};
static SIZE s_lastSize = {};

static LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if(message == WM_MOUSEMOVE)
        s_lastCursorPosition = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
    if(message == WM_SIZE)
        s_lastSize = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};

    return DefWindowProcW(window, message, wParam, lParam);
}

static void testResolution(HWND window, LONG width, LONG height)
{
    const LONG monitorWidth = GetSystemMetrics(SM_CXSCREEN);
    const LONG monitorHeight = GetSystemMetrics(SM_CYSCREEN);
    RECT before;
    GetClientRect(window, &before);
    Screen screen;
    check(screen.open(window, width, height, 60, true), true);

    // two threads can draw to the same screen, each waits for a refresh of its own
    const auto start = std::chrono::steady_clock::now();
    screen.waitForRefresh(1);
    std::thread other([&] { screen.waitForRefresh(1); });
    screen.waitForRefresh(1);
    other.join();
    check(std::chrono::steady_clock::now() - start >= std::chrono::milliseconds(33), true);
    check(s_lastSize.cx, width);
    check(s_lastSize.cy, height);

    // the test links the library, so its own calls count as those of the library and tell the truth
    RECT client;
    GetClientRect(window, &client);
    check(client.right, monitorWidth);
    check(client.bottom, monitorHeight);
    const RECT area = screen.getGameArea();
    check(area.right - area.left, width);
    check(area.bottom - area.top, height);

    // the center stays the center and what is outside of the image belongs to its edge
    SendMessageW(window, WM_MOUSEMOVE, 0, MAKELPARAM(monitorWidth / 2, monitorHeight / 2));
    check(s_lastCursorPosition.x, width / 2);
    check(s_lastCursorPosition.y, height / 2);
    SendMessageW(window, WM_MOUSEMOVE, 0, MAKELPARAM(0, 0));
    check(s_lastCursorPosition.x, 0);
    SendMessageW(window, WM_MOUSEMOVE, 0, MAKELPARAM(monitorWidth - 1, monitorHeight - 1));
    check(s_lastCursorPosition.x, width - 1);
    check(s_lastCursorPosition.y, height - 1);

    // closing another chain on the same window leaves the full screen intact
    Screen windowed;
    check(windowed.open(window, 320, 200, 60, false), true);
    windowed.close();
    SendMessageW(window, WM_MOUSEMOVE, 0, MAKELPARAM(monitorWidth / 2, monitorHeight / 2));
    check(s_lastCursorPosition.x, width / 2);

    // a position which the game sets comes back unchanged
    uint moved = 0;
    for(LONG x = 0; x < width; x++) {
        const POINT expected = {area.left + x, area.top + x % height};
        const POINT position = screen.toGame(screen.toMonitor(expected));
        moved += position.x != expected.x || position.y != expected.y;
    }

    check(moved, 0);

    // some games open the screen in another thread than their window
    screen.close();
    runInThread([&] { check(screen.open(window, width, height, 60, true), true); });
    SendMessageW(window, WM_MOUSEMOVE, 0, MAKELPARAM(monitorWidth / 2, monitorHeight / 2));
    check(s_lastCursorPosition.x, width / 2);

    // the game cannot take the window away from the monitor
    SetWindowPos(window, nullptr, 10, 10, width, height, SWP_NOZORDER);
    GetClientRect(window, &client);
    check(client.right, monitorWidth);
    screen.close();
    GetClientRect(window, &client);
    check(EqualRect(&client, &before), TRUE);
    check(GetMenu(window) != nullptr, true);
}

int main()
{
    if(!hideDesktop())
        return 1;

    check(g_config.fullscreen, true);
    const WNDCLASSW type = {.lpfnWndProc = windowProc, .lpszClassName = L"Screen"};
    RegisterClassW(&type);

    // the window of a game can have a menu, which the image of a full screen covers as well
    const HMENU menu = CreateMenu();
    AppendMenuW(menu, MF_STRING, 1, L"Menu");
    const HWND window = CreateWindowExW(0, type.lpszClassName, L"Screen", WS_POPUP | WS_VISIBLE, 0, 0, 300, 200, nullptr, menu, nullptr, nullptr);
    testResolution(window, 640, 480);
    testResolution(window, 320, 200);
    DestroyWindow(window);
    return g_failures;
}
