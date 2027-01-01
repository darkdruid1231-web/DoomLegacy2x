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
/// \brief Monsters, items and weapons that look solid: a shape is made up for each flat picture.
///
/// The normals follow Sprite Fusion's sprite-normals by Hugo Duprez, Copyright (c) 2026, MIT license
/// (https://github.com/Hugo-Dz/spritefusion-sprite-normals): a rounded rim from the distance to the
/// outline, and bright places higher than dark ones.  The thickness is made here: the outline is blown up
/// like a balloon.  With it a monster can be turned a little, see find() below.

#include "safe/gl.h"
#include <algorithm>
#include <cmath>
#include <string>

#include <GL/glew.h>

#include "console.h"
#include "cvars.h"
#include "doomdef.h"

#include "hardware/hw_solid.h"
#include "hardware/oglshaders.h"

namespace solid
{

typedef std::vector<float> field_t;

static const int PAD = 8; // the filters see nothing around the picture

static field_t Blur(const field_t &in, int w, int h, float sigma)
{
    const int r = int(std::ceil(3 * sigma));
    std::vector<float> k(2 * r + 1);
    float all = 0;
    for (int i = -r; i <= r; i++)
        all += k[i + r] = std::exp(-0.5f * i * i / (sigma * sigma));
    field_t mid(in.size()), out(in.size());
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            for (int i = std::max(-r, -x); i <= std::min(r, w - 1 - x); i++)
                mid[y * w + x] += k[i + r] / all * in[y * w + x + i];
    for (int y = 0; y < h; y++)
        for (int i = std::max(-r, -y); i <= std::min(r, h - 1 - y); i++)
            for (int x = 0; x < w; x++)
                out[y * w + x] += k[i + r] / all * mid[(y + i) * w + x];
    return out;
}

/// Blurs only what is inside the outline.
static field_t BlurInside(const field_t &in, const field_t &inside, int w, int h, float sigma)
{
    field_t v(in);
    for (size_t i = 0; i < v.size(); i++)
        v[i] *= inside[i];
    v = Blur(v, w, h, sigma);
    const field_t n = Blur(inside, w, h, sigma);
    for (size_t i = 0; i < v.size(); i++)
        v[i] /= std::max(n[i], 1e-6f);
    return v;
}

/// Distance to the nearest texel outside, up to a few times REACH: farther in it hardly matters.
static field_t Inset(const field_t &inside, int w, int h)
{
    const int DEEP = 24;
    field_t across(inside.size()), out(inside.size());
    for (int y = 0; y < h; y++)
        for (int pass = 0; pass < 2; pass++)
            for (int i = 0, d = DEEP; i < w; i++)
            {
                const int at = y * w + (pass ? w - 1 - i : i);
                d = inside[at] > 0 ? std::min(d + 1, DEEP) : 0;
                across[at] = pass ? std::min(across[at], float(d)) : d;
            }
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
        {
            if (inside[y * w + x] <= 0)
                continue;
            float best = DEEP * DEEP;
            for (int i = std::max(-DEEP, -y); i <= std::min(DEEP, h - 1 - y); i++)
            {
                const float a = across[(y + i) * w + x];
                best = std::min(best, a * a + i * i);
            }
            out[y * w + x] = std::sqrt(best);
        }
    return out;
}

/// As bright as the eye finds it (the L of Oklab).
static float Lightness(const unsigned char *p)
{
    float c[3]{};
    for (int i = 0; i < 3; i++)
        c[i] = std::pow(p[i] / 255.0f, 2.2f);
    const float l = std::cbrt(0.4122f * c[0] + 0.5363f * c[1] + 0.0514f * c[2]);
    const float m = std::cbrt(0.2119f * c[0] + 0.6807f * c[1] + 0.1074f * c[2]);
    const float s = std::cbrt(0.0883f * c[0] + 0.2817f * c[1] + 0.6300f * c[2]);
    return 0.2105f * l + 0.7936f * m - 0.0041f * s;
}

shape_t MakeShape(const unsigned char *rgba, int width, int height, bool held)
{
    const int w = width + 2 * PAD, h = height + 2 * PAD;
    const size_t area = size_t(w) * h;
    field_t inside(area), light(area);
    for (int y = 0; y < height + (held ? PAD : 0); y++)
        for (int x = 0; x < width; x++)
        {
            const unsigned char *p = rgba + 4 * (std::min(y, height - 1) * width + x);
            if (p[3] < 128)
                continue;
            inside[(y + PAD) * w + x + PAD] = 1;
            light[(y + PAD) * w + x + PAD] = Lightness(p) - 0.5f;
        }

    // the normals
    const float REACH = 4;
    field_t bump = Inset(inside, w, h);
    for (float &b : bump)
        b = 1.15f * REACH * std::log1p(std::max(b - 0.5f, 0.0f) / REACH);
    bump = Blur(bump, w, h, 1.15f);
    const field_t fine = BlurInside(light, inside, w, h, 0.6f), broad = BlurInside(light, inside, w, h, 1.2f);
    for (size_t i = 0; i < bump.size(); i++)
        bump[i] += 6 * (0.7f * fine[i] + 0.3f * broad[i]);

    // The thickness: a skin over the outline with air below it, whose height squared is a Poisson equation.
    // Of a strip it makes a tube, of a disc a ball.  Dark lines hold it down, so limbs part from the body.
    const field_t around = BlurInside(light, inside, w, h, 3);
    field_t air(area), hold(area);
    for (size_t i = 0; i < hold.size(); i++)
        hold[i] = 4 + 0.35f * std::min(std::max(4 * (around[i] - fine[i]) - 0.1f, 0.0f), 1.0f);
    const int rounds = 20 + std::max(w, h);
    const float relax = 2 / (1 + 3.1416f / std::min(w, h));
    for (int n = 0; n < rounds; n++)
        for (int y = 1; y < h - 1; y++)
            for (int x = 1; x < w - 1; x++)
            {
                const int i = y * w + x;
                if (inside[i] > 0)
                    air[i] += relax * ((air[i - 1] + air[i + 1] + air[i - w] + air[i + w] + 1) / hold[i] - air[i]);
            }

    shape_t s;
    s.width = width;
    s.height = height;
    for (float &a : air)
        s.depth = std::max(s.depth, a = std::sqrt(2 * std::max(a, 0.0f)));
    s.rgba.resize(size_t(4) * width * height);
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++)
        {
            const int i = (y + PAD) * w + x + PAD;
            const float *b = &bump[i];
            float n[2] = {0, 0};
            if (inside[i] > 0)
            {
                n[0] = -1.5f / 8 * (b[1 - w] + 2 * b[1] + b[1 + w] - b[-1 - w] - 2 * b[-1] - b[-1 + w]);
                n[1] = 1.5f / 8 * (b[w - 1] + 2 * b[w] + b[w + 1] - b[-w - 1] - 2 * b[-w] - b[-w + 1]);
            }
            const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + 1);
            unsigned char *o = &s.rgba[4 * (y * width + x)];
            o[0] = (unsigned char)(127.5f + 127.5f * n[0] / len);
            o[1] = (unsigned char)(127.5f + 127.5f * n[1] / len);
            o[2] = s.depth > 0 ? (unsigned char)(255 * air[i] / s.depth) : 0;
            o[3] = 255;
        }
    return s;
}

