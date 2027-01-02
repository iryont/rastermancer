/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "test.h"
#include <core/config.h>
#include <core/screen.h>
#include <core/systemhook.h>

#include <windowsx.h>

// checks the window which belongs to the player, in which a game for the full screen runs with FullScreen=0 in the settings,
// everything happens on a desktop of its own which nobody sees

static POINT s_lastCursorPosition = {}, s_lastWindowPosition = {-1, -1};
static SIZE s_lastSize = {};
static uint s_frameMessages = 0;

// many games turn off the frame of their window while they believe that they have the full screen, limit its size, pause when somebody uses it
// or swallow the click which gives them the focus
static LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if(message == WM_MOUSEMOVE || message == WM_MOUSEWHEEL)
        s_lastCursorPosition = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
    if(message == WM_SIZE)
        s_lastSize = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
    if(message == WM_MOVE)
        s_lastWindowPosition = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};

    s_frameMessages += (message >= WM_NCMOUSEMOVE && message <= WM_NCXBUTTONDBLCLK) || message == WM_ENTERMENULOOP;
    if(message == WM_NCHITTEST)
        return HTCLIENT;
    if(message == WM_SYSCOMMAND)
        return 0;
    if(message == WM_MOUSEACTIVATE)
        return MA_ACTIVATEANDEAT;

    if(message == WM_GETMINMAXINFO) {
        reinterpret_cast<MINMAXINFO*>(lParam)->ptMaxTrackSize = {300, 200};
        return 0;
    }

    return DefWindowProcW(window, message, wParam, lParam);
}

static HWND createWindow(int x = 0)
{
    return CreateWindowExW(WS_EX_TOPMOST, L"Screen", L"Screen", WS_POPUP | WS_VISIBLE, x, 0, 300, 200, nullptr, nullptr, nullptr, nullptr);
}

static RECT getPlace(HWND window)
{
    RECT place = {};
    GetWindowRect(window, &place);
    return place;
}

// minimizes a maximized window, whose first way back leads to the largest size and the second one to the ordinary size
static void restore(HWND window)
{
    ShowWindow(window, SW_MINIMIZE);
    ShowWindow(window, SW_RESTORE);
    check(IsZoomed(window), TRUE);
    ShowWindow(window, SW_RESTORE);
}

static void openScreen(Screen& screen, HWND window, uint width, uint height, const std::source_location& location = std::source_location::current())
{
    check(screen.open(window, width, height, 60, true), true, location);
}

static void checkPlace(HWND window, const RECT& expected, const std::source_location& location = std::source_location::current())
{
    const RECT place = getPlace(window);
    check(EqualRect(&place, &expected), TRUE, location);
}

// compares the positions of the mouse in every column and every row with the pixel of the game which is drawn there
static uint countErrors(const Screen& screen, LONG width, LONG height)
{
    const HWND window = screen.getWindow();
    RECT client;
    GetClientRect(window, &client);
    POINT corner = {};
    ClientToScreen(window, &corner);

    const float scale = std::min(static_cast<float>(client.right) / width, static_cast<float>(client.bottom) / height);
    const float left = (client.right - width * scale) / 2;
    const float top = (client.bottom - height * scale) / 2;

    uint errors = 0;
    for(LONG i = 0; i < std::max(client.right, client.bottom); i++) {
        const LONG x = i % client.right;
        const LONG y = i % client.bottom;
        SendMessageW(window, WM_MOUSEMOVE, 0, MAKELPARAM(x, y));
        const POINT asked = screen.toGame({corner.x + x, corner.y + y});

        // the center of a pixel of the monitor lies within the enlarged pixel of the game, apart from rounding at its edge
        const auto isWithin = [](LONG pixel, float place, LONG size) { return std::abs(pixel + 0.5f - std::clamp(place, 0.0f, static_cast<float>(size))) <= 0.501f; };

        errors +=
            asked.x != s_lastCursorPosition.x ||
            asked.y != s_lastCursorPosition.y ||
            !isWithin(asked.x, (x + 0.5f - left) / scale, width) ||
            !isWithin(asked.y, (y + 0.5f - top) / scale, height);
    }

    // a position which the game sets comes back unchanged, as long as no two pixels of the game share one of the monitor
    for(LONG x = 0; x < width && scale >= 1.0f; x++) {
        const POINT position = {x, x % height};
        const POINT back = screen.toGame(screen.toMonitor(position));
        errors += back.x != position.x || back.y != position.y;
    }

    return errors;
}

