/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "screen.h"
#include "config.h"
#include "report.h"
#include "systemhook.h"

#include <algorithm>
#include <cmath>
#include <commctrl.h>
#include <format>
#include <windowsx.h>

// Windows enlarges the image of an old program once more when the user has set larger letters,
// this call only prevents it before the program has its first window
[[maybe_unused]] static const BOOL isDpiAware = SetProcessDPIAware();

// where the player has left the window and which resolution it had, because the next one which the game sets opens another screen
static WINDOWPLACEMENT s_lastPlacement = {};
static uint s_lastWidth = 0, s_lastHeight = 0;

// tells where a window is, while Windows only knows where one at a side of the monitor was before
static void readPlacement(HWND window, WINDOWPLACEMENT& placement)
{
    placement.length = sizeof(placement);
    if(!GetWindowPlacement(window, &placement) || placement.showCmd != SW_SHOWNORMAL)
        return;

    MONITORINFO info = {sizeof(info)};
    GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &info);
    GetWindowRect(window, &placement.rcNormalPosition);

    // a placement counts from the corner of the free part of the monitor
    OffsetRect(&placement.rcNormalPosition, info.rcMonitor.left - info.rcWork.left, info.rcMonitor.top - info.rcWork.top);
}

bool Screen::open(HWND window, uint width, uint height, uint refreshRate, bool fullscreen)
{
    close();
    if(!g_renderer.open())
        return false;

    // some games leave the window to the library
    m_created = !window;
    if(!window)
        window = CreateWindowExW(0, L"Static", L"Rastermancer", WS_POPUP | WS_VISIBLE, 0, 0, width, height, nullptr, nullptr, nullptr, nullptr);

    m_window = window;
    m_fullscreen = fullscreen;
    m_windowed = !fullscreen;
    m_width = width;
    m_height = height;
    m_refreshRate = std::max(refreshRate, g_config.maxFps);
    setGamma([](uint, uint value) { return value / 255.0f; });

    readPlacement(window, m_placement);
    m_style = GetWindowLongPtrW(window, GWL_STYLE);
    if(fullscreen && g_config.fullscreen)
        coverMonitor();
    else if(fullscreen)
        openWindow();

    // the image of a full screen fills the window, but it never has more than twice as many pixels
    uint scale = g_config.scale;
    if(!scale && fullscreen) {
        RECT client = {};
        GetClientRect(window, &client);
        const float horizontal = static_cast<float>(client.right) / width;
        const float vertical = static_cast<float>(client.bottom) / height;
        scale = static_cast<uint>(std::min(std::ceil(std::min(horizontal, vertical)), std::sqrt(2.0f * horizontal * vertical)));
    }

    m_scale = std::max(std::min(scale, Renderer::LARGEST_SIZE / std::max(width, height)), 1u);

    ComPtr<IDXGIDevice> device;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory> factory;
    g_renderer.getDevice()->QueryInterface(IID_PPV_ARGS(&device));
    device->GetAdapter(&adapter);
    adapter->GetParent(IID_PPV_ARGS(&factory));

    // the old way of presenting, unlike the newer ones it leaves the window usable for other graphics libraries
    DXGI_SWAP_CHAIN_DESC desc = {};
    desc.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 1;
    desc.OutputWindow = window;
    desc.Windowed = TRUE;

    const HRESULT result = factory->CreateSwapChain(g_renderer.getDevice(), &desc, &m_swapChain);
    report::print(std::format("screen of {}x{} pixels, {} times as large, answer {:#x}", width, height, m_scale, static_cast<uint>(result)));
    m_presentAnswers.clear();
    if(FAILED(result)) {
        close();
        return false;
    }

    factory->MakeWindowAssociation(window, DXGI_MWA_NO_WINDOW_CHANGES);
    return true;
}

void Screen::close()
{
    if(!m_window)
        return;

    m_buffer = {};
    m_swapChain.Reset();

    if(m_fullscreen)
        convertMessages(false);

    systemhook::unhookSystem(this);

    // many games give the full screen back as long as another program has the focus, the window of the player stays as it is
    if(m_fullscreen && m_windowed)
        readPlacement(m_window, s_lastPlacement);

    if(m_created)
        DestroyWindow(m_window);
    else if(!m_windowed) {
        SetWindowLongPtrW(m_window, GWL_STYLE, m_style);
        if(m_menu)
            SetMenu(m_window, m_menu);

        SetWindowPlacement(m_window, &m_placement);
    }

    m_window = nullptr;
}

