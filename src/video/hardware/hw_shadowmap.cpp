// hw_shadowmap.cpp — Shadow map implementation (Phase 2.3)
#include "safe/gl.h"
#define GL_GLEXT_PROTOTYPES 1
#if defined(_WIN32) || defined(__MINGW32__)
#define GLEW_STATIC
#include <GL/glew.h>
#endif
#include <GL/gl.h>
#include <GL/glext.h>
#include <cmath>
#include <cstring>
#include "hardware/hw_shadowmap.h"
#include "doomdef.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

ShadowMap shadowmap;

// ---------------------------------------------------------------------------
// Depth-only shaders
// ---------------------------------------------------------------------------
static const char *depth_vert_src =
    "#version 330 compatibility\n"
    "layout(location=0) in vec4 aPosition;\n"
    "uniform mat4 uLightMVP;\n"
    "void main() {\n"
    "    gl_Position = uLightMVP * aPosition;\n"
    "}\n";

static const char *depth_frag_src =
    "#version 330 compatibility\n"
    "void main() {}\n";   // depth writes happen automatically

// ---------------------------------------------------------------------------
ShadowMap::ShadowMap()
    : fbo_ready(false), res(DEFAULT_RES), fbo(0), depth_tex(0),
      depth_prog(0), loc_lightmvp(-1)
{
    memset(light_vp, 0, sizeof(light_vp));
}

ShadowMap::~ShadowMap() { Destroy(); }

bool ShadowMap::Init(int resolution)
{
    Destroy();
    res = resolution;

    // Depth texture with PCF comparison mode
    safe::GenTextures(1, &depth_tex);
    safe::BindTexture(GL_TEXTURE_2D, depth_tex);
    safe::TexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, res, res, 0,
                 GL_DEPTH_COMPONENT, GL_FLOAT, NULL);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    // Border = 1.0: outside shadow frustum → fully lit (no false shadow)
    static const GLfloat border[] = { 1.0f, 1.0f, 1.0f, 1.0f };
    safe::TexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);
    // PCF hardware comparison: sampler2DShadow uses GL_COMPARE_REF_TO_TEXTURE
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    safe::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    safe::BindTexture(GL_TEXTURE_2D, 0);

    // Depth-only FBO
    safe::GenFramebuffers(1, &fbo);
    safe::BindFramebuffer(GL_FRAMEBUFFER, fbo);
    safe::FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                           GL_TEXTURE_2D, depth_tex, 0);
    safe::DrawBuffer(GL_NONE);
    safe::ReadBuffer(GL_NONE);
    GLenum status = safe::CheckFramebufferStatus(GL_FRAMEBUFFER);
    safe::BindFramebuffer(GL_FRAMEBUFFER, 0);

    if (status != GL_FRAMEBUFFER_COMPLETE)
    {
        CONS_Printf("ShadowMap: depth FBO incomplete (0x%x).\n", status);
        Destroy();
        return false;
    }

    // Compile depth-only GLSL program
    auto compile = [](GLenum type, const char *src) -> GLuint {
        GLuint sh = safe::CreateShader(type);
        safe::ShaderSource(sh, 1, &src, NULL);
        safe::CompileShader(sh);
        GLint ok = 0;
        safe::GetShaderiv(sh, GL_COMPILE_STATUS, &ok);
        if (!ok) { safe::DeleteShader(sh); return 0; }
        return sh;
    };

    GLuint vs = compile(GL_VERTEX_SHADER,   depth_vert_src);
    GLuint fs = compile(GL_FRAGMENT_SHADER, depth_frag_src);
    if (!vs || !fs)
    {
        if (vs) safe::DeleteShader(vs);
        if (fs) safe::DeleteShader(fs);
        CONS_Printf("ShadowMap: depth shader compilation failed.\n");
        Destroy(); return false;
    }

    depth_prog = safe::CreateProgram();
    safe::AttachShader(depth_prog, vs);
    safe::AttachShader(depth_prog, fs);
    safe::LinkProgram(depth_prog);
    safe::DeleteShader(vs);
    safe::DeleteShader(fs);

    GLint ok = 0;
    safe::GetProgramiv(depth_prog, GL_LINK_STATUS, &ok);
    if (!ok)
    {
        CONS_Printf("ShadowMap: depth program link failed.\n");
        Destroy(); return false;
    }

    loc_lightmvp = safe::GetUniformLocation(depth_prog, "uLightMVP");
    fbo_ready = true;
    CONS_Printf("ShadowMap: %dx%d shadow map ready.\n", res, res);
    return true;
}

