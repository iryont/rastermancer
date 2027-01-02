/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include <core/types.h>

#include <algorithm>
#include <filesystem>
#include <format>
#include <string>
#include <vector>
#include <windows.h>
#include <shellapi.h>

// the controls look like those of the Windows of today
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

struct Choice
{
    uint value;
    std::wstring text;
};

// a line of rastermancer.ini and what its list offers
struct Setting
{
    const wchar_t* name;
    uint fallback; // without the line, as in src/core/config.cpp
    std::vector<Choice> choices;
    uint value = 0; // in the file
};

// from the top of the window to its bottom, settings.rc numbers the lists in this order
static Setting s_settings[] = {
    {L"FullScreen", 1, {{1, L"Full screen"}, {0, L"Window"}}},
    {L"Scale", 0, {{0, L"Automatic, fits your monitor"}, {1, L"1x, like the game (fastest)"}, {2, L"2x"}, {3, L"3x"}, {4, L"4x"}}},
    {L"Antialiasing", 1, {{1, L"Off (fastest)"}, {2, L"2x"}, {4, L"4x"}, {8, L"8x (smoothest)"}}},
    {L"Anisotropy", 1, {{1, L"Off"}, {2, L"2x"}, {4, L"4x"}, {8, L"8x"}, {16, L"16x (sharpest)"}}},
    {L"Brightness", 100, {{80, L"Darker"}, {100, L"Normal"}, {130, L"Brighter"}, {170, L"Much brighter"}}},
    {L"MaxFPS", 0, {{0, L"As the game expects (best)"}, {30, L"30 (if the game runs too fast)"}, {60, L"60 (if the game runs too fast)"}, {75, L"75 (smoother, may run too fast)"}, {120, L"120 (smoother, may run too fast)"}, {144, L"144 (smoother, may run too fast)"}, {240, L"240 (smoother, may run too fast)"}}},
    {L"ShowFPS", 0, {{0, L"No"}, {1, L"Yes, in the upper left corner"}}},
};

static std::filesystem::path s_program;
static std::filesystem::path s_file; // rastermancer.ini beside this program, where the libraries look for it

enum Control
{
    CONTROL_DEFAULTS = 3,
    CONTROL_LIST = 100,
};

static constexpr wchar_t WRITE[] = L"write"; // the first argument of a second start, the names and values to write follow
static constexpr int FOOTER_TOP = 143; // where the gray area with the buttons begins, in the units of settings.rc

static HWND getList(HWND window, const Setting& setting)
{
    return GetDlgItem(window, CONTROL_LIST + static_cast<int>(&setting - s_settings));
}

static void selectValue(HWND window, const Setting& setting, uint value)
{
    const auto choice = std::ranges::find(setting.choices, value, &Choice::value);
    SendMessageW(getList(window, setting), CB_SETCURSEL, choice - setting.choices.begin(), 0);
}

// gives a label the height of its list, so that both texts are on one line, because Windows enlarges a list less than the letters
static void alignLabel(HWND list)
{
    const HWND label = GetWindow(list, GW_HWNDPREV); // stands before the list in settings.rc
    RECT listArea, labelArea;
    GetWindowRect(list, &listArea);
    GetWindowRect(label, &labelArea);
    SetWindowPos(label, nullptr, 0, 0, labelArea.right - labelArea.left, listArea.bottom - listArea.top, SWP_NOMOVE | SWP_NOZORDER);
}

static void loadSettings(HWND window)
{
    for(Setting& setting : s_settings) {
        setting.value = GetPrivateProfileIntW(L"Rastermancer", setting.name, setting.fallback, s_file.c_str());

        // a value which somebody has written into the file stays there and is shown as it is
        if(!std::ranges::contains(setting.choices, setting.value, &Choice::value))
            setting.choices.push_back({setting.value, std::to_wstring(setting.value)});

        for(const Choice& choice : setting.choices)
            SendMessageW(getList(window, setting), CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(choice.text.c_str()));

        selectValue(window, setting, setting.value);
        alignLabel(getList(window, setting));
    }
}

static bool writeValue(const wchar_t* name, const wchar_t* value)
{
    return WritePrivateProfileStringW(L"Rastermancer", name, value, s_file.c_str());
}

