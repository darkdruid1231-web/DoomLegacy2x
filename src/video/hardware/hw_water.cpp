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
/// \brief OpenGL: the surface of water, which is seen through and reflects.
///
/// From above the bed fades into the color of the depth, and what stands behind the water is mirrored in it: a
/// ray from each pixel looks for it in the picture drawn so far.  From below it lets the light in.

#include "safe/gl.h"
#include <GL/glew.h>

#include "console.h"
#include "hardware/hw_cast.h"
#include "hardware/hw_water.h"
#include "hardware/oglshaders.h"

static const char vert_src[] =
    "#version 330 compatibility\n"
    "out vec3 v_eye;\n"
    "out vec3 v_world;\n"
    "out vec4 v_color;\n"
    "out vec2 v_uv;\n"
    "void main() {\n"
    "    v_eye = (gl_ModelViewMatrix * gl_Vertex).xyz;\n"
    "    v_world = gl_Vertex.xyz;\n"
    "    v_color = gl_Color;\n"
    "    v_uv = gl_MultiTexCoord0.xy;\n"
    "    gl_Position = ftransform();\n"
    "}\n";

static const char frag_src[] =
    "#version 330 compatibility\n"
    "layout(location=0) out vec4 fragColor;\n"
    "layout(location=1) out vec4 gNormal;\n"
    "layout(location=2) out vec4 gAlbedo;\n"
    "uniform sampler2D tex0;\n"
    "uniform sampler2D uDepth;\n"
    "uniform sampler2D uScene;\n"
    "uniform vec4 uPort;\n"
    "uniform float uFog;\n"
    "uniform float uTime;\n"
    "uniform vec4 uDeep;   // the color of the depth, and how much the picture covers\n"
    "uniform float uBelow; // 1: seen from below\n"
    "in vec3 v_eye;\n"
    "in vec3 v_world;\n"
    "in vec4 v_color;\n"
    "in vec2 v_uv;\n"
    "float EyeDepth(float d) { return gl_ProjectionMatrix[3][2] / (d * 2.0 - 1.0 + gl_ProjectionMatrix[2][2]); }\n"
    "vec2 OnScreen(vec3 p) { vec4 c = gl_ProjectionMatrix * vec4(p, 1.0); return c.xy / c.w * 0.5 + 0.5; }\n"
    "// what a ray from the surface meets: the color, and how sure that is\n"
    "vec4 Mirror(vec3 from, vec3 way) {\n"
    "    float before = 0.0, t = 8.0;\n"
    "    vec2 at = OnScreen(from);\n"
    "    for (int i = 0; i < 26; i++) {\n"
    "        vec3 p = from + way * t;\n"
    "        if (p.z > -1.0) break;\n"
    "        at = OnScreen(p);\n"
    "        if (any(lessThan(at, vec2(0.0))) || any(greaterThan(at, vec2(1.0)))) break;\n"
    "        float behind = -p.z - EyeDepth(textureLod(uDepth, at, 0.0).r);\n"
    "        if (behind > 0.0 && behind < (t - before) * 1.5 + 24.0) {\n"
    "            for (int j = 0; j < 5; j++) {\n"
    "                float mid = (before + t) * 0.5;\n"
    "                vec3 q = from + way * mid;\n"
    "                vec2 c = OnScreen(q);\n"
    "                if (-q.z > EyeDepth(textureLod(uDepth, c, 0.0).r)) { t = mid; at = c; } else before = mid;\n"
    "            }\n"
    "            break;\n"
    "        }\n"
    "        before = t;\n"
    "        t *= 1.3;\n"
    "    }\n"
    "    // past the edge of the picture nothing is known: the last that was seen, and less of it\n"
    "    vec2 past = max(max(-at, at - 1.0), vec2(0.0));\n"
    "    vec2 rim = smoothstep(0.0, 0.08, at) * smoothstep(1.0, 0.92, at);\n"
    "    float sure = mix(0.45, 1.0, rim.x * rim.y) * clamp(1.0 - 1.2 * max(past.x, past.y), 0.3, 1.0);\n"
    "    return vec4(textureLod(uScene, clamp(at, 0.003, 0.997), 0.0).rgb, sure);\n"
    "}\n"
    "void main() {\n"
    "    float far_off = length(v_eye);\n"
    "    vec3 view = -v_eye / far_off;\n"
    "    vec3 face = normalize(cross(dFdx(v_eye), dFdy(v_eye)));\n"
    "    vec3 up = normalize(mat3(gl_ModelViewMatrix) * vec3(0.0, 0.0, 1.0));\n"
    "    bool level = abs(dot(face, up)) > 0.5;\n"
    "    // small waves, calmer far away where they would only flicker\n"
    "    vec2 w = v_world.xy;\n"
    "    vec2 slope = vec2(cos(w.x * 0.021 + w.y * 0.013 + uTime * 1.3) + cos(w.x * 0.047 - w.y * 0.031 - uTime * 1.9),\n"
    "                      cos(w.y * 0.025 - w.x * 0.011 + uTime * 1.1) + cos(w.y * 0.053 + w.x * 0.029 + uTime * 2.1));\n"
    "    slope *= 0.022 / (1.0 + far_off / 700.0);\n"
    "    vec4 tex = texture(tex0, v_uv + slope * 0.9) * v_color;\n"
    "    vec3 color = tex.rgb;\n"
    "    float cover = uDeep.a, through;\n"
    "    if (!level) {\n"
    "        through = 1.0 - min(1.0, cover * 1.3);\n"
    "        color *= 1.0 - through;\n"
    "    } else if (uBelow > 0.5) {\n"
    "        // from below: bright straight above, and a mirror of the depth towards the sides\n"
    "        float steep = abs(dot(view, up));\n"
    "        float glaze = 0.75 * (1.0 - smoothstep(0.25, 0.75, steep));\n"
    "        color = color * cover * (1.0 - glaze) + uDeep.rgb * 1.15 * glaze;\n"
    "        through = (1.0 - cover) * (1.0 - glaze);\n"
    "    } else {\n"
    "        vec3 n = normalize(mat3(gl_ModelViewMatrix) * vec3(slope, 1.0));\n"
    "        float steep = max(dot(n, view), 0.0);\n"
    "        float shine = 0.08 + 0.84 * pow(1.0 - steep, 2.0);\n"
    "        // the deeper the water, the less is seen of what is in it\n"
    "        float depth = EyeDepth(texelFetch(uDepth, ivec2(gl_FragCoord.xy - uPort.xy), 0).r);\n"
    "        float way_down = max(0.0, far_off * (depth / -v_eye.z - 1.0));\n"
    "        float murk = 1.0 - exp(-way_down / 600.0);\n"
    "        vec3 ray = reflect(-view, n);\n"
    "        ray = normalize(ray + up * max(0.0, 0.02 - dot(ray, up)));\n"
    "        vec4 seen = Mirror(v_eye, ray);\n"
    "        shine *= seen.a;\n"
    "        color = mix(uDeep.rgb * murk, color, cover);\n"
    "        through = (1.0 - murk) * (1.0 - cover);\n"
    "        color = color * (1.0 - shine) + seen.rgb * shine;\n"
    "        through *= 1.0 - shine;\n"
    "    }\n"
    "    float clear = mix(1.0, clamp(exp(-gl_Fog.density * far_off), 0.0, 1.0), uFog);\n"
    "    float covered = 1.0 - through * clear;\n"
    "    color = mix(gl_Fog.color.rgb, color / max(1.0 - through, 0.001), clear * (1.0 - through) / max(covered, 0.001));\n"
    "    fragColor = vec4(color, covered);\n"
    "    gNormal = vec4(0.0);                  // what is behind keeps its own\n"
    "    gAlbedo = vec4(0.0, 0.0, 0.0, covered); // and is lit less\n"
    "}\n";

