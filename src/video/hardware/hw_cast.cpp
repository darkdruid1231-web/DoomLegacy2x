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

#include "safe/gl.h"
#include <algorithm>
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
    const float nearer = c.round ? std::min(0.5f * c.width, 0.5f * d) : 0;
    const float thick = c.round ? c.width : 0;
    for (int i = 0; i < 4; i++)
    {
        const float side = i == 0 || i == 3 ? c.left + blur + 0.3f * thick : c.left - c.width - blur - 0.3f * thick;
        const float up = i < 2 ? c.top - c.height - blur - thick : c.top + blur + thick;
        p[i][0] = c.foot[0] - dy * side;
        p[i][1] = c.foot[1] + dx * side;
        p[i][2] = c.foot[2] + up;
        // on from the light until it is at the end, measured along the floor
        const float past = 1 + c.length / d;
        for (int k = 0; k < 3; k++)
        {
            const float way = p[i][k] - c.light[k];
            p[4 + i][k] = c.light[k] + way * past;
            p[i][k] -= way * nearer / d;
        }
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
    "uniform float uRound;\n"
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
    "float picture(vec2 s) {\n"
    "    if (any(lessThan(s, vec2(0.0))) || any(greaterThan(s, vec2(1.0)))) return 0.0;\n"
    "    return textureLod(uTex, vec2(uFlip > 0.5 ? 1.0 - s.x : s.x, s.y), 0.0).a;\n"
    "}\n"
    "void main() {\n"
    "    vec2 at = gl_FragCoord.xy - uPort.xy;\n"
    "    vec3 p = place(at);\n"
    "    vec2 away = normalize(uFoot.xy - uLight.xy);\n"
    "    float to = dot(uFoot.xy - uLight.xy, away), here = dot(p.xy - uLight.xy, away);\n"
    "    float thick = uRound * 0.5 * uRect.z;\n"
    "    if (here <= to - thick || here > uShade.w || here - to > uShade.z) discard;\n"
    "    vec3 q = uLight + (p - uLight) * (to / here) - uFoot;\n"
    "    vec2 uv = vec2(uRect.x - dot(q.xy, vec2(-away.y, away.x)), uRect.y - q.z) / uRect.zw;\n"
    "    float behind = max(here - to, 0.0);\n"
    "    vec2 blur = (0.7 + uShade.y * behind) / uRect.zw;\n"
    "    if (any(greaterThan(abs(uv - 0.5), 0.5 + blur + vec2(0.3, 1.0) * uRound * vec2(1.0, max(1.0, uRect.z / uRect.w))))) discard;\n" // most pixels end here
    "    float a = 0.0;\n"
    "    if (uRound > 0.5) {\n"
    // The picture is turned around its middle.  Look for it all along the way of the light.
    "        vec3 way = (uLight - p) / length(uLight.xy - p.xy), side = vec3(-away.y, away.x, 0.0);\n"
    "        vec3 start = p - uFoot + way * (here - to);\n"
    "        float wide = 0.5 * uRect.z;\n"
    "        for (int i = 0; i < 16; i++) {\n"
    "            vec3 o = start + (0.7 + uShade.y * behind) * (disc[i].x * side + vec3(0.0, 0.0, disc[i].y));\n"
    "            float hit = 0.0;\n"
    "            for (int k = 0; k < 7; k++) {\n"
    "                vec3 r = o + way * wide * ((float(k) + fract(float(i) * 0.618)) / 3.5 - 1.0);\n"
    "                if (r.z < 0.0) continue;\n" // under the floor
    "                float x = length(r.xy) * sign(dot(r.xy, side.xy));\n"
    "                hit = max(hit, picture(vec2((uRect.z * 0.5 - x) / uRect.z, (uRect.y - r.z) / uRect.w)));\n"
    "            }\n"
    "            a += hit;\n"
    "        }\n"
    "    } else\n"
    "    for (int i = 0; i < 16; i++) {\n"
    "        vec2 s = uv + blur * disc[i];\n"
    "        float one = picture(s), up = uRect.y - s.y * uRect.w;\n"
    // The feet are drawn at different heights, as one looks down on them.  All of them stand on the floor.
    "        if (up < 8.0) one = max(one, picture(vec2(s.x, s.y - (8.0 - max(up, 0.0)) * 0.75 / uRect.w)));\n"
    "        a += one;\n"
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
    GLint port, eye, light, foot, rect, shade, flip, round;
} loc;

