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

namespace safe
{

DL_UNSAFE inline void ActiveTexture(GLenum texture)
{
    glActiveTexture(texture);
}

DL_UNSAFE inline void AlphaFunc(GLenum func, GLclampf ref)
{
    glAlphaFunc(func, ref);
}

DL_UNSAFE inline void AttachShader(GLuint program, GLuint shader)
{
    glAttachShader(program, shader);
}

DL_UNSAFE inline void Begin(GLenum mode)
{
    glBegin(mode);
}

DL_UNSAFE inline void BindBuffer(GLenum target, GLuint buffer)
{
    glBindBuffer(target, buffer);
}

DL_UNSAFE inline void BindBufferBase(GLenum target, GLuint index, GLuint buffer)
{
    glBindBufferBase(target, index, buffer);
}

DL_UNSAFE inline void BindFramebuffer(GLenum target, GLuint framebuffer)
{
    glBindFramebuffer(target, framebuffer);
}

DL_UNSAFE inline void BindRenderbuffer(GLenum target, GLuint renderbuffer)
{
    glBindRenderbuffer(target, renderbuffer);
}

DL_UNSAFE inline void BindSampler(GLuint unit, GLuint sampler)
{
    glBindSampler(unit, sampler);
}

DL_UNSAFE inline void BindTexture(GLenum target, GLuint texture)
{
    glBindTexture(target, texture);
}

DL_UNSAFE inline void BindVertexArray(GLuint array)
{
    glBindVertexArray(array);
}

DL_UNSAFE inline void BlendFunc(GLenum sfactor, GLenum dfactor)
{
    glBlendFunc(sfactor, dfactor);
}

DL_UNSAFE inline void BlendFuncSeparate(GLenum sfactorRGB, GLenum dfactorRGB, GLenum sfactorAlpha, GLenum dfactorAlpha)
{
    glBlendFuncSeparate(sfactorRGB, dfactorRGB, sfactorAlpha, dfactorAlpha);
}

DL_UNSAFE inline void BlitFramebuffer(GLint srcX0, GLint srcY0, GLint srcX1, GLint srcY1, GLint dstX0, GLint dstY0, GLint dstX1, GLint dstY1, GLbitfield mask, GLenum filter)
{
    glBlitFramebuffer(srcX0, srcY0, srcX1, srcY1, dstX0, dstY0, dstX1, dstY1, mask, filter);
}

DL_UNSAFE inline void BufferData(GLenum target, GLsizeiptr size, const void* data, GLenum usage)
{
    if (size < 0) std::abort();
    glBufferData(target, size, data, usage);
}

DL_UNSAFE inline void BufferSubData(GLenum target, GLintptr offset, GLsizeiptr size, const void* data)
{
    if (size < 0 || (size > 0 && data == 0)) std::abort();
    glBufferSubData(target, offset, size, data);
}

DL_UNSAFE inline GLenum CheckFramebufferStatus(GLenum target)
{
    return glCheckFramebufferStatus(target);
}

DL_UNSAFE inline void Clear(GLbitfield mask)
{
    glClear(mask);
}

DL_UNSAFE inline void ClearColor(GLclampf red, GLclampf green, GLclampf blue, GLclampf alpha)
{
    glClearColor(red, green, blue, alpha);
}

DL_UNSAFE inline void ClientActiveTexture(GLenum texture)
{
    glClientActiveTexture(texture);
}

DL_UNSAFE inline void Color3f(GLfloat red, GLfloat green, GLfloat blue)
{
    glColor3f(red, green, blue);
}

DL_UNSAFE inline void Color4f(GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha)
{
    glColor4f(red, green, blue, alpha);
}

DL_UNSAFE inline void Color4fv(const GLfloat *v)
{
    glColor4fv(v);
}

DL_UNSAFE inline void Color4ub(GLubyte red, GLubyte green, GLubyte blue, GLubyte alpha)
{
    glColor4ub(red, green, blue, alpha);
}

DL_UNSAFE inline void ColorMask(GLboolean red, GLboolean green, GLboolean blue, GLboolean alpha)
{
    glColorMask(red, green, blue, alpha);
}

DL_UNSAFE inline void ColorPointer(GLint size, GLenum type, GLsizei stride, const void *pointer)
{
    glColorPointer(size, type, stride, pointer);
}

DL_UNSAFE inline void CompileShader(GLuint shader)
{
    glCompileShader(shader);
}

DL_UNSAFE inline void CopyTexImage2D(GLenum target, GLint level, GLenum internalFormat, GLint x, GLint y, GLsizei width, GLsizei height, GLint border)
{
    if (width < 0 || height < 0) std::abort();
    glCopyTexImage2D(target, level, internalFormat, x, y, width, height, border);
}

DL_UNSAFE inline void CopyTexSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset, GLint x, GLint y, GLsizei width, GLsizei height)
{
    if (width < 0 || height < 0) std::abort();
    glCopyTexSubImage2D(target, level, xoffset, yoffset, x, y, width, height);
}