// only an administrator may write into a folder like Program Files, so Windows asks for this right
// and a second start of this program writes the names and values
static bool writeAsAdministrator(HWND window, const std::wstring& changes)
{
    SHELLEXECUTEINFOW start = {
        .cbSize = sizeof(start),
        .fMask = SEE_MASK_NOCLOSEPROCESS,
        .hwnd = window,
        .lpVerb = L"runas",
        .lpFile = s_program.c_str(),
        .lpParameters = changes.c_str(),
    };

    if(!ShellExecuteExW(&start))
        return false;

    DWORD result = 1;
    WaitForSingleObject(start.hProcess, INFINITE);
    GetExitCodeProcess(start.hProcess, &result);
    CloseHandle(start.hProcess);
    return result == 0;
}

// only writes what has changed, so the file keeps its comments and everything which this window does not know
static bool saveSettings(HWND window)
{
    bool success = true;
    std::wstring changes = WRITE;
    for(const Setting& setting : s_settings) {
        const uint value = setting.choices[SendMessageW(getList(window, setting), CB_GETCURSEL, 0, 0)].value;
        if(value != setting.value) {
            success &= writeValue(setting.name, std::to_wstring(value).c_str());
            changes += std::format(L" {} {}", setting.name, value);
        }
    }

    if(success || writeAsAdministrator(window, changes))
        return true;

    MessageBoxW(window, L"Windows does not let this program change rastermancer.ini in this folder.", L"Rastermancer", MB_ICONWARNING);
    return false;
}

static INT_PTR CALLBACK windowProc(HWND window, UINT message, WPARAM wParam, LPARAM)
{
    if(message == WM_INITDIALOG) {
        // many games have their program in a folder like Bin, only the one above it tells which game it is
        const std::filesystem::path folder = s_program.parent_path();
        SetWindowTextW(window, std::format(L"Rastermancer - {}", (folder.parent_path().filename() / folder.filename()).wstring()).c_str());
        loadSettings(window);
        return TRUE;
    }

    if(message == WM_ERASEBKGND) {
        // the lists are on white, the buttons below them on the gray of Windows
        RECT area, footer = {0, FOOTER_TOP};
        GetClientRect(window, &area);
        MapDialogRect(window, &footer);
        FillRect(reinterpret_cast<HDC>(wParam), &area, GetSysColorBrush(COLOR_WINDOW));
        area.top = footer.top;
        FillRect(reinterpret_cast<HDC>(wParam), &area, GetSysColorBrush(COLOR_BTNFACE));
        return TRUE;
    }

    if(message == WM_CTLCOLORSTATIC)
        return reinterpret_cast<INT_PTR>(GetSysColorBrush(COLOR_WINDOW));
    if(message != WM_COMMAND)
        return FALSE;

    const WORD control = LOWORD(wParam);
    if(control == CONTROL_DEFAULTS) {
        for(const Setting& setting : s_settings)
            selectValue(window, setting, setting.fallback);
    } else if(control == IDCANCEL || (control == IDOK && saveSettings(window)))
        EndDialog(window, 0);

    return TRUE;
}

// tells whether another program is beside this one, the libraries only work in the folder of a game
static bool hasGame()
{
    std::error_code error;
    return std::ranges::any_of(std::filesystem::directory_iterator(s_program.parent_path(), error), [](const auto& entry) { return _wcsicmp(entry.path().extension().c_str(), L".exe") == 0 && _wcsicmp(entry.path().c_str(), s_program.c_str()) != 0; });
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, wchar_t*, int)
{
    SetProcessDPIAware();

    wchar_t name[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, name, MAX_PATH);
    s_program = name;
    s_file = std::filesystem::path(s_program).replace_filename(L"rastermancer.ini");

    if(__argc > 1 && __wargv[1] == std::wstring_view(WRITE)) {
        bool success = true;
        for(int i = 2; i + 1 < __argc; i += 2)
            success &= writeValue(__wargv[i], __wargv[i + 1]);

        return success ? 0 : 1;
    }

    if(!hasGame()) {
        MessageBoxW(nullptr, L"There is no game in this folder.\nCopy all files of Rastermancer beside the .exe file of your game first.", L"Rastermancer", MB_ICONINFORMATION);
        return 0;
    }

    DialogBoxParamW(instance, MAKEINTRESOURCEW(1), nullptr, windowProc, 0);
    return 0;
}
