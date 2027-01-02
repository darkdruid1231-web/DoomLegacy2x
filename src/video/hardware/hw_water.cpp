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

#include <algorithm>

#include "console.h"
#include "hardware/hw_cast.h"
#include "hardware/hw_water.h"
#include "hardware/oglshaders.h"

/// What a ray from a surface meets, in GLSL.  Needs uDepth and uScene.
static const char mirror_src[] =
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
    "}\n";

std::string WaterSurfaces::Mirror()
{
    return mirror_src;
}

/// The waves of each kind of water and the rings on it, in GLSL.  Needs uRipples, uWind, uTime, uRings and uMany.
static const char waves_src[] =
    "// a pond: hardly a breath on it\n"
    "vec2 PondWaves(vec2 w) {\n"
    "    return (texture(uRipples, w / 410.0 + uTime * vec2(0.006, 0.004)).xy +\n"
    "             texture(uRipples, w / 290.0 - uTime * vec2(0.005, 0.007)).xy - 1.0) * 0.012;\n"
    "}\n"
    "// a lake: long waves roll with the wind, and ripples run over them\n"
    "vec2 LakeWaves(vec2 w, float shore, float far_off) {\n"
    "    vec2 side = vec2(-uWind.y, uWind.x), d1 = normalize(uWind + side * 0.35), d2 = normalize(uWind - side * 0.5);\n"
    "    vec2 slope = d1 * cos(dot(w, d1) * 0.0105 - uTime * 0.9) * 0.020 + d2 * cos(dot(w, d2) * 0.017 - uTime * 1.2) * 0.014;\n"
    "    slope += (texture(uRipples, w / 520.0 - uWind * uTime * 0.045).xy - 0.5) * 0.10;\n"
    "    slope += (texture(uRipples, w / 230.0 - d2 * uTime * 0.11).xy - 0.5) * 0.06;\n"
    "    return slope * (0.3 + 0.7 * smoothstep(0.0, 300.0, shore)) / (1.0 + far_off / 3500.0);\n"
    "}\n"
    "// A river carries its waves along.  They would be torn apart where it runs faster than beside it, so\n"
    "// they start anew all the time, two sets by turns, each unseen while it starts.\n"
    "float RiverAge(int i) { return fract(uTime * 0.28 + 0.5 * float(i)); }\n"
    "vec2 RiverBack(vec2 flow, int i) { return flow * (RiverAge(i) - 0.5) * 430.0; }\n"
    "float RiverPart(int i) { return 1.0 - abs(2.0 * RiverAge(i) - 1.0); }\n"
    "vec3 RiverWaves(vec2 w, vec3 flow, float far_off) {\n"
    "    float speed = length(flow.xy), foam = 0.0, white = max(flow.z, 0.18 * min(speed, 1.4));\n"
    "    vec2 to = flow.xy / max(speed, 0.01), slope = vec2(0.0);\n"
    "    for (int i = 0; i < 2; i++) {\n"
    "        vec2 p = w - RiverBack(flow.xy, i) + float(i) * 91.0;\n"
    "        vec3 r = vec3(0.0);\n"
    "        for (int j = 0; j < 4; j++) r += texture(uRipples, (p + to * float(j) * 9.0) / 250.0).xyz;\n"
    "        slope += (r.xy * 0.25 - 0.5) * RiverPart(i);\n"
    "        foam += smoothstep(0.0, 0.16, r.z * 0.25 - 0.82 + 0.58 * white) * RiverPart(i);\n"
    "    }\n"
    "    slope *= 0.25 * (0.35 + 0.65 * min(speed, 1.5)) / (1.0 + far_off / 2500.0);\n"
    "    return vec3(slope, foam * min(1.0, 0.15 + 1.5 * white));\n"
    "}\n"
    "// what the rings do to the slope, and the light on them\n"
    "vec3 Rings(vec2 w) {\n"
    "    vec2 slope = vec2(0.0);\n"
    "    float crest = 0.0;\n"
    "    for (int i = 0; i < uMany; i++) {\n"
    "        vec2 out_ = w - uRings[i].xy;\n"
    "        float r = length(out_), x = r - uRings[i].z;\n"
    "        float wave = exp(-x * x / 220.0) * uRings[i].w;\n"
    "        slope += out_ / max(r, 1.0) * cos(x * 0.24) * wave;\n"
    "        crest += cos(x * 0.24 + 0.9) * wave;\n"
    "    }\n"
    "    return vec3(slope, crest);\n"
    "}\n";

