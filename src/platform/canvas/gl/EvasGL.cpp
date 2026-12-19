/*
 * Copyright (c) 2024-present Samsung Electronics Co., Ltd
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2.1 of the License, or (at your option) any later version.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Lesser General Public License for more details.
 *
 *  You should have received a copy of the GNU Lesser General Public
 *  License along with this library; if not, write to the Free Software
 *  Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301
 *  USA
 */

#include "StarfishConfig.h"
#include "Starfish.h"

#if defined(STARFISH_SHELL_EFL)
#include <Evas_GL.h>
#include <dlfcn.h>

#include "GL.h"
#include "core/page/WebView.h"
#include "core/modules/renderer/Renderer.h"

// gles3.0 only
typedef void (*PFNGLINVALIDATEFRAMEBUFFERPROC)(GLenum target,
                                               GLsizei numAttachments,
                                               const GLenum *attachments);

namespace Starfish {

class EvasGL : public GL {
public:
    virtual void activeTexture(GLenum texture) override
    {
        m_evasGLAPI->glActiveTexture(texture);
    }

    virtual void attachShader(GLuint program, GLuint shader) override
    {
        m_evasGLAPI->glAttachShader(program, shader);
    }

    virtual void bindAttribLocation(GLuint program, GLuint index,
                                    const GLchar *name) override
    {
        m_evasGLAPI->glBindAttribLocation(program, index, name);
    }

    virtual void bindBuffer(GLenum target, GLuint buffer) override
    {
        m_evasGLAPI->glBindBuffer(target, buffer);
    }

    virtual void bindFramebuffer(GLenum target, GLuint framebuffer) override
    {
        m_evasGLAPI->glBindFramebuffer(target, framebuffer);
    }

    virtual void bindRenderbuffer(GLenum target, GLuint renderbuffer) override
    {
        m_evasGLAPI->glBindRenderbuffer(target, renderbuffer);
    }

    virtual void bindTexture(GLenum target, GLuint texture) override
    {
        m_evasGLAPI->glBindTexture(target, texture);
    }

    virtual void blendColor(GLfloat red, GLfloat green, GLfloat blue,
                            GLfloat alpha) override
    {
        m_evasGLAPI->glBlendColor(red, green, blue, alpha);
    }

    virtual void blendEquation(GLenum mode) override
    {
        m_evasGLAPI->glBlendEquation(mode);
    }

    virtual void blendEquationSeparate(GLenum modeRGB,
                                       GLenum modeAlpha) override
    {
        m_evasGLAPI->glBlendEquationSeparate(modeRGB, modeAlpha);
    }

    virtual void blendFunc(GLenum sfactor, GLenum dfactor) override
    {
        m_evasGLAPI->glBlendFunc(sfactor, dfactor);
    }

    virtual void blendFuncSeparate(GLenum sfactorRGB, GLenum dfactorRGB,
                                   GLenum sfactorAlpha,
                                   GLenum dfactorAlpha) override
    {
        m_evasGLAPI->glBlendFuncSeparate(sfactorRGB, dfactorRGB, sfactorAlpha,
                                         dfactorAlpha);
    }

    virtual void bufferData(GLenum target, GLsizeiptr size, const void *data,
                            GLenum usage) override
    {
        m_evasGLAPI->glBufferData(target, size, data, usage);
    }

    virtual void bufferSubData(GLenum target, GLintptr offset, GLsizeiptr size,
                               const void *data) override
    {
        m_evasGLAPI->glBufferSubData(target, offset, size, data);
    }

    virtual void texStorage2D(GLenum target, GLsizei levels,
                              GLenum internalformat, GLsizei width,
                              GLsizei height) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glTexStorage2D) {
            m_evasGLAPI->glTexStorage2D(target, levels, internalformat, width,
                                        height);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glTexStorage2D");
    }

    virtual void texStorage3D(GLenum target, GLsizei levels,
                              GLenum internalformat, GLsizei width,
                              GLsizei height, GLsizei depth) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glTexStorage3D) {
            m_evasGLAPI->glTexStorage3D(target, levels, internalformat, width,
                                        height, depth);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glTexStorage3D");
    }

    virtual GLuint getUniformBlockIndex(GLuint program,
                                        const GLchar *uniformBlockName) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glGetUniformBlockIndex) {
            return m_evasGLAPI->glGetUniformBlockIndex(program,
                                                       uniformBlockName);
        }
