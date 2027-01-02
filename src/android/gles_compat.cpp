// OpenGL ES 3 compatibility for the desktop OpenGL renderer.
// Immediate mode, the matrix stack, GLU, fog, alpha test and client arrays
// are filled in here. Desktop builds do not compile this file.

#include "gles_compat.h"

#include <GLES3/gl3.h>
#include <ctype.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <map>
#include <string>
#include <utility>
#include <vector>

#ifndef GL_TEXTURE_SWIZZLE_R
#define GL_TEXTURE_SWIZZLE_R 0x8E42
#define GL_TEXTURE_SWIZZLE_G 0x8E43
#define GL_TEXTURE_SWIZZLE_B 0x8E44
#define GL_TEXTURE_SWIZZLE_A 0x8E45
#endif

extern "C" {
GLenum glewInit(void) { return GLEW_OK; }
const GLubyte *glewGetErrorString(GLenum) { return reinterpret_cast<const GLubyte *>(""); }
}

namespace
{

const int kStack = 32;
const int kImmMax = 65536;

struct Mat4
{
    float m[16];
};

struct ClientArray
{
    bool on;
    GLint size;
    GLenum type;
    GLsizei stride;
    const void *ptr;
    GLuint buffer;
};

struct ImmVert
{
    float x, y, z, w;
    float r, g, b, a;
    float s, t, p, q;
    float nx, ny, nz;
};

struct TexInfo
{
    GLsizei w, h;
    GLenum internal_format; // what the program asked for
    bool mips;
    GLint min_filter; // what the program asked for: GLES reads black from a texture that lacks its smaller pictures
};

struct AttribSave
{
    GLbitfield bits;
    bool texture, alpha, fog, lighting, blend, depth, cull, scissor, polyoff;
    GLfloat color[4];
    GLenum texenv;
    GLenum alphafunc;
    GLclampf alpharef;
    GLint blend_func[4], depth_func, cull_face, front_face, viewport[4], scissor_box[4];
    GLboolean depth_mask, color_mask[4];
    GLfloat poly_factor, poly_units, clear[4];
};

Mat4 ident()
{
    Mat4 r;
    memset(r.m, 0, sizeof(r.m));
    r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.f;
    return r;
}

Mat4 mul(const Mat4 &a, const Mat4 &b)
{
    Mat4 r;
    for (int c = 0; c < 4; c++)
        for (int row = 0; row < 4; row++)
            r.m[c * 4 + row] = a.m[0 * 4 + row] * b.m[c * 4 + 0] + a.m[1 * 4 + row] * b.m[c * 4 + 1] +
                               a.m[2 * 4 + row] * b.m[c * 4 + 2] + a.m[3 * 4 + row] * b.m[c * 4 + 3];
    return r;
}

bool ready = false;
bool has_anisotropy = false;
bool can_draw_float = false; // textures with half floats can be drawn into
GLuint default_vao = 0, imm_vbo = 0, client_vbo[4] = {0, 0, 0, 0}, quad_ebo = 0, ff_prog = 0;
GLuint current_prog = 0, current_vao = 0, array_buffer = 0, element_buffer = 0;
GLenum matrix_mode = GL_MODELVIEW;
Mat4 mv = ident(), proj = ident(), texm = ident();
Mat4 mv_stack[kStack], proj_stack[kStack], tex_stack[kStack];
int mv_sp = 0, proj_sp = 0, tex_sp = 0;
GLfloat cur_color[4] = {1, 1, 1, 1};
GLfloat cur_uv[4] = {0, 0, 0, 1};
GLfloat cur_n[3] = {0, 0, 1};
bool cap_texture = true, cap_alpha = false, cap_fog = false, cap_lighting = false;
GLenum alphafunc = GL_GEQUAL;
GLclampf alpharef = 0.5f;
GLenum texenv = GL_MODULATE;
GLenum fog_mode = GL_EXP;
GLfloat fog_density = 1.f, fog_start = 0.f, fog_end = 1.f;
GLfloat fog_color[4] = {0, 0, 0, 1};
GLfloat point_size = 1.f;
bool imm_on = false;
GLenum imm_mode = GL_TRIANGLES;
std::vector<ImmVert> imm;
ClientArray arr_v = {}, arr_c = {}, arr_n = {}, arr_t[8] = {};
int client_tex = 0;
GLuint bound_tex[32] = {};
int active_unit = 0;
std::map<GLuint, TexInfo> texinfo;
std::vector<AttribSave> attrib_stack;
std::string extensions;
std::string rewrite_keep;

// glGetUniformLocation is a round trip on the emulator, and a texture redraw
// asks for the same names on every pass. Keep the answers for each program.
struct CompatLocs
{
    GLint mv, pr, mvp, fogc, fogd, fogs, foge, fogon, alphaon, alpharef, alphafn, texon, texenv, tex, point;
    bool any;
};
std::map<GLuint, CompatLocs> compat_locs;

GLuint bound_texture() { return bound_tex[active_unit]; }

Mat4 *current_matrix()
{
    if (matrix_mode == GL_PROJECTION)
        return &proj;
    if (matrix_mode == GL_TEXTURE)
        return &texm;
    return &mv;
}

void load_ident(Mat4 *m) { *m = ident(); }

GLuint compile_one(GLenum type, const char *src)
{
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, 0);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok)
    {
        char log[1024];
        glGetShaderInfoLog(s, sizeof(log), 0, log);
        fprintf(stderr, "GLES compat shader: %s\n", log);
    }
    return s;
}

void make_fixed_program()
{
    static const char *vs =
        "#version 300 es\n"
        "precision highp float;\n"
        "layout(location=0) in vec4 dl_Vertex;\n"
        "layout(location=2) in vec3 dl_Normal;\n"
        "layout(location=3) in vec4 dl_Color;\n"
        "layout(location=8) in vec4 dl_MultiTexCoord0;\n"
        "uniform mat4 dl_MVP;\n"
        "uniform float dl_PointSize;\n"
        "out vec4 v_color;\n"
        "out vec2 v_uv;\n"
        "out float v_eye_z;\n"
        "uniform mat4 dl_ModelView;\n"
        "void main() {\n"
        "    v_color = dl_Color;\n"
        "    v_uv = dl_MultiTexCoord0.xy;\n"
        "    v_eye_z = (dl_ModelView * dl_Vertex).z;\n"
        "    gl_Position = dl_MVP * dl_Vertex;\n"
        "    gl_PointSize = dl_PointSize;\n"
        "}\n";
    static const char *fs =
        "#version 300 es\n"
        "precision highp float;\n"
        "uniform sampler2D dl_Tex0;\n"
        "uniform int dl_TexOn;\n"
        "uniform int dl_TexEnv;\n"
        "uniform int dl_AlphaOn;\n"
        "uniform int dl_AlphaFn;\n"
        "uniform float dl_AlphaRef;\n"
        "uniform int dl_FogOn;\n"
        "uniform vec4 dl_FogColor;\n"
        "uniform float dl_FogDensity;\n"
        "in vec4 v_color;\n"
        "in vec2 v_uv;\n"
        "in float v_eye_z;\n"
        "layout(location=0) out vec4 fragColor;\n"
        "void main() {\n"
        "    vec4 c = v_color;\n"
        "    if (dl_TexOn != 0) {\n"
        "        vec4 t = texture(dl_Tex0, v_uv);\n"
        "        if (dl_TexEnv == 1) c = t;\n"          // REPLACE
        "        else if (dl_TexEnv == 2) c = vec4(c.rgb + t.rgb, c.a * t.a);\n" // ADD
        "        else c = c * t;\n"                     // MODULATE
        "    }\n"
        "    if (dl_AlphaOn != 0) {\n"
        "        bool pass = true;\n"
        "        if (dl_AlphaFn == 0) pass = c.a < dl_AlphaRef;\n"
        "        else if (dl_AlphaFn == 1) pass = c.a <= dl_AlphaRef;\n"
        "        else if (dl_AlphaFn == 2) pass = abs(c.a - dl_AlphaRef) < 0.001;\n"
        "        else if (dl_AlphaFn == 3) pass = c.a > dl_AlphaRef;\n"
        "        else if (dl_AlphaFn == 4) pass = c.a >= dl_AlphaRef;\n"
        "        if (!pass) discard;\n"
        "    }\n"
        "    if (dl_FogOn != 0) {\n"
        "        float f = clamp(exp(-dl_FogDensity * abs(v_eye_z)), 0.0, 1.0);\n"
        "        c.rgb = mix(dl_FogColor.rgb, c.rgb, f);\n"
        "    }\n"
        "    fragColor = c;\n"
        "}\n";
    GLuint v = compile_one(GL_VERTEX_SHADER, vs);
    GLuint f = compile_one(GL_FRAGMENT_SHADER, fs);
    ff_prog = glCreateProgram();
    glAttachShader(ff_prog, v);
    glAttachShader(ff_prog, f);
    glLinkProgram(ff_prog);
    glDeleteShader(v);
    glDeleteShader(f);
}

int alpha_fn_code(GLenum f)
{
    if (f == GL_LESS)
        return 0;
    if (f == GL_LEQUAL)
        return 1;
    if (f == GL_EQUAL)
        return 2;
    if (f == GL_GREATER)
        return 3;
    if (f == GL_ALWAYS)
        return 5;
    return 4;
}

int texenv_code()
{
    if (texenv == GL_REPLACE)
        return 1;
    if (texenv == GL_ADD)
        return 2;
    return 0;
}

