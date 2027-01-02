// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// Copyright (C) 2026 by DooM Legacy Team.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief OpenGL: lava and acid that move.
///
/// Everything is worked out from the place in the level, so the surface goes on from one sector to the next
/// and does not repeat every 64 units.

#include <cmath>

#include "safe/gl.h"
#include <GL/glew.h>

#include "console.h"
#include "hardware/hw_cast.h"
#include "hardware/hw_liquid.h"
#include "hardware/hw_water.h"
#include "hardware/oglshaders.h"

static const char vert_src[] =
    "#version 330 compatibility\n"
    "out vec3 v_eye;\n"
    "out vec3 v_world;\n"
    "out vec4 v_color;\n"
    "out vec2 v_picture;\n"
    "void main() {\n"
    "    v_eye = (gl_ModelViewMatrix * gl_Vertex).xyz;\n"
    "    v_world = gl_Vertex.xyz;\n"
    "    v_color = gl_Color;\n"
    "    v_picture = gl_MultiTexCoord0.xy;\n"
    "    gl_Position = ftransform();\n"
    "}\n";

static const char head_src[] =
    "#version 330 compatibility\n"
    "layout(location=0) out vec4 fragColor;\n"
    "layout(location=1) out vec4 gNormal;\n"
    "layout(location=2) out vec4 gAlbedo;\n"
    "uniform sampler2D uDepth;\n"
    "uniform sampler2D uScene;\n"
    "uniform sampler2D uFlow;   // where it goes, its foam, how far it is to the bank\n"
    "uniform sampler2D uRipples; // as for other water\n"
    "uniform vec4 uRings[12];\n"
    "uniform int uMany;\n"
    "const vec2 uWind = vec2(0.8, 0.6);\n"
    "uniform sampler2D uNoise;  // random numbers: one, and those to the right, above, and both\n"
    "uniform vec4 uGrid;        // from the world to uFlow\n"
    "uniform float uFog;\n"
    "uniform float uTime;\n"
    "uniform int uLiquid;       // liquid_t\n"
    "uniform int uPlace;        // 0 pond, 1 lake, 2 river\n"
    "uniform vec2 uWay;         // along a river\n"
    "in vec3 v_eye;\n"
    "in vec3 v_world;\n"
    "in vec4 v_color;\n"
    "in vec2 v_picture;\n"
    "uniform sampler2D uPicture; // of the game\n"
    "uniform sampler2D uSteps;   // through algae: how far outside of the gap, how fresh it is\n"
    "uniform vec4 uTrail;        // from the world to uSteps\n"
    "uniform vec4 uFall;         // a wall: its foot, its top, how wide the picture is, foam where it lands. Width 0: a floor\n";

static const char tools_src[] =
    "vec4 Dice(ivec2 i) { return texelFetch(uNoise, i & 255, 0); }\n"
    "vec2 Two(ivec2 i) { return vec2(Dice(i).r, Dice(i + ivec2(101, 57)).r); }\n"
    "// smooth noise and its slope\n"
    "vec3 Noise(vec2 p) {\n"
    "    vec2 i = floor(p), f = p - i, u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);\n"
    "    vec2 d = 30.0 * f * f * (f * (f - 2.0) + 1.0);\n"
    "    vec4 n = Dice(ivec2(i));\n"
    "    float k = n.r - n.g - n.b + n.a;\n"
    "    return vec3(n.r + (n.g - n.r) * u.x + (n.b - n.r) * u.y + k * u.x * u.y,\n"
    "                d * (n.gb - n.r + k * u.yx));\n"
    "}\n"
    "const mat2 TURN = mat2(1.6, 1.2, -1.2, 1.6);\n"
    "// several sizes of it.  What is smaller than a pixel would only flicker.\n"
    "float Clouds(vec2 p, int sizes) {\n"
    "    float sum = 0.0, part = 0.5, pixel = max(length(dFdx(p)), length(dFdy(p)));\n"
    "    for (int i = 0; i < sizes; i++) {\n"
    "        float seen = clamp(1.6 - 2.0 * pixel, 0.0, 1.0);\n"
    "        sum += part * (seen > 0.0 ? mix(0.5, Noise(p).x, seen) : 0.5);\n"
    "        p = TURN * p + 7.3;\n"
    "        part *= 0.5;\n"
    "        pixel *= 2.0;\n"
    "    }\n"
    "    return sum + part;\n"
    "}\n"
    "vec2 Slopes(vec2 p) {\n"
    "    vec2 sum = vec2(0.0);\n"
    "    float part = 0.5, pixel = max(length(dFdx(p)), length(dFdy(p)));\n"
    "    mat2 turned = mat2(1.0);\n"
    "    for (int i = 0; i < 4; i++) {\n"
    "        sum += part * clamp(1.6 - 2.0 * pixel, 0.0, 1.0) * (Noise(p).yz * turned);\n"
    "        p = TURN * p + 3.1;\n"
    "        turned = TURN * turned;\n"
    "        part *= 0.42;\n"
    "        pixel *= 2.0;\n"
    "    }\n"
    "    return sum;\n"
    "}\n"
    "// plates that drift against each other: how far the edge is, and the number of the plate\n"
    "vec2 Plates(vec2 p, float t) {\n"
    "    vec2 i = floor(p), f = p - i, mine = vec2(0.0), middle = vec2(0.0);\n"
    "    float best = 9.0, edge = 9.0;\n"
    "    for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {\n"
    "        vec2 g = vec2(x, y), r = g + 0.5 + 0.38 * sin(t + 6.28 * Two(ivec2(i + g))) - f;\n"
    "        float d = dot(r, r);\n"
    "        if (d < best) { best = d; middle = r; mine = g; }\n"
    "    }\n"
    "    for (int y = -2; y <= 2; y++) for (int x = -2; x <= 2; x++) {\n"
    "        vec2 g = mine + vec2(x, y), r = g + 0.5 + 0.38 * sin(t + 6.28 * Two(ivec2(i + g))) - f, to = r - middle;\n"
    "        if (dot(to, to) > 1e-5) edge = min(edge, dot(0.5 * (middle + r), normalize(to)));\n"
    "    }\n"
    "    return vec2(edge, Dice(ivec2(i + mine)).r);\n"
    "}\n"
    "// bubbles swell, burst and leave a ring: its slope, and the height of the bubble\n"
    "vec3 Bubbles(vec2 p, float t, float rare) {\n"
    "    vec2 i = floor(p), f = p - i;\n"
    "    vec3 sum = vec3(0.0);\n"
    "    for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {\n"
    "        vec2 g = vec2(x, y);\n"
    "        ivec2 c = ivec2(i + g);\n"
    "        float k = Dice(c + 29).r, turn = t / (3.0 + 5.0 * k) + k * 9.0, age = fract(turn);\n"
    "        vec2 at = Two(c + int(turn) * 7);\n"
    "        if (at.x < rare) continue;\n"
    "        vec2 r = g + 0.2 + 0.6 * at - f;\n"
    "        float d = length(r), size = 0.05 + 0.13 * k;\n"
    "        if (age < 0.45) {\n"
    "            size *= smoothstep(0.0, 0.45, age);\n"
    "            if (d < size) {\n"
    "                float high = sqrt(1.0 - d * d / (size * size));\n"
    "                sum += vec3(-r / size * (1.0 - high * 0.3), high);\n"
    "            }\n"
    "        } else {\n"
    "            float gone = (age - 0.45) / 0.55, off = (d - size - gone * 0.45) * 22.0;\n"
    "            sum.xy -= r / max(d, 0.001) * exp(-off * off) * (1.0 - gone) * 0.5;\n"
    "        }\n"
    "    }\n"
    "    return sum;\n"
    "}\n";