void ShadowMap::Destroy()
{
    if (depth_prog) { safe::DeleteProgram(depth_prog); depth_prog = 0; }
    if (fbo)        { safe::DeleteFramebuffers(1, &fbo); fbo = 0; }
    if (depth_tex)  { safe::DeleteTextures(1, &depth_tex); depth_tex = 0; }
    fbo_ready = false;
}

// ---------------------------------------------------------------------------
// Matrix helpers (column-major, matching OpenGL convention)
// ---------------------------------------------------------------------------

void ShadowMap::Mat4LookAt(GLfloat *m,
                           float ex, float ey, float ez,
                           float cx, float cy, float cz)
{
    // forward = normalize(eye - center)  (we look down -Z)
    float fx = ex-cx, fy = ey-cy, fz = ez-cz;
    float fl = sqrtf(fx*fx + fy*fy + fz*fz);
    if (fl < 1e-6f) { fz = 1.0f; fl = 1.0f; }
    fx /= fl; fy /= fl; fz /= fl;

    // Choose an up vector that is not parallel to forward
    float upx = 0.0f, upy = 0.0f, upz = 1.0f;
    if (fabsf(fz) > 0.99f) { upx = 1.0f; upz = 0.0f; }

    // right = normalize(up × forward)
    float rx = upy*fz - upz*fy,  ry = upz*fx - upx*fz,  rz = upx*fy - upy*fx;
    float rl = sqrtf(rx*rx + ry*ry + rz*rz);
    if (rl < 1e-6f) rl = 1.0f;
    rx /= rl; ry /= rl; rz /= rl;

    // true up = forward × right
    float vx = fy*rz - fz*ry,  vy = fz*rx - fx*rz,  vz = fx*ry - fy*rx;

    // Column-major: col0=(rx,vx,fx,0), col1=(ry,vy,fy,0), col2=(rz,vz,fz,0), col3=(tx,ty,tz,1)
    m[0]=rx; m[4]=ry; m[8] =rz; m[12]=-(rx*ex + ry*ey + rz*ez);
    m[1]=vx; m[5]=vy; m[9] =vz; m[13]=-(vx*ex + vy*ey + vz*ez);
    m[2]=fx; m[6]=fy; m[10]=fz; m[14]=-(fx*ex + fy*ey + fz*ez);
    m[3]=0;  m[7]=0;  m[11]=0;  m[15]=1.0f;
}

void ShadowMap::Mat4Perspective(GLfloat *m, float fovY_deg, float aspect,
                                float nearZ, float farZ)
{
    float f = 1.0f / tanf(fovY_deg * (float)(M_PI / 360.0));
    memset(m, 0, 16 * sizeof(GLfloat));
    m[0]  =  f / aspect;
    m[5]  =  f;
    m[10] =  (farZ + nearZ) / (nearZ - farZ);
    m[11] = -1.0f;
    m[14] =  (2.0f * farZ * nearZ) / (nearZ - farZ);
}

void ShadowMap::Mat4Mul(GLfloat *result, const GLfloat *A, const GLfloat *B)
{
    for (int col = 0; col < 4; col++)
        for (int row = 0; row < 4; row++) {
            float sum = 0.0f;
            for (int k = 0; k < 4; k++)
                sum += A[k*4 + row] * B[col*4 + k];
            result[col*4 + row] = sum;
        }
}