#endif
        STARFISH_UNSUPPORTED("glGetUniformBlockIndex");
        return GL_INVALID_INDEX;
    }

    virtual void uniformBlockBinding(GLuint program, GLuint uniformBlockIndex,
                                     GLuint uniformBlockBinding) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glUniformBlockBinding) {
            m_evasGLAPI->glUniformBlockBinding(program, uniformBlockIndex,
                                               uniformBlockBinding);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glUniformBlockBinding");
    }

    virtual void getActiveUniformBlockiv(GLuint program,
                                         GLuint uniformBlockIndex, GLenum pname,
                                         GLint *params) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glGetActiveUniformBlockiv) {
            m_evasGLAPI->glGetActiveUniformBlockiv(program, uniformBlockIndex,
                                                   pname, params);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glGetActiveUniformBlockiv");
    }

    virtual void getActiveUniformBlockName(GLuint program,
                                           GLuint uniformBlockIndex,
                                           GLsizei bufSize, GLsizei *length,
                                           GLchar *uniformBlockName) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glGetActiveUniformBlockName) {
            m_evasGLAPI->glGetActiveUniformBlockName(
                program, uniformBlockIndex, bufSize, length, uniformBlockName);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glGetActiveUniformBlockName");
    }

    virtual GLenum checkFramebufferStatus(GLenum target) override
    {
        return m_evasGLAPI->glCheckFramebufferStatus(target);
    }

    virtual void clear(GLbitfield mask) override
    {
        m_evasGLAPI->glClear(mask);
    }

    virtual void clearColor(GLclampf red, GLclampf green, GLclampf blue,
                            GLclampf alpha) override
    {
        m_evasGLAPI->glClearColor(red, green, blue, alpha);
    }

    virtual void clearDepthf(GLfloat d) override
    {
        m_evasGLAPI->glClearDepthf(d);
    }

    virtual void clearStencil(GLint s) override
    {
        m_evasGLAPI->glClearStencil(s);
    }

    virtual void colorMask(GLboolean red, GLboolean green, GLboolean blue,
                           GLboolean alpha) override
    {
        m_evasGLAPI->glColorMask(red, green, blue, alpha);
    }

    virtual void shaderSource(GLuint shader, GLsizei count,
                              const char *const *string,
                              const GLint *length) override
    {
        m_evasGLAPI->glShaderSource(shader, count, string, length);
    }

    virtual void getShaderInfoLog(GLuint shader, GLsizei bufsize,
                                  GLsizei *length, char *infolog) override
    {
        m_evasGLAPI->glGetShaderInfoLog(shader, bufsize, length, infolog);
    }

    virtual void getShaderSource(GLuint shader, GLsizei bufSize,
                                 GLsizei *length, GLchar *source)
    {
        m_evasGLAPI->glGetShaderSource(shader, bufSize, length, source);
    }

    virtual void compileShader(GLuint shader) override
    {
        m_evasGLAPI->glCompileShader(shader);
    }

    virtual void compressedTexImage2D(GLenum target, GLint level,
                                      GLenum internalformat, GLsizei width,
                                      GLsizei height, GLint border,
                                      GLsizei imageSize,
                                      const void *data) override
    {
        m_evasGLAPI->glCompressedTexImage2D(target, level, internalformat,
                                            width, height, border, imageSize,
                                            data);
    }

    virtual void compressedTexSubImage2D(GLenum target, GLint level,
                                         GLint xoffset, GLint yoffset,
                                         GLsizei width, GLsizei height,
                                         GLenum format, GLsizei imageSize,
                                         const void *data) override
    {
        m_evasGLAPI->glCompressedTexSubImage2D(target, level, xoffset, yoffset,
                                               width, height, format, imageSize,
                                               data);
    }

    virtual void compressedTexImage3D(GLenum target, GLint level,
                                      GLenum internalformat, GLsizei width,
                                      GLsizei height, GLsizei depth,
                                      GLint border, GLsizei imageSize,
                                      const void *data) override
    {
        m_evasGLAPI->glCompressedTexImage3D(target, level, internalformat,
                                            width, height, depth, border,
                                            imageSize, data);
    }

    virtual void compressedTexSubImage3D(GLenum target, GLint level,
                                         GLint xoffset, GLint yoffset,
                                         GLint zoffset, GLsizei width,
                                         GLsizei height, GLsizei depth,
                                         GLenum format, GLsizei imageSize,
                                         const void *data) override
    {
        m_evasGLAPI->glCompressedTexSubImage3D(target, level, xoffset, yoffset,
                                               zoffset, width, height, depth,
                                               format, imageSize, data);
    }

    virtual void copyTexImage2D(GLenum target, GLint level,
                                GLenum internalformat, GLint x, GLint y,
                                GLsizei width, GLsizei height,
                                GLint border) override
    {
        m_evasGLAPI->glCopyTexImage2D(target, level, internalformat, x, y,
                                      width, height, border);
    }

    virtual void copyTexSubImage2D(GLenum target, GLint level, GLint xoffset,
                                   GLint yoffset, GLint x, GLint y,
                                   GLsizei width, GLsizei height) override
    {
        m_evasGLAPI->glCopyTexSubImage2D(target, level, xoffset, yoffset, x, y,
                                         width, height);
    }

    virtual GLuint createProgram(void) override
    {
        return m_evasGLAPI->glCreateProgram();
    }

    virtual GLuint createShader(GLenum type) override
    {
        return m_evasGLAPI->glCreateShader(type);
    }

    virtual void cullFace(GLenum mode) override
    {
        m_evasGLAPI->glCullFace(mode);
    }

    virtual void deleteBuffers(GLsizei n, const GLuint *buffers) override
    {
        m_evasGLAPI->glDeleteBuffers(n, buffers);
    }

    virtual void deleteFramebuffers(GLsizei n,
                                    const GLuint *framebuffers) override
    {
        m_evasGLAPI->glDeleteFramebuffers(n, framebuffers);
    }

    virtual void deleteProgram(GLuint program) override
    {
        m_evasGLAPI->glDeleteProgram(program);
    }

    virtual void deleteRenderbuffers(GLsizei n,
                                     const GLuint *renderbuffers) override
    {
        m_evasGLAPI->glDeleteRenderbuffers(n, renderbuffers);
    }

    virtual void deleteShader(GLuint shader) override
    {
        m_evasGLAPI->glDeleteShader(shader);
    }

    virtual void deleteTextures(GLsizei n, const GLuint *textures) override
    {
        m_evasGLAPI->glDeleteTextures(n, textures);
    }

    virtual void depthFunc(GLenum func) override
    {
        m_evasGLAPI->glDepthFunc(func);
    }

    virtual void depthMask(GLboolean flag) override
    {
        m_evasGLAPI->glDepthMask(flag);
    }

    virtual void depthRangef(GLfloat n, GLfloat f) override
    {
        m_evasGLAPI->glDepthRangef(n, f);
    }

    virtual void detachShader(GLuint program, GLuint shader) override
    {
        m_evasGLAPI->glDetachShader(program, shader);
    }

    virtual void disable(GLenum cap) override
    {
        m_evasGLAPI->glDisable(cap);
    }

    virtual void disableVertexAttribArray(GLuint index) override
    {
        m_evasGLAPI->glDisableVertexAttribArray(index);
    }

    virtual void drawArrays(GLenum mode, GLint first, GLsizei count) override
    {
        m_evasGLAPI->glDrawArrays(mode, first, count);
    }

    virtual void drawArraysInstanced(GLenum mode, GLint first, GLsizei count,
                                     GLsizei instanceCount) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glDrawArraysInstanced) {
            m_evasGLAPI->glDrawArraysInstanced(mode, first, count,
                                               instanceCount);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glDrawArraysInstanced");
    }

    virtual void drawElements(GLenum mode, GLsizei count, GLenum type,
                              const void *indices) override
    {
        m_evasGLAPI->glDrawElements(mode, count, type, indices);
    }

    virtual void drawElementsInstanced(GLenum mode, GLsizei count, GLenum type,
                                       const void *indices,
                                       GLsizei instanceCount) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glDrawElementsInstanced) {
            m_evasGLAPI->glDrawElementsInstanced(mode, count, type, indices,
                                                 instanceCount);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glDrawElementsInstanced");
    }

    virtual void enable(GLenum cap) override
    {
        m_evasGLAPI->glEnable(cap);
    }

    virtual void enableVertexAttribArray(GLuint index) override
    {
        m_evasGLAPI->glEnableVertexAttribArray(index);
    }

    virtual void finish(void) override
    {
        m_evasGLAPI->glFinish();
    }

    virtual void flush(void) override
    {
        m_evasGLAPI->glFlush();
    }

    virtual void framebufferRenderbuffer(GLenum target, GLenum attachment,
                                         GLenum renderbuffertarget,
                                         GLuint renderbuffer) override
    {
        m_evasGLAPI->glFramebufferRenderbuffer(
            target, attachment, renderbuffertarget, renderbuffer);
    }

    virtual void framebufferTexture2D(GLenum target, GLenum attachment,
                                      GLenum textarget, GLuint texture,
                                      GLint level) override
    {
        m_evasGLAPI->glFramebufferTexture2D(target, attachment, textarget,
                                            texture, level);
    }

    virtual void frontFace(GLenum mode) override
    {
        m_evasGLAPI->glFrontFace(mode);
    }

    virtual void genBuffers(GLsizei n, GLuint *buffers) override
    {
        m_evasGLAPI->glGenBuffers(n, buffers);
    }

    virtual void generateMipmap(GLenum target) override
    {
        m_evasGLAPI->glGenerateMipmap(target);
    }

    virtual void genFramebuffers(GLsizei n, GLuint *framebuffers) override
    {
        m_evasGLAPI->glGenFramebuffers(n, framebuffers);
    }

    virtual void genRenderbuffers(GLsizei n, GLuint *renderbuffers) override
    {
        m_evasGLAPI->glGenRenderbuffers(n, renderbuffers);
    }

    virtual void genTextures(GLsizei n, GLuint *textures) override
    {
        m_evasGLAPI->glGenTextures(n, textures);
    }

    virtual void getActiveAttrib(GLuint program, GLuint index, GLsizei bufsize,
                                 GLsizei *length, GLint *size, GLenum *type,
                                 char *name) override
    {
        m_evasGLAPI->glGetActiveAttrib(program, index, bufsize, length, size,
                                       type, name);
    }

    virtual void getActiveUniform(GLuint program, GLuint index, GLsizei bufsize,
                                  GLsizei *length, GLint *size, GLenum *type,
                                  char *name) override
    {
        m_evasGLAPI->glGetActiveUniform(program, index, bufsize, length, size,
                                        type, name);
    }

    virtual void getAttachedShaders(GLuint program, GLsizei maxcount,
                                    GLsizei *count, GLuint *shaders) override
    {
        m_evasGLAPI->glGetAttachedShaders(program, maxcount, count, shaders);
    }

    virtual int getAttribLocation(GLuint program, const char *name) override
    {
        return m_evasGLAPI->glGetAttribLocation(program, name);
    }

    virtual void getBooleanv(GLenum pname, GLboolean *params) override
    {
        m_evasGLAPI->glGetBooleanv(pname, params);
    }

    virtual void getBufferParameteriv(GLenum target, GLenum pname,
                                      GLint *params) override
    {
        m_evasGLAPI->glGetBufferParameteriv(target, pname, params);
    }

    virtual GLenum getError(void) override
    {
        return m_evasGLAPI->glGetError();
    }

    virtual void getFloatv(GLenum pname, GLfloat *params) override
    {
        m_evasGLAPI->glGetFloatv(pname, params);
    }

    virtual void getFramebufferAttachmentParameteriv(GLenum target,
                                                     GLenum attachment,
                                                     GLenum pname,
                                                     GLint *params) override
    {
        m_evasGLAPI->glGetFramebufferAttachmentParameteriv(target, attachment,
                                                           pname, params);
    }

    virtual void getIntegerv(GLenum pname, GLint *params) override
    {
        m_evasGLAPI->glGetIntegerv(pname, params);
    }

    virtual void getProgramiv(GLuint program, GLenum pname,
                              GLint *params) override
    {
        m_evasGLAPI->glGetProgramiv(program, pname, params);
    }

    virtual void getProgramInfoLog(GLuint program, GLsizei bufSize,
                                   GLsizei *length, GLchar *infoLog) override
    {
        m_evasGLAPI->glGetProgramInfoLog(program, bufSize, length, infoLog);
    }

    virtual void getRenderbufferParameteriv(GLenum target, GLenum pname,
                                            GLint *params) override
    {
        m_evasGLAPI->glGetRenderbufferParameteriv(target, pname, params);
    }

    virtual void getShaderiv(GLuint shader, GLenum pname,
                             GLint *params) override
    {
        m_evasGLAPI->glGetShaderiv(shader, pname, params);
    }

    virtual const GLubyte *getString(GLenum name) override
    {
        return m_evasGLAPI->glGetString(name);
    }

    virtual void getTexParameterfv(GLenum target, GLenum pname,
                                   GLfloat *params) override
    {
        return m_evasGLAPI->glGetTexParameterfv(target, pname, params);
    }

    virtual void getTexParameteriv(GLenum target, GLenum pname,
                                   GLint *params) override
    {
        return m_evasGLAPI->glGetTexParameteriv(target, pname, params);
    }

    virtual void getUniformfv(GLuint program, GLint location,
                              GLfloat *params) override
    {
        m_evasGLAPI->glGetUniformfv(program, location, params);
    }

    virtual void getUniformiv(GLuint program, GLint location,
                              GLint *params) override
    {
        m_evasGLAPI->glGetUniformiv(program, location, params);
    }

    virtual GLint getUniformLocation(GLuint program, const char *name) override
    {
        return m_evasGLAPI->glGetUniformLocation(program, name);
    }

    virtual void getVertexAttribfv(GLuint index, GLenum pname,
                                   GLfloat *params) override
    {
        m_evasGLAPI->glGetVertexAttribfv(index, pname, params);
    }

    virtual void getVertexAttribiv(GLuint index, GLenum pname,
                                   GLint *params) override
    {
        m_evasGLAPI->glGetVertexAttribiv(index, pname, params);
    }

    virtual void getVertexAttribPointerv(GLuint index, GLenum pname,
                                         void **pointer) override
    {
        m_evasGLAPI->glGetVertexAttribPointerv(index, pname, pointer);
    }

    virtual void getShaderPrecisionFormat(GLenum shaderType,
                                          GLenum precisionType, GLint *range,
                                          GLint *precision) override
    {
        m_evasGLAPI->glGetShaderPrecisionFormat(shaderType, precisionType,
                                                range, precision);
    }

    virtual void hint(GLenum target, GLenum mode) override
    {
        m_evasGLAPI->glHint(target, mode);
    }

    virtual GLboolean isBuffer(GLuint buffer) override
    {
        return m_evasGLAPI->glIsBuffer(buffer);
    }

    virtual GLboolean isFramebuffer(GLuint framebuffer) override
    {
        return m_evasGLAPI->glIsFramebuffer(framebuffer);
    }

    virtual GLboolean isRenderbuffer(GLuint renderbuffer) override
    {
        return m_evasGLAPI->glIsRenderbuffer(renderbuffer);
    }

    virtual GLboolean isTexture(GLuint texture) override
    {
        return m_evasGLAPI->glIsTexture(texture);
    }

    virtual void lineWidth(GLfloat width) override
    {
        m_evasGLAPI->glLineWidth(width);
    }

    virtual void linkProgram(GLuint program) override
    {
        m_evasGLAPI->glLinkProgram(program);
    }

    virtual void pixelStorei(GLenum pname, GLint param) override
    {
        m_evasGLAPI->glPixelStorei(pname, param);
    }

    virtual void polygonOffset(GLfloat factor, GLfloat units) override
    {
        m_evasGLAPI->glPolygonOffset(factor, units);
    }

    virtual void readPixels(GLint x, GLint y, GLsizei width, GLsizei height,
                            GLenum format, GLenum type, void *pixels) override
    {
        m_evasGLAPI->glReadPixels(x, y, width, height, format, type, pixels);
    }

    virtual void releaseShaderCompiler(void) override
    {
        m_evasGLAPI->glReleaseShaderCompiler();
    }

    virtual void renderbufferStorage(GLenum target, GLenum internalformat,
                                     GLsizei width, GLsizei height) override
    {
        m_evasGLAPI->glRenderbufferStorage(target, internalformat, width,
                                           height);
    }

    virtual void getInternalformativ(GLenum target, GLenum internalformat,
                                     GLenum pname, GLsizei bufSize,
                                     GLint *params) override
    {
        m_evasGLAPI->glGetInternalformativ(target, internalformat, pname,
                                           bufSize, params);
    }

    virtual void sampleCoverage(GLfloat value, GLboolean invert) override
    {
        m_evasGLAPI->glSampleCoverage(value, invert);
    }

    virtual void scissor(GLint x, GLint y, GLsizei width,
                         GLsizei height) override
    {
        m_evasGLAPI->glScissor(x, y, width, height);
    }

    virtual void stencilFunc(GLenum func, GLint ref, GLuint mask) override
    {
        m_evasGLAPI->glStencilFunc(func, ref, mask);
    }

    virtual void stencilFuncSeparate(GLenum face, GLenum func, GLint ref,
                                     GLuint mask) override
    {
        m_evasGLAPI->glStencilFuncSeparate(face, func, ref, mask);
    }

    virtual void stencilMask(GLuint mask) override
    {
        m_evasGLAPI->glStencilMask(mask);
    }

    virtual void stencilMaskSeparate(GLenum face, GLuint mask) override
    {
        m_evasGLAPI->glStencilMaskSeparate(face, mask);
    }

    virtual void stencilOp(GLenum fail, GLenum zfail, GLenum zpass) override
    {
        m_evasGLAPI->glStencilOp(fail, zfail, zpass);
    }

    virtual void stencilOpSeparate(GLenum face, GLenum sfail, GLenum dpfail,
                                   GLenum dppass) override
    {
        m_evasGLAPI->glStencilOpSeparate(face, sfail, dpfail, dppass);
    }

    virtual void texImage2D(GLenum target, GLint level, GLint internalformat,
                            GLsizei width, GLsizei height, GLint border,
                            GLenum format, GLenum type,
                            const void *pixels) override
    {
        m_evasGLAPI->glTexImage2D(target, level, internalformat, width, height,
                                  border, format, type, pixels);
    }

    virtual void texImage3D(GLenum target, GLint level, GLint internalformat,
                            GLsizei width, GLsizei height, GLsizei depth,
                            GLint border, GLenum format, GLenum type,
                            const void *pixels) override
    {
        m_evasGLAPI->glTexImage3D(target, level, internalformat, width, height,
                                  depth, border, format, type, pixels);
    }

    virtual void copyTexSubImage3D(GLenum target, GLint level, GLint xoffset,
                                   GLint yoffset, GLint zoffset, GLint x,
                                   GLint y, GLsizei width,
                                   GLsizei height) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glCopyTexSubImage3D) {
            m_evasGLAPI->glCopyTexSubImage3D(target, level, xoffset, yoffset,
                                             zoffset, x, y, width, height);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glCopyTexSubImage3D");
    }

    virtual void texParameterf(GLenum target, GLenum pname,
                               GLfloat param) override
    {
        m_evasGLAPI->glTexParameterf(target, pname, param);
    }

    virtual void texParameterfv(GLenum target, GLenum pname,
                                const GLfloat *params) override
    {
        m_evasGLAPI->glTexParameterfv(target, pname, params);
    }

    virtual void texParameteri(GLenum target, GLenum pname,
                               GLint param) override
    {
        m_evasGLAPI->glTexParameteri(target, pname, param);
    }

    virtual void texParameteriv(GLenum target, GLenum pname,
                                const GLint *params) override
    {
        m_evasGLAPI->glTexParameteriv(target, pname, params);
    }

    virtual void texSubImage2D(GLenum target, GLint level, GLint xoffset,
                               GLint yoffset, GLsizei width, GLsizei height,
                               GLenum format, GLenum type,
                               const void *pixels) override
    {
        m_evasGLAPI->glTexSubImage2D(target, level, xoffset, yoffset, width,
                                     height, format, type, pixels);
    }

    virtual void texSubImage3D(GLenum target, GLint level, GLint xoffset,
                               GLint yoffset, GLint zoffset, GLsizei width,
                               GLsizei height, GLsizei depth, GLenum format,
                               GLenum type, const void *pixels) override
    {
        m_evasGLAPI->glTexSubImage3D(target, level, xoffset, yoffset, zoffset,
                                     width, height, depth, format, type,
                                     pixels);
    }

    virtual void uniform1f(GLint location, GLfloat x) override
    {
        m_evasGLAPI->glUniform1f(location, x);
    }

    virtual void uniform1fv(GLint location, GLsizei count,
                            const GLfloat *v) override
    {
        m_evasGLAPI->glUniform1fv(location, count, v);
    }

    virtual void uniform1i(GLint location, GLint x) override
    {
        m_evasGLAPI->glUniform1i(location, x);
    }

    virtual void uniform1iv(GLint location, GLsizei count,
                            const GLint *v) override
    {
        m_evasGLAPI->glUniform1iv(location, count, v);
    }

    virtual void uniform2f(GLint location, GLfloat x, GLfloat y) override
    {
        m_evasGLAPI->glUniform2f(location, x, y);
    }

    virtual void uniform2fv(GLint location, GLsizei count,
                            const GLfloat *v) override
    {
        m_evasGLAPI->glUniform2fv(location, count, v);
    }

    virtual void uniform2i(GLint location, GLint x, GLint y) override
    {
        m_evasGLAPI->glUniform2i(location, x, y);
    }

    virtual void uniform2iv(GLint location, GLsizei count,
                            const GLint *v) override
    {
        m_evasGLAPI->glUniform2iv(location, count, v);
    }

    virtual void uniform3f(GLint location, GLfloat x, GLfloat y,
                           GLfloat z) override
    {
        m_evasGLAPI->glUniform3f(location, x, y, z);
    }

    virtual void uniform3fv(GLint location, GLsizei count,
                            const GLfloat *v) override
    {
        m_evasGLAPI->glUniform3fv(location, count, v);
    }

    virtual void uniform3i(GLint location, GLint x, GLint y, GLint z) override
    {
        m_evasGLAPI->glUniform3i(location, x, y, z);
    }

    virtual void uniform3iv(GLint location, GLsizei count,
                            const GLint *v) override
    {
        m_evasGLAPI->glUniform3iv(location, count, v);
    }

    virtual void uniform4f(GLint location, GLfloat x, GLfloat y, GLfloat z,
                           GLfloat w) override
    {
        m_evasGLAPI->glUniform4f(location, x, y, z, w);
    }

    virtual void uniform4fv(GLint location, GLsizei count,
                            const GLfloat *v) override
    {
        m_evasGLAPI->glUniform4fv(location, count, v);
    }

    virtual void uniform4i(GLint location, GLint x, GLint y, GLint z,
                           GLint w) override
    {
        m_evasGLAPI->glUniform4i(location, x, y, z, w);
    }

    virtual void uniform4iv(GLint location, GLsizei count,
                            const GLint *v) override
    {
        m_evasGLAPI->glUniform4iv(location, count, v);
    }

    virtual void uniformMatrix2fv(GLint location, GLsizei count,
                                  GLboolean transpose,
                                  const GLfloat *value) override
    {
        m_evasGLAPI->glUniformMatrix2fv(location, count, transpose, value);
    }

    virtual void uniformMatrix3fv(GLint location, GLsizei count,
                                  GLboolean transpose,
                                  const GLfloat *value) override
    {
        m_evasGLAPI->glUniformMatrix3fv(location, count, transpose, value);
    }

    virtual void uniformMatrix4fv(GLint location, GLsizei count,
                                  GLboolean transpose,
                                  const GLfloat *value) override
    {
        m_evasGLAPI->glUniformMatrix4fv(location, count, transpose, value);
    }

    virtual void useProgram(GLuint program) override
    {
        m_evasGLAPI->glUseProgram(program);
    }

    virtual void validateProgram(GLuint program) override
    {
        m_evasGLAPI->glValidateProgram(program);
    }

    virtual void vertexAttrib1f(GLuint indx, GLfloat x) override
    {
        m_evasGLAPI->glVertexAttrib1f(indx, x);
    }

    virtual void vertexAttrib1fv(GLuint indx, const GLfloat *values) override
    {
        m_evasGLAPI->glVertexAttrib1fv(indx, values);
    }

    virtual void vertexAttrib2f(GLuint indx, GLfloat x, GLfloat y) override
    {
        m_evasGLAPI->glVertexAttrib2f(indx, x, y);
    }

    virtual void vertexAttrib2fv(GLuint indx, const GLfloat *values) override
    {
        m_evasGLAPI->glVertexAttrib2fv(indx, values);
    }

    virtual void vertexAttrib3f(GLuint indx, GLfloat x, GLfloat y,
                                GLfloat z) override
    {
        m_evasGLAPI->glVertexAttrib3f(indx, x, y, z);
    }

    virtual void vertexAttrib3fv(GLuint indx, const GLfloat *values) override
    {
        m_evasGLAPI->glVertexAttrib3fv(indx, values);
    }

    virtual void vertexAttrib4f(GLuint indx, GLfloat x, GLfloat y, GLfloat z,
                                GLfloat w) override
    {
        m_evasGLAPI->glVertexAttrib4f(indx, x, y, z, w);
    }

    virtual void vertexAttrib4fv(GLuint indx, const GLfloat *values) override
    {
        m_evasGLAPI->glVertexAttrib4fv(indx, values);
    }

    virtual void vertexAttribPointer(GLuint indx, GLint size, GLenum type,
                                     GLboolean normalized, GLsizei stride,
                                     const void *ptr) override
    {
        m_evasGLAPI->glVertexAttribPointer(indx, size, type, normalized, stride,
                                           ptr);
    }

    virtual void vertexAttribDivisor(GLuint index, GLuint divisor) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glVertexAttribDivisor) {
            m_evasGLAPI->glVertexAttribDivisor(index, divisor);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glVertexAttribDivisor");
    }

    virtual void viewport(GLint x, GLint y, GLsizei width,
                          GLsizei height) override
    {
        m_evasGLAPI->glViewport(x, y, width, height);
    }

    virtual void genVertexArrays(GLsizei n, GLuint *arrays)
    {
        m_evasGLAPI->glGenVertexArrays(n, arrays);
    }

    virtual GLboolean isEnabled(GLenum cap) override
    {
        return m_evasGLAPI->glIsEnabled(cap);
    }

    virtual bool isGeneric() override
    {
        return false;
    }

    virtual void *xglCreateImage(int target, void *buffer,
                                 const int *attriblist) override
    {
        return m_evasGLAPI->evasglCreateImage(target, buffer, attriblist);
    }

    virtual void xglDestroyImage(void *image) override
    {
        m_evasGLAPI->evasglDestroyImage(image);
    }

    virtual void xglImageTargetTexture2DOES(GLenum target, void *image) override
    {
        m_evasGLAPI->glEvasGLImageTargetTexture2DOES(target, image);
    }

    void uniformMatrix2x3fv(GLint location, GLsizei count, GLboolean transpose,
                            const GLfloat *value) override
    {
        m_evasGLAPI->glUniformMatrix2x3fv(location, count, transpose, value);
    }

    void uniformMatrix3x2fv(GLint location, GLsizei count, GLboolean transpose,
                            const GLfloat *value) override
    {
        m_evasGLAPI->glUniformMatrix3x2fv(location, count, transpose, value);
    }

    void uniformMatrix2x4fv(GLint location, GLsizei count, GLboolean transpose,
                            const GLfloat *value) override
    {
        m_evasGLAPI->glUniformMatrix2x4fv(location, count, transpose, value);
    }

    void uniformMatrix4x2fv(GLint location, GLsizei count, GLboolean transpose,
                            const GLfloat *value) override
    {
        m_evasGLAPI->glUniformMatrix4x2fv(location, count, transpose, value);
    }

    void uniformMatrix3x4fv(GLint location, GLsizei count, GLboolean transpose,
                            const GLfloat *value) override
    {
        m_evasGLAPI->glUniformMatrix3x4fv(location, count, transpose, value);
    }

    void uniformMatrix4x3fv(GLint location, GLsizei count, GLboolean transpose,
                            const GLfloat *value) override
    {
        m_evasGLAPI->glUniformMatrix4x3fv(location, count, transpose, value);
    }

    void bindVertexArray(GLuint array) override
    {
        m_evasGLAPI->glBindVertexArray(array);
    }

    void deleteVertexArrays(GLsizei n, const GLuint *arrays) override
    {
        m_evasGLAPI->glDeleteVertexArrays(n, arrays);
    }

    GLboolean isVertexArray(GLuint array) override
    {
        return m_evasGLAPI->glIsVertexArray(array);
    }

    void bindBufferRange(GLenum target, GLuint index, GLuint buffer,
                         GLintptr offset, GLsizeiptr size) override
    {
        m_evasGLAPI->glBindBufferRange(target, index, buffer, offset, size);
    }

    void bindBufferBase(GLenum target, GLuint index, GLuint buffer) override
    {
        m_evasGLAPI->glBindBufferBase(target, index, buffer);
    }

    void copyBufferSubData(GLenum readTarget, GLenum writeTarget,
                           GLintptr readOffset, GLintptr writeOffset,
                           GLsizeiptr size) override
    {
        m_evasGLAPI->glCopyBufferSubData(readTarget, writeTarget, readOffset,
                                         writeOffset, size);
    }

    void transformFeedbackVaryings(GLuint program, GLsizei count,
                                   const char *const *varyings,
                                   GLenum bufferMode) override
    {
        m_evasGLAPI->glTransformFeedbackVaryings(program, count, varyings,
                                                 bufferMode);
    }

    void genQueries(GLsizei n, GLuint *ids) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glGenQueries) {
            m_evasGLAPI->glGenQueries(n, ids);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glGenQueries");
    }

    void deleteQueries(GLsizei n, const GLuint *ids) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glDeleteQueries) {
            m_evasGLAPI->glDeleteQueries(n, ids);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glDeleteQueries");
    }

    GLboolean isQuery(GLuint id) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glIsQuery) {
            return m_evasGLAPI->glIsQuery(id);
        }
