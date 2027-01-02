/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#ifndef TYPES_H
#define TYPES_H

#include <cstddef>
#include <cstdint>

typedef unsigned char uchar;
typedef unsigned short ushort;
typedef unsigned int uint;
typedef unsigned long ulong;

typedef uint64_t uint64;
typedef uint32_t uint32;
typedef uint16_t uint16;
typedef uint8_t uint8;
typedef int64_t int64;
typedef int32_t int32;
typedef int16_t int16;
typedef int8_t int8;

// bytes behind the pixels and the vertices which a game gets, because some write a little more than there is
constexpr uint MEMORY_RESERVE = 64;

// rounds a number up to a multiple of another one, which has to be a power of two
constexpr uint roundUp(uint value, uint multiple) { return (value + multiple - 1) & ~(multiple - 1); }

#endif