std::string WaterSurfaces::Waves()
{
    return waves_src;
}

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
    "uniform sampler2D uFlow;    // where it goes, its foam, the way to the bank\n"
    "uniform sampler2D uRipples; // slopes of small waves, and a pattern for foam\n"
    "uniform int uKind;          // 0 as ever, 1 pond, 2 lake, 3 river\n"
    "uniform vec2 uWind;\n"
    "uniform vec4 uGrid;         // from the world to uFlow\n"
    "uniform vec4 uRings[12];    // where, how wide, how strong\n"
    "uniform int uMany;\n"
    "uniform vec2 uPicture;      // from the world to the picture\n"
    "in vec3 v_eye;\n"
    "in vec3 v_world;\n"
    "in vec4 v_color;\n"
    "in vec2 v_uv;\n";

static const char main_src[] =
    "void main() {\n"
    "    float far_off = length(v_eye);\n"
    "    vec3 view = -v_eye / far_off;\n"
    "    vec3 face = normalize(cross(dFdx(v_eye), dFdy(v_eye)));\n"
    "    vec3 up = normalize(mat3(gl_ModelViewMatrix) * vec3(0.0, 0.0, 1.0));\n"
    "    bool level = abs(dot(face, up)) > 0.5;\n"
    "    vec2 w = v_world.xy, slope;\n"
    "    vec4 tex, flow = uKind > 0 ? texture(uFlow, w * uGrid.zw + uGrid.xy) : vec4(0.0);\n"
    "    float shore = flow.a, foam = 0.0;\n"
    "    if (uKind == 1) {\n"
    "        slope = PondWaves(w);\n"
    "        tex = texture(tex0, v_uv + slope) * v_color;\n"
    "    } else if (uKind == 2) {\n"
    "        slope = LakeWaves(w, shore, far_off);\n"
    "        tex = texture(tex0, v_uv + slope * 0.9) * v_color;\n"
    "    } else if (uKind == 3) {\n"
    "        vec3 waves = RiverWaves(w, flow.xyz, far_off);\n"
    "        slope = waves.xy;\n"
    "        foam = waves.z;\n"
    "        tex = vec4(0.0);\n"
    "        for (int i = 0; i < 2; i++) tex += texture(tex0, v_uv - RiverBack(flow.xy, i) * uPicture) * RiverPart(i);\n"
    "        tex *= v_color;\n"
    "    } else {\n"
    "        // small waves, calmer far away where they would only flicker\n"
    "        slope = vec2(cos(w.x * 0.021 + w.y * 0.013 + uTime * 1.3) + cos(w.x * 0.047 - w.y * 0.031 - uTime * 1.9),\n"
    "                     cos(w.y * 0.025 - w.x * 0.011 + uTime * 1.1) + cos(w.y * 0.053 + w.x * 0.029 + uTime * 2.1));\n"
    "        slope *= 0.022 / (1.0 + far_off / 700.0);\n"
    "        tex = texture(tex0, v_uv + slope * 0.9) * v_color;\n"
    "    }\n"
    "    vec3 rings = Rings(w);\n"
    "    slope += rings.xy;\n"
    "    float crest = rings.z;\n"
    "    vec3 color = tex.rgb;\n"
    "    float cover = uDeep.a * (uKind == 1 ? 0.45 : uKind == 2 ? 0.75 : uKind == 3 ? 0.4 : 1.0), through;\n"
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
    "        if (uKind == 1) shine = min(0.97, shine * 1.15);\n"
    "        if (uKind == 3) shine *= 0.6;\n"
    "        // the deeper the water, the less is seen of what is in it\n"
    "        float depth = EyeDepth(texelFetch(uDepth, ivec2(gl_FragCoord.xy - uPort.xy), 0).r);\n"
    "        float way_down = max(0.0, far_off * (depth / -v_eye.z - 1.0));\n"
    "        float murk = 1.0 - exp(-way_down / (uKind == 1 ? 1100.0 : uKind == 3 ? 330.0 : 600.0));\n"
    "        vec3 ray = reflect(-view, n);\n"
    "        ray = normalize(ray + up * max(0.0, 0.02 - dot(ray, up)));\n"
    "        vec4 seen = Mirror(v_eye, ray);\n"
    "        shine *= seen.a;\n"
    "        color = mix(uDeep.rgb * murk, color, cover);\n"
    "        through = (1.0 - murk) * (1.0 - cover);\n"
    "        color = color * (1.0 - shine) + seen.rgb * shine;\n"
    "        through *= 1.0 - shine;\n"
    "        // the light on a ring, and the dark beside it\n"
    "        color = color * (1.0 + min(0.0, crest) * 2.5) + v_color.rgb * max(0.0, crest) * 1.5;\n"
    "        if (uKind == 1) { float wet = mix(0.72, 1.0, smoothstep(0.0, 50.0, shore)); color *= wet; through *= wet; }\n"
    "        color = mix(color, v_color.rgb * 0.86, foam);\n"
    "        through *= 1.0 - foam;\n"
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
    const std::string frag_text = std::string(frag_src) + mirror_src + waves_src + main_src;
    const GLuint vert = Part(GL_VERTEX_SHADER, vert_src), frag = Part(GL_FRAGMENT_SHADER, frag_text.c_str());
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
    const unsigned small[1] = {ripple_tex};
    if (ripple_tex)
        safe::DeleteTextures(1, small);
    ripple_tex = 0;
    for (const flow_t &f : flows)
    {
        const unsigned gone[1] = {f.tex};
        safe::DeleteTextures(1, gone);
    }
    flows.clear();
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
    safe::Uniform1i(safe::GetUniformLocation(id, "uFlow"), 3);
    safe::Uniform1i(safe::GetUniformLocation(id, "uRipples"), 4);
    at_kind = safe::GetUniformLocation(id, "uKind");
    at_wind = safe::GetUniformLocation(id, "uWind");
    at_grid = safe::GetUniformLocation(id, "uGrid");
    at_picture = safe::GetUniformLocation(id, "uPicture");
    at_rings = safe::GetUniformLocation(id, "uRings");
    at_many = safe::GetUniformLocation(id, "uMany");
    at_port = safe::GetUniformLocation(id, "uPort");
    at_fog = safe::GetUniformLocation(id, "uFog");
    at_time = safe::GetUniformLocation(id, "uTime");
    at_deep = safe::GetUniformLocation(id, "uDeep");
    at_below = safe::GetUniformLocation(id, "uBelow");
    return true;
}