DL_UNSAFE inline GLuint CreateProgram()
{
    return glCreateProgram();
}

DL_UNSAFE inline GLuint CreateShader(GLenum type)
{
    return glCreateShader(type);
}

DL_UNSAFE inline void CullFace(GLenum mode)
{
    glCullFace(mode);
}

DL_UNSAFE inline void DeleteBuffers(GLsizei n, const GLuint* buffers)
{
    glDeleteBuffers(n, buffers);
}

DL_UNSAFE inline void DeleteFramebuffers(GLsizei n, const GLuint* framebuffers)
{
    glDeleteFramebuffers(n, framebuffers);
}

DL_UNSAFE inline void DeleteProgram(GLuint program)
{
    glDeleteProgram(program);
}

DL_UNSAFE inline void DeleteRenderbuffers(GLsizei n, const GLuint* renderbuffers)
{
    glDeleteRenderbuffers(n, renderbuffers);
}

DL_UNSAFE inline void DeleteSamplers(GLsizei count, const GLuint * samplers)
{
    glDeleteSamplers(count, samplers);
}

DL_UNSAFE inline void DeleteShader(GLuint shader)
{
    glDeleteShader(shader);
}

DL_UNSAFE inline void DeleteTextures(GLsizei n, const GLuint *textures)
{
    glDeleteTextures(n, textures);
}

DL_UNSAFE inline void DeleteVertexArrays(GLsizei n, const GLuint* arrays)
{
    glDeleteVertexArrays(n, arrays);
}

DL_UNSAFE inline void DepthFunc(GLenum func)
{
    glDepthFunc(func);
}

DL_UNSAFE inline void DepthMask(GLboolean flag)
{
    glDepthMask(flag);
}

DL_UNSAFE inline void Disable(GLenum cap)
{
    glDisable(cap);
}

DL_UNSAFE inline void DisableClientState(GLenum array)
{
    glDisableClientState(array);
}

DL_UNSAFE inline void DrawArrays(GLenum mode, GLint first, GLsizei count)
{
    if (count < 0) std::abort();
    glDrawArrays(mode, first, count);
}

DL_UNSAFE inline void DrawBuffer(GLenum mode)
{
    glDrawBuffer(mode);
}

DL_UNSAFE inline void DrawBuffers(GLsizei n, const GLenum* bufs)
{
    glDrawBuffers(n, bufs);
}

DL_UNSAFE inline void DrawElements(GLenum mode, GLsizei count, GLenum type, const void *indices)
{
    if (count < 0 || (count > 0 && indices == 0)) std::abort();
    glDrawElements(mode, count, type, indices);
}

DL_UNSAFE inline void Enable(GLenum cap)
{
    glEnable(cap);
}

