// Android has no such file.  What the renderer uses of it is in gles_compat.cpp.
#ifndef glu_h_for_android
#define glu_h_for_android 1

#include <GL/glew.h>

#ifdef __cplusplus
extern "C" {
#endif
const GLubyte *gluErrorString(GLenum error);
void gluOrtho2D(GLdouble left, GLdouble right, GLdouble bottom, GLdouble top);
void gluPerspective(GLdouble fovy, GLdouble aspect, GLdouble nearest, GLdouble farthest);
GLint gluProject(GLdouble x, GLdouble y, GLdouble z, const GLdouble *model, const GLdouble *proj, const GLint *view,
                 GLdouble *wx, GLdouble *wy, GLdouble *wz);
GLint gluBuild2DMipmaps(GLenum target, GLint format, GLsizei w, GLsizei h, GLenum from, GLenum type, const void *data);
#ifdef __cplusplus
}
#endif

#endif