void ForgetGL()
{
    delete prog;
    prog = NULL;
    tried = false;
    if (depth_tex)
        safe::DeleteTextures(1, &depth_tex);
    if (sampler)
        safe::DeleteSamplers(1, &sampler);
    depth_tex = sampler = 0;
    depth_w = depth_h = 0;
}

unsigned CopyDepth(const int port[4])
{
    // The depth cannot be read while it is in use: take a copy.
    safe::ActiveTexture(GL_TEXTURE1);
    if (!depth_tex)
        safe::GenTextures(1, &depth_tex);
    safe::BindTexture(GL_TEXTURE_2D, depth_tex);
    if (depth_w != port[2] || depth_h != port[3])
    {
        depth_w = port[2];
        depth_h = port[3];
        safe::TexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, depth_w, depth_h, 0, GL_DEPTH_COMPONENT,
                     GL_UNSIGNED_INT, NULL);
        safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    safe::CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, port[0], port[1], depth_w, depth_h);
    safe::ActiveTexture(GL_TEXTURE0);
    return depth_tex;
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
    safe::Uniform1i(safe::GetUniformLocation(id, "uTex"), 0);
    safe::Uniform1i(safe::GetUniformLocation(id, "uDepth"), 1);
    loc.port = safe::GetUniformLocation(id, "uPort");
    loc.eye = safe::GetUniformLocation(id, "uEye");
    loc.light = safe::GetUniformLocation(id, "uLight");
    loc.foot = safe::GetUniformLocation(id, "uFoot");
    loc.rect = safe::GetUniformLocation(id, "uRect");
    loc.shade = safe::GetUniformLocation(id, "uShade");
    loc.flip = safe::GetUniformLocation(id, "uFlip");
    loc.round = safe::GetUniformLocation(id, "uRound");
    // smooth, whatever filter the player likes for the picture itself
    safe::GenSamplers(1, &sampler);
    safe::SamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    safe::SamplerParameteri(sampler, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    safe::SamplerParameteri(sampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    safe::SamplerParameteri(sampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return true;
}

bool Begin(const view_t &view, bool albedo)
{
    if (!Ready())
        return false;
    safe::PushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT | GL_POLYGON_BIT | GL_CURRENT_BIT);
    CopyDepth(view.port);
    safe::BindSampler(0, sampler);

    to_albedo = albedo;
    if (albedo)
    {
        const GLenum to[] = {GL_COLOR_ATTACHMENT0, GL_NONE, GL_COLOR_ATTACHMENT2};
        safe::DrawBuffers(3, to);
    }
    prog->Use();
    safe::Uniform4f(loc.port, view.port[0], view.port[1], view.port[2], view.port[3]);
    safe::Uniform3fv(loc.eye, 1, view.eye);
    // The far sides of the space, where the level is in front of them: right from inside it too.
    safe::Disable(GL_ALPHA_TEST);
    safe::Enable(GL_BLEND);
    safe::BlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ZERO, GL_ONE);
    safe::Enable(GL_DEPTH_TEST);
    safe::Enable(GL_DEPTH_CLAMP);
    safe::DepthFunc(GL_GEQUAL);
    safe::DepthMask(GL_FALSE);
    safe::Enable(GL_CULL_FACE);
    safe::FrontFace(GL_CCW);
    safe::CullFace(GL_FRONT);
    return true;
}

void Draw(const card_t &c)
{
    float p[8][3]{};
    if (!Space(c, p))
        return;
    safe::BindTexture(GL_TEXTURE_2D, c.tex);
    safe::Uniform3fv(loc.light, 1, c.light);
    safe::Uniform3fv(loc.foot, 1, c.foot);
    safe::Uniform4f(loc.rect, c.left, c.top, c.width, c.height);
    safe::Uniform4f(loc.shade, c.strength, c.soft, c.length, c.end);
    safe::Uniform1f(loc.flip, c.flip);
    safe::Uniform1f(loc.round, c.round);
    // all counterclockwise from outside; the light is in front of 0 1 2 3
    static const int side[6][4] = {{0, 1, 2, 3}, {5, 4, 7, 6}, {4, 0, 3, 7}, {1, 5, 6, 2}, {4, 5, 1, 0}, {3, 2, 6, 7}};
    safe::Begin(GL_QUADS);
    for (const auto &s : side)
        for (int i : s)
            safe::Vertex3fv(p[i]);
    safe::End();
}

void End()
{
    safe::BindSampler(0, 0);
    if (to_albedo)
    {
        const GLenum all[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2};
        safe::DrawBuffers(3, all);
    }
    safe::PopAttrib();
    ShaderProg::DisableShaders();
}

} // namespace cast