std::vector<unsigned char> ReadTexture(unsigned tex, int &w, int &h, int largest)
{
    safe::ActiveTexture(GL_TEXTURE0);
    safe::BindTexture(GL_TEXTURE_2D, tex);
    // The size of the original is enough, also for a texture that was redrawn or comes from a pack.
    GLint level = 0;
    for (;; level++)
    {
        w = h = 0;
        safe::GetTexLevelParameteriv(GL_TEXTURE_2D, level, GL_TEXTURE_WIDTH, &w);
        safe::GetTexLevelParameteriv(GL_TEXTURE_2D, level, GL_TEXTURE_HEIGHT, &h);
        if (w <= 0 || h <= 0)
            return std::vector<unsigned char>();
        if (std::max(w, h) <= largest)
            break;
    }
    std::vector<unsigned char> v(size_t(4) * w * h);
    GLint pack = 0;
    safe::GetIntegerv(GL_PACK_ALIGNMENT, &pack);
    safe::PixelStorei(GL_PACK_ALIGNMENT, 1);
    safe::GetTexImage(GL_TEXTURE_2D, level, GL_RGBA, GL_UNSIGNED_BYTE, v.data());
    safe::PixelStorei(GL_PACK_ALIGNMENT, pack);
    return v;
}

unsigned MakeTexture(unsigned tex, bool held, float &depth)
{
    int w = 0, h = 0;
    const std::vector<unsigned char> v = ReadTexture(tex, w, h);
    if (v.empty())
        return 0;
    GLint unpack = 0;
    safe::GetIntegerv(GL_UNPACK_ALIGNMENT, &unpack);
    safe::PixelStorei(GL_UNPACK_ALIGNMENT, 1);
    const shape_t s = MakeShape(v.data(), w, h, held);
    depth = s.depth;

    GLuint t = 0;
    safe::GenTextures(1, &t);
    safe::BindTexture(GL_TEXTURE_2D, t);
    safe::TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, s.rgba.data());
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    safe::GenerateMipmap(GL_TEXTURE_2D);
    safe::PixelStorei(GL_UNPACK_ALIGNMENT, unpack);
    safe::BindTexture(GL_TEXTURE_2D, tex);
    return t;
}

