// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2027 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief Android has OpenGL ES, not the OpenGL that the renderer in video/hardware is written for.
///
/// The app draws with the software renderer.  The other one is compiled as it is, and these take the
/// place of the functions that a system with OpenGL brings along.  Nobody calls them.

#include <GL/glew.h>
#include <GL/glu.h>

// clang-format off
extern "C" {
void GLAPIENTRY glAlphaFunc(GLenum func, GLclampf ref) {}
void GLAPIENTRY glBegin(GLenum mode) {}
void GLAPIENTRY glBindTexture(GLenum target, GLuint texture) {}
void GLAPIENTRY glBlendFunc(GLenum sfactor, GLenum dfactor) {}
void GLAPIENTRY glClear(GLbitfield mask) {}
void GLAPIENTRY glClearColor(GLclampf red, GLclampf green, GLclampf blue, GLclampf alpha) {}
void GLAPIENTRY glColor3f(GLfloat red, GLfloat green, GLfloat blue) {}
void GLAPIENTRY glColor4f(GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha) {}
void GLAPIENTRY glColor4fv(const GLfloat *v) {}
void GLAPIENTRY glColor4ub(GLubyte red, GLubyte green, GLubyte blue, GLubyte alpha) {}
void GLAPIENTRY glColorMask(GLboolean red, GLboolean green, GLboolean blue, GLboolean alpha) {}
void GLAPIENTRY glColorPointer(GLint size, GLenum type, GLsizei stride, const void *pointer) {}
void GLAPIENTRY glCopyTexImage2D(GLenum target, GLint level, GLenum internalFormat, GLint x, GLint y, GLsizei width, GLsizei height, GLint border) {}
void GLAPIENTRY glCopyTexSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset, GLint x, GLint y, GLsizei width, GLsizei height) {}
void GLAPIENTRY glCullFace(GLenum mode) {}
void GLAPIENTRY glDeleteTextures(GLsizei n, const GLuint *textures) {}
void GLAPIENTRY glDepthFunc(GLenum func) {}
void GLAPIENTRY glDepthMask(GLboolean flag) {}
void GLAPIENTRY glDisable(GLenum cap) {}
void GLAPIENTRY glDisableClientState(GLenum array) {}
void GLAPIENTRY glDrawArrays(GLenum mode, GLint first, GLsizei count) {}
void GLAPIENTRY glDrawBuffer(GLenum mode) {}
void GLAPIENTRY glDrawElements(GLenum mode, GLsizei count, GLenum type, const void *indices) {}
void GLAPIENTRY glEnable(GLenum cap) {}
void GLAPIENTRY glEnableClientState(GLenum array) {}
void GLAPIENTRY glEnd(void) {}
void GLAPIENTRY glFinish(void) {}
void GLAPIENTRY glFogf(GLenum pname, GLfloat param) {}
void GLAPIENTRY glFogfv(GLenum pname, const GLfloat *params) {}
void GLAPIENTRY glFogi(GLenum pname, GLint param) {}
void GLAPIENTRY glFrontFace(GLenum mode) {}
void GLAPIENTRY glGenTextures(GLsizei n, GLuint *textures) {}
void GLAPIENTRY glGetBooleanv(GLenum pname, GLboolean *params) {}
void GLAPIENTRY glGetDoublev(GLenum pname, GLdouble *params) {}
GLenum GLAPIENTRY glGetError(void) { return 0; }
void GLAPIENTRY glGetFloatv(GLenum pname, GLfloat *params) {}
void GLAPIENTRY glGetIntegerv(GLenum pname, GLint *params) {}
const GLubyte * GLAPIENTRY glGetString(GLenum name) { return 0; }
void GLAPIENTRY glGetTexImage(GLenum target, GLint level, GLenum format, GLenum type, void *pixels) {}
void GLAPIENTRY glGetTexLevelParameteriv(GLenum target, GLint level, GLenum pname, GLint *params) {}
GLboolean GLAPIENTRY glIsEnabled(GLenum cap) { return 0; }
void GLAPIENTRY glLightModelfv(GLenum pname, const GLfloat *params) {}
void GLAPIENTRY glLineWidth(GLfloat width) {}
void GLAPIENTRY glLoadIdentity(void) {}
void GLAPIENTRY glMatrixMode(GLenum mode) {}
void GLAPIENTRY glMultMatrixf(const GLfloat *m) {}
void GLAPIENTRY glNormal3f(GLfloat nx, GLfloat ny, GLfloat nz) {}
void GLAPIENTRY glNormal3fv(const GLfloat *v) {}
void GLAPIENTRY glNormalPointer(GLenum type, GLsizei stride, const void *pointer) {}
void GLAPIENTRY glOrtho(GLdouble left, GLdouble right, GLdouble bottom, GLdouble top, GLdouble zNear, GLdouble zFar) {}
void GLAPIENTRY glPixelStorei(GLenum pname, GLint param) {}
void GLAPIENTRY glPointSize(GLfloat size) {}
void GLAPIENTRY glPolygonMode(GLenum face, GLenum mode) {}
void GLAPIENTRY glPolygonOffset(GLfloat factor, GLfloat units) {}
void GLAPIENTRY glPopAttrib(void) {}
void GLAPIENTRY glPopMatrix(void) {}
void GLAPIENTRY glPushAttrib(GLbitfield mask) {}
void GLAPIENTRY glPushMatrix(void) {}
void GLAPIENTRY glReadBuffer(GLenum mode) {}
void GLAPIENTRY glReadPixels(GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLenum type, void *pixels) {}
void GLAPIENTRY glRectf(GLfloat x1, GLfloat y1, GLfloat x2, GLfloat y2) {}
void GLAPIENTRY glRotatef(GLfloat angle, GLfloat x, GLfloat y, GLfloat z) {}
void GLAPIENTRY glScalef(GLfloat x, GLfloat y, GLfloat z) {}
void GLAPIENTRY glScissor(GLint x, GLint y, GLsizei width, GLsizei height) {}
void GLAPIENTRY glShadeModel(GLenum mode) {}
void GLAPIENTRY glTexCoord2f(GLfloat s, GLfloat t) {}
void GLAPIENTRY glTexCoord3f(GLfloat s, GLfloat t, GLfloat r) {}
void GLAPIENTRY glTexCoordPointer(GLint size, GLenum type, GLsizei stride, const void *pointer) {}
void GLAPIENTRY glTexEnvi(GLenum target, GLenum pname, GLint param) {}
void GLAPIENTRY glTexGeni(GLenum coord, GLenum pname, GLint param) {}
void GLAPIENTRY glTexImage2D(GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height, GLint border, GLenum format, GLenum type, const void *pixels) {}
void GLAPIENTRY glTexParameterf(GLenum target, GLenum pname, GLfloat param) {}
void GLAPIENTRY glTexParameterfv(GLenum target, GLenum pname, const GLfloat *params) {}
void GLAPIENTRY glTexParameteri(GLenum target, GLenum pname, GLint param) {}
void GLAPIENTRY glTexSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset, GLsizei width, GLsizei height, GLenum format, GLenum type, const void *pixels) {}
void GLAPIENTRY glTranslatef(GLfloat x, GLfloat y, GLfloat z) {}
void GLAPIENTRY glVertex2f(GLfloat x, GLfloat y) {}
void GLAPIENTRY glVertex3f(GLfloat x, GLfloat y, GLfloat z) {}
void GLAPIENTRY glVertex3fv(const GLfloat *v) {}
void GLAPIENTRY glVertexPointer(GLint size, GLenum type, GLsizei stride, const void *pointer) {}
void GLAPIENTRY glViewport(GLint x, GLint y, GLsizei width, GLsizei height) {}

const GLubyte *gluErrorString(GLenum) { return reinterpret_cast<const GLubyte *>(""); }
void gluOrtho2D(GLdouble, GLdouble, GLdouble, GLdouble) {}
void gluPerspective(GLdouble, GLdouble, GLdouble, GLdouble) {}
GLint gluProject(GLdouble, GLdouble, GLdouble, const GLdouble *, const GLdouble *, const GLint *, GLdouble *, GLdouble *, GLdouble *) { return 0; }
GLint gluBuild2DMipmaps(GLenum, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *) { return 0; }
}
// clang-format on