CompatLocs &locs_for(GLuint prog)
{
    if (compat_locs.count(prog))
        return compat_locs[prog];
    CompatLocs L;
    L.mv = glGetUniformLocation(prog, "dl_ModelView");
    L.pr = glGetUniformLocation(prog, "dl_Projection");
    L.mvp = glGetUniformLocation(prog, "dl_MVP");
    L.fogc = glGetUniformLocation(prog, "dl_FogColor");
    L.fogd = glGetUniformLocation(prog, "dl_FogDensity");
    L.fogs = glGetUniformLocation(prog, "dl_FogStart");
    L.foge = glGetUniformLocation(prog, "dl_FogEnd");
    L.fogon = glGetUniformLocation(prog, "dl_FogOn");
    L.alphaon = glGetUniformLocation(prog, "dl_AlphaOn");
    L.alpharef = glGetUniformLocation(prog, "dl_AlphaRef");
    L.alphafn = glGetUniformLocation(prog, "dl_AlphaFn");
    L.texon = glGetUniformLocation(prog, "dl_TexOn");
    L.texenv = glGetUniformLocation(prog, "dl_TexEnv");
    L.tex = glGetUniformLocation(prog, "dl_Tex0");
    L.point = glGetUniformLocation(prog, "dl_PointSize");
    L.any = L.point >= 0 || L.mv >= 0 || L.pr >= 0 || L.mvp >= 0 || L.fogc >= 0 || L.fogd >= 0 || L.fogs >= 0 || L.foge >= 0 ||
            L.fogon >= 0 || L.alphaon >= 0 || L.alpharef >= 0 || L.alphafn >= 0 || L.texon >= 0 || L.texenv >= 0 ||
            L.tex >= 0;
    compat_locs[prog] = L;
    return compat_locs[prog];
}

void upload_compat_uniforms(GLuint prog)
{
    if (!prog)
        return;
    CompatLocs &L = locs_for(prog);
    if (!L.any)
        return;
    Mat4 mvp = mul(proj, mv);
    if (L.mv >= 0)
        glUniformMatrix4fv(L.mv, 1, GL_FALSE, mv.m);
    if (L.pr >= 0)
        glUniformMatrix4fv(L.pr, 1, GL_FALSE, proj.m);
    if (L.mvp >= 0)
        glUniformMatrix4fv(L.mvp, 1, GL_FALSE, mvp.m);
    if (L.fogc >= 0)
        glUniform4fv(L.fogc, 1, fog_color);
    if (L.fogd >= 0)
        glUniform1f(L.fogd, fog_density);
    if (L.fogs >= 0)
        glUniform1f(L.fogs, fog_start);
    if (L.foge >= 0)
        glUniform1f(L.foge, fog_end);
    if (L.fogon >= 0)
        glUniform1i(L.fogon, cap_fog ? 1 : 0);
    if (L.alphaon >= 0)
        glUniform1i(L.alphaon, cap_alpha ? 1 : 0);
    if (L.alpharef >= 0)
        glUniform1f(L.alpharef, alpharef);
    if (L.alphafn >= 0)
        glUniform1i(L.alphafn, alpha_fn_code(alphafunc));
    if (L.texon >= 0)
        glUniform1i(L.texon, cap_texture && bound_tex[0] ? 1 : 0);
    if (L.texenv >= 0)
        glUniform1i(L.texenv, texenv_code());
    if (L.tex >= 0)
        glUniform1i(L.tex, 0);
    if (L.point >= 0)
        glUniform1f(L.point, point_size);
}

void ensure_ready()
{
    if (ready)
        return;
    glGenVertexArrays(1, &default_vao);
    glBindVertexArray(default_vao);
    current_vao = default_vao;
    glGenBuffers(1, &imm_vbo);
    glGenBuffers(4, client_vbo);
    glGenBuffers(1, &quad_ebo);
    make_fixed_program();
    GLint n = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &n);
    for (GLint i = 0; i < n; i++)
    {
        const char *e = reinterpret_cast<const char *>(glGetStringi(GL_EXTENSIONS, GLuint(i)));
        if (e && (!strcmp(e, "GL_EXT_color_buffer_float") || !strcmp(e, "GL_EXT_color_buffer_half_float")))
            can_draw_float = true;
        if (e && !strcmp(e, "GL_EXT_texture_filter_anisotropic"))
            has_anisotropy = true;
    }
    ready = true;
}

int type_size(GLenum type)
{
    switch (type)
    {
    case GL_BYTE:
    case GL_UNSIGNED_BYTE:
        return 1;
    case GL_SHORT:
    case GL_UNSIGNED_SHORT:
        return 2;
    default:
        return 4;
    }
}

void bind_client(GLuint index, const ClientArray &a, GLint first, GLsizei count, int slot)
{
    if (!a.on || !a.ptr && !a.buffer)
    {
        glDisableVertexAttribArray(index);
        if (index == 3)
            glVertexAttrib4fv(3, cur_color);
        else if (index == 8)
            glVertexAttrib4fv(8, cur_uv);
        else if (index == 2)
            glVertexAttrib3fv(2, cur_n);
        return;
    }
    const int stride = a.stride ? a.stride : a.size * type_size(a.type);
    const GLboolean norm = (a.type == GL_UNSIGNED_BYTE || a.type == GL_BYTE) ? GL_TRUE : GL_FALSE;
    if (a.buffer)
    {
        glBindBuffer(GL_ARRAY_BUFFER, a.buffer);
        glVertexAttribPointer(index, a.size, a.type, norm, a.stride, a.ptr);
    }
    else
    {
        const char *base = static_cast<const char *>(a.ptr) + first * stride;
        const int packed = a.size * type_size(a.type);
        const GLsizeiptr bytes = count > 0 ? GLsizeiptr(count - 1) * stride + packed : 0;
        glBindBuffer(GL_ARRAY_BUFFER, client_vbo[slot]);
        glBufferData(GL_ARRAY_BUFFER, bytes, base, GL_STREAM_DRAW);
        glVertexAttribPointer(index, a.size, a.type, norm, a.stride, 0);
    }
    glEnableVertexAttribArray(index);
}

// They belong to vertex array 0: another one that is bound has its own.
bool using_client_arrays()
{
    return current_vao == default_vao && (arr_v.on || arr_c.on || arr_n.on || arr_t[0].on);
}

void prepare_draw(GLint first, GLsizei count)
{
    ensure_ready();
    if (current_vao == 0)
    {
        glBindVertexArray(default_vao);
        current_vao = default_vao;
    }
    GLuint prog = current_prog ? current_prog : ff_prog;
    if (!current_prog)
        glUseProgram(ff_prog);
    upload_compat_uniforms(prog);

    if (using_client_arrays() && current_vao == default_vao)
    {
        bind_client(0, arr_v, first, count, 0);
        bind_client(3, arr_c, first, count, 1);
        bind_client(2, arr_n, first, count, 2);
        bind_client(8, arr_t[0], first, count, 3);
        glBindBuffer(GL_ARRAY_BUFFER, array_buffer);
    }
    else if (current_vao == default_vao && !using_client_arrays())
    {
        glDisableVertexAttribArray(0);
        glDisableVertexAttribArray(2);
        glDisableVertexAttribArray(3);
        glDisableVertexAttribArray(8);
        glVertexAttrib4fv(3, cur_color);
        glVertexAttrib4fv(8, cur_uv);
        glVertexAttrib3fv(2, cur_n);
    }
}

GLenum es_mode(GLenum mode)
{
    return mode == GL_QUAD_STRIP ? GL_TRIANGLE_STRIP : mode == GL_POLYGON ? GL_TRIANGLE_FAN : mode;
}

void draw_quads_as_tris(GLint first, GLsizei count)
{
    const int quads = count / 4;
    std::vector<GLuint> idx;
    idx.resize(size_t(quads) * 6);
    for (int i = 0; i < quads; i++)
    {
        GLuint b = GLuint(first + i * 4);
        idx[i * 6 + 0] = b;
        idx[i * 6 + 1] = b + 1;
        idx[i * 6 + 2] = b + 2;
        idx[i * 6 + 3] = b;
        idx[i * 6 + 4] = b + 2;
        idx[i * 6 + 5] = b + 3;
    }
    GLint old = 0;
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &old);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, quad_ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(idx.size() * sizeof(GLuint)), idx.data(), GL_STREAM_DRAW);
    glDrawElements(GL_TRIANGLES, GLsizei(idx.size()), GL_UNSIGNED_INT, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, GLuint(old));
}

// What a desktop texture becomes: GLES converts nothing, so the pixels have to come in the texture's own format.
struct TexFormat
{
    GLenum internal, format, type;
    int parts;         // bytes of a pixel, 0 for one that is uploaded as it is
    GLint swizzle[4];  // what the shader reads as red, green, blue and alpha
};

