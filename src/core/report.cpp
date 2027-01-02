/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "report.h"
#include "systemhook.h"
#include "types.h"

#include <bit>
#include <cstring>
#include <filesystem>
#include <format>

std::string report::toUtf8(const wchar_t* text)
{
    char result[MAX_PATH * 3] = {};
    WideCharToMultiByte(CP_UTF8, 0, text, -1, result, sizeof(result), nullptr, nullptr);
    return result;
}

static std::filesystem::path getPath(HMODULE module)
{
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(module, path, MAX_PATH);
    return path;
}

static uint64 getProcessStart()
{
    FILETIME start = {}, end, kernel, user;
    GetProcessTimes(GetCurrentProcess(), &start, &end, &kernel, &user);
    return std::bit_cast<uint64>(start);
}

static std::string getHeader()
{
    // a game with a compatibility mode gets an older version from Windows, the right one is in the memory which all processes share with it
    const auto* const shared = reinterpret_cast<const uint32*>(0x7ffe0000);

    // a program can write anything into this variable, but the names of folders stay out of the report
    char modes[512] = {};
    const bool known = GetEnvironmentVariableA("__COMPAT_LAYER", modes, sizeof(modes)) < sizeof(modes) && !std::strpbrk(modes, "\\/");
    return std::format("Rastermancer " VERSION " in {}\r\nWindows {}.{}.{}, running for {} days, compatibility modes: {}\r\n", report::toUtf8(getPath(nullptr).filename().c_str()), shared[0x26c / 4], shared[0x270 / 4], shared[0x260 / 4], GetTickCount64() / 86'400'000, !known ? "unknown" : *modes ? modes : "none");
}

void report::print(const std::string& text)
{
    static const uint64 START = getProcessStart();
    static const std::string LIBRARY = toUtf8(getPath(systemhook::getOwnModule()).filename().c_str());
    static const std::filesystem::path PATH = getPath(nullptr).replace_filename(L"rastermancer-report.txt");

    // the first line after the start of a game begins the file anew, all of its libraries write into the same one
    WIN32_FILE_ATTRIBUTE_DATA last;
    const bool isFirst = !GetFileAttributesExW(PATH.c_str(), GetFileExInfoStandard, &last) || std::bit_cast<uint64>(last.ftLastWriteTime) < START;
    const HANDLE file = CreateFileW(PATH.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, isFirst ? CREATE_ALWAYS : OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);

    // the folder of a game can be protected
    if(file == INVALID_HANDLE_VALUE)
        return;

    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    const std::string line = (isFirst ? getHeader() : "") + std::format("{} ms, {}: {}\r\n", (std::bit_cast<uint64>(now) - START) / 10'000, LIBRARY, text);

    DWORD written = 0;
    WriteFile(file, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
    CloseHandle(file);
}