static const char lava_src[] =
    "// the color of something as hot as this\n"
    "vec3 Hot(float t) {\n"
    "    t = clamp(t, 0.0, 1.0);\n"
    "    return vec3(smoothstep(0.02, 0.5, t) * 1.25, pow(smoothstep(0.22, 0.98, t), 1.7) * 0.92,\n"
    "                pow(smoothstep(0.7, 1.15, t), 2.0) * 0.7);\n"
    "}\n"
    "// a dark crust over what glows, in plates that creep\n"
    "vec3 Lava(vec2 w, float shore, float light) {\n"
    "    float t = uTime;\n"
    "    vec2 q = (w - uWay * t * (uPlace == 0 ? 0.0 : 3.5)) / (uPlace == 0 ? 150.0 : 105.0);\n"
    "    vec2 warp = vec2(Clouds(q + vec2(0.0, t * 0.035), 4), Clouds(q + vec2(5.2, -t * 0.03), 4)) - 0.5;\n"
    "    vec2 plate = Plates(q * 1.25 + warp * 1.25, t * 0.05);\n"
    "    float rough = Clouds(q * 3.4 + warp * 2.6 + t * 0.03, 5), fine = Clouds(q * 9.0, 4);\n"
    "    float crack = 1.0 - pow(smoothstep(0.0, 0.16 + 0.34 * rough, plate.x + 0.05 * (fine - 0.5)), 0.55);\n"
    "    float heat = crack * 0.86 + 0.30 * (rough - 0.34) + 0.10 * sin(t * 0.6 + plate.y * 30.0);\n"
    "    heat += 0.34 * smoothstep(0.56, 0.80, Clouds(q * 0.8 + warp - t * 0.02, 3));\n"
    "    heat -= 0.25 * smoothstep(26.0, 0.0, shore) * (0.5 + rough);\n"
    "    vec3 bubble = Bubbles(w / 85.0, t, uPlace == 0 ? 0.45 : 0.78);\n"
    "    heat += bubble.z * 0.45 + length(bubble.xy) * (1.0 - bubble.z) * 0.35;\n"
    "    float lump = Clouds(q * 7.0 + warp * 3.0, 4);\n"
    "    vec3 crust = vec3(0.115, 0.070, 0.058) * (0.25 + 1.1 * lump + 0.5 * fine) * (0.75 + 0.7 * light);\n"
    "    crust += vec3(0.16, 0.025, 0.0) * pow(max(0.0, 1.0 - plate.x * 1.6), 3.0);\n"
    "    crust *= 1.0 + 1.1 * dot(Slopes(q * 6.0), vec2(0.5, 0.6));\n"
    "    return Hot(heat) * 1.06 + max(crust, 0.0) * (1.0 - smoothstep(0.1, 0.45, heat));\n"
    "}\n";

static const char acid_src[] =
    "// thick, with a glow of its own; it mirrors only a little, and that in green\n"
    "vec3 Acid(vec2 w, float shore, float light, vec3 view, mat3 to_eye) {\n"
    "    float t = uTime;\n"
    "    vec2 drift = uPlace == 2 ? uWay : vec2(0.0), q = w / 95.0 - drift * t * 0.10;\n"
    "    vec2 warp = vec2(Clouds(q + t * 0.05, 4), Clouds(q + 3.7 - t * 0.045, 4)) - 0.5;\n"
    "    float v = Clouds(q * 2.3 + warp * 2.9, 5), vein = pow(1.0 - abs(2.0 * v - 1.0), 9.0) * 0.7;\n"
    "    vec3 bubble = Bubbles(w / 46.0, t, 0.42);\n"
    "    vec2 slope = Slopes(w / 70.0 - drift * t * 0.25) * 0.05 + bubble.xy * 0.20;\n"
    "    vec3 c = mix(vec3(0.018, 0.125, 0.016), vec3(0.085, 0.36, 0.04), smoothstep(0.22, 0.72, v));\n"
    "    c += vein * vec3(0.20, 0.66, 0.07) * (0.75 + 0.25 * sin(t * 0.8 + v * 9.0));\n"
    "    c += bubble.z * vec3(0.16, 0.42, 0.06) + pow(bubble.z, 6.0) * vec3(0.17, 0.25, 0.12);\n"
    "    vec3 n = normalize(to_eye * vec3(-slope, 1.0)), up = to_eye[2];\n"
    "    vec3 ray = reflect(-view, n);\n"
    "    ray = normalize(ray + up * max(0.0, 0.02 - dot(ray, up)));\n"
    "    vec4 seen = Mirror(v_eye, ray);\n"
    "    float shine = (0.03 + 0.45 * pow(1.0 - max(dot(view, up), 0.0), 4.0)) * seen.a;\n"
    "    c = mix(c, dot(seen.rgb, vec3(0.34, 0.5, 0.16)) * vec3(0.62, 1.0, 0.5), shine);\n"
    "    float scum = smoothstep(14.0, 0.0, shore - 6.0 * Noise(w / 9.0).x);\n"
    "    return mix(c, vec3(0.30, 0.55, 0.14) * (0.35 + 0.6 * light), scum * 0.5);\n"
    "}\n";

static const char web_src[] =
    "// light that waves gather into lines\n"
    "float Web(vec2 p, float t) {\n"
    "    float a = Noise(p + t * 0.35).x - Noise(p * 1.1 - t * 0.3 + 9.0).x;\n"
    "    float b = Noise(p * 1.9 - t * 0.4 + 4.0).x - Noise(p * 1.7 + t * 0.45 + 2.0).x;\n"
    "    return pow(1.0 - min(1.0, abs(a) * 3.2), 5.0) + 0.7 * pow(1.0 - min(1.0, abs(b) * 3.2), 5.0);\n"
    "}\n";

