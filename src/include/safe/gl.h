// -*- C++ -*-
// Vouched OpenGL wrappers. OpenGL itself is not a Safe C++ library, so each
// body is DL_UNSAFE and calls the GL entry point with the same arguments.
// Where a call has an obvious size or pointer rule, the wrapper checks it
// before the GL call. Names drop the gl prefix so GLEW macros do not rewrite
// safe::BindTexture and the rest.
//
// This header does not make OpenGL safe. It draws a reviewed boundary and
// keeps call sites from talking to the unchecked GL names directly.
#pragma once

#include "safe/unsafe.h"

#include <cstdlib>
#include <vector>

// GLEW has to be included before GL/gl.h. Include this header before any
// other OpenGL header in the translation unit.
#if defined(_WIN32) || defined(__MINGW32__)
#  ifndef GLEW_STATIC
#    define GLEW_STATIC
#  endif
#endif
#if defined(__linux__) || defined(_WIN32) || defined(__MINGW32__)
#  ifndef GLEW_NO_GDL
#    define GLEW_NO_GDL
#  endif
#endif
#include <GL/glew.h>
#include <GL/glu.h>

#ifdef __ANDROID__
#include "gles_compat.h"
#endif

#ifdef __ANDROID__
#define DL_GL(name) gles_##name
#else
#define DL_GL(name) gl##name
#endif

namespace safe
{

DL_UNSAFE inline void ActiveTexture(GLenum texture)
{
    DL_GL(ActiveTexture)(texture);
}

DL_UNSAFE inline void AlphaFunc(GLenum func, GLclampf ref)
{
    DL_GL(AlphaFunc)(func, ref);
}

DL_UNSAFE inline void AttachShader(GLuint program, GLuint shader)
{
    DL_GL(AttachShader)(program, shader);
}

DL_UNSAFE inline void Begin(GLenum mode)
{
    DL_GL(Begin)(mode);
}

DL_UNSAFE inline void BindBuffer(GLenum target, GLuint buffer)
{
    DL_GL(BindBuffer)(target, buffer);
}

DL_UNSAFE inline void BindBufferBase(GLenum target, GLuint index, GLuint buffer)
{
    DL_GL(BindBufferBase)(target, index, buffer);
}

DL_UNSAFE inline void BindFramebuffer(GLenum target, GLuint framebuffer)
{
    DL_GL(BindFramebuffer)(target, framebuffer);
}

DL_UNSAFE inline void BindRenderbuffer(GLenum target, GLuint renderbuffer)
{
    DL_GL(BindRenderbuffer)(target, renderbuffer);
}

DL_UNSAFE inline void BindSampler(GLuint unit, GLuint sampler)
{
    DL_GL(BindSampler)(unit, sampler);
}

DL_UNSAFE inline void BindTexture(GLenum target, GLuint texture)
{
    DL_GL(BindTexture)(target, texture);
}

DL_UNSAFE inline void BindVertexArray(GLuint array)
{
    DL_GL(BindVertexArray)(array);
}

DL_UNSAFE inline void BlendFunc(GLenum sfactor, GLenum dfactor)
{
    DL_GL(BlendFunc)(sfactor, dfactor);
}

DL_UNSAFE inline void BlendFuncSeparate(GLenum sfactorRGB, GLenum dfactorRGB, GLenum sfactorAlpha, GLenum dfactorAlpha)
{
    DL_GL(BlendFuncSeparate)(sfactorRGB, dfactorRGB, sfactorAlpha, dfactorAlpha);
}

DL_UNSAFE inline void BlitFramebuffer(GLint srcX0, GLint srcY0, GLint srcX1, GLint srcY1, GLint dstX0, GLint dstY0, GLint dstX1, GLint dstY1, GLbitfield mask, GLenum filter)
{
    DL_GL(BlitFramebuffer)(srcX0, srcY0, srcX1, srcY1, dstX0, dstY0, dstX1, dstY1, mask, filter);
}

DL_UNSAFE inline void BufferData(GLenum target, GLsizeiptr size, const void* data, GLenum usage)
{
    if (size < 0) std::abort();
    DL_GL(BufferData)(target, size, data, usage);
}

DL_UNSAFE inline void BufferSubData(GLenum target, GLintptr offset, GLsizeiptr size, const void* data)
{
    if (size < 0 || (size > 0 && data == 0)) std::abort();
    DL_GL(BufferSubData)(target, offset, size, data);
}

DL_UNSAFE inline GLenum CheckFramebufferStatus(GLenum target)
{
    return DL_GL(CheckFramebufferStatus)(target);
}

DL_UNSAFE inline void Clear(GLbitfield mask)
{
    DL_GL(Clear)(mask);
}

DL_UNSAFE inline void ClearColor(GLclampf red, GLclampf green, GLclampf blue, GLclampf alpha)
{
    DL_GL(ClearColor)(red, green, blue, alpha);
}

DL_UNSAFE inline void ClientActiveTexture(GLenum texture)
{
    DL_GL(ClientActiveTexture)(texture);
}

DL_UNSAFE inline void Color3f(GLfloat red, GLfloat green, GLfloat blue)
{
    DL_GL(Color3f)(red, green, blue);
}

DL_UNSAFE inline void Color4f(GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha)
{
    DL_GL(Color4f)(red, green, blue, alpha);
}

DL_UNSAFE inline void Color4fv(const GLfloat *v)
{
    DL_GL(Color4fv)(v);
}

DL_UNSAFE inline void Color4ub(GLubyte red, GLubyte green, GLubyte blue, GLubyte alpha)
{
    DL_GL(Color4ub)(red, green, blue, alpha);
}

DL_UNSAFE inline void ColorMask(GLboolean red, GLboolean green, GLboolean blue, GLboolean alpha)
{
    DL_GL(ColorMask)(red, green, blue, alpha);
}

DL_UNSAFE inline void ColorPointer(GLint size, GLenum type, GLsizei stride, const void *pointer)
{
    DL_GL(ColorPointer)(size, type, stride, pointer);
}

DL_UNSAFE inline void CompileShader(GLuint shader)
{
    DL_GL(CompileShader)(shader);
}

DL_UNSAFE inline void CopyTexImage2D(GLenum target, GLint level, GLenum internalFormat, GLint x, GLint y, GLsizei width, GLsizei height, GLint border)
{
    if (width < 0 || height < 0) std::abort();
    DL_GL(CopyTexImage2D)(target, level, internalFormat, x, y, width, height, border);
}

DL_UNSAFE inline void CopyTexSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset, GLint x, GLint y, GLsizei width, GLsizei height)
{
    if (width < 0 || height < 0) std::abort();
    DL_GL(CopyTexSubImage2D)(target, level, xoffset, yoffset, x, y, width, height);
}

