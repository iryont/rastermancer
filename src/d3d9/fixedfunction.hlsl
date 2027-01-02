/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#define COMPARES_DEPTH
#include "common.hlsl"

// the pipeline of Direct3D 9 for games which do not bring their own shaders

cbuffer VertexStateConstants : register(b1)
{
    VertexState state;
};

struct Input
{
    float4 position : POSITION0;
    float4 weights : BLENDWEIGHT0;
    float4 normal : NORMAL0;
    float4 pointsize : PSIZE0;
    float4 colors[2] : COLOR0;
    float4 coordinates[8] : TEXCOORD0;
};

struct Lighting
{
    float3 ambient;
    float3 diffuse;
    float3 specular;
};

void addlight(inout Lighting lighting, LightState light, float3 position, float3 normal) {
    float3 l = -light.direction;
    float strength = 1.0;
    uint type = light.type & ~LIGHT_FADING;
    if(type != 3) { // D3DLIGHT_DIRECTIONAL
        l = light.position - position;
        float d = length(l);
        if(d > light.range)
            return;

        l /= max(d, 1e-6);
        float rest = 1.0 - d / light.range;
        strength = light.type & LIGHT_FADING ? dot(light.attenuation, float3(1.0, rest, rest * rest)) : 1.0 / max(dot(light.attenuation, float3(1.0, d, d * d)), 1e-6);
    }

    if(type == 2) { // D3DLIGHT_SPOT
        float rho = dot(-l, light.direction);
        if(rho <= light.cosPhi)
            return;

        if(rho < light.cosTheta)
            strength *= pow(saturate((rho - light.cosPhi) / (light.cosTheta - light.cosPhi)), light.falloff);
    }

    float ndotl = dot(normal, l);
    lighting.ambient += light.ambient.rgb * strength;
    // a scaled normal can give a dot product above one, only the final vertex color is clamped
    lighting.diffuse += light.diffuse.rgb * max(ndotl, 0.0) * strength;

    if(!state.specularEnabled)
        return;

    float3 viewer = state.localViewer ? normalize(position) : float3(0.0, 0.0, 1.0);
    float ndoth = dot(normal, normalize(l - viewer));
    if(ndotl > 0.0 && ndoth > 0.0)
        lighting.specular += light.specular.rgb * pow(max(ndoth, 0.0), state.materialPower) * strength;
}

// picks the color of the material or one of the vertex
float4 material(uint source, float4 color, Input input) {
    return source == 1 ? input.colors[0] : source == 2 ? input.colors[1] : color;
}

float4 texturecoordinates(uint index, Input input, float3 position, float3 normal) {
    uint4 source = state.coordinates[index];
    float4 uv = input.coordinates[source.x];
    float3 viewer = state.localViewer ? normalize(position) : float3(0.0, 0.0, 1.0);
    float3 reflection = reflect(viewer, normal);

    // the component after the last one is one, so a matrix can move the coordinates
    switch(source.y) {
        case 1: // normal in the space of the camera
            uv = float4(normal, 1.0);
            break;
        case 2: // position in the space of the camera
            uv = float4(position, 1.0);
            break;
        case 3: // reflection vector
            uv = float4(reflection, 1.0);
            break;
        case 4: // sphere map
            uv = float4(reflection.xy / (2.0 * length(reflection + float3(0.0, 0.0, -1.0))) + 0.5, 1.0, 0.0);
            break;
        default:
            if(source.w && source.z == 1)
                uv.yzw = float3(1.0, 0.0, 0.0);
            else if(source.w && source.z == 2)
                uv.zw = float2(1.0, 0.0);
            break;
    }

    return source.w ? mul(uv, state.textures[index]) : uv;
}