DL_UNSAFE inline void EnableClientState(GLenum array)
{
    glEnableClientState(array);
}

DL_UNSAFE inline void EnableVertexAttribArray(GLuint index)
{
    glEnableVertexAttribArray(index);
}

DL_UNSAFE inline void End()
{
    glEnd();
}

DL_UNSAFE inline void Finish()
{
    glFinish();
}

DL_UNSAFE inline void Fogf(GLenum pname, GLfloat param)
{
    glFogf(pname, param);
}

DL_UNSAFE inline void Fogfv(GLenum pname, const GLfloat *params)
{
    glFogfv(pname, params);
}

DL_UNSAFE inline void Fogi(GLenum pname, GLint param)
{
    glFogi(pname, param);
}

DL_UNSAFE inline void FramebufferRenderbuffer(GLenum target, GLenum attachment, GLenum renderbuffertarget, GLuint renderbuffer)
{
    glFramebufferRenderbuffer(target, attachment, renderbuffertarget, renderbuffer);
}

DL_UNSAFE inline void FramebufferTexture2D(GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level)
{
    glFramebufferTexture2D(target, attachment, textarget, texture, level);
}

DL_UNSAFE inline void FrontFace(GLenum mode)
{
    glFrontFace(mode);
}

DL_UNSAFE inline void GenBuffers(GLsizei n, GLuint* buffers)
{
    glGenBuffers(n, buffers);
}

DL_UNSAFE inline void GenFramebuffers(GLsizei n, GLuint* framebuffers)
{
    glGenFramebuffers(n, framebuffers);
}

DL_UNSAFE inline void GenRenderbuffers(GLsizei n, GLuint* renderbuffers)
{
    glGenRenderbuffers(n, renderbuffers);
}

DL_UNSAFE inline void GenSamplers(GLsizei count, GLuint* samplers)
{
    glGenSamplers(count, samplers);
}

DL_UNSAFE inline void GenTextures(GLsizei n, GLuint *textures)
{
    glGenTextures(n, textures);
}

DL_UNSAFE inline void GenVertexArrays(GLsizei n, GLuint* arrays)
{
    glGenVertexArrays(n, arrays);
}

DL_UNSAFE inline void GenerateMipmap(GLenum target)
{
    glGenerateMipmap(target);
}

DL_UNSAFE inline GLint GetAttribLocation(GLuint program, const GLchar* name)
{
    return glGetAttribLocation(program, name);
}

DL_UNSAFE inline void GetBooleanv(GLenum pname, GLboolean *params)
{
    glGetBooleanv(pname, params);
}

DL_UNSAFE inline void GetDoublev(GLenum pname, GLdouble *params)
{
    glGetDoublev(pname, params);
}

DL_UNSAFE inline GLenum GetError()
{
    return glGetError();
}

DL_UNSAFE inline void GetFloatv(GLenum pname, GLfloat *params)
{
    glGetFloatv(pname, params);
}

DL_UNSAFE inline void GetIntegerv(GLenum pname, GLint *params)
{
    glGetIntegerv(pname, params);
}

DL_UNSAFE inline void GetProgramInfoLog(GLuint program, GLsizei bufSize, GLsizei* length, GLchar* infoLog)
{
    glGetProgramInfoLog(program, bufSize, length, infoLog);
}

DL_UNSAFE inline void GetProgramiv(GLuint program, GLenum pname, GLint* param)
{
    glGetProgramiv(program, pname, param);
}

DL_UNSAFE inline void GetShaderInfoLog(GLuint shader, GLsizei bufSize, GLsizei* length, GLchar* infoLog)
{
    glGetShaderInfoLog(shader, bufSize, length, infoLog);
}

DL_UNSAFE inline void GetShaderiv(GLuint shader, GLenum pname, GLint* param)
{
    glGetShaderiv(shader, pname, param);
}

DL_UNSAFE inline const GLubyte * GetString(GLenum name)
{
    return glGetString(name);
}