TexFormat tex_format(GLenum internal)
{
    switch (internal)
    {
    case GL_ALPHA:
    case GL_ALPHA8:
        // white, so that text keeps its color: OpenGL takes nothing but the alpha from such a texture
        return {GL_R8, GL_RED, GL_UNSIGNED_BYTE, 1, {GL_ONE, GL_ONE, GL_ONE, GL_RED}};
    case GL_LUMINANCE:
    case 1:
        return {GL_R8, GL_RED, GL_UNSIGNED_BYTE, 1, {GL_RED, GL_RED, GL_RED, GL_ONE}};
    case GL_LUMINANCE_ALPHA:
    case 2:
        return {GL_RG8, GL_RG, GL_UNSIGNED_BYTE, 2, {GL_RED, GL_RED, GL_RED, GL_GREEN}};
    case GL_INTENSITY:
        return {GL_R8, GL_RED, GL_UNSIGNED_BYTE, 1, {GL_RED, GL_RED, GL_RED, GL_RED}};
    case GL_RED:
    case GL_R8:
        return {GL_R8, GL_RED, GL_UNSIGNED_BYTE, 1, {GL_RED, GL_GREEN, GL_BLUE, GL_ALPHA}};
    case GL_RGB:
    case GL_RGB8:
    case 3:
        return {GL_RGB8, GL_RGB, GL_UNSIGNED_BYTE, 3, {GL_RED, GL_GREEN, GL_BLUE, GL_ALPHA}};
    case GL_DEPTH_COMPONENT:
    case GL_DEPTH_COMPONENT16:
    case GL_DEPTH_COMPONENT24:
        return {GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, 0, {GL_RED, GL_GREEN, GL_BLUE, GL_ALPHA}};
    case GL_R32F:
        return {GL_R32F, GL_RED, GL_FLOAT, 0, {GL_RED, GL_GREEN, GL_BLUE, GL_ALPHA}};
    case GL_RGBA16F:
    case GL_RGBA32F:
        if (can_draw_float)
            return {GL_RGBA16F, GL_RGBA, GL_FLOAT, 0, {GL_RED, GL_GREEN, GL_BLUE, GL_ALPHA}};
        // fall through: RGBA8 keeps the framebuffers complete
    default:
        return {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, 4, {GL_RED, GL_GREEN, GL_BLUE, GL_ALPHA}};
    }
}

int format_parts(GLenum format)
{
    switch (format)
    {
    case GL_ALPHA:
    case GL_LUMINANCE:
    case GL_RED:
        return 1;
    case GL_LUMINANCE_ALPHA:
    case GL_RG:
        return 2;
    case GL_RGB:
    case GL_BGR:
        return 3;
    default:
        return 4;
    }
}

// Pixels as the program has them, in the format and with the row padding it said, as the texture wants them: bytes,
// without padding.
std::vector<unsigned char> convert_pixels(const TexFormat &to, GLsizei width, GLsizei height, GLenum format, GLenum type,
                                          const void *pixels)
{
    const int from = format_parts(format), size = type == GL_FLOAT ? 4 : 1;
    GLint align = 4;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &align);
    const size_t row = (size_t(width) * from * size + align - 1) / align * align;
    std::vector<unsigned char> out(size_t(width) * height * to.parts);
    unsigned char *d = out.data();
    for (GLsizei y = 0; y < height; y++)
    {
        const unsigned char *s = static_cast<const unsigned char *>(pixels) + y * row;
        for (GLsizei x = 0; x < width; x++, s += from * size, d += to.parts)
        {
            unsigned char v[4] = {0, 0, 0, 255};
            for (int i = 0; i < from; i++)
            {
                float f = 0;
                if (size == 4)
                    memcpy(&f, s + i * 4, 4);
                v[i] = size == 1 ? s[i] : (unsigned char)(f <= 0 ? 0 : f >= 1 ? 255 : f * 255.0f + 0.5f);
            }
            if (format == GL_BGR || format == GL_BGRA)
                std::swap(v[0], v[2]);
            else if (format == GL_ALPHA)
                v[3] = v[0], v[0] = 0;
            else if (format == GL_LUMINANCE)
                v[1] = v[2] = v[0];
            else if (format == GL_LUMINANCE_ALPHA)
                v[3] = v[1], v[1] = v[2] = v[0];
            if (to.parts == 1)
                d[0] = to.swizzle[0] == GL_ONE ? v[3] : v[0];
            else if (to.parts == 2)
                d[0] = v[0], d[1] = v[3];
            else
                memcpy(d, v, to.parts);
        }
    }
    return out;
}

std::string replace_all(std::string s, const char *a, const char *b)
{
    size_t n = strlen(a);
    for (size_t p = 0; (p = s.find(a, p)) != std::string::npos;)
    {
        s.replace(p, n, b);
        p += strlen(b);
    }
    return s;
}

bool has_word(const std::string &s, const char *w)
{
    return s.find(w) != std::string::npos;
}

} // namespace

void GlesCompatInit()
{
    ready = false;
    ensure_ready();
}

void GlesCompatShutdown()
{
    if (!ready)
        return;
    if (ff_prog)
        glDeleteProgram(ff_prog);
    if (imm_vbo)
        glDeleteBuffers(1, &imm_vbo);
    if (quad_ebo)
        glDeleteBuffers(1, &quad_ebo);
    glDeleteBuffers(4, client_vbo);
    if (default_vao)
        glDeleteVertexArrays(1, &default_vao);
    ready = false;
    ff_prog = default_vao = imm_vbo = quad_ebo = 0;
    compat_locs.clear();
}

// Desktop OpenGL does the alpha test after a program's own fragment shader as well.  Without it the clear parts of a
// sprite write their depth, and their normals into the G-buffer.
static void add_alpha_test(std::string &s)
{
    std::string out = "dl_FragColor";
    size_t at = s.find("location=0) out vec4 ");
    if (at != std::string::npos)
    {
        at += strlen("location=0) out vec4 ");
        size_t end = at;
        while (end < s.size() && (isalnum((unsigned char)s[end]) || s[end] == '_'))
            end++;
        out = s.substr(at, end - at);
    }
    const size_t start = s.find("void main()");
    if (start == std::string::npos || !has_word(s, out.c_str()))
        return;
    s.replace(start, strlen("void main()"), "void dl_main()");
    s += "\nuniform int dl_AlphaOn;\nuniform int dl_AlphaFn;\nuniform float dl_AlphaRef;\n"
         "void main() {\n"
         "    dl_main();\n"
         "    if (dl_AlphaOn != 0) {\n"
         "        float a = " + out + ".a;\n"
         "        bool pass = dl_AlphaFn == 0 ? a < dl_AlphaRef : dl_AlphaFn == 1 ? a <= dl_AlphaRef :\n"
         "            dl_AlphaFn == 2 ? a == dl_AlphaRef : dl_AlphaFn == 3 ? a > dl_AlphaRef :\n"
         "            dl_AlphaFn == 5 ? true : a >= dl_AlphaRef;\n"
         "        if (!pass) discard;\n"
         "    }\n"
         "}\n";
}

std::string GlesRewriteShader(const char *src, int len)
{
    std::string s = (len > 0) ? std::string(src, src + len) : std::string(src ? src : "");
    const bool vertex = has_word(s, "gl_Position") || has_word(s, "gl_Vertex") || has_word(s, "ftransform") ||
                        has_word(s, "gl_VertexID") || has_word(s, "aPosition") || has_word(s, "aTexCoord");
    const bool fragment = !vertex || has_word(s, "gl_FragColor") || has_word(s, "fragColor") || has_word(s, "texture");

    size_t ver = s.find("#version");
    if (ver != std::string::npos)
    {
        size_t end = s.find('\n', ver);
        if (end == std::string::npos)
            end = s.size();
        else
            end++;
        s.replace(ver, end - ver, "#version 300 es\n");
    }
    else
        s = std::string("#version 300 es\n") + s;

    std::string pre = "precision highp float;\nprecision highp int;\nprecision highp sampler2D;\n"
                      "precision highp samplerCube;\nprecision highp sampler2DShadow;\n"; // phones have no default for these
    const bool use_v = has_word(s, "gl_Vertex") || has_word(s, "ftransform");
    const bool use_c = has_word(s, "gl_Color");
    const bool use_n = has_word(s, "gl_Normal");
    const bool use_t = has_word(s, "gl_MultiTexCoord0") || has_word(s, "gl_TexCoord");
    const bool loc0 = has_word(s, "layout(location=0)") || has_word(s, "layout (location = 0)");

    const bool need_matrix = vertex || fragment || has_word(s, "gl_Fog") || has_word(s, "gl_FragColor") ||
                             has_word(s, "gl_ModelViewMatrix") || has_word(s, "gl_ProjectionMatrix");
    if (vertex)
    {
        if (use_v && !loc0)
            pre += "layout(location=0) in vec4 dl_Vertex;\n";
        else if (use_v && loc0)
            pre += "layout(location=0) in vec4 dl_Vertex;\n";
        if (use_n)
            pre += "layout(location=2) in vec3 dl_Normal;\n";
        if (use_c)
            pre += "layout(location=3) in vec4 dl_Color;\n";
        if (use_t)
            pre += "layout(location=8) in vec4 dl_MultiTexCoord0;\n";
        if (has_word(s, "gl_TexCoord"))
            pre += "out vec4 dl_TexCoord0;\n";
    }
    if (need_matrix)
        pre += "uniform mat4 dl_ModelView;\nuniform mat4 dl_Projection;\nuniform mat4 dl_MVP;\n";
    if (fragment || has_word(s, "gl_Fog") || has_word(s, "gl_FragColor"))
    {
        pre += "uniform vec4 dl_FogColor;\nuniform float dl_FogDensity;\nuniform float dl_FogStart;\n"
               "uniform float dl_FogEnd;\n";
        if (has_word(s, "gl_TexCoord"))
            pre += "in vec4 dl_TexCoord0;\n";
        if (has_word(s, "gl_FragColor") && !has_word(s, "out vec4 fragColor") && !has_word(s, "layout(location=0) out"))
            pre += "layout(location=0) out vec4 dl_FragColor;\n";
    }

    size_t insert = s.find('\n');
    if (insert == std::string::npos)
        s += "\n" + pre;
    else
        s.insert(insert + 1, pre);

    if (use_v && loc0)
    {
        // The original already claimed location 0 for another attribute. Keep that
        // declaration and feed gl_Vertex from it only when the names match; otherwise
        // leave the existing attribute and map gl_Vertex onto it if it is a vec4.
    }

    s = replace_all(s, "ftransform()", "(dl_MVP * dl_Vertex)");
    s = replace_all(s, "gl_ModelViewProjectionMatrix", "dl_MVP");
    s = replace_all(s, "gl_ModelViewMatrixInverse", "inverse(dl_ModelView)");
    s = replace_all(s, "gl_ProjectionMatrixInverse", "inverse(dl_Projection)");
    s = replace_all(s, "gl_ModelViewMatrix", "dl_ModelView");
    s = replace_all(s, "gl_ProjectionMatrix", "dl_Projection");
    s = replace_all(s, "gl_MultiTexCoord0", "dl_MultiTexCoord0");
    s = replace_all(s, "gl_TexCoord[0]", "dl_TexCoord0");
    s = replace_all(s, "gl_VertexID", "@@VERTEXID@@");
    s = replace_all(s, "gl_Vertex", "dl_Vertex");
    s = replace_all(s, "@@VERTEXID@@", "gl_VertexID");
    s = replace_all(s, "gl_Color", "dl_Color");
    s = replace_all(s, "gl_Normal", "dl_Normal");
    s = replace_all(s, "gl_Fog.color", "dl_FogColor");
    s = replace_all(s, "gl_Fog.density", "dl_FogDensity");
    s = replace_all(s, "gl_Fog.start", "dl_FogStart");
    s = replace_all(s, "gl_Fog.end", "dl_FogEnd");
    s = replace_all(s, "gl_FragColor", "dl_FragColor");
    s = replace_all(s, "texture2DLod", "textureLod");
    s = replace_all(s, "texture2D", "texture");
    s = replace_all(s, "textureCube", "texture");

    if (!vertex)
        add_alpha_test(s);
    return s;
}

