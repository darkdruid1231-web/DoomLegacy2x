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
/// \brief Sharper textures up close: redrawn by the graphics chip when they are loaded.
///
/// The work is done once for each texture, so a frame costs no more than with a texture pack.

#include "safe/gl.h"
#include <algorithm>
#include <initializer_list>
#include <string>

#include <GL/glew.h>

#include "console.h"
#include "doomdef.h"

#include "hardware/hw_detail.h"
#include "hardware/oglshaders.h"

namespace detail
{

static const char *vert_src =
    "#version 330 compatibility\n"
    "void main() {\n" // one triangle over everything
    "    gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.0, 1.0);\n"
    "}\n";

static const char *common_src =
    "#version 330 compatibility\n"
    "const int S = 4;\n"
    "uniform sampler2D tex0;\n" // the original
    "uniform sampler2D tex1;\n"
    "uniform sampler2D tex2;\n"
    "uniform int uTiles;\n"
    "layout(location=0) out vec4 o;\n"
    "ivec2 size = ivec2(1), at = ivec2(0);\n"
    "vec2 f = vec2(0.0);\n"
    "ivec2 wrap(ivec2 p, ivec2 s) { return uTiles != 0 ? (p % s + s) % s : clamp(p, ivec2(0), s - 1); }\n"
    "vec4 src(ivec2 p) { return texelFetch(tex0, wrap(p, size), 0); }\n"
    // the texel up and to the left of this pixel, and how far it is
    "void place() {\n"
    "    size = textureSize(tex0, 0);\n"
    "    vec2 p = gl_FragCoord.xy / float(S) - 0.5;\n"
    "    at = ivec2(floor(p));\n"
    "    f = p - vec2(at);\n"
    "}\n"
    "vec4 smoothly(sampler2D t) {\n"
    "    return mix(mix(texelFetch(t, wrap(at, size), 0), texelFetch(t, wrap(at + ivec2(1, 0), size), 0), f.x),\n"
    "               mix(texelFetch(t, wrap(at + ivec2(0, 1), size), 0), texelFetch(t, wrap(at + ivec2(1), size), 0), f.x),\n"
    "               f.y);\n"
    "}\n"
    "void range(out vec4 lo, out vec4 hi) {\n"
    "    vec4 a = src(at), b = src(at + ivec2(1, 0)), c = src(at + ivec2(0, 1)), d = src(at + ivec2(1));\n"
    "    lo = min(min(a, b), min(c, d));\n"
    "    hi = max(max(a, b), max(c, d));\n"
    "}\n";

// For each texel: which way the edges around it run (a structure tensor), and how rough it is there.
static const char *edges_src =
    "float l(vec4 c) { return sqrt(dot(c.rgb, vec3(0.3, 0.59, 0.11)) + 1e-4); }\n"
    "void main() {\n"
    "    size = textureSize(tex0, 0);\n"
    "    ivec2 p = ivec2(gl_FragCoord.xy);\n"
    "    float v[25], s[25];\n" // brightness, and the shape of a sprite: black on nothing is an edge too
    "    for (int i = 0; i < 25; i++) {\n"
    "        vec4 c = src(p + ivec2(i % 5 - 2, i / 5 - 2));\n"
    "        v[i] = l(c);\n"
    "        s[i] = c.a;\n"
    "    }\n"
    "    vec3 t = vec3(0.0);\n"
    "    float m = 0.0, mm = 0.0;\n"
    "    for (int y = 1; y < 4; y++) for (int x = 1; x < 4; x++) {\n"
    "        int i = y * 5 + x;\n"
    "        float w = float((2 - abs(x - 2)) * (2 - abs(y - 2))) / 16.0;\n"
    "        vec2 g = 0.5 * vec2(v[i + 1] - v[i - 1], v[i + 5] - v[i - 5]);\n"
    "        t += w * vec3(g.x * g.x, g.y * g.y, g.x * g.y);\n"
    "        g = 0.5 * vec2(s[i + 1] - s[i - 1], s[i + 5] - s[i - 5]);\n"
    "        t += w * vec3(g.x * g.x, g.y * g.y, g.x * g.y);\n"
    "        m += w * v[i];\n"
    "        mm += w * v[i] * v[i];\n"
    "    }\n"
    "    o = vec4(t, sqrt(max(mm - m * m, 0.0)));\n"
    "}\n";

// Each pixel is a mean of the texels around it, taken along the edge and not across it.
static const char *along_src =
    "void main() {\n"
    "    place();\n"
    "    vec3 t = smoothly(tex1).xyz;\n"
    "    float d = sqrt((t.x - t.y) * (t.x - t.y) + 4.0 * t.z * t.z);\n"
    "    float clear = d / (t.x + t.y + 1e-4);\n"
    "    clear *= clear;\n" // among specks there is no edge
    "    float a = d > 0.0 ? 0.5 * atan(2.0 * t.z, t.x - t.y) : 0.0;\n"
    "    vec2 n = vec2(cos(a), sin(a));\n"
    "    vec2 k = vec2(0.5 - 0.08 * clear, 0.5 + 0.7 * clear);\n"
    "    k = 0.5 / (k * k);\n"
    "    vec4 sum = vec4(0.0);\n"
    "    float all = 0.0, shape = 0.0, shapes = 0.0;\n"
    "    for (int y = -1; y <= 2; y++) for (int x = -1; x <= 2; x++) {\n"
    "        vec2 e = vec2(x, y) - f;\n"
    "        float round = exp(-dot(e, e) * 1.4);\n"
    "        shape += round * src(at + ivec2(x, y)).a;\n"
    "        shapes += round;\n"
    "        vec2 r = vec2(dot(e, n), dot(e, vec2(-n.y, n.x)));\n"
    "        float w = exp(-dot(r * r, k));\n"
    "        sum += w * src(at + ivec2(x, y));\n"
    "        all += w;\n"
    "    }\n"
    "    vec4 lo, hi;\n"
    "    range(lo, hi);\n"
    "    o = clamp(sum / all, lo, hi);\n"
    "    o.a = shape / shapes;\n" // soft, almost a distance to the outline: the last step cuts it off
    "}\n";

// What the large picture in tex1 lacks, for each texel.
static const char *missing_src =
    "void main() {\n"
    "    ivec2 p = ivec2(gl_FragCoord.xy);\n"
    "    vec4 sum = vec4(0.0);\n"
    "    for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) sum += texelFetch(tex1, p * S + ivec2(x, y), 0);\n"
    "    o = texelFetch(tex0, p, 0) - sum / float(S * S);\n"
    "}\n";

// That is put back, but never more than there is around it.
static const char *back_src =
    "void main() {\n"
    "    place();\n"
    "    vec4 lo, hi;\n"
    "    range(lo, hi);\n"
    "    o = clamp(texelFetch(tex1, ivec2(gl_FragCoord.xy), 0) + smoothly(tex2), lo, hi);\n"
    "    o.a = texelFetch(tex1, ivec2(gl_FragCoord.xy), 0).a;\n"
    "}\n";

static const char *sharpen_src =
    "vec4 big(ivec2 p) { return texelFetch(tex1, wrap(p, size * S), 0); }\n"
    "void main() {\n"
    "    place();\n"
    "    ivec2 p = ivec2(gl_FragCoord.xy);\n"
    "    vec4 c = big(p), sum = vec4(0.0);\n"
    "    for (int y = -2; y <= 2; y += 2) for (int x = -2; x <= 2; x += 2) sum += big(p + ivec2(x, y));\n"
    "    vec4 lo, hi;\n"
    "    range(lo, hi);\n"
    "    o = clamp(c + 0.9 * (c - sum / 9.0), lo, hi);\n"
    "    o.a = c.a;\n"
    "}\n";

// The large picture in tex1 gets a grain where the original (tex2.a) is rough.
static const char *finish_src =
    "float hash(ivec2 q) {\n"
    "    uvec2 p = uvec2(q) * 1664525u + 1013904223u;\n"
    "    p.x += p.y * 1664525u;\n"
    "    p.y += p.x * 1664525u;\n"
    "    p ^= p >> 16u;\n"
    "    p.x += p.y * 1664525u;\n"
    "    p.x ^= p.x >> 16u;\n"
    "    return float(p.x & 0xffffu) / 32767.5 - 1.0;\n"
    "}\n"
    "float noise(ivec2 p) { return 1.7 * hash(p) + 1.4 * hash(p / 2 + 7919); }\n"
    "void main() {\n"
    "    place();\n"
    "    ivec2 p = ivec2(gl_FragCoord.xy);\n"
    "    float mean = 0.0;\n" // of a texel: it must not get brighter or darker
    "    for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) mean += noise(p / S * S + ivec2(x, y));\n"
    "    float grain = noise(p) - mean / float(S * S);\n"
    "    vec4 c = texelFetch(tex1, p, 0);\n"
    // Red, green and blue went their own ways, and a gray next to a brown got blue.  A mean of those
    // texels that are most like the result has only colors that the artist used.
    "    vec4 sum = vec4(0.0);\n"
    "    float all = 0.0;\n"
    "    for (int y = -1; y <= 2; y++) for (int x = -1; x <= 2; x++) {\n"
    "        vec4 t = src(at + ivec2(x, y));\n"
    "        vec3 d = t.rgb - c.rgb;\n"
    "        vec2 e = vec2(x, y) - f;\n"
    "        float w = exp(-dot(d, d) * 150.0 - dot(e, e) * 0.9) + 1e-9;\n"
    "        sum += w * t;\n"
    "        all += w;\n"
    "    }\n"
    "    c.rgb = sum.rgb / all;\n"
    "    if (uTiles == 0) grain = 0.0;\n" // on monsters and weapons it is only noise
    "    o.rgb = c.rgb * (1.0 + 1.1 * grain * min(smoothly(tex2).a, 0.1));\n"
    // The outline, clear and round.  A little below the half, so that thin things stay whole.
    "    o.a = smoothstep(0.28, 0.58, c.a);\n"
    "}\n";

enum
{
    EDGES,
    ALONG,
    MISSING,
    BACK,
    SHARPEN,
    FINISH,
    NUM_PROGS
};

static ShaderProg *progs[NUM_PROGS];
static GLuint fbo, vao;
static bool works = false, tried = false;

void ForgetGL()
{
    for (ShaderProg *&p : progs)
    {
        delete p;
        p = NULL;
    }
    if (works)
    {
        safe::DeleteFramebuffers(1, &fbo);
        safe::DeleteVertexArrays(1, &vao);
    }
    works = tried = false;
}

static void Prepare()
{
    if (tried)
        return;
    tried = true;
    if (!GLEW_VERSION_3_3)
        return;
    static const char *const names[NUM_PROGS] = {"detail_edges", "detail_along", "detail_missing", "detail_back",
                                                 "detail_sharpen", "detail_finish"};
    const char *const sources[NUM_PROGS] = {edges_src, along_src, missing_src, back_src, sharpen_src, finish_src};
    for (int i = 0; i < NUM_PROGS; i++)
    {
        Shader *v = new Shader("detail_vert", vert_src, true);
        Shader *f = new Shader(names[i], (std::string(common_src) + sources[i]).c_str(), false);
        if (!v->IsReady() || !f->IsReady())
            return;
        progs[i] = new ShaderProg(names[i]);
        progs[i]->AttachShader(v);
        progs[i]->AttachShader(f);
        progs[i]->Link();
    }
    safe::GenFramebuffers(1, &fbo);
    safe::GenVertexArrays(1, &vao);
    works = true;
}

bool Possible(int width, int height)
{
    if (width < 3 || height < 3 || width > 640 || height > 512) // letters are small, wide titles large
        return false;
    Prepare();
    return works;
}

static GLuint Make(GLenum format, int w, int h)
{
    GLuint t = 0;
    safe::GenTextures(1, &t);
    safe::BindTexture(GL_TEXTURE_2D, t);
    safe::TexImage2D(GL_TEXTURE_2D, 0, format, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    return t;
}

static void Pass(int prog, GLuint target, int w, int h, std::initializer_list<GLuint> in, bool tiles)
{
    safe::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target, 0);
    safe::Viewport(0, 0, w, h);
    int unit = 0;
    for (GLuint t : in)
    {
        safe::ActiveTexture(GL_TEXTURE0 + unit++);
        safe::BindTexture(GL_TEXTURE_2D, t);
    }
    progs[prog]->Use();
    const GLuint id = progs[prog]->GetID();
    safe::Uniform1i(safe::GetUniformLocation(id, "uTiles"), tiles);
    safe::DrawArrays(GL_TRIANGLES, 0, 3);
}

GLuint Redraw(GLuint tex, int width, int height, bool tiles)
{
    if (!Possible(width, height))
        return 0;
    const int w = width * SCALE, h = height * SCALE;
    GLint max = 0;
    safe::GetIntegerv(GL_MAX_TEXTURE_SIZE, &max);
    if (w > max || h > max)
        return 0;

    // This happens in the middle of a frame, when something new comes into view.
    GLint old_fbo = 0, old_prog = 0, old_vao = 0;
    safe::GetIntegerv(GL_FRAMEBUFFER_BINDING, &old_fbo);
    safe::GetIntegerv(GL_CURRENT_PROGRAM, &old_prog);
    safe::GetIntegerv(GL_VERTEX_ARRAY_BINDING, &old_vao);
    safe::PushAttrib(GL_ALL_ATTRIB_BITS);
    safe::Disable(GL_BLEND);
    safe::Disable(GL_DEPTH_TEST);
    safe::Disable(GL_ALPHA_TEST);
    safe::Disable(GL_SCISSOR_TEST);
    safe::Disable(GL_STENCIL_TEST);
    safe::Disable(GL_CULL_FACE);
    safe::ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    safe::PolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    safe::BindFramebuffer(GL_FRAMEBUFFER, fbo);
    safe::BindVertexArray(vao);

    safe::ActiveTexture(GL_TEXTURE0);
    const GLuint edges = Make(GL_RGBA16F, width, height), missing = Make(GL_RGBA16F, width, height);
    GLuint a = Make(GL_RGBA16F, w, h), b = Make(GL_RGBA16F, w, h);
    GLuint result = Make(GL_RGBA8, w, h);

    Pass(EDGES, edges, width, height, {tex}, tiles);
    bool fine = safe::CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    Pass(ALONG, a, w, h, {tex, edges}, tiles);
    for (int i = 0; i < 3; i++)
    {
        if (i == 2)
        {
            Pass(SHARPEN, b, w, h, {tex, a}, tiles);
            std::swap(a, b);
        }
        Pass(MISSING, missing, width, height, {tex, a}, tiles);
        Pass(BACK, b, w, h, {tex, a, missing}, tiles);
        std::swap(a, b);
    }
    Pass(FINISH, result, w, h, {tex, a, edges}, tiles);
    fine = fine && safe::CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;

    safe::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
    safe::BindFramebuffer(GL_FRAMEBUFFER, old_fbo);
    safe::UseProgram(old_prog);
    safe::BindVertexArray(old_vao);
    safe::ActiveTexture(GL_TEXTURE0);
    safe::BindTexture(GL_TEXTURE_2D, result);
    safe::GenerateMipmap(GL_TEXTURE_2D);
    safe::PopAttrib();

    const GLuint work[] = {edges, missing, a, b};
    safe::DeleteTextures(4, work);
    if (!fine)
    {
        ForgetGL();
        tried = true;
        safe::DeleteTextures(1, &result);
        result = 0;
        CONS_Printf("The graphics chip cannot redraw textures.\n");
    }
    return result;
}

} // namespace detail