static const char *vert_src =
    "#version 330 compatibility\n"
    "uniform int uHeld;\n"
    "out vec3 v_eye;\n"
    "out vec4 v_color;\n"
    "out vec3 v_uv;\n"
    "void main() {\n"
    "    gl_Position = ftransform();\n" // the same depth as without a shader
    "    v_eye = (gl_ModelViewMatrix * gl_Vertex).xyz;\n"
    // a weapon is drawn flat on the screen: about here it would be in the hands
    "    if (uHeld != 0) v_eye = vec3(gl_Position.xy / gl_Position.w * vec2(24.0, 14.0), -24.0);\n"
    "    v_color = gl_Color;\n"
    "    v_uv = gl_MultiTexCoord0.xyz;\n"
    "}\n";

static const char *frag_src =
    "#version 330 compatibility\n"
    "layout(location=0) out vec4 fragColor;\n"
    "layout(location=1) out vec4 gNormal;\n"
    "layout(location=2) out vec4 gAlbedo;\n"
    "uniform sampler2D tex0;\n"
    "uniform sampler2D uShape;\n"
    "uniform float uFog;\n"
    "uniform float uDepth;\n"
    "uniform vec3 uUp;\n"
    "uniform int uCount;\n"
    "uniform vec4 uAt[12];\n"
    "uniform vec4 uColor[12];\n"
    "in vec3 v_eye;\n"
    "in vec4 v_color;\n"
    "in vec3 v_uv;\n"
    // The picture shows a monster from one of eight sides.  Seen from between two of them it is turned:
    // what stands out moves to one side.  This looks for the point that is in front here.
    "vec2 find(vec2 uv, float turn) {\n"
    "    float most = uDepth * turn / float(textureSize(uShape, 0).x);\n" // as far as a point can move
    "    float last = 1.0;\n"
    "    for (int i = 0; i <= 10; i++) {\n"
    "        float z = 1.0 - float(i) / 5.0;\n" // from the front to the back, which is like the front
    "        if (textureLod(uShape, vec2(uv.x - z * most, uv.y), 0.0).b >= abs(z) - 0.02) {\n"
    "            float near = last, hit = z;\n"
    "            for (int k = 0; k < 4 && i > 0; k++) {\n"
    "                z = 0.5 * (near + hit);\n"
    "                if (textureLod(uShape, vec2(uv.x - z * most, uv.y), 0.0).b >= abs(z) - 0.02) hit = z; else near = z;\n"
    "            }\n"
    "            return vec2(uv.x - hit * most, uv.y);\n"
    "        }\n"
    "        last = z;\n"
    "    }\n"
    "    return uv;\n"
    "}\n"
    "void main() {\n"
    "    float side = dFdx(v_uv.x) < 0.0 ? -1.0 : 1.0;\n" // a mirrored picture
    "    bool shines = v_uv.z > 5.0;\n"
    "    float turn = shines ? 0.0 : v_uv.z * side;\n"
    "    vec2 dx = dFdx(v_uv.xy), dy = dFdy(v_uv.xy);\n"
    "    vec2 uv = turn != 0.0 ? find(v_uv.xy, turn) : v_uv.xy;\n"
    "    vec4 texel = textureGrad(tex0, uv, dx, dy);\n"
    "    vec3 n;\n"
    "    n.xy = textureGrad(uShape, uv, dx, dy).rg * 2.0 - 1.0;\n"
    "    n.z = sqrt(max(1.0 - dot(n.xy, n.xy), 0.0));\n"
    "    n.xz = vec2(n.x + turn * n.z, n.z - turn * n.x);\n"
    "    n.x *= side;\n"
    "    vec3 right = vec3(1.0, 0.0, 0.0);\n"
    "    n = normalize(n.x * right + n.y * uUp + n.z * cross(right, uUp));\n"
    "    vec3 light = v_color.rgb, lamps = vec3(0.0), shine = vec3(0.0);\n"
    "    if (!shines) {\n"
    // What a thing is made of shows in its color: gray is metal and red is wet, brown is dull.
    "        float most = max(max(texel.r, texel.g), texel.b), least = min(min(texel.r, texel.g), texel.b);\n"
    "        float gray = 1.0 - smoothstep(0.1, 0.35, (most - least) / max(most, 0.02));\n"
    "        float wet = smoothstep(0.55, 0.8, (texel.r - max(texel.g, texel.b)) / max(texel.r, 0.02));\n"
    "        float gloss = (0.12 + 0.88 * gray + 0.5 * wet) * smoothstep(0.05, 0.5, most);\n"
    "        vec3 eye = normalize(-v_eye);\n"
    "        float edge = 1.0 - smoothstep(0.1, 0.75, textureGrad(uShape, uv, dx, dy).b);\n" // thin: at the outline
    "        vec2 out2 = n.xy / max(length(n.xy), 0.05);\n"
    // The light of a room comes from above, a little from behind the player.  What faces the player stays
    // as bright as it was.
    "        vec3 key = 0.6 * uUp + 0.8 * cross(right, uUp);\n"
    "        light *= 1.0 + 1.0 * (dot(n, key) - 0.8);\n"
    "        shine = v_color.rgb * 0.35 * gloss * pow(max(dot(n, normalize(key + eye)), 0.0), 40.0);\n"
    "        for (int i = 0; i < uCount; i++) {\n"
    "            vec3 d = uAt[i].xyz - v_eye;\n"
    "            float far = length(d);\n"
    "            float near = max(1.0 - far / uAt[i].w, 0.0);\n"
    "            d /= max(far, 1.0);\n"
    "            lamps += uColor[i].rgb * near * max(dot(n, d) + 0.15, 0.0) / 1.15;\n"
    "            shine += uColor[i].rgb * near * 0.6 * gloss * pow(max(dot(n, normalize(d + eye)), 0.0), 24.0);\n"
    // a lamp behind it shines past its edge
    "            shine += uColor[i].rgb * 0.9 * sqrt(near) * edge * max(dot(out2, d.xy) + 0.25, 0.0) * smoothstep(0.0, 0.7, -dot(d, eye));\n"
    "        }\n"
    "    }\n"
    // a blue lamp would not show on brown skin, so some of its light is reflected as it is
    "    float gray = dot(texel.rgb, vec3(0.3, 0.59, 0.11));\n"
    "    vec4 c = vec4(texel.rgb * light + mix(texel.rgb, vec3(gray), 0.4) * lamps + shine, texel.a * v_color.a);\n"
    "    gNormal = vec4(n * 0.5 + 0.5, 1.0);\n"
    "    gAlbedo = vec4(shines ? texel.rgb : vec3(0.0), 1.0);\n"
    // black for the light pass, which must not light it again
    "    float f = clamp(exp(-gl_Fog.density * uFog * abs(v_eye.z)), 0.0, 1.0);\n"
    "    fragColor = vec4(mix(gl_Fog.color.rgb, c.rgb, f), c.a);\n"
    "}\n";