// --- forwarded GLES entry points ------------------------------------------------

void gles_ActiveTexture(GLenum texture)
{
    active_unit = int(texture - GL_TEXTURE0);
    if (active_unit < 0 || active_unit > 31)
        active_unit = 0;
    glActiveTexture(texture);
}
void gles_AttachShader(GLuint program, GLuint shader) { glAttachShader(program, shader); }
void gles_BindBufferBase(GLenum target, GLuint index, GLuint buffer) { glBindBufferBase(target, index, buffer); }
void gles_BindFramebuffer(GLenum target, GLuint framebuffer) { glBindFramebuffer(target, framebuffer); }
void gles_BindRenderbuffer(GLenum target, GLuint renderbuffer) { glBindRenderbuffer(target, renderbuffer); }
void gles_BindSampler(GLuint unit, GLuint sampler) { glBindSampler(unit, sampler); }
void gles_BlendFunc(GLenum sfactor, GLenum dfactor) { glBlendFunc(sfactor, dfactor); }
void gles_BlendFuncSeparate(GLenum a, GLenum b, GLenum c, GLenum d) { glBlendFuncSeparate(a, b, c, d); }
void gles_BlitFramebuffer(GLint a, GLint b, GLint c, GLint d, GLint e, GLint f, GLint g, GLint h, GLbitfield m, GLenum fl)
{
    glBlitFramebuffer(a, b, c, d, e, f, g, h, m, fl);
}
void gles_BufferData(GLenum target, GLsizeiptr size, const void *data, GLenum usage)
{
    glBufferData(target, size, data, usage);
}
void gles_BufferSubData(GLenum target, GLintptr offset, GLsizeiptr size, const void *data)
{
    glBufferSubData(target, offset, size, data);
}
GLenum gles_CheckFramebufferStatus(GLenum target) { return glCheckFramebufferStatus(target); }
void gles_Clear(GLbitfield mask) { glClear(mask); }
void gles_ClearColor(GLclampf r, GLclampf g, GLclampf b, GLclampf a) { glClearColor(r, g, b, a); }
void gles_ColorMask(GLboolean r, GLboolean g, GLboolean b, GLboolean a) { glColorMask(r, g, b, a); }
void gles_CompileShader(GLuint shader) { glCompileShader(shader); }
GLuint gles_CreateProgram() { return glCreateProgram(); }
GLuint gles_CreateShader(GLenum type) { return glCreateShader(type); }
void gles_CullFace(GLenum mode) { glCullFace(mode); }
void gles_DeleteBuffers(GLsizei n, const GLuint *b) { glDeleteBuffers(n, b); }
void gles_DeleteFramebuffers(GLsizei n, const GLuint *b) { glDeleteFramebuffers(n, b); }
void gles_DeleteProgram(GLuint p)
{
    compat_locs.erase(p);
    glDeleteProgram(p);
}
void gles_DeleteRenderbuffers(GLsizei n, const GLuint *b) { glDeleteRenderbuffers(n, b); }
void gles_DeleteSamplers(GLsizei n, const GLuint *b) { glDeleteSamplers(n, b); }
void gles_DeleteShader(GLuint s) { glDeleteShader(s); }
void gles_DeleteTextures(GLsizei n, const GLuint *t)
{
    for (GLsizei i = 0; i < n; i++)
    {
        texinfo.erase(t[i]);
        for (GLuint &b : bound_tex)
            if (b == t[i])
                b = 0;
    }
    glDeleteTextures(n, t);
}
void gles_DeleteVertexArrays(GLsizei n, const GLuint *a) { glDeleteVertexArrays(n, a); }
void gles_DepthFunc(GLenum func) { glDepthFunc(func); }
void gles_DepthMask(GLboolean flag) { glDepthMask(flag); }
void gles_DrawBuffers(GLsizei n, const GLenum *bufs) { glDrawBuffers(n, bufs); }
void gles_Finish() { glFinish(); }
void gles_FramebufferRenderbuffer(GLenum t, GLenum a, GLenum rt, GLuint rb)
{
    glFramebufferRenderbuffer(t, a, rt, rb);
}
void gles_FramebufferTexture2D(GLenum t, GLenum a, GLenum tt, GLuint tex, GLint lv)
{
    glFramebufferTexture2D(t, a, tt, tex, lv);
}
void gles_FrontFace(GLenum mode) { glFrontFace(mode); }
void gles_GenBuffers(GLsizei n, GLuint *b) { glGenBuffers(n, b); }
void gles_GenFramebuffers(GLsizei n, GLuint *b) { glGenFramebuffers(n, b); }
void gles_GenRenderbuffers(GLsizei n, GLuint *b) { glGenRenderbuffers(n, b); }
void gles_GenSamplers(GLsizei n, GLuint *b) { glGenSamplers(n, b); }
void gles_GenTextures(GLsizei n, GLuint *t) { glGenTextures(n, t); }
void gles_GenVertexArrays(GLsizei n, GLuint *a) { glGenVertexArrays(n, a); }
void gles_GenerateMipmap(GLenum target)
{
    glGenerateMipmap(target);
    if (target != GL_TEXTURE_2D)
        return;
    const GLuint tex = bound_texture();
    TexInfo &info = texinfo[tex];
    info.mips = true;
    if (info.min_filter)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, info.min_filter);
}
GLint gles_GetAttribLocation(GLuint p, const GLchar *n) { return glGetAttribLocation(p, n); }
GLenum gles_GetError() { return glGetError(); }
void gles_GetProgramInfoLog(GLuint p, GLsizei b, GLsizei *l, GLchar *i) { glGetProgramInfoLog(p, b, l, i); }
void gles_GetProgramiv(GLuint p, GLenum n, GLint *v) { glGetProgramiv(p, n, v); }
void gles_GetShaderInfoLog(GLuint s, GLsizei b, GLsizei *l, GLchar *i) { glGetShaderInfoLog(s, b, l, i); }
void gles_GetShaderiv(GLuint s, GLenum n, GLint *v) { glGetShaderiv(s, n, v); }
GLuint gles_GetUniformBlockIndex(GLuint p, const GLchar *n) { return glGetUniformBlockIndex(p, n); }
GLint gles_GetUniformLocation(GLuint p, const GLchar *n) { return glGetUniformLocation(p, n); }
void gles_LineWidth(GLfloat w) { glLineWidth(w); }
void gles_LinkProgram(GLuint p) { glLinkProgram(p); }
void gles_PixelStorei(GLenum n, GLint p) { glPixelStorei(n, p); }
void gles_PolygonOffset(GLfloat f, GLfloat u) { glPolygonOffset(f, u); }
void gles_RenderbufferStorage(GLenum t, GLenum i, GLsizei w, GLsizei h) { glRenderbufferStorage(t, i, w, h); }
void gles_SamplerParameteri(GLuint s, GLenum n, GLint p) { glSamplerParameteri(s, n, p); }
void gles_Scissor(GLint x, GLint y, GLsizei w, GLsizei h) { glScissor(x, y, w, h); }
void gles_Uniform1f(GLint l, GLfloat v) { glUniform1f(l, v); }
void gles_Uniform1i(GLint l, GLint v) { glUniform1i(l, v); }
void gles_Uniform2f(GLint l, GLfloat a, GLfloat b) { glUniform2f(l, a, b); }
void gles_Uniform2fv(GLint l, GLsizei c, const GLfloat *v) { glUniform2fv(l, c, v); }
void gles_Uniform3f(GLint l, GLfloat a, GLfloat b, GLfloat c) { glUniform3f(l, a, b, c); }
void gles_Uniform3fv(GLint l, GLsizei c, const GLfloat *v) { glUniform3fv(l, c, v); }
void gles_Uniform4f(GLint l, GLfloat a, GLfloat b, GLfloat c, GLfloat d) { glUniform4f(l, a, b, c, d); }
void gles_Uniform4fv(GLint l, GLsizei c, const GLfloat *v) { glUniform4fv(l, c, v); }
void gles_UniformBlockBinding(GLuint p, GLuint i, GLuint b) { glUniformBlockBinding(p, i, b); }
void gles_UniformMatrix3fv(GLint l, GLsizei c, GLboolean t, const GLfloat *v) { glUniformMatrix3fv(l, c, t, v); }
void gles_UniformMatrix4fv(GLint l, GLsizei c, GLboolean t, const GLfloat *v) { glUniformMatrix4fv(l, c, t, v); }
void gles_ValidateProgram(GLuint p) { glValidateProgram(p); }
void gles_VertexAttrib3fv(GLuint i, const GLfloat *v) { glVertexAttrib3fv(i, v); }
void gles_Viewport(GLint x, GLint y, GLsizei w, GLsizei h) { glViewport(x, y, w, h); }