static const char water_src[] =
    "// drops fall into a pond now and then, each into a square of its own\n"
    "vec2 Drops(vec2 w) {\n"
    "    vec2 p = w / 340.0, i = floor(p), sum = vec2(0.0);\n"
    "    for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {\n"
    "        ivec2 c = ivec2(i) + ivec2(x, y);\n"
    "        float turn = uTime / 7.0 + Dice(c + 63).r * 9.0, age = fract(turn);\n"
    "        vec2 out_ = w - (vec2(c) + Two(c + int(turn) * 11)) * 340.0;\n"
    "        float r = length(out_), off = r - age * 300.0;\n"
    "        sum += out_ / max(r, 1.0) * cos(off * 0.22) * exp(-off * off / 500.0) * (1.0 - age) * (1.0 - age);\n"
    "    }\n"
    "    return sum * 0.11;\n"
    "}\n"
    "// What a level surface with these waves mirrors.  w: how much of it.\n"
    "vec4 Shine(vec2 slope, vec3 view, mat3 to_eye, float low, float high, float power) {\n"
    "    vec3 up = to_eye[2], n = normalize(to_eye * vec3(-slope, 1.0)), ray = reflect(-view, n);\n"
    "    ray = normalize(ray + up * max(0.0, 0.02 - dot(ray, up)));\n"
    "    vec4 seen = Mirror(v_eye, ray);\n"
    "    return vec4(seen.rgb, clamp(low + high * pow(1.0 - max(dot(view, up), 0.0), power), 0.0, 0.94) * seen.a);\n"
    "}\n"
    "vec3 Water(vec2 w, vec4 flow, float light, vec3 view, mat3 to_eye, vec2 ahead, float far_off, float blue) {\n"
    "    float shore = flow.a, foam = 0.0;\n"
    "    vec2 slope;\n"
    "    if (uPlace == 1) slope = LakeWaves(w, shore, far_off) * 1.5;\n"
    "    else if (uPlace == 2) {\n"
    "        vec3 waves = RiverWaves(w, flow.xyz, far_off);\n"
    "        slope = waves.xy * 1.3;\n"
    "        foam = waves.z;\n"
    "    } else slope = PondWaves(w) * 2.5 + Drops(w);\n"
    "    vec3 rings = Rings(w);\n"
    "    slope += rings.xy;\n"
    "    vec4 seen = Shine(slope, view, to_eye, 0.03, uPlace == 2 ? 0.72 : 0.97, uPlace == 1 ? 4.2 : 3.6);\n"
    "    seen.rgb *= 1.0 - 0.34 * blue;\n"
    "    // deeper away from the bank, and there the bed is not seen\n"
    "    float deep = smoothstep(0.0, 130.0, shore);\n"
    "    vec3 body = mix(mix(vec3(0.07, 0.25, 0.28), vec3(0.010, 0.055, 0.115), deep),\n"
    "                    mix(vec3(0.022, 0.085, 0.205), vec3(0.004, 0.016, 0.070), smoothstep(0.0, 90.0, shore)), blue);\n"
    "    body *= (0.45 + 1.1 * light) * (1.0 + dot(slope, ahead) * 3.2);\n"
    "    float bed = Web((w + slope * 90.0) / 46.0, uTime * 0.8) * (uPlace == 0 ? 1.0 - deep * 0.75 : (1.0 - deep) * (1.0 - deep) * 0.6);\n"
    "    bed *= (1.0 - seen.a) * smoothstep(900.0, 200.0, far_off);\n"
    "    body += bed * mix(vec3(0.05, 0.17, 0.17), vec3(0.025, 0.085, 0.19), blue) * light;\n"
    "    vec3 c = mix(body, seen.rgb, seen.a);\n"
    "    c = c * (1.0 + min(0.0, rings.z) * 2.5) + light * max(0.0, rings.z) * vec3(0.5, 0.6, 0.7);\n"
    "    // it laps at the bank\n"
    "    float edge = smoothstep(7.0 + 5.0 * sin(uTime * 0.9 + dot(w, vec2(0.03, 0.021))) + 4.0 * Noise(w / 13.0).x, 0.0, shore);\n"
    "    edge *= (uPlace == 0 ? 0.35 : 0.8) * smoothstep(0.25, 0.6, Noise(w / 5.0 + uTime * 0.3).x + 0.25);\n"
    "    return mix(c, vec3(0.78, 0.88, 0.93) * (0.15 + 0.85 * light), clamp(max(foam, edge), 0.0, 1.0) * 0.8);\n"
    "}\n"
    "// slow and dark, with a shine on it\n"
    "vec3 Blood(vec2 w, float shore, float light, vec3 view, mat3 to_eye, vec2 ahead) {\n"
    "    vec2 slope = vec2(0.0);\n"
    "    for (int i = 0; i < 3; i++) {\n"
    "        float n = float(i);\n"
    "        vec2 d = vec2(cos(n * 2.1 + 0.4), sin(n * 2.1 + 0.4));\n"
    "        slope -= d * cos(dot(w, d) * 0.011 * pow(1.7, n) - uTime * (0.35 + 0.18 * n) + n) * 0.035;\n"
    "    }\n"
    "    slope -= Slopes(w / 110.0 + uTime * 0.03) * 0.05;\n"
    "    vec3 rings = Rings(w);\n"
    "    slope += rings.xy * 0.7;\n"
    "    float cloud = Clouds(w / 150.0 + Slopes(w / 210.0) * 0.3 + uTime * 0.012, 5);\n"
    "    vec4 seen = Shine(slope, view, to_eye, 0.05, 0.80, 4.4);\n"
    "    vec3 c = mix(vec3(0.085, 0.0, 0.004), vec3(0.30, 0.008, 0.010), smoothstep(0.3, 0.68, cloud)) * (0.45 + 0.9 * light);\n"
    "    c *= 1.0 + dot(slope, ahead) * 3.0;\n"
    "    c = mix(c, seen.rgb * vec3(0.95, 0.34, 0.32) + dot(seen.rgb, vec3(0.3, 0.55, 0.15)) * 0.25, seen.a);\n"
    "    c += pow(max(0.0, 1.0 - length(slope * 9.0 + vec2(0.35, 0.5))), 8.0) * vec3(0.175, 0.063, 0.056) * light;\n"
    "    return c * mix(1.0, 0.55, smoothstep(16.0, 0.0, shore)) * (1.0 + clamp(rings.z, -0.3, 0.3) * 2.0);\n"
    "}\n"
    "// brown water with silt that drifts in it\n"
    "vec3 Silt(vec2 w, float shore, float light, vec3 view, mat3 to_eye, vec2 ahead, float far_off) {\n"
    "    float t = uTime;\n"
    "    vec2 slope = (Slopes(w / 80.0 - t * 0.05 + 4.0) - Slopes(w / 95.0 + t * 0.06)) * 0.07;\n"
    "    slope += (Slopes(w / 24.0 - t * 0.14 + 7.0) - Slopes(w / 30.0 + t * 0.16)) * 0.026 * smoothstep(700.0, 120.0, far_off);\n"
    "    vec3 rings = Rings(w);\n"
    "    slope += rings.xy;\n"
    "    vec4 seen = Shine(slope, view, to_eye, 0.11, 0.85, 2.5);\n"
    "    float silt = 0.8 * Clouds(w / 85.0 + Slopes(w / 150.0 + t * 0.015) * 0.4 - t * 0.01, 5) +\n"
    "                 0.2 * Clouds(w / 14.0 + Slopes(w / 50.0 + t * 0.02) * 0.5, 4);\n"
    "    vec3 c = mix(vec3(0.060, 0.040, 0.016), vec3(0.215, 0.145, 0.060), smoothstep(0.28, 0.72, silt));\n"
    "    c = mix(vec3(0.26, 0.19, 0.09), c, smoothstep(0.0, 46.0, shore)) * (0.5 + 1.15 * light);\n"
    "    c *= 1.0 + dot(slope, ahead) * 6.5;\n"
    "    c = mix(c, seen.rgb * 1.15, seen.a);\n"
    "    vec2 side = vec2(ahead.y, -ahead.x);\n"
    "    c += (seen.rgb * 1.5 + vec3(0.05, 0.045, 0.035) * (0.3 + light)) *\n"
    "         smoothstep(0.045, 0.13, -dot(slope, normalize(ahead + side * 0.4))) * 0.55;\n"
    "    c *= 1.0 + clamp(rings.z, -0.3, 0.3) * 1.5;\n"
    "    float flakes = smoothstep(0.63, 0.70, Clouds(w / 22.0 - t * 0.01, 4)) * smoothstep(0.5, 0.6, Clouds(w / 120.0 + 3.0, 4));\n"
    "    return mix(c, vec3(0.17, 0.14, 0.08) * (0.5 + light), flakes * 0.7);\n"
    "}\n";