// ---------------------------------------------------------------------------
// Pass management
// ---------------------------------------------------------------------------

void ShadowMap::BeginPass(float lx, float ly, float lz,
                          float tx, float ty, float tz,
                          float light_radius)
{
    if (!fbo_ready) return;

    // Build light-space view-projection matrix
    GLfloat view[16]{}, proj[16]{}, vp[16]{};
    Mat4LookAt(view, lx, ly, lz, tx, ty, tz);

    float nearZ = 8.0f;
    float farZ  = (light_radius > nearZ * 2.0f) ? light_radius : nearZ * 2.0f;
    Mat4Perspective(proj, 90.0f, 1.0f, nearZ, farZ);
    Mat4Mul(vp, proj, view);

    // Bias matrix: NDC [-1,1]³ → texture coords [0,1]³ (column-major)
    static const GLfloat bias[16] = {
        0.5f, 0.0f, 0.0f, 0.0f,
        0.0f, 0.5f, 0.0f, 0.0f,
        0.0f, 0.0f, 0.5f, 0.0f,
        0.5f, 0.5f, 0.5f, 1.0f
    };
    Mat4Mul(light_vp, bias, vp);  // shadow matrix = bias * proj * view

    // Bind shadow FBO
    safe::BindFramebuffer(GL_FRAMEBUFFER, fbo);
    safe::Viewport(0, 0, res, res);
    safe::Clear(GL_DEPTH_BUFFER_BIT);

    // Depth-only state
    safe::ColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    safe::Enable(GL_DEPTH_TEST);
    safe::DepthFunc(GL_LESS);
    safe::Enable(GL_CULL_FACE);
    safe::CullFace(GL_FRONT);   // Render back faces → reduces peter-panning artefacts
    safe::Enable(GL_POLYGON_OFFSET_FILL);
    safe::PolygonOffset(2.0f, 4.0f);

    // Activate depth shader and upload raw vp (bias NOT included — shader does raw projection)
    safe::UseProgram(depth_prog);
    if (loc_lightmvp >= 0)
        safe::UniformMatrix4fv(loc_lightmvp, 1, GL_FALSE, vp);
}

void ShadowMap::EndPass(GLuint restore_fbo, int vpW, int vpH)
{
    if (!fbo_ready) return;

    safe::UseProgram(0);
    safe::Disable(GL_POLYGON_OFFSET_FILL);
    safe::PolygonOffset(0.0f, 0.0f);
    safe::CullFace(GL_BACK);
    safe::ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

    safe::BindFramebuffer(GL_FRAMEBUFFER, restore_fbo);
    safe::Viewport(0, 0, vpW, vpH);
}

// ===========================================================================
// CubeShadowMap — Phase 3.2 omnidirectional point-light shadow maps
// ===========================================================================

CubeShadowMap cube_shadow_pool[CubeShadowMap::MAX_INSTANCES];

// ---------------------------------------------------------------------------
// Cube depth-pass shaders
// ---------------------------------------------------------------------------

// Vertex: transforms by light MVP and passes world-space position through.
// layout(location=0) is attribute 0 = gl_Vertex in compat mode (glVertex3f).
static const char *cube_depth_vert_src =
    "#version 330 compatibility\n"
    "layout(location=0) in vec4 aPosition;\n"
    "uniform mat4 uLightMVP;\n"
    "out vec3 v_worldpos;\n"
    "void main() {\n"
    "    v_worldpos  = aPosition.xyz;\n"
    "    gl_Position = uLightMVP * aPosition;\n"
    "}\n";

// Fragment: writes normalized linear distance to the R32F colour attachment.
// Clearing the attachment to 1.0 before each face means "fully lit at max range".
static const char *cube_depth_frag_src =
    "#version 330 compatibility\n"
    "in vec3 v_worldpos;\n"
    "uniform vec3  uLightPos;\n"
    "uniform float uLightRadius;\n"
    "layout(location=0) out float fragLinearDepth;\n"
    "void main() {\n"
    "    float dist = length(v_worldpos - uLightPos) / uLightRadius;\n"
    "    fragLinearDepth = clamp(dist, 0.0, 1.0);\n"
    "}\n";

