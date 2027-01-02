/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef REPORT_H
#define REPORT_H

#include <string>

namespace report
{
    // returns a text of Windows in the encoding of the report
    std::string toUtf8(const wchar_t* text);
    // adds a line to rastermancer-report.txt beside the game, which players send us when something does not work,
    // so nobody may learn from it who they are, and the name of a folder often tells that
    void print(const std::string& text);
}

#endif