#endif
        STARFISH_UNSUPPORTED("glIsQuery");
        return GL_FALSE;
    }

    void beginQuery(GLenum target, GLuint id) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glBeginQuery) {
            m_evasGLAPI->glBeginQuery(target, id);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glBeginQuery");
    }

    void endQuery(GLenum target) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glEndQuery) {
            m_evasGLAPI->glEndQuery(target);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glEndQuery");
    }

    void getQueryiv(GLenum target, GLenum pname, GLint *params) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glGetQueryiv) {
            m_evasGLAPI->glGetQueryiv(target, pname, params);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glGetQueryiv");
    }

    void getQueryObjectuiv(GLuint id, GLenum pname, GLuint *params) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glGetQueryObjectuiv) {
            m_evasGLAPI->glGetQueryObjectuiv(id, pname, params);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glGetQueryObjectuiv");
    }

    void genSamplers(GLsizei n, GLuint *samplers) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glGenSamplers) {
            m_evasGLAPI->glGenSamplers(n, samplers);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glGenSamplers");
    }

    void deleteSamplers(GLsizei n, const GLuint *samplers) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glDeleteSamplers) {
            m_evasGLAPI->glDeleteSamplers(n, samplers);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glDeleteSamplers");
    }

    GLboolean isSampler(GLuint sampler) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glIsSampler) {
            return m_evasGLAPI->glIsSampler(sampler);
        }