Interpolants fixedvertex(Input input, uint id : SV_VertexID) {
    Interpolants o = (Interpolants)0;
    input.position = scaleinput(input.position, 0);
    input.normal = scaleinput(input.normal, 2);
    [unroll]
    for(uint c = 0; c < 8; c++)
        input.coordinates[c] = scaleinput(input.coordinates[c], c + 6);

    float4 position = float4(input.position.xyz, 1.0);
    float3 normal = 0.0;
    float pointsize = vertexcommon.pointSize + input.pointsize.x;
    float4 diffuse = input.colors[0];
    float4 specular = input.colors[1];

    if(state.transformed) {
        // the position consists of pixels, z and 1 / w
        float w = input.position.w ? 1.0 / input.position.w : 1.0;
        o.position = float4((position.xy * vertexcommon.pixel + float2(-1.0, 1.0)) * w, position.z * w, w);
    } else {
        // the last weight is what the others leave
        float4 blended = 0.0;
        float rest = 1.0;
        for(uint i = 0; i <= state.blendCount; i++) {
            float weight = i < state.blendCount ? input.weights[i] : rest;
            rest -= weight;
            blended += mul(position, state.worldViews[i]) * weight;
            normal += mul(input.normal.xyz, (float3x3)state.normals[i]) * weight;
        }

        position = blended;

        // a vertex without a normal keeps its zero
        if(state.normalize)
            normal /= max(length(normal), 1e-6);

        // some games have their projection in one of the other matrices, so w already counts before this one
        o.position = mul(position, state.projection);

        if(any(state.pointScale)) {
            float d = length(position.xyz);
            pointsize *= sqrt(1.0 / (state.pointScale.x + state.pointScale.y * d + state.pointScale.z * d * d)) * 2.0 / abs(vertexcommon.pixel.y);
        }

        if(state.lighting) {
            Lighting lighting = {state.ambient.rgb, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
            for(uint l = 0; l < state.lightCount; l++)
                addlight(lighting, state.lights[l], position.xyz, normal);

            float4 source = material(state.diffuseSource, state.materialDiffuse, input);
            diffuse.rgb = material(state.emissiveSource, state.materialEmissive, input).rgb + material(state.ambientSource, state.materialAmbient, input).rgb * lighting.ambient + source.rgb * lighting.diffuse;
            diffuse.a = source.a;

            // without highlights the second color of the vertex stays
            if(state.specularEnabled) {
                float4 gloss = material(state.specularSource, state.materialSpecular, input);
                specular = float4(gloss.rgb * lighting.specular, gloss.a);
            }
        }
    }

    // without a mode the game provides the fog itself, in the alpha of the second color
    o.depthfog.z = specular.a;
    if(state.fogMode && !state.transformed)
        o.depthfog.z = fog(state.fogMode, state.rangeFog ? length(position.xyz) : abs(position.z), state.fogStart, state.fogEnd, state.fogDensity);

    o.varyings[VARYING_COLOR] = saturate(diffuse);
    o.varyings[VARYING_COLOR + 1] = saturate(specular);

    [unroll]
    for(uint t = 0; t < 8; t++) {
        uint4 source = state.coordinates[t];
        o.varyings[t] = input.coordinates[source.x];

        // most games use the coordinates of the vertices as they are
        [branch]
        if(source.y || source.w)
            o.varyings[t] = texturecoordinates(t, input, position.xyz, normal);
    }

    finishvertex(o, position, pointsize, id);
    return o;
}

// makes a rectangle of a line, which is as wide as a pixel in the resolution of the game
[maxvertexcount(4)]
void wideline(line Interpolants ends[2], inout TriangleStream<Interpolants> stream) {
    // also works for an end behind the camera
    float2 way = (ends[1].position.xy * ends[0].position.w - ends[0].position.xy * ends[1].position.w) / vertexcommon.pixel;
    float2 side = float2(-way.y, way.x) / max(length(way), 1e-6) * vertexcommon.pixel * 0.5;
    for(uint i = 0; i < 4; i++) {
        Interpolants v = ends[i >> 1];
        v.position.xy += (i & 1 ? -side : side) * v.position.w;
        stream.Append(v);
    }
}

struct Registers
{
    float4 current;
    float4 temporary;
    float4 texel;
    float4 diffuse;
    float4 specular;
    float4 constant;
};

float4 argument(uint source, Registers r) {
    float4 value;
    switch(source & 0xf) {
        case 0: // D3DTA_DIFFUSE
            value = r.diffuse;
            break;
        case 1: // D3DTA_CURRENT
            value = r.current;
            break;
        case 2: // D3DTA_TEXTURE
            value = r.texel;
            break;
        case 3: // D3DTA_TFACTOR
            value = pixelvalues.textureFactor;
            break;
        case 4: // D3DTA_SPECULAR
            value = r.specular;
            break;
        case 5: // D3DTA_TEMP
            value = r.temporary;
            break;
        default: // D3DTA_CONSTANT
            value = r.constant;
            break;
    }

    if(source & 0x10) // D3DTA_COMPLEMENT
        value = 1.0 - value;

    return source & 0x20 ? value.aaaa : value; // D3DTA_ALPHAREPLICATE
}

// calculates an operation for color and alpha together, the caller takes the part which it needs
float4 operation(uint op, float4 a0, float4 a1, float4 a2, Registers r) {
    switch(op) {
        case 2: // D3DTOP_SELECTARG1
            return a1;
        case 3: // D3DTOP_SELECTARG2
            return a2;
        case 4: // D3DTOP_MODULATE
            return a1 * a2;
        case 5: // D3DTOP_MODULATE2X
            return a1 * a2 * 2.0;
        case 6: // D3DTOP_MODULATE4X
            return a1 * a2 * 4.0;
        case 7: // D3DTOP_ADD
            return a1 + a2;
        case 8: // D3DTOP_ADDSIGNED
            return a1 + a2 - 0.5;
        case 9: // D3DTOP_ADDSIGNED2X
            return (a1 + a2 - 0.5) * 2.0;
        case 10: // D3DTOP_SUBTRACT
            return a1 - a2;
        case 11: // D3DTOP_ADDSMOOTH
            return a1 + a2 - a1 * a2;
        case 12: // D3DTOP_BLENDDIFFUSEALPHA
            return lerp(a2, a1, r.diffuse.a);
        case 13: // D3DTOP_BLENDTEXTUREALPHA
            return lerp(a2, a1, r.texel.a);
        case 14: // D3DTOP_BLENDFACTORALPHA
            return lerp(a2, a1, pixelvalues.textureFactor.a);
        case 15: // D3DTOP_BLENDTEXTUREALPHAPM
            return a1 + a2 * (1.0 - r.texel.a);
        case 16: // D3DTOP_BLENDCURRENTALPHA
            return lerp(a2, a1, r.current.a);
        case 18: // D3DTOP_MODULATEALPHA_ADDCOLOR
            return a1 + a1.a * a2;
        case 19: // D3DTOP_MODULATECOLOR_ADDALPHA
            return a1 * a2 + a1.a;
        case 20: // D3DTOP_MODULATEINVALPHA_ADDCOLOR
            return (1.0 - a1.a) * a2 + a1;
        case 21: // D3DTOP_MODULATEINVCOLOR_ADDALPHA
            return (1.0 - a1) * a2 + a1.a;
        case 24: // D3DTOP_DOTPRODUCT3
            return dot(a1.rgb - 0.5, a2.rgb - 0.5) * 4.0;
        case 25: // D3DTOP_MULTIPLYADD
            return a0 + a1 * a2;
        case 26: // D3DTOP_LERP
            return lerp(a2, a1, a0);
        default:
            return r.current;
    }
}

// reads a texture and leaves out the pixels which have its color key, only DirectDraw has one
float4 sampletexture(uint index, float3 uvw) {
    float4 texel = gettexel(index, uvw);
    uint key = pixelstate.textures[index].key;
    clip((key == KEY_ALONE ? texel.a < 0.5 : key == KEY_WITH_ALPHA && !any(texel)) ? -1.0 : 1.0);

    // a smooth edge has the color of the other pixels
    if(key == KEY_ALONE)
        texel.rgb /= texel.a;

    return texel;
}

float4 fixedpixel(Interpolants v) : SV_Target {
    pixelposition = getposition(v);
    Registers r;
    r.diffuse = getcolor(v, 0);
    r.specular = getcolor(v, 1);
    r.current = r.diffuse;
    r.temporary = 0.0;

    // a bump map moves the coordinates of the next stage and can darken it
    float2 offset = 0.0;
    float brightness = 1.0;
    for(uint i = 0; i < 8 && i < pixelstate.stageCount; i++) {
        StageState stage = pixelstate.stages[i];
        float4 uvw = project(getcoordinates(v, i), i);
        uvw.xy += offset;
        r.texel = pixelstate.textures[i].type ? sampletexture(i, uvw.xyz) : float4(0.0, 0.0, 0.0, 1.0);
        r.texel.rgb *= brightness;
        r.constant = pixelvalues.stages[i].constantColor;

        offset = 0.0;
        brightness = 1.0;

        // D3DTOP_BUMPENVMAP and D3DTOP_BUMPENVMAPLUMINANCE
        if(stage.colorOperation == 22 || stage.colorOperation == 23) {
            offset = bump(i, r.texel.xy);
            if(stage.colorOperation == 23)
                brightness = luminance(i, r.texel.z);
        } else {
            float4 color = operation(stage.colorOperation, argument(stage.colorArgument0, r), argument(stage.colorArgument1, r), argument(stage.colorArgument2, r), r);
            float4 alpha = operation(stage.alphaOperation, argument(stage.alphaArgument0, r), argument(stage.alphaArgument1, r), argument(stage.alphaArgument2, r), r);

            // the dot product also replaces the alpha
            float4 result = saturate(float4(color.rgb, stage.colorOperation == 24 ? color.a : alpha.a));
            if(stage.resultArgument == 5) // D3DTA_TEMP
                r.temporary = result;
            else
                r.current = result;
        }
    }

    if(pixelstate.specularEnabled)
        r.current.rgb = saturate(r.current.rgb + r.specular.rgb);

    return finishpixel(v, r.current);
}