void Screen::uncover() const
{
    // this is the window itself when nothing lies in front of it, and a dialog is not empty because its buttons are windows as well
    const HWND front = GetWindow(m_window, GW_ENABLEDPOPUP);
    const RECT game = getGameArea();
    RECT area;
    if(front != m_window && !GetWindow(front, GW_CHILD) && GetWindowRect(front, &area) && EqualRect(&area, &game))
        ShowWindowAsync(front, SW_HIDE);
}

void Screen::present(ID3D11ShaderResourceView* image, bool waits, const float4& source)
{
    RECT client = {};
    GetClientRect(m_window, &client);
    g_renderer.clearState();
    if(!client.right || !client.bottom || !resizeBuffer(client.right, client.bottom))
        return;

    const Quad quad = {.destination = getImageArea(client), .source = source, .resolution = {static_cast<float>(m_width), static_cast<float>(m_height)}};
    const float black[4] = {};
    g_renderer.getContext()->ClearRenderTargetView(m_buffer.target.Get(), black);
    g_renderer.setTarget(m_buffer);
    g_renderer.setConstants(1, m_gamma);
    g_renderer.drawQuad(QUAD_PRESENT, quad, image);

    if(g_config.showFps)
        drawFrameRate();

    // the graphics card gives most pictures the same answer, which is zero when it shows them
    const HRESULT result = m_swapChain->Present(waits, 0);
    if(m_presentAnswers.insert(result).second)
        report::print(std::format("{} picture, answer {:#x}", m_presentAnswers.size() == 1 ? "first" : "later", static_cast<uint>(result)));
}

void Screen::drawFrameRate()
{
    if(m_frameRate.count()) {
        const D3D11_SUBRESOURCE_DATA level = {m_frameRate.getPixels(), m_frameRate.getWidth() * 4};
        m_frameRateImage = g_renderer.createImage(CD3D11_TEXTURE2D_DESC(DXGI_FORMAT_B8G8R8A8_UNORM, m_frameRate.getWidth(), FrameRate::HEIGHT, 1, 1), &level);
    }

    const float scale = static_cast<float>(FrameRate::getScale(m_buffer.height));
    const float4 corner = {0.0f, 0.0f, m_frameRateImage.width * scale / m_buffer.width, m_frameRateImage.height * scale / m_buffer.height};
    g_renderer.drawQuad(QUAD_COPY, {.destination = corner, .source = WHOLE_IMAGE}, m_frameRateImage.view.Get());
}

float4 Screen::getImageArea(const RECT& window) const
{
    // the image of a full screen keeps its proportions, black bars fill the rest
    const float horizontal = static_cast<float>(window.right - window.left) / m_width;
    const float vertical = static_cast<float>(window.bottom - window.top) / m_height;
    const float x = m_fullscreen ? std::min(vertical / horizontal, 1.0f) / 2.0f : 0.5f;
    const float y = m_fullscreen ? std::min(horizontal / vertical, 1.0f) / 2.0f : 0.5f;
    return {0.5f - x, 0.5f - y, 0.5f + x, 0.5f + y};
}

POINT Screen::toGame(POINT position) const
{
    if(m_windowed)
        ScreenToClient(m_window, &position);

    const RECT monitor = getMonitor();
    const float4 image = getImageArea(monitor);

    const auto convert = [](LONG value, LONG size, float start, float end, uint resolution) {
        const float place = ((value + 0.5f) / size - start) / (end - start);
        return std::clamp(static_cast<LONG>(std::floor(place * resolution)), 0l, static_cast<LONG>(resolution) - 1);
    };

    return {
        .x = monitor.left + convert(position.x - monitor.left, monitor.right - monitor.left, image.x, image.z, m_width),
        .y = monitor.top + convert(position.y - monitor.top, monitor.bottom - monitor.top, image.y, image.w, m_height),
    };
}

POINT Screen::toMonitor(const POINT& position) const
{
    // the result is the center of the enlarged pixel, so it always leads back to the same one
    const RECT monitor = getMonitor();
    const float4 image = getImageArea(monitor);
    const auto convert = [](LONG value, LONG size, float start, float end, uint resolution) { return static_cast<LONG>(((value + 0.5f) / resolution * (end - start) + start) * size); };

    POINT result = {
        .x = monitor.left + convert(position.x - monitor.left, monitor.right - monitor.left, image.x, image.z, m_width),
        .y = monitor.top + convert(position.y - monitor.top, monitor.bottom - monitor.top, image.y, image.w, m_height),
    };

    if(m_windowed)
        ClientToScreen(m_window, &result);

    return result;
}

