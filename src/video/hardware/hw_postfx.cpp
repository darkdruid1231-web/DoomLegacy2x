// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// Copyright (C) 2024 by DooM Legacy Team.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief Post-processing effects: bloom and screen-space ambient occlusion.

#include "safe/gl.h"

#define GL_GLEXT_PROTOTYPES 1

#if defined(_WIN32) || defined(__MINGW32__)
#define GLEW_STATIC
#include <GL/glew.h>
#endif
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <GL/gl.h>
#include <GL/glext.h>
#include <GL/glu.h>

#include "i_video.h"
#include "hardware/hw_postfx.h"
#include "hardware/hw_gbuffer.h"
#include "hardware/oglshaders.h"
#include "command.h"   // full consvar_t definition
#include "m_fixed.h"
#include "cvars.h"
#include "console.h"
#include "core/doomdef.h"  // devparm
#include <cmath>
#include <cstring>
#include <string>
#include <cstdlib>

PostFX postfx;

/// 1×1 fully-transparent RGBA16F texture used as the null binding for the uVolFog
/// sampler when volumetric fog is disabled.  Avoids sampling the incomplete default
/// texture (GL name 0), which returns (0,0,0,1) and blacks out the entire frame.
static GLuint s_null_fog_tex = 0;

// ---------------------------------------------------------------------------
// Simple vertex shader reused by all fullscreen-quad passes.
// gl_MultiTexCoord0.xy is 0..1; vertex position is derived from it.
// ---------------------------------------------------------------------------
static const char *postfx_vert_src =
    "#version 330 compatibility\n"
    "layout(location=0) in vec2 aTexCoord;\n"
    "out vec2 vTexCoord;\n"
    "void main() {\n"
    "    vTexCoord = aTexCoord;\n"
    "    gl_Position = vec4(aTexCoord * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";

// ---------------------------------------------------------------------------
// Bloom: bright-pass
// ---------------------------------------------------------------------------
static const char *bloom_brightpass_frag_src =
    "#version 330 compatibility\n"
    "uniform sampler2D uScene;\n"
    "uniform float uThreshold;\n"
    "uniform float uStrength;\n"
    "uniform sampler2D uLightAccum;\n"
    "in vec2 vTexCoord;\n"
    "layout(location=0) out vec4 fragColor;\n"
    "void main() {\n"
    "    vec3 c = min(T(uScene, vTexCoord).rgb + T(uLightAccum, vTexCoord).rgb, 1.5);\n"
    // the brightest channel: red and blue lights shine as well as white ones
    "    float lum = max(c.r, max(c.g, c.b));\n"
    "    float knee = 0.1;\n"
    "    float w = smoothstep(uThreshold - knee, uThreshold + knee, lum);\n"
    "    fragColor = vec4(c * w * uStrength, 1.0);\n"
    "}\n";

// ---------------------------------------------------------------------------
// Bloom: separable Gaussian blur (7-tap, bilinear-optimised)
// uDir should be (1/texWidth, 0) for horizontal, (0, 1/texHeight) for vertical.
// ---------------------------------------------------------------------------
static const char *bloom_blur_frag_src =
    "#version 330 compatibility\n"
    "uniform sampler2D uBloom;\n"
    "uniform vec2 uDir;\n"
    "in vec2 vTexCoord;\n"
    "layout(location=0) out vec4 fragColor;\n"
    "void main() {\n"
    "    vec2 off1 = 1.411764706 * uDir;\n"
    "    vec2 off2 = 3.294117647 * uDir;\n"
    "    vec2 off3 = 5.176470588 * uDir;\n"
    "    vec3 c = T(uBloom, vTexCoord         ).rgb * 0.1964825502;\n"
    "    c += T(uBloom, vTexCoord + off1).rgb * 0.2969069646;\n"
    "    c += T(uBloom, vTexCoord - off1).rgb * 0.2969069646;\n"
    "    c += T(uBloom, vTexCoord + off2).rgb * 0.0944703983;\n"
    "    c += T(uBloom, vTexCoord - off2).rgb * 0.0944703983;\n"
    "    c += T(uBloom, vTexCoord + off3).rgb * 0.0103813938;\n"
    "    c += T(uBloom, vTexCoord - off3).rgb * 0.0103813938;\n"
    "    fragColor = vec4(c, 1.0);\n"
    "}\n";

// ---------------------------------------------------------------------------
// SSAO: reconstruct view-space position from depth, sample hemisphere
// ---------------------------------------------------------------------------
static const char *ssao_frag_src =
    "#version 330 compatibility\n"
    "uniform sampler2D uDepth;\n"
    "uniform mat4 uProjInv;\n"
    "uniform mat4 uProj;\n"
    "uniform vec3 uKernel[16];\n"
    "uniform float uRadius;\n"
    "uniform float uBias;\n"
    "in vec2 vTexCoord;\n"
    "layout(location=0) out vec4 fragColor;\n"
    "\n"
    "vec3 ReconstructPos(vec2 uv) {\n"
    "    float d = T(uDepth, uv).r;\n"
    "    vec4 clip = vec4(uv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0);\n"
    "    vec4 view = uProjInv * clip;\n"
    "    return view.xyz / view.w;\n"
    "}\n"
    "\n"
    "void main() {\n"
    "    if (T(uDepth, vTexCoord).r >= 0.9999) { fragColor = vec4(1.0, 60000.0, 0.0, 1.0); return; }\n"
    "    vec3 fragPos = ReconstructPos(vTexCoord);\n"
    "    // Reconstruct view-space normal from position screen-space derivatives\n"
    "    vec3 n1 = dFdx(fragPos);\n"
    "    vec3 n2 = dFdy(fragPos);\n"
    "    vec3 normal = normalize(cross(n1, n2));\n"
    "    if (dot(normal, -fragPos) < 0.0) normal = -normal;\n"
    "\n"
    "    // Per-pixel rotation using a screen-space hash to reduce banding\n"
    "    float angle = fract(sin(dot(vTexCoord, vec2(12.9898, 78.233))) * 43758.5453) * 6.2832;\n"
    "    float cosA = cos(angle), sinA = sin(angle);\n"
    "    vec3 rvec = vec3(cosA, sinA, 0.0);\n"
    "    vec3 tangent   = normalize(rvec - normal * dot(rvec, normal));\n"
    "    vec3 bitangent = cross(normal, tangent);\n"
    "    mat3 TBN = mat3(tangent, bitangent, normal);\n"
    "\n"
    "    float occlusion = 0.0;\n"
    "    for (int i = 0; i < 16; i++) {\n"
    "        vec3 sampleVS = fragPos + TBN * uKernel[i] * uRadius;\n"
    "        // Project sample to screen UV via the full projection matrix.\n"
    "        vec4 offset = uProj * vec4(sampleVS, 1.0);\n"
    "        vec2 sampleUV = (offset.xy / offset.w) * 0.5 + 0.5;\n"
    "        sampleUV = clamp(sampleUV, 0.001, 0.999);\n"
    "        vec3 sampleActual = ReconstructPos(sampleUV);\n"
    "        float rangeCheck = smoothstep(0.0, 1.0,\n"
    "                           uRadius / max(abs(fragPos.z - sampleActual.z), 0.001));\n"
    "        occlusion += (sampleActual.z >= sampleVS.z + uBias ? 1.0 : 0.0) * rangeCheck;\n"
    "    }\n"
    "    float ao = 1.0 - (occlusion / 16.0);\n"
    "    fragColor = vec4(ao, -fragPos.z, 0.0, 1.0);\n"
    "}\n";