DL_UNSAFE inline GLuint CreateProgram()
{
    return DL_GL(CreateProgram)();
}

DL_UNSAFE inline GLuint CreateShader(GLenum type)
{
    return DL_GL(CreateShader)(type);
}

DL_UNSAFE inline void CullFace(GLenum mode)
{
    DL_GL(CullFace)(mode);
}

DL_UNSAFE inline void DeleteBuffers(GLsizei n, const GLuint* buffers)
{
    DL_GL(DeleteBuffers)(n, buffers);
}

DL_UNSAFE inline void DeleteFramebuffers(GLsizei n, const GLuint* framebuffers)
{
    DL_GL(DeleteFramebuffers)(n, framebuffers);
}

DL_UNSAFE inline void DeleteProgram(GLuint program)
{
    DL_GL(DeleteProgram)(program);
}

DL_UNSAFE inline void DeleteRenderbuffers(GLsizei n, const GLuint* renderbuffers)
{
    DL_GL(DeleteRenderbuffers)(n, renderbuffers);
}

DL_UNSAFE inline void DeleteSamplers(GLsizei count, const GLuint * samplers)
{
    DL_GL(DeleteSamplers)(count, samplers);
}

DL_UNSAFE inline void DeleteShader(GLuint shader)
{
    DL_GL(DeleteShader)(shader);
}

DL_UNSAFE inline void DeleteTextures(GLsizei n, const GLuint *textures)
{
    DL_GL(DeleteTextures)(n, textures);
}

DL_UNSAFE inline void DeleteVertexArrays(GLsizei n, const GLuint* arrays)
{
    DL_GL(DeleteVertexArrays)(n, arrays);
}

DL_UNSAFE inline void DepthFunc(GLenum func)
{
    DL_GL(DepthFunc)(func);
}

DL_UNSAFE inline void DepthMask(GLboolean flag)
{
    DL_GL(DepthMask)(flag);
}

DL_UNSAFE inline void Disable(GLenum cap)
{
    DL_GL(Disable)(cap);
}

DL_UNSAFE inline void DisableClientState(GLenum array)
{
    DL_GL(DisableClientState)(array);
}