RECT Screen::getMonitor() const
{
    // a minimized window has no inside
    RECT client;
    return m_windowed && GetClientRect(m_window, &client) && !IsRectEmpty(&client) ? client : m_monitor;
}

LRESULT CALLBACK Screen::windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR data)
{
    const Screen& screen = *reinterpret_cast<const Screen*>(data);
    const RECT& monitor = screen.m_monitor;

    if(screen.m_windowed) {
        // some games destroy their window before they give the screen back
        if(message == WM_DESTROY)
            readPlacement(window, s_lastPlacement);

        const WPARAM command = message == WM_SYSCOMMAND ? wParam & 0xfff0 : 0;

        // the key Alt would stop the game to open the menu of the window, only together with the space bar it does,
        // and a game without a window of its own would not notice that somebody closes ours
        if((command == SC_KEYMENU && lParam != ' ') || (command == SC_CLOSE && screen.m_created))
            return 0;

        // many games turn off the frame and its commands or pause when somebody uses it, because they believe that they have the full screen,
        // so Windows gets both without asking them, only the commands for the screen saver and the monitor still belong to the game
        const bool isCommand = command >= SC_SIZE && command != SC_SCREENSAVE && command != SC_MONITORPOWER; // SC_SIZE is the first one

        const bool isFrame =
            message == WM_NCHITTEST ||
            message == WM_GETMINMAXINFO ||
            (message >= WM_NCMOUSEMOVE && message <= WM_NCXBUTTONDBLCLK) ||
            ((message == WM_SETCURSOR || message == WM_MOUSEACTIVATE) && LOWORD(lParam) != HTCLIENT);

        // Windows needs the mouse until a click on the frame or a command is done, while a game which gets the focus with the click takes it at once
        const bool needsMouse = isCommand || message == WM_NCLBUTTONDOWN;
        if(needsMouse || (message == WM_MOUSEACTIVATE && HIWORD(lParam) == WM_NCLBUTTONDOWN))
            systemhook::freeCursor(true);

        if(isCommand || isFrame) {
            const LRESULT result = DefWindowProcW(window, message, wParam, lParam);
            if(needsMouse)
                systemhook::freeCursor(false);

            return result;
        }

        // a game which hides the arrow only means its image, and only as long as somebody plays
        if(message == WM_SETCURSOR && systemhook::isCursorHidden()) {
            SetCursor(systemhook::isGameInBackground() ? LoadCursorW(nullptr, IDC_ARROW) : nullptr);
            return TRUE;
        }

        // the area which the game has chosen for the mouse moves with the window and counts again when that gets the focus back
        if(message == WM_WINDOWPOSCHANGED || message == WM_SETFOCUS)
            systemhook::holdCursor();
        if(message == WM_MOVE)
            lParam = 0; // the game believes that its window begins in the corner of the monitor
    } else if(message == WM_WINDOWPOSCHANGING && !IsIconic(window)) {
        // the window keeps covering the monitor when the game moves it to where its own resolution needs it
        auto* position = reinterpret_cast<WINDOWPOS*>(lParam);
        position->x = monitor.left;
        position->y = monitor.top;
        position->cx = monitor.right - monitor.left;
        position->cy = monitor.bottom - monitor.top;
    }

    if(message == WM_SIZE && wParam != SIZE_MINIMIZED)
        lParam = MAKELPARAM(screen.m_width, screen.m_height);
    else if(message >= WM_MOUSEFIRST && message <= WM_MOUSELAST) {
        // only the wheel tells the position on the desktop instead of the one in the window
        const bool wheel = message == WM_MOUSEWHEEL || message == WM_MOUSEHWHEEL;
        const POINT origin = {wheel ? 0 : monitor.left, wheel ? 0 : monitor.top};
        POINT position = {origin.x + GET_X_LPARAM(lParam), origin.y + GET_Y_LPARAM(lParam)};
        if(!wheel && screen.m_windowed) {
            systemhook::freeCursor(false); // a click on the frame can end without its message, but the mouse is over the image again
            ClientToScreen(window, &position);
        }

        position = screen.toGame(position);
        lParam = MAKELPARAM(position.x - origin.x, position.y - origin.y);
    }

    return DefSubclassProc(window, message, wParam, lParam);
}