// ---------------------------------------------------------------------------
// SSAO blur: 7 pixels across, then 7 down, within a surface.
// The darkness is worked out at half size: r = how open it is, g = how far away.
// ---------------------------------------------------------------------------
static const char *ssao_blur_frag_src =
    "#version 330 compatibility\n"
    "uniform sampler2D uSSAOTex;\n"
    "uniform vec2 uDir;\n"
    "in vec2 vTexCoord;\n"
    "layout(location=0) out vec4 fragColor;\n"
    "void main() {\n"
    "    vec2 here = T(uSSAOTex, vTexCoord).rg;\n"
    "    float result = here.r, sum = 1.0;\n"
    // not across the edge to something nearer or farther
    "    float reach = 16.0 + here.g * 0.02;\n"
    "    for (int i = 1; i <= 3; i++) {\n"
    "        vec2 a = T(uSSAOTex, vTexCoord + uDir * float(i)).rg;\n"
    "        vec2 b = T(uSSAOTex, vTexCoord - uDir * float(i)).rg;\n"
    "        float wa = max(0.0, 1.0 - abs(a.g - here.g) / reach);\n"
    "        float wb = max(0.0, 1.0 - abs(b.g - here.g) / reach);\n"
    "        result += a.r * wa + b.r * wb;\n"
    "        sum += wa + wb;\n"
    "    }\n"
    "    fragColor = vec4(result / sum, here.g, 0.0, 1.0);\n"
    "}\n";

// ---------------------------------------------------------------------------
// SSAO composite: multiply scene color by AO factor
// ---------------------------------------------------------------------------
static const char *ssao_composite_frag_src =
    "#version 330 compatibility\n"
    "uniform sampler2D uScene;\n"
    "uniform sampler2D uSSAOBlur;\n"
    "uniform sampler2D uDepth;\n"
    "uniform mat4 uProjInv;\n"
    "uniform vec2 uHalfSize;\n"
    "uniform float uSSAOStrength;\n"
    "in vec2 vTexCoord;\n"
    "layout(location=0) out vec4 fragColor;\n"
    "void main() {\n"
    "    vec4 v = uProjInv * vec4(0.0, 0.0, T(uDepth, vTexCoord).r * 2.0 - 1.0, 1.0);\n"
    "    float z = min(-v.z / v.w, 60000.0), reach = 8.0 + z * 0.02;\n"
    // of the four large pixels around, those on the same surface: its edges stay sharp
    "    vec2 at = vTexCoord * uHalfSize - 0.5, corner = floor(at), f = at - corner;\n"
    "    float ao = 0.0, sum = 0.0;\n"
    "    for (int i = 0; i < 4; i++) {\n"
    "        vec2 o = vec2(float(i & 1), float(i >> 1));\n"
    "        vec2 s = T(uSSAOBlur, (corner + o + 0.5) / uHalfSize).rg;\n"
    "        vec2 b = mix(1.0 - f, f, o);\n"
    "        float w = b.x * b.y * max(0.002, 1.0 - abs(s.g - z) / reach) + 0.00001;\n"
    "        ao += s.r * w;\n"
    "        sum += w;\n"
    "    }\n"
    "    float factor = mix(1.0, ao / sum, uSSAOStrength);\n"
    "    fragColor = vec4(T(uScene, vTexCoord).rgb * factor, 1.0);\n"
    "}\n";

// ---------------------------------------------------------------------------
// SSR (Phase 4.1): screen-space reflections via ray-march + binary refinement.
// Requires G-buffer normals (gbuf_norm_tex) and scene depth.
// Outputs: rgb = reflected scene color, a = per-pixel confidence [0,1].
// The composite pass mixes the scene with it by that.
// ---------------------------------------------------------------------------
static const char *ssr_frag_src =
    "#version 330 compatibility\n"
    "uniform sampler2D uDepth;\n"
    "uniform sampler2D uNormal;\n"      // G-buffer view-space normals packed [0,1]
    "uniform sampler2D uScene;\n"       // scene color to sample reflections from
    "uniform mat4 uProjInv;\n"
    "uniform mat4 uProj;\n"
    "uniform float uMaxDist;\n"         // max ray length in view-space units
    "uniform float uThickness;\n"       // depth tolerance for hit detection
    "uniform vec3 uUp;\n"              // up, in view space
    "uniform float uStrength;\n"
    "in vec2 vTexCoord;\n"
    "layout(location=0) out vec4 fragColor;\n"
    "\n"
    "vec3 ReconstructPos(vec2 uv) {\n"
    "    float d = T(uDepth, uv).r;\n"
    "    vec4 clip = vec4(uv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0);\n"
    "    vec4 view = uProjInv * clip;\n"
    "    return view.xyz / view.w;\n"
    "}\n"
    "\n"
    "void main() {\n"
    "    float rawDepth = T(uDepth, vTexCoord).r;\n"
    "    if (rawDepth >= 0.9999) { fragColor = vec4(0.0); return; }\n"  // sky/background
    "\n"
    "    vec3 P = ReconstructPos(vTexCoord);\n"
    "    vec3 N = normalize(T(uNormal, vTexCoord).rgb * 2.0 - 1.0);\n"
    // floors and water are wet, walls are not
    "    if (dot(N, uUp) < 0.7) { fragColor = vec4(0.0); return; }\n"
    "    vec3 V = normalize(-P);\n"
    "    vec3 R = reflect(-V, N);\n"    // view-space reflected direction
    "\n"
    "    if (R.z > 0.2) { fragColor = vec4(0.0); return; }\n"  // reflected toward camera
    "\n"
    "    float NdotV = clamp(dot(N, V), 0.0, 1.0);\n"
    "\n"
    "    const int STEPS = 32;\n"
    "    float stepLen = uMaxDist / float(STEPS);\n"
    "\n"
    "    for (int i = 1; i <= STEPS; i++) {\n"
    "        vec3 S = P + R * (float(i) * stepLen);\n"
    "        vec4 clip = uProj * vec4(S, 1.0);\n"
    "        vec2 uv = (clip.xy / clip.w) * 0.5 + 0.5;\n"
    "        if (any(lessThan(uv, vec2(0.01))) || any(greaterThan(uv, vec2(0.99)))) break;\n"
    "\n"
    "        vec3 A = ReconstructPos(uv);\n"
    "        float diff = A.z - S.z;\n"    // positive if actual geometry is closer to camera
    "\n"
    "        if (diff > 0.0 && diff < uThickness) {\n"
    "            // Binary refinement: 4 steps to sharpen the hit point\n"
    "            float tLo = float(i - 1) * stepLen;\n"
    "            float tHi = float(i)     * stepLen;\n"
    "            for (int j = 0; j < 4; j++) {\n"
    "                float tMid = (tLo + tHi) * 0.5;\n"
    "                vec4  cMid = uProj * vec4(P + R * tMid, 1.0);\n"
    "                vec2  uvMid = (cMid.xy / cMid.w) * 0.5 + 0.5;\n"
    "                vec3  sMid  = ReconstructPos(uvMid);\n"
    "                if (sMid.z > (P + R * tMid).z) tHi = tMid; else tLo = tMid;\n"
    "            }\n"
    "            vec4 cFinal = uProj * vec4(P + R * tLo, 1.0);\n"
    "            vec2 uvFinal = clamp((cFinal.xy / cFinal.w) * 0.5 + 0.5, 0.0, 1.0);\n"
    "\n"
    "            vec3 hitColor = T(uScene, uvFinal).rgb;\n"
    "\n"
    "            // Edge fade: avoid hard cutoffs at screen border\n"
    "            vec2 edgeFade = smoothstep(0.0, 0.1, uvFinal)\n"
    "                          * smoothstep(1.0, 0.9, uvFinal);\n"
    "            float conf = edgeFade.x * edgeFade.y;\n"
    "            // Schlick Fresnel: more reflective at grazing angles\n"
    "            conf *= 0.05 + 0.95 * pow(1.0 - NdotV, 3.0);\n"
    "\n"
    "            fragColor = vec4(hitColor, conf * uStrength);\n"
    "            return;\n"
    "        }\n"
    "    }\n"
    "    fragColor = vec4(0.0);\n"
    "}\n";

// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// Volumetric fog (Phase 4.2)
// Analytical exponential fog integrated from camera to each fragment.
// Transmittance:  T(d) = exp(-density * d)
// In-scatter:     L    = fogColor * (1 - T)
// Composite:      finalColor = scene * T + fogColor * (1 - T)
//               = scene * (1 - fogOpacity) + fogColor * fogOpacity
// Outputs rgba where rgb = fogColor * (1-T) and a = (1-T) — the fog opacity.
// The composite pass does:  hdr = hdr * (1 - fog.a) + fog.rgb
// ---------------------------------------------------------------------------
static const char *vol_fog_frag_src =
    "#version 330 compatibility\n"
    "uniform sampler2D uDepth;\n"
    "uniform mat4 uProjInv;\n"
    "uniform vec3 uFogColor;\n"
    "uniform float uFogDensity;\n"  // extinction coefficient per view-space unit
    "in vec2 vTexCoord;\n"
    "layout(location=0) out vec4 fragColor;\n"
    "\n"
    "void main() {\n"
    "    float d = T(uDepth, vTexCoord).r;\n"
    // Reconstruct linear view-space depth (positive distance from camera).
    "    vec4 clip = vec4(vTexCoord * 2.0 - 1.0, d * 2.0 - 1.0, 1.0);\n"
    "    vec4 view = uProjInv * clip;\n"
    "    float depth = abs(view.z / view.w);\n"
    // the sky has no distance: some mist lies before it, or it would look cut out
    "    if (d >= 0.9999) depth = 600.0;\n"
    "\n"
    // Analytical exponential integral along the view ray.
    "    float T       = exp(-uFogDensity * depth);\n"
    "    float opacity = 1.0 - T;\n"
    "\n"
    "    fragColor = vec4(uFogColor * opacity, opacity);\n"
    "}\n";

// ---------------------------------------------------------------------------
// SSAO with G-buffer normals (Phase 2.2): samples the normal texture from
// the MRT G-buffer instead of reconstructing via dFdx/dFdy derivatives.
// This eliminates the faceting artefacts visible at polygon edges.
// ---------------------------------------------------------------------------
static const char *ssao_gbuf_frag_src =
    "#version 330 compatibility\n"
    "uniform sampler2D uDepth;\n"
    "uniform sampler2D uNormal;\n"   // G-buffer: view-space normals packed [0,1]
    "uniform mat4 uProjInv;\n"
    "uniform mat4 uProj;\n"
    "uniform vec3 uKernel[16];\n"
    "uniform float uRadius;\n"
    "uniform float uBias;\n"
    "in vec2 vTexCoord;\n"
    "layout(location=0) out vec4 fragColor;\n"
    "\n"
    "vec3 ReconstructPos(vec2 uv) {\n"
    "    float d = T(uDepth, uv).r;\n"
    "    vec4 clip = vec4(uv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0);\n"
    "    vec4 view = uProjInv * clip;\n"
    "    return view.xyz / view.w;\n"
    "}\n"
    "\n"
    "void main() {\n"
    "    if (T(uDepth, vTexCoord).r >= 0.9999) { fragColor = vec4(1.0, 60000.0, 0.0, 1.0); return; }\n"
    "    vec3 fragPos = ReconstructPos(vTexCoord);\n"
    "    // Read view-space normal from G-buffer (stored as N*0.5+0.5)\n"
    "    vec3 normal = normalize(T(uNormal, vTexCoord).rgb * 2.0 - 1.0);\n"
    "    if (dot(normal, -fragPos) < 0.0) normal = -normal;\n"
    "\n"
    "    // Per-pixel rotation using screen-space hash to reduce banding\n"
    "    float angle = fract(sin(dot(vTexCoord, vec2(12.9898, 78.233))) * 43758.5453) * 6.2832;\n"
    "    float cosA = cos(angle), sinA = sin(angle);\n"
    "    vec3 rvec = vec3(cosA, sinA, 0.0);\n"
    "    vec3 tangent   = normalize(rvec - normal * dot(rvec, normal));\n"
    "    vec3 bitangent = cross(normal, tangent);\n"
    "    mat3 TBN = mat3(tangent, bitangent, normal);\n"
    "\n"
    "    float occlusion = 0.0;\n"
    "    for (int i = 0; i < 16; i++) {\n"
    "        vec3 sampleVS = fragPos + TBN * uKernel[i] * uRadius;\n"
    "        // Project sample to screen UV via the full projection matrix.\n"
    "        vec4 offset = uProj * vec4(sampleVS, 1.0);\n"
    "        vec2 sampleUV = (offset.xy / offset.w) * 0.5 + 0.5;\n"
    "        sampleUV = clamp(sampleUV, 0.001, 0.999);\n"
    "        vec3 sampleActual = ReconstructPos(sampleUV);\n"
    "        float rangeCheck = smoothstep(0.0, 1.0,\n"
    "                           uRadius / max(abs(fragPos.z - sampleActual.z), 0.001));\n"
    "        occlusion += (sampleActual.z >= sampleVS.z + uBias ? 1.0 : 0.0) * rangeCheck;\n"
    "    }\n"
    "    float ao = 1.0 - (occlusion / 16.0);\n"
    "    fragColor = vec4(ao, -fragPos.z, 0.0, 1.0);\n"
    "}\n";

// ---------------------------------------------------------------------------
// The finished view: the scene and all that the passes made of it.
// Whatever is off is bound to a black, transparent texture.
// ---------------------------------------------------------------------------
static const char *composite_frag_src =
    "#version 330 compatibility\n"
    "uniform sampler2D uScene;\n"
    "uniform sampler2D uBloom;\n"
    "uniform sampler2D uLightAccum;\n"  // what the lights of the light pass add
    "uniform sampler2D uSSR;\n"         // rgb = reflected color, a = how much of it
    "uniform sampler2D uVolFog;\n"      // rgb = color of the mist times its opacity, a = opacity
    "uniform sampler2D uGodRays;\n"
    "uniform sampler2D uDepth;\n"
    "in vec2 vTexCoord;\n"
    "layout(location=0) out vec4 fragColor;\n"
    "void main() {\n"
    "    vec3 c = T(uScene, vTexCoord).rgb + T(uLightAccum, vTexCoord).rgb;\n"
    "    vec4 ssr = T(uSSR, vTexCoord);\n"
    "    c = mix(c, ssr.rgb, ssr.a);\n"
    "    vec4 fog = T(uVolFog, vTexCoord);\n"
    "    c = c * (1.0 - fog.a) + fog.rgb;\n"
    "    float rays = T(uDepth, vTexCoord).r >= 0.9999 ? 0.3 : 1.0;\n" // the sky itself is bright enough
    "    c += T(uGodRays, vTexCoord).rgb * rays + T(uBloom, vTexCoord).rgb;\n"
    // clamped, not tone mapped: Doom's colors are to stay as they are where nothing shines
    "    fragColor = vec4(clamp(c, 0.0, 1.0), 1.0);\n"
    "}\n";

// ---------------------------------------------------------------------------
// God rays: the sky shines past the edges of walls and roofs.
// Each pixel looks towards the sun and adds up the sky it passes; everything else is dark, so
// there are no rays in a room without a view of the sky.
// ---------------------------------------------------------------------------
static const char *godrays_frag_src =
    "#version 330 compatibility\n"
    "uniform sampler2D uScene;\n"
    "uniform sampler2D uDepth;\n"
    "uniform vec2 uLightPos;\n"     // where the sun is, 0..1 is on the screen
    "uniform float uStrength;\n"
    "in vec2 vTexCoord;\n"
    "layout(location=0) out vec4 fragColor;\n"
    "const int NUM_SAMPLES = 48;\n"
    "void main() {\n"
    "    vec2 delta = uLightPos - vTexCoord;\n"
    "    delta *= min(1.0, 0.8 / max(length(delta), 0.001)) / float(NUM_SAMPLES);\n"
    // a different start for each pixel, or the steps show as bands
    "    float start = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453);\n"
    "    vec2 uv = vTexCoord + delta * start;\n"
    "    float decay = 1.0;\n"
    "    vec3 sum = vec3(0.0);\n"
    "    for (int i = 0; i < NUM_SAMPLES; i++) {\n"
    "        uv += delta;\n"
    "        if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) break;\n"
    "        if (T(uDepth, uv).r >= 0.9999) sum += T(uScene, uv).rgb * decay;\n"
    "        decay *= 0.96;\n"
    "    }\n"
    "    fragColor = vec4(sum * uStrength / 16.0, 1.0);\n"
    "}\n";