static const char swamp_src[] =
    "// small leaves side by side: how far its middle is, and the number of the leaf\n"
    "vec2 Leaf(vec2 p) {\n"
    "    vec2 i = floor(p), f = p - i, best = vec2(9.0, 0.0);\n"
    "    for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {\n"
    "        vec2 g = vec2(x, y);\n"
    "        float d = length(g + 0.5 + 0.38 * sin(6.28 * Two(ivec2(i + g))) - f);\n"
    "        if (d < best.x) best = vec2(d, Dice(ivec2(i + g)).r);\n"
    "    }\n"
    "    return best;\n"
    "}\n"
    "// dead black water under a skin of duckweed.  Whoever wades in parts it.\n"
    "vec3 Swamp(vec2 w, float shore, float light, vec3 view, mat3 to_eye, vec2 ahead, float far_off) {\n"
    "    float t = uTime;\n"
    "    vec3 rings = Rings(w);\n"
    "    vec2 at = (w - uTrail.xy) * uTrail.z, trail = vec2(20.0, 0.0);\n"
    "    if (uTrail.z > 0.0 && all(greaterThan(at, vec2(0.0))) && all(lessThan(at, vec2(1.0)))) trail = texture(uSteps, at).rg;\n"
    "    float edge = trail.r + (Clouds(w / 17.0, 4) - 0.5) * 15.0;\n"
    "    float open = smoothstep(3.5, -3.5, edge), rim = exp(-pow((edge - 6.0) / 6.0, 2.0)) * trail.g;\n"
    "    vec2 a = w + rings.xy * 25.0;\n"
    "    float mat = Clouds(a / 88.0 + vec2(3.1, 1.7), 5) + 0.34 * (Clouds(a / 15.0, 4) - 0.5);\n"
    "    float cover = smoothstep(0.27, 0.35, mat) * (1.0 - open), loose = smoothstep(0.15, 0.3, mat) * (1.0 - open * 0.82);\n"
    "    vec2 small = Leaf(a / 1.9), big = Leaf(a / 4.1 + 31.0);\n"
    "    float near = smoothstep(230.0, 70.0, far_off), leaf = smoothstep(0.46, 0.30, small.x);\n"
    "    float leaf2 = smoothstep(0.40, 0.26, big.x) * step(0.55, big.y);\n"
    "    vec4 seen = Shine(Slopes(w / 90.0 + t * 0.02) * 0.006 + rings.xy, view, to_eye, 0.06, 0.84, 3.4);\n"
    "    vec3 water = mix(vec3(0.010, 0.014, 0.007) * (0.6 + light), seen.rgb * vec3(0.62, 0.72, 0.55), seen.a * 0.8);\n"
    "    vec3 green = mix(vec3(0.070, 0.125, 0.022), vec3(0.20, 0.285, 0.060), small.y) * (0.75 + 0.5 * Clouds(a / 40.0, 4));\n"
    "    vec3 thick = mix(vec3(0.075, 0.118, 0.026), vec3(0.175, 0.245, 0.055), Clouds(a / 9.0, 4));\n"
    "    vec3 skin = mix(thick, mix(thick * 0.55, green, leaf), near);\n"
    "    skin = mix(skin, vec3(0.27, 0.34, 0.09), leaf2 * 0.45 * near);\n"
    "    skin *= 1.0 - 0.28 * smoothstep(0.52, 0.70, Clouds(a / 60.0 + 20.0, 4));\n"
    "    skin = mix(skin, vec3(0.25, 0.19, 0.07), 0.55 * smoothstep(0.56, 0.68, Clouds(a / 34.0 + 50.0, 4)));\n"
    "    float lit = 0.34 + 0.95 * light;\n"
    "    skin *= lit * (1.0 + dot(rings.xy, ahead) * 5.0);\n"
    "    float single = leaf * step(0.80, small.y + 0.25 * loose - 0.1) * near * (1.0 - cover) * (1.0 - 0.5 * open);\n"
    "    vec3 c = mix(mix(water, skin, cover), green * lit, single * 0.9);\n"
    "    c = mix(c, skin * 1.35, rim * (1.0 - open) * 0.4);\n"
    "    c *= 1.0 - 0.25 * smoothstep(0.25, 0.0, abs(cover - 0.45)) * (1.0 - open);\n"
    "    c += length(Bubbles(w / 90.0, t * 0.5, 0.86).xy) * vec3(0.03, 0.04, 0.015) * (1.0 - cover);\n"
    "    return c * mix(1.0, 0.55, smoothstep(12.0, 0.0, shore));\n"
    "}\n";

