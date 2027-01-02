/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef DIRECT3D7_H
#define DIRECT3D7_H

#include <d3d9.h>
#include <ddraw.h>

// the old headers give many names of Direct3D 9 another meaning, so they have a namespace
#undef DIRECT3D_VERSION
#define DIRECT3D_VERSION 0x0700
namespace d3d7
{
#include <d3d.h>
}

#endif
