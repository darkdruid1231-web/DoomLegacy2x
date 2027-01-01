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
/// \brief Smoke, fireballs and explosions that fade where they touch something, without a hard edge.
///
/// A flat picture that cuts a wall ends in a line.  But smoke is round: here a sprite reaches some way
/// behind its picture, and the deeper that is in a wall or a floor the less is seen of it.

#include "safe/gl.h"
#include <GL/glew.h>

#include "hardware/hw_cast.h"
#include "hardware/hw_soft.h"
#include "hardware/oglshaders.h"

namespace soft
{

static const char *vert_src =
    "#version 330 compatibility\n"
    "out vec3 v_eye;\n"
    "out vec4 v_color;\n"
    "out vec3 v_uv;\n"
    "void main() {\n"
    "    v_eye = (gl_ModelViewMatrix * gl_Vertex).xyz;\n"
    "    v_color = gl_Color;\n"
    "    v_uv = gl_MultiTexCoord0.xyz;\n"
    "    gl_Position = ftransform();\n"
    "}\n";

static const char *frag_src =
    "#version 330 compatibility\n"
    "layout(location=0) out vec4 fragColor;\n"
    "layout(location=1) out vec4 gNormal;\n"
    "layout(location=2) out vec4 gAlbedo;\n"
    "uniform sampler2D tex0;\n"
    "uniform sampler2D uDepth;\n"
    "uniform vec2 uPort;\n"
    "uniform float uFog;\n"
    "in vec3 v_eye;\n"
    "in vec4 v_color;\n"
    "in vec3 v_uv;\n"
    "void main() {\n"
    "    float depth = texelFetch(uDepth, ivec2(gl_FragCoord.xy - uPort), 0).r * 2.0 - 1.0;\n"
    "    float level = gl_ProjectionMatrix[3][2] / (depth + gl_ProjectionMatrix[2][2]);\n" // how far away it is there
    "    float seen = clamp(1.0 + (level + v_eye.z) / v_uv.z, 0.0, 1.0);\n"
    "    vec4 c = texture(tex0, v_uv.xy) * v_color;\n"
    "    c.a *= seen * seen * (3.0 - 2.0 * seen);\n"
    "    float f = clamp(exp(-gl_Fog.density * uFog * abs(v_eye.z)), 0.0, 1.0);\n"
    "    fragColor = vec4(mix(gl_Fog.color.rgb, c.rgb, f), c.a);\n"
    "    gNormal = vec4(0.0);\n"               // what is behind keeps its own
    "    gAlbedo = vec4(0.0, 0.0, 0.0, c.a);\n" // and is lit less
    "}\n";

static ShaderProg *prog;
static bool tried = false;
static unsigned depth_tex;
static GLint at_port, at_fog;

void ForgetGL()
{
    delete prog;
    prog = NULL;
    tried = false;
}

bool Begin(const int port[4])
{
    if (!tried)
    {
        tried = true;
        if (!GLEW_VERSION_3_3)
            return false;
        Shader *v = new Shader("soft_vert", vert_src, true), *f = new Shader("soft_frag", frag_src, false);
        if (!v->IsReady() || !f->IsReady())
            return false;
        prog = new ShaderProg("soft");
        prog->AttachShader(v);
        prog->AttachShader(f);
        prog->Link();
        prog->Use();
        const GLuint id = prog->GetID();
        safe::Uniform1i(safe::GetUniformLocation(id, "tex0"), 0);
        safe::Uniform1i(safe::GetUniformLocation(id, "uDepth"), 1);
        at_port = safe::GetUniformLocation(id, "uPort");
        at_fog = safe::GetUniformLocation(id, "uFog");
    }
    if (!prog)
        return false;
    depth_tex = cast::CopyDepth(port);
    prog->Use();
    safe::Uniform2f(at_port, port[0], port[1]);
    ShaderProg::DisableShaders();
    return true;
}

void Use()
{
    safe::ActiveTexture(GL_TEXTURE1);
    safe::BindTexture(GL_TEXTURE_2D, depth_tex);
    safe::ActiveTexture(GL_TEXTURE0);
    prog->Use();
    safe::Uniform1f(at_fog, safe::IsEnabled(GL_FOG) ? 1.0f : 0.0f);
    safe::Disable(GL_DEPTH_TEST); // the shader does it, and it must not leave a depth: only a part is seen
}

void Done()
{
    safe::Enable(GL_DEPTH_TEST);
    ShaderProg::UsePlain();
}

} // namespace soft