static GLuint NewTexture()
{
    GLuint made[1] = {0};
    safe::GenTextures(1, made);
    for (const GLuint name : made)
        return name;
    return 0;
}

unsigned WaterSurfaces::Ripples()
{
    if (ripple_tex)
        return ripple_tex;
    const std::vector<byte> px = WaterRipples();
    ripple_tex = NewTexture();
    safe::BindTexture(GL_TEXTURE_2D, ripple_tex);
    safe::TexPixels(RIPPLES, RIPPLES, px);
    safe::GenerateMipmap(GL_TEXTURE_2D);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    return ripple_tex;
}

int WaterSurfaces::FlowTexture(const WaterFlow &flow)
{
    size_t i = 0;
    while (i < flows.size() && flows.at(i).sector != flow.sector)
        i++;
    if (i == flows.size())
        flows.push_back(flow_t());
    flow_t f = flows.at(i);
    if (f.tex && f.left == flow.left && f.low == flow.low && f.columns == flow.columns && f.rows == flow.rows)
        return int(i);
    f.sector = flow.sector;
    f.left = flow.left;
    f.low = flow.low;
    f.columns = flow.columns;
    f.rows = flow.rows;
    f.cell = flow.cell;
    if (!f.tex)
        f.tex = NewTexture();
    std::vector<float> px;
    for (const WaterFlow::spot_t &s : flow.spots)
    {
        px.push_back(s.x);
        px.push_back(s.y);
        px.push_back(s.foam);
        px.push_back(s.shore);
    }
    safe::ActiveTexture(GL_TEXTURE3);
    safe::BindTexture(GL_TEXTURE_2D, f.tex);
    safe::TexPixels(f.columns, f.rows, px);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    safe::ActiveTexture(GL_TEXTURE0);
    flows.at(i) = f;
    return int(i);
}