// this message means nothing to a game
static const UINT REQUEST_MESSAGE = RegisterWindowMessageW(L"Rastermancer");

LRESULT CALLBACK Screen::requestProc(int code, WPARAM wParam, LPARAM lParam)
{
    const CWPSTRUCT& request = *reinterpret_cast<const CWPSTRUCT*>(lParam);
    if(code == HC_ACTION && request.message == REQUEST_MESSAGE)
        reinterpret_cast<const Screen*>(request.lParam)->convertMessages(request.wParam != 0);

    return CallNextHookEx(nullptr, code, wParam, lParam);
}

void Screen::convertMessages(bool enable) const
{
    const DWORD thread = GetWindowThreadProcessId(m_window, nullptr);
    if(thread == GetCurrentThreadId()) {
        const auto id = reinterpret_cast<UINT_PTR>(this);
        if(enable)
            SetWindowSubclass(m_window, windowProc, id, id);
        else
            RemoveWindowSubclass(m_window, windowProc, id);

        if(enable && m_windowed)
            systemhook::takeCursorCount();
    } else if(thread) {
        // Windows only lets the thread of the window do this, while some games open their screen in another one
        const HHOOK hook = SetWindowsHookExW(WH_CALLWNDPROC, requestProc, nullptr, thread);
        SendMessageW(m_window, REQUEST_MESSAGE, enable, reinterpret_cast<LPARAM>(this));
        UnhookWindowsHookEx(hook);
    }
}

