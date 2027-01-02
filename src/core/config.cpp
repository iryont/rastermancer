/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "config.h"
#include "report.h"

#include <algorithm>
#include <filesystem>
#include <format>
#include <windows.h>

static Config loadConfig()
{
    wchar_t program[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, program, MAX_PATH);
    const std::filesystem::path path = std::filesystem::path(program).replace_filename(L"rastermancer.ini");
    const auto read = [&](const wchar_t* name, uint fallback) { return GetPrivateProfileIntW(L"Rastermancer", name, fallback, path.c_str()); };

    const Config config = {
        .fullscreen = read(L"FullScreen", 1) != 0,
        .scale = read(L"Scale", 0),
        .antialiasing = read(L"Antialiasing", 1),
        .anisotropy = std::clamp(read(L"Anisotropy", 1), 1u, 16u),
        .brightness = std::clamp(read(L"Brightness", 100), 50u, 200u),
        .maxFps = read(L"MaxFPS", 0),
        .showFps = read(L"ShowFPS", 0) != 0,
    };

    report::print(std::format("FullScreen={:d} Scale={} Antialiasing={} Anisotropy={} Brightness={} MaxFPS={} ShowFPS={:d}", config.fullscreen, config.scale, config.antialiasing, config.anisotropy, config.brightness, config.maxFps, config.showFps));
    return config;
}

const Config g_config = loadConfig();