void gles_BindBuffer(GLenum target, GLuint buffer)
{
    if (target == GL_ARRAY_BUFFER)
        array_buffer = buffer;
    if (target == GL_ELEMENT_ARRAY_BUFFER)
        element_buffer = buffer;
    glBindBuffer(target, buffer);
}

void gles_BindTexture(GLenum target, GLuint texture)
{
    if (target == GL_TEXTURE_2D && active_unit >= 0 && active_unit < 32)
        bound_tex[active_unit] = texture;
    glBindTexture(target, texture);
}

void gles_BindVertexArray(GLuint array)
{
    ensure_ready();
    current_vao = array ? array : default_vao;
    glBindVertexArray(current_vao);
}

void gles_EnableVertexAttribArray(GLuint index) { glEnableVertexAttribArray(index); }

void gles_VertexAttribPointer(GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride,
                              const void *pointer)
{
    glVertexAttribPointer(index, size, type, normalized, stride, pointer);
}

void gles_UseProgram(GLuint program)
{
    current_prog = program;
    glUseProgram(program);
    if (program)
        upload_compat_uniforms(program);
}

void gles_ShaderSource(GLuint shader, GLsizei count, const GLchar *const *string, const GLint *length)
{
    std::string joined;
    for (GLsizei i = 0; i < count; i++)
    {
        int n = (length && length[i] >= 0) ? length[i] : int(strlen(string[i]));
        joined.append(string[i], string[i] + n);
    }
    rewrite_keep = GlesRewriteShader(joined.c_str(), int(joined.size()));
    const char *p = rewrite_keep.c_str();
    glShaderSource(shader, 1, &p, 0);
}

// --- enable / query -------------------------------------------------------------

static bool legacy_cap(GLenum cap)
{
    return cap == GL_TEXTURE_2D || cap == GL_ALPHA_TEST || cap == GL_FOG || cap == GL_LIGHTING ||
           cap == GL_POINT_SMOOTH || cap == GL_LINE_SMOOTH || cap == GL_NORMALIZE || cap == GL_TEXTURE_GEN_S ||
           cap == GL_TEXTURE_GEN_T || cap == GL_TEXTURE_GEN_R || cap == GL_TEXTURE_GEN_Q;
}

void gles_Enable(GLenum cap)
{
    if (cap == GL_TEXTURE_2D)
        cap_texture = true;
    else if (cap == GL_ALPHA_TEST)
        cap_alpha = true;
    else if (cap == GL_FOG)
        cap_fog = true;
    else if (cap == GL_LIGHTING)
        cap_lighting = true;
    else if (cap == GL_DEPTH_CLAMP)
        ;
    else if (!legacy_cap(cap))
        glEnable(cap);
}

void gles_Disable(GLenum cap)
{
    if (cap == GL_TEXTURE_2D)
        cap_texture = false;
    else if (cap == GL_ALPHA_TEST)
        cap_alpha = false;
    else if (cap == GL_FOG)
        cap_fog = false;
    else if (cap == GL_LIGHTING)
        cap_lighting = false;
    else if (cap == GL_DEPTH_CLAMP)
        ;
    else if (!legacy_cap(cap))
        glDisable(cap);
}

GLboolean gles_IsEnabled(GLenum cap)
{
    if (cap == GL_TEXTURE_2D)
        return cap_texture ? GL_TRUE : GL_FALSE;
    if (cap == GL_ALPHA_TEST)
        return cap_alpha ? GL_TRUE : GL_FALSE;
    if (cap == GL_FOG)
        return cap_fog ? GL_TRUE : GL_FALSE;
    if (cap == GL_LIGHTING)
        return cap_lighting ? GL_TRUE : GL_FALSE;
    if (legacy_cap(cap))
        return GL_FALSE;
    return glIsEnabled(cap);
}

void gles_GetBooleanv(GLenum pname, GLboolean *params)
{
    if (legacy_cap(pname))
        *params = gles_IsEnabled(pname);
    else if (pname == GL_DOUBLEBUFFER)
        *params = GL_TRUE;
    else
        glGetBooleanv(pname, params);
}

void gles_GetIntegerv(GLenum pname, GLint *params)
{
    if (pname == GL_VERTEX_ARRAY_BINDING)
    {
        GLint v = 0;
        glGetIntegerv(pname, &v);
        *params = (GLuint(v) == default_vao) ? 0 : v;
        return;
    }
    if (pname == GL_DOUBLEBUFFER)
    {
        *params = 1;
        return;
    }
    if (pname == GL_BLEND_SRC)
        pname = GL_BLEND_SRC_RGB;
    else if (pname == GL_BLEND_DST)
        pname = GL_BLEND_DST_RGB;
    glGetIntegerv(pname, params);
}

void gles_GetFloatv(GLenum pname, GLfloat *params)
{
    if (pname == GL_MODELVIEW_MATRIX)
    {
        memcpy(params, mv.m, sizeof(mv.m));
        return;
    }
    if (pname == GL_PROJECTION_MATRIX)
    {
        memcpy(params, proj.m, sizeof(proj.m));
        return;
    }
    glGetFloatv(pname, params);
}

void gles_GetDoublev(GLenum pname, GLdouble *params)
{
    GLfloat tmp[16];
    int n = 16;
    if (pname == GL_MODELVIEW_MATRIX || pname == GL_PROJECTION_MATRIX)
    {
        gles_GetFloatv(pname, tmp);
        for (int i = 0; i < n; i++)
            params[i] = tmp[i];
        return;
    }
    GLint iv[16];
    gles_GetIntegerv(pname, iv);
    params[0] = iv[0];
}

const GLubyte *gles_GetString(GLenum name)
{
    if (name == GL_EXTENSIONS)
    {
        extensions.clear();
        GLint n = 0;
        glGetIntegerv(GL_NUM_EXTENSIONS, &n);
        for (GLint i = 0; i < n; i++)
        {
            const char *e = reinterpret_cast<const char *>(glGetStringi(GL_EXTENSIONS, GLuint(i)));
            if (!e)
                continue;
            if (!extensions.empty())
                extensions.push_back(' ');
            extensions += e;
        }
        if (extensions.find("GL_ARB_multitexture") == std::string::npos)
            extensions += " GL_ARB_multitexture";
        if (extensions.find("GL_ARB_texture_non_power_of_two") == std::string::npos)
            extensions += " GL_ARB_texture_non_power_of_two";
        if (extensions.find("GL_ARB_framebuffer_object") == std::string::npos)
            extensions += " GL_ARB_framebuffer_object";
        return reinterpret_cast<const GLubyte *>(extensions.c_str());
    }
    return glGetString(name);
}

// --- matrices -------------------------------------------------------------------

void gles_MatrixMode(GLenum mode) { matrix_mode = mode; }
void gles_LoadIdentity() { load_ident(current_matrix()); }

void gles_PushMatrix()
{
    if (matrix_mode == GL_PROJECTION)
    {
        if (proj_sp < kStack)
            proj_stack[proj_sp++] = proj;
    }
    else if (matrix_mode == GL_TEXTURE)
    {
        if (tex_sp < kStack)
            tex_stack[tex_sp++] = texm;
    }
    else if (mv_sp < kStack)
        mv_stack[mv_sp++] = mv;
}

void gles_PopMatrix()
{
    if (matrix_mode == GL_PROJECTION)
    {
        if (proj_sp > 0)
            proj = proj_stack[--proj_sp];
    }
    else if (matrix_mode == GL_TEXTURE)
    {
        if (tex_sp > 0)
            texm = tex_stack[--tex_sp];
    }
    else if (mv_sp > 0)
        mv = mv_stack[--mv_sp];
}

void gles_MultMatrixf(const GLfloat *m)
{
    Mat4 b;
    memcpy(b.m, m, sizeof(b.m));
    *current_matrix() = mul(*current_matrix(), b);
}