static const char fall_src[] =
    "// noise that fades where it is finer than a pixel\n"
    "float Fine(vec2 p) {\n"
    "    float pixel = max(length(dFdx(p)), length(dFdy(p)));\n"
    "    return mix(0.5, Noise(p).x, clamp(1.6 - 2.0 * pixel, 0.0, 1.0));\n"
    "}\n"
    "// Falling water speeds up.  Its pattern is laid out in the time since the lip, so it stretches by itself.\n"
    "vec3 WaterFall(float u, float drop, float foot, float tall, float light, float dark) {\n"
    "    float t = uTime, big = clamp(tall / 300.0, 0.35, 1.0), k = drop / tall, since = sqrt(2.0 * (drop + 34.0) / 620.0);\n"
    "    vec2 w = vec2(u + 7.0 * (Noise(vec2(u / 60.0, since * 2.0 - t * 2.0)).x - 0.5) * (1.0 + 2.0 * k), since - t);\n"
    "    float sway = 3.0 * Noise(vec2(w.x / 30.0, 0.0)).x;\n"
    "    float sheet = Fine(vec2(w.x / 46.0, w.y * 2.3)) * 0.6 + Fine(vec2(w.x / 19.0 + 9.0, w.y * 4.1)) * 0.4;\n"
    "    float rope = Fine(vec2(w.x / 8.5, w.y * 5.6 + sway)), thread = Fine(vec2(w.x / 3.1, w.y * 9.0));\n"
    "    float hair = Fine(vec2(w.x / 1.3, w.y * 15.0)), clump = Clouds(vec2(w.x / 13.0, w.y * 11.0), 5);\n"
    "    float body = sheet * 0.42 + rope * 0.26 + thread * 0.19 + hair * 0.13;\n"
    "    float white = smoothstep(mix(0.60, 0.40, k), mix(0.86, 0.74, k), body + 0.32 * (clump - 0.45) * (0.4 + k));\n"
    "    // the sheet tears open further down\n"
    "    float gap = smoothstep(0.36, 0.22, sheet + 0.25 * (rope - 0.5)) * smoothstep(0.04, 0.5, k);\n"
    "    float lean = (Fine(vec2((w.x + 1.2) / 8.5, w.y * 5.6 + sway)) - rope) * 2.0;\n"
    "    lean += (Fine(vec2((w.x + 1.0) / 46.0, w.y * 2.3)) - Fine(vec2(w.x / 46.0, w.y * 2.3))) * 3.0;\n"
    "    vec3 glass = mix(mix(vec3(0.030, 0.120, 0.185), vec3(0.10, 0.30, 0.37), sheet),\n"
    "                     mix(vec3(0.016, 0.060, 0.150), vec3(0.060, 0.19, 0.34), sheet), dark) * (0.45 + 0.95 * light);\n"
    "    glass = mix(glass * (1.0 - lean * 1.5), vec3(0.012, 0.035, 0.055) * (0.5 + light), gap * 0.8);\n"
    "    vec3 foam = mix(vec3(0.42, 0.56, 0.64), vec3(0.90, 0.95, 0.97), clamp(0.45 + 0.8 * (clump - 0.3) - lean * 0.9, 0.0, 1.0));\n"
    "    vec3 c = mix(glass, foam * (0.22 + 0.72 * light), white * 0.92 * (1.0 - 0.6 * gap));\n"
    "    c = mix(c, mix(vec3(0.10, 0.30, 0.36), vec3(0.035, 0.13, 0.27), dark) * (0.5 + light) + vec3(0.25) * smoothstep(0.55, 0.8, rope) * light, exp(-drop / 16.0) * 0.8);\n"
    "    // mist and boiling foam where it lands\n"
    "    float puff = Clouds(vec2(u / 52.0, foot / 40.0 - t * 0.55) + vec2(0.7 * Clouds(vec2(u / 30.0 + t * 0.2, foot / 30.0 - t * 0.7), 4), 0.0), 5);\n"
    "    float low = smoothstep(16.0, 160.0, uFall.y - uFall.x); // a step makes no mist\n"
    "    float mist = clamp(exp(-foot / (24.0 + 40.0 * big)) * 1.15 * (0.35 + 1.1 * puff), 0.0, 1.0) * uFall.w * low;\n"
    "    c = mix(c, vec3(0.74, 0.83, 0.88) * (0.2 + 0.66 * light), mist * 0.92);\n"
    "    float boil = smoothstep(0.45, 0.75, Clouds(vec2(u / 9.0, foot / 7.0 - t * 3.0), 4) + exp(-foot / 9.0) * 0.45) * exp(-foot / mix(5.0, 20.0, low));\n"
    "    return mix(c, vec3(0.93, 0.97, 1.0) * (0.2 + 0.76 * light), boil * 0.85 * uFall.w);\n"
    "}\n"
    "// thick runs of different weight\n"
    "float Runs(vec2 p) {\n"
    "    float high = 0.0, part = 1.0, wide = 46.0, far = 230.0, speed = 15.0;\n"
    "    for (int i = 0; i < 4; i++) {\n"
    "        float k = float(i), sway = (Noise(vec2(p.x / (wide * 3.5) + k * 5.0, (p.y + uTime * speed * 0.5) / (far * 0.7))).x - 0.5) * wide * 1.5;\n"
    "        vec2 e = vec2((p.x + sway) / wide + k * 17.0, (p.y + uTime * speed) / far);\n"
    "        high += smoothstep(0.22, 0.80, 0.72 * Fine(e) + 0.28 * Fine(vec2(e.x * 1.02 + 3.0, e.y * 3.1))) * part;\n"
    "        part *= 0.56;\n"
    "        wide /= 1.9;\n"
    "        far /= 1.45;\n"
    "        speed += 9.0;\n"
    "    }\n"
    "    return high + 0.10 * Clouds(vec2(p.x / 16.0, p.y / 60.0 + uTime * 0.2), 4);\n"
    "}\n"
    "// colors: in the depth, on top, two kinds of shine, at the foot\n"
    "vec3 ThickFall(float u, float z, float foot, float light, mat3 tint, vec3 shine, vec3 low) {\n"
    "    vec2 p = vec2(u, z);\n"
    "    float high = Runs(p);\n"
    "    vec3 n = normalize(vec3(-(Runs(p + vec2(0.9, 0.0)) - high) * 16.0, -(Runs(p + vec2(0.0, 2.5)) - high) * 16.0, 3.0));\n"
    "    vec3 c = mix(tint[0], tint[1], smoothstep(0.35, 1.7, high)) * (0.45 + 0.75 * light);\n"
    "    c *= 0.62 + 0.75 * max(0.0, dot(n, normalize(vec3(-0.5, 0.55, 0.7))));\n"
    "    c += tint[2] * pow(max(0.0, dot(n, normalize(vec3(-0.42, 0.38, 1.0)))), 46.0) * 0.42 * smoothstep(0.3, 0.9, high) * (0.4 + 0.7 * light);\n"
    "    c += shine * pow(max(0.0, dot(n, normalize(vec3(0.55, 0.05, 0.8)))), 22.0) * 0.30 * (0.3 + 0.7 * light);\n"
    "    c *= mix(1.0, mix(0.45, 1.0, smoothstep(0.0, 40.0, foot + 14.0 * Clouds(vec2(u / 18.0, uTime * 0.2), 4))), uFall.w);\n"
    "    return mix(c, low * (0.5 + 0.6 * light), exp(-foot / 10.0) * 0.7 * uFall.w);\n"
    "}\n"
    "// the picture of the game: its cracks glow from inside, its plates are wet\n"
    "vec3 Cracks(float u, float z) {\n"
    "    vec2 p = v_picture, e = 0.75 / vec2(textureSize(uPicture, 0));\n"
    "    vec3 rock = texture(uPicture, p).rgb;\n"
    "    float lean = texture(uPicture, p + vec2(e.x, 0.0)).r - texture(uPicture, p - vec2(e.x, 0.0)).r;\n"
    "    lean -= texture(uPicture, p + vec2(0.0, e.y)).r - texture(uPicture, p - vec2(0.0, e.y)).r;\n"
    "    float crack = smoothstep(0.22, 0.62, rock.g), halo = 0.0;\n"
    "    for (int i = 0; i < 12; i++) {\n"
    "        float a = float(i) * 2.4, r = 0.9 * float(i + 1);\n"
    "        halo += smoothstep(0.25, 0.6, texture(uPicture, p + vec2(cos(a), sin(a)) * r / vec2(uFall.z, 128.0)).g) / 12.0;\n"
    "    }\n"
    "    vec2 q = vec2(u, z);\n"
    "    float beat = 0.55 + 0.45 * sin(uTime * 0.9 + Clouds(q / 120.0, 4) * 9.0 - z * 0.012);\n"
    "    vec3 plate = rock * vec3(0.42, 0.30, 0.30) * (1.0 + lean * 1.2) + vec3(0.55, 0.20, 0.17) * pow(max(0.0, lean), 2.0) * 0.8;\n"
    "    vec3 c = mix(plate * v_color.rgb, Hot(0.45 + 0.45 * Clouds(vec2(u / 26.0, z / 40.0 + uTime * 0.25), 4) + 0.22 * beat), crack);\n"
    "    return c + vec3(0.55, 0.09, 0.01) * halo * (1.0 - crack) * (0.45 + 0.75 * beat);\n"
    "}\n"
    "// crust that breaks up in what runs down below it\n"
    "vec3 LavaFall(float u, float z, float foot, float light) {\n"
    "    float t = uTime;\n"
    "    vec2 p = vec2(u + 22.0 * (Noise(vec2(u / 90.0, z / 130.0 + t * 0.10)).x - 0.5), z + t * 16.0);\n"
    "    float runs = Clouds(vec2(p.x / 17.0, p.y / 150.0), 4), rough = Clouds(p / vec2(13.0, 34.0), 5);\n"
    "    vec2 plate = Plates(vec2(p.x / 34.0, p.y / 96.0) + 0.5 * (rough - 0.5), t * 0.05);\n"
    "    float crack = 1.0 - smoothstep(0.02, 0.24 + 0.22 * rough, plate.x);\n"
    "    float heat = crack * 0.60 + 0.55 * smoothstep(0.46, 0.80, runs) + 0.22 * (rough - 0.4) + 0.30 * exp(-foot / 14.0) * uFall.w;\n"
    "    vec3 crust = vec3(0.125, 0.066, 0.050) * (0.3 + 1.3 * rough) * (0.7 + 0.6 * light) + vec3(0.16, 0.022, 0.0) * (1.0 - plate.x);\n"
    "    return Hot(heat) + crust * (1.0 - smoothstep(0.1, 0.45, heat));\n"
    "}\n"
    "vec3 Fall(float light) {\n"
    "    float u = v_picture.x * uFall.z, z = v_world.z, foot = max(0.0, z - uFall.x);\n"
    "    float tall = max(uFall.y - uFall.x, 60.0), drop = max(0.0, uFall.y - z);\n"
    "    if (uLiquid == 1) return LavaFall(u, z, foot, light);\n"
    "    if (uLiquid == 2)\n"
    "        return ThickFall(u, z, foot, light, mat3(0.006, 0.045, 0.006, 0.055, 0.30, 0.03, 0.55, 0.95, 0.45),\n"
    "                         vec3(0.10, 0.35, 0.05), vec3(0.06, 0.22, 0.03));\n"
    "    if (uLiquid == 5)\n"
    "        return ThickFall(u, z, foot, light, mat3(0.040, 0.0, 0.002, 0.36, 0.010, 0.012, 0.95, 0.55, 0.50),\n"
    "                         vec3(0.50, 0.10, 0.03), vec3(0.30, 0.008, 0.010));\n"
    "    if (uLiquid == 8)\n"
    "        return ThickFall(u, z, foot, light, mat3(0.010, 0.020, 0.006, 0.090, 0.145, 0.038, 0.50, 0.64, 0.38),\n"
    "                         vec3(0.09, 0.14, 0.04), vec3(0.07, 0.11, 0.03));\n"
    "    if (uLiquid == 9) return Cracks(u, z);\n"
    "    return WaterFall(u, drop, foot, tall, light, uLiquid == 4 ? 1.0 : 0.0);\n"
    "}\n";