void Screen::coverMonitor()
{
    MONITORINFO info = {sizeof(info)};
    GetMonitorInfoW(MonitorFromWindow(m_window, MONITOR_DEFAULTTOPRIMARY), &info);
    m_monitor = info.rcMonitor;

    // the image also covers the menu of the window, where a child window has a number instead
    m_menu = m_style & WS_CHILD ? nullptr : GetMenu(m_window);
    if(m_menu)
        SetMenu(m_window, nullptr);

    SetWindowLongPtrW(m_window, GWL_STYLE, WS_POPUP | (m_style & WS_VISIBLE));
    convertMessages(true);
    systemhook::hookSystem(this);
    SetWindowPos(m_window, HWND_TOP, m_monitor.left, m_monitor.top, m_monitor.right - m_monitor.left, m_monitor.bottom - m_monitor.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
}

void Screen::openWindow()
{
    // a window which is outside of all monitors stays there
    MONITORINFO info = {sizeof(info)};
    if(!GetMonitorInfoW(MonitorFromWindow(m_window, MONITOR_DEFAULTTONULL), &info)) {
        RECT area = {0, 0, static_cast<LONG>(m_width), static_cast<LONG>(m_height)};
        AdjustWindowRect(&area, static_cast<DWORD>(m_style), GetMenu(m_window) != nullptr);
        SetWindowPos(m_window, nullptr, 0, 0, area.right - area.left, area.bottom - area.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        return;
    }

    // the window of such a game often has no frame, because nobody was meant to see it
    SetWindowLongPtrW(m_window, GWL_STYLE, (m_style & ~WS_POPUP) | WS_OVERLAPPEDWINDOW);

    // the cross of our own window shows that it has no effect, see windowProc
    if(m_created)
        EnableMenuItem(GetSystemMenu(m_window, FALSE), SC_CLOSE, MF_GRAYED);

    m_windowed = true;
    m_monitor = {0, 0, static_cast<LONG>(m_width), static_cast<LONG>(m_height)};
    convertMessages(true);
    systemhook::hookSystem(this);

    RECT frame = {};
    AdjustWindowRect(&frame, WS_OVERLAPPEDWINDOW, GetMenu(m_window) != nullptr);
    const LONG frameWidth = frame.right - frame.left;
    const LONG frameHeight = frame.bottom - frame.top;

    // returns the width with which a window of this height shows an image without bars
    const auto getWidth = [&](LONG height, uint imageWidth, uint imageHeight) { return std::lround(static_cast<float>(height - frameHeight) * imageWidth / imageHeight) + frameWidth; };

    RECT& area = s_lastPlacement.rcNormalPosition;
    if(!s_lastPlacement.length) {
        // the first window leaves some room beside it, but shows the image at least in its resolution as long as that fits
        const LONG workWidth = info.rcWork.right - info.rcWork.left;
        const LONG workHeight = info.rcWork.bottom - info.rcWork.top;
        const float largest = std::min(static_cast<float>(workWidth - frameWidth) / m_width, static_cast<float>(workHeight - frameHeight) / m_height);
        const float scale = std::min(std::max(largest * 5.0f / 6.0f, 1.0f), largest);
        const LONG height = std::lround(m_height * scale) + frameHeight;
        const LONG width = getWidth(height, m_width, m_height);

        // a placement counts from the corner of the free part of the monitor
        const LONG left = info.rcMonitor.left + (workWidth - width) / 2;
        const LONG top = info.rcMonitor.top + (workHeight - height) / 2;
        s_lastPlacement = {.length = sizeof(s_lastPlacement), .showCmd = SW_SHOWNORMAL, .rcNormalPosition = {left, top, left + width, top + height}};
    } else {
        // a window without bars stays so in every resolution and keeps its center and its height, any other shape is the choice of the player
        const LONG height = area.bottom - area.top;
        if(area.right - area.left == getWidth(height, s_lastWidth, s_lastHeight)) {
            const LONG width = getWidth(height, m_width, m_height);
            area.left += (area.right - area.left) / 2 - width / 2;
            area.right = area.left + width;
        }

        // the window stays minimized or maximized without taking the focus, and a new one of the game is as large as the last one
        const bool isMaximized = IsZoomed(m_window) || s_lastPlacement.showCmd == SW_SHOWMAXIMIZED;
        s_lastPlacement.showCmd = IsIconic(m_window) ? SW_SHOWMINNOACTIVE : isMaximized ? SW_SHOWMAXIMIZED : SW_SHOWNOACTIVATE;
    }

    s_lastWidth = m_width;
    s_lastHeight = m_height;

    // only after a change, because this would take a window away from the side of the monitor where the player has put it
    if(!EqualRect(&area, &m_placement.rcNormalPosition))
        SetWindowPlacement(m_window, &s_lastPlacement);

    SetWindowPos(m_window, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
}

void Screen::brighten()
{
    const float exponent = 100.0f / g_config.brightness;
    for(float4& color : m_gamma.ramp)
        color = {std::pow(color.x, exponent), std::pow(color.y, exponent), std::pow(color.z, exponent)};
}

bool Screen::resizeBuffer(uint width, uint height)
{
    if(m_buffer.width == width && m_buffer.height == height)
        return true;

    m_buffer = {};
    if(FAILED(m_swapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0)) || FAILED(m_swapChain->GetBuffer(0, IID_PPV_ARGS(&m_buffer.texture))))
        return false;

    g_renderer.getDevice()->CreateRenderTargetView(m_buffer.texture.Get(), nullptr, &m_buffer.target);
    m_buffer.width = width;
    m_buffer.height = height;
    return true;
}

// the usual functions of the system are too coarse to wait for a part of a frame
static void waitUntil(std::chrono::steady_clock::time_point time)
{
    typedef std::chrono::duration<int64, std::ratio<1, 10'000'000>> TimerTicks;
    static thread_local const HANDLE TIMER = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    const LARGE_INTEGER due = {.QuadPart = std::chrono::duration_cast<TimerTicks>(std::chrono::steady_clock::now() - time).count()};
    if(due.QuadPart >= 0)
        return;

    SetWaitableTimer(TIMER, &due, 0, nullptr, nullptr, FALSE);
    WaitForSingleObject(TIMER, INFINITE);
}

void Screen::waitForRefresh(uint interval)
{
    if(!interval && !g_config.maxFps)
        return;

    // each thread gets a refresh of its own
    const std::lock_guard lock(m_refreshMutex);

    // games of the era take their speed from the refresh rate, which is much higher on a modern monitor
    const auto now = std::chrono::steady_clock::now();
    waitUntil(m_nextFrame);
    const int64 shortest = g_config.maxFps ? 1'000'000'000 / g_config.maxFps : 0;
    m_nextFrame = std::max(m_nextFrame, now) + std::chrono::nanoseconds(std::max(1'000'000'000ll * interval / m_refreshRate, shortest));
}

// the beam is below the image for a twentieth of the time which it needs to draw one
static constexpr float BEAM_END = 1.05f;

void Screen::waitForImage() const
{
    const std::chrono::duration<float> rest((BEAM_END - getBeamPosition()) / BEAM_END / m_refreshRate);
    waitUntil(std::chrono::steady_clock::now() + std::chrono::duration_cast<std::chrono::nanoseconds>(rest));
}

float Screen::getBeamPosition() const
{
    const std::chrono::duration<double> now = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<float>(std::fmod(now.count() * m_refreshRate, 1.0)) * BEAM_END;
}