// ---------------------------------------------------------------------------
// Face look/up directions — must match OpenGL cube-map sampling convention
// (face order: +X, -X, +Y, -Y, +Z, -Z  = GL_TEXTURE_CUBE_MAP_POSITIVE_X + 0..5)
// ---------------------------------------------------------------------------
const CubeShadowMap::FaceDir CubeShadowMap::s_face_dirs[6] = {
    { 1, 0, 0,   0,-1, 0},   // +X: look +X, up -Y
    {-1, 0, 0,   0,-1, 0},   // -X: look -X, up -Y
    { 0, 1, 0,   0, 0, 1},   // +Y: look +Y, up +Z
    { 0,-1, 0,   0, 0,-1},   // -Y: look -Y, up -Z
    { 0, 0, 1,   0,-1, 0},   // +Z: look +Z, up -Y
    { 0, 0,-1,   0,-1, 0},   // -Z: look -Z, up -Y
};

// ---------------------------------------------------------------------------
// CubeShadowMap helpers
// ---------------------------------------------------------------------------

GLuint CubeShadowMap::CompileShader(GLenum type, const char *src)
{
    GLuint sh = safe::CreateShader(type);
    safe::ShaderSource(sh, 1, &src, NULL);
    safe::CompileShader(sh);
    GLint ok = GL_FALSE;
    safe::GetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) { safe::DeleteShader(sh); return 0; }
    return sh;
}

void CubeShadowMap::Mat4LookAt(GLfloat *m,
                                float ex, float ey, float ez,
                                float cx, float cy, float cz,
                                float ux, float uy, float uz)
{
    // forward = normalize(eye - center)  (camera looks down -Z)
    float fx = ex-cx, fy = ey-cy, fz = ez-cz;
    float fl = sqrtf(fx*fx + fy*fy + fz*fz);
    if (fl < 1e-6f) { fz = 1.0f; fl = 1.0f; }
    fx /= fl; fy /= fl; fz /= fl;

    // right = normalize(up × forward)
    float rx = uy*fz - uz*fy, ry = uz*fx - ux*fz, rz = ux*fy - uy*fx;
    float rl = sqrtf(rx*rx + ry*ry + rz*rz);
    if (rl < 1e-6f) rl = 1.0f;
    rx /= rl; ry /= rl; rz /= rl;

    // true up = forward × right
    float vx = fy*rz - fz*ry, vy = fz*rx - fx*rz, vz = fx*ry - fy*rx;

    // Column-major view matrix
    m[0]=rx; m[4]=ry; m[8] =rz; m[12]=-(rx*ex + ry*ey + rz*ez);
    m[1]=vx; m[5]=vy; m[9] =vz; m[13]=-(vx*ex + vy*ey + vz*ez);
    m[2]=fx; m[6]=fy; m[10]=fz; m[14]=-(fx*ex + fy*ey + fz*ez);
    m[3]=0;  m[7]=0;  m[11]=0;  m[15]=1.0f;
}

void CubeShadowMap::Mat4Perspective(GLfloat *m, float fovY_deg, float aspect,
                                     float nearZ, float farZ)
{
    float f = 1.0f / tanf(fovY_deg * (float)(M_PI / 360.0));
    memset(m, 0, 16 * sizeof(GLfloat));
    m[0]  =  f / aspect;
    m[5]  =  f;
    m[10] =  (farZ + nearZ) / (nearZ - farZ);
    m[11] = -1.0f;
    m[14] =  (2.0f * farZ * nearZ) / (nearZ - farZ);
}

void CubeShadowMap::Mat4Mul(GLfloat *out, const GLfloat *A, const GLfloat *B)
{
    for (int col = 0; col < 4; col++)
        for (int row = 0; row < 4; row++) {
            float sum = 0.0f;
            for (int k = 0; k < 4; k++)
                sum += A[k*4 + row] * B[col*4 + k];
            out[col*4 + row] = sum;
        }
}