void gles_Translatef(GLfloat x, GLfloat y, GLfloat z)
{
    Mat4 t = ident();
    t.m[12] = x;
    t.m[13] = y;
    t.m[14] = z;
    *current_matrix() = mul(*current_matrix(), t);
}

void gles_Scalef(GLfloat x, GLfloat y, GLfloat z)
{
    Mat4 t = ident();
    t.m[0] = x;
    t.m[5] = y;
    t.m[10] = z;
    *current_matrix() = mul(*current_matrix(), t);
}

void gles_Rotatef(GLfloat angle, GLfloat x, GLfloat y, GLfloat z)
{
    float a = angle * 3.14159265f / 180.f;
    float c = cosf(a), s = sinf(a);
    float len = sqrtf(x * x + y * y + z * z);
    if (len > 0)
    {
        x /= len;
        y /= len;
        z /= len;
    }
    Mat4 t = ident();
    t.m[0] = x * x * (1 - c) + c;
    t.m[1] = y * x * (1 - c) + z * s;
    t.m[2] = x * z * (1 - c) - y * s;
    t.m[4] = x * y * (1 - c) - z * s;
    t.m[5] = y * y * (1 - c) + c;
    t.m[6] = y * z * (1 - c) + x * s;
    t.m[8] = x * z * (1 - c) + y * s;
    t.m[9] = y * z * (1 - c) - x * s;
    t.m[10] = z * z * (1 - c) + c;
    *current_matrix() = mul(*current_matrix(), t);
}

void gles_Ortho(GLdouble left, GLdouble right, GLdouble bottom, GLdouble top, GLdouble zNear, GLdouble zFar)
{
    Mat4 t = ident();
    t.m[0] = float(2.0 / (right - left));
    t.m[5] = float(2.0 / (top - bottom));
    t.m[10] = float(-2.0 / (zFar - zNear));
    t.m[12] = float(-(right + left) / (right - left));
    t.m[13] = float(-(top + bottom) / (top - bottom));
    t.m[14] = float(-(zFar + zNear) / (zFar - zNear));
    *current_matrix() = mul(*current_matrix(), t);
}

// --- immediate mode and client arrays ------------------------------------------

void gles_Color3f(GLfloat r, GLfloat g, GLfloat b) { gles_Color4f(r, g, b, 1.f); }
void gles_Color4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a)
{
    cur_color[0] = r;
    cur_color[1] = g;
    cur_color[2] = b;
    cur_color[3] = a;
}
void gles_Color4fv(const GLfloat *v) { gles_Color4f(v[0], v[1], v[2], v[3]); }
void gles_Color4ub(GLubyte r, GLubyte g, GLubyte b, GLubyte a)
{
    gles_Color4f(r / 255.f, g / 255.f, b / 255.f, a / 255.f);
}
void gles_TexCoord2f(GLfloat s, GLfloat t)
{
    cur_uv[0] = s;
    cur_uv[1] = t;
    cur_uv[2] = 0;
    cur_uv[3] = 1;
}
void gles_TexCoord3f(GLfloat s, GLfloat t, GLfloat r)
{
    cur_uv[0] = s;
    cur_uv[1] = t;
    cur_uv[2] = r;
    cur_uv[3] = 1;
}
void gles_Normal3f(GLfloat x, GLfloat y, GLfloat z)
{
    cur_n[0] = x;
    cur_n[1] = y;
    cur_n[2] = z;
}
void gles_Normal3fv(const GLfloat *v) { gles_Normal3f(v[0], v[1], v[2]); }

void gles_Begin(GLenum mode)
{
    imm_on = true;
    imm_mode = mode;
    imm.clear();
}

static void push_vertex(float x, float y, float z)
{
    ImmVert v;
    v.x = x;
    v.y = y;
    v.z = z;
    v.w = 1;
    v.r = cur_color[0];
    v.g = cur_color[1];
    v.b = cur_color[2];
    v.a = cur_color[3];
    v.s = cur_uv[0];
    v.t = cur_uv[1];
    v.p = cur_uv[2];
    v.q = cur_uv[3];
    v.nx = cur_n[0];
    v.ny = cur_n[1];
    v.nz = cur_n[2];
    imm.push_back(v);
}

void gles_Vertex2f(GLfloat x, GLfloat y) { push_vertex(x, y, 0); }
void gles_Vertex3f(GLfloat x, GLfloat y, GLfloat z) { push_vertex(x, y, z); }
void gles_Vertex3fv(const GLfloat *v) { push_vertex(v[0], v[1], v[2]); }

void gles_Rectf(GLfloat x1, GLfloat y1, GLfloat x2, GLfloat y2)
{
    gles_Begin(GL_QUADS);
    gles_Vertex2f(x1, y1);
    gles_Vertex2f(x2, y1);
    gles_Vertex2f(x2, y2);
    gles_Vertex2f(x1, y2);
    gles_End();
}

void gles_End()
{
    if (!imm_on)
        return;
    imm_on = false;
    if (imm.empty())
        return;
    ensure_ready();
    GLuint saved = current_vao;
    glBindVertexArray(default_vao);
    current_vao = default_vao;
    prepare_draw(0, GLsizei(imm.size()));
    glBindBuffer(GL_ARRAY_BUFFER, imm_vbo);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(imm.size() * sizeof(ImmVert)), imm.data(), GL_STREAM_DRAW);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(ImmVert), reinterpret_cast<void *>(0));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(ImmVert), reinterpret_cast<void *>(offsetof(ImmVert, r)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(8, 4, GL_FLOAT, GL_FALSE, sizeof(ImmVert), reinterpret_cast<void *>(offsetof(ImmVert, s)));
    glEnableVertexAttribArray(8);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(ImmVert), reinterpret_cast<void *>(offsetof(ImmVert, nx)));
    glEnableVertexAttribArray(2);
    if (imm_mode == GL_QUADS)
        draw_quads_as_tris(0, GLsizei(imm.size() - imm.size() % 4));
    else
        glDrawArrays(es_mode(imm_mode), 0, GLsizei(imm.size()));
    glBindBuffer(GL_ARRAY_BUFFER, array_buffer);
    glBindVertexArray(saved ? saved : default_vao);
    current_vao = saved ? saved : default_vao;
}

void gles_ClientActiveTexture(GLenum texture) { client_tex = int(texture - GL_TEXTURE0); }

void gles_EnableClientState(GLenum array)
{
    if (array == GL_VERTEX_ARRAY)
        arr_v.on = true;
    else if (array == GL_COLOR_ARRAY)
        arr_c.on = true;
    else if (array == GL_NORMAL_ARRAY)
        arr_n.on = true;
    else if (array == GL_TEXTURE_COORD_ARRAY && client_tex >= 0 && client_tex < 8)
        arr_t[client_tex].on = true;
}

void gles_DisableClientState(GLenum array)
{
    if (array == GL_VERTEX_ARRAY)
        arr_v.on = false;
    else if (array == GL_COLOR_ARRAY)
        arr_c.on = false;
    else if (array == GL_NORMAL_ARRAY)
        arr_n.on = false;
    else if (array == GL_TEXTURE_COORD_ARRAY && client_tex >= 0 && client_tex < 8)
        arr_t[client_tex].on = false;
}

static void set_array(ClientArray &a, GLint size, GLenum type, GLsizei stride, const void *ptr)
{
    a.size = size;
    a.type = type;
    a.stride = stride;
    a.ptr = ptr;
    a.buffer = array_buffer;
}

void gles_VertexPointer(GLint size, GLenum type, GLsizei stride, const void *pointer)
{
    set_array(arr_v, size, type, stride, pointer);
}
void gles_ColorPointer(GLint size, GLenum type, GLsizei stride, const void *pointer)
{
    set_array(arr_c, size, type, stride, pointer);
}
void gles_NormalPointer(GLenum type, GLsizei stride, const void *pointer)
{
    set_array(arr_n, 3, type, stride, pointer);
}
void gles_TexCoordPointer(GLint size, GLenum type, GLsizei stride, const void *pointer)
{
    if (client_tex >= 0 && client_tex < 8)
        set_array(arr_t[client_tex], size, type, stride, pointer);
}

void gles_DrawArrays(GLenum mode, GLint first, GLsizei count)
{
    if (count <= 0)
        return;
    // arrays in the program's own memory are uploaded from the first vertex on, those in buffers stay where they are
    const bool own = using_client_arrays() && !arr_v.buffer;
    prepare_draw(own ? first : 0, own ? count : first + count);
    if (mode == GL_QUADS)
        draw_quads_as_tris(own ? 0 : first, count);
    else
        glDrawArrays(es_mode(mode), own ? 0 : first, count);
}

void gles_DrawElements(GLenum mode, GLsizei count, GLenum type, const void *indices)
{
    if (count <= 0)
        return;
    GLsizei vertices = count;
    if (!element_buffer && indices && using_client_arrays() && !arr_v.buffer)
    {
        GLuint most = 0;
        for (GLsizei i = 0; i < count; i++)
        {
            const GLuint n = type == GL_UNSIGNED_INT     ? static_cast<const GLuint *>(indices)[i]
                             : type == GL_UNSIGNED_SHORT ? static_cast<const GLushort *>(indices)[i]
                                                         : static_cast<const GLubyte *>(indices)[i];
            most = n > most ? n : most;
        }
        vertices = GLsizei(most) + 1;
    }
    prepare_draw(0, vertices);
    if (!element_buffer && indices)
    {
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, quad_ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(count) * type_size(type), indices, GL_STREAM_DRAW);
        glDrawElements(es_mode(mode), count, type, 0);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, element_buffer);
        return;
    }
    glDrawElements(es_mode(mode), count, type, indices);
}

