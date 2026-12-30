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
/// \brief Shadows with the outline of who throws them, on whatever is behind.
///
/// Sprites are flat, so a shadow is the picture that the light sees, thrown on the level.  The depth of
/// the finished level says where on the map each pixel is.  From there a ray goes to the light: where it
/// hits the picture, the light is blocked.  So floors, stairs and walls all work without knowing them.

#include <cmath>

#include <GL/glew.h>

#include "hardware/hw_cast.h"
#include "hardware/oglshaders.h"

namespace cast
{

bool Space(const card_t &c, float p[8][3])
{
    float dx = c.foot[0] - c.light[0], dy = c.foot[1] - c.light[1];
    const float d = std::sqrt(dx * dx + dy * dy);
    if (d < 1)
        return false;
    dx /= d;
    dy /= d;
    const float blur = 1 + c.soft * c.length; // the edge is wider than the picture
    for (int i = 0; i < 4; i++)
    {
        const float side = i == 0 || i == 3 ? c.left + blur : c.left - c.width - blur;
        const float up = i < 2 ? c.top - c.height - blur : c.top + blur;
        p[i][0] = c.foot[0] - dy * side;
        p[i][1] = c.foot[1] + dx * side;
        p[i][2] = c.foot[2] + up;
        // on from the light until it is at the end, measured along the floor
        const float past = 1 + c.length / d;
        for (int k = 0; k < 3; k++)
            p[4 + i][k] = c.light[k] + (p[i][k] - c.light[k]) * past;
    }
    return true;
}

static const char *vert_src =
    "#version 330 compatibility\n"
    "void main() { gl_Position = ftransform(); }\n";

static const char *frag_src =
    "#version 330 compatibility\n"
    "layout(location=0) out vec4 fragColor;\n"
    "layout(location=2) out vec4 gAlbedo;\n"
    "uniform sampler2D uTex;\n"
    "uniform sampler2D uDepth;\n"
    "uniform vec4 uPort;\n"
    "uniform vec3 uEye;\n"
    "uniform vec3 uLight;\n"
    "uniform vec3 uFoot;\n"
    "uniform vec4 uRect;\n"  // left, top, width, height
    "uniform vec4 uShade;\n" // strength, softness, length, end
    "uniform float uFlip;\n"
    "const vec2 disc[16] = vec2[](\n"
    "    vec2(0.177, 0.000), vec2(-0.226, 0.207), vec2(0.035, -0.394), vec2(0.285, 0.371),\n"
    "    vec2(-0.522, -0.092), vec2(0.495, -0.315), vec2(-0.165, 0.616), vec2(-0.316, -0.608),\n"
    "    vec2(0.685, 0.250), vec2(-0.712, 0.294), vec2(0.343, -0.734), vec2(0.254, 0.809),\n"
    "    vec2(-0.765, -0.443), vec2(0.897, -0.197), vec2(-0.547, 0.779), vec2(-0.127, -0.976));\n"
    // where on the map this pixel of the level is
    "vec3 place(vec2 at) {\n"
    "    vec4 e = gl_ProjectionMatrixInverse * vec4(vec3(at / uPort.zw, texelFetch(uDepth, ivec2(at), 0).r) * 2.0 - 1.0, 1.0);\n"
    "    return transpose(mat3(gl_ModelViewMatrix)) * (e.xyz / e.w) + uEye;\n"
    "}\n"
    "vec3 slope(vec3 p, vec2 at, vec2 step) {\n" // the side without an edge
    "    vec3 a = place(at + step) - p, b = p - place(at - step);\n"
    "    return dot(a, a) < dot(b, b) ? a : b;\n"
    "}\n"
    "void main() {\n"
    "    vec2 at = gl_FragCoord.xy - uPort.xy;\n"
    "    vec3 p = place(at);\n"
    "    vec2 away = normalize(uFoot.xy - uLight.xy);\n"
    "    float to = dot(uFoot.xy - uLight.xy, away), here = dot(p.xy - uLight.xy, away);\n"
    "    if (here <= to || here > uShade.w || here - to > uShade.z) discard;\n"
    "    vec3 q = uLight + (p - uLight) * (to / here) - uFoot;\n"
    "    vec2 uv = vec2(uRect.x - dot(q.xy, vec2(-away.y, away.x)), uRect.y - q.z) / uRect.zw;\n"
    "    float behind = here - to;\n"
    "    vec2 blur = (0.7 + uShade.y * behind) / uRect.zw;\n"
    "    if (any(greaterThan(abs(uv - 0.5), 0.5 + blur))) discard;\n" // most pixels end here
    "    float a = 0.0;\n"
    "    for (int i = 0; i < 16; i++) {\n"
    "        vec2 s = uv + blur * disc[i];\n"
    "        if (all(greaterThan(s, vec2(0.0))) && all(lessThan(s, vec2(1.0))))\n"
    "            a += textureLod(uTex, vec2(uFlip > 0.5 ? 1.0 - s.x : s.x, s.y), 0.0).a;\n"
    "    }\n"
    "    if (a <= 0.0) discard;\n"
    "    vec3 n = cross(slope(p, at, vec2(1.0, 0.0)), slope(p, at, vec2(0.0, 1.0)));\n"
    "    if (dot(n, uLight - p) <= 0.0) discard;\n" // no light comes here anyway
    "    float left = 1.0 - a / 16.0 * uShade.x * (1.0 - smoothstep(0.45, 1.0, behind / uShade.z));\n"
    "    fragColor = gAlbedo = vec4(vec3(left), 1.0);\n"
    "}\n";

static ShaderProg *prog;
static bool tried = false;
static GLuint depth_tex = 0, sampler = 0;
static int depth_w = 0, depth_h = 0;
static bool to_albedo;
static struct
{
    GLint port, eye, light, foot, rect, shade, flip;
} loc;

void ForgetGL()
{
    delete prog;
    prog = NULL;
    tried = false;
    if (depth_tex)
        glDeleteTextures(1, &depth_tex);
    if (sampler)
        glDeleteSamplers(1, &sampler);
    depth_tex = sampler = 0;
    depth_w = depth_h = 0;
}

static bool Ready()
{
    if (tried)
        return prog;
    tried = true;
    if (!GLEW_VERSION_3_3)
        return false;
    Shader *v = new Shader("cast_vert", vert_src, true), *f = new Shader("cast_frag", frag_src, false);
    if (!v->IsReady() || !f->IsReady())
        return false;
    prog = new ShaderProg("cast");
    prog->AttachShader(v);
    prog->AttachShader(f);
    prog->Link();
    prog->Use();
    const GLuint id = prog->GetID();
    glUniform1i(glGetUniformLocation(id, "uTex"), 0);
    glUniform1i(glGetUniformLocation(id, "uDepth"), 1);
    loc.port = glGetUniformLocation(id, "uPort");
    loc.eye = glGetUniformLocation(id, "uEye");
    loc.light = glGetUniformLocation(id, "uLight");
    loc.foot = glGetUniformLocation(id, "uFoot");
    loc.rect = glGetUniformLocation(id, "uRect");
    loc.shade = glGetUniformLocation(id, "uShade");
    loc.flip = glGetUniformLocation(id, "uFlip");
    // smooth, whatever filter the player likes for the picture itself
    glGenSamplers(1, &sampler);
    glSamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glSamplerParameteri(sampler, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glSamplerParameteri(sampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glSamplerParameteri(sampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return true;
}

bool Begin(const view_t &view, bool albedo)
{
    if (!Ready())
        return false;
    glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT | GL_POLYGON_BIT | GL_CURRENT_BIT);
    // The depth cannot be read while it is in use: take a copy.
    glActiveTexture(GL_TEXTURE1);
    if (!depth_tex)
        glGenTextures(1, &depth_tex);
    glBindTexture(GL_TEXTURE_2D, depth_tex);
    if (depth_w != view.port[2] || depth_h != view.port[3])
    {
        depth_w = view.port[2];
        depth_h = view.port[3];
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, depth_w, depth_h, 0, GL_DEPTH_COMPONENT,
                     GL_UNSIGNED_INT, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, view.port[0], view.port[1], depth_w, depth_h);
    glActiveTexture(GL_TEXTURE0);
    glBindSampler(0, sampler);

    to_albedo = albedo;
    if (albedo)
    {
        const GLenum to[] = {GL_COLOR_ATTACHMENT0, GL_NONE, GL_COLOR_ATTACHMENT2};
        glDrawBuffers(3, to);
    }
    prog->Use();
    glUniform4f(loc.port, view.port[0], view.port[1], view.port[2], view.port[3]);
    glUniform3fv(loc.eye, 1, view.eye);
    // The far sides of the space, where the level is in front of them: right from inside it too.
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ZERO, GL_ONE);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_DEPTH_CLAMP);
    glDepthFunc(GL_GEQUAL);
    glDepthMask(GL_FALSE);
    glEnable(GL_CULL_FACE);
    glFrontFace(GL_CCW);
    glCullFace(GL_FRONT);
    return true;
}

void Draw(const card_t &c)
{
    float p[8][3];
    if (!Space(c, p))
        return;
    glBindTexture(GL_TEXTURE_2D, c.tex);
    glUniform3fv(loc.light, 1, c.light);
    glUniform3fv(loc.foot, 1, c.foot);
    glUniform4f(loc.rect, c.left, c.top, c.width, c.height);
    glUniform4f(loc.shade, c.strength, c.soft, c.length, c.end);
    glUniform1f(loc.flip, c.flip);
    // all counterclockwise from outside; the light is in front of 0 1 2 3
    static const int side[6][4] = {{0, 1, 2, 3}, {5, 4, 7, 6}, {4, 0, 3, 7}, {1, 5, 6, 2}, {4, 5, 1, 0}, {3, 2, 6, 7}};
    glBegin(GL_QUADS);
    for (const auto &s : side)
        for (int i : s)
            glVertex3fv(p[i]);
    glEnd();
}

void End()
{
    glBindSampler(0, 0);
    if (to_albedo)
    {
        const GLenum all[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2};
        glDrawBuffers(3, all);
    }
    glPopAttrib();
    ShaderProg::DisableShaders();
}

} // namespace cast