DL_UNSAFE inline void GetTexImage(GLenum target, GLint level, GLenum format, GLenum type, void *pixels)
{
    if (pixels == 0) std::abort();
    glGetTexImage(target, level, format, type, pixels);
}

DL_UNSAFE inline void GetTexLevelParameteriv(GLenum target, GLint level, GLenum pname, GLint *params)
{
    glGetTexLevelParameteriv(target, level, pname, params);
}

DL_UNSAFE inline GLuint GetUniformBlockIndex(GLuint program, const GLchar *uniformBlockName)
{
    return glGetUniformBlockIndex(program, uniformBlockName);
}

DL_UNSAFE inline GLint GetUniformLocation(GLuint program, const GLchar* name)
{
    return glGetUniformLocation(program, name);
}

DL_UNSAFE inline GLboolean IsEnabled(GLenum cap)
{
    return glIsEnabled(cap);
}

DL_UNSAFE inline void LightModelfv(GLenum pname, const GLfloat *params)
{
    glLightModelfv(pname, params);
}

DL_UNSAFE inline void LineWidth(GLfloat width)
{
    glLineWidth(width);
}

DL_UNSAFE inline void LinkProgram(GLuint program)
{
    glLinkProgram(program);
}

DL_UNSAFE inline void LoadIdentity()
{
    glLoadIdentity();
}

DL_UNSAFE inline void MatrixMode(GLenum mode)
{
    glMatrixMode(mode);
}

DL_UNSAFE inline void MultMatrixf(const GLfloat *m)
{
    glMultMatrixf(m);
}

DL_UNSAFE inline void Normal3f(GLfloat nx, GLfloat ny, GLfloat nz)
{
    glNormal3f(nx, ny, nz);
}

DL_UNSAFE inline void Normal3fv(const GLfloat *v)
{
    glNormal3fv(v);
}

DL_UNSAFE inline void NormalPointer(GLenum type, GLsizei stride, const void *pointer)
{
    glNormalPointer(type, stride, pointer);
}

DL_UNSAFE inline void Ortho(GLdouble left, GLdouble right, GLdouble bottom, GLdouble top, GLdouble zNear, GLdouble zFar)
{
    glOrtho(left, right, bottom, top, zNear, zFar);
}

DL_UNSAFE inline void PixelStorei(GLenum pname, GLint param)
{
    glPixelStorei(pname, param);
}

DL_UNSAFE inline void PointParameterf(GLenum pname, GLfloat param)
{
    glPointParameterf(pname, param);
}

DL_UNSAFE inline void PointParameterfv(GLenum pname, const GLfloat *params)
{
    glPointParameterfv(pname, params);
}

DL_UNSAFE inline void PointSize(GLfloat size)
{
    glPointSize(size);
}

DL_UNSAFE inline void PolygonMode(GLenum face, GLenum mode)
{
    glPolygonMode(face, mode);
}

DL_UNSAFE inline void PolygonOffset(GLfloat factor, GLfloat units)
{
    glPolygonOffset(factor, units);
}

DL_UNSAFE inline void PopAttrib()
{
    glPopAttrib();
}

DL_UNSAFE inline void PopMatrix()
{
    glPopMatrix();
}

DL_UNSAFE inline void PushAttrib(GLbitfield mask)
{
    glPushAttrib(mask);
}

DL_UNSAFE inline void PushMatrix()
{
    glPushMatrix();
}

DL_UNSAFE inline void ReadBuffer(GLenum mode)
{
    glReadBuffer(mode);
}

DL_UNSAFE inline void ReadPixels(GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLenum type, void *pixels)
{
    if (width < 0 || height < 0 || (width > 0 && height > 0 && pixels == 0)) std::abort();
    glReadPixels(x, y, width, height, format, type, pixels);
}

DL_UNSAFE inline void Rectf(GLfloat x1, GLfloat y1, GLfloat x2, GLfloat y2)
{
    glRectf(x1, y1, x2, y2);
}