// ---------------------------------------------------------------------------
// CubeShadowMap constructor / destructor
// ---------------------------------------------------------------------------

CubeShadowMap::CubeShadowMap()
    : fbo_ready(false), res(DEFAULT_RES), cube_tex(0), depth_rbo(0),
      depth_prog(0), loc_lightmvp(-1), loc_lightpos(-1), loc_lightradius(-1),
      cur_lx(0), cur_ly(0), cur_lz(0), cur_radius(256.0f)
{
    memset(face_fbo, 0, sizeof(face_fbo));
}

CubeShadowMap::~CubeShadowMap() { Destroy(); }

// ---------------------------------------------------------------------------
// Init / Destroy
// ---------------------------------------------------------------------------

bool CubeShadowMap::Init(int resolution)
{
    Destroy();
    res = resolution;

    // --- Cube colour texture: GL_R32F, one face per image target ---
    safe::GenTextures(1, &cube_tex);
    safe::BindTexture(GL_TEXTURE_CUBE_MAP, cube_tex);
    for (int f = 0; f < 6; f++)
    {
        safe::TexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + f,
                     0, GL_R32F, res, res, 0, GL_RED, GL_FLOAT, NULL);
    }
    safe::TexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    safe::TexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    safe::TexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    safe::TexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    safe::TexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    safe::BindTexture(GL_TEXTURE_CUBE_MAP, 0);

    // --- Shared depth renderbuffer for all 6 faces ---
    safe::GenRenderbuffers(1, &depth_rbo);
    safe::BindRenderbuffer(GL_RENDERBUFFER, depth_rbo);
    safe::RenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, res, res);
    safe::BindRenderbuffer(GL_RENDERBUFFER, 0);

    // --- One FBO per face: colour = that cube face, depth = shared RBO ---
    for (int f = 0; f < 6; f++)
    {
        safe::GenFramebuffers(1, &face_fbo[f]);
        safe::BindFramebuffer(GL_FRAMEBUFFER, face_fbo[f]);
        safe::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, cube_tex, 0);
        safe::FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                                  GL_RENDERBUFFER, depth_rbo);
        GLenum draw = GL_COLOR_ATTACHMENT0;
        safe::DrawBuffers(1, &draw);

        GLenum st = safe::CheckFramebufferStatus(GL_FRAMEBUFFER);
        if (st != GL_FRAMEBUFFER_COMPLETE)
        {
            CONS_Printf("CubeShadowMap: face %d FBO incomplete (0x%x).\n", f, st);
            safe::BindFramebuffer(GL_FRAMEBUFFER, 0);
            Destroy();
            return false;
        }
    }
    safe::BindFramebuffer(GL_FRAMEBUFFER, 0);

    // --- Compile depth GLSL program ---
    GLuint vs = CompileShader(GL_VERTEX_SHADER,   cube_depth_vert_src);
    GLuint fs = CompileShader(GL_FRAGMENT_SHADER, cube_depth_frag_src);
    if (!vs || !fs)
    {
        if (vs) safe::DeleteShader(vs);
        if (fs) safe::DeleteShader(fs);
        CONS_Printf("CubeShadowMap: depth shader failed to compile.\n");
        Destroy();
        return false;
    }

    depth_prog = safe::CreateProgram();
    safe::AttachShader(depth_prog, vs);
    safe::AttachShader(depth_prog, fs);
    safe::LinkProgram(depth_prog);
    safe::DeleteShader(vs);
    safe::DeleteShader(fs);

    GLint ok = GL_FALSE;
    safe::GetProgramiv(depth_prog, GL_LINK_STATUS, &ok);
    if (!ok)
    {
        CONS_Printf("CubeShadowMap: depth program link failed.\n");
        Destroy();
        return false;
    }

    loc_lightmvp    = safe::GetUniformLocation(depth_prog, "uLightMVP");
    loc_lightpos    = safe::GetUniformLocation(depth_prog, "uLightPos");
    loc_lightradius = safe::GetUniformLocation(depth_prog, "uLightRadius");

    fbo_ready = true;
    CONS_Printf("CubeShadowMap: %dx%d cube shadow map ready.\n", res, res);
    return true;
}