DL_UNSAFE inline void DrawArrays(GLenum mode, GLint first, GLsizei count)
{
    if (count < 0) std::abort();
    DL_GL(DrawArrays)(mode, first, count);
}

DL_UNSAFE inline void DrawBuffer(GLenum mode)
{
    DL_GL(DrawBuffer)(mode);
}

DL_UNSAFE inline void DrawBuffers(GLsizei n, const GLenum* bufs)
{
    DL_GL(DrawBuffers)(n, bufs);
}

DL_UNSAFE inline void DrawElements(GLenum mode, GLsizei count, GLenum type, const void *indices)
{
    if (count < 0 || (count > 0 && indices == 0)) std::abort();
    DL_GL(DrawElements)(mode, count, type, indices);
}

DL_UNSAFE inline void Enable(GLenum cap)
{
    DL_GL(Enable)(cap);
}

DL_UNSAFE inline void EnableClientState(GLenum array)
{
    DL_GL(EnableClientState)(array);
}

DL_UNSAFE inline void EnableVertexAttribArray(GLuint index)
{
    DL_GL(EnableVertexAttribArray)(index);
}

DL_UNSAFE inline void End()
{
    DL_GL(End)();
}

DL_UNSAFE inline void Finish()
{
    DL_GL(Finish)();
}

DL_UNSAFE inline void Fogf(GLenum pname, GLfloat param)
{
    DL_GL(Fogf)(pname, param);
}

DL_UNSAFE inline void Fogfv(GLenum pname, const GLfloat *params)
{
    DL_GL(Fogfv)(pname, params);
}

DL_UNSAFE inline void Fogi(GLenum pname, GLint param)
{
    DL_GL(Fogi)(pname, param);
}

DL_UNSAFE inline void FramebufferRenderbuffer(GLenum target, GLenum attachment, GLenum renderbuffertarget, GLuint renderbuffer)
{
    DL_GL(FramebufferRenderbuffer)(target, attachment, renderbuffertarget, renderbuffer);
}

DL_UNSAFE inline void FramebufferTexture2D(GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level)
{
    DL_GL(FramebufferTexture2D)(target, attachment, textarget, texture, level);
}

DL_UNSAFE inline void FrontFace(GLenum mode)
{
    DL_GL(FrontFace)(mode);
}

DL_UNSAFE inline void GenBuffers(GLsizei n, GLuint* buffers)
{
    DL_GL(GenBuffers)(n, buffers);
}

DL_UNSAFE inline void GenFramebuffers(GLsizei n, GLuint* framebuffers)
{
    DL_GL(GenFramebuffers)(n, framebuffers);
}

DL_UNSAFE inline void GenRenderbuffers(GLsizei n, GLuint* renderbuffers)
{
    DL_GL(GenRenderbuffers)(n, renderbuffers);
}

DL_UNSAFE inline void GenSamplers(GLsizei count, GLuint* samplers)
{
    DL_GL(GenSamplers)(count, samplers);
}

DL_UNSAFE inline void GenTextures(GLsizei n, GLuint *textures)
{
    DL_GL(GenTextures)(n, textures);
}

DL_UNSAFE inline void GenVertexArrays(GLsizei n, GLuint* arrays)
{
    DL_GL(GenVertexArrays)(n, arrays);
}

DL_UNSAFE inline void GenerateMipmap(GLenum target)
{
    DL_GL(GenerateMipmap)(target);
}

DL_UNSAFE inline GLint GetAttribLocation(GLuint program, const GLchar* name)
{
    return DL_GL(GetAttribLocation)(program, name);
}

DL_UNSAFE inline void GetBooleanv(GLenum pname, GLboolean *params)
{
    DL_GL(GetBooleanv)(pname, params);
}

DL_UNSAFE inline void GetDoublev(GLenum pname, GLdouble *params)
{
    DL_GL(GetDoublev)(pname, params);
}

DL_UNSAFE inline GLenum GetError()
{
    return DL_GL(GetError)();
}

DL_UNSAFE inline void GetFloatv(GLenum pname, GLfloat *params)
{
    DL_GL(GetFloatv)(pname, params);
}

DL_UNSAFE inline void GetIntegerv(GLenum pname, GLint *params)
{
    DL_GL(GetIntegerv)(pname, params);
}

DL_UNSAFE inline void GetProgramInfoLog(GLuint program, GLsizei bufSize, GLsizei* length, GLchar* infoLog)
{
    DL_GL(GetProgramInfoLog)(program, bufSize, length, infoLog);
}