#endif
        STARFISH_UNSUPPORTED("glIsSampler");
        return GL_FALSE;
    }

    void bindSampler(GLuint unit, GLuint sampler) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glBindSampler) {
            m_evasGLAPI->glBindSampler(unit, sampler);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glBindSampler");
    }

    void samplerParameteri(GLuint sampler, GLenum pname, GLint param) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glSamplerParameteri) {
            m_evasGLAPI->glSamplerParameteri(sampler, pname, param);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glSamplerParameteri");
    }

    void samplerParameterf(GLuint sampler, GLenum pname, GLfloat param) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glSamplerParameterf) {
            m_evasGLAPI->glSamplerParameterf(sampler, pname, param);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glSamplerParameterf");
    }

    void getSamplerParameteriv(GLuint sampler, GLenum pname,
                               GLint *params) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glGetSamplerParameteriv) {
            m_evasGLAPI->glGetSamplerParameteriv(sampler, pname, params);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glGetSamplerParameteriv");
    }

    void getSamplerParameterfv(GLuint sampler, GLenum pname,
                               GLfloat *params) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glGetSamplerParameterfv) {
            m_evasGLAPI->glGetSamplerParameterfv(sampler, pname, params);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glGetSamplerParameterfv");
    }

    void genTransformFeedbacks(GLsizei n, GLuint *ids) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glGenTransformFeedbacks) {
            m_evasGLAPI->glGenTransformFeedbacks(n, ids);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glGenTransformFeedbacks");
    }

    void deleteTransformFeedbacks(GLsizei n, const GLuint *ids) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glDeleteTransformFeedbacks) {
            m_evasGLAPI->glDeleteTransformFeedbacks(n, ids);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glDeleteTransformFeedbacks");
    }

    GLboolean isTransformFeedback(GLuint id) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glIsTransformFeedback) {
            return m_evasGLAPI->glIsTransformFeedback(id);
        }