static ShaderProg *prog;
static bool tried = false;
static struct
{
    GLint fog, depth, up, count, at, color, held;
} loc;

void ForgetGL()
{
    delete prog;
    prog = NULL;
    tried = false;
}

bool Use(unsigned shape, float depth, const light_t &light, bool held)
{
    if (!tried)
    {
        tried = true;
        if (!GLEW_VERSION_3_3)
            return false;
        Shader *v = new Shader("solid_vert", vert_src, true), *f = new Shader("solid_frag", frag_src, false);
        if (!v->IsReady() || !f->IsReady())
            return false;
        prog = new ShaderProg("solid");
        prog->AttachShader(v);
        prog->AttachShader(f);
        prog->Link();
        prog->Use();
        const GLuint id = prog->GetID();
        safe::Uniform1i(safe::GetUniformLocation(id, "tex0"), 0);
        safe::Uniform1i(safe::GetUniformLocation(id, "uShape"), 1);
        loc.fog = safe::GetUniformLocation(id, "uFog");
        loc.depth = safe::GetUniformLocation(id, "uDepth");
        loc.up = safe::GetUniformLocation(id, "uUp");
        loc.count = safe::GetUniformLocation(id, "uCount");
        loc.at = safe::GetUniformLocation(id, "uAt");
        loc.color = safe::GetUniformLocation(id, "uColor");
        loc.held = safe::GetUniformLocation(id, "uHeld");
    }
    if (!prog)
        return false;
    prog->Use();
    safe::ActiveTexture(GL_TEXTURE0 + 1);
    safe::BindTexture(GL_TEXTURE_2D, shape);
    safe::ActiveTexture(GL_TEXTURE0);
    safe::Uniform1f(loc.fog, !held && safe::IsEnabled(GL_FOG) ? 1.0f : 0.0f);
    safe::Uniform1f(loc.depth, depth);
    safe::Uniform3fv(loc.up, 1, light.up);
    safe::Uniform1i(loc.held, held);
    safe::Uniform1i(loc.count, light.count);
    if (light.count)
    {
        safe::Uniform4fv(loc.at, light.count, light.at[0]);
        safe::Uniform4fv(loc.color, light.count, light.color[0]);
    }
    return true;
}

} // namespace solid