void WaterSurfaces::Begin(const int (&port)[4], float time, const std::vector<WaterRing> &all_rings)
{
    rings = all_rings;
    now = time;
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
        scene_tex = NewTexture();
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
    Ripples();
    safe::ActiveTexture(GL_TEXTURE0);

    safe::UseProgram(prog);
    safe::Uniform4f(at_port, x, y, w, h);
    safe::Uniform1f(at_time, time);
    ShaderProg::DisableShaders();
    drawing = true;
}

std::vector<float> WaterSurfaces::RingsOn(const std::vector<WaterRing> &all, float time, const std::vector<int> &sectors)
{
    std::vector<float> round;
    for (const WaterRing &r : all)
    {
        const float age = time - r.born / float(TICRATE);
        if (age < 0 || age > WaterRing::SECONDS || std::find(sectors.begin(), sectors.end(), r.sector) == sectors.end())
            continue;
        const float wide = age * WaterRing::SPEED, left = 1 - age / WaterRing::SECONDS;
        round.push_back(r.x);
        round.push_back(r.y);
        round.push_back(wide);
        round.push_back(0.2f * r.strength * left / (1 + wide / 160));
    }
    return round;
}

bool WaterSurfaces::Use(int number) const
{
    if (!drawing || number < 0 || size_t(number) >= bodies.size())
        return false;
    const body_t body = bodies.at(number);
    const bool flows_too = body.flow >= 0;
    if (flows_too)
    {
        const flow_t f = flows.at(body.flow);
        const float wide = 1 / (f.cell * f.columns), high = 1 / (f.cell * f.rows);
        safe::ActiveTexture(GL_TEXTURE4);
        safe::BindTexture(GL_TEXTURE_2D, ripple_tex);
        safe::ActiveTexture(GL_TEXTURE3);
        safe::BindTexture(GL_TEXTURE_2D, f.tex);
        safe::UseProgram(prog);
        safe::Uniform4f(at_grid, -f.left * wide, -f.low * high, wide, high);
        safe::Uniform2f(at_wind, body.wind_x, body.wind_y);
        safe::Uniform2f(at_picture, 1 / body.wide, -1 / body.high);
    }
    safe::ActiveTexture(GL_TEXTURE2);
    safe::BindTexture(GL_TEXTURE_2D, scene_tex);
    safe::ActiveTexture(GL_TEXTURE1);
    safe::BindTexture(GL_TEXTURE_2D, depth_tex);
    safe::ActiveTexture(GL_TEXTURE0);
    safe::UseProgram(prog);
    safe::Uniform1f(at_fog, safe::IsEnabled(GL_FOG) ? 1.0f : 0.0f);
    safe::Uniform4f(at_deep, body.depth.r, body.depth.g, body.depth.b, body.cover);
    const std::vector<float> round = RingsOn(rings, now, {body.sector});
    safe::Uniform1i(at_many, int(round.size() / 4));
    if (!round.empty())
        safe::Uniform4fv(at_rings, round);
    safe::Uniform1i(at_kind, flows_too ? body.kind : 0);
    safe::Uniform1f(at_below, body.below ? 1.0f : 0.0f);
    return true;
}

void WaterSurfaces::Done() const
{
    ShaderProg::UsePlain();
}