/// One of the two parts of the program.
static GLuint Part(GLenum type, const char *source)
{
    const GLuint part = safe::CreateShader(type);
    safe::ShaderText(part, source);
    safe::CompileShader(part);
    return part;
}

/// The program, or 0 if the chip does not take it.
static GLuint Program()
{
    const GLuint vert = Part(GL_VERTEX_SHADER, vert_src), frag = Part(GL_FRAGMENT_SHADER, frag_src);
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
    CONS_Printf("OpenGL: no shader for water, it is drawn as a plain picture.\n");
    safe::DeleteProgram(made);
    return 0;
}

void WaterSurfaces::Clear()
{
    bodies.clear();
    eye = -1;
    drawing = false;
}

int WaterSurfaces::Find(int sector) const
{
    for (size_t i = 0; i < bodies.size(); i++)
        if (bodies.at(i).sector == sector)
            return int(i);
    return -1;
}

int WaterSurfaces::Add(const body_t &body)
{
    bodies.push_back(body);
    return int(bodies.size()) - 1;
}

bool WaterSurfaces::Known(const std::string &picture, water_color_t &color) const
{
    for (size_t i = 0; i < pictures.size(); i++)
        if (pictures.at(i).name == picture)
        {
            color = pictures.at(i).color;
            return true;
        }
    return false;
}

