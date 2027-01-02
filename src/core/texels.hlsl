/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

// returns the coordinates which a texture is read at, scale tells how many pixels of a larger image take the place of one,
// w or its reciprocal only stays the same on a surface which faces the camera
float2 keeptexels(Texture2D<float4> image, float2 uv, float2 position, float w, float scale) {
    float2 size;
    image.GetDimensions(size.x, size.y);
    float2 p = uv * size;

    float2 x = ddx(p);
    float2 y = ddy(p);
    bool copies = fwidth(w) <= abs(w) * 1e-5 && all(abs((abs(x) + abs(y)) * scale - 1.0) < 0.01);
    if(!copies)
        return uv;

    // a picture which the game copies pixel by pixel stays as it is, a filter would mix it with what is beside it in the texture,
    // so the whole pixel of the game shows the texel at its center
    float2 offset = (floor(position / scale) + 0.5) * scale - position;
    p += x * offset.x + y * offset.y;
    return (floor(p + 0.01) + 0.5) / size;
}
