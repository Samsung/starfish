/*
 * Copyright (c) 2025-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishWebGL2RenderingContext__
#define __StarfishWebGL2RenderingContext__

#if defined(STARFISH_ENABLE_CANVAS) && defined(STARFISH_ENABLE_WEBGL)

#include "core/dom/canvas/webgl/WebGLRenderingContext.h"
#include "platform/canvas/gl/IncludeGL.h"

namespace Starfish {

class Uint32ArrayOrSequenceOfGLuint;

using Uint32List = Uint32ArrayOrSequenceOfGLuint;

class WebGLQuery : public WebGLObject {
public:
    WebGLQuery(ScriptBindingInstance* instance, WebGLRenderingContext* context,
               GLuint object);
    void init(ScriptBindingInstance* instance, void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(WebGLQuery);

    GLenum target() const
    {
        return m_target;
    }
    void setTarget(GLenum target)
    {
        m_target = target;
    }

    bool hasEverBeenBound() const
    {
        return m_hasEverBeenBound;
    }
    void setHasEverBeenBound()
    {
        m_hasEverBeenBound = true;
    }

    bool isActive() const
    {
        return m_isActive;
    }
    void setActive(bool active)
    {
        m_isActive = active;
    }

    bool canBeAvailable() const
    {
        return m_canBeAvailable;
    }
    void setCanBeAvailable(bool available)
    {
        m_canBeAvailable = available;
    }

    BEGIN_IMPLEMENT_NEW_WITH_GC_DESC(WebGLQuery, WebGLObject);
    END_IMPLEMENT_NEW_WITH_GC_DESC();

private:
    GLenum m_target = 0;
    bool m_hasEverBeenBound = false;
    bool m_isActive = false;
    bool m_canBeAvailable = false;
};

class WebGLSampler : public WebGLObject {
public:
    WebGLSampler(ScriptBindingInstance* instance,
                 WebGLRenderingContext* context, GLuint object);
    void init(ScriptBindingInstance* instance, void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(WebGLSampler);

    GLenum minFilter() const
    {
        return m_minFilter;
    }
    void setMinFilter(GLenum filter)
    {
        m_minFilter = static_cast<uint16_t>(filter);
    }
    bool magFilterIsNearest() const
    {
        return m_magFilterIsNearest;
    }
    void setMagFilterIsNearest(bool nearest)
    {
        m_magFilterIsNearest = nearest;
    }
    bool comparesDepth() const
    {
        return m_comparesDepth;
    }
    void setComparesDepth(bool compare)
    {
        m_comparesDepth = compare;
    }

    BEGIN_IMPLEMENT_NEW_WITH_GC_DESC(WebGLSampler, WebGLObject);
    END_IMPLEMENT_NEW_WITH_GC_DESC();

private:
    // The six minification filter tokens fit in 14 bits, so the three
    // fields share the two padding bytes at the end of WebGLObject.
    uint16_t m_minFilter : 14;
    uint16_t m_magFilterIsNearest : 1;
    uint16_t m_comparesDepth : 1;
};

class WebGLSync : public WebGLObject {
public:
    WebGLSync(ScriptBindingInstance* instance, WebGLRenderingContext* context,
              GLsync object);
    void init(ScriptBindingInstance* instance, void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(WebGLSync);

    GLsync glObject() const
    {
        return m_glObject;
    }

    BEGIN_IMPLEMENT_NEW_WITH_GC_DESC(WebGLSync, WebGLObject);
    END_IMPLEMENT_NEW_WITH_GC_DESC();

private:
    friend class WebGL2RenderingContext;
    GLsync m_glObject;
    enum class SignalState { Unsignaled, Pending, Signaled };
    SignalState m_signalState = SignalState::Unsignaled;
};

class IndexedBufferBinding : public gc {
public:
    IndexedBufferBinding(WebGLBuffer* b = nullptr, WebGLintptr o = 0,
                         WebGLsizeiptr s = 0, bool r = false)
        : buffer(b)
        , offset(o)
        , size(s)
        , isRange(r)
    {
    }
    WebGLBuffer* buffer;
    WebGLintptr offset;
    WebGLsizeiptr size;
    bool isRange;
};

class WebGLTransformFeedback : public WebGLObject {
public:
    WebGLTransformFeedback(ScriptBindingInstance* instance,
                           WebGLRenderingContext* context, GLuint object);
    void init(ScriptBindingInstance* instance, void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(WebGLTransformFeedback);

    bool hasEverBeenBound() const
    {
        return m_hasEverBeenBound;
    }
    void setHasEverBeenBound()
    {
        m_hasEverBeenBound = true;
    }

    bool isActive() const
    {
        return m_isActive;
    }
    void setActive(bool active)
    {
        m_isActive = active;
    }

    bool isPaused() const
    {
        return m_isPaused;
    }
    void setPaused(bool paused)
    {
        m_isPaused = paused;
    }

    GLenum primitiveMode() const
    {
        return m_primitiveMode;
    }
    void setPrimitiveMode(GLenum mode)
    {
        m_primitiveMode = mode;
    }

    WebGLProgram* program() const
    {
        return m_program;
    }
    void setProgram(WebGLProgram* prog)
    {
        m_program = prog;
    }

    // The vertices recorded since beginTransformFeedback().
    uint64_t recordedVertices() const
    {
        return m_recordedVertices;
    }
    void setRecordedVertices(uint64_t vertices)
    {
        m_recordedVertices = vertices;
    }

    // The indexed TRANSFORM_FEEDBACK_BUFFER bindings, state of this object
    // (OpenGL ES 3.0.6 §2.15.1).
    GCVector<IndexedBufferBinding*>& bufferBindings()
    {
        return m_bufferBindings;
    }

    BEGIN_IMPLEMENT_NEW_WITH_GC_DESC(WebGLTransformFeedback, WebGLObject);
    FILL_GC_POINTER(WebGLTransformFeedback, m_program);
    FILL_GC_POINTER(WebGLTransformFeedback, m_bufferBindings);
    END_IMPLEMENT_NEW_WITH_GC_DESC();

private:
    bool m_hasEverBeenBound = false;
    bool m_isActive = false;
    bool m_isPaused = false;
    GLenum m_primitiveMode = 0;
    uint64_t m_recordedVertices = 0;
    WebGLProgram* m_program = nullptr;
    GCVector<IndexedBufferBinding*> m_bufferBindings;
};

class WebGLVertexArrayObject : public WebGLObject {
public:
    WebGLVertexArrayObject(ScriptBindingInstance* instance,
                           WebGLRenderingContext* context, GLuint object);
    void init(ScriptBindingInstance* instance, void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(WebGLVertexArrayObject);

    bool hasEverBound()
    {
        return m_hasEverBound;
    }
    void setHasEverBound()
    {
        m_hasEverBound = true;
    }

    BEGIN_IMPLEMENT_NEW_WITH_GC_DESC(WebGLVertexArrayObject, WebGLObject);
    END_IMPLEMENT_NEW_WITH_GC_DESC();

private:
    bool m_hasEverBound = false;
};

class WebGL2RenderingContext : public WebGLRenderingContext {
public:
    WebGL2RenderingContext(HTMLCanvasElement* canvasElement);
    WebGL2RenderingContext(OffscreenCanvas* offscreenCanvas);
    ~WebGL2RenderingContext() override;

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(WebGL2RenderingContext);

    BEGIN_IMPLEMENT_NEW_WITH_GC_DESC(WebGL2RenderingContext,
                                     WebGLRenderingContext);
    FILL_GC_POINTER(WebGL2RenderingContext, m_readFramebuffer);
    FILL_GC_POINTER(WebGL2RenderingContext, m_drawFramebuffer);
    FILL_GC_POINTER(WebGL2RenderingContext, m_uniformBufferBindings);
    FILL_GC_POINTER(WebGL2RenderingContext, m_transformFeedbackBufferBindings);
    FILL_GC_POINTER(WebGL2RenderingContext, m_activeQueryAnySamplesPassed);
    FILL_GC_POINTER(WebGL2RenderingContext,
                    m_activeQueryAnySamplesPassedConservative);
    FILL_GC_POINTER(WebGL2RenderingContext,
                    m_activeQueryTransformFeedbackPrimitivesWritten);
    FILL_GC_POINTER(WebGL2RenderingContext, m_samplerBindings);
    FILL_GC_POINTER(WebGL2RenderingContext, m_boundTransformFeedback);
    FILL_GC_POINTER(WebGL2RenderingContext, m_activeTransformFeedbacks);
    END_IMPLEMENT_NEW_WITH_GC_DESC();

public:
    // Implement WebGLRenderingContextBase

    void clear(uint32_t mask) override;
    void onResize() override;
    bool isDefaultFramebufferBound() override;
    void bindBuffer(GLenum target, Optional<WebGLBuffer*> buffer);
    void deleteBuffer(Optional<WebGLBuffer*> buffer) override;
    void bindFramebuffer(GLenum target,
                         Optional<WebGLFramebuffer*> buffer) override;
    void bindTexture(GLenum target, Optional<WebGLTexture*> texture);

    ScriptValue getBufferParameter(GLenum target, GLenum pname);
    ScriptValue getParameter(GLenum pname);

    ScriptValue getProgramParameter(WebGLProgram* program, GLenum pname);

    ScriptValue getTexParameter(GLenum target, GLenum pname);

    ScriptValue getUniform(WebGLProgram* program,
                           WebGLUniformLocation* location);

    ScriptValue getVertexAttrib(GLuint index, GLenum pname);

    void texParameterf(GLenum target, GLenum pname, GLfloat param);
    void texParameteri(GLenum target, GLenum pname, GLint param);

    void vertexAttrib1f(GLuint index, GLfloat x);
    void vertexAttrib2f(GLuint index, GLfloat x, GLfloat y);
    void vertexAttrib3f(GLuint index, GLfloat x, GLfloat y, GLfloat z);
    void vertexAttrib4f(GLuint index, GLfloat x, GLfloat y, GLfloat z,
                        GLfloat w);

    void vertexAttrib1fv(GLuint index, Float32List values);
    void vertexAttrib2fv(GLuint index, Float32List values);
    void vertexAttrib3fv(GLuint index, Float32List values);
    void vertexAttrib4fv(GLuint index, Float32List values);

    // Implement WebGL2RenderingContextBase

    /* Buffer objects */
    void copyBufferSubData(GLenum readTarget, GLenum writeTarget,
                           WebGLintptr readOffset, WebGLintptr writeOffset,
                           WebGLsizeiptr size);
    void getBufferSubData(GLenum target, WebGLintptr srcByteOffset,
                          ScriptArrayBufferView dstBuffer,
                          unsigned long long dstOffset = 0, GLuint length = 0);

    /* Programs and shaders */
    GLint getFragDataLocation(WebGLProgram* program, String* name);

    /* Uniforms */
    void uniform1ui(Optional<WebGLUniformLocation*> location, GLuint v0);
    void uniform2ui(Optional<WebGLUniformLocation*> location, GLuint v0,
                    GLuint v1);
    void uniform3ui(Optional<WebGLUniformLocation*> location, GLuint v0,
                    GLuint v1, GLuint v2);
    void uniform4ui(Optional<WebGLUniformLocation*> location, GLuint v0,
                    GLuint v1, GLuint v2, GLuint v3);

    void uniform1uiv(Optional<WebGLUniformLocation*> location, Uint32List data,
                     unsigned long long srcOffset = 0, GLuint srcLength = 0);
    void uniform2uiv(Optional<WebGLUniformLocation*> location, Uint32List data,
                     unsigned long long srcOffset = 0, GLuint srcLength = 0);
    void uniform3uiv(Optional<WebGLUniformLocation*> location, Uint32List data,
                     unsigned long long srcOffset = 0, GLuint srcLength = 0);
    void uniform4uiv(Optional<WebGLUniformLocation*> location, Uint32List data,
                     unsigned long long srcOffset = 0, GLuint srcLength = 0);

    void uniformMatrix3x2fv(Optional<WebGLUniformLocation*> location,
                            GLboolean transpose, Float32List data,
                            unsigned long long srcOffset = 0,
                            GLuint srcLength = 0);
    void uniformMatrix4x2fv(Optional<WebGLUniformLocation*> location,
                            GLboolean transpose, Float32List data,
                            unsigned long long srcOffset = 0,
                            GLuint srcLength = 0);

    void uniformMatrix2x3fv(Optional<WebGLUniformLocation*> location,
                            GLboolean transpose, Float32List data,
                            unsigned long long srcOffset = 0,
                            GLuint srcLength = 0);
    void uniformMatrix4x3fv(Optional<WebGLUniformLocation*> location,
                            GLboolean transpose, Float32List data,
                            unsigned long long srcOffset = 0,
                            GLuint srcLength = 0);

    void uniformMatrix2x4fv(Optional<WebGLUniformLocation*> location,
                            GLboolean transpose, Float32List data,
                            unsigned long long srcOffset = 0,
                            GLuint srcLength = 0);
    void uniformMatrix3x4fv(Optional<WebGLUniformLocation*> location,
                            GLboolean transpose, Float32List data,
                            unsigned long long srcOffset = 0,
                            GLuint srcLength = 0);

    /* Vertex attribs */
    void vertexAttribI4i(GLuint index, GLint x, GLint y, GLint z, GLint w);
    void vertexAttribI4iv(GLuint index, Int32List values);
    void vertexAttribI4ui(GLuint index, GLuint x, GLuint y, GLuint z, GLuint w);
    void vertexAttribI4uiv(GLuint index, Uint32List values);
    void vertexAttribIPointer(GLuint index, GLint size, GLenum type,
                              GLsizei stride, WebGLintptr offset);

    /* Query Objects */
    WebGLQuery* createQuery();
    void deleteQuery(Optional<WebGLQuery*> query);
    GLboolean isQuery(Optional<WebGLQuery*> query);
    void beginQuery(GLenum target, WebGLQuery* query);
    void endQuery(GLenum target);
    WebGLQuery* getQuery(GLenum target, GLenum pname);
    ScriptValue getQueryParameter(WebGLQuery* query, GLenum pname);

    /* Sampler Objects */
    WebGLSampler* createSampler();
    void deleteSampler(Optional<WebGLSampler*> sampler);
    GLboolean isSampler(Optional<WebGLSampler*> sampler);
    void bindSampler(GLuint unit, Optional<WebGLSampler*> sampler);
    void samplerParameteri(WebGLSampler* sampler, GLenum pname, GLint param);
    void samplerParameterf(WebGLSampler* sampler, GLenum pname, GLfloat param);
    ScriptValue getSamplerParameter(WebGLSampler* sampler, GLenum pname);

    /* Sync objects */
    Optional<WebGLSync*> fenceSync(GLenum condition, GLbitfield flags);
    GLboolean isSync(Optional<WebGLSync*> sync);
    void deleteSync(Optional<WebGLSync*> sync);
    GLenum clientWaitSync(WebGLSync* sync, GLbitfield flags, GLuint64 timeout);
    void waitSync(WebGLSync* sync, GLbitfield flags, GLint64 timeout);
    ScriptValue getSyncParameter(WebGLSync* sync, GLenum pname);

    /* Transform Feedback */
    WebGLTransformFeedback* createTransformFeedback();
    void deleteTransformFeedback(Optional<WebGLTransformFeedback*> tf);
    GLboolean isTransformFeedback(Optional<WebGLTransformFeedback*> tf);
    void bindTransformFeedback(GLenum target,
                               Optional<WebGLTransformFeedback*> tf);
    void beginTransformFeedback(GLenum primitiveMode);
    void endTransformFeedback();
    void pauseTransformFeedback();
    void resumeTransformFeedback();
    WebGLActiveInfo* getTransformFeedbackVarying(WebGLProgram* program,
                                                 GLuint index);
    void transformFeedbackVaryings(WebGLProgram* program,
                                   GCVector<String*> varyings,
                                   GLenum bufferMode);

    /* Uniform Buffer Objects and Transform Feedback Buffers */
    void bindBufferBase(GLenum target, GLuint index,
                        Optional<WebGLBuffer*> buffer);
    void bindBufferRange(GLenum target, GLuint index,
                         Optional<WebGLBuffer*> buffer, WebGLintptr offset,
                         WebGLsizeiptr size);
    ScriptValue getIndexedParameter(GLenum target, GLuint index);
    ScriptValue getActiveUniforms(WebGLProgram* program,
                                  GCAtomicVector<GLuint> uniformIndices,
                                  GLenum pname);
    Optional<GCAtomicVector<GLuint>> getUniformIndices(
        WebGLProgram* program, GCVector<String*> uniformNames);
    GLuint getUniformBlockIndex(WebGLProgram* program,
                                String* uniformBlockName);
    ScriptValue getActiveUniformBlockParameter(WebGLProgram* program,
                                               GLuint uniformBlockIndex,
                                               GLenum pname);
    String* getActiveUniformBlockName(WebGLProgram* program,
                                      GLuint uniformBlockIndex);
    void uniformBlockBinding(WebGLProgram* program, GLuint uniformBlockIndex,
                             GLuint uniformBlockBinding);

    /* Vertex Array Objects */
    WebGLVertexArrayObject* createVertexArray();
    void deleteVertexArray(Optional<WebGLVertexArrayObject*> vertexArray);
    GLboolean isVertexArray(Optional<WebGLVertexArrayObject*> vertexArray);
    void bindVertexArray(Optional<WebGLVertexArrayObject*> array);
    void drawRangeElements(GLenum mode, GLuint start, GLuint end, GLsizei count,
                           GLenum type, WebGLintptr offset);

    /* Framebuffer objects */
    void blitFramebuffer(GLint srcX0, GLint srcY0, GLint srcX1, GLint srcY1,
                         GLint dstX0, GLint dstY0, GLint dstX1, GLint dstY1,
                         GLbitfield mask, GLenum filter);
    void framebufferTextureLayer(GLenum target, GLenum attachment,
                                 Optional<WebGLTexture*> texture, GLint level,
                                 GLint layer);
    void invalidateFramebuffer(GLenum target,
                               GCAtomicVector<GLenum> attachments);
    void invalidateSubFramebuffer(GLenum target,
                                  GCAtomicVector<GLenum> attachments, GLint x,
                                  GLint y, GLsizei width, GLsizei height);
    void readBuffer(GLenum src);

    /* Renderbuffer objects */
    ScriptValue getInternalformatParameter(GLenum target, GLenum internalformat,
                                           GLenum pname);
    void renderbufferStorageMultisample(GLenum target, GLsizei samples,
                                        GLenum internalformat, GLsizei width,
                                        GLsizei height);

    /* Multiple Render Targets & Clear Buffers */
    void clearBufferfv(GLenum buffer, GLint drawbuffer, Float32List values,
                       unsigned long long srcOffset = 0);
    void clearBufferiv(GLenum buffer, GLint drawbuffer, Int32List values,
                       unsigned long long srcOffset = 0);
    void clearBufferuiv(GLenum buffer, GLint drawbuffer, Uint32List values,
                        unsigned long long srcOffset = 0);
    void clearBufferfi(GLenum buffer, GLint drawbuffer, GLfloat depth,
                       GLint stencil);

    // Implement WebGL2RenderingContextOverloads

    bool validateDrawCallBuffers() override;

    // WebGL1:
    using WebGLRenderingContext::bufferData;
    using WebGLRenderingContext::bufferSubData;

    // WebGL2:
    void bufferData(GLenum target, ScriptArrayBufferView srcData, GLenum usage,
                    unsigned long long srcOffset, GLuint length = 0);
    void bufferSubData(GLenum target, WebGLintptr dstByteOffset,
                       ScriptArrayBufferView srcData,
                       unsigned long long srcOffset, GLuint length = 0);

    // WebGL1 legacy entrypoints:
    void texImage2D(GLenum target, GLint level, GLint internalformat,
                    GLsizei width, GLsizei height, GLint border, GLenum format,
                    GLenum type, Optional<ScriptArrayBufferView> pixels);
    void texImage2D(GLenum target, GLint level, GLint internalformat,
                    GLenum format, GLenum type, TexImageSource source);

    void texSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset,
                       GLsizei width, GLsizei height, GLenum format,
                       GLenum type, Optional<ScriptArrayBufferView> pixels);
    void texSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset,
                       GLenum format, GLenum type, TexImageSource source);

    // WebGL2 entrypoints:
    void texStorage2D(GLenum target, GLsizei levels, GLenum internalformat,
                      GLsizei width, GLsizei height);
    void texStorage3D(GLenum target, GLsizei levels, GLenum internalformat,
                      GLsizei width, GLsizei height, GLsizei depth);

    void texImage2D(GLenum target, GLint level, GLint internalformat,
                    GLsizei width, GLsizei height, GLint border, GLenum format,
                    GLenum type, WebGLintptr pboOffset);
    void texImage2D(GLenum target, GLint level, GLint internalformat,
                    GLsizei width, GLsizei height, GLint border, GLenum format,
                    GLenum type, TexImageSource source);
    void texImage2D(GLenum target, GLint level, GLint internalformat,
                    GLsizei width, GLsizei height, GLint border, GLenum format,
                    GLenum type, ScriptArrayBufferView srcData,
                    unsigned long long srcOffset);

    void texImage3D(GLenum target, GLint level, GLint internalformat,
                    GLsizei width, GLsizei height, GLsizei depth, GLint border,
                    GLenum format, GLenum type, WebGLintptr pboOffset);
    void texImage3D(GLenum target, GLint level, GLint internalformat,
                    GLsizei width, GLsizei height, GLsizei depth, GLint border,
                    GLenum format, GLenum type, TexImageSource source);
    void texImage3D(GLenum target, GLint level, GLint internalformat,
                    GLsizei width, GLsizei height, GLsizei depth, GLint border,
                    GLenum format, GLenum type,
                    Optional<ScriptArrayBufferView> srcData);
    void texImage3D(GLenum target, GLint level, GLint internalformat,
                    GLsizei width, GLsizei height, GLsizei depth, GLint border,
                    GLenum format, GLenum type, ScriptArrayBufferView srcData,
                    unsigned long long srcOffset);

    void texSubImage3D(GLenum target, GLint level, GLint xoffset, GLint yoffset,
                       GLint zoffset, GLsizei width, GLsizei height,
                       GLsizei depth, GLenum format, GLenum type,
                       WebGLintptr pboOffset);
    void texSubImage3D(GLenum target, GLint level, GLint xoffset, GLint yoffset,
                       GLint zoffset, GLsizei width, GLsizei height,
                       GLsizei depth, GLenum format, GLenum type,
                       TexImageSource source);
    void texSubImage3D(GLenum target, GLint level, GLint xoffset, GLint yoffset,
                       GLint zoffset, GLsizei width, GLsizei height,
                       GLsizei depth, GLenum format, GLenum type,
                       Optional<ScriptArrayBufferView> srcData,
                       unsigned long long srcOffset);

    void texSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset,
                       GLsizei width, GLsizei height, GLenum format,
                       GLenum type, WebGLintptr pboOffset);
    void texSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset,
                       GLsizei width, GLsizei height, GLenum format,
                       GLenum type, TexImageSource source);
    void texSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset,
                       GLsizei width, GLsizei height, GLenum format,
                       GLenum type, ScriptArrayBufferView srcData,
                       unsigned long long srcOffset);

    void copyTexSubImage3D(GLenum target, GLint level, GLint xoffset,
                           GLint yoffset, GLint zoffset, GLint x, GLint y,
                           GLsizei width, GLsizei height);
    void compressedTexImage2D(GLenum target, GLint level, GLenum internalformat,
                              GLsizei width, GLsizei height, GLint border,
                              GLsizei imageSize, WebGLintptr offset);
    void compressedTexImage2D(GLenum target, GLint level, GLenum internalformat,
                              GLsizei width, GLsizei height, GLint border,
                              ScriptArrayBufferView srcData,
                              unsigned long long srcOffset = 0,
                              GLuint srcLengthOverride = 0);
    void compressedTexSubImage2D(GLenum target, GLint level, GLint xoffset,
                                 GLint yoffset, GLsizei width, GLsizei height,
                                 GLenum format, GLsizei imageSize,
                                 WebGLintptr offset);
    void compressedTexSubImage2D(GLenum target, GLint level, GLint xoffset,
                                 GLint yoffset, GLsizei width, GLsizei height,
                                 GLenum format, ScriptArrayBufferView srcData,
                                 unsigned long long srcOffset = 0,
                                 GLuint srcLengthOverride = 0);
    void compressedTexImage3D(GLenum target, GLint level, GLenum internalformat,
                              GLsizei width, GLsizei height, GLsizei depth,
                              GLint border, GLsizei imageSize,
                              WebGLintptr offset);
    void compressedTexImage3D(GLenum target, GLint level, GLenum internalformat,
                              GLsizei width, GLsizei height, GLsizei depth,
                              GLint border, ScriptArrayBufferView srcData,
                              unsigned long long srcOffset = 0,
                              GLuint srcLengthOverride = 0);
    void compressedTexSubImage3D(GLenum target, GLint level, GLint xoffset,
                                 GLint yoffset, GLint zoffset, GLsizei width,
                                 GLsizei height, GLsizei depth, GLenum format,
                                 GLsizei imageSize, WebGLintptr offset);
    void compressedTexSubImage3D(GLenum target, GLint level, GLint xoffset,
                                 GLint yoffset, GLint zoffset, GLsizei width,
                                 GLsizei height, GLsizei depth, GLenum format,
                                 ScriptArrayBufferView srcData,
                                 unsigned long long srcOffset = 0,
                                 GLuint srcLengthOverride = 0);
    void uniform1fv(Optional<WebGLUniformLocation*> location, Float32List data,
                    unsigned long long srcOffset = 0, GLuint srcLength = 0);
    void uniform2fv(Optional<WebGLUniformLocation*> location, Float32List data,
                    unsigned long long srcOffset = 0, GLuint srcLength = 0);
    void uniform3fv(Optional<WebGLUniformLocation*> location, Float32List data,
                    unsigned long long srcOffset = 0, GLuint srcLength = 0);
    void uniform4fv(Optional<WebGLUniformLocation*> location, Float32List data,
                    unsigned long long srcOffset = 0, GLuint srcLength = 0);

    void uniform1iv(Optional<WebGLUniformLocation*> location, Int32List data,
                    unsigned long long srcOffset = 0, GLuint srcLength = 0);
    void uniform2iv(Optional<WebGLUniformLocation*> location, Int32List data,
                    unsigned long long srcOffset = 0, GLuint srcLength = 0);
    void uniform3iv(Optional<WebGLUniformLocation*> location, Int32List data,
                    unsigned long long srcOffset = 0, GLuint srcLength = 0);
    void uniform4iv(Optional<WebGLUniformLocation*> location, Int32List data,
                    unsigned long long srcOffset = 0, GLuint srcLength = 0);

    void uniformMatrix2fv(Optional<WebGLUniformLocation*> location,
                          GLboolean transpose, Float32List data,
                          unsigned long long srcOffset = 0,
                          GLuint srcLength = 0);
    void uniformMatrix3fv(Optional<WebGLUniformLocation*> location,
                          GLboolean transpose, Float32List data,
                          unsigned long long srcOffset = 0,
                          GLuint srcLength = 0);
    void uniformMatrix4fv(Optional<WebGLUniformLocation*> location,
                          GLboolean transpose, Float32List data,
                          unsigned long long srcOffset = 0,
                          GLuint srcLength = 0);

    /* Reading back pixels */
    // WebGL1:
    void readPixels(GLint x, GLint y, GLsizei width, GLsizei height,
                    GLenum format, GLenum type,
                    Optional<ScriptArrayBufferView> dstData);
    // WebGL2:
    void readPixels(GLint x, GLint y, GLsizei width, GLsizei height,
                    GLenum format, GLenum type, WebGLintptr offset);
    void readPixels(GLint x, GLint y, GLsizei width, GLsizei height,
                    GLenum format, GLenum type, ScriptArrayBufferView dstData,
                    unsigned long long dstOffset);