void WaterSurfaces::Learn(const std::string &picture, const water_color_t &color)
{
    picture_t p;
    p.name = picture;
    p.color = color;
    pictures.push_back(p);
}

void WaterSurfaces::ForgetGL()
{
    if (prog)
        safe::DeleteProgram(prog);
    prog = 0;
    tried = drawing = false;
    const unsigned old[1] = {scene_tex};
    if (scene_tex)
        safe::DeleteTextures(1, old);
    scene_tex = 0;
    scene_w = scene_h = 0;
    pictures.clear();
}

bool WaterSurfaces::Ready()
{
    if (tried)
        return prog != 0;
    tried = true;
    prog = Program();
    if (!prog)
        return false;
    safe::UseProgram(prog);
    const GLuint id = prog;
    safe::Uniform1i(safe::GetUniformLocation(id, "tex0"), 0);
    safe::Uniform1i(safe::GetUniformLocation(id, "uDepth"), 1);
    safe::Uniform1i(safe::GetUniformLocation(id, "uScene"), 2);
    at_port = safe::GetUniformLocation(id, "uPort");
    at_fog = safe::GetUniformLocation(id, "uFog");
    at_time = safe::GetUniformLocation(id, "uTime");
    at_deep = safe::GetUniformLocation(id, "uDeep");
    at_below = safe::GetUniformLocation(id, "uBelow");
    return true;
}

void WaterSurfaces::Begin(const int (&port)[4], float time)
{
    if (bodies.empty() || !Ready())
        return;
    int x = 0, y = 0, w = 0, h = 0;
    for (const int v : port) // one after the other
    {
        x = y;
        y = w;
        w = h;
        h = v;
    }
    depth_tex = cast::CopyDepth(port);

    // and the picture, for what is mirrored
    safe::ActiveTexture(GL_TEXTURE2);
    if (!scene_tex)
    {
        GLuint made[1] = {0};
        safe::GenTextures(1, made);
        for (const GLuint name : made)
            scene_tex = name;
    }
    safe::BindTexture(GL_TEXTURE_2D, scene_tex);
    if (scene_w != w || scene_h != h)
    {
        scene_w = w;
        scene_h = h;
        safe::TexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
        safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    safe::CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, x, y, w, h);
    safe::ActiveTexture(GL_TEXTURE0);

    safe::UseProgram(prog);
    safe::Uniform4f(at_port, x, y, w, h);
    safe::Uniform1f(at_time, time);
    ShaderProg::DisableShaders();
    drawing = true;
}

bool WaterSurfaces::Use(int number) const
{
    if (!drawing || number < 0 || size_t(number) >= bodies.size())
        return false;
    const body_t body = bodies.at(number);
    safe::ActiveTexture(GL_TEXTURE2);
    safe::BindTexture(GL_TEXTURE_2D, scene_tex);
    safe::ActiveTexture(GL_TEXTURE1);
    safe::BindTexture(GL_TEXTURE_2D, depth_tex);
    safe::ActiveTexture(GL_TEXTURE0);
    safe::UseProgram(prog);
    safe::Uniform1f(at_fog, safe::IsEnabled(GL_FOG) ? 1.0f : 0.0f);
    safe::Uniform4f(at_deep, body.depth.r, body.depth.g, body.depth.b, body.cover);
    safe::Uniform1f(at_below, body.below ? 1.0f : 0.0f);
    return true;
}

void WaterSurfaces::Done() const
{
    ShaderProg::UsePlain();
}