#endif
        STARFISH_UNSUPPORTED("glIsTransformFeedback");
        return GL_FALSE;
    }

    void bindTransformFeedback(GLenum target, GLuint id) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glBindTransformFeedback) {
            m_evasGLAPI->glBindTransformFeedback(target, id);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glBindTransformFeedback");
    }

    void beginTransformFeedback(GLenum primitiveMode) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glBeginTransformFeedback) {
            m_evasGLAPI->glBeginTransformFeedback(primitiveMode);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glBeginTransformFeedback");
    }

    void endTransformFeedback() override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glEndTransformFeedback) {
            m_evasGLAPI->glEndTransformFeedback();
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glEndTransformFeedback");
    }

    void pauseTransformFeedback() override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glPauseTransformFeedback) {
            m_evasGLAPI->glPauseTransformFeedback();
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glPauseTransformFeedback");
    }

    void resumeTransformFeedback() override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glResumeTransformFeedback) {
            m_evasGLAPI->glResumeTransformFeedback();
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glResumeTransformFeedback");
    }

    void getTransformFeedbackVarying(GLuint program, GLuint index,
                                     GLsizei bufSize, GLsizei *length,
                                     GLsizei *size, GLenum *type,
                                     GLchar *name) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glGetTransformFeedbackVarying) {
            m_evasGLAPI->glGetTransformFeedbackVarying(
                program, index, bufSize, length, size, type, name);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glGetTransformFeedbackVarying");
    }
    void vertexAttribIPointer(GLuint index, GLint size, GLenum type,
                              GLsizei stride, const void *pointer) override
    {
        m_evasGLAPI->glVertexAttribIPointer(index, size, type, stride, pointer);
    }

    void getVertexAttribIiv(GLuint index, GLenum pname, GLint *params) override
    {
        m_evasGLAPI->glGetVertexAttribIiv(index, pname, params);
    }

    void getVertexAttribIuiv(GLuint index, GLenum pname,
                             GLuint *params) override
    {
        m_evasGLAPI->glGetVertexAttribIuiv(index, pname, params);
    }

    void vertexAttribI4i(GLuint index, GLint x, GLint y, GLint z,
                         GLint w) override
    {
        m_evasGLAPI->glVertexAttribI4i(index, x, y, z, w);
    }

    void vertexAttribI4ui(GLuint index, GLuint x, GLuint y, GLuint z,
                          GLuint w) override
    {
        m_evasGLAPI->glVertexAttribI4ui(index, x, y, z, w);
    }

    void vertexAttribI4iv(GLuint index, const GLint *v) override
    {
        m_evasGLAPI->glVertexAttribI4iv(index, v);
    }

    void vertexAttribI4uiv(GLuint index, const GLuint *v) override
    {
        m_evasGLAPI->glVertexAttribI4uiv(index, v);
    }

    void getUniformuiv(GLuint program, GLint location, GLuint *params) override
    {
        m_evasGLAPI->glGetUniformuiv(program, location, params);
    }

    GLint getFragDataLocation(GLuint program, const GLchar *name) override
    {
        return m_evasGLAPI->glGetFragDataLocation(program, name);
    }

    // Not taken from Evas GL, whose OpenGL ES 3.0 API is all this uses.
    bool getProgramInterfaceiv(GLuint program, GLenum programInterface,
                               GLenum pname, GLint *params) override
    {
        return false;
    }

    bool getProgramResourceiv(GLuint program, GLenum programInterface,
                              GLuint index, GLsizei propCount,
                              const GLenum *props, GLsizei bufSize,
                              GLsizei *length, GLint *params) override
    {
        return false;
    }

    void uniform1ui(GLint location, GLuint v0) override
    {
        m_evasGLAPI->glUniform1ui(location, v0);
    }

    void uniform2ui(GLint location, GLuint v0, GLuint v1) override
    {
        m_evasGLAPI->glUniform2ui(location, v0, v1);
    }

    void uniform3ui(GLint location, GLuint v0, GLuint v1, GLuint v2) override
    {
        m_evasGLAPI->glUniform3ui(location, v0, v1, v2);
    }

    void uniform4ui(GLint location, GLuint v0, GLuint v1, GLuint v2,
                    GLuint v3) override
    {
        m_evasGLAPI->glUniform4ui(location, v0, v1, v2, v3);
    }

    void uniform1uiv(GLint location, GLsizei count,
                     const GLuint *value) override
    {
        m_evasGLAPI->glUniform1uiv(location, count, value);
    }

    void uniform2uiv(GLint location, GLsizei count,
                     const GLuint *value) override
    {
        m_evasGLAPI->glUniform2uiv(location, count, value);
    }

    void uniform3uiv(GLint location, GLsizei count,
                     const GLuint *value) override
    {
        m_evasGLAPI->glUniform3uiv(location, count, value);
    }

    void uniform4uiv(GLint location, GLsizei count,
                     const GLuint *value) override
    {
        m_evasGLAPI->glUniform4uiv(location, count, value);
    }

    virtual void getUniformIndices(GLuint program, GLsizei uniformCount,
                                   const GLchar *const *uniformNames,
                                   GLuint *uniformIndices) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glGetUniformIndices) {
            m_evasGLAPI->glGetUniformIndices(program, uniformCount,
                                             uniformNames, uniformIndices);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glGetUniformIndices");
    }

    virtual void getActiveUniformsiv(GLuint program, GLsizei uniformCount,
                                     const GLuint *uniformIndices, GLenum pname,
                                     GLint *params) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glGetActiveUniformsiv) {
            m_evasGLAPI->glGetActiveUniformsiv(program, uniformCount,
                                               uniformIndices, pname, params);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glGetActiveUniformsiv");
    }

    GLsync fenceSync(GLenum condition, GLbitfield flags) override
    {
        return m_evasGLAPI->glFenceSync(condition, flags);
    }

    GLboolean isSync(GLsync sync) override
    {
        return m_evasGLAPI->glIsSync(sync);
    }

    void deleteSync(GLsync sync) override
    {
        m_evasGLAPI->glDeleteSync(sync);
    }

    GLenum clientWaitSync(GLsync sync, GLbitfield flags,
                          GLuint64 timeout) override
    {
        return m_evasGLAPI->glClientWaitSync(sync, flags, timeout);
    }

    void waitSync(GLsync sync, GLbitfield flags, GLuint64 timeout) override
    {
        m_evasGLAPI->glWaitSync(sync, flags, timeout);
    }

    void getInteger64v(GLenum pname, GLint64 *data) override
    {
        m_evasGLAPI->glGetInteger64v(pname, data);
    }

    void getSynciv(GLsync sync, GLenum pname, GLsizei bufSize, GLsizei *length,
                   GLint *values) override
    {
        m_evasGLAPI->glGetSynciv(sync, pname, bufSize, length, values);
    }

    void getBufferParameteri64v(GLenum target, GLenum pname,
                                GLint64 *params) override
    {
        m_evasGLAPI->glGetBufferParameteri64v(target, pname, params);
    }

    void invalidateFramebuffer(GLenum target, GLsizei numAttachments,
                               const GLenum *attachments) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glInvalidateFramebuffer) {
            m_evasGLAPI->glInvalidateFramebuffer(target, numAttachments,
                                                 attachments);
            return;
        }