DL_UNSAFE inline void RenderbufferStorage(GLenum target, GLenum internalformat, GLsizei width, GLsizei height)
{
    glRenderbufferStorage(target, internalformat, width, height);
}

DL_UNSAFE inline void Rotatef(GLfloat angle, GLfloat x, GLfloat y, GLfloat z)
{
    glRotatef(angle, x, y, z);
}

DL_UNSAFE inline void SamplerParameteri(GLuint sampler, GLenum pname, GLint param)
{
    glSamplerParameteri(sampler, pname, param);
}

DL_UNSAFE inline void Scalef(GLfloat x, GLfloat y, GLfloat z)
{
    glScalef(x, y, z);
}

DL_UNSAFE inline void Scissor(GLint x, GLint y, GLsizei width, GLsizei height)
{
    if (width < 0 || height < 0) std::abort();
    glScissor(x, y, width, height);
}

DL_UNSAFE inline void ShadeModel(GLenum mode)
{
    glShadeModel(mode);
}

DL_UNSAFE inline void ShaderSource(GLuint shader, GLsizei count, const GLchar *const* string, const GLint* length)
{
    if (count < 0 || string == 0) std::abort();
    glShaderSource(shader, count, string, length);
}

/// An array of vec4.
DL_UNSAFE inline void Uniform4fv(GLint location, const std::vector<float> &values)
{
    glUniform4fv(location, GLsizei(values.size() / 4), values.data());
}

/// A picture of four bytes a pixel, or of four numbers.
DL_UNSAFE inline void TexPixels(GLsizei width, GLsizei height, const std::vector<unsigned char> &pixels)
{
    if (pixels.size() != size_t(width) * size_t(height) * 4) std::abort();
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
}

DL_UNSAFE inline void TexPixels(GLsizei width, GLsizei height, const std::vector<float> &pixels)
{
    if (pixels.size() != size_t(width) * size_t(height) * 4) std::abort();
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_FLOAT, pixels.data());
}

/// The whole source of a shader, ended by a zero.
DL_UNSAFE inline void ShaderText(GLuint shader, const GLchar *text)
{
    if (text == 0) std::abort();
    glShaderSource(shader, 1, &text, 0);
}

DL_UNSAFE inline void TexCoord2f(GLfloat s, GLfloat t)
{
    glTexCoord2f(s, t);
}

DL_UNSAFE inline void TexCoord3f(GLfloat s, GLfloat t, GLfloat r)
{
    glTexCoord3f(s, t, r);
}

DL_UNSAFE inline void TexCoordPointer(GLint size, GLenum type, GLsizei stride, const void *pointer)
{
    glTexCoordPointer(size, type, stride, pointer);
}

DL_UNSAFE inline void TexEnvi(GLenum target, GLenum pname, GLint param)
{
    glTexEnvi(target, pname, param);
}

DL_UNSAFE inline void TexGeni(GLenum coord, GLenum pname, GLint param)
{
    glTexGeni(coord, pname, param);
}

DL_UNSAFE inline void TexImage2D(GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height, GLint border, GLenum format, GLenum type, const void *pixels)
{
    if (width < 0 || height < 0) std::abort();
    glTexImage2D(target, level, internalformat, width, height, border, format, type, pixels);
}

DL_UNSAFE inline void TexParameterf(GLenum target, GLenum pname, GLfloat param)
{
    glTexParameterf(target, pname, param);
}

DL_UNSAFE inline void TexParameterfv(GLenum target, GLenum pname, const GLfloat *params)
{
    glTexParameterfv(target, pname, params);
}

DL_UNSAFE inline void TexParameteri(GLenum target, GLenum pname, GLint param)
{
    glTexParameteri(target, pname, param);
}