static const char main_src[] =
    "void main() {\n"
    "    float far_off = length(v_eye);\n"
    "    vec3 view = -v_eye / far_off;\n"
    "    mat3 to_eye = mat3(gl_ModelViewMatrix);\n"
    "    vec2 w = v_world.xy;\n"
    "    vec4 flow = texture(uFlow, w * uGrid.zw + uGrid.xy);\n"
    "    float shore = flow.a, fade = exp(-far_off / 5200.0), glow = 0.0;\n"
    "    float light = dot(v_color.rgb, vec3(0.3, 0.59, 0.11));\n"
    "    vec3 color, face = to_eye[2];\n"
    "    if (uFall.z > 0.0) {\n"
    "        color = Fall(light) * mix(0.55, 1.0, fade);\n"
    "        face = cross(dFdx(v_eye), dFdy(v_eye));\n"
    "        glow = uLiquid == 1 || uLiquid == 2 || uLiquid == 9 ? 1.0 : 0.0;\n"
    "    } else if (uLiquid == 1) {\n"
    "        color = Lava(w, shore, light) * mix(0.72, 1.0, fade);\n"
    "        glow = 1.0;\n"
    "    } else if (uLiquid == 2) {\n"
    "        color = Acid(w, shore, light, view, to_eye) * mix(0.65, 1.0, fade);\n"
    "        glow = 1.0;\n"
    "    } else {\n"
    "        light *= mix(0.5, 1.0, fade);\n"
    "        vec2 ahead = normalize((transpose(to_eye) * -view).xy + 0.0001);\n"
    "        if (uLiquid == 5) color = Blood(w, shore, light, view, to_eye, ahead);\n"
    "        else if (uLiquid == 8) color = Swamp(w, shore, light, view, to_eye, ahead, far_off);\n"
    "        else if (uLiquid == 6) color = Silt(w, shore, light, view, to_eye, ahead, far_off);\n"
    "        else color = Water(w, flow, light, view, to_eye, ahead, far_off, uLiquid == 4 ? 1.0 : 0.0);\n"
    "    }\n"
    "    float clear = mix(1.0, clamp(exp(-gl_Fog.density * far_off), 0.0, 1.0), uFog);\n"
    "    fragColor = vec4(mix(gl_Fog.color.rgb, color, clear), 1.0);\n"
    "    gNormal = vec4(normalize(face) * 0.5 + 0.5, 1.0);\n"
    "    gAlbedo = vec4(color * mix(1.0, 0.3, glow), 1.0); // what shines by itself takes less light\n"
    "}\n";

static const char glow_vert_src[] =
    "#version 330 compatibility\n"
    "void main() { gl_Position = vec4(gl_Vertex.xy, 0.0, 1.0); }\n";

static const char glow_src[] =
    "#version 330 compatibility\n"
    "layout(location=0) out vec4 fragColor;\n"
    "uniform sampler2D uDepth;\n"
    "uniform sampler2D uScene;\n"
    "uniform sampler2D uLight;  // how far it is to a pool, its height, liquid and place\n"
    "uniform sampler2D uNoise;\n"
    "uniform vec4 uGrid;\n"
    "uniform vec4 uPort;\n"
    "uniform float uFog;\n"
    "uniform float uTime;\n";

static const char glow_main_src[] =
    "void main() {\n"
    "    vec2 uv = (gl_FragCoord.xy - uPort.xy) / uPort.zw;\n"
    "    float d = texture(uDepth, uv).r;\n"
    "    vec4 eye = gl_ProjectionMatrixInverse * vec4(vec3(uv, d) * 2.0 - 1.0, 1.0);\n"
    "    eye /= eye.w;\n"
    "    vec3 p = (gl_ModelViewMatrixInverse * vec4(eye.xyz, 1.0)).xyz, face = cross(dFdx(p), dFdy(p));\n"
    "    if (d >= 1.0) discard;\n"
    "    face = normalize(face + vec3(0.0, 0.0, 1e-6));\n"
    "    // beside the wall, not in it.  Spots behind it know of no light and do not count.\n"
    "    vec2 g = ((p.xy + face.xy * 12.0) * uGrid.zw + uGrid.xy) * vec2(textureSize(uLight, 0)) - 0.5, f = fract(g);\n"
    "    float sum = 0.0, part = 0.0;\n"
    "    vec4 pool = vec4(1e5);\n"
    "    for (int i = 0; i < 4; i++) {\n"
    "        ivec2 k = ivec2(i & 1, i >> 1), at = ivec2(floor(g)) + k;\n"
    "        if (any(lessThan(at, ivec2(0))) || any(greaterThanEqual(at, textureSize(uLight, 0)))) continue;\n"
    "        vec4 l = texelFetch(uLight, at, 0);\n"
    "        if (l.r > 9000.0) continue;\n"
    "        float w = (k.x == 1 ? f.x : 1.0 - f.x) * (k.y == 1 ? f.y : 1.0 - f.y);\n"
    "        sum += l.r * w;\n"
    "        part += w;\n"
    "        if (l.r < pool.r) pool = l;\n"
    "    }\n"
    "    if (part < 0.3 || p.z < pool.g - 24.0) discard;\n"
    "    float near = length(vec2(sum / part, p.z - pool.g));\n"
    "    vec2 q = abs(face.z) > 0.5 ? p.xy : vec2(dot(p.xy, vec2(-face.y, face.x)), p.z);\n"
    "    vec3 c = texture(uScene, uv).rgb, more;\n"
    "    if (pool.b < 1.5) { // lava\n"
    "        float g = pow(max(0.0, 1.0 - near / 420.0), 2.2);\n"
    "        if (g <= 0.0) discard;\n"
    "        g *= 0.8 + 0.2 * Noise(vec2(uTime * 1.7, dot(p.xy, vec2(0.004)))).x + 0.12 * Clouds(q / 90.0 + vec2(0.0, -uTime * 0.5), 3);\n"
    "        more = c * vec3(1.35, 0.42, 0.03) * g + vec3(0.16, 0.035, 0.003) * g * g;\n"
    "    } else if (pool.b < 2.5) { // acid\n"
    "        float g = pow(max(0.0, 1.0 - near / 230.0), 2.0);\n"
    "        if (g <= 0.0) discard;\n"
    "        g *= 0.82 + 0.3 * Web(q / 70.0, uTime * 0.5);\n"
    "        more = c * vec3(-0.12, 0.62, -0.02) * g + vec3(0.004, 0.05, 0.004) * g * g;\n"
    "    } else { // water throws the light about that falls on it\n"
    "        bool pond = pool.a < 0.5;\n"
    "        float g = pond ? pow(max(0.0, 1.0 - near / 480.0), 0.9) : pow(max(0.0, 1.0 - near / 190.0), 1.5);\n"
    "        if (g <= 0.0) discard;\n"
    "        float web = Web((q + Slopes(q / 90.0 + uTime * 0.1) * 14.0) / mix(44.0, 70.0, min(1.0, near / 400.0)), uTime * 0.8);\n"
    "        float light = min(1.0, 0.3 + dot(c, vec3(1.2)));\n"
    "        more = c * g * (pond ? 1.3 : 0.9) * web * vec3(0.75, 1.0, 1.15) + (pond ? 0.13 : 0.02) * g * web * vec3(0.35, 0.7, 1.0) * light;\n"
    "    }\n"
    "    float clear = mix(1.0, clamp(exp(-gl_Fog.density * length(eye.xyz)), 0.0, 1.0), uFog);\n"
    "    fragColor = vec4(c + more * clear, 1.0);\n"
    "}\n";