// only the first window has a size of ours, all others get the place where the player has left the last one
static void testFirstWindow()
{
    const HWND window = createWindow();
    Screen screen;
    openScreen(screen, window, 640, 480);
    const RECT place = getPlace(window);
    RECT work, client;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    check(place.left >= work.left && place.top >= work.top && place.right <= work.right && place.bottom <= work.bottom, true);
    GetClientRect(window, &client);
    check(client.right >= 640 && std::abs(client.right * 480 - client.bottom * 640) <= 640, true);
    check(GetWindowLongW(window, GWL_EXSTYLE) & WS_EX_TOPMOST, 0);
    screen.close();
    DestroyWindow(window);
}

// the game learns every position in its own resolution, whatever the player does with the window
static void testPositions(LONG width, LONG height)
{
    const HWND window = createWindow();
    Screen screen;
    openScreen(screen, window, width, height);
    const RECT area = screen.getGameArea();
    check(area.left, 0);
    check(area.right, width);
    check(area.bottom, height);
    check(s_lastSize.cx, width);
    check(s_lastSize.cy, height);
    check(s_lastWindowPosition.x, 0);
    check(s_lastWindowPosition.y, 0);
    check(countErrors(screen, width, height), 0u);

    SetWindowPos(window, nullptr, 137, 30, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
    check(countErrors(screen, width, height), 0u);
    SetWindowPos(window, nullptr, 100, 50, 901, 556, SWP_NOZORDER);
    check(s_lastSize.cx, width);
    check(countErrors(screen, width, height), 0u);
    ShowWindow(window, SW_MAXIMIZE);
    check(countErrors(screen, width, height), 0u);
    restore(window);
    check(countErrors(screen, width, height), 0u);

    // the wheel tells its position on the desktop
    const POINT place = screen.toMonitor({width / 3, height / 4});
    SendMessageW(window, WM_MOUSEWHEEL, 0, MAKELPARAM(place.x, place.y));
    check(s_lastCursorPosition.x, width / 3);
    check(s_lastCursorPosition.y, height / 4);
    screen.close();
    DestroyWindow(window);
}

// the frame works like the one of any other window, and the game does not learn about it
static void testFrame()
{
    const HWND window = createWindow();
    Screen screen;
    openScreen(screen, window, 640, 480);
    const RECT place = getPlace(window);
    const LPARAM title = MAKELPARAM(place.left + 100, place.top + 15);
    check(SendMessageW(window, WM_NCHITTEST, 0, title), HTCAPTION);
    check(SendMessageW(window, WM_NCHITTEST, 0, MAKELPARAM(place.left + 100, place.bottom - 3)), HTBOTTOM);
    SendMessageW(window, WM_NCMOUSEMOVE, HTCAPTION, title);
    check(SendMessageW(window, WM_MOUSEACTIVATE, reinterpret_cast<WPARAM>(window), MAKELPARAM(HTCLOSE, WM_NCLBUTTONDOWN)), MA_ACTIVATE);

    // the key Alt does not open the menu of the window, Escape would close it
    PostMessageW(window, WM_KEYDOWN, VK_ESCAPE, 0);
    SendMessageW(window, WM_SYSCOMMAND, SC_KEYMENU, 0);
    SendMessageW(window, WM_SYSCOMMAND, SC_KEYMENU, 'x');
    check(s_frameMessages, 0u);

    SendMessageW(window, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
    check(IsZoomed(window), TRUE);
    SendMessageW(window, WM_SYSCOMMAND, SC_RESTORE, 0);
    checkPlace(window, place);
    SendMessageW(window, WM_SYSCOMMAND, SC_MINIMIZE, 0);
    check(IsIconic(window), TRUE);
    SendMessageW(window, WM_SYSCOMMAND, SC_CLOSE, 0);
    check(IsWindow(window), FALSE);
    screen.close();
}

// the window stays as the player has left it when the game changes its resolution
static void testPlace()
{
    HWND window = createWindow();
    Screen screen;
    openScreen(screen, window, 640, 480);
    SetWindowPos(window, nullptr, 100, 50, 901, 556, SWP_NOZORDER);
    openScreen(screen, window, 1024, 768);
    openScreen(screen, window, 1280, 1024);
    checkPlace(window, {100, 50, 1001, 606});

    // without bars it gets the proportions of every image and keeps its center and its height, also after many changes,
    // where an odd and an even width must not add up
    openScreen(screen, window, 640, 480);
    RECT place = {0, 0, 651, 488}, client;
    AdjustWindowRect(&place, WS_OVERLAPPEDWINDOW, FALSE);
    OffsetRect(&place, 200, 150);
    SetWindowPos(window, nullptr, place.left, place.top, place.right - place.left, place.bottom - place.top, SWP_NOZORDER);

    for(uint i = 0; i < 10; i++) {
        openScreen(screen, window, 1280, 1024);
        GetClientRect(window, &client);
        check(client.right, 610);
        check(client.bottom, 488);
        openScreen(screen, window, 640, 480);
    }

    checkPlace(window, place);

    // a maximized window stays so and does not take the focus from another one, a minimized one does not come back
    ShowWindow(window, SW_MAXIMIZE);
    const HWND other = createWindow();
    openScreen(screen, window, 1280, 1024);
    check(IsZoomed(window), TRUE);
    check(GetActiveWindow() == other, true);
    ShowWindow(window, SW_MINIMIZE);
    openScreen(screen, window, 640, 480);
    check(IsIconic(window), TRUE);
    DestroyWindow(other);

    // the player can bring it back while the game has no screen
    screen.close();
    restore(window);
    openScreen(screen, window, 640, 480);
    checkPlace(window, place);
    screen.close();
    checkPlace(window, place);

    // another window of the game gets the same place, also when the last one ends before its screen,
    // while one in which the game does not want the full screen does not count
    openScreen(screen, window, 640, 480);
    SetWindowPos(window, nullptr, 200, 100, 700, 500, SWP_NOZORDER);
    DestroyWindow(window);
    window = createWindow();
    check(screen.open(window, 640, 480, 60, false), true);
    screen.close();
    checkPlace(window, {0, 0, 300, 200});
    openScreen(screen, window, 640, 480);
    checkPlace(window, {200, 100, 900, 600});
    screen.close();
    DestroyWindow(window);

    // a window outside of all monitors stays there
    window = createWindow(-10000);
    openScreen(screen, window, 640, 480);
    checkPlace(window, {-10000, 0, -10000 + 640, 480});
    screen.close();
    DestroyWindow(window);
}

// some games open and close the screen in another thread than their window
static void testThread()
{
    const HWND window = createWindow();
    Screen screen;
    runInThread([&] { openScreen(screen, window, 640, 480); });
    check(countErrors(screen, 640, 480), 0u);
    runInThread([&] { screen.close(); });

    // without a screen no position is converted, this one is outside of the image
    SendMessageW(window, WM_MOUSEMOVE, 0, MAKELPARAM(1500, 1000));
    check(s_lastCursorPosition.x, 1500);
    DestroyWindow(window);
}

// Windows would hide the arrow over the frame as well, so it only stays hidden for the image,
// and also not while the game has given the screen back
static void testCursor()
{
    const HWND window = createWindow();
    Screen screen;
    check(systemhook::isCursorHidden(), false);
    check(ShowCursor(FALSE), -1);

    for(uint i = 0; i < 2; i++) {
        openScreen(screen, window, 640, 480);
        check(systemhook::isCursorHidden(), true);
        SendMessageW(window, WM_SETCURSOR, reinterpret_cast<WPARAM>(window), MAKELPARAM(HTBOTTOM, WM_MOUSEMOVE));
        check(GetCursor() == LoadCursorW(nullptr, IDC_SIZENS), true);

        // nobody plays in this window, because it does not have the focus
        SendMessageW(window, WM_SETCURSOR, reinterpret_cast<WPARAM>(window), MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
        check(GetCursor() == LoadCursorW(nullptr, IDC_ARROW), true);
        screen.close();
        check(ShowCursor(TRUE), 1);
        check(ShowCursor(FALSE), 0);
    }

    // the game shows it again while it has no screen
    check(ShowCursor(TRUE), 1);
    openScreen(screen, window, 640, 480);
    check(systemhook::isCursorHidden(), false);
    screen.close();
    DestroyWindow(window);
}

int main()
{
    if(!hideDesktop())
        return 1;

    check(g_config.fullscreen, false);
    const WNDCLASSW type = {.lpfnWndProc = windowProc, .lpszClassName = L"Screen"};
    RegisterClassW(&type);

    testFirstWindow();
    for(const SIZE size : {SIZE(640, 480), SIZE(320, 200), SIZE(800, 600), SIZE(1024, 768), SIZE(1600, 1200)})
        testPositions(size.cx, size.cy);

    testFrame();
    testPlace();
    testThread();
    testCursor();
    return g_failures;
}
