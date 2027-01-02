/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef SCREEN_H
#define SCREEN_H

#include "config.h"
#include "framerate.h"
#include "renderer.h"

#include <chrono>
#include <mutex>
#include <set>

// shows the images of the game in its window
class Screen
{
public:
    // the size is the resolution which the game has set, a full screen covers the monitor or gets a window for the player whatever that is
    bool open(HWND window, uint width, uint height, uint refreshRate, bool fullscreen);
    void close();

    // waits until the last image was visible for the given number of refreshes of the monitor which the game has set,
    // and at least as long as the setting MaxFPS wants it for every frame
    void waitForRefresh(uint interval);
    // hides an empty window of the game which lies in front of this one and is as large as its screen
    void uncover() const;
    // shows an area of an image, either at once or with the next refresh of the real monitor
    void present(ID3D11ShaderResourceView* image, bool waits, const float4& source = WHOLE_IMAGE);
    // returns the line which that monitor draws relative to the height of the image, it is above 1 between two images
    float getBeamPosition() const;
    // waits until that monitor starts with the next image
    void waitForImage() const;
    // convert a position between the desktop and the resolution of the game, whose image is a part of the monitor or of a window
    POINT toGame(POINT position) const;
    POINT toMonitor(const POINT& position) const;

    // the curve gives the brightness from 0 to 1 for a channel and its value from 0 to 255
    template<typename F>
    void setGamma(const F& curve);

    // returns the area which the monitor would have in the resolution of the game
    RECT getGameArea() const { return {m_monitor.left, m_monitor.top, m_monitor.left + static_cast<LONG>(m_width), m_monitor.top + static_cast<LONG>(m_height)}; }
    // size of the drawn image as a multiple of the resolution
    uint getScale() const { return m_scale; }
    bool isOpen() const { return m_window != nullptr; }
    HWND getWindow() const { return m_window; }

private:
    static LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR data);
    static LRESULT CALLBACK requestProc(int code, WPARAM wParam, LPARAM lParam);

    // starts or ends that windowProc gets the messages of the window before the game
    void convertMessages(bool enable) const;
    void coverMonitor();
    // gives a game for the full screen a window which the player can move and resize
    void openWindow();
    // applies the setting of the player to the curve of the game
    void brighten();
    bool resizeBuffer(uint width, uint height);
    // counts the image which is shown and draws the number of them per second
    void drawFrameRate();
    // returns the area which the game believes to be the monitor: the real one or the inside of the window, which begins at 0, 0
    RECT getMonitor() const;
    // returns the part of the window which shows the image
    float4 getImageArea(const RECT& window) const;

    HWND m_window = nullptr;
    bool m_created = false; // by the library, because the game has no window
    bool m_fullscreen = false; // what the game wants
    bool m_windowed = false; // what it gets, also instead of a full screen
    LONG_PTR m_style = 0;
    HMENU m_menu = nullptr;
    WINDOWPLACEMENT m_placement = {};
    RECT m_monitor = {}; // which the window covers, for a full screen in a window the resolution at 0, 0
    uint m_width = 0, m_height = 0;
    uint m_scale = 1;
    uint m_refreshRate = 60;
    std::mutex m_refreshMutex;
    std::chrono::steady_clock::time_point m_nextFrame;
    ComPtr<IDXGISwapChain> m_swapChain;
    std::set<HRESULT> m_presentAnswers; // of the graphics card, each one is reported once
    Image m_buffer;
    Gamma m_gamma;
    FrameRate m_frameRate;
    Image m_frameRateImage;
};

template<typename F>
void Screen::setGamma(const F& curve) {
    for(uint value = 0; value < 256; value++)
        m_gamma.ramp[value] = {curve(0, value), curve(1, value), curve(2, value)};

    if(g_config.brightness != 100)
        brighten();
}

#endif