// ---------------------------------------------------------------------------
// FXAA (Phase 5.2): luma-based edge detection + sub-pixel blend.
// Input: LDR scene color after tonemapping/bloom.  Output: anti-aliased scene.
// Uses 9-tap sampling (NSEW + 4 diagonals + center) with a Sobel-style edge
// direction test and a contrast-proportional sub-pixel blend weight.
// ---------------------------------------------------------------------------
static const char *fxaa_frag_src =
    "#version 330 compatibility\n"
    "uniform sampler2D uScene;\n"
    "uniform vec2 uTexelSize;\n"    // (1/width, 1/height)
    "in vec2 vTexCoord;\n"
    "layout(location=0) out vec4 fragColor;\n"
    "float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }\n"
    "void main() {\n"
    "    vec2 uv = vTexCoord;\n"
    "    vec3 rgbM = T(uScene, uv).rgb;\n"
    "    float m  = luma(rgbM);\n"
    "    float nw = luma(T(uScene, uv + vec2(-1.0,  1.0) * uTexelSize).rgb);\n"
    "    float ne = luma(T(uScene, uv + vec2( 1.0,  1.0) * uTexelSize).rgb);\n"
    "    float sw = luma(T(uScene, uv + vec2(-1.0, -1.0) * uTexelSize).rgb);\n"
    "    float se = luma(T(uScene, uv + vec2( 1.0, -1.0) * uTexelSize).rgb);\n"
    "    float low  = min(m, min(min(nw, ne), min(sw, se)));\n"
    "    float high = max(m, max(max(nw, ne), max(sw, se)));\n"
    // the textures themselves stay sharp
    "    if (high - low < max(0.0625, high * 0.125)) { fragColor = vec4(rgbM, 1.0); return; }\n"
    // along the edge: across the direction in which the brightness changes
    "    vec2 dir = vec2(-((nw + ne) - (sw + se)), -((nw + sw) - (ne + se)));\n"
    "    float soft = max((nw + ne + sw + se) * 0.03125, 0.0078125);\n"
    "    dir = clamp(dir / (min(abs(dir.x), abs(dir.y)) + soft), -8.0, 8.0) * uTexelSize;\n"
    "    vec3 near2 = 0.5 * (T(uScene, uv - dir / 6.0).rgb + T(uScene, uv + dir / 6.0).rgb);\n"
    "    vec3 far4 = 0.5 * near2 + 0.25 * (T(uScene, uv - dir * 0.5).rgb + T(uScene, uv + dir * 0.5).rgb);\n"
    // the wide one has left the edge when it is outside what is around here
    "    float l = luma(far4);\n"
    "    fragColor = vec4(l < low || l > high ? near2 : far4, 1.0);\n"
    "}\n";

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

/// Helper: compile a vertex+fragment pair and link.  Returns NULL on failure.
static ShaderProg *MakePostFXProg(const char *name, const char *frag_src)
{
    // T() is texture() inside the view of one player: 0..1 is that view, wherever it is in the
    // buffers, and nothing is read from the views next to it.
    static const char version[] = "#version 330 compatibility\n";
    const std::string src = std::string(version) +
        "uniform vec4 uRegion;\n"
        "vec4 T(sampler2D s, vec2 uv) {\n"
        "    return texture(s, uRegion.xy + clamp(uv, 0.0005, 0.9995) * uRegion.zw);\n"
        "}\n" + (frag_src + sizeof(version) - 1);
    Shader *vs = new Shader(name, postfx_vert_src, true);
    Shader *fs = new Shader(name, src.c_str(),     false);
    if (!vs->IsReady() || !fs->IsReady())
    {
        CONS_Printf("PostFX: shader '%s' failed to compile.\n", name);
        delete vs; delete fs;
        return NULL;
    }
    ShaderProg *prog = new ShaderProg(name);
    prog->AttachShader(vs);
    prog->AttachShader(fs);
    prog->Link();
    return prog;
}

/// Get uniform location from a ShaderProg (convenience wrapper).
static inline GLint U(ShaderProg *p, const char *name)
{
    return safe::GetUniformLocation(p->GetID(), name);
}

// ---------------------------------------------------------------------------
// PostFX implementation
// ---------------------------------------------------------------------------

PostFX::PostFX()
    : fbo_ready(false)
    , scene_fbo(0), scene_color_tex(0), scene_depth_tex(0), gbuf_norm_tex(0), gbuf_albedo_tex(0)
    , ssao_fbo(0), ssao_tex(0), ssao_blur_fbo(), ssao_blur_tex()
    , ssr_fbo(0), ssr_tex(0)
    , volfog_fbo(0), volfog_tex(0)
    , ldr_fbo(0), ldr_tex(0)
    , godrays_fbo(0), godrays_tex(0)
    , screenquad_vao(0), screenquad_vbo(0)
    , prog_brightpass(NULL), prog_blur_h(NULL), prog_blur_v(NULL)
    , prog_composite(NULL), prog_ssao(NULL), prog_ssao_gbuf(NULL)
    , prog_ssao_blur(NULL), prog_ssao_composite(NULL)
    , prog_ssr(NULL), prog_vol_fog(NULL), prog_fxaa(NULL), prog_godrays(NULL)
    , width(0), height(0), view_x(0), view_y(0), view_w(0), view_h(0), in_view(false)
{
    bloom_fbo[0] = bloom_fbo[1] = 0;
    bloom_tex[0] = bloom_tex[1] = 0;
    memset(ssao_kernel, 0, sizeof(ssao_kernel));
}

PostFX::~PostFX()
{
    Destroy();
}

void PostFX::CompileShaders()
{
    prog_brightpass     = MakePostFXProg("postfx_brightpass",     bloom_brightpass_frag_src);
    prog_blur_h         = MakePostFXProg("postfx_blur_h",         bloom_blur_frag_src);
    prog_blur_v         = MakePostFXProg("postfx_blur_v",         bloom_blur_frag_src);
    prog_composite      = MakePostFXProg("postfx_composite",      composite_frag_src);
    prog_ssao           = MakePostFXProg("postfx_ssao",           ssao_frag_src);
    prog_ssao_gbuf      = MakePostFXProg("postfx_ssao_gbuf",      ssao_gbuf_frag_src);
    prog_ssao_blur      = MakePostFXProg("postfx_ssao_blur",      ssao_blur_frag_src);
    prog_ssao_composite = MakePostFXProg("postfx_ssao_composite", ssao_composite_frag_src);
    prog_ssr            = MakePostFXProg("postfx_ssr",            ssr_frag_src);
    prog_vol_fog        = MakePostFXProg("postfx_vol_fog",        vol_fog_frag_src);
    prog_fxaa           = MakePostFXProg("postfx_fxaa",           fxaa_frag_src);
    prog_godrays        = MakePostFXProg("postfx_godrays",        godrays_frag_src);
}

void PostFX::DeleteShaders()
{
    delete prog_brightpass;     prog_brightpass     = NULL;
    delete prog_blur_h;         prog_blur_h         = NULL;
    delete prog_blur_v;         prog_blur_v         = NULL;
    delete prog_composite;      prog_composite      = NULL;
    delete prog_ssao;           prog_ssao           = NULL;
    delete prog_ssao_gbuf;      prog_ssao_gbuf      = NULL;
    delete prog_ssao_blur;      prog_ssao_blur      = NULL;
    delete prog_ssao_composite; prog_ssao_composite = NULL;
    delete prog_ssr;            prog_ssr            = NULL;
    delete prog_vol_fog;        prog_vol_fog        = NULL;
    delete prog_fxaa;           prog_fxaa           = NULL;
    delete prog_godrays;        prog_godrays        = NULL;
}

bool PostFX::CreateColorFBO(GLuint &fbo, GLuint &tex, int w, int h, GLenum fmt)
{
    safe::GenFramebuffers(1, &fbo);
    safe::BindFramebuffer(GL_FRAMEBUFFER, fbo);

    safe::GenTextures(1, &tex);
    safe::BindTexture(GL_TEXTURE_2D, tex);
    {
        GLenum type = (fmt == GL_RGBA16F || fmt == GL_RGBA32F) ? GL_FLOAT : GL_UNSIGNED_BYTE;
        safe::TexImage2D(GL_TEXTURE_2D, 0, fmt, w, h, 0, GL_RGBA, type, NULL);
    }
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    safe::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);

    GLenum status = safe::CheckFramebufferStatus(GL_FRAMEBUFFER);
    safe::BindFramebuffer(GL_FRAMEBUFFER, 0);
    return status == GL_FRAMEBUFFER_COMPLETE;
}