void CubeShadowMap::Destroy()
{
    if (depth_prog) { safe::DeleteProgram(depth_prog); depth_prog = 0; }
    for (int f = 0; f < 6; f++)
        if (face_fbo[f]) { safe::DeleteFramebuffers(1, &face_fbo[f]); face_fbo[f] = 0; }
    if (depth_rbo) { safe::DeleteRenderbuffers(1, &depth_rbo); depth_rbo = 0; }
    if (cube_tex)  { safe::DeleteTextures(1, &cube_tex);  cube_tex  = 0; }
    loc_lightmvp = loc_lightpos = loc_lightradius = -1;
    fbo_ready = false;
}

// ---------------------------------------------------------------------------
// Pass management
// ---------------------------------------------------------------------------

void CubeShadowMap::BeginCube(float lx, float ly, float lz, float light_radius)
{
    cur_lx = lx; cur_ly = ly; cur_lz = lz;
    cur_radius = (light_radius > 1.0f) ? light_radius : 1.0f;

    // Set depth/rasterizer state shared by all 6 face passes.
    safe::Enable(GL_DEPTH_TEST);
    safe::DepthFunc(GL_LESS);
    safe::DepthMask(GL_TRUE);
    safe::Enable(GL_CULL_FACE);
    safe::CullFace(GL_FRONT);          // front-face cull reduces self-shadowing
    safe::Enable(GL_POLYGON_OFFSET_FILL);
    safe::PolygonOffset(2.0f, 4.0f);
    safe::ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
}

void CubeShadowMap::BeginFacePass(int face)
{
    if (!fbo_ready || face < 0 || face >= 6) return;

    const FaceDir &d = s_face_dirs[face];

    // Build 90° perspective + look-at view for this face.
    float tx = cur_lx + d.dx, ty = cur_ly + d.dy, tz = cur_lz + d.dz;
    GLfloat view[16]{}, proj[16]{}, vp[16]{};
    Mat4LookAt(view, cur_lx, cur_ly, cur_lz, tx, ty, tz, d.ux, d.uy, d.uz);

    float nearZ = 4.0f;
    float farZ  = (cur_radius > nearZ * 2.0f) ? cur_radius : nearZ * 2.0f;
    Mat4Perspective(proj, 90.0f, 1.0f, nearZ, farZ);
    Mat4Mul(vp, proj, view);

    safe::BindFramebuffer(GL_FRAMEBUFFER, face_fbo[face]);
    safe::Viewport(0, 0, res, res);
    // Clear linear depth to 1.0 (= full radius = fully lit) and reset depth buffer.
    safe::ClearColor(1.0f, 0.0f, 0.0f, 0.0f);
    safe::Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    safe::UseProgram(depth_prog);
    if (loc_lightmvp    >= 0) safe::UniformMatrix4fv(loc_lightmvp, 1, GL_FALSE, vp);
    if (loc_lightpos    >= 0) safe::Uniform3f(loc_lightpos, cur_lx, cur_ly, cur_lz);
    if (loc_lightradius >= 0) safe::Uniform1f(loc_lightradius, cur_radius);
}

void CubeShadowMap::EndCube(GLuint restore_fbo, int vpW, int vpH)
{
    if (!fbo_ready) return;
    safe::UseProgram(0);
    safe::Disable(GL_POLYGON_OFFSET_FILL);
    safe::PolygonOffset(0.0f, 0.0f);
    safe::CullFace(GL_BACK);
    safe::ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    safe::BindFramebuffer(GL_FRAMEBUFFER, restore_fbo);
    safe::Viewport(0, 0, vpW, vpH);
}