DL_UNSAFE inline void GetProgramiv(GLuint program, GLenum pname, GLint* param)
{
    DL_GL(GetProgramiv)(program, pname, param);
}

DL_UNSAFE inline void GetShaderInfoLog(GLuint shader, GLsizei bufSize, GLsizei* length, GLchar* infoLog)
{
    DL_GL(GetShaderInfoLog)(shader, bufSize, length, infoLog);
}

DL_UNSAFE inline void GetShaderiv(GLuint shader, GLenum pname, GLint* param)
{
    DL_GL(GetShaderiv)(shader, pname, param);
}

DL_UNSAFE inline const GLubyte * GetString(GLenum name)
{
    return DL_GL(GetString)(name);
}

DL_UNSAFE inline void GetTexImage(GLenum target, GLint level, GLenum format, GLenum type, void *pixels)
{
    if (pixels == 0) std::abort();
    DL_GL(GetTexImage)(target, level, format, type, pixels);
}

DL_UNSAFE inline void GetTexLevelParameteriv(GLenum target, GLint level, GLenum pname, GLint *params)
{
    DL_GL(GetTexLevelParameteriv)(target, level, pname, params);
}

DL_UNSAFE inline GLuint GetUniformBlockIndex(GLuint program, const GLchar *uniformBlockName)
{
    return DL_GL(GetUniformBlockIndex)(program, uniformBlockName);
}

DL_UNSAFE inline GLint GetUniformLocation(GLuint program, const GLchar* name)
{
    return DL_GL(GetUniformLocation)(program, name);
}

DL_UNSAFE inline GLboolean IsEnabled(GLenum cap)
{
    return DL_GL(IsEnabled)(cap);
}

DL_UNSAFE inline void LightModelfv(GLenum pname, const GLfloat *params)
{
    DL_GL(LightModelfv)(pname, params);
}

DL_UNSAFE inline void LineWidth(GLfloat width)
{
    DL_GL(LineWidth)(width);
}

DL_UNSAFE inline void LinkProgram(GLuint program)
{
    DL_GL(LinkProgram)(program);
}

DL_UNSAFE inline void LoadIdentity()
{
    DL_GL(LoadIdentity)();
}

DL_UNSAFE inline void MatrixMode(GLenum mode)
{
    DL_GL(MatrixMode)(mode);
}

DL_UNSAFE inline void MultMatrixf(const GLfloat *m)
{
    DL_GL(MultMatrixf)(m);
}

DL_UNSAFE inline void Normal3f(GLfloat nx, GLfloat ny, GLfloat nz)
{
    DL_GL(Normal3f)(nx, ny, nz);
}

DL_UNSAFE inline void Normal3fv(const GLfloat *v)
{
    DL_GL(Normal3fv)(v);
}

DL_UNSAFE inline void NormalPointer(GLenum type, GLsizei stride, const void *pointer)
{
    DL_GL(NormalPointer)(type, stride, pointer);
}

DL_UNSAFE inline void Ortho(GLdouble left, GLdouble right, GLdouble bottom, GLdouble top, GLdouble zNear, GLdouble zFar)
{
    DL_GL(Ortho)(left, right, bottom, top, zNear, zFar);
}

DL_UNSAFE inline void PixelStorei(GLenum pname, GLint param)
{
    DL_GL(PixelStorei)(pname, param);
}

DL_UNSAFE inline void PointParameterf(GLenum pname, GLfloat param)
{
    DL_GL(PointParameterf)(pname, param);
}

DL_UNSAFE inline void PointParameterfv(GLenum pname, const GLfloat *params)
{
    DL_GL(PointParameterfv)(pname, params);
}

DL_UNSAFE inline void PointSize(GLfloat size)
{
    DL_GL(PointSize)(size);
}

DL_UNSAFE inline void PolygonMode(GLenum face, GLenum mode)
{
    DL_GL(PolygonMode)(face, mode);
}

DL_UNSAFE inline void PolygonOffset(GLfloat factor, GLfloat units)
{
    DL_GL(PolygonOffset)(factor, units);
}

DL_UNSAFE inline void PopAttrib()
{
    DL_GL(PopAttrib)();
}

DL_UNSAFE inline void PopMatrix()
{
    DL_GL(PopMatrix)();
}

DL_UNSAFE inline void PushAttrib(GLbitfield mask)
{
    DL_GL(PushAttrib)(mask);
}

DL_UNSAFE inline void PushMatrix()
{
    DL_GL(PushMatrix)();
}