// --- fixed function leftovers ---------------------------------------------------

void gles_AlphaFunc(GLenum func, GLclampf ref)
{
    alphafunc = func;
    alpharef = ref;
}
void gles_Fogf(GLenum pname, GLfloat param)
{
    if (pname == GL_FOG_DENSITY)
        fog_density = param;
    else if (pname == GL_FOG_START)
        fog_start = param;
    else if (pname == GL_FOG_END)
        fog_end = param;
}
void gles_Fogfv(GLenum pname, const GLfloat *params)
{
    if (pname == GL_FOG_COLOR)
        memcpy(fog_color, params, sizeof(fog_color));
}
void gles_Fogi(GLenum pname, GLint param)
{
    if (pname == GL_FOG_MODE)
        fog_mode = GLenum(param);
}
void gles_TexEnvi(GLenum, GLenum pname, GLint param)
{
    if (pname == GL_TEXTURE_ENV_MODE)
        texenv = GLenum(param);
}
void gles_TexGeni(GLenum, GLenum, GLint) {}
void gles_ShadeModel(GLenum) {}
void gles_LightModelfv(GLenum, const GLfloat *) {}
void gles_PointSize(GLfloat size) { point_size = size; }
void gles_PointParameterf(GLenum, GLfloat) {}
void gles_PointParameterfv(GLenum, const GLfloat *) {}
void gles_PolygonMode(GLenum, GLenum) {}

void gles_PushAttrib(GLbitfield bits)
{
    AttribSave s;
    s.bits = bits;
    s.texture = cap_texture;
    s.alpha = cap_alpha;
    s.fog = cap_fog;
    s.lighting = cap_lighting;
    s.blend = glIsEnabled(GL_BLEND);
    s.depth = glIsEnabled(GL_DEPTH_TEST);
    s.cull = glIsEnabled(GL_CULL_FACE);
    s.scissor = glIsEnabled(GL_SCISSOR_TEST);
    s.polyoff = glIsEnabled(GL_POLYGON_OFFSET_FILL);
    memcpy(s.color, cur_color, sizeof(cur_color));
    s.texenv = texenv;
    s.alphafunc = alphafunc;
    s.alpharef = alpharef;
    glGetIntegerv(GL_BLEND_SRC_RGB, &s.blend_func[0]);
    glGetIntegerv(GL_BLEND_DST_RGB, &s.blend_func[1]);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &s.blend_func[2]);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &s.blend_func[3]);
    glGetIntegerv(GL_DEPTH_FUNC, &s.depth_func);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &s.depth_mask);
    glGetBooleanv(GL_COLOR_WRITEMASK, s.color_mask);
    glGetIntegerv(GL_CULL_FACE_MODE, &s.cull_face);
    glGetIntegerv(GL_FRONT_FACE, &s.front_face);
    glGetIntegerv(GL_VIEWPORT, s.viewport);
    glGetIntegerv(GL_SCISSOR_BOX, s.scissor_box);
    glGetFloatv(GL_POLYGON_OFFSET_FACTOR, &s.poly_factor);
    glGetFloatv(GL_POLYGON_OFFSET_UNITS, &s.poly_units);
    glGetFloatv(GL_COLOR_CLEAR_VALUE, s.clear);
    attrib_stack.push_back(s);
}

static void set_cap(GLenum cap, bool on)
{
    if (on)
        glEnable(cap);
    else
        glDisable(cap);
}

void gles_PopAttrib()
{
    if (attrib_stack.empty())
        return;
    const AttribSave s = attrib_stack.back();
    attrib_stack.pop_back();
    if (s.bits & (GL_ENABLE_BIT | GL_TEXTURE_BIT))
        cap_texture = s.texture;
    if (s.bits & (GL_ENABLE_BIT | GL_FOG_BIT))
        cap_fog = s.fog;
    if (s.bits & (GL_ENABLE_BIT | GL_LIGHTING_BIT))
        cap_lighting = s.lighting;
    if (s.bits & (GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT))
    {
        cap_alpha = s.alpha;
        set_cap(GL_BLEND, s.blend);
    }
    if (s.bits & (GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT))
        set_cap(GL_DEPTH_TEST, s.depth);
    if (s.bits & (GL_ENABLE_BIT | GL_POLYGON_BIT))
    {
        set_cap(GL_CULL_FACE, s.cull);
        set_cap(GL_POLYGON_OFFSET_FILL, s.polyoff);
    }
    if (s.bits & (GL_ENABLE_BIT | GL_SCISSOR_BIT))
        set_cap(GL_SCISSOR_TEST, s.scissor);
    if (s.bits & GL_COLOR_BUFFER_BIT)
    {
        alphafunc = s.alphafunc;
        alpharef = s.alpharef;
        glBlendFuncSeparate(GLenum(s.blend_func[0]), GLenum(s.blend_func[1]), GLenum(s.blend_func[2]),
                            GLenum(s.blend_func[3]));
        glColorMask(s.color_mask[0], s.color_mask[1], s.color_mask[2], s.color_mask[3]);
        glClearColor(s.clear[0], s.clear[1], s.clear[2], s.clear[3]);
    }
    if (s.bits & GL_DEPTH_BUFFER_BIT)
    {
        glDepthFunc(GLenum(s.depth_func));
        glDepthMask(s.depth_mask);
    }
    if (s.bits & GL_POLYGON_BIT)
    {
        glCullFace(GLenum(s.cull_face));
        glFrontFace(GLenum(s.front_face));
        glPolygonOffset(s.poly_factor, s.poly_units);
    }
    if (s.bits & GL_VIEWPORT_BIT)
        glViewport(s.viewport[0], s.viewport[1], s.viewport[2], s.viewport[3]);
    if (s.bits & GL_SCISSOR_BIT)
        glScissor(s.scissor_box[0], s.scissor_box[1], s.scissor_box[2], s.scissor_box[3]);
    if (s.bits & GL_TEXTURE_BIT)
        texenv = s.texenv;
    if (s.bits & GL_CURRENT_BIT)
        memcpy(cur_color, s.color, sizeof(cur_color));
}

void gles_DrawBuffer(GLenum mode)
{
    GLenum buf = mode;
    if (mode == GL_BACK || mode == GL_FRONT)
        buf = GL_BACK;
    glDrawBuffers(1, &buf);
}

void gles_ReadBuffer(GLenum mode) { glReadBuffer(mode == GL_FRONT ? GL_BACK : mode); }

static void set_min_filter(TexInfo &info)
{
    GLint f = info.min_filter;
    if (!info.mips && f == GL_LINEAR_MIPMAP_LINEAR || !info.mips && f == GL_LINEAR_MIPMAP_NEAREST)
        f = GL_LINEAR;
    else if (!info.mips && f != GL_NEAREST)
        f = f == GL_LINEAR ? GL_LINEAR : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f);
}

void gles_CopyTexSubImage2D(GLenum target, GLint level, GLint xo, GLint yo, GLint x, GLint y, GLsizei w, GLsizei h)
{
    // glCopyTexSubImage2D of GLES takes no depth, and only colors of the same kind: blit them
    const GLuint tex = bound_texture();
    const bool depth = tex_format(texinfo[tex].internal_format).format == GL_DEPTH_COMPONENT;
    GLint draw_fbo = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_fbo);
    const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    glDisable(GL_SCISSOR_TEST);
    GLuint to = 0;
    glGenFramebuffers(1, &to);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, to);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, depth ? GL_DEPTH_ATTACHMENT : GL_COLOR_ATTACHMENT0, target, tex, level);
    glBlitFramebuffer(x, y, x + w, y + h, xo, yo, xo + w, yo + h, depth ? GL_DEPTH_BUFFER_BIT : GL_COLOR_BUFFER_BIT,
                      GL_NEAREST);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, GLuint(draw_fbo));
    glDeleteFramebuffers(1, &to);
    if (scissor)
        glEnable(GL_SCISSOR_TEST);
}

void gles_CopyTexImage2D(GLenum target, GLint level, GLenum internalFormat, GLint x, GLint y, GLsizei width,
                         GLsizei height, GLint border)
{
    gles_TexImage2D(target, level, GLint(internalFormat), width, height, border, GL_RGBA, GL_UNSIGNED_BYTE, 0);
    gles_CopyTexSubImage2D(target, level, 0, 0, x, y, width, height);
}

void gles_TexImage2D(GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height, GLint border,
                     GLenum format, GLenum type, const void *pixels)
{
    const TexFormat to = tex_format(GLenum(internalformat));
    if (to.parts && pixels && width > 0 && height > 0)
    {
        const std::vector<unsigned char> bytes = convert_pixels(to, width, height, format, type, pixels);
        GLint align = 4;
        glGetIntegerv(GL_UNPACK_ALIGNMENT, &align);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(target, level, to.internal, width, height, border, to.format, to.type, bytes.data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, align);
    }
    else
        glTexImage2D(target, level, to.internal, width, height, border, to.format, to.type, to.parts ? NULL : pixels);
    if (target != GL_TEXTURE_2D)
        return;
    TexInfo &info = texinfo[bound_texture()];
    if (level)
    {
        info.mips = true;
        set_min_filter(info);
        return;
    }
    if (!info.min_filter)
        info.min_filter = GL_NEAREST_MIPMAP_LINEAR; // as OpenGL has it at first
    info.w = width;
    info.h = height;
    info.internal_format = GLenum(internalformat);
    info.mips = false;
    set_min_filter(info);
    static const GLenum part[4] = {GL_TEXTURE_SWIZZLE_R, GL_TEXTURE_SWIZZLE_G, GL_TEXTURE_SWIZZLE_B,
                                   GL_TEXTURE_SWIZZLE_A};
    for (int i = 0; i < 4; i++)
        glTexParameteri(GL_TEXTURE_2D, part[i], to.swizzle[i]);
}