void PostFX::BuildSSAOKernel()
{
    // 16-sample hemisphere in tangent space (z >= 0).
    // Fixed seed for deterministic samples.
    srand(12345);
    for (int i = 0; i < 16; i++)
    {
        float x = (float)(rand() % 2001 - 1000) / 1000.0f;
        float y = (float)(rand() % 2001 - 1000) / 1000.0f;
        float z = (float)(rand() % 1001)         / 1000.0f;
        float len = sqrtf(x*x + y*y + z*z);
        if (len < 1e-4f) { x = 0; y = 0; z = 1; len = 1.0f; }
        x /= len; y /= len; z /= len;
        // Accelerating interpolation: weight closer samples more
        float scale = (float)i / 16.0f;
        scale = 0.1f + 0.9f * scale * scale;
        ssao_kernel[i][0] = x * scale;
        ssao_kernel[i][1] = y * scale;
        ssao_kernel[i][2] = z * scale;
    }
    srand(0);
}

bool PostFX::Init(int w, int h)
{
#if defined(GL_VERSION_2_0) && !defined(NO_SHADERS)
    // Check for FBO support
    if (!GL_VERSION_3_0 && !GL_ARB_framebuffer_object)
    {
        CONS_Printf("PostFX: FBOs not supported, post-processing disabled.\n");
        return false;
    }
#else
    return false;
#endif

    width = w; height = h;

    // --- Scene FBO (full resolution + depth) ---
    safe::GenFramebuffers(1, &scene_fbo);
    safe::BindFramebuffer(GL_FRAMEBUFFER, scene_fbo);

    safe::GenTextures(1, &scene_color_tex);
    safe::BindTexture(GL_TEXTURE_2D, scene_color_tex);
    safe::TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0,
                 GL_RGBA, GL_FLOAT, NULL);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    safe::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                           GL_TEXTURE_2D, scene_color_tex, 0);

    safe::GenTextures(1, &scene_depth_tex);
    safe::BindTexture(GL_TEXTURE_2D, scene_depth_tex);
    safe::TexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, w, h, 0,
                 GL_DEPTH_COMPONENT, GL_FLOAT, NULL);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    safe::FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                           GL_TEXTURE_2D, scene_depth_tex, 0);

    // Attach the G-buffer normal texture as attachment 1 of scene_fbo.
    // Attach the G-buffer albedo texture as attachment 2 of scene_fbo (Phase 3.1b).
    // This makes scene_fbo the MRT FBO: geometry writes scene color to attachment 0,
    // view-space normals to attachment 1, pre-fog diffuse to attachment 2.
    // Default draw buffers are set to [0] only; BindGBuffer() enables [0,1,2].
    safe::GenTextures(1, &gbuf_norm_tex);
    safe::BindTexture(GL_TEXTURE_2D, gbuf_norm_tex);
    safe::TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_FLOAT, NULL);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    safe::BindTexture(GL_TEXTURE_2D, 0);

    // Albedo: RGBA8 (pre-fog diffuse.rgb; alpha unused but pads to 32-bit alignment).
    safe::GenTextures(1, &gbuf_albedo_tex);
    safe::BindTexture(GL_TEXTURE_2D, gbuf_albedo_tex);
    safe::TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    safe::BindTexture(GL_TEXTURE_2D, 0);

    safe::BindFramebuffer(GL_FRAMEBUFFER, scene_fbo);
    safe::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1,
                           GL_TEXTURE_2D, gbuf_norm_tex, 0);
    safe::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT2,
                           GL_TEXTURE_2D, gbuf_albedo_tex, 0);
    // Restore draw buffers to [0] only — normal geometry path writes one attachment.
    GLenum draw_buf_0 = GL_COLOR_ATTACHMENT0;
    safe::DrawBuffers(1, &draw_buf_0);

    GLenum status = safe::CheckFramebufferStatus(GL_FRAMEBUFFER);
    safe::BindFramebuffer(GL_FRAMEBUFFER, 0);
    if (status != GL_FRAMEBUFFER_COMPLETE)
    {
        CONS_Printf("PostFX: scene FBO incomplete (0x%x), disabling.\n", status);
        Destroy();
        return false;
    }

    // --- Bloom ping-pong FBOs at half resolution ---
    int bw = w / 2, bh = h / 2;
    if (bw < 1) bw = 1;
    if (bh < 1) bh = 1;
    if (!CreateColorFBO(bloom_fbo[0], bloom_tex[0], bw, bh, GL_RGBA16F) ||
        !CreateColorFBO(bloom_fbo[1], bloom_tex[1], bw, bh, GL_RGBA16F))
    {
        CONS_Printf("PostFX: bloom FBOs failed, disabling.\n");
        Destroy();
        return false;
    }

    // --- SSAO FBOs: the scene with the darkness, and the darkness alone at half size ---
    if (!CreateColorFBO(ssao_fbo, ssao_tex, w, h, GL_RGBA16F) ||
        !CreateColorFBO(ssao_blur_fbo[0], ssao_blur_tex[0], bw, bh, GL_RGBA16F) ||
        !CreateColorFBO(ssao_blur_fbo[1], ssao_blur_tex[1], bw, bh, GL_RGBA16F))
    {
        CONS_Printf("PostFX: SSAO FBOs failed, SSAO disabled.\n");
        ssao_fbo = ssao_tex = 0;
    }

    // --- SSR FBO (Phase 4.1) full resolution RGBA16F ---
    if (!CreateColorFBO(ssr_fbo, ssr_tex, w, h, GL_RGBA16F))
    {
        CONS_Printf("PostFX: SSR FBO failed, SSR disabled.\n");
        ssr_fbo = ssr_tex = 0;
    }

    // --- Volumetric fog FBO (Phase 4.2) full resolution RGBA16F ---
    if (!CreateColorFBO(volfog_fbo, volfog_tex, w, h, GL_RGBA16F))
    {
        CONS_Printf("PostFX: volfog FBO failed, volumetric fog disabled.\n");
        volfog_fbo = volfog_tex = 0;
    }

    // --- LDR intermediate FBO for FXAA (Phase 5.2) full resolution RGBA8 ---
    if (!CreateColorFBO(ldr_fbo, ldr_tex, w, h, GL_RGBA8))
    {
        CONS_Printf("PostFX: LDR FBO failed, FXAA disabled.\n");
        ldr_fbo = ldr_tex = 0;
    }

    // --- God rays FBO (Phase 5.3): soft light, so half the resolution will do ---
    if (!CreateColorFBO(godrays_fbo, godrays_tex, bw, bh, GL_RGBA16F))
    {
        CONS_Printf("PostFX: god rays FBO failed, god rays disabled.\n");
        godrays_fbo = godrays_tex = 0;
    }

    CompileShaders();
    BuildSSAOKernel();

    // Screen-quad VAO: 6 vertices (2 triangles) covering texcoord [0,0]-[1,1]
    static const float quad_verts[] = {
        0.0f, 0.0f,  1.0f, 0.0f,  1.0f, 1.0f,
        0.0f, 0.0f,  1.0f, 1.0f,  0.0f, 1.0f
    };
    safe::GenVertexArrays(1, &screenquad_vao);
    safe::GenBuffers(1, &screenquad_vbo);
    safe::BindVertexArray(screenquad_vao);
    safe::BindBuffer(GL_ARRAY_BUFFER, screenquad_vbo);
    safe::BufferData(GL_ARRAY_BUFFER, sizeof(quad_verts), quad_verts, GL_STATIC_DRAW);
    safe::VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, (void*)0);
    safe::EnableVertexAttribArray(0);
    safe::BindVertexArray(0);
    safe::BindBuffer(GL_ARRAY_BUFFER, 0);

    // Create a 1×1 transparent null texture for the uVolFog sampler slot.
    // Binding GL name 0 to a sampler gives an incomplete texture which samples as
    // (0,0,0,1) — fog alpha = 1 — blacking out the screen.
    if (!s_null_fog_tex)
    {
        safe::GenTextures(1, &s_null_fog_tex);
        safe::BindTexture(GL_TEXTURE_2D, s_null_fog_tex);
        const GLfloat z[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        safe::TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, 1, 1, 0, GL_RGBA, GL_FLOAT, z);
        safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        safe::BindTexture(GL_TEXTURE_2D, 0);
    }

    fbo_ready = true;

    // Initialize G-buffer (Phase 2.2/3.1/3.1b).
    // scene_fbo is the MRT FBO; gbuf_norm_tex is attachment 1, gbuf_albedo_tex is attachment 2.
    // DeferredRenderer stores refs and creates its independent light_accum_fbo.
    if (g_deferredRenderer)
        g_deferredRenderer->InitGBuffer(scene_fbo, gbuf_norm_tex, gbuf_albedo_tex, scene_depth_tex, w, h);

    CONS_Printf("PostFX: initialized %dx%d.\n", w, h);
    return true;
}

