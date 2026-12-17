// OpenGL ES islevleri SDL uzerinden bulunur; kitaplik GL'ye baglanmaz.
#pragma once
#include "common.h"
// clang-format off
#define GLF(X) \
  X(void, glActiveTexture, (GLenum)) \
  X(void, glAttachShader, (GLuint, GLuint)) \
  X(void, glBindAttribLocation, (GLuint, GLuint, const char *)) \
  X(void, glBindBuffer, (GLenum, GLuint)) \
  X(void, glBindTexture, (GLenum, GLuint)) \
  X(void, glBlendFuncSeparate, (GLenum, GLenum, GLenum, GLenum)) \
  X(void, glBufferData, (GLenum, GLsizeiptr, const void *, GLenum)) \
  X(void, glCompileShader, (GLuint)) \
  X(GLuint, glCreateProgram, (void)) \
  X(GLuint, glCreateShader, (GLenum)) \
  X(void, glDeleteTextures, (GLsizei, const GLuint *)) \
  X(void, glDisable, (GLenum)) \
  X(void, glDrawArrays, (GLenum, GLint, GLsizei)) \
  X(void, glEnable, (GLenum)) \
  X(void, glEnableVertexAttribArray, (GLuint)) \
  X(void, glGenBuffers, (GLsizei, GLuint *)) \
  X(void, glGenTextures, (GLsizei, GLuint *)) \
  X(void, glGetIntegerv, (GLenum, GLint *)) \
  X(GLint, glGetUniformLocation, (GLuint, const char *)) \
  X(void, glGetShaderiv, (GLuint, GLenum, GLint *)) \
  X(void, glGetShaderInfoLog, (GLuint, GLsizei, GLsizei *, char *)) \
  X(void, glGetProgramiv, (GLuint, GLenum, GLint *)) \
  X(GLboolean, glIsEnabled, (GLenum)) \
  X(void, glLinkProgram, (GLuint)) \
  X(void, glPixelStorei, (GLenum, GLint)) \
  X(void, glReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *)) \
  X(void, glScissor, (GLint, GLint, GLsizei, GLsizei)) \
  X(void, glShaderSource, (GLuint, GLsizei, const char *const *, const GLint *)) \
  X(void, glTexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)) \
  X(void, glTexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *)) \
  X(void, glCopyTexSubImage2D, (GLenum, GLint, GLint, GLint, GLint, GLint, GLsizei, GLsizei)) \
  X(void, glTexParameteri, (GLenum, GLenum, GLint)) \
  X(void, glUniform1f, (GLint, GLfloat)) \
  X(void, glUniform1i, (GLint, GLint)) \
  X(void, glUseProgram, (GLuint)) \
  X(void, glVertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *)) \
  X(void, glViewport, (GLint, GLint, GLsizei, GLsizei)) \
  X(void, glGenerateMipmap, (GLenum)) \
  X(void, glBindFramebuffer, (GLenum, GLuint)) \
  X(void, glGenFramebuffers, (GLsizei, GLuint *)) \
  X(void, glDeleteFramebuffers, (GLsizei, const GLuint *)) \
  X(void, glFramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint)) \
  X(void, glClearColor, (GLfloat, GLfloat, GLfloat, GLfloat)) \
  X(void, glClear, (GLbitfield)) \
  X(void, glColorMask, (GLboolean, GLboolean, GLboolean, GLboolean)) \
  X(void, glGenVertexArrays, (GLsizei, GLuint *)) \
  X(void, glBindVertexArray, (GLuint)) \
  X(void, glUniformMatrix4fv, (GLint, GLsizei, GLboolean, const GLfloat *)) \
  X(void, glUniform4fv, (GLint, GLsizei, const GLfloat *)) \
  X(void, glUniform3f, (GLint, GLfloat, GLfloat, GLfloat)) \
  X(void, glDrawElements, (GLenum, GLsizei, GLenum, const void *)) \
  X(void, glGenRenderbuffers, (GLsizei, GLuint *)) \
  X(void, glDeleteRenderbuffers, (GLsizei, const GLuint *)) \
  X(void, glBindRenderbuffer, (GLenum, GLuint)) \
  X(void, glRenderbufferStorage, (GLenum, GLenum, GLsizei, GLsizei)) \
  X(void, glFramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint)) \
  X(void, glDepthFunc, (GLenum)) \
  X(void, glDepthMask, (GLboolean)) \
  X(GLenum, glCheckFramebufferStatus, (GLenum)) \
  X(void, glDeleteBuffers, (GLsizei, const GLuint *))
// clang-format on
#define X(r, n, a) extern r(*p_##n) a;
GLF(X)
#undef X
#define GL(n) p_##n
void gfx_rebind(void); // kendi cizim durumunu yeniden kurar (avatar3d.c sonrasinda)