/// One of the two parts of a program.
static GLuint Part(GLenum type, const std::string &source)
{
    const GLuint part = safe::CreateShader(type);
    safe::ShaderText(part, source.c_str());
    safe::CompileShader(part);
    return part;
}

/// A program, or 0 if the chip does not take it.
static GLuint Program(const std::string &vert_text, const std::string &frag_text)
{
    const GLuint vert = Part(GL_VERTEX_SHADER, vert_text);
    const GLuint frag = Part(GL_FRAGMENT_SHADER, frag_text);
    const GLuint made = safe::CreateProgram();
    safe::AttachShader(made, vert);
    safe::AttachShader(made, frag);
    safe::LinkProgram(made);
    safe::DeleteShader(vert);
    safe::DeleteShader(frag);
    GLint good[1] = {GL_FALSE};
    safe::GetProgramiv(made, GL_LINK_STATUS, good);
    for (const GLint yes : good)
        if (yes)
            return made;
    CONS_Printf("OpenGL: no shader for liquids, they are drawn as plain pictures.\n");
    safe::DeleteProgram(made);
    return 0;
}

static GLuint NewTexture()
{
    GLuint made[1] = {0};
    safe::GenTextures(1, made);
    for (const GLuint name : made)
        return name;
    return 0;
}

static void Forget(unsigned &tex)
{
    const unsigned old[1] = {tex};
    if (tex)
        safe::DeleteTextures(1, old);
    tex = 0;
}

static void Smooth()
{
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

/// 256 by 256 random numbers.  Each texel also has its neighbors', so that one look is enough.
static std::vector<float> Dice()
{
    const size_t n = 256;
    std::vector<float> roll;
    unsigned seed = 1993;
    for (size_t i = 0; i < n * n; i++)
    {
        seed = seed * 1664525u + 1013904223u;
        roll.push_back((seed >> 12) / 1048576.0f);
    }
    std::vector<float> px;
    for (size_t i = 0; i < n * n; i++)
    {
        const size_t x = i % n, y = i / n, right = (x + 1) % n, up = (y + 1) % n;
        px.push_back(roll.at(y * n + x));
        px.push_back(roll.at(y * n + right));
        px.push_back(roll.at(up * n + x));
        px.push_back(roll.at(up * n + right));
    }
    return px;
}

void LiquidSurfaces::Learn(int picture, int liquid)
{
    if (picture < 0)
        return;
    if (size_t(picture) >= pictures.size())
        pictures.resize(picture + 1, -1);
    pictures.at(picture) = liquid;
}

void LiquidSurfaces::NewLevel()
{
    new_shore = new_light = true;
    pictures.clear();
}

void LiquidSurfaces::ForgetGL()
{
    if (prog)
        safe::DeleteProgram(prog);
    if (glow_prog)
        safe::DeleteProgram(glow_prog);
    prog = glow_prog = 0;
    tried = false;
    Forget(scene_tex);
    Forget(noise_tex);
    Forget(shore_tex);
    Forget(light_tex);
    Forget(step_tex);
    scene_w = scene_h = 0;
    new_shore = new_light = true;
}

bool LiquidSurfaces::Ready()
{
    if (tried)
        return prog && glow_prog;
    tried = true;
    prog = Program(vert_src, std::string(head_src) + WaterSurfaces::Mirror() + tools_src + web_src + WaterSurfaces::Waves() +
                                 lava_src + acid_src + water_src + swamp_src + fall_src + main_src);
    glow_prog = Program(glow_vert_src, std::string(glow_src) + tools_src + web_src + glow_main_src);
    if (!prog || !glow_prog)
        return false;
    safe::UseProgram(prog);
    const GLuint id = prog;
    safe::Uniform1i(safe::GetUniformLocation(id, "uDepth"), 1);
    safe::Uniform1i(safe::GetUniformLocation(id, "uScene"), 2);
    safe::Uniform1i(safe::GetUniformLocation(id, "uFlow"), 3);
    safe::Uniform1i(safe::GetUniformLocation(id, "uRipples"), 5);
    at_rings = safe::GetUniformLocation(id, "uRings");
    at_many = safe::GetUniformLocation(id, "uMany");
    safe::Uniform1i(safe::GetUniformLocation(id, "uNoise"), 4);
    at_fog = safe::GetUniformLocation(id, "uFog");
    at_time = safe::GetUniformLocation(id, "uTime");
    at_grid = safe::GetUniformLocation(id, "uGrid");
    at_liquid = safe::GetUniformLocation(id, "uLiquid");
    at_place = safe::GetUniformLocation(id, "uPlace");
    at_way = safe::GetUniformLocation(id, "uWay");
    at_fall = safe::GetUniformLocation(id, "uFall");
    at_trail = safe::GetUniformLocation(id, "uTrail");
    safe::Uniform1i(safe::GetUniformLocation(id, "uSteps"), 6);
    safe::Uniform1i(safe::GetUniformLocation(id, "uPicture"), 0);
    const GLuint light = glow_prog;
    safe::UseProgram(light);
    safe::Uniform1i(safe::GetUniformLocation(light, "uDepth"), 1);
    safe::Uniform1i(safe::GetUniformLocation(light, "uScene"), 2);
    safe::Uniform1i(safe::GetUniformLocation(light, "uLight"), 3);
    safe::Uniform1i(safe::GetUniformLocation(light, "uNoise"), 4);
    glow_grid = safe::GetUniformLocation(light, "uGrid");
    glow_port = safe::GetUniformLocation(light, "uPort");
    glow_fog = safe::GetUniformLocation(light, "uFog");
    glow_time = safe::GetUniformLocation(light, "uTime");
    return true;
}

/// The picture so far, for what is mirrored.
void LiquidSurfaces::CopyScene(const int (&port)[4])
{
    int x = 0, y = 0, w = 0, h = 0;
    for (const int v : port) // one after the other
    {
        x = y;
        y = w;
        w = h;
        h = v;
    }
    depth_tex = cast::CopyDepth(port);
    safe::ActiveTexture(GL_TEXTURE2);
    if (!scene_tex)
        scene_tex = NewTexture();
    safe::BindTexture(GL_TEXTURE_2D, scene_tex);
    if (scene_w != w || scene_h != h)
    {
        scene_w = w;
        scene_h = h;
        safe::TexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
        Smooth();
    }
    safe::CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, x, y, w, h);
}

void LiquidSurfaces::BindNoise()
{
    safe::ActiveTexture(GL_TEXTURE4);
    if (!noise_tex)
    {
        noise_tex = NewTexture();
        safe::BindTexture(GL_TEXTURE_2D, noise_tex);
        safe::TexPixels(256, 256, Dice());
        safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    }
    safe::BindTexture(GL_TEXTURE_2D, noise_tex);
}