DL_UNSAFE inline void ReadBuffer(GLenum mode)
{
    DL_GL(ReadBuffer)(mode);
}

DL_UNSAFE inline void ReadPixels(GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLenum type, void *pixels)
{
    if (width < 0 || height < 0 || (width > 0 && height > 0 && pixels == 0)) std::abort();
    DL_GL(ReadPixels)(x, y, width, height, format, type, pixels);
}

DL_UNSAFE inline void Rectf(GLfloat x1, GLfloat y1, GLfloat x2, GLfloat y2)
{
    DL_GL(Rectf)(x1, y1, x2, y2);
}

DL_UNSAFE inline void RenderbufferStorage(GLenum target, GLenum internalformat, GLsizei width, GLsizei height)
{
    DL_GL(RenderbufferStorage)(target, internalformat, width, height);
}

DL_UNSAFE inline void Rotatef(GLfloat angle, GLfloat x, GLfloat y, GLfloat z)
{
    DL_GL(Rotatef)(angle, x, y, z);
}

DL_UNSAFE inline void SamplerParameteri(GLuint sampler, GLenum pname, GLint param)
{
    DL_GL(SamplerParameteri)(sampler, pname, param);
}

DL_UNSAFE inline void Scalef(GLfloat x, GLfloat y, GLfloat z)
{
    DL_GL(Scalef)(x, y, z);
}

DL_UNSAFE inline void Scissor(GLint x, GLint y, GLsizei width, GLsizei height)
{
    if (width < 0 || height < 0) std::abort();
    DL_GL(Scissor)(x, y, width, height);
}

DL_UNSAFE inline void ShadeModel(GLenum mode)
{
    DL_GL(ShadeModel)(mode);
}

DL_UNSAFE inline void ShaderSource(GLuint shader, GLsizei count, const GLchar *const* string, const GLint* length)
{
    if (count < 0 || string == 0) std::abort();
    DL_GL(ShaderSource)(shader, count, string, length);
}

/// An array of vec4.
DL_UNSAFE inline void Uniform4fv(GLint location, const std::vector<float> &values)
{
    DL_GL(Uniform4fv)(location, GLsizei(values.size() / 4), values.data());
}

/// A picture of four bytes a pixel, or of four numbers.
DL_UNSAFE inline void TexPixels(GLsizei width, GLsizei height, const std::vector<unsigned char> &pixels)
{
    if (pixels.size() != size_t(width) * size_t(height) * 4) std::abort();
    DL_GL(TexImage2D)(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
}

DL_UNSAFE inline void TexPixels(GLsizei width, GLsizei height, const std::vector<float> &pixels)
{
    if (pixels.size() != size_t(width) * size_t(height) * 4) std::abort();
    DL_GL(TexImage2D)(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_FLOAT, pixels.data());
}

/// The whole source of a shader, ended by a zero.
DL_UNSAFE inline void ShaderText(GLuint shader, const GLchar *text)
{
    if (text == 0) std::abort();
    DL_GL(ShaderSource)(shader, 1, &text, 0);
}

DL_UNSAFE inline void TexCoord2f(GLfloat s, GLfloat t)
{
    DL_GL(TexCoord2f)(s, t);
}

DL_UNSAFE inline void TexCoord3f(GLfloat s, GLfloat t, GLfloat r)
{
    DL_GL(TexCoord3f)(s, t, r);
}

DL_UNSAFE inline void TexCoordPointer(GLint size, GLenum type, GLsizei stride, const void *pointer)
{
    DL_GL(TexCoordPointer)(size, type, stride, pointer);
}

DL_UNSAFE inline void TexEnvi(GLenum target, GLenum pname, GLint param)
{
    DL_GL(TexEnvi)(target, pname, param);
}

DL_UNSAFE inline void TexGeni(GLenum coord, GLenum pname, GLint param)
{
    DL_GL(TexGeni)(coord, pname, param);
}

DL_UNSAFE inline void TexImage2D(GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height, GLint border, GLenum format, GLenum type, const void *pixels)
{
    if (width < 0 || height < 0) std::abort();
    DL_GL(TexImage2D)(target, level, internalformat, width, height, border, format, type, pixels);
}

DL_UNSAFE inline void TexParameterf(GLenum target, GLenum pname, GLfloat param)
{
    DL_GL(TexParameterf)(target, pname, param);
}

DL_UNSAFE inline void TexParameterfv(GLenum target, GLenum pname, const GLfloat *params)
{
    DL_GL(TexParameterfv)(target, pname, params);
}

DL_UNSAFE inline void TexParameteri(GLenum target, GLenum pname, GLint param)
{
    DL_GL(TexParameteri)(target, pname, param);
}

DL_UNSAFE inline void TexSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset, GLsizei width, GLsizei height, GLenum format, GLenum type, const void *pixels)
{
    if (width < 0 || height < 0) std::abort();
    DL_GL(TexSubImage2D)(target, level, xoffset, yoffset, width, height, format, type, pixels);
}

