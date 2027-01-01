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
/// \file
/// \brief Items as models of small blocks, made from their pictures.
///
/// There is one picture of an item and it always faces the player.  Its model stands still on the map, so
/// one can walk around it.  From the front it looks like the picture.

#include "safe/gl.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <map>

#include <GL/glew.h>

#include "hardware/hw_block.h"
#include "hardware/oglshaders.h"

namespace block
{

kind_t KindOf(const char *sprite)
{
    static const char *const thin[] = {"BKEY", "RKEY", "YKEY"};
    static const char *const barrels[] = {"BAR1", "BARL"}; // Doom; Heretic and Hexen
    for (const char *n : barrels)
        if (!strncmp(sprite, n, 4))
            return BARREL;
    for (const char *n : thin)
        if (!strncmp(sprite, n, 4))
            return THIN;
    static const char *const names[] = {
        // Doom: bonuses, spheres, rocket, columns, candles, lamps
        "BON1", "BON2", "SOUL", "MEGA", "PINV", "PINS", "ROCK", "COL1", "COL2", "COL3", "COL4", "ELEC",
        // Heretic and Hexen: flasks, spheres, pods, pillars and vases
        "PTN1", "PTN2", "INVU", "INVS", "EGGC", "PWBK", "BRPL", "SMPL", "VASE", "BARR", "POT1", "POT2", "POT3"};
    for (const char *n : names)
        if (!strncmp(sprite, n, 4))
            return ROUND;
    return SLAB;
}

std::vector<vert_t> MakeModel(const unsigned char *rgba, int w, int h, kind_t kind)
{
    std::vector<unsigned char> side, top; // of a barrel
    const bool round = kind == ROUND || kind == BARREL;
    if (kind == BARREL && h >= 12)
    {
        // The rim is an oval in the first rows, and the lower edge has the same curve.  Only what is between
        // them is the side.  What is in the oval lies flat on top.
        const int oval = std::max(2, h / 7), cut = oval / 2;
        auto take = [&](std::vector<unsigned char> &to, int x, int y, int step) {
            // the corners of the picture are empty: the nearest texel towards the middle
            while (!rgba[4 * (y * w + x) + 3] && y != h / 2)
                y += step;
            to.insert(to.end(), &rgba[4 * (y * w + x)], &rgba[4 * (y * w + x)] + 4);
        };
        for (int y = 0; y < h - cut; y++)
            for (int x = 0; x < w; x++)
                take(side, x, oval + y * (h - oval) / (h - cut), y < h / 2 ? 1 : -1);
        for (int y = 0; y <= oval; y++)
            for (int x = 0; x < w; x++)
                take(top, x, y, 1);
        rgba = side.data();
        h -= cut;
    }
    std::vector<vert_t> out;
    auto full = [&](int x, int y) { return x >= 0 && y >= 0 && x < w && y < h && rgba[4 * (y * w + x) + 3] > 127; };
    int left = w, right = -1;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (full(x, y))
            {
                left = std::min(left, x);
                right = std::max(right, x);
            }
    if (right < 0)
        return out;

    const float middle = (left + right + 1) / 2.0f;
    int deep = std::max(2, std::min(8, int(0.28f * std::min(w, h) + 0.5f)));
    if (kind == THIN)
        deep = 1;
    else if (round)
        deep = (right - left + 2) / 2;
    // whether there is a block at x, z (from -deep to deep - 1, to the front) and y (down)
    auto block = [&](int x, int z, int y) {
        if (z < -deep || z >= deep || y < 0 || y >= h)
            return false;
        if (round)
        {
            const float dx = x + 0.5f - middle, dz = z + 0.5f, r = std::sqrt(dx * dx + dz * dz);
            return full(int(std::floor(dx < 0 ? middle - r : middle + r)), y);
        }
        if (!full(x, y))
            return false;
        // the edges in front and behind are a little lower
        const bool edge = !full(x - 1, y) || !full(x + 1, y) || !full(x, y - 1) || !full(x, y + 1);
        return !edge || deep < 2 || (z >= 1 - deep && z < deep - 1);
    };
    static const int dirs[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}; // x, z, y
    // counterclockwise from outside, as right, front, up
    static const int corners[6][4][3] = {{{1, 0, 0}, {1, 0, 1}, {1, 1, 1}, {1, 1, 0}}, {{0, 1, 0}, {0, 1, 1}, {0, 0, 1}, {0, 0, 0}},
                                         {{0, 1, 0}, {1, 1, 0}, {1, 1, 1}, {0, 1, 1}}, {{1, 0, 0}, {0, 0, 0}, {0, 0, 1}, {1, 0, 1}},
                                         {{0, 1, 0}, {0, 0, 0}, {1, 0, 0}, {1, 1, 0}}, {{0, 0, 1}, {0, 1, 1}, {1, 1, 1}, {1, 0, 1}}};
    for (int y = 0; y < h; y++)
        for (int x = left; x <= right; x++)
            for (int z = -deep; z < deep; z++)
            {
                if (!block(x, z, y))
                    continue;
                const unsigned char *c = &rgba[4 * (y * w + x)];
                if (!full(x, y)) // the picture has a hole there: from as far to the side as this is from the middle
                {
                    const float dx = x + 0.5f - middle, dz = z + 0.5f, r = std::sqrt(dx * dx + dz * dz);
                    c = &rgba[4 * (y * w + int(std::floor(dx < 0 ? middle - r : middle + r)))];
                }
                for (int d = 0; d < 6; d++)
                {
                    if (block(x + dirs[d][0], z + dirs[d][1], y + dirs[d][2]))
                        continue;
                    const unsigned char *paint = c;
                    if (dirs[d][2] < 0 && !y && !top.empty())
                    {
                        const int rows = int(top.size() / (4 * w));
                        paint = &top[4 * (std::min(rows - 1, (z + deep) * rows / (2 * deep)) * w + x)];
                    }
                    float n[3] = {float(dirs[d][0]), float(dirs[d][1]), float(-dirs[d][2])};
                    if (round && !dirs[d][2])
                    {
                        const float dx = x + 0.5f - middle, dz = z + 0.5f, r = std::sqrt(dx * dx + dz * dz);
                        n[0] = dx / r;
                        n[1] = dz / r;
                    }
                    for (const auto &k : corners[d])
                    {
                        vert_t v;
                        v.at[0] = x + k[0] - w / 2.0f;
                        v.at[1] = z + k[1];
                        v.at[2] = h - 1 - y + k[2];
                        memcpy(v.color, paint, 3);
                        v.color[3] = 255;
                        for (int i = 0; i < 3; i++)
                            v.normal[i] = (signed char)(127 * n[i]);
                        v.normal[3] = 0;
                        out.push_back(v);
                    }
                }
            }
    return out;
}

static const char *vert_src =
    "#version 330 compatibility\n"
    "out vec3 v_eye;\n"
    "out vec3 v_normal;\n"
    "out vec4 v_color;\n"
    "void main() {\n"
    "    v_eye = (gl_ModelViewMatrix * gl_Vertex).xyz;\n"
    "    v_normal = mat3(gl_ModelViewMatrix) * gl_Normal;\n"
    "    v_color = gl_Color;\n"
    "    gl_Position = ftransform();\n"
    "}\n";

static const char *frag_src =
    "#version 330 compatibility\n"
    "layout(location=0) out vec4 fragColor;\n"
    "layout(location=1) out vec4 gNormal;\n"
    "layout(location=2) out vec4 gAlbedo;\n"
    "uniform float uFog;\n"
    "uniform float uBright;\n" // of the room, less than 0 if it shines
    "uniform vec3 uUp;\n"
    "uniform int uCount;\n"
    "uniform vec4 uAt[12];\n"
    "uniform vec4 uColor[12];\n"
    "in vec3 v_eye;\n"
    "in vec3 v_normal;\n"
    "in vec4 v_color;\n"
    "void main() {\n"
    "    vec3 n = normalize(v_normal), light = vec3(1.0);\n"
    "    if (uBright >= 0.0) {\n" // the same light as on the sprites, see hw_solid.cpp
    "        vec3 key = 0.6 * uUp + 0.8 * cross(vec3(1.0, 0.0, 0.0), uUp);\n"
    "        light *= uBright * (1.0 + 0.6 * (dot(n, key) - 0.8));\n"
    "        for (int i = 0; i < uCount; i++) {\n"
    "            vec3 d = uAt[i].xyz - v_eye;\n"
    "            float dist = length(d);\n"
    "            light += uColor[i].rgb * max(1.0 - dist / uAt[i].w, 0.0) * max(dot(n, d / max(dist, 1.0)) + 0.15, 0.0) / 1.15;\n"
    "        }\n"
    "    }\n"
    "    gNormal = vec4(n * 0.5 + 0.5, 1.0);\n"
    "    gAlbedo = vec4(uBright < 0.0 ? v_color.rgb : vec3(0.0), 1.0);\n" // the lamps are in already
    "    float f = clamp(exp(-gl_Fog.density * uFog * abs(v_eye.z)), 0.0, 1.0);\n"
    "    fragColor = vec4(mix(gl_Fog.color.rgb, v_color.rgb * light, f), 1.0);\n"
    "}\n";

struct model_t
{
    GLuint buffer = 0;
    GLsizei count = 0;
    int width = 0;
};

static std::map<unsigned, model_t> models;
static ShaderProg *prog;
static bool tried = false;
static struct
{
    GLint fog, bright, up, count, at, color;
} loc;

void Forget(unsigned tex)
{
    if (!models.count(tex))
        return;
    if (models.at(tex).buffer)
        safe::DeleteBuffers(1, &models.at(tex).buffer);
    models.erase(tex);
}

void ForgetGL()
{
    while (!models.empty())
    {
        unsigned first = 0;
        for (const auto &kv : models)
        {
            first = kv.first;
            break;
        }
        Forget(first);
    }
    delete prog;
    prog = NULL;
    tried = false;
}

static bool Ready()
{
    if (tried)
        return prog;
    tried = true;
    if (!GLEW_VERSION_3_3)
        return false;
    Shader *v = new Shader("block_vert", vert_src, true), *f = new Shader("block_frag", frag_src, false);
    if (!v->IsReady() || !f->IsReady())
        return false;
    prog = new ShaderProg("block");
    prog->AttachShader(v);
    prog->AttachShader(f);
    prog->Link();
    const GLuint id = prog->GetID();
    loc.fog = safe::GetUniformLocation(id, "uFog");
    loc.bright = safe::GetUniformLocation(id, "uBright");
    loc.up = safe::GetUniformLocation(id, "uUp");
    loc.count = safe::GetUniformLocation(id, "uCount");
    loc.at = safe::GetUniformLocation(id, "uAt");
    loc.color = safe::GetUniformLocation(id, "uColor");
    return true;
}

static model_t Make(unsigned tex, kind_t kind)
{
    model_t m;
    int height = 0;
    const std::vector<unsigned char> v = solid::ReadTexture(tex, m.width, height);
    if (v.empty())
        return m;
    const std::vector<vert_t> q = MakeModel(v.data(), m.width, height, kind);
    m.count = GLsizei(q.size());
    if (!m.count)
        return m;
    safe::GenBuffers(1, &m.buffer);
    safe::BindBuffer(GL_ARRAY_BUFFER, m.buffer);
    safe::BufferData(GL_ARRAY_BUFFER, q.size() * sizeof(vert_t), q.data(), GL_STATIC_DRAW);
    safe::BindBuffer(GL_ARRAY_BUFFER, 0);
    return m;
}

bool Draw(unsigned tex, kind_t kind, float width, float bright, const solid::light_t &light)
{
    if (!Ready())
        return false;
    if (!models.count(tex))
        models.insert({tex, Make(tex, kind)});
    const model_t &m = models.at(tex);
    if (!m.count)
        return false;

    prog->Use();
    safe::Uniform1f(loc.fog, safe::IsEnabled(GL_FOG) ? 1.0f : 0.0f);
    safe::Uniform1f(loc.bright, bright);
    safe::Uniform3fv(loc.up, 1, light.up);
    safe::Uniform1i(loc.count, light.count);
    if (light.count)
    {
        safe::Uniform4fv(loc.at, light.count, light.at[0]);
        safe::Uniform4fv(loc.color, light.count, light.color[0]);
    }
    safe::PushMatrix();
    safe::Scalef(width / m.width, width / m.width, width / m.width);
    safe::BindBuffer(GL_ARRAY_BUFFER, m.buffer);
    safe::EnableClientState(GL_VERTEX_ARRAY);
    safe::EnableClientState(GL_COLOR_ARRAY);
    safe::EnableClientState(GL_NORMAL_ARRAY);
    const char *const base = NULL;
    safe::VertexPointer(3, GL_FLOAT, sizeof(vert_t), base + offsetof(vert_t, at));
    safe::ColorPointer(4, GL_UNSIGNED_BYTE, sizeof(vert_t), base + offsetof(vert_t, color));
    safe::NormalPointer(GL_BYTE, sizeof(vert_t), base + offsetof(vert_t, normal));
    safe::DrawArrays(GL_QUADS, 0, m.count);
    safe::DisableClientState(GL_VERTEX_ARRAY);
    safe::DisableClientState(GL_COLOR_ARRAY);
    safe::DisableClientState(GL_NORMAL_ARRAY);
    safe::BindBuffer(GL_ARRAY_BUFFER, 0);
    safe::PopMatrix();
    return true;
}

} // namespace block