void LiquidSurfaces::Light(const int (&port)[4], float time, const LiquidMap &map, bool color_only)
{
    if (map.lights.empty() || !Ready())
        return;
    CopyScene(port);
    safe::ActiveTexture(GL_TEXTURE3);
    if (!light_tex)
        light_tex = NewTexture();
    safe::BindTexture(GL_TEXTURE_2D, light_tex);
    if (new_light)
    {
        std::vector<float> px;
        for (const LiquidMap::light_t &l : map.lights)
        {
            px.push_back(l.far_off);
            px.push_back(l.height);
            px.push_back(l.liquid);
            px.push_back(l.place);
        }
        safe::TexPixels(map.columns, map.rows, px);
        Smooth();
        new_light = false;
    }
    BindNoise();
    safe::ActiveTexture(GL_TEXTURE1);
    safe::BindTexture(GL_TEXTURE_2D, depth_tex);
    safe::ActiveTexture(GL_TEXTURE0);

    const float fog = safe::IsEnabled(GL_FOG) ? 1.0f : 0.0f;
    safe::PushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT);
    safe::Disable(GL_DEPTH_TEST);
    safe::Disable(GL_BLEND);
    safe::Disable(GL_ALPHA_TEST);
    safe::Disable(GL_CULL_FACE);
    safe::DepthMask(GL_FALSE);
    const GLenum targets[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2};
    if (color_only)
        safe::DrawBuffers(1, targets);
    const float wide = 1 / (map.cell * map.columns), high = 1 / (map.cell * map.rows);
    float x = 0, y = 0, w = 0, h = 0;
    for (const int v : port) // one after the other
    {
        x = y;
        y = w;
        w = h;
        h = float(v);
    }
    safe::UseProgram(glow_prog);
    safe::Uniform1f(glow_time, time);
    safe::Uniform1f(glow_fog, fog);
    safe::Uniform4f(glow_grid, -map.left * wide, -map.low * high, wide, high);
    safe::Uniform4f(glow_port, x, y, w, h);
    safe::Begin(GL_TRIANGLES);
    safe::Vertex3f(-1, -1, 0);
    safe::Vertex3f(3, -1, 0);
    safe::Vertex3f(-1, 3, 0);
    safe::End();
    if (color_only)
        safe::DrawBuffers(3, targets);
    safe::PopAttrib();
    ShaderProg::DisableShaders();
}

int LiquidSurfaces::Fall(const fall_t &f)
{
    for (size_t i = 0; i < falls.size(); i++)
    {
        const fall_t g = falls.at(i);
        if (g.liquid == f.liquid && g.foot == f.foot && g.top == f.top && g.wide == f.wide && g.foam == f.foam)
            return FALLS + int(i);
    }
    falls.push_back(f);
    return FALLS + int(falls.size()) - 1;
}

bool LiquidSurfaces::BeginFalls(float time)
{
    if (!Ready())
        return false;
    BindNoise();
    safe::ActiveTexture(GL_TEXTURE0);
    safe::UseProgram(prog);
    safe::Uniform1f(at_time, time);
    return true;
}

void LiquidSurfaces::UseFall(int number) const
{
    const fall_t f = falls.at(number - FALLS);
    safe::UseProgram(prog);
    safe::Uniform1f(at_fog, safe::IsEnabled(GL_FOG) ? 1.0f : 0.0f);
    safe::Uniform1i(at_liquid, f.liquid);
    safe::Uniform4f(at_fall, f.foot, f.top, f.wide, f.foam);
}

/// From 0 to 1 as x goes from a to b.
static float Ease(float a, float b, float x)
{
    const float k = std::min(std::max((x - a) / (b - a), 0.0f), 1.0f);
    return k * k * (3 - 2 * k);
}

void LiquidSurfaces::Trail(const std::vector<WaterRing> &steps, float time, float eye_x, float eye_y)
{
    const int wide = 160; // cells
    const float cell = 8, left = (std::floor(eye_x / cell) - wide / 2) * cell, low = (std::floor(eye_y / cell) - wide / 2) * cell;
    std::vector<float> px;
    for (const WaterRing &s : steps)
    {
        const float age = time - s.born / float(TICRATE), x = (s.x - left) / cell - 0.5f, y = (s.y - low) / cell - 0.5f;
        // the gap is as wide as somebody's body, and closes slowly
        const float gap = (25 - 8 * Ease(3, 9, age)) * (1 - Ease(8, LiquidMap::TRAIL, age)), fresh = 1 - Ease(5, 15, age);
        if (age < 0 || gap < 1 || x < -6 || y < -6 || x > wide + 6 || y > wide + 6)
            continue;
        if (px.empty())
            for (int i = 0; i < wide * wide; i++)
            {
                px.push_back(20);
                px.push_back(0);
                px.push_back(0);
                px.push_back(0);
            }
        for (int r = std::max(0, int(y) - 5); r <= std::min(wide - 1, int(y) + 6); r++)
            for (int c = std::max(0, int(x) - 5); c <= std::min(wide - 1, int(x) + 6); c++)
            {
                const float outside = std::hypot(c - x, r - y) * cell - gap;
                const size_t i = size_t(r * wide + c) * 4;
                if (outside < px.at(i))
                {
                    px.at(i) = outside;
                    px.at(i + 1) = fresh;
                }
            }
    }
    if (!Ready())
        return;
    safe::UseProgram(prog);
    safe::Uniform4f(at_trail, left, low, px.empty() ? 0 : 1 / (cell * wide), 0);
    if (px.empty())
        return;
    safe::ActiveTexture(GL_TEXTURE6);
    if (!step_tex)
        step_tex = NewTexture();
    safe::BindTexture(GL_TEXTURE_2D, step_tex);
    safe::TexPixels(wide, wide, px);
    Smooth();
    safe::ActiveTexture(GL_TEXTURE0);
}

bool LiquidSurfaces::Begin(const int (&port)[4], float time, const LiquidMap &map, unsigned ripples)
{
    if (!Ready() || map.spots.empty())
        return false;
    CopyScene(port);
    safe::ActiveTexture(GL_TEXTURE3);
    if (!shore_tex)
        shore_tex = NewTexture();
    safe::BindTexture(GL_TEXTURE_2D, shore_tex);
    if (new_shore)
    {
        std::vector<float> px;
        for (const WaterFlow::spot_t &s : map.spots)
        {
            px.push_back(s.x);
            px.push_back(s.y);
            px.push_back(s.foam);
            px.push_back(s.shore);
        }
        safe::TexPixels(map.columns, map.rows, px);
        Smooth();
        new_shore = false;
    }
    BindNoise();
    safe::ActiveTexture(GL_TEXTURE5);
    safe::BindTexture(GL_TEXTURE_2D, ripples);
    safe::ActiveTexture(GL_TEXTURE1);
    safe::BindTexture(GL_TEXTURE_2D, depth_tex);
    safe::ActiveTexture(GL_TEXTURE0);

    const float wide = 1 / (map.cell * map.columns), high = 1 / (map.cell * map.rows);
    safe::UseProgram(prog);
    safe::Uniform1f(at_time, time);
    safe::Uniform4f(at_grid, -map.left * wide, -map.low * high, wide, high);
    return true;
}

void LiquidSurfaces::Use(const LiquidMap::pool_t &p, const std::vector<float> &rings) const
{
    safe::UseProgram(prog);
    safe::Uniform1i(at_many, int(rings.size() / 4));
    if (!rings.empty())
        safe::Uniform4fv(at_rings, rings);
    safe::Uniform1f(at_fog, safe::IsEnabled(GL_FOG) ? 1.0f : 0.0f);
    safe::Uniform1i(at_liquid, p.liquid);
    safe::Uniform1i(at_place, p.place);
    safe::Uniform2f(at_way, p.way_x, p.way_y);
    safe::Uniform4f(at_fall, 0, 0, 0, 0);
}

void LiquidSurfaces::Done() const
{
    ShaderProg::UsePlain();
}