void gles_TexSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset, GLsizei width, GLsizei height,
                        GLenum format, GLenum type, const void *pixels)
{
    const TexFormat to = tex_format(texinfo[bound_texture()].internal_format);
    if (!to.parts)
    {
        glTexSubImage2D(target, level, xoffset, yoffset, width, height, format, type, pixels);
        return;
    }
    const std::vector<unsigned char> bytes = convert_pixels(to, width, height, format, type, pixels);
    GLint align = 4;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &align);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(target, level, xoffset, yoffset, width, height, to.format, to.type, bytes.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, align);
}

static GLenum map_clamp(GLenum v)
{
    if (v == GL_CLAMP || v == GL_CLAMP_TO_BORDER)
        return GL_CLAMP_TO_EDGE;
    return v;
}

void gles_TexParameteri(GLenum target, GLenum pname, GLint param)
{
    if (pname == GL_TEXTURE_WRAP_S || pname == GL_TEXTURE_WRAP_T)
        param = GLint(map_clamp(GLenum(param)));
    if (pname == GL_GENERATE_MIPMAP)
        return;
    if (pname == GL_TEXTURE_MIN_FILTER && target == GL_TEXTURE_2D)
    {
        TexInfo &info = texinfo[bound_texture()];
        info.min_filter = param;
        set_min_filter(info);
        return;
    }
    glTexParameteri(target, pname, param);
}
void gles_TexParameterf(GLenum target, GLenum pname, GLfloat param)
{
    if (pname == GL_TEXTURE_MAX_ANISOTROPY_EXT)
    {
        if (has_anisotropy)
            glTexParameterf(target, pname, param);
        return;
    }
    gles_TexParameteri(target, pname, GLint(param));
}
void gles_TexParameterfv(GLenum target, GLenum pname, const GLfloat *params)
{
    if (pname == GL_TEXTURE_BORDER_COLOR)
        return;
    gles_TexParameterf(target, pname, params[0]);
}

void mip_size(const TexInfo &info, GLint level, GLsizei &w, GLsizei &h)
{
    w = info.w;
    h = info.h;
    if (level < 0 || w <= 0 || h <= 0 || (level > 0 && !info.mips))
    {
        w = h = 0;
        return;
    }
    for (GLint i = 0; i < level; i++)
    {
        if (w == 1 && h == 1)
        {
            w = h = 0;
            return;
        }
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
    }
}

void gles_GetTexLevelParameteriv(GLenum, GLint level, GLenum pname, GLint *params)
{
    const GLuint tex = bound_texture();
    TexInfo info = texinfo[tex];
    GLsizei w = 0, h = 0;
    mip_size(info, level, w, h);
    if (pname == GL_TEXTURE_WIDTH)
        *params = w;
    else if (pname == GL_TEXTURE_HEIGHT)
        *params = h;
    else
        *params = 0;
}

// GLES reads RGBA bytes from everything but floats.  Put them in the format and the row padding that was asked for.
static void read_pixels(GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLenum type, void *pixels,
                        const TexFormat &from)
{
    if (width <= 0 || height <= 0)
        return;
    const bool real = from.type == GL_FLOAT;
    std::vector<unsigned char> bytes(real ? 0 : size_t(width) * height * 4);
    std::vector<float> floats(real ? size_t(width) * height * 4 : 0);
    if (real)
        glReadPixels(x, y, width, height, GL_RGBA, GL_FLOAT, floats.data());
    else
        glReadPixels(x, y, width, height, GL_RGBA, GL_UNSIGNED_BYTE, bytes.data());
    const int parts = format_parts(format), size = type == GL_FLOAT ? 4 : 1;
    GLint align = 4;
    glGetIntegerv(GL_PACK_ALIGNMENT, &align);
    const size_t row = (size_t(width) * parts * size + align - 1) / align * align;
    for (GLsizei py = 0; py < height; py++)
        for (GLsizei px = 0; px < width; px++)
        {
            const size_t at = (size_t(py) * width + px) * 4;
            float raw[4], v[4];
            for (int i = 0; i < 4; i++)
                raw[i] = real ? floats[at + i] : bytes[at + i] / 255.0f;
            for (int i = 0; i < 4; i++)
            {
                const GLint s = from.swizzle[i];
                v[i] = s == GL_ONE ? 1 : s == GL_RED ? raw[0] : s == GL_GREEN ? raw[1]
                     : s == GL_BLUE ? raw[2] : raw[3];
            }
            if (format == GL_BGR || format == GL_BGRA)
                std::swap(v[0], v[2]);
            else if (format == GL_ALPHA)
                v[0] = v[3];
            unsigned char *d = static_cast<unsigned char *>(pixels) + py * row + size_t(px) * parts * size;
            for (int i = 0; i < parts; i++)
                if (size == 4)
                    memcpy(d + i * 4, &v[i], 4);
                else
                    d[i] = (unsigned char)(v[i] <= 0 ? 0 : v[i] >= 1 ? 255 : v[i] * 255.0f + 0.5f);
        }
}

void gles_GetTexImage(GLenum, GLint level, GLenum format, GLenum type, void *pixels)
{
    const GLuint tex = bound_texture();
    TexInfo info = texinfo[tex];
    GLsizei w = 0, h = 0;
    mip_size(info, level, w, h);
    if (w <= 0 || h <= 0)
        return;
    GLint old = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &old);
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, level);
    read_pixels(0, 0, w, h, format, type, pixels, tex_format(info.internal_format));
    glBindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(old));
    glDeleteFramebuffers(1, &fbo);
}

void gles_ReadPixels(GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLenum type, void *pixels)
{
    read_pixels(x, y, width, height, format, type, pixels, tex_format(GL_RGBA));
}

// --- GLU ------------------------------------------------------------------------

extern "C" {
const GLubyte *gluErrorString(GLenum error)
{
    switch (error)
    {
    case GL_INVALID_ENUM:
        return reinterpret_cast<const GLubyte *>("invalid enumerant");
    case GL_INVALID_VALUE:
        return reinterpret_cast<const GLubyte *>("invalid value");
    case GL_INVALID_OPERATION:
        return reinterpret_cast<const GLubyte *>("invalid operation");
    case GL_OUT_OF_MEMORY:
        return reinterpret_cast<const GLubyte *>("out of memory");
    default:
        return reinterpret_cast<const GLubyte *>("OpenGL error");
    }
}

void gluOrtho2D(GLdouble left, GLdouble right, GLdouble bottom, GLdouble top)
{
    gles_Ortho(left, right, bottom, top, -1.0, 1.0);
}

void gluPerspective(GLdouble fovy, GLdouble aspect, GLdouble zNear, GLdouble zFar)
{
    double f = 1.0 / tan(fovy * 3.141592653589793 / 360.0);
    Mat4 t = ident();
    t.m[0] = float(f / aspect);
    t.m[5] = float(f);
    t.m[10] = float((zFar + zNear) / (zNear - zFar));
    t.m[11] = -1.f;
    t.m[14] = float((2.0 * zFar * zNear) / (zNear - zFar));
    t.m[15] = 0.f;
    *current_matrix() = mul(*current_matrix(), t);
}

GLint gluProject(GLdouble objx, GLdouble objy, GLdouble objz, const GLdouble *model, const GLdouble *projm,
                 const GLint *view, GLdouble *wx, GLdouble *wy, GLdouble *wz)
{
    double in[4] = {objx, objy, objz, 1.0};
    double eye[4], clip[4];
    for (int i = 0; i < 4; i++)
        eye[i] = model[0 * 4 + i] * in[0] + model[1 * 4 + i] * in[1] + model[2 * 4 + i] * in[2] + model[3 * 4 + i] * in[3];
    for (int i = 0; i < 4; i++)
        clip[i] = projm[0 * 4 + i] * eye[0] + projm[1 * 4 + i] * eye[1] + projm[2 * 4 + i] * eye[2] +
                  projm[3 * 4 + i] * eye[3];
    if (clip[3] == 0.0)
        return 0;
    double ndc[3] = {clip[0] / clip[3], clip[1] / clip[3], clip[2] / clip[3]};
    *wx = view[0] + (1.0 + ndc[0]) * view[2] / 2.0;
    *wy = view[1] + (1.0 + ndc[1]) * view[3] / 2.0;
    *wz = (1.0 + ndc[2]) / 2.0;
    return 1;
}

GLint gluBuild2DMipmaps(GLenum target, GLint internalFormat, GLsizei width, GLsizei height, GLenum format, GLenum type,
                        const void *data)
{
    gles_TexImage2D(target, 0, internalFormat, width, height, 0, format, type, data);
    gles_GenerateMipmap(target);
    return 0;
}
}