protected:
    Optional<ScriptValue> getParameterImpl(GLenum pname);

    Optional<ScriptValue> getUniformImpl(WebGLProgram* program,
                                         WebGLUniformLocation* location,
                                         GLenum type);

    void implementUniformNuiv(
        size_t n, void (GL::*uniformNuiv)(GLint, GLsizei, const GLuint*),
        Optional<WebGLUniformLocation*> location, Uint32List data,
        unsigned long long srcOffset, GLuint srcLength);

private:
    bool canReportSignaled(WebGLSync* sync);
    bool checkInternalFormat(GLint internalFormat, GLenum format,
                             GLenum type) override;
    bool isSrcDataValid(ScriptArrayBufferView srcData, GLenum type) override;
    size_t getBytesPerPixel(GLenum format, GLenum type) override;
    int webGLVersion() const override
    {
        return 2;
    }
    void adjustShaderSourceForDriver(std::string& source) override;
    Optional<WebGLFramebuffer*> getBoundFramebuffer(GLenum target) override;
    bool isTransformFeedbackActiveUnpaused() override;
    bool validateTransformFeedbackDraw(GLenum mode, GLsizei count,
                                       GLsizei instanceCount) override;
    // A sampler object bound to the unit supersedes the texture's state.
    GLenum samplerMinFilter(GLuint unit,
                            const WebGLTexture* texture) const override;
    bool samplerMatchesTexture(GLuint unit, GLenum type,
                               const WebGLTexture* texture) const override;
    bool isIncompleteForWebGL2(GLuint unit,
                               const WebGLTexture* texture) override;

    // INVALID_VALUE, and false, unless drawbuffer names a buffer of
    // `buffer` and `length` values from srcOffset hold what the driver reads.
    bool validateClearBuffer(GLenum buffer, GLint drawbuffer, size_t length,
                             unsigned long long srcOffset);
    bool checkUnpackFromBuffer();
    bool sliceCompressedTexData(ScriptArrayBufferView srcData,
                                unsigned long long srcOffset,
                                GLuint srcLengthOverride, const uint8_t*& data,
                                size_t& byteLength);

    GLenum m_currentVertexAttribType = GL_FLOAT;
    GLenum m_defaultReadBuffer = 0x405; /* GL_BACK */
    Optional<WebGLFramebuffer*> m_readFramebuffer;
    Optional<WebGLFramebuffer*> m_drawFramebuffer;
    bool isReadBufferNone();

    GCVector<IndexedBufferBinding*> m_uniformBufferBindings;
    // The default transform feedback object's.
    GCVector<IndexedBufferBinding*> m_transformFeedbackBufferBindings;
    GLenum m_transformFeedbackPrimitiveMode = 0;
    uint64_t m_transformFeedbackRecordedVertices = 0;
    // The bound transform feedback object's indexed buffer bindings; the
    // context holds the default object's (OpenGL ES 3.0.6 §2.15.1).
    GCVector<IndexedBufferBinding*>& transformFeedbackBufferBindings()
    {
        return m_boundTransformFeedback
                   ? m_boundTransformFeedback->bufferBindings()
                   : m_transformFeedbackBufferBindings;
    }
    WebGLQuery* m_activeQueryAnySamplesPassed = nullptr;
    WebGLQuery* m_activeQueryAnySamplesPassedConservative = nullptr;
    WebGLQuery* m_activeQueryTransformFeedbackPrimitivesWritten = nullptr;
    GCVector<WebGLSampler*> m_samplerBindings;
    // A null entry represents the default transform feedback object.
    GCVector<WebGLTransformFeedback*> m_activeTransformFeedbacks;
    bool validateBufferAccess(GLenum target, BufferAccess access) override;
    bool hasNonFeedbackBinding(const WebGLBuffer* buffer);
    WebGLTransformFeedback* m_boundTransformFeedback = nullptr;
    void samplerParameteriImpl(WebGLSampler* sampler, GLenum pname,
                               GLint param);
};

} // namespace Starfish

#endif // defined(STARFISH_ENABLE_CANVAS) && defined(STARFISH_ENABLE_WEBGL)

#endif // __StarfishWebGL2RenderingContext__