#endif
        if (m_glInvalidateFramebuffer) {
            m_glInvalidateFramebuffer(target, numAttachments, attachments);
        } else {
            STARFISH_UNSUPPORTED("glInvalidateFramebuffer");
        }
    }

    void invalidateSubFramebuffer(GLenum target, GLsizei numAttachments,
                                  const GLenum *attachments, GLint x, GLint y,
                                  GLsizei width, GLsizei height) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glInvalidateSubFramebuffer) {
            m_evasGLAPI->glInvalidateSubFramebuffer(
                target, numAttachments, attachments, x, y, width, height);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glInvalidateSubFramebuffer");
    }

    void drawBuffers(GLsizei n, const GLenum *bufs) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glDrawBuffers) {
            m_evasGLAPI->glDrawBuffers(n, bufs);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glDrawBuffers");
    }

    void clearBufferiv(GLenum buffer, GLint drawbuffer,
                       const GLint *values) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glClearBufferiv) {
            m_evasGLAPI->glClearBufferiv(buffer, drawbuffer, values);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glClearBufferiv");
    }

    void clearBufferuiv(GLenum buffer, GLint drawbuffer,
                        const GLuint *values) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glClearBufferuiv) {
            m_evasGLAPI->glClearBufferuiv(buffer, drawbuffer, values);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glClearBufferuiv");
    }

    void clearBufferfv(GLenum buffer, GLint drawbuffer,
                       const GLfloat *values) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glClearBufferfv) {
            m_evasGLAPI->glClearBufferfv(buffer, drawbuffer, values);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glClearBufferfv");
    }

    void clearBufferfi(GLenum buffer, GLint drawbuffer, GLfloat depth,
                       GLint stencil) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glClearBufferfi) {
            m_evasGLAPI->glClearBufferfi(buffer, drawbuffer, depth, stencil);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glClearBufferfi");
    }

    void blitFramebuffer(GLint srcX0, GLint srcY0, GLint srcX1, GLint srcY1,
                         GLint dstX0, GLint dstY0, GLint dstX1, GLint dstY1,
                         GLbitfield mask, GLenum filter) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glBlitFramebuffer) {
            m_evasGLAPI->glBlitFramebuffer(srcX0, srcY0, srcX1, srcY1, dstX0,
                                           dstY0, dstX1, dstY1, mask, filter);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glBlitFramebuffer");
    }

    void framebufferTextureLayer(GLenum target, GLenum attachment,
                                 GLuint texture, GLint level,
                                 GLint layer) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glFramebufferTextureLayer) {
            m_evasGLAPI->glFramebufferTextureLayer(target, attachment, texture,
                                                   level, layer);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glFramebufferTextureLayer");
    }

    void renderbufferStorageMultisample(GLenum target, GLsizei samples,
                                        GLenum internalformat, GLsizei width,
                                        GLsizei height) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glRenderbufferStorageMultisample) {
            m_evasGLAPI->glRenderbufferStorageMultisample(
                target, samples, internalformat, width, height);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glRenderbufferStorageMultisample");
    }

    void renderbufferStorageMultisampleEXT(GLenum target, GLsizei samples,
                                           GLenum internalformat, GLsizei width,
                                           GLsizei height) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glRenderbufferStorageMultisampleEXT) {
            m_evasGLAPI->glRenderbufferStorageMultisampleEXT(
                target, samples, internalformat, width, height);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glRenderbufferStorageMultisampleEXT");
    }

    void framebufferTexture2DMultisampleEXT(GLenum target, GLenum attachment,
                                            GLenum textarget, GLuint texture,
                                            GLint level,
                                            GLsizei samples) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glFramebufferTexture2DMultisampleEXT) {
            m_evasGLAPI->glFramebufferTexture2DMultisampleEXT(
                target, attachment, textarget, texture, level, samples);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glFramebufferTexture2DMultisampleEXT");
    }

    void readBuffer(GLenum src) override
    {
#if defined(EVAS_GL_GLES3)
        if (m_evasGLAPI->glReadBuffer) {
            m_evasGLAPI->glReadBuffer(src);
            return;
        }
#endif
        STARFISH_UNSUPPORTED("glReadBuffer");
    }

    EvasGL(void *p)
        : m_evasGLAPI(static_cast<Evas_GL_API *>(p))
    {
        m_glInvalidateFramebuffer =
            reinterpret_cast<PFNGLINVALIDATEFRAMEBUFFERPROC>(
                dlsym(RTLD_DEFAULT, "glInvalidateFramebuffer"));
    }

private:
    Evas_GL_API *m_evasGLAPI;
    PFNGLINVALIDATEFRAMEBUFFERPROC m_glInvalidateFramebuffer;
};

GL *GL::create(Renderer *renderer)
{
    void *glAPI =
        renderer->webView()
            ->publicLayerUserDataMap()["__internalLWEWebViewEvasGLAPI"];
    if (glAPI) {
        return new EvasGL(glAPI);
    }
    return GL::createGeneric(renderer);
}

} // namespace Starfish
#endif