DL_UNSAFE inline void Translatef(GLfloat x, GLfloat y, GLfloat z)
{
    DL_GL(Translatef)(x, y, z);
}

DL_UNSAFE inline void Uniform1f(GLint location, GLfloat v0)
{
    DL_GL(Uniform1f)(location, v0);
}

DL_UNSAFE inline void Uniform1i(GLint location, GLint v0)
{
    DL_GL(Uniform1i)(location, v0);
}

DL_UNSAFE inline void Uniform2f(GLint location, GLfloat v0, GLfloat v1)
{
    DL_GL(Uniform2f)(location, v0, v1);
}

DL_UNSAFE inline void Uniform2fv(GLint location, GLsizei count, const GLfloat* value)
{
    DL_GL(Uniform2fv)(location, count, value);
}

DL_UNSAFE inline void Uniform3f(GLint location, GLfloat v0, GLfloat v1, GLfloat v2)
{
    DL_GL(Uniform3f)(location, v0, v1, v2);
}

DL_UNSAFE inline void Uniform3fv(GLint location, GLsizei count, const GLfloat* value)
{
    DL_GL(Uniform3fv)(location, count, value);
}

DL_UNSAFE inline void Uniform4f(GLint location, GLfloat v0, GLfloat v1, GLfloat v2, GLfloat v3)
{
    DL_GL(Uniform4f)(location, v0, v1, v2, v3);
}

DL_UNSAFE inline void Uniform4fv(GLint location, GLsizei count, const GLfloat* value)
{
    DL_GL(Uniform4fv)(location, count, value);
}

DL_UNSAFE inline void UniformBlockBinding(GLuint program, GLuint uniformBlockIndex, GLuint uniformBlockBinding)
{
    DL_GL(UniformBlockBinding)(program, uniformBlockIndex, uniformBlockBinding);
}

DL_UNSAFE inline void UniformMatrix3fv(GLint location, GLsizei count, GLboolean transpose, const GLfloat* value)
{
    DL_GL(UniformMatrix3fv)(location, count, transpose, value);
}

DL_UNSAFE inline void UniformMatrix4fv(GLint location, GLsizei count, GLboolean transpose, const GLfloat* value)
{
    DL_GL(UniformMatrix4fv)(location, count, transpose, value);
}

DL_UNSAFE inline void UseProgram(GLuint program)
{
    DL_GL(UseProgram)(program);
}

DL_UNSAFE inline void ValidateProgram(GLuint program)
{
    DL_GL(ValidateProgram)(program);
}

DL_UNSAFE inline void Vertex2f(GLfloat x, GLfloat y)
{
    DL_GL(Vertex2f)(x, y);
}

DL_UNSAFE inline void Vertex3f(GLfloat x, GLfloat y, GLfloat z)
{
    DL_GL(Vertex3f)(x, y, z);
}

DL_UNSAFE inline void Vertex3fv(const GLfloat *v)
{
    DL_GL(Vertex3fv)(v);
}

DL_UNSAFE inline void VertexAttrib3fv(GLuint index, const GLfloat* v)
{
    DL_GL(VertexAttrib3fv)(index, v);
}

DL_UNSAFE inline void VertexAttribPointer(GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void* pointer)
{
    DL_GL(VertexAttribPointer)(index, size, type, normalized, stride, pointer);
}

DL_UNSAFE inline void VertexPointer(GLint size, GLenum type, GLsizei stride, const void *pointer)
{
    DL_GL(VertexPointer)(size, type, stride, pointer);
}

DL_UNSAFE inline void Viewport(GLint x, GLint y, GLsizei width, GLsizei height)
{
    if (width < 0 || height < 0) std::abort();
    DL_GL(Viewport)(x, y, width, height);
}

DL_UNSAFE inline GLint Build2DMipmaps(GLenum target, GLint internalFormat, GLsizei width, GLsizei height,
                                      GLenum format, GLenum type, const void *data)
{
    return gluBuild2DMipmaps(target, internalFormat, width, height, format, type, data);
}

} // namespace safe