DL_UNSAFE inline void TexSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset, GLsizei width, GLsizei height, GLenum format, GLenum type, const void *pixels)
{
    if (width < 0 || height < 0) std::abort();
    glTexSubImage2D(target, level, xoffset, yoffset, width, height, format, type, pixels);
}

DL_UNSAFE inline void Translatef(GLfloat x, GLfloat y, GLfloat z)
{
    glTranslatef(x, y, z);
}

DL_UNSAFE inline void Uniform1f(GLint location, GLfloat v0)
{
    glUniform1f(location, v0);
}

DL_UNSAFE inline void Uniform1i(GLint location, GLint v0)
{
    glUniform1i(location, v0);
}

DL_UNSAFE inline void Uniform2f(GLint location, GLfloat v0, GLfloat v1)
{
    glUniform2f(location, v0, v1);
}

DL_UNSAFE inline void Uniform2fv(GLint location, GLsizei count, const GLfloat* value)
{
    glUniform2fv(location, count, value);
}

DL_UNSAFE inline void Uniform3f(GLint location, GLfloat v0, GLfloat v1, GLfloat v2)
{
    glUniform3f(location, v0, v1, v2);
}

DL_UNSAFE inline void Uniform3fv(GLint location, GLsizei count, const GLfloat* value)
{
    glUniform3fv(location, count, value);
}

DL_UNSAFE inline void Uniform4f(GLint location, GLfloat v0, GLfloat v1, GLfloat v2, GLfloat v3)
{
    glUniform4f(location, v0, v1, v2, v3);
}

DL_UNSAFE inline void Uniform4fv(GLint location, GLsizei count, const GLfloat* value)
{
    glUniform4fv(location, count, value);
}

DL_UNSAFE inline void UniformBlockBinding(GLuint program, GLuint uniformBlockIndex, GLuint uniformBlockBinding)
{
    glUniformBlockBinding(program, uniformBlockIndex, uniformBlockBinding);
}

DL_UNSAFE inline void UniformMatrix3fv(GLint location, GLsizei count, GLboolean transpose, const GLfloat* value)
{
    glUniformMatrix3fv(location, count, transpose, value);
}

DL_UNSAFE inline void UniformMatrix4fv(GLint location, GLsizei count, GLboolean transpose, const GLfloat* value)
{
    glUniformMatrix4fv(location, count, transpose, value);
}

DL_UNSAFE inline void UseProgram(GLuint program)
{
    glUseProgram(program);
}

DL_UNSAFE inline void ValidateProgram(GLuint program)
{
    glValidateProgram(program);
}

DL_UNSAFE inline void Vertex2f(GLfloat x, GLfloat y)
{
    glVertex2f(x, y);
}

DL_UNSAFE inline void Vertex3f(GLfloat x, GLfloat y, GLfloat z)
{
    glVertex3f(x, y, z);
}

DL_UNSAFE inline void Vertex3fv(const GLfloat *v)
{
    glVertex3fv(v);
}

DL_UNSAFE inline void VertexAttrib3fv(GLuint index, const GLfloat* v)
{
    glVertexAttrib3fv(index, v);
}

DL_UNSAFE inline void VertexAttribPointer(GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void* pointer)
{
    glVertexAttribPointer(index, size, type, normalized, stride, pointer);
}

DL_UNSAFE inline void VertexPointer(GLint size, GLenum type, GLsizei stride, const void *pointer)
{
    glVertexPointer(size, type, stride, pointer);
}

DL_UNSAFE inline void Viewport(GLint x, GLint y, GLsizei width, GLsizei height)
{
    if (width < 0 || height < 0) std::abort();
    glViewport(x, y, width, height);
}

DL_UNSAFE inline GLint Build2DMipmaps(GLenum target, GLint internalFormat, GLsizei width, GLsizei height,
                                      GLenum format, GLenum type, const void *data)
{
    return gluBuild2DMipmaps(target, internalFormat, width, height, format, type, data);
}

} // namespace safe