void PostFX::Destroy()
{
    // Destroy G-buffer resources before textures they reference are deleted.
    if (g_deferredRenderer)
        g_deferredRenderer->DestroyGBuffer();

    DeleteShaders();

    if (scene_fbo)         { safe::DeleteFramebuffers(1, &scene_fbo);      scene_fbo         = 0; }
    if (scene_color_tex)   { safe::DeleteTextures(1, &scene_color_tex);    scene_color_tex   = 0; }
    if (scene_depth_tex)   { safe::DeleteTextures(1, &scene_depth_tex);    scene_depth_tex   = 0; }
    if (gbuf_norm_tex)     { safe::DeleteTextures(1, &gbuf_norm_tex);      gbuf_norm_tex     = 0; }
    if (gbuf_albedo_tex)   { safe::DeleteTextures(1, &gbuf_albedo_tex);    gbuf_albedo_tex   = 0; }

    for (int i = 0; i < 2; i++)
    {
        if (bloom_fbo[i]) { safe::DeleteFramebuffers(1, &bloom_fbo[i]); bloom_fbo[i] = 0; }
        if (bloom_tex[i]) { safe::DeleteTextures(1,    &bloom_tex[i]);  bloom_tex[i] = 0; }
    }

    if (ssao_fbo)      { safe::DeleteFramebuffers(1, &ssao_fbo);      ssao_fbo      = 0; }
    if (ssao_tex)      { safe::DeleteTextures(1,     &ssao_tex);       ssao_tex      = 0; }
    for (int i = 0; i < 2; i++)
    {
        if (ssao_blur_fbo[i]) { safe::DeleteFramebuffers(1, &ssao_blur_fbo[i]); ssao_blur_fbo[i] = 0; }
        if (ssao_blur_tex[i]) { safe::DeleteTextures(1,     &ssao_blur_tex[i]); ssao_blur_tex[i] = 0; }
    }
    if (ssr_fbo)       { safe::DeleteFramebuffers(1, &ssr_fbo);        ssr_fbo       = 0; }
    if (ssr_tex)       { safe::DeleteTextures(1,     &ssr_tex);        ssr_tex       = 0; }
    if (volfog_fbo)       { safe::DeleteFramebuffers(1, &volfog_fbo);      volfog_fbo      = 0; }
    if (volfog_tex)       { safe::DeleteTextures(1,     &volfog_tex);      volfog_tex      = 0; }
    if (ldr_fbo)          { safe::DeleteFramebuffers(1, &ldr_fbo);         ldr_fbo         = 0; }
    if (ldr_tex)          { safe::DeleteTextures(1,     &ldr_tex);         ldr_tex         = 0; }
    if (godrays_fbo)      { safe::DeleteFramebuffers(1, &godrays_fbo);     godrays_fbo     = 0; }
    if (godrays_tex)      { safe::DeleteTextures(1,     &godrays_tex);     godrays_tex     = 0; }
    if (s_null_fog_tex)   { safe::DeleteTextures(1, &s_null_fog_tex);      s_null_fog_tex  = 0; }

    if (screenquad_vao) { safe::DeleteVertexArrays(1, &screenquad_vao); screenquad_vao = 0; }
    if (screenquad_vbo) { safe::DeleteBuffers(1,       &screenquad_vbo); screenquad_vbo = 0; }

    fbo_ready = false;
}

void PostFX::Resize(int w, int h)
{
    Destroy();
    Init(w, h);
}

bool PostFX::IsActive() const
{
    if (!fbo_ready) return false;
#ifdef DL_GLES
    // OpenGL ES copies depth only between buffers of the same kind, and that of the screen is another: with the level
    // in the scene buffer the shadows and the soft edges can read its depth.
    return true;
#endif
    // reflections and the light pass need deferred rendering (cv_grdeferred)
    return cv_grbloom.value || cv_grssao.value || cv_grvolfog.value || cv_grfxaa.value ||
           cv_grgodrays.value || (cv_grdeferred.value && g_deferredRenderer &&
                                  g_deferredRenderer->IsGBufferReady());
}

bool PostFX::GBufferBound() const
{
    return in_view && cv_grdeferred.value && g_deferredRenderer && g_deferredRenderer->IsDeferredPassSafe();
}

void PostFX::Region(GLfloat r[4]) const
{
    r[0] = GLfloat(view_x) / width;
    r[1] = GLfloat(view_y) / height;
    r[2] = GLfloat(view_w) / width;
    r[3] = GLfloat(view_h) / height;
}

