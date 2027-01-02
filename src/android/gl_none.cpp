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
GLAPI void GLAPIENTRY glAlphaFunc(GLenum func, GLclampf ref) {}
GLAPI void GLAPIENTRY glBegin(GLenum mode) {}
GLAPI void GLAPIENTRY glBindTexture(GLenum target, GLuint texture) {}
GLAPI void GLAPIENTRY glBlendFunc(GLenum sfactor, GLenum dfactor) {}
GLAPI void GLAPIENTRY glClear(GLbitfield mask) {}
GLAPI void GLAPIENTRY glClearColor(GLclampf red, GLclampf green, GLclampf blue, GLclampf alpha) {}
GLAPI void GLAPIENTRY glColor3f(GLfloat red, GLfloat green, GLfloat blue) {}
GLAPI void GLAPIENTRY glColor4f(GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha) {}
GLAPI void GLAPIENTRY glColor4fv(const GLfloat *v) {}
GLAPI void GLAPIENTRY glColor4ub(GLubyte red, GLubyte green, GLubyte blue, GLubyte alpha) {}
GLAPI void GLAPIENTRY glColorMask(GLboolean red, GLboolean green, GLboolean blue, GLboolean alpha) {}
GLAPI void GLAPIENTRY glColorPointer(GLint size, GLenum type, GLsizei stride, const void *pointer) {}
GLAPI void GLAPIENTRY glCopyTexImage2D(GLenum target, GLint level, GLenum internalFormat, GLint x, GLint y, GLsizei width, GLsizei height, GLint border) {}
GLAPI void GLAPIENTRY glCopyTexSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset, GLint x, GLint y, GLsizei width, GLsizei height) {}
GLAPI void GLAPIENTRY glCullFace(GLenum mode) {}
GLAPI void GLAPIENTRY glDeleteTextures(GLsizei n, const GLuint *textures) {}
GLAPI void GLAPIENTRY glDepthFunc(GLenum func) {}
GLAPI void GLAPIENTRY glDepthMask(GLboolean flag) {}
GLAPI void GLAPIENTRY glDisable(GLenum cap) {}
GLAPI void GLAPIENTRY glDisableClientState(GLenum array) {}
GLAPI void GLAPIENTRY glDrawArrays(GLenum mode, GLint first, GLsizei count) {}
GLAPI void GLAPIENTRY glDrawBuffer(GLenum mode) {}
GLAPI void GLAPIENTRY glDrawElements(GLenum mode, GLsizei count, GLenum type, const void *indices) {}
GLAPI void GLAPIENTRY glEnable(GLenum cap) {}
GLAPI void GLAPIENTRY glEnableClientState(GLenum array) {}
GLAPI void GLAPIENTRY glEnd(void) {}
GLAPI void GLAPIENTRY glFinish(void) {}
GLAPI void GLAPIENTRY glFogf(GLenum pname, GLfloat param) {}
GLAPI void GLAPIENTRY glFogfv(GLenum pname, const GLfloat *params) {}
GLAPI void GLAPIENTRY glFogi(GLenum pname, GLint param) {}
GLAPI void GLAPIENTRY glFrontFace(GLenum mode) {}
GLAPI void GLAPIENTRY glGenTextures(GLsizei n, GLuint *textures) {}
GLAPI void GLAPIENTRY glGetBooleanv(GLenum pname, GLboolean *params) {}
GLAPI void GLAPIENTRY glGetDoublev(GLenum pname, GLdouble *params) {}
GLAPI GLenum GLAPIENTRY glGetError(void) { return 0; }
GLAPI void GLAPIENTRY glGetFloatv(GLenum pname, GLfloat *params) {}
GLAPI void GLAPIENTRY glGetIntegerv(GLenum pname, GLint *params) {}
GLAPI const GLubyte * GLAPIENTRY glGetString(GLenum name) { return 0; }
GLAPI void GLAPIENTRY glGetTexImage(GLenum target, GLint level, GLenum format, GLenum type, void *pixels) {}
GLAPI void GLAPIENTRY glGetTexLevelParameteriv(GLenum target, GLint level, GLenum pname, GLint *params) {}
GLAPI GLboolean GLAPIENTRY glIsEnabled(GLenum cap) { return 0; }
GLAPI void GLAPIENTRY glLightModelfv(GLenum pname, const GLfloat *params) {}
GLAPI void GLAPIENTRY glLineWidth(GLfloat width) {}
GLAPI void GLAPIENTRY glLoadIdentity(void) {}
GLAPI void GLAPIENTRY glMatrixMode(GLenum mode) {}
GLAPI void GLAPIENTRY glMultMatrixf(const GLfloat *m) {}
GLAPI void GLAPIENTRY glNormal3f(GLfloat nx, GLfloat ny, GLfloat nz) {}
GLAPI void GLAPIENTRY glNormal3fv(const GLfloat *v) {}
GLAPI void GLAPIENTRY glNormalPointer(GLenum type, GLsizei stride, const void *pointer) {}
GLAPI void GLAPIENTRY glOrtho(GLdouble left, GLdouble right, GLdouble bottom, GLdouble top, GLdouble zNear, GLdouble zFar) {}
GLAPI void GLAPIENTRY glPixelStorei(GLenum pname, GLint param) {}
GLAPI void GLAPIENTRY glPointSize(GLfloat size) {}
GLAPI void GLAPIENTRY glPolygonMode(GLenum face, GLenum mode) {}
GLAPI void GLAPIENTRY glPolygonOffset(GLfloat factor, GLfloat units) {}
GLAPI void GLAPIENTRY glPopAttrib(void) {}
GLAPI void GLAPIENTRY glPopMatrix(void) {}
GLAPI void GLAPIENTRY glPushAttrib(GLbitfield mask) {}
GLAPI void GLAPIENTRY glPushMatrix(void) {}
GLAPI void GLAPIENTRY glReadBuffer(GLenum mode) {}
GLAPI void GLAPIENTRY glReadPixels(GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLenum type, void *pixels) {}
GLAPI void GLAPIENTRY glRectf(GLfloat x1, GLfloat y1, GLfloat x2, GLfloat y2) {}
GLAPI void GLAPIENTRY glRotatef(GLfloat angle, GLfloat x, GLfloat y, GLfloat z) {}
GLAPI void GLAPIENTRY glScalef(GLfloat x, GLfloat y, GLfloat z) {}
GLAPI void GLAPIENTRY glScissor(GLint x, GLint y, GLsizei width, GLsizei height) {}
GLAPI void GLAPIENTRY glShadeModel(GLenum mode) {}
GLAPI void GLAPIENTRY glTexCoord2f(GLfloat s, GLfloat t) {}
GLAPI void GLAPIENTRY glTexCoord3f(GLfloat s, GLfloat t, GLfloat r) {}
GLAPI void GLAPIENTRY glTexCoordPointer(GLint size, GLenum type, GLsizei stride, const void *pointer) {}
GLAPI void GLAPIENTRY glTexEnvi(GLenum target, GLenum pname, GLint param) {}
GLAPI void GLAPIENTRY glTexGeni(GLenum coord, GLenum pname, GLint param) {}
GLAPI void GLAPIENTRY glTexImage2D(GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height, GLint border, GLenum format, GLenum type, const void *pixels) {}
GLAPI void GLAPIENTRY glTexParameterf(GLenum target, GLenum pname, GLfloat param) {}
GLAPI void GLAPIENTRY glTexParameterfv(GLenum target, GLenum pname, const GLfloat *params) {}
GLAPI void GLAPIENTRY glTexParameteri(GLenum target, GLenum pname, GLint param) {}
GLAPI void GLAPIENTRY glTexSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset, GLsizei width, GLsizei height, GLenum format, GLenum type, const void *pixels) {}
GLAPI void GLAPIENTRY glTranslatef(GLfloat x, GLfloat y, GLfloat z) {}
GLAPI void GLAPIENTRY glVertex2f(GLfloat x, GLfloat y) {}
GLAPI void GLAPIENTRY glVertex3f(GLfloat x, GLfloat y, GLfloat z) {}
GLAPI void GLAPIENTRY glVertex3fv(const GLfloat *v) {}
GLAPI void GLAPIENTRY glVertexPointer(GLint size, GLenum type, GLsizei stride, const void *pointer) {}
GLAPI void GLAPIENTRY glViewport(GLint x, GLint y, GLsizei width, GLsizei height) {}

const GLubyte *gluErrorString(GLenum) { return reinterpret_cast<const GLubyte *>(""); }
void gluOrtho2D(GLdouble, GLdouble, GLdouble, GLdouble) {}
void gluPerspective(GLdouble, GLdouble, GLdouble, GLdouble) {}
GLint gluProject(GLdouble, GLdouble, GLdouble, const GLdouble *, const GLdouble *, const GLint *, GLdouble *, GLdouble *, GLdouble *) { return 0; }
GLint gluBuild2DMipmaps(GLenum, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *) { return 0; }
}
// clang-format on