void PostFX::BeginView()
{
    in_view = false;
    if (!IsActive())
        return;

    GLint vp[4]{};
    safe::GetIntegerv(GL_VIEWPORT, vp);
    view_x = vp[0];
    view_y = vp[1];
    view_w = vp[2];
    view_h = vp[3];
    if (view_w < 1 || view_h < 1 || view_x + view_w > width || view_y + view_h > height)
        return; // the window has just grown; the next video mode makes new buffers

    in_view = true;
    safe::BindFramebuffer(GL_FRAMEBUFFER, scene_fbo);
    safe::DepthMask(GL_TRUE);
    safe::ClearColor(0, 0, 0, 0);
    if (GBufferBound())
    {
        g_deferredRenderer->BindGBuffer();
        ShaderProg::SetPlain(true); // surfaces without a shader tell their normals too
    }
    // all of it: the views before this one are on the screen already
    safe::Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void PostFX::EndView()
{
    if (!in_view)
        return;
    ShaderProg::SetPlain(false);
    ApplyEffects();
    in_view = false;
}

void PostFX::RenderFullscreenQuad()
{
    safe::BindVertexArray(screenquad_vao);
    safe::DrawArrays(GL_TRIANGLES, 0, 6);
    safe::BindVertexArray(0);
}

void PostFX::Start(ShaderProg *p)
{
    p->Use();
    GLfloat r[4]{};
    Region(r);
    const GLint l = U(p, "uRegion");
    if (l >= 0) safe::Uniform4fv(l, 1, r);
}

void PostFX::Target(GLuint fbo, int div)
{
    safe::BindFramebuffer(GL_FRAMEBUFFER, fbo);
    safe::Viewport(view_x / div, view_y / div, max(1, view_w / div), max(1, view_h / div));
}

void PostFX::InverseProjection(const GLfloat proj[16], GLfloat inv[16])
{
    memset(inv, 0, 16 * sizeof(GLfloat));
    if (fabsf(proj[0])  > 1e-7f) inv[0]  = 1.0f / proj[0];
    if (fabsf(proj[5])  > 1e-7f) inv[5]  = 1.0f / proj[5];
    if (fabsf(proj[14]) > 1e-7f) inv[11] = 1.0f / proj[14];
    inv[14] = proj[11]; // = -1
    if (fabsf(proj[14]) > 1e-7f) inv[15] = proj[10] / proj[14];
}

static void Bind(ShaderProg *p, const char *sampler, int unit, GLuint tex)
{
    safe::ActiveTexture(GL_TEXTURE0 + unit);
    safe::BindTexture(GL_TEXTURE_2D, tex);
    const GLint l = U(p, sampler);
    if (l >= 0) safe::Uniform1i(l, unit);
}

static void Set(ShaderProg *p, const char *name, float v)
{
    const GLint l = U(p, name);
    if (l >= 0) safe::Uniform1f(l, v);
}

static void Set(ShaderProg *p, const char *name, float a, float b)
{
    const GLint l = U(p, name);
    if (l >= 0) safe::Uniform2f(l, a, b);
}

static void SetMatrix(ShaderProg *p, const char *name, const GLfloat m[16])
{
    const GLint l = U(p, name);
    if (l >= 0) safe::UniformMatrix4fv(l, 1, GL_FALSE, m);
}

void PostFX::SSAOPass()
{
    GLfloat proj[16]{}, inv[16]{};
    safe::GetFloatv(GL_PROJECTION_MATRIX, proj);
    InverseProjection(proj, inv);

    // The normals of the G-buffer are better than those guessed from the depth.
    const bool normals = GBufferBound() && prog_ssao_gbuf;
    ShaderProg *p = normals ? prog_ssao_gbuf : prog_ssao;

    // how much is around each pixel, at half size
    Target(ssao_blur_fbo[0], 2);
    Start(p);
    Bind(p, "uDepth", 0, scene_depth_tex);
    if (normals)
        Bind(p, "uNormal", 1, gbuf_norm_tex);
    SetMatrix(p, "uProjInv", inv);
    SetMatrix(p, "uProj", proj);
    const GLint l = U(p, "uKernel");
    if (l >= 0) safe::Uniform3fv(l, 16, &ssao_kernel[0][0]);
    Set(p, "uRadius", 40.0f);
    Set(p, "uBias", 1.0f); // the depth of far walls is coarse
    RenderFullscreenQuad();

    // without its grain
    const float w = float(max(1, view_w / 2)), h = float(max(1, view_h / 2));
    p = prog_ssao_blur;
    for (int i = 0; i < 2; i++)
    {
        Target(ssao_blur_fbo[1 - i], 2);
        Start(p);
        Bind(p, "uSSAOTex", 0, ssao_blur_tex[i]);
        Set(p, "uDir", i ? 0 : 1 / w, i ? 1 / h : 0);
        RenderFullscreenQuad();
    }

    // the scene with it -> ssao_tex
    Target(ssao_fbo);
    p = prog_ssao_composite;
    Start(p);
    Bind(p, "uScene", 0, scene_color_tex);
    Bind(p, "uSSAOBlur", 1, ssao_blur_tex[0]);
    Bind(p, "uDepth", 2, scene_depth_tex);
    SetMatrix(p, "uProjInv", inv);
    Set(p, "uHalfSize", w, h);
    Set(p, "uSSAOStrength", cv_grssaostrength.Get().Float());
    RenderFullscreenQuad();
}

void PostFX::SSRPass()
{
    GLfloat proj[16]{}, inv[16]{}, mv[16]{};
    safe::GetFloatv(GL_PROJECTION_MATRIX, proj);
    safe::GetFloatv(GL_MODELVIEW_MATRIX, mv);
    InverseProjection(proj, inv);

    Target(ssr_fbo);
    ShaderProg *p = prog_ssr;
    Start(p);
    Bind(p, "uDepth", 0, scene_depth_tex);
    Bind(p, "uNormal", 1, gbuf_norm_tex);
    Bind(p, "uScene", 2, scene_color_tex);
    SetMatrix(p, "uProjInv", inv);
    SetMatrix(p, "uProj", proj);
    const GLint l = U(p, "uUp");
    if (l >= 0) safe::Uniform3f(l, mv[8], mv[9], mv[10]); // where the z axis of the map points
    Set(p, "uMaxDist", 768.0f);
    Set(p, "uThickness", 32.0f);
    Set(p, "uStrength", cv_grssrstrength.value / 100.0f);
    RenderFullscreenQuad();
}

void PostFX::VolFogPass()
{
    // The color of the fog, or a pale mist where that is black: black only makes things darker,
    // which distance fog (gr_fog) does already.
    unsigned int hexcolor = 0;
    sscanf(cv_grfogcolor.str, "%x", &hexcolor);
    if (!(hexcolor & 0xffffff))
        hexcolor = 0x4c5358;

    GLfloat proj[16]{}, inv[16]{};
    safe::GetFloatv(GL_PROJECTION_MATRIX, proj);
    InverseProjection(proj, inv);

    Target(volfog_fbo);
    ShaderProg *p = prog_vol_fog;
    Start(p);
    Bind(p, "uDepth", 0, scene_depth_tex);
    SetMatrix(p, "uProjInv", inv);
    const GLint l = U(p, "uFogColor");
    if (l >= 0)
        safe::Uniform3f(l, ((hexcolor >> 16) & 0xFF) / 255.0f, ((hexcolor >> 8) & 0xFF) / 255.0f, (hexcolor & 0xFF) / 255.0f);
    // at the standard 100, half of what is 900 units away is mist
    Set(p, "uFogDensity", cv_grfogdensity.value * 0.0000077f);
    RenderFullscreenQuad();
}

bool PostFX::GodRaysPass()
{
    // The direction of the sun, by compass and height.  X is east, Y north, Z up.
    const float az  = cv_grsunazimuth.value  * (3.14159265f / 180.0f);
    const float alt = cv_grsunaltitude.value * (3.14159265f / 180.0f);
    const float w[3] = {cosf(alt) * sinf(az), cosf(alt) * cosf(az), sinf(alt)};

    GLfloat mv[16]{}, proj[16]{};
    safe::GetFloatv(GL_MODELVIEW_MATRIX,  mv);
    safe::GetFloatv(GL_PROJECTION_MATRIX, proj);
    const float ex = mv[0]*w[0] + mv[4]*w[1] + mv[8]*w[2];
    const float ey = mv[1]*w[0] + mv[5]*w[1] + mv[9]*w[2];
    const float ez = mv[2]*w[0] + mv[6]*w[1] + mv[10]*w[2];
    const float ahead = -ez; // 1: straight ahead, below 0: behind us
    if (ahead <= 0.02f)
        return false;

    Target(godrays_fbo, 2);
    ShaderProg *p = prog_godrays;
    Start(p);
    Bind(p, "uScene", 0, scene_color_tex);
    Bind(p, "uDepth", 1, scene_depth_tex);
    Set(p, "uLightPos", proj[0] * ex / ahead * 0.5f + 0.5f, proj[5] * ey / ahead * 0.5f + 0.5f);
    // they fade while we turn away from the sun
    Set(p, "uStrength", cv_grgodraysstrength.Get().Float() * min(1.0f, ahead * 3.0f));
    RenderFullscreenQuad();
    return true;
}

void PostFX::BloomPass(GLuint src)
{
    // what is bright, at half size -> bloom_tex[0]
    Target(bloom_fbo[0], 2);
    ShaderProg *p = prog_brightpass;
    Start(p);
    Bind(p, "uScene", 0, src);
    Bind(p, "uLightAccum", 1, GBufferBound() ? GLuint(g_deferredRenderer->GetLightAccumTex()) : s_null_fog_tex);
    Set(p, "uThreshold", cv_grbloomthreshold.Get().Float());
    Set(p, "uStrength", cv_grbloomstrength.Get().Float());
    RenderFullscreenQuad();

    // spread out, wider each time
    for (int i = 0; i < 3; i++)
    {
        const float step = float(1 << i);
        Target(bloom_fbo[1], 2);
        Start(prog_blur_h);
        Bind(prog_blur_h, "uBloom", 0, bloom_tex[0]);
        Set(prog_blur_h, "uDir", 2 * step / view_w, 0.0f);
        RenderFullscreenQuad();

        Target(bloom_fbo[0], 2);
        Start(prog_blur_v);
        Bind(prog_blur_v, "uBloom", 0, bloom_tex[1]);
        Set(prog_blur_v, "uDir", 0.0f, 2 * step / view_h);
        RenderFullscreenQuad();
    }
}

void PostFX::FXAAPass()
{
    Target(0);
    Start(prog_fxaa);
    Bind(prog_fxaa, "uScene", 0, ldr_tex);
    Set(prog_fxaa, "uTexelSize", 1.0f / view_w, 1.0f / view_h);
    RenderFullscreenQuad();
}

void PostFX::ApplyEffects()
{
    // Save the GL state that the passes change.
    GLint viewport[4]{};
    safe::GetIntegerv(GL_VIEWPORT, viewport);
    safe::PushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT);
    safe::Disable(GL_DEPTH_TEST);
    safe::Disable(GL_CULL_FACE);
    safe::Disable(GL_ALPHA_TEST);
    safe::Disable(GL_BLEND);
    safe::Disable(GL_FOG);

    GLuint src = scene_color_tex;
    if (cv_grssao.value && ssao_fbo && prog_ssao && prog_ssao_blur && prog_ssao_composite)
    {
        SSAOPass();
        src = ssao_tex;
    }

    const bool deferred = GBufferBound();
    const bool reflect = deferred && cv_grssr.value && ssr_fbo && prog_ssr;
    if (reflect)
        SSRPass();

    const bool mist = cv_grvolfog.value && volfog_fbo && prog_vol_fog;
    if (mist)
        VolFogPass();

    const bool rays = cv_grgodrays.value && godrays_fbo && prog_godrays && GodRaysPass();

    const bool bloom = cv_grbloom.value && prog_brightpass && prog_blur_h && prog_blur_v;
    if (bloom)
        BloomPass(src);

    // all of it together, on the screen or, if FXAA follows, in its buffer
    const bool fxaa = cv_grfxaa.value && ldr_fbo && prog_fxaa;
    if (prog_composite)
    {
        const GLuint none = s_null_fog_tex;
        ShaderProg *p = prog_composite;
        Target(fxaa ? ldr_fbo : 0);
        Start(p);
        Bind(p, "uScene", 0, src);
        Bind(p, "uBloom", 1, bloom ? bloom_tex[0] : none);
        Bind(p, "uLightAccum", 2, deferred ? GLuint(g_deferredRenderer->GetLightAccumTex()) : none);
        Bind(p, "uSSR", 3, reflect ? ssr_tex : none);
        Bind(p, "uVolFog", 4, mist ? volfog_tex : none);
        Bind(p, "uGodRays", 5, rays ? godrays_tex : none);
        Bind(p, "uDepth", 6, scene_depth_tex);
        RenderFullscreenQuad();
        if (fxaa)
            FXAAPass();
    }
    else
    {
        // no shaders: at least show the scene
        safe::BindFramebuffer(GL_READ_FRAMEBUFFER, scene_fbo);
        safe::BindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        safe::BlitFramebuffer(view_x, view_y, view_x + view_w, view_y + view_h, view_x, view_y, view_x + view_w,
                          view_y + view_h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }

    ShaderProg::DisableShaders();
    for (int i = 6; i >= 0; i--)
    {
        safe::ActiveTexture(GL_TEXTURE0 + i);
        safe::BindTexture(GL_TEXTURE_2D, 0);
    }
    safe::BindFramebuffer(GL_FRAMEBUFFER, 0);
    safe::PopAttrib();
    safe::Viewport(viewport[0], viewport[1], viewport[2], viewport[3]);
}

void CopyFrame(GLuint texture, int width, int height)
{
    GLint samples = 0, fbo = 0;
    safe::GetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &fbo);
    safe::BindFramebuffer(GL_FRAMEBUFFER, 0);
    safe::GetIntegerv(GL_SAMPLES, &samples);
    safe::BindTexture(GL_TEXTURE_2D, texture);
    if (samples > 0)
    {
        GLuint to = 0;
        safe::TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        safe::GenFramebuffers(1, &to);
        safe::BindFramebuffer(GL_DRAW_FRAMEBUFFER, to);
        safe::FramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
        const GLboolean scissor = safe::IsEnabled(GL_SCISSOR_TEST);
        safe::Disable(GL_SCISSOR_TEST);
        safe::BlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        if (scissor)
            safe::Enable(GL_SCISSOR_TEST);
        safe::BindFramebuffer(GL_FRAMEBUFFER, 0);
        safe::DeleteFramebuffers(1, &to);
    }
    else
        safe::CopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, 0, 0, width, height, 0);
    safe::BindFramebuffer(GL_FRAMEBUFFER, fbo);
}

void DrawGammaPass(const float gamma[3])
{
    DrawStretchPass(gamma, 0, 0);
}

void DrawStretchPass(const float gamma[3], int width, int height)
{
    static SDL_GLContext made_for = NULL;
    static GLuint program = 0, texture = 0;
    static GLint inverse = -1;

    if (made_for != SDL_GL_GetCurrentContext())
    {
        // a new context, the old objects went with the old one
        made_for = SDL_GL_GetCurrentContext();
        const char *vertex = "#version 120\n"
            "void main() { gl_TexCoord[0] = gl_MultiTexCoord0; gl_Position = gl_Vertex; }\n";
        const char *fragment = "#version 120\n"
            "uniform sampler2D frame; uniform vec3 inverse_gamma;\n"
            "void main() { gl_FragColor = vec4(pow(texture2D(frame, gl_TexCoord[0].st).rgb,"
            " inverse_gamma), 1.0); }\n";
        program = safe::CreateProgram();
        const GLenum types[2] = {GL_VERTEX_SHADER, GL_FRAGMENT_SHADER};
        const char *sources[2] = {vertex, fragment};
        for (int i = 0; i < 2; i++)
        {
            GLuint shader = safe::CreateShader(types[i]);
            safe::ShaderSource(shader, 1, &sources[i], NULL);
            safe::CompileShader(shader);
            safe::AttachShader(program, shader);
            safe::DeleteShader(shader);
        }
        safe::LinkProgram(program);
        inverse = safe::GetUniformLocation(program, "inverse_gamma");
        safe::GenTextures(1, &texture);
    }

    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(SDL_GL_GetCurrentWindow(), &w, &h);
    h -= I_RowsOffScreen(SDL_GL_GetCurrentWindow());
    const bool stretch = width > 0 && height > 0 && (width != w || height != h);
    if (!stretch)
    {
        width = w;
        height = h;
    }

    GLint old_program = 0, old_unit = 0, old_texture = 0, viewport[4]{};
    safe::GetIntegerv(GL_CURRENT_PROGRAM, &old_program);
    safe::GetIntegerv(GL_ACTIVE_TEXTURE, &old_unit);
    safe::GetIntegerv(GL_VIEWPORT, viewport);
    safe::ActiveTexture(GL_TEXTURE0);
    safe::GetIntegerv(GL_TEXTURE_BINDING_2D, &old_texture);
    safe::PushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT);
    safe::Disable(GL_DEPTH_TEST);
    safe::Disable(GL_CULL_FACE);
    safe::Disable(GL_ALPHA_TEST);
    safe::Disable(GL_BLEND);
    safe::Disable(GL_SCISSOR_TEST);
    safe::Disable(GL_STENCIL_TEST);

    safe::BindFramebuffer(GL_FRAMEBUFFER, 0);
    safe::BindTexture(GL_TEXTURE_2D, texture);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, stretch ? GL_LINEAR : GL_NEAREST);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, stretch ? GL_LINEAR : GL_NEAREST);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    CopyFrame(texture, width, height);

    if (stretch)
    {
        GLfloat old_clear[4]{};
        safe::GetFloatv(GL_COLOR_CLEAR_VALUE, old_clear);
        safe::ClearColor(0, 0, 0, 1);
        safe::Clear(GL_COLOR_BUFFER_BIT);
        safe::ClearColor(old_clear[0], old_clear[1], old_clear[2], old_clear[3]);
    }
    const float scale = std::min(float(w) / width, float(h) / height);
    const int across = int(width * scale + 0.5f), down = int(height * scale + 0.5f);
    safe::Viewport((w - across) / 2, (h - down) / 2, across, down);

    safe::UseProgram(program);
    safe::Uniform3f(inverse, 1.0f / gamma[0], 1.0f / gamma[1], 1.0f / gamma[2]);
    safe::Begin(GL_QUADS);
    safe::TexCoord2f(0, 0); safe::Vertex2f(-1, -1);
    safe::TexCoord2f(1, 0); safe::Vertex2f(1, -1);
    safe::TexCoord2f(1, 1); safe::Vertex2f(1, 1);
    safe::TexCoord2f(0, 1); safe::Vertex2f(-1, 1);
    safe::End();

    safe::UseProgram(old_program);
    safe::BindTexture(GL_TEXTURE_2D, old_texture);
    safe::ActiveTexture(old_unit);
    safe::Viewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    safe::PopAttrib();
}
