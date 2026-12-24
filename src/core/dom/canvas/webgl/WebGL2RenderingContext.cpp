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

#if defined(STARFISH_ENABLE_CANVAS) && defined(STARFISH_ENABLE_WEBGL)

#include "StarfishConfig.h"
#include "core/dom/canvas/webgl/WebGL2RenderingContext.h"
#include "binding/generated/ArrayBufferOrSharedArrayBufferOrArrayBufferViewUnion.h"
#include "binding/generated/Float32ArrayOrSequenceOfGLfloatUnion.h"
#include "binding/generated/ImageBitmapOrImageDataOrHTMLImageElementOrHTMLCanvasElementOrHTMLVideoElementOrOffscreenCanvasUnion.h"
#include "binding/generated/Int32ArrayOrSequenceOfGLintUnion.h"
#include "binding/generated/Uint32ArrayOrSequenceOfGLuintUnion.h"
#include "core/dom/ExecutionContext.h"
#include "core/dom/canvas/webgl/WebGLActiveInfo.h"
#include "core/dom/canvas/webgl/WebGLBuffer.h"
#include "core/dom/canvas/webgl/WebGLFramebuffer.h"
#include "core/dom/canvas/webgl/WebGLProgram.h"
#include "core/dom/canvas/webgl/WebGLShader.h"
#include "core/dom/canvas/webgl/WebGLTexture.h"
#include "core/dom/canvas/webgl/WebGLRenderingContextState.h"
#include "core/dom/canvas/webgl/WebGLUniformLocation.h"
#include "core/dom/canvas/HTMLCanvasElement.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/page/WebBase.h"
#include "core/page/Window.h"
#include "core/util/debug/Trace.h"
#include "platform/canvas/gl/GL.h"
#include "platform/canvas/gl/IncludeGL.h"
#include <EscargotPublic.h>

/* WebGL-specific enums */
static constexpr GLenum kMAX_CLIENT_WAIT_TIMEOUT_WEBGL = 0x9247;
static constexpr GLenum kCOMPRESSED_RGB_ETC1_WEBGL = 0x8D64;

/* WebGL constants */
static constexpr GLint64 kMaxClientWaitTimeoutWebgl = 0;
static constexpr GLsizei kMaximumSupportedStride = 255;
static constexpr char kShadingLanguageVersion[] = "WebGL GLSL ES 3.00";
static constexpr char kVersion[] = "WebGL 2.0";

namespace Starfish {

WebGLQuery::WebGLQuery(ScriptBindingInstance* instance,
                       WebGLRenderingContext* context, GLuint object)
    : WebGLObject(instance, context, object)
{
}

WebGLSampler::WebGLSampler(ScriptBindingInstance* instance,
                           WebGLRenderingContext* context, GLuint object)
    : WebGLObject(instance, context, object)
    , m_minFilter(GL_NEAREST_MIPMAP_LINEAR)
    , m_magFilterIsNearest(false)
    , m_comparesDepth(false)
{
}

WebGLSync::WebGLSync(ScriptBindingInstance* instance,
                     WebGLRenderingContext* context, GLsync object)
    : WebGLObject(instance, context, /* dummy */ 0)
    , m_glObject(object)
{
}

WebGLTransformFeedback::WebGLTransformFeedback(ScriptBindingInstance* instance,
                                               WebGLRenderingContext* context,
                                               GLuint object)
    : WebGLObject(instance, context, object)
{
}

WebGLVertexArrayObject::WebGLVertexArrayObject(ScriptBindingInstance* instance,
                                               WebGLRenderingContext* context,
                                               GLuint object)
    : WebGLObject(instance, context, object)
{
}

WebGL2RenderingContext::WebGL2RenderingContext(HTMLCanvasElement* canvasElement)
    : WebGLRenderingContext(canvasElement)
{
}

WebGL2RenderingContext::WebGL2RenderingContext(OffscreenCanvas* offscreenCanvas)
    : WebGLRenderingContext(offscreenCanvas)
{
}

WebGL2RenderingContext::~WebGL2RenderingContext()
{
}

ScriptBindingInstance* WebGL2RenderingContext::scriptBindingInstance()
{
    return executionContext()->scriptBindingInstance();
}

// WebGLRenderingContextBase

#define ENTER_CONTEXT_SCOPE_IMPL(bailoutValue, ...) \
    GLContextScope contextScope_(m_context);        \
    if (contextScope_.hasError()) {                 \
        TRACE(WEBGL,                                \
              "\033[33m"                            \
              "GL Context error detected."          \
              "\033[0m");                           \
        return bailoutValue;                        \
    }

#if defined(NDEBUG) and !defined(ENABLE_TRACE)
#define ENTER_CONTEXT_SCOPE(bailoutValue, ...) \
    ENTER_CONTEXT_SCOPE_IMPL(bailoutValue);
#else
#define ENTER_CONTEXT_SCOPE(bailoutValue, ...)       \
    ENTER_CONTEXT_SCOPE_IMPL(bailoutValue);          \
    auto onScopeLeave = OnScopeLeave::create([&]() { \
        if (hasNewGLError()) {                       \
            TRACE(WEBGL,                             \
                  "\033[33m"                         \
                  "GL error detected."               \
                  "\033[0m");                        \
        }                                            \
    });
#endif

void WebGL2RenderingContext::clear(uint32_t mask)
{
    if (mask & GL_COLOR_BUFFER_BIT) {
        Optional<WebGLFramebuffer*> maybeFb =
            getBoundFramebuffer(GL_DRAW_FRAMEBUFFER);
        if (maybeFb.hasValue() && maybeFb.value()) {
            WebGLFramebuffer* fb = maybeFb.value();
            const GLenum* drawBuffers = fb->drawBuffers();
            size_t count = fb->drawBufferCount();
            if (count == 0) {
                count = 1;
            }
            for (size_t i = 0; i < count; ++i) {
                GLenum b = drawBuffers[i];
                if (b >= GL_COLOR_ATTACHMENT0 &&
                    b < GL_COLOR_ATTACHMENT0 + 16) {
                    size_t idx = b - GL_COLOR_ATTACHMENT0;
                    GLenum fmt = fb->getColorAttachmentFormat(idx);
                    if (WebGLFramebuffer::isIntegerInternalFormat(fmt)) {
                        setGLError(GL_INVALID_OPERATION,
                                   "clear(COLOR_BUFFER_BIT) not allowed on "
                                   "integer color buffers.");
                        return;
                    }
                }
            }
        }
    }

    WebGLRenderingContext::clear(mask);
}

void WebGL2RenderingContext::onResize()
{
    WebGLRenderingContext::onResize();

    // The new default framebuffer starts with GL's initial read buffer, but a
    // NONE the page set on the default framebuffer must stay (the draw buffer
    // is WebGLRenderingContext::onResize()'s).
    GLContextScope contextScope(m_context);
    if (!contextScope.hasError() && !m_readFramebuffer &&
        m_defaultReadBuffer == GL_NONE) {
        gl()->readBuffer(GL_NONE);
    }
}

bool WebGL2RenderingContext::isDefaultFramebufferBound()
{
    return !m_drawFramebuffer.hasValue() ||
           m_drawFramebuffer.value() == nullptr;
}

void WebGL2RenderingContext::bindBuffer(GLenum target,
                                        Optional<WebGLBuffer*> buffer)
{
    ENTER_CONTEXT_SCOPE();

    if (target != GL_ARRAY_BUFFER && target != GL_COPY_READ_BUFFER &&
        target != GL_COPY_WRITE_BUFFER && target != GL_ELEMENT_ARRAY_BUFFER &&
        target != GL_PIXEL_PACK_BUFFER && target != GL_PIXEL_UNPACK_BUFFER &&
        target != GL_TRANSFORM_FEEDBACK_BUFFER && target != GL_UNIFORM_BUFFER) {
        setGLError(GL_INVALID_ENUM);
        return;
    }

    if (buffer.hasValue()) {
        WebGLBuffer* value = buffer.value();

        if (!isFromCurrentContext(value)) {
            setGLError(GL_INVALID_OPERATION);
            return;
        }

        if (value->isDeleted()) {
            setGLError(GL_INVALID_OPERATION);
            return;
        }

        if (value->target() != GL_NONE &&
            ((value->target() == GL_ELEMENT_ARRAY_BUFFER &&
              target != GL_ELEMENT_ARRAY_BUFFER &&
              target != GL_COPY_READ_BUFFER &&
              target != GL_COPY_WRITE_BUFFER) ||
             (value->target() != GL_ELEMENT_ARRAY_BUFFER &&
              target == GL_ELEMENT_ARRAY_BUFFER))) {
            setGLError(GL_INVALID_OPERATION);
            return;
        }

        gl()->bindBuffer(target, value->glObject());
        if (hasNewGLError()) {
            return;
        }
        getState()->setBoundBuffer(target, value);

        value->setTargetOnce(target);
    } else {
        gl()->bindBuffer(target, 0);
        if (hasNewGLError()) {
            return;
        }
        getState()->setBoundBuffer(target, nullptr);
    }
}

void WebGL2RenderingContext::deleteBuffer(Optional<WebGLBuffer*> maybe)
{
    // Deleting a deleted buffer has no effect (WebGL 1.0 §5.14.5); the
    // bindings of a transform feedback object that is not bound keep it
    // (OpenGL ES 3.0.6 Appendix D.1.2).
    if (maybe.hasValue() && !maybe.value()->isDeleted()) {
        WebGLBuffer* buffer = maybe.value();
        for (size_t i = 0; i < m_uniformBufferBindings.size(); ++i) {
            if (m_uniformBufferBindings[i] &&
                m_uniformBufferBindings[i]->buffer == buffer) {
                m_uniformBufferBindings[i] = nullptr;
            }
        }
        GCVector<IndexedBufferBinding*>& bindings =
            transformFeedbackBufferBindings();
        for (size_t i = 0; i < bindings.size(); ++i) {
            if (bindings[i] && bindings[i]->buffer == buffer) {
                bindings[i] = nullptr;
            }
        }
    }
    WebGLRenderingContext::deleteBuffer(maybe);
}

void WebGL2RenderingContext::bindFramebuffer(
    GLenum target, Optional<WebGLFramebuffer*> maybeFramebuffer)
{
    ENTER_CONTEXT_SCOPE();

    if (target != GL_FRAMEBUFFER && target != GL_READ_FRAMEBUFFER &&
        target != GL_DRAW_FRAMEBUFFER) {
        setGLError(GL_INVALID_ENUM);
        return;
    }

    if (maybeFramebuffer.hasValue()) {
        WebGLFramebuffer* frameBuffer = maybeFramebuffer.value();

        if (!isFromCurrentContext(frameBuffer)) {
            setGLError(GL_INVALID_OPERATION);
            return;
        }

        if (frameBuffer->isDeleted()) {
            setGLError(GL_INVALID_OPERATION);
            return;
        }

        gl()->bindFramebuffer(target, frameBuffer->glObject());
        // The shared state is the draw framebuffer, which draws and
        // compositing render into; binding READ_FRAMEBUFFER alone must leave
        // it as is (OpenGL ES 3.0 §4.4.1).
        if (target != GL_READ_FRAMEBUFFER) {
            getState()->setWebGLFramebuffer(frameBuffer);
        }

        if (target == GL_FRAMEBUFFER) {
            m_readFramebuffer = maybeFramebuffer;
            m_drawFramebuffer = maybeFramebuffer;
        } else if (target == GL_READ_FRAMEBUFFER) {
            m_readFramebuffer = maybeFramebuffer;
        } else if (target == GL_DRAW_FRAMEBUFFER) {
            m_drawFramebuffer = maybeFramebuffer;
        }

        if (target == GL_FRAMEBUFFER || target == GL_DRAW_FRAMEBUFFER) {
            gl()->drawBuffers(frameBuffer->drawBufferCount(),
                              frameBuffer->drawBuffers());
        }
        if (target == GL_FRAMEBUFFER || target == GL_READ_FRAMEBUFFER) {
            gl()->readBuffer(frameBuffer->readBuffer());
        }
    } else {
        gl()->bindFramebuffer(target, m_framebufferTexture->fbo());
        if (target != GL_READ_FRAMEBUFFER) {
            getState()->setWebGLFramebuffer(nullptr);
        }

        if (target == GL_FRAMEBUFFER) {
            m_readFramebuffer = maybeFramebuffer;
            m_drawFramebuffer = maybeFramebuffer;
        } else if (target == GL_READ_FRAMEBUFFER) {
            m_readFramebuffer = maybeFramebuffer;
        } else if (target == GL_DRAW_FRAMEBUFFER) {
            m_drawFramebuffer = maybeFramebuffer;
        }

        if (target == GL_FRAMEBUFFER || target == GL_DRAW_FRAMEBUFFER) {
            const GLenum drawBuffer =
                m_defaultDrawBuffer == GL_BACK ? GL_COLOR_ATTACHMENT0 : GL_NONE;
            gl()->drawBuffers(1, &drawBuffer);
        }
        if (target == GL_FRAMEBUFFER || target == GL_READ_FRAMEBUFFER) {
            gl()->readBuffer(m_defaultReadBuffer == GL_BACK
                                 ? GL_COLOR_ATTACHMENT0
                                 : GL_NONE);
        }
    }
}

void WebGL2RenderingContext::bindTexture(GLenum target,
                                         Optional<WebGLTexture*> maybeTexture)
{
    if (target != GL_TEXTURE_2D && target != GL_TEXTURE_3D &&
        target != GL_TEXTURE_2D_ARRAY && target != GL_TEXTURE_CUBE_MAP) {
        setGLError(GL_INVALID_ENUM);
        return;
    }

    WebGLRenderingContext::bindTexture(target, maybeTexture);
}

ScriptValue WebGL2RenderingContext::getBufferParameter(GLenum target,
                                                       GLenum pname)
{
    ENTER_CONTEXT_SCOPE(scriptNull());

    if (target != GL_ARRAY_BUFFER && target != GL_COPY_READ_BUFFER &&
        target != GL_COPY_WRITE_BUFFER && target != GL_ELEMENT_ARRAY_BUFFER &&
        target != GL_PIXEL_PACK_BUFFER && target != GL_PIXEL_UNPACK_BUFFER &&
        target != GL_TRANSFORM_FEEDBACK_BUFFER && target != GL_UNIFORM_BUFFER) {
        setGLError(GL_INVALID_ENUM);
        return scriptNull();
    }

    switch (pname) {
    // GLsizeiptr
    case GL_BUFFER_SIZE: {
        GLint64 value;
        gl()->getBufferParameteri64v(target, pname, &value);
        if (hasNewGLError()) {
            return scriptNull();
        }
        return createScriptValue(static_cast<WebGLsizeiptr>(value));
    }
    // GLenum
    case GL_BUFFER_USAGE: {
        GLint value;
        gl()->getBufferParameteriv(target, pname, &value);
        if (hasNewGLError()) {
            return scriptNull();
        }
        return createScriptValue(static_cast<GLenum>(value));
    }
    default:
        break;
    }
    setGLError(GL_INVALID_ENUM);
    return scriptNull();
}

Optional<ScriptValue> WebGL2RenderingContext::getParameterImpl(GLenum pname)
{
    ENTER_CONTEXT_SCOPE(Optional<ScriptValue>());

    switch (pname) {
    // DOMString
    case GL_SHADING_LANGUAGE_VERSION:
        return createScriptValue(
            createScriptASCIIString(kShadingLanguageVersion));
    case GL_VERSION:
        return createScriptValue(createScriptASCIIString(kVersion));
    // GLboolean
    case GL_RASTERIZER_DISCARD:
    case GL_TRANSFORM_FEEDBACK_ACTIVE:
    case GL_TRANSFORM_FEEDBACK_PAUSED: {
        std::vector<GLboolean> values(1);
        gl()->getBooleanv(pname, &values[0]);
        return createScriptValue(static_cast<bool>(values[0]));
    }
    case GL_MIN_PROGRAM_TEXEL_OFFSET:
        return createScriptValue(-8);
    case GL_MAX_PROGRAM_TEXEL_OFFSET:
        return createScriptValue(7);
    // GLfloat
    case GL_MAX_TEXTURE_LOD_BIAS: {
        std::vector<GLfloat> values(1);
        gl()->getFloatv(pname, &values[0]);
        return createScriptValue(values[0]);
    }
    // GLint
    case GL_MAX_3D_TEXTURE_SIZE:
    case GL_MAX_ARRAY_TEXTURE_LAYERS:
    case GL_MAX_COLOR_ATTACHMENTS:
    case GL_MAX_COMBINED_UNIFORM_BLOCKS:
    case GL_MAX_DRAW_BUFFERS:
    case GL_MAX_ELEMENTS_INDICES:
    case GL_MAX_ELEMENTS_VERTICES:
    case GL_MAX_FRAGMENT_INPUT_COMPONENTS:
    case GL_MAX_FRAGMENT_UNIFORM_BLOCKS:
    case GL_MAX_FRAGMENT_UNIFORM_COMPONENTS:
    case GL_MAX_SAMPLES:
    case GL_MAX_TRANSFORM_FEEDBACK_INTERLEAVED_COMPONENTS:
    case GL_MAX_TRANSFORM_FEEDBACK_SEPARATE_ATTRIBS:
    case GL_MAX_TRANSFORM_FEEDBACK_SEPARATE_COMPONENTS:
    case GL_MAX_UNIFORM_BUFFER_BINDINGS:
    case GL_MAX_VARYING_COMPONENTS:
    case GL_MAX_VERTEX_OUTPUT_COMPONENTS:
    case GL_MAX_VERTEX_UNIFORM_BLOCKS:
    case GL_MAX_VERTEX_UNIFORM_COMPONENTS:
    case GL_PACK_ROW_LENGTH:
    case GL_PACK_SKIP_PIXELS:
    case GL_PACK_SKIP_ROWS:
    case GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT:
    case GL_UNPACK_IMAGE_HEIGHT:
    case GL_FRAGMENT_SHADER_DERIVATIVE_HINT:
    case GL_UNPACK_ROW_LENGTH:
    case GL_UNPACK_SKIP_IMAGES:
    case GL_UNPACK_SKIP_PIXELS:
    case GL_UNPACK_SKIP_ROWS: {
        std::vector<GLint> values(1);
        gl()->getIntegerv(pname, &values[0]);
        return createScriptValue(values[0]);
    }
    case GL_READ_BUFFER: {
        if (!m_readFramebuffer) {
            return createScriptValue(
                static_cast<uint32_t>(m_defaultReadBuffer));
        }
        return createScriptValue(
            static_cast<uint32_t>(m_readFramebuffer.value()->readBuffer()));
    }
    // GLint64
    case kMAX_CLIENT_WAIT_TIMEOUT_WEBGL:
        return createScriptValue(kMaxClientWaitTimeoutWebgl);
    case GL_MAX_COMBINED_FRAGMENT_UNIFORM_COMPONENTS:
    case GL_MAX_COMBINED_VERTEX_UNIFORM_COMPONENTS:
    case GL_MAX_ELEMENT_INDEX:
    case GL_MAX_SERVER_WAIT_TIMEOUT:
    case GL_MAX_UNIFORM_BLOCK_SIZE: {
        std::vector<GLint64> values(1);
        gl()->getInteger64v(pname, &values[0]);
        return createScriptValue(values[0]);
    }
    // WebGLVertexArrayObject
    case GL_VERTEX_ARRAY_BINDING: {
        GLint value = -1;
        gl()->getIntegerv(pname, &value);
        if (value == 0) {
            return scriptNull();
        }

        Optional<WebGLVertexArrayObject*> maybe =
            getState()->webGLVertexArrayObject();

        if (!maybe.hasValue() || maybe.value()->isDeleted()) {
            return scriptNull();
        }

        STARFISH_ASSERT(static_cast<GLint>(maybe.value()->glObject()) == value);
        return maybe.value()->scriptValue();
    }
    // WebGLTexture
    case GL_TEXTURE_BINDING_3D:
    case GL_TEXTURE_BINDING_2D_ARRAY: {
        GLint value = 0;
        gl()->getIntegerv(pname, &value);
        if (value == 0) {
            return scriptNull();
        }
        WebGLTexture* texture = getBoundTextureObject(
            pname == GL_TEXTURE_BINDING_3D ? GL_TEXTURE_3D
                                           : GL_TEXTURE_2D_ARRAY);
        if (texture == nullptr || texture->isDeleted() ||
            static_cast<GLint>(texture->glObject()) != value) {
            return scriptNull();
        }
        return texture->scriptValue();
    }
    // WebGLBuffer
    case GL_COPY_READ_BUFFER_BINDING:
    case GL_COPY_WRITE_BUFFER_BINDING:
    case GL_PIXEL_PACK_BUFFER_BINDING:
    case GL_PIXEL_UNPACK_BUFFER_BINDING:
    case GL_TRANSFORM_FEEDBACK_BUFFER_BINDING:
    case GL_UNIFORM_BUFFER_BINDING: {
        GLenum target;
        switch (pname) {
        case GL_COPY_READ_BUFFER_BINDING:
            target = GL_COPY_READ_BUFFER;
            break;
        case GL_COPY_WRITE_BUFFER_BINDING:
            target = GL_COPY_WRITE_BUFFER;
            break;
        case GL_PIXEL_PACK_BUFFER_BINDING:
            target = GL_PIXEL_PACK_BUFFER;
            break;
        case GL_PIXEL_UNPACK_BUFFER_BINDING:
            target = GL_PIXEL_UNPACK_BUFFER;
            break;
        case GL_TRANSFORM_FEEDBACK_BUFFER_BINDING:
            target = GL_TRANSFORM_FEEDBACK_BUFFER;
            break;
        case GL_UNIFORM_BUFFER_BINDING:
            target = GL_UNIFORM_BUFFER;
            break;
        default:
            target = GL_UNIFORM_BUFFER;
            break;
        }
        WebGLBuffer* buffer =
            getState()->getBoundBuffer(target).valueOr(nullptr);
        if (buffer && !buffer->isDeleted()) {
            return buffer->scriptValue();
        }
        return scriptNull();
    }
    case GL_READ_FRAMEBUFFER_BINDING: {
        if (!m_readFramebuffer.hasValue() ||
            m_readFramebuffer.value()->isDeleted()) {
            return scriptNull();
        }
        return m_readFramebuffer.value()->scriptValue();
    }
    case GL_DRAW_FRAMEBUFFER_BINDING: {
        if (!m_drawFramebuffer.hasValue() ||
            m_drawFramebuffer.value()->isDeleted()) {
            return scriptNull();
        }
        return m_drawFramebuffer.value()->scriptValue();
    }
    case GL_SAMPLER_BINDING: {
        GLenum activeUnit = activeTextureUnit();
        if (activeUnit >= GL_TEXTURE0) {
            size_t unit = activeUnit - GL_TEXTURE0;
            if (unit < m_samplerBindings.size() && m_samplerBindings[unit] &&
                !m_samplerBindings[unit]->isDeleted()) {
                return m_samplerBindings[unit]->scriptValue();
            }
        }
        return scriptNull();
    }
    case GL_TRANSFORM_FEEDBACK_BINDING: {
        if (m_boundTransformFeedback &&
            !m_boundTransformFeedback->isDeleted()) {
            return m_boundTransformFeedback->scriptValue();
        }
        return scriptNull();
    }
    default:
        break;
    }
    return Optional<ScriptValue>();
}

ScriptValue WebGL2RenderingContext::getParameter(GLenum pname)
{
    Optional<ScriptValue> parameter = getParameterImpl(pname);
    if (parameter.hasValue()) {
        return parameter.value();
    }
    return WebGLRenderingContext::getParameter(pname);
}

ScriptValue WebGL2RenderingContext::getProgramParameter(WebGLProgram* program,
                                                        GLenum pname)
{
    ENTER_CONTEXT_SCOPE(scriptNull());

    if (!validateProgramOrShader(program)) {
        return scriptNull();
    }

    switch (pname) {
    case GL_DELETE_STATUS:
    case GL_LINK_STATUS:
    case GL_VALIDATE_STATUS:
    case GL_ATTACHED_SHADERS:
    case GL_ACTIVE_ATTRIBUTES:
    case GL_ACTIVE_UNIFORMS:
    case GL_ACTIVE_UNIFORM_BLOCKS:
    case GL_TRANSFORM_FEEDBACK_BUFFER_MODE:
    case GL_TRANSFORM_FEEDBACK_VARYINGS:
        break;
    default:
        setGLError(GL_INVALID_ENUM);
        return scriptNull();
    }

    GLint params = 0;
    gl()->getProgramiv(program->glObject(), pname, &params);

    if (hasNewGLError()) {
        return scriptNull();
    }

    switch (pname) {
    // GLboolean
    case GL_DELETE_STATUS:
        // GL learns of the deletion only once the program stops being current.
        return createScriptValue(program->isDeleted());
    case GL_LINK_STATUS:
        if (program->linkFailed()) {
            return createScriptValue(false);
        }
        return createScriptValue(static_cast<bool>(params));
    case GL_VALIDATE_STATUS:
        return createScriptValue(static_cast<bool>(params));
    // GLint
    case GL_ACTIVE_ATTRIBUTES:
    case GL_ACTIVE_UNIFORMS:
    case GL_ATTACHED_SHADERS:
    case GL_ACTIVE_UNIFORM_BLOCKS:
    case GL_TRANSFORM_FEEDBACK_VARYINGS:
        return createScriptValue(params);
    case GL_TRANSFORM_FEEDBACK_BUFFER_MODE:
        return createScriptValue(static_cast<GLenum>(params));
    default:
        break;
    }
    setGLError(GL_INVALID_ENUM);
    return scriptNull();
}

ScriptValue WebGL2RenderingContext::getTexParameter(GLenum target, GLenum pname)
{
    ENTER_CONTEXT_SCOPE(scriptNull());

    if (target != GL_TEXTURE_2D && target != GL_TEXTURE_3D &&
        target != GL_TEXTURE_2D_ARRAY && target != GL_TEXTURE_CUBE_MAP) {
        setGLError(GL_INVALID_ENUM);
        return scriptNull();
    }

    if (!hasBoundTexture(target)) {
        setGLError(GL_INVALID_OPERATION);
        return scriptNull();
    }

    if (pname == GL_TEXTURE_MAX_ANISOTROPY_EXT &&
        isExtensionEnabled("EXT_texture_filter_anisotropic")) {
        GLfloat params = 0;
        gl()->getTexParameterfv(target, pname, &params);
        if (hasNewGLError()) {
            return scriptNull();
        }
        return createScriptValue(params);
    }

    switch (pname) {
    // GLboolean
    case GL_TEXTURE_IMMUTABLE_FORMAT: {
        WebGLTexture* texture = getBoundTextureObject(target);
        if (texture) {
            return createScriptValue(texture->isImmutable());
        }
        GLint params = 0;
        gl()->getTexParameteriv(target, pname, &params);
        if (hasNewGLError()) {
            return scriptNull();
        }
        return createScriptValue(static_cast<bool>(params));
    }
    // GLenum
    case GL_TEXTURE_COMPARE_FUNC:
    case GL_TEXTURE_COMPARE_MODE:
    case GL_TEXTURE_MAG_FILTER:
    case GL_TEXTURE_MIN_FILTER:
    case GL_TEXTURE_WRAP_R:
    case GL_TEXTURE_WRAP_S:
    case GL_TEXTURE_WRAP_T: {
        GLint params = 0;
        gl()->getTexParameteriv(target, pname, &params);
        if (hasNewGLError()) {
            return scriptNull();
        }
        return createScriptValue(static_cast<GLenum>(params));
    }
    // GLfloat
    case GL_TEXTURE_MAX_LOD:
    case GL_TEXTURE_MIN_LOD: {
        GLfloat params = 0;
        gl()->getTexParameterfv(target, pname, &params);
        if (hasNewGLError()) {
            return scriptNull();
        }
        return createScriptValue(params);
    }
    // GLint
    case GL_TEXTURE_BASE_LEVEL:
    case GL_TEXTURE_MAX_LEVEL: {
        GLint params = 0;
        gl()->getTexParameteriv(target, pname, &params);
        if (hasNewGLError()) {
            return scriptNull();
        }
        return createScriptValue(params);
    }
    // GLuint
    case GL_TEXTURE_IMMUTABLE_LEVELS: {
        GLint params = 0;
        gl()->getTexParameteriv(target, pname, &params);
        if (hasNewGLError()) {
            return scriptNull();
        }
        return createScriptValue(static_cast<GLuint>(params));
    }
    default:
        break;
    }
    setGLError(GL_INVALID_ENUM);
    return scriptNull();
}

Optional<ScriptValue> WebGL2RenderingContext::getUniformImpl(
    WebGLProgram* program, WebGLUniformLocation* location, GLenum type)
{
    ENTER_CONTEXT_SCOPE(Optional<ScriptValue>());

    switch (type) {
    case GL_UNSIGNED_INT: {
        GLuint value;
        gl()->getUniformuiv(program->glObject(), location->location(), &value);
        return createScriptValue(value);
    }
    case GL_UNSIGNED_INT_VEC2: {
        std::vector<GLuint> values(2);
        gl()->getUniformuiv(program->glObject(), location->location(),
                            &values[0]);
        return createScriptValue(
            createTypedArray<Escargot::Uint32ArrayObjectRef>(
                scriptBindingInstance(), values));
    }
    case GL_UNSIGNED_INT_VEC3: {
        std::vector<GLuint> values(3);
        gl()->getUniformuiv(program->glObject(), location->location(),
                            &values[0]);
        return createScriptValue(
            createTypedArray<Escargot::Uint32ArrayObjectRef>(
                scriptBindingInstance(), values));
    }
    case GL_UNSIGNED_INT_VEC4: {
        std::vector<GLuint> values(4);
        gl()->getUniformuiv(program->glObject(), location->location(),
                            &values[0]);
        return createScriptValue(
            createTypedArray<Escargot::Uint32ArrayObjectRef>(
                scriptBindingInstance(), values));
    }
    case GL_FLOAT_MAT2x3: {
        std::vector<GLfloat> values(6);
        gl()->getUniformfv(program->glObject(), location->location(),
                           &values[0]);
        return createScriptValue(
            createTypedArray<Escargot::Float32ArrayObjectRef>(
                scriptBindingInstance(), values));
    }
    case GL_FLOAT_MAT2x4: {
        std::vector<GLfloat> values(8);
        gl()->getUniformfv(program->glObject(), location->location(),
                           &values[0]);
        return createScriptValue(
            createTypedArray<Escargot::Float32ArrayObjectRef>(
                scriptBindingInstance(), values));
    }
    case GL_FLOAT_MAT3x2: {
        std::vector<GLfloat> values(6);
        gl()->getUniformfv(program->glObject(), location->location(),
                           &values[0]);
        return createScriptValue(
            createTypedArray<Escargot::Float32ArrayObjectRef>(
                scriptBindingInstance(), values));
    }
    case GL_FLOAT_MAT3x4: {
        std::vector<GLfloat> values(12);
        gl()->getUniformfv(program->glObject(), location->location(),
                           &values[0]);
        return createScriptValue(
            createTypedArray<Escargot::Float32ArrayObjectRef>(
                scriptBindingInstance(), values));
    }
    case GL_FLOAT_MAT4x2: {
        std::vector<GLfloat> values(8);
        gl()->getUniformfv(program->glObject(), location->location(),
                           &values[0]);
        return createScriptValue(
            createTypedArray<Escargot::Float32ArrayObjectRef>(
                scriptBindingInstance(), values));
    }
    case GL_FLOAT_MAT4x3: {
        std::vector<GLfloat> values(12);
        gl()->getUniformfv(program->glObject(), location->location(),
                           &values[0]);
        return createScriptValue(
            createTypedArray<Escargot::Float32ArrayObjectRef>(
                scriptBindingInstance(), values));
    }
    case GL_SAMPLER_3D:
    case GL_SAMPLER_2D_SHADOW:
    case GL_SAMPLER_2D_ARRAY:
    case GL_SAMPLER_2D_ARRAY_SHADOW:
    case GL_SAMPLER_CUBE_SHADOW:
    case GL_INT_SAMPLER_2D:
    case GL_INT_SAMPLER_3D:
    case GL_INT_SAMPLER_CUBE:
    case GL_INT_SAMPLER_2D_ARRAY:
    case GL_UNSIGNED_INT_SAMPLER_2D:
    case GL_UNSIGNED_INT_SAMPLER_3D:
    case GL_UNSIGNED_INT_SAMPLER_CUBE:
    case GL_UNSIGNED_INT_SAMPLER_2D_ARRAY: {
        GLint value;
        gl()->getUniformiv(program->glObject(), location->location(), &value);
        return createScriptValue(value);
    }
    default:
        break;
    }
    return Optional<ScriptValue>();
}

ScriptValue WebGL2RenderingContext::getUniform(WebGLProgram* program,
                                               WebGLUniformLocation* location)
{
    if (!validateProgramOrShader(program)) {
        return scriptNull();
    }

    if (location->program() != program ||
        location->linkCount() != program->linkCount()) {
        setGLError(GL_INVALID_OPERATION);
        return scriptNull();
    }

    // As in WebGLRenderingContext::getUniform(): the driver query needs a
    // scope that closes before getUniformImpl() opens its own.
    GLenum type = GL_NONE;
    {
        ENTER_CONTEXT_SCOPE(scriptNull());
        type = getUniformType(program, location);
    }
    Optional<ScriptValue> uniform = getUniformImpl(program, location, type);
    if (uniform.hasValue()) {
        return uniform.value();
    }
    uniform = WebGLRenderingContext::getUniformImpl(program, location, type);
    return uniform.valueOr(scriptNull());
}

ScriptValue WebGL2RenderingContext::getVertexAttrib(GLuint index, GLenum pname)
{
    ENTER_CONTEXT_SCOPE(scriptNull());

    switch (pname) {
    // GLboolean
    case GL_VERTEX_ATTRIB_ARRAY_ENABLED:
    case GL_VERTEX_ATTRIB_ARRAY_INTEGER:
    case GL_VERTEX_ATTRIB_ARRAY_NORMALIZED: {
        GLint value = 0;
        gl()->getVertexAttribiv(index, pname, &value);
        return createScriptValue(value != 0);
    }
    // GLenum
    case GL_VERTEX_ATTRIB_ARRAY_TYPE: {
        GLint value = GL_FLOAT;
        gl()->getVertexAttribiv(index, pname, &value);
        return createScriptValue(static_cast<GLenum>(value));
    }
    // GLint
    case GL_VERTEX_ATTRIB_ARRAY_DIVISOR:
    case GL_VERTEX_ATTRIB_ARRAY_SIZE:
    case GL_VERTEX_ATTRIB_ARRAY_STRIDE: {
        GLint value;
        gl()->getVertexAttribiv(index, pname, &value);
        return createScriptValue(value);
    }
    // One of Float32Array, Int32Array or Uint32Array (each with 4 elements)
    case GL_CURRENT_VERTEX_ATTRIB: {
        switch (m_currentVertexAttribType) {
        case GL_INT: {
            std::vector<int32_t> values(4);
            gl()->getVertexAttribIiv(index, pname, &values[0]);
            return createScriptValue(
                createTypedArray<Escargot::Int32ArrayObjectRef>(
                    scriptBindingInstance(), values));
        }
        case GL_UNSIGNED_INT: {
            std::vector<uint32_t> values(4);
            gl()->getVertexAttribIuiv(index, pname, &values[0]);
            return createScriptValue(
                createTypedArray<Escargot::Uint32ArrayObjectRef>(
                    scriptBindingInstance(), values));
        }
        case GL_FLOAT: {
            std::vector<float> values(4);
            gl()->getVertexAttribfv(index, pname, &values[0]);
            return createScriptValue(
                createTypedArray<Escargot::Float32ArrayObjectRef>(
                    scriptBindingInstance(), values));
        }
        default:
            STARFISH_ASSERT_NOT_REACHED();
            return scriptNull();
        }
    }
    // WebGLBuffer
    case GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING: {
        GLint value = 0;
        gl()->getVertexAttribiv(index, pname, &value);

        TRACE(WEBGL, KV(index), KV(value));

        Optional<WebGLBuffer*> maybeBuffer =
            getState()->getBufferBoundToVertexAttributes(index);

        if (!maybeBuffer.hasValue() || !maybeBuffer.value()) {
            return scriptNull();
        }

        TRACE(WEBGL, KV(index), KV(maybeBuffer.value()->glObject()));

        return maybeBuffer.value()->scriptValue();
    }
    default:
        break;
    }
    setGLError(GL_INVALID_ENUM);
    return scriptNull();
}

void WebGL2RenderingContext::texParameterf(GLenum target, GLenum pname,
                                           GLfloat param)
{
    // A float names the enum it rounds to (OpenGL ES 3.0.6 §2.3.1).
    if (pname == GL_TEXTURE_WRAP_S || pname == GL_TEXTURE_WRAP_T ||
        pname == GL_TEXTURE_WRAP_R || pname == GL_TEXTURE_MIN_FILTER ||
        pname == GL_TEXTURE_MAG_FILTER || pname == GL_TEXTURE_COMPARE_MODE ||
        pname == GL_TEXTURE_COMPARE_FUNC) {
        const double value = param;
        texParameteri(target, pname,
                      value > -2147483648.5 && value < 2147483647.5
                          ? static_cast<GLint>(std::lround(value))
                          : -1);
        return;
    }

    ENTER_CONTEXT_SCOPE();

    if (pname == GL_TEXTURE_MAX_ANISOTROPY_EXT) {
        if (!isExtensionEnabled("EXT_texture_filter_anisotropic")) {
            setGLError(GL_INVALID_ENUM);
            return;
        }
    } else if (pname != GL_TEXTURE_BASE_LEVEL &&
               pname != GL_TEXTURE_MAX_LEVEL && pname != GL_TEXTURE_MAX_LOD &&
               pname != GL_TEXTURE_MIN_LOD) {
        setGLError(GL_INVALID_ENUM);
        return;
    }

    if (target != GL_TEXTURE_2D && target != GL_TEXTURE_3D &&
        target != GL_TEXTURE_2D_ARRAY && target != GL_TEXTURE_CUBE_MAP) {
        setGLError(GL_INVALID_ENUM);
        return;
    }

    if (!hasBoundTexture(target)) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    hasNewGLError(); // Keep an earlier error from failing this call.
    gl()->texParameterf(target, pname, param);
    if (!hasNewGLError()) {
        WebGLTexture* texture = getBoundTextureObject(target);
        if (texture) {
            if (pname == GL_TEXTURE_BASE_LEVEL) {
                texture->setBaseLevel(static_cast<GLint>(param));
            } else if (pname == GL_TEXTURE_MAX_LEVEL) {
                texture->setMaxLevel(static_cast<GLint>(param));
            }
        }
    }
}

void WebGL2RenderingContext::texParameteri(GLenum target, GLenum pname,
                                           GLint param)
{
    ENTER_CONTEXT_SCOPE();

    if (pname == GL_TEXTURE_MAX_ANISOTROPY_EXT) {
        if (!isExtensionEnabled("EXT_texture_filter_anisotropic")) {
            setGLError(GL_INVALID_ENUM);
            return;
        }
    } else if (pname != GL_TEXTURE_BASE_LEVEL &&
               pname != GL_TEXTURE_COMPARE_FUNC &&
               pname != GL_TEXTURE_COMPARE_MODE &&
               pname != GL_TEXTURE_MAG_FILTER &&
               pname != GL_TEXTURE_MAX_LEVEL && pname != GL_TEXTURE_MAX_LOD &&
               pname != GL_TEXTURE_MIN_FILTER && pname != GL_TEXTURE_MIN_LOD &&
               pname != GL_TEXTURE_WRAP_R && pname != GL_TEXTURE_WRAP_S &&
               pname != GL_TEXTURE_WRAP_T) {
        setGLError(GL_INVALID_ENUM);
        return;
    }

    if (pname == GL_TEXTURE_WRAP_S || pname == GL_TEXTURE_WRAP_T ||
        pname == GL_TEXTURE_WRAP_R) {
        if (param != GL_REPEAT && param != GL_CLAMP_TO_EDGE &&
            param != GL_MIRRORED_REPEAT) {
            setGLError(GL_INVALID_ENUM);
            return;
        }
    } else if (pname == GL_TEXTURE_MAG_FILTER) {
        if (param != GL_NEAREST && param != GL_LINEAR) {
            setGLError(GL_INVALID_ENUM);
            return;
        }
    } else if (pname == GL_TEXTURE_MIN_FILTER) {
        if (param != GL_NEAREST && param != GL_LINEAR &&
            param != GL_NEAREST_MIPMAP_NEAREST &&
            param != GL_LINEAR_MIPMAP_NEAREST &&
            param != GL_NEAREST_MIPMAP_LINEAR &&
            param != GL_LINEAR_MIPMAP_LINEAR) {
            setGLError(GL_INVALID_ENUM);
            return;
        }
    } else if (pname == GL_TEXTURE_COMPARE_MODE) {
        if (param != GL_NONE && param != GL_COMPARE_REF_TO_TEXTURE) {
            setGLError(GL_INVALID_ENUM);
            return;
        }
    } else if (pname == GL_TEXTURE_COMPARE_FUNC) {
        if (param != GL_LEQUAL && param != GL_GEQUAL && param != GL_LESS &&
            param != GL_GREATER && param != GL_EQUAL && param != GL_NOTEQUAL &&
            param != GL_ALWAYS && param != GL_NEVER) {
            setGLError(GL_INVALID_ENUM);
            return;
        }
    }

    if (target != GL_TEXTURE_2D && target != GL_TEXTURE_3D &&
        target != GL_TEXTURE_2D_ARRAY && target != GL_TEXTURE_CUBE_MAP) {
        setGLError(GL_INVALID_ENUM);
        return;
    }

    if (!hasBoundTexture(target)) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    hasNewGLError(); // Keep an earlier error from failing this call.
    gl()->texParameteri(target, pname, param);
    if (!hasNewGLError()) {
        WebGLTexture* texture = getBoundTextureObject(target);
        if (texture) {
            if (pname == GL_TEXTURE_BASE_LEVEL) {
                texture->setBaseLevel(param);
            } else if (pname == GL_TEXTURE_MAX_LEVEL) {
                texture->setMaxLevel(param);
            } else {
                texture->setSamplingParameter(pname, param);
            }
        }
    }
}

// WebGL2RenderingContextBase

void WebGL2RenderingContext::copyBufferSubData(GLenum readTarget,
                                               GLenum writeTarget,
                                               WebGLintptr readOffset,
                                               WebGLintptr writeOffset,
                                               WebGLsizeiptr size)
{
    ENTER_CONTEXT_SCOPE();

    if (!isValidBufferTarget(readTarget) || !isValidBufferTarget(writeTarget)) {
        setGLError(GL_INVALID_ENUM);
        return;
    }

    if (readOffset < 0 || writeOffset < 0 || size < 0) {
        setGLError(GL_INVALID_VALUE);
        return;
    }

    WebGLBuffer* readBuffer =
        getState()->getBoundBuffer(readTarget).valueOr(nullptr);
    WebGLBuffer* writeBuffer =
        getState()->getBoundBuffer(writeTarget).valueOr(nullptr);

    if (!readBuffer || readBuffer->isDeleted() || !writeBuffer ||
        writeBuffer->isDeleted()) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }
    if (!validateBufferAccess(readTarget, BufferAccess::Use) ||
        !validateBufferAccess(writeTarget, BufferAccess::Use)) {
        return;
    }

    GLenum readTargetType = (readTarget == GL_COPY_READ_BUFFER ||
                             readTarget == GL_COPY_WRITE_BUFFER)
                                ? readBuffer->target()
                                : readTarget;
    GLenum writeTargetType = (writeTarget == GL_COPY_READ_BUFFER ||
                              writeTarget == GL_COPY_WRITE_BUFFER)
                                 ? writeBuffer->target()
                                 : writeTarget;

    if (readBuffer != writeBuffer &&
        ((readTargetType == GL_ELEMENT_ARRAY_BUFFER &&
          writeTargetType != GL_ELEMENT_ARRAY_BUFFER) ||
         (writeTargetType == GL_ELEMENT_ARRAY_BUFFER &&
          readTargetType != GL_ELEMENT_ARRAY_BUFFER))) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    unsigned long long uReadOffset =
        static_cast<unsigned long long>(readOffset);
    unsigned long long uWriteOffset =
        static_cast<unsigned long long>(writeOffset);
    unsigned long long uSize = static_cast<unsigned long long>(size);

    if (uReadOffset + uSize >
            static_cast<unsigned long long>(readBuffer->byteLength()) ||
        uWriteOffset + uSize >
            static_cast<unsigned long long>(writeBuffer->byteLength())) {
        setGLError(GL_INVALID_VALUE);
        return;
    }

    if (readBuffer == writeBuffer) {
        WebGLintptr readEnd = readOffset + size;
        WebGLintptr writeEnd = writeOffset + size;
        if (readEnd > writeOffset && writeEnd > readOffset) {
            setGLError(GL_INVALID_VALUE);
            return;
        }
    }

    if (size == 0) {
        return;
    }

    // The range checks above keep every value within a buffer, so the
    // narrowing to the GL types is lossless.
    gl()->copyBufferSubData(
        readTarget, writeTarget, clampToGLintptr(readOffset),
        clampToGLintptr(writeOffset), clampToGLsizeiptr(size));
}

static bool containsIndexedBuffer(
    const GCVector<IndexedBufferBinding*>& bindings, const WebGLBuffer* buffer)
{
    return std::any_of(bindings.begin(), bindings.end(),
                       [buffer](const IndexedBufferBinding* binding) {
                           return binding && binding->buffer == buffer;
                       });
}

bool WebGL2RenderingContext::hasNonFeedbackBinding(const WebGLBuffer* buffer)
{
    return getState()->hasNonFeedbackBinding(buffer) ||
           containsIndexedBuffer(m_uniformBufferBindings, buffer);
}

bool WebGL2RenderingContext::validateBufferAccess(GLenum target,
                                                  BufferAccess access)
{
    const auto& outputs = transformFeedbackBufferBindings();
    if (outputs.empty() && m_activeTransformFeedbacks.empty()) {
        return true;
    }
    auto buffer = getState()->getBoundBuffer(target);
    if (!buffer) {
        return true;
    }

    // WebGL 2's simultaneous binding rule concerns indexed outputs of the
    // bound object. Its generic binding alone does not conflict with an output.
    if (containsIndexedBuffer(outputs, buffer.value()) &&
        (target != GL_TRANSFORM_FEEDBACK_BUFFER ||
         hasNonFeedbackBinding(buffer.value()))) {
        setGLError(GL_INVALID_OPERATION,
                   "Transform feedback buffer has another binding");
        return false;
    }

    const bool readFeedback = access == BufferAccess::ReadBack &&
                              target == GL_TRANSFORM_FEEDBACK_BUFFER;
    if (readFeedback || access == BufferAccess::ReplaceDataStore) {
        for (auto* feedback : m_activeTransformFeedbacks) {
            // A paused object keeps its outputs when unbound. The SDK
            // switching-objects case permits reading a completed object's
            // buffer while that other object is paused.
            const auto& bindings = feedback ? feedback->bufferBindings()
                                            : m_transformFeedbackBufferBindings;
            if ((readFeedback && feedback == m_boundTransformFeedback) ||
                containsIndexedBuffer(bindings, buffer.value())) {
                setGLError(GL_INVALID_OPERATION);
                return false;
            }
        }
    }
    return true;
}

void WebGL2RenderingContext::getBufferSubData(GLenum target,
                                              WebGLintptr srcByteOffset,
                                              ScriptArrayBufferView dstBuffer,
                                              unsigned long long dstOffset,
                                              GLuint length)
{
    ENTER_CONTEXT_SCOPE();

    size_t dstLength = dstBuffer->isDataViewObject() ? dstBuffer->byteLength()
                                                     : dstBuffer->arrayLength();

    unsigned long long copyLength =
        (length == 0) ? dstLength - dstOffset : length;

    size_t elementSize = viewElementSize(dstBuffer);

    unsigned long long copyByteLength = copyLength * elementSize;

    if (!isValidBufferTarget(target)) {
        setGLError(GL_INVALID_ENUM);
        return;
    }
    const auto buffer = getState()->getBoundBuffer(target);
    if (!buffer) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    if (!validateBufferAccess(target, BufferAccess::ReadBack)) {
        return;
    }

    // The size bufferData recorded, not a GL query, so that no unrelated
    // pending GL error drops the read.
    const uint64_t bufSize = buffer.value()->byteLength();
    if (dstOffset > dstLength || copyLength > dstLength - dstOffset ||
        srcByteOffset < 0 ||
        !isRangeWithin(srcByteOffset, copyByteLength, bufSize)) {
        setGLError(GL_INVALID_VALUE);
        return;
    }

    if (copyLength == 0) {
        return;
    }
    void* src = glMapBufferRange(target, clampToGLintptr(srcByteOffset),
                                 copyByteLength, GL_MAP_READ_BIT);
    if (src == nullptr) {
        // The GL keeps the reason for getError().
        return;
    }
    memcpy(dstBuffer->rawBuffer() + dstOffset * elementSize, src,
           copyByteLength);
    glUnmapBuffer(target);
}

GLint WebGL2RenderingContext::getFragDataLocation(WebGLProgram* program,
                                                  String* name)
{
    ENTER_CONTEXT_SCOPE(-1);

    if (!validateProgramOrShader(program)) {
        return -1;
    }
    return gl()->getFragDataLocation(program->glObject(),
                                     programNameForDriver(name).c_str());
}

void WebGL2RenderingContext::vertexAttrib1f(GLuint index, GLfloat x)
{
    WebGLRenderingContext::vertexAttrib1f(index, x);
    m_currentVertexAttribType = GL_FLOAT;
    getState()->setGenericVertexAttribType(index, GL_FLOAT);
}

void WebGL2RenderingContext::vertexAttrib2f(GLuint index, GLfloat x, GLfloat y)
{
    WebGLRenderingContext::vertexAttrib2f(index, x, y);
    m_currentVertexAttribType = GL_FLOAT;
    getState()->setGenericVertexAttribType(index, GL_FLOAT);
}

void WebGL2RenderingContext::vertexAttrib3f(GLuint index, GLfloat x, GLfloat y,
                                            GLfloat z)
{
    WebGLRenderingContext::vertexAttrib3f(index, x, y, z);
    m_currentVertexAttribType = GL_FLOAT;
    getState()->setGenericVertexAttribType(index, GL_FLOAT);
}

void WebGL2RenderingContext::vertexAttrib4f(GLuint index, GLfloat x, GLfloat y,
                                            GLfloat z, GLfloat w)
{
    WebGLRenderingContext::vertexAttrib4f(index, x, y, z, w);
    m_currentVertexAttribType = GL_FLOAT;
    getState()->setGenericVertexAttribType(index, GL_FLOAT);
}

void WebGL2RenderingContext::vertexAttrib1fv(GLuint index, Float32List values)
{
    WebGLRenderingContext::vertexAttrib1fv(index, values);
    m_currentVertexAttribType = GL_FLOAT;
    getState()->setGenericVertexAttribType(index, GL_FLOAT);
}

void WebGL2RenderingContext::vertexAttrib2fv(GLuint index, Float32List values)
{
    WebGLRenderingContext::vertexAttrib2fv(index, values);
    m_currentVertexAttribType = GL_FLOAT;
    getState()->setGenericVertexAttribType(index, GL_FLOAT);
}

void WebGL2RenderingContext::vertexAttrib3fv(GLuint index, Float32List values)
{
    WebGLRenderingContext::vertexAttrib3fv(index, values);
    m_currentVertexAttribType = GL_FLOAT;
    getState()->setGenericVertexAttribType(index, GL_FLOAT);
}

void WebGL2RenderingContext::vertexAttrib4fv(GLuint index, Float32List values)
{
    WebGLRenderingContext::vertexAttrib4fv(index, values);
    m_currentVertexAttribType = GL_FLOAT;
    getState()->setGenericVertexAttribType(index, GL_FLOAT);
}

void WebGL2RenderingContext::uniform1ui(
    Optional<WebGLUniformLocation*> location, GLuint v0)
{
    ENTER_CONTEXT_SCOPE();

    if (!location.hasValue()) {
        return;
    }

    WebGLUniformLocation* uniform = location.value();

    if (!isFromCurrentProgram(uniform)) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    gl()->uniform1ui(uniform->location(), v0);
}

void WebGL2RenderingContext::uniform2ui(
    Optional<WebGLUniformLocation*> location, GLuint v0, GLuint v1)
{
    ENTER_CONTEXT_SCOPE();

    if (!location.hasValue()) {
        return;
    }

    WebGLUniformLocation* uniform = location.value();

    if (!isFromCurrentProgram(uniform)) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    gl()->uniform2ui(uniform->location(), v0, v1);
}

void WebGL2RenderingContext::uniform3ui(
    Optional<WebGLUniformLocation*> location, GLuint v0, GLuint v1, GLuint v2)
{
    ENTER_CONTEXT_SCOPE();

    if (!location.hasValue()) {
        return;
    }

    WebGLUniformLocation* uniform = location.value();

    if (!isFromCurrentProgram(uniform)) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    gl()->uniform3ui(uniform->location(), v0, v1, v2);
}

void WebGL2RenderingContext::uniform4ui(
    Optional<WebGLUniformLocation*> location, GLuint v0, GLuint v1, GLuint v2,
    GLuint v3)
{
    ENTER_CONTEXT_SCOPE();

    if (!location.hasValue()) {
        return;
    }

    WebGLUniformLocation* uniform = location.value();

    if (!isFromCurrentProgram(uniform)) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    gl()->uniform4ui(uniform->location(), v0, v1, v2, v3);
}

void WebGL2RenderingContext::implementUniformNuiv(
    size_t n, void (GL::*uniformNuiv)(GLint, GLsizei, const GLuint*),
    Optional<WebGLUniformLocation*> location, Uint32List data,
    unsigned long long srcOffset, GLuint srcLength)
{
    throwIfNotConverted(data);
    ENTER_CONTEXT_SCOPE();
    /* location is nullable. */
    if (!location.hasValue()) {
        return;
    }
    if (!isFromCurrentProgram(location.value())) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }
    if (data.isUint32ArrayValue()) {
        const ScriptUint32Array values = data.getUint32ArrayValue();
        const size_t dataLength = values->arrayLength();
        if (srcOffset >= dataLength) {
            setGLError(GL_INVALID_VALUE);
            return;
        }
        if (srcLength == 0) {
            srcLength = dataLength - srcOffset;
        }
        if (srcLength > dataLength - srcOffset || srcLength < n ||
            srcLength % n != 0) {
            setGLError(GL_INVALID_VALUE);
            return;
        }
        /* count specifies the number of sets. */
        (gl()->*uniformNuiv)(
            location.value()->location(), srcLength / n,
            reinterpret_cast<const GLuint*>(values->rawBuffer()) + srcOffset);
    } else if (data.isSequenceOfGLuintValue()) {
        const GCAtomicVector<uint32_t> values = data.getSequenceOfGLuintValue();
        const size_t dataLength = values.size();
        if (srcOffset >= dataLength) {
            setGLError(GL_INVALID_VALUE);
            return;
        }
        if (srcLength == 0) {
            srcLength = dataLength - srcOffset;
        }
        if (srcLength > dataLength - srcOffset || srcLength < n ||
            srcLength % n != 0) {
            setGLError(GL_INVALID_VALUE);
            return;
        }
        /* count specifies the number of sets. */
        (gl()->*uniformNuiv)(location.value()->location(), srcLength / n,
                             values.data() + srcOffset);
    } else {
        STARFISH_ASSERT_NOT_REACHED();
    }
}

void WebGL2RenderingContext::uniform1uiv(
    Optional<WebGLUniformLocation*> location, Uint32List data,
    unsigned long long srcOffset, GLuint srcLength)
{
    implementUniformNuiv(1, &GL::uniform1uiv, location, data, srcOffset,
                         srcLength);
}

void WebGL2RenderingContext::uniform2uiv(
    Optional<WebGLUniformLocation*> location, Uint32List data,
    unsigned long long srcOffset, GLuint srcLength)
{
    implementUniformNuiv(2, &GL::uniform2uiv, location, data, srcOffset,
                         srcLength);
}

void WebGL2RenderingContext::uniform3uiv(
    Optional<WebGLUniformLocation*> location, Uint32List data,
    unsigned long long srcOffset, GLuint srcLength)
{
    implementUniformNuiv(3, &GL::uniform3uiv, location, data, srcOffset,
                         srcLength);
}

void WebGL2RenderingContext::uniform4uiv(
    Optional<WebGLUniformLocation*> location, Uint32List data,
    unsigned long long srcOffset, GLuint srcLength)
{
    implementUniformNuiv(4, &GL::uniform4uiv, location, data, srcOffset,
                         srcLength);
}

void WebGL2RenderingContext::uniformMatrix3x2fv(
    Optional<WebGLUniformLocation*> location, GLboolean transpose,
    Float32List data, unsigned long long srcOffset, GLuint srcLength)
{
    implementUniformMatrixMxNfv(3, 2, &GL::uniformMatrix3x2fv, location,
                                transpose, data, srcOffset, srcLength);
}

void WebGL2RenderingContext::uniformMatrix4x2fv(
    Optional<WebGLUniformLocation*> location, GLboolean transpose,
    Float32List data, unsigned long long srcOffset, GLuint srcLength)
{
    implementUniformMatrixMxNfv(4, 2, &GL::uniformMatrix4x2fv, location,
                                transpose, data, srcOffset, srcLength);
}

void WebGL2RenderingContext::uniformMatrix2x3fv(
    Optional<WebGLUniformLocation*> location, GLboolean transpose,
    Float32List data, unsigned long long srcOffset, GLuint srcLength)
{
    implementUniformMatrixMxNfv(2, 3, &GL::uniformMatrix2x3fv, location,
                                transpose, data, srcOffset, srcLength);
}

void WebGL2RenderingContext::uniformMatrix4x3fv(
    Optional<WebGLUniformLocation*> location, GLboolean transpose,
    Float32List data, unsigned long long srcOffset, GLuint srcLength)
{
    implementUniformMatrixMxNfv(4, 3, &GL::uniformMatrix4x3fv, location,
                                transpose, data, srcOffset, srcLength);
}

void WebGL2RenderingContext::uniformMatrix2x4fv(
    Optional<WebGLUniformLocation*> location, GLboolean transpose,
    Float32List data, unsigned long long srcOffset, GLuint srcLength)
{
    implementUniformMatrixMxNfv(2, 4, &GL::uniformMatrix2x4fv, location,
                                transpose, data, srcOffset, srcLength);
}

void WebGL2RenderingContext::uniformMatrix3x4fv(
    Optional<WebGLUniformLocation*> location, GLboolean transpose,
    Float32List data, unsigned long long srcOffset, GLuint srcLength)
{
    implementUniformMatrixMxNfv(3, 4, &GL::uniformMatrix3x4fv, location,
                                transpose, data, srcOffset, srcLength);
}

void WebGL2RenderingContext::vertexAttribI4i(GLuint index, GLint x, GLint y,
                                             GLint z, GLint w)
{
    ENTER_CONTEXT_SCOPE();

    gl()->vertexAttribI4i(index, x, y, z, w);
    m_currentVertexAttribType = GL_INT;
    getState()->setGenericVertexAttribType(index, GL_INT);
}

void WebGL2RenderingContext::vertexAttribI4iv(GLuint index, Int32List values)
{
    throwIfNotConverted(values);
    ENTER_CONTEXT_SCOPE();

    if (values.isInt32ArrayValue()) {
        const ScriptInt32Array v = values.getInt32ArrayValue();
        const size_t dataLength = v->arrayLength();
        if (dataLength != 4) {
            setGLError(GL_INVALID_VALUE);
            return;
        }
        gl()->vertexAttribI4iv(index,
                               reinterpret_cast<const GLint*>(v->rawBuffer()));
    } else if (values.isSequenceOfGLintValue()) {
        GCAtomicVector<int32_t> v = values.getSequenceOfGLintValue();
        const size_t dataLength = v.size();
        if (dataLength != 4) {
            setGLError(GL_INVALID_VALUE);
            return;
        }
        gl()->vertexAttribI4iv(index, v.data());
    } else {
        STARFISH_ASSERT_NOT_REACHED();
    }
    m_currentVertexAttribType = GL_INT;
    getState()->setGenericVertexAttribType(index, GL_INT);
}

void WebGL2RenderingContext::vertexAttribI4ui(GLuint index, GLuint x, GLuint y,
                                              GLuint z, GLuint w)
{
    ENTER_CONTEXT_SCOPE();

    gl()->vertexAttribI4ui(index, x, y, z, w);
    m_currentVertexAttribType = GL_UNSIGNED_INT;
    getState()->setGenericVertexAttribType(index, GL_UNSIGNED_INT);
}

void WebGL2RenderingContext::vertexAttribI4uiv(GLuint index, Uint32List values)
{
    throwIfNotConverted(values);
    ENTER_CONTEXT_SCOPE();

    if (values.isUint32ArrayValue()) {
        const ScriptUint32Array v = values.getUint32ArrayValue();
        const size_t dataLength = v->arrayLength();
        if (dataLength != 4) {
            setGLError(GL_INVALID_VALUE);
            return;
        }
        gl()->vertexAttribI4uiv(
            index, reinterpret_cast<const GLuint*>(v->rawBuffer()));
    } else if (values.isSequenceOfGLuintValue()) {
        GCAtomicVector<uint32_t> v = values.getSequenceOfGLuintValue();
        const size_t dataLength = v.size();
        if (dataLength != 4) {
            setGLError(GL_INVALID_VALUE);
            return;
        }
        gl()->vertexAttribI4uiv(index, v.data());
    } else {
        STARFISH_ASSERT_NOT_REACHED();
    }
    m_currentVertexAttribType = GL_UNSIGNED_INT;
    getState()->setGenericVertexAttribType(index, GL_UNSIGNED_INT);
}

void WebGL2RenderingContext::vertexAttribIPointer(GLuint index, GLint size,
                                                  GLenum type, GLsizei stride,
                                                  WebGLintptr offset)
{
    ENTER_CONTEXT_SCOPE();

    // OpenGL ES 3.0.6 §2.8: the integer types only. Then a negative stride,
    // rejected before the driver as in vertexAttribPointer.
    if (type != GL_BYTE && type != GL_UNSIGNED_BYTE && type != GL_SHORT &&
        type != GL_UNSIGNED_SHORT && type != GL_INT &&
        type != GL_UNSIGNED_INT) {
        setGLError(GL_INVALID_ENUM);
        return;
    }
    if (stride < 0) {
        setGLError(GL_INVALID_VALUE);
        return;
    }

    switch (type) {
    case GL_SHORT:
    case GL_UNSIGNED_SHORT:
        if (offset % 2 != 0 || stride % 2 != 0) {
            setGLError(GL_INVALID_OPERATION);
            return;
        }
        break;
    case GL_INT:
    case GL_UNSIGNED_INT:
        if (offset % 4 != 0 || stride % 4 != 0) {
            setGLError(GL_INVALID_OPERATION);
            return;
        }
        break;
    default:
        break;
    }

    if (offset < 0) {
        setGLError(GL_INVALID_VALUE);
        return;
    }

    if (!getState()->getBoundBuffer(GL_ARRAY_BUFFER).hasValue() &&
        offset != 0) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    if (stride > kMaximumSupportedStride) {
        setGLError(GL_INVALID_VALUE);
        return;
    }

    gl()->vertexAttribIPointer(
        index, size, type, stride,
        reinterpret_cast<const void*>(clampToGLintptr(offset)));
    if (hasNewGLError()) {
        return;
    }
    GLenum mappedType = (type == GL_UNSIGNED_BYTE ||
                         type == GL_UNSIGNED_SHORT || type == GL_UNSIGNED_INT)
                            ? GL_UNSIGNED_INT
                            : GL_INT;
    getState()->setVertexAttribType(index, mappedType);
    getState()->setVertexAttribPointer(
        index, getState()->getBoundBuffer(GL_ARRAY_BUFFER), size, type, stride,
        offset);
}

Optional<WebGLSync*> WebGL2RenderingContext::fenceSync(GLenum condition,
                                                       GLbitfield flags)
{
    ENTER_CONTEXT_SCOPE(Optional<WebGLSync*>());

    GLsync sync = gl()->fenceSync(condition, flags);
    if (!sync) {
        return Optional<WebGLSync*>();
    }
    return new WebGLSync(scriptBindingInstance(), this, sync);
}

bool WebGL2RenderingContext::canReportSignaled(WebGLSync* sync)
{
    using State = WebGLSync::SignalState;
    if (sync->m_signalState == State::Unsignaled) {
        // Once GL reports completion, publish it between script tasks so
        // repeated status queries in one task observe the same state.
        sync->m_signalState = State::Pending;
        executionContext()->webBase()->messageLoop()->addIdler(
            executionContext()->globalScope(),
            [](size_t, void* data) {
                static_cast<WebGLSync*>(data)->m_signalState = State::Signaled;
            },
            sync);
    }
    return sync->m_signalState == State::Signaled;
}

GLboolean WebGL2RenderingContext::isSync(Optional<WebGLSync*> sync)
{
    ENTER_CONTEXT_SCOPE(false);

    if (!sync.hasValue() || !isFromCurrentContext(sync.value()) ||
        sync.value()->invalidated()) {
        return false;
    }
    return gl()->isSync(sync.value()->glObject());
}

void WebGL2RenderingContext::deleteSync(Optional<WebGLSync*> sync)
{
    ENTER_CONTEXT_SCOPE();

    if (!sync.hasValue()) {
        return;
    }
    WebGLSync* value = sync.value();
    if (!isFromCurrentContext(value)) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }
    if (value->isDeleted()) {
        return;
    }
    value->markDeleted();
    gl()->deleteSync(value->glObject());
}

GLenum WebGL2RenderingContext::clientWaitSync(WebGLSync* sync, GLbitfield flags,
                                              GLuint64 timeout)
{
    ENTER_CONTEXT_SCOPE(GL_WAIT_FAILED);

    if (!isFromCurrentContext(sync) || timeout > kMaxClientWaitTimeoutWebgl) {
        setGLError(GL_INVALID_OPERATION);
        return GL_WAIT_FAILED;
    }
    // ES 3.0.6 §5.2.1, as the conformance suite and other browsers expect;
    // the WebGL 2.0 prose says INVALID_OPERATION.
    if (flags & ~GL_SYNC_FLUSH_COMMANDS_BIT) {
        setGLError(GL_INVALID_VALUE);
        return GL_WAIT_FAILED;
    }
    // A deleted sync's GLsync is freed; it must not reach the driver.
    if (sync->isDeleted()) {
        setGLError(GL_INVALID_VALUE);
        return GL_WAIT_FAILED;
    }
    GLenum result = gl()->clientWaitSync(sync->glObject(), flags, timeout);
    if ((result == GL_ALREADY_SIGNALED || result == GL_CONDITION_SATISFIED) &&
        !canReportSignaled(sync)) {
        return GL_TIMEOUT_EXPIRED;
    }
    return result;
}

void WebGL2RenderingContext::waitSync(WebGLSync* sync, GLbitfield flags,
                                      GLint64 timeout)
{
    ENTER_CONTEXT_SCOPE();

    if (!isFromCurrentContext(sync)) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }
    if (sync->isDeleted()) {
        setGLError(GL_INVALID_VALUE);
        return;
    }
    gl()->waitSync(sync->glObject(), flags, timeout);
}

ScriptValue WebGL2RenderingContext::getSyncParameter(WebGLSync* sync,
                                                     GLenum pname)
{
    ENTER_CONTEXT_SCOPE(scriptNull());

    if (!isFromCurrentContext(sync)) {
        setGLError(GL_INVALID_OPERATION);
        return scriptNull();
    }
    if (sync->isDeleted()) {
        setGLError(GL_INVALID_VALUE);
        return scriptNull();
    }
    switch (pname) {
    // GLbitfield
    case GL_SYNC_FLAGS: {
        GLint value;
        gl()->getSynciv(sync->glObject(), pname, 1, nullptr, &value);
        if (hasNewGLError()) {
            return scriptNull();
        }
        return createScriptValue(static_cast<GLbitfield>(value));
    }
    // GLenum
    case GL_OBJECT_TYPE:
    case GL_SYNC_STATUS:
    case GL_SYNC_CONDITION: {
        GLint value;
        gl()->getSynciv(sync->glObject(), pname, 1, nullptr, &value);
        if (hasNewGLError()) {
            return scriptNull();
        }
        if (pname == GL_SYNC_STATUS && value == GL_SIGNALED &&
            !canReportSignaled(sync)) {
            value = GL_UNSIGNALED;
        }
        return createScriptValue(static_cast<GLenum>(value));
    }
    default:
        break;
    }
    setGLError(GL_INVALID_ENUM);
    return scriptNull();
}

void WebGL2RenderingContext::transformFeedbackVaryings(
    WebGLProgram* program, GCVector<String*> varyings, GLenum bufferMode)
{
    ENTER_CONTEXT_SCOPE();

    if (!validateProgramOrShader(program)) {
        return;
    }

    if (bufferMode != GL_INTERLEAVED_ATTRIBS &&
        bufferMode != GL_SEPARATE_ATTRIBS) {
        setGLError(GL_INVALID_ENUM);
        return;
    }

    if (bufferMode == GL_SEPARATE_ATTRIBS) {
        GLint maxSeparateAttribs = 0;
        gl()->getIntegerv(GL_MAX_TRANSFORM_FEEDBACK_SEPARATE_ATTRIBS,
                          &maxSeparateAttribs);
        if (static_cast<GLint>(varyings.size()) > maxSeparateAttribs) {
            setGLError(GL_INVALID_VALUE);
            return;
        }
    }

    std::vector<std::string> strings;
    std::vector<const char*> cstrings;
    strings.reserve(varyings.size());
    cstrings.reserve(varyings.size());

    for (size_t i = 0; i < varyings.size(); ++i) {
        strings.push_back(programNameForDriver(varyings[i]));
        cstrings.push_back(strings.back().c_str());
    }

    gl()->transformFeedbackVaryings(program->glObject(),
                                    static_cast<GLsizei>(cstrings.size()),
                                    cstrings.data(), bufferMode);
}

Optional<WebGLFramebuffer*> WebGL2RenderingContext::getBoundFramebuffer(
    GLenum target)
{
    if (target == GL_READ_FRAMEBUFFER) {
        return m_readFramebuffer;
    }
    return m_drawFramebuffer;
}

void WebGL2RenderingContext::bindBufferBase(GLenum target, GLuint index,
                                            Optional<WebGLBuffer*> buffer)
{
    ENTER_CONTEXT_SCOPE();

    if (target != GL_TRANSFORM_FEEDBACK_BUFFER && target != GL_UNIFORM_BUFFER) {
        setGLError(GL_INVALID_ENUM);
        return;
    }

    if (target == GL_UNIFORM_BUFFER) {
        GLint maxBindings = 0;
        gl()->getIntegerv(GL_MAX_UNIFORM_BUFFER_BINDINGS, &maxBindings);
        if (index >= static_cast<GLuint>(maxBindings)) {
            setGLError(GL_INVALID_VALUE);
            return;
        }
    } else if (target == GL_TRANSFORM_FEEDBACK_BUFFER) {
        GLint maxBindings = 0;
        gl()->getIntegerv(GL_MAX_TRANSFORM_FEEDBACK_SEPARATE_ATTRIBS,
                          &maxBindings);
        if (index >= static_cast<GLuint>(maxBindings)) {
            setGLError(GL_INVALID_VALUE);
            return;
        }
    }

    if (buffer.hasValue()) {
        WebGLBuffer* value = buffer.value();

        if (!isFromCurrentContext(value)) {
            setGLError(GL_INVALID_OPERATION);
            return;
        }

        if (value->isDeleted()) {
            setGLError(GL_INVALID_OPERATION);
            return;
        }

        if (value->target() != GL_NONE &&
            ((value->target() == GL_ELEMENT_ARRAY_BUFFER &&
              target != GL_ELEMENT_ARRAY_BUFFER &&
              target != GL_COPY_READ_BUFFER &&
              target != GL_COPY_WRITE_BUFFER) ||
             (value->target() != GL_ELEMENT_ARRAY_BUFFER &&
              target == GL_ELEMENT_ARRAY_BUFFER))) {
            setGLError(GL_INVALID_OPERATION);
            return;
        }

        gl()->bindBufferBase(target, index, value->glObject());
        if (hasNewGLError()) {
            return;
        }
        getState()->setBoundBuffer(target, value);

        value->setTargetOnce(target);
        if (target == GL_UNIFORM_BUFFER) {
            if (index >= m_uniformBufferBindings.size()) {
                m_uniformBufferBindings.resize(index + 1);
            }
            m_uniformBufferBindings[index] =
                new IndexedBufferBinding(value, 0, 0, false);
        } else if (target == GL_TRANSFORM_FEEDBACK_BUFFER) {
            GCVector<IndexedBufferBinding*>& bindings =
                transformFeedbackBufferBindings();
            if (index >= bindings.size()) {
                bindings.resize(index + 1);
            }
            bindings[index] = new IndexedBufferBinding(value, 0, 0, false);
        }
    } else {
        gl()->bindBufferBase(target, index, 0);
        if (hasNewGLError()) {
            return;
        }
        getState()->setBoundBuffer(target, nullptr);
        if (target == GL_UNIFORM_BUFFER &&
            index < m_uniformBufferBindings.size()) {
            m_uniformBufferBindings[index] = nullptr;
        } else if (target == GL_TRANSFORM_FEEDBACK_BUFFER &&
                   index < transformFeedbackBufferBindings().size()) {
            transformFeedbackBufferBindings()[index] = nullptr;
        }
    }
}

void WebGL2RenderingContext::bindBufferRange(GLenum target, GLuint index,
                                             Optional<WebGLBuffer*> buffer,
                                             WebGLintptr offset,
                                             WebGLsizeiptr size)
{
    ENTER_CONTEXT_SCOPE();

    if (target != GL_TRANSFORM_FEEDBACK_BUFFER && target != GL_UNIFORM_BUFFER) {
        setGLError(GL_INVALID_ENUM);
        return;
    }

    if (offset < 0 || size <= 0) {
        setGLError(GL_INVALID_VALUE);
        return;
    }

    if (target == GL_UNIFORM_BUFFER) {
        GLint maxBindings = 0;
        gl()->getIntegerv(GL_MAX_UNIFORM_BUFFER_BINDINGS, &maxBindings);
        if (index >= static_cast<GLuint>(maxBindings)) {
            setGLError(GL_INVALID_VALUE);
            return;
        }
        GLint alignment = 1;
        gl()->getIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &alignment);
        if (alignment > 0 && (offset % alignment) != 0) {
            setGLError(GL_INVALID_VALUE);
            return;
        }
    } else if (target == GL_TRANSFORM_FEEDBACK_BUFFER) {
        GLint maxBindings = 0;
        gl()->getIntegerv(GL_MAX_TRANSFORM_FEEDBACK_SEPARATE_ATTRIBS,
                          &maxBindings);
        if (index >= static_cast<GLuint>(maxBindings)) {
            setGLError(GL_INVALID_VALUE);
            return;
        }
        if ((offset % 4) != 0 || (size % 4) != 0) {
            setGLError(GL_INVALID_VALUE);
            return;
        }
    }

    if (buffer.hasValue()) {
        WebGLBuffer* value = buffer.value();

        if (!isFromCurrentContext(value)) {
            setGLError(GL_INVALID_OPERATION);
            return;
        }

        if (value->isDeleted()) {
            setGLError(GL_INVALID_OPERATION);
            return;
        }

        if (value->target() != GL_NONE &&
            ((value->target() == GL_ELEMENT_ARRAY_BUFFER &&
              target != GL_ELEMENT_ARRAY_BUFFER &&
              target != GL_COPY_READ_BUFFER &&
              target != GL_COPY_WRITE_BUFFER) ||
             (value->target() != GL_ELEMENT_ARRAY_BUFFER &&
              target == GL_ELEMENT_ARRAY_BUFFER))) {
            setGLError(GL_INVALID_OPERATION);
            return;
        }

        gl()->bindBufferRange(target, index, value->glObject(),
                              clampToGLintptr(offset), clampToGLsizeiptr(size));
        if (hasNewGLError()) {
            return;
        }
        getState()->setBoundBuffer(target, value);

        value->setTargetOnce(target);
        if (target == GL_UNIFORM_BUFFER) {
            if (index >= m_uniformBufferBindings.size()) {
                m_uniformBufferBindings.resize(index + 1);
            }
            m_uniformBufferBindings[index] =
                new IndexedBufferBinding(value, offset, size, true);
        } else if (target == GL_TRANSFORM_FEEDBACK_BUFFER) {
            GCVector<IndexedBufferBinding*>& bindings =
                transformFeedbackBufferBindings();
            if (index >= bindings.size()) {
                bindings.resize(index + 1);
            }
            bindings[index] =
                new IndexedBufferBinding(value, offset, size, true);
        }
    } else {
        gl()->bindBufferRange(target, index, 0, clampToGLintptr(offset),
                              clampToGLsizeiptr(size));
        if (hasNewGLError()) {
            return;
        }
        getState()->setBoundBuffer(target, nullptr);
        if (target == GL_UNIFORM_BUFFER &&
            index < m_uniformBufferBindings.size()) {
            m_uniformBufferBindings[index] = nullptr;
        } else if (target == GL_TRANSFORM_FEEDBACK_BUFFER &&
                   index < transformFeedbackBufferBindings().size()) {
            transformFeedbackBufferBindings()[index] = nullptr;
        }
    }
}

ScriptValue WebGL2RenderingContext::getIndexedParameter(GLenum target,
                                                        GLuint index)
{
    ENTER_CONTEXT_SCOPE(scriptNull());

    switch (target) {
    case GL_TRANSFORM_FEEDBACK_BUFFER_BINDING: {
        GLint maxBindings = 0;
        gl()->getIntegerv(GL_MAX_TRANSFORM_FEEDBACK_SEPARATE_ATTRIBS,
                          &maxBindings);
        if (index >= static_cast<GLuint>(maxBindings)) {
            setGLError(GL_INVALID_VALUE);
            return scriptNull();
        }
        // A buffer deleted while this object was not bound stays bound to
        // it (OpenGL ES 3.0.6 Appendix D.1.2).
        GCVector<IndexedBufferBinding*>& bindings =
            transformFeedbackBufferBindings();
        if (index < bindings.size() && bindings[index] &&
            bindings[index]->buffer) {
            return bindings[index]->buffer->scriptValue();
        }
        return scriptNull();
    }
    case GL_TRANSFORM_FEEDBACK_BUFFER_SIZE: {
        GLint maxBindings = 0;
        gl()->getIntegerv(GL_MAX_TRANSFORM_FEEDBACK_SEPARATE_ATTRIBS,
                          &maxBindings);
        if (index >= static_cast<GLuint>(maxBindings)) {
            setGLError(GL_INVALID_VALUE);
            return scriptNull();
        }
        GCVector<IndexedBufferBinding*>& bindings =
            transformFeedbackBufferBindings();
        if (index < bindings.size() && bindings[index] &&
            bindings[index]->isRange) {
            return createScriptValue(
                static_cast<double>(bindings[index]->size));
        }
        return createScriptValue(0.0);
    }
    case GL_TRANSFORM_FEEDBACK_BUFFER_START: {
        GLint maxBindings = 0;
        gl()->getIntegerv(GL_MAX_TRANSFORM_FEEDBACK_SEPARATE_ATTRIBS,
                          &maxBindings);
        if (index >= static_cast<GLuint>(maxBindings)) {
            setGLError(GL_INVALID_VALUE);
            return scriptNull();
        }
        GCVector<IndexedBufferBinding*>& bindings =
            transformFeedbackBufferBindings();
        if (index < bindings.size() && bindings[index] &&
            bindings[index]->isRange) {
            return createScriptValue(
                static_cast<double>(bindings[index]->offset));
        }
        return createScriptValue(0.0);
    }
    case GL_UNIFORM_BUFFER_BINDING: {
        GLint maxBindings = 0;
        gl()->getIntegerv(GL_MAX_UNIFORM_BUFFER_BINDINGS, &maxBindings);
        if (index >= static_cast<GLuint>(maxBindings)) {
            setGLError(GL_INVALID_VALUE);
            return scriptNull();
        }
        if (index < m_uniformBufferBindings.size() &&
            m_uniformBufferBindings[index] != nullptr &&
            m_uniformBufferBindings[index]->buffer != nullptr &&
            !m_uniformBufferBindings[index]->buffer->isDeleted()) {
            return m_uniformBufferBindings[index]->buffer->scriptValue();
        }
        return scriptNull();
    }
    case GL_UNIFORM_BUFFER_SIZE: {
        GLint maxBindings = 0;
        gl()->getIntegerv(GL_MAX_UNIFORM_BUFFER_BINDINGS, &maxBindings);
        if (index >= static_cast<GLuint>(maxBindings)) {
            setGLError(GL_INVALID_VALUE);
            return scriptNull();
        }
        if (index < m_uniformBufferBindings.size() &&
            m_uniformBufferBindings[index] != nullptr &&
            m_uniformBufferBindings[index]->isRange) {
            return createScriptValue(
                static_cast<double>(m_uniformBufferBindings[index]->size));
        }
        return createScriptValue(0.0);
    }
    case GL_UNIFORM_BUFFER_START: {
        GLint maxBindings = 0;
        gl()->getIntegerv(GL_MAX_UNIFORM_BUFFER_BINDINGS, &maxBindings);
        if (index >= static_cast<GLuint>(maxBindings)) {
            setGLError(GL_INVALID_VALUE);
            return scriptNull();
        }
        if (index < m_uniformBufferBindings.size() &&
            m_uniformBufferBindings[index] != nullptr &&
            m_uniformBufferBindings[index]->isRange) {
            return createScriptValue(
                static_cast<double>(m_uniformBufferBindings[index]->offset));
        }
        return createScriptValue(0.0);
    }
    default:
        setGLError(GL_INVALID_ENUM);
        return scriptNull();
    }
}

GLuint WebGL2RenderingContext::getUniformBlockIndex(WebGLProgram* program,
                                                    String* uniformBlockName)
{
    ENTER_CONTEXT_SCOPE(GL_INVALID_INDEX);
    if (!validateProgramOrShader(program)) {
        return GL_INVALID_INDEX;
    }
    if (!uniformBlockName || uniformBlockName->length() == 0) {
        return GL_INVALID_INDEX;
    }
    return gl()->getUniformBlockIndex(
        program->glObject(), programNameForDriver(uniformBlockName).c_str());
}

ScriptValue WebGL2RenderingContext::getActiveUniformBlockParameter(
    WebGLProgram* program, GLuint uniformBlockIndex, GLenum pname)
{
    ENTER_CONTEXT_SCOPE(scriptNull());
    if (!validateProgramOrShader(program)) {
        return scriptNull();
    }
    GLint linkStatus = 0;
    gl()->getProgramiv(program->glObject(), GL_LINK_STATUS, &linkStatus);
    if (linkStatus != GL_TRUE || program->linkFailed()) {
        setGLError(GL_INVALID_OPERATION);
        return scriptNull();
    }
    GLint activeBlocks = 0;
    gl()->getProgramiv(program->glObject(), GL_ACTIVE_UNIFORM_BLOCKS,
                       &activeBlocks);
    if (activeBlocks < 0 ||
        uniformBlockIndex >= static_cast<GLuint>(activeBlocks)) {
        setGLError(GL_INVALID_VALUE);
        return scriptNull();
    }
    switch (pname) {
    case GL_UNIFORM_BLOCK_BINDING:
    case GL_UNIFORM_BLOCK_DATA_SIZE:
    case GL_UNIFORM_BLOCK_ACTIVE_UNIFORMS: {
        GLint params = 0;
        gl()->getActiveUniformBlockiv(program->glObject(), uniformBlockIndex,
                                      pname, &params);
        if (hasNewGLError()) {
            return scriptNull();
        }
        return createScriptValue(params);
    }
    case GL_UNIFORM_BLOCK_ACTIVE_UNIFORM_INDICES: {
        GLint uniformCount = 0;
        gl()->getActiveUniformBlockiv(program->glObject(), uniformBlockIndex,
                                      GL_UNIFORM_BLOCK_ACTIVE_UNIFORMS,
                                      &uniformCount);
        if (hasNewGLError() || uniformCount == 0) {
            return createScriptValue(
                createTypedArray<Escargot::Uint32ArrayObjectRef>(
                    scriptBindingInstance(), std::vector<GLuint>()));
        }
        std::vector<GLint> indices(uniformCount);
        gl()->getActiveUniformBlockiv(program->glObject(), uniformBlockIndex,
                                      pname, indices.data());
        if (hasNewGLError()) {
            return scriptNull();
        }
        return createScriptValue(
            createTypedArray<Escargot::Uint32ArrayObjectRef>(
                scriptBindingInstance(),
                std::vector<GLuint>(indices.begin(), indices.end())));
    }
    case GL_UNIFORM_BLOCK_REFERENCED_BY_VERTEX_SHADER:
    case GL_UNIFORM_BLOCK_REFERENCED_BY_FRAGMENT_SHADER: {
        GLint params = 0;
        gl()->getActiveUniformBlockiv(program->glObject(), uniformBlockIndex,
                                      pname, &params);
        if (hasNewGLError()) {
            return scriptNull();
        }
        return createScriptValue(static_cast<bool>(params));
    }
    default:
        setGLError(GL_INVALID_ENUM);
        return scriptNull();
    }
}

String* WebGL2RenderingContext::getActiveUniformBlockName(
    WebGLProgram* program, GLuint uniformBlockIndex)
{
    ENTER_CONTEXT_SCOPE(nullptr);
    if (!validateProgramOrShader(program)) {
        return nullptr;
    }
    GLint linkStatus = 0;
    gl()->getProgramiv(program->glObject(), GL_LINK_STATUS, &linkStatus);
    if (linkStatus != GL_TRUE || program->linkFailed()) {
        setGLError(GL_INVALID_OPERATION);
        return nullptr;
    }
    GLint activeBlocks = 0;
    gl()->getProgramiv(program->glObject(), GL_ACTIVE_UNIFORM_BLOCKS,
                       &activeBlocks);
    if (activeBlocks < 0 ||
        uniformBlockIndex >= static_cast<GLuint>(activeBlocks)) {
        setGLError(GL_INVALID_VALUE);
        return nullptr;
    }
    GLint maxNameLength = 0;
    gl()->getActiveUniformBlockiv(program->glObject(), uniformBlockIndex,
                                  GL_UNIFORM_BLOCK_NAME_LENGTH, &maxNameLength);
    if (hasNewGLError() || maxNameLength == 0) {
        return nullptr;
    }
    std::vector<GLchar> name(maxNameLength);
    GLsizei length = 0;
    gl()->getActiveUniformBlockName(program->glObject(), uniformBlockIndex,
                                    maxNameLength, &length, name.data());
    if (hasNewGLError()) {
        return nullptr;
    }
    return String::fromUTF8(name.data(),
                            programNameFromDriver(name.data(), length));
}

void WebGL2RenderingContext::uniformBlockBinding(WebGLProgram* program,
                                                 GLuint uniformBlockIndex,
                                                 GLuint uniformBlockBinding)
{
    ENTER_CONTEXT_SCOPE();
    if (!validateProgramOrShader(program)) {
        return;
    }

    GLint maxBindings = 0;
    gl()->getIntegerv(GL_MAX_UNIFORM_BUFFER_BINDINGS, &maxBindings);
    if (uniformBlockBinding >= static_cast<GLuint>(maxBindings)) {
        setGLError(GL_INVALID_VALUE,
                   "uniformBlockBinding is greater than or equal to "
                   "MAX_UNIFORM_BUFFER_BINDINGS.");
        return;
    }

    gl()->uniformBlockBinding(program->glObject(), uniformBlockIndex,
                              uniformBlockBinding);
    program->setUniformBlockBinding(uniformBlockIndex, uniformBlockBinding);
}

Optional<GCAtomicVector<GLuint>> WebGL2RenderingContext::getUniformIndices(
    WebGLProgram* program, GCVector<String*> uniformNames)
{
    ENTER_CONTEXT_SCOPE(Optional<GCAtomicVector<GLuint>>());

    if (!validateProgramOrShader(program)) {
        return Optional<GCAtomicVector<GLuint>>();
    }

    size_t count = uniformNames.size();
    if (count == 0) {
        return GCAtomicVector<GLuint>();
    }

    std::vector<std::string> nameStrings;
    nameStrings.reserve(count);
    std::vector<const GLchar*> names;
    names.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        if (!uniformNames[i]) {
            return Optional<GCAtomicVector<GLuint>>();
        }
        nameStrings.push_back(programNameForDriver(uniformNames[i]));
        names.push_back(nameStrings.back().c_str());
    }

    GCAtomicVector<GLuint> indices;
    indices.resize(count);
    gl()->getUniformIndices(program->glObject(), count, names.data(),
                            indices.data());

    if (hasNewGLError()) {
        return Optional<GCAtomicVector<GLuint>>();
    }

    // Some drivers accept element names that do not name an active
    // uniform. Check indexed queries against the driver's reflected name.
    std::vector<GLchar> activeName;
    for (size_t i = 0; i < count; ++i) {
        const auto& query = nameStrings[i];
        if (indices[i] == GL_INVALID_INDEX ||
            query.find('[') == std::string::npos) {
            continue;
        }
        if (activeName.empty()) {
            GLint maxLength = 0;
            gl()->getProgramiv(program->glObject(),
                               GL_ACTIVE_UNIFORM_MAX_LENGTH, &maxLength);
            activeName.resize(maxLength);
        }
        GLsizei length = 0;
        GLint size;
        GLenum type;
        gl()->getActiveUniform(program->glObject(), indices[i],
                               activeName.size(), &length, &size, &type,
                               activeName.data());
        // An array can also be queried without its final "[0]".
        size_t nameLength = length;
        if (nameLength == query.size() + 3 &&
            std::strcmp(activeName.data() + query.size(), "[0]") == 0) {
            nameLength -= 3;
        }
        if (query.compare(0, query.size(), activeName.data(), nameLength) !=
            0) {
            indices[i] = GL_INVALID_INDEX;
        }
    }

    return indices;
}

ScriptValue WebGL2RenderingContext::getActiveUniforms(
    WebGLProgram* program, GCAtomicVector<GLuint> uniformIndices, GLenum pname)
{
    ENTER_CONTEXT_SCOPE(scriptNull());

    if (!validateProgramOrShader(program)) {
        return scriptNull();
    }
    switch (pname) {
    // sequence<GLboolean>
    case GL_UNIFORM_IS_ROW_MAJOR: {
        GLsizei count = uniformIndices.size();
        std::vector<GLint> values(count);
        gl()->getActiveUniformsiv(program->glObject(), count,
                                  uniformIndices.data(), pname, values.data());
        return createScriptValue(
            createArray(scriptBindingInstance(),
                        std::vector<bool>(values.begin(), values.end())));
    }
    // sequence<GLenum>
    case GL_UNIFORM_TYPE: {
        GLsizei count = uniformIndices.size();
        std::vector<GLint> values(count);
        gl()->getActiveUniformsiv(program->glObject(), count,
                                  uniformIndices.data(), pname, values.data());
        return createScriptValue(
            createTypedArray<Escargot::Uint32ArrayObjectRef>(
                scriptBindingInstance(),
                std::vector<GLenum>(values.begin(), values.end())));
    }
    // sequence<GLint>
    case GL_UNIFORM_ARRAY_STRIDE:
    case GL_UNIFORM_BLOCK_INDEX:
    case GL_UNIFORM_MATRIX_STRIDE:
    case GL_UNIFORM_OFFSET: {
        GLsizei count = uniformIndices.size();
        std::vector<GLint> values(count);
        gl()->getActiveUniformsiv(program->glObject(), count,
                                  uniformIndices.data(), pname, values.data());
        return createScriptValue(
            createTypedArray<Escargot::Int32ArrayObjectRef>(
                scriptBindingInstance(), values));
    }
    // sequence<GLuint>
    case GL_UNIFORM_SIZE: {
        GLsizei count = uniformIndices.size();
        std::vector<GLint> values(count);
        gl()->getActiveUniformsiv(program->glObject(), count,
                                  uniformIndices.data(), pname, values.data());
        return createScriptValue(
            createTypedArray<Escargot::Uint32ArrayObjectRef>(
                scriptBindingInstance(),
                std::vector<GLenum>(values.begin(), values.end())));
    }
    }
    setGLError(GL_INVALID_ENUM);
    return scriptNull();
}

WebGLVertexArrayObject* WebGL2RenderingContext::createVertexArray()
{
    ENTER_CONTEXT_SCOPE(nullptr);

    GLuint vao = 0;
    gl()->genVertexArrays(1, &vao);
    return new WebGLVertexArrayObject(scriptBindingInstance(), this, vao);
}

void WebGL2RenderingContext::deleteVertexArray(
    Optional<WebGLVertexArrayObject*> vertexArray)
{
    ENTER_CONTEXT_SCOPE();

    if (!vertexArray.hasValue()) {
        return;
    }

    WebGLVertexArrayObject* value = vertexArray.value();

    if (!isFromCurrentContext(value)) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    if (value->isDeleted()) {
        return;
    }

    GLuint vao = value->glObject();
    TRACE(WEBGL, KV(vao));
    bool isCurrent = (getState()->vertexArray() == vao);
    gl()->deleteVertexArrays(1, &vao);
    if (isCurrent) {
        gl()->bindVertexArray(0);
    }
    value->markDeleted();
    getState()->deleteVertexArray(vao);
}

GLboolean WebGL2RenderingContext::isVertexArray(
    Optional<WebGLVertexArrayObject*> vertexArray)
{
    ENTER_CONTEXT_SCOPE(false);

    if (!vertexArray.hasValue()) {
        return false;
    }

    WebGLVertexArrayObject* value = vertexArray.value();

    if (!isFromCurrentContext(value) || value->invalidated()) {
        return false;
    }

    if (!value->hasEverBound()) {
        return false;
    }

    return gl()->isVertexArray(value->glObject());
}

void WebGL2RenderingContext::bindVertexArray(
    Optional<WebGLVertexArrayObject*> array)
{
    ENTER_CONTEXT_SCOPE();

    if (!array.hasValue() || array.value() == nullptr) {
        gl()->bindVertexArray(0);
        getState()->setWebGLVertexArrayObject(nullptr);
        return;
    }

    WebGLVertexArrayObject* value = array.value();

    if (!isFromCurrentContext(value)) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    if (value->isDeleted()) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    TRACE(WEBGL, KV(value->glObject()));
    gl()->bindVertexArray(value->glObject());
    if (hasNewGLError()) {
        return;
    }
    value->setHasEverBound();
    getState()->setWebGLVertexArrayObject(value);
}

/* Query Objects */

WebGLQuery* WebGL2RenderingContext::createQuery()
{
    ENTER_CONTEXT_SCOPE(nullptr);
    GLuint query = 0;
    gl()->genQueries(1, &query);
    return new WebGLQuery(scriptBindingInstance(), this, query);
}

void WebGL2RenderingContext::deleteQuery(Optional<WebGLQuery*> query)
{
    ENTER_CONTEXT_SCOPE();
    if (!query.hasValue()) {
        return;
    }
    WebGLQuery* value = query.value();
    if (!isFromCurrentContext(value)) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }
    if (value->isDeleted()) {
        return;
    }
    GLuint id = value->glObject();
    gl()->deleteQueries(1, &id);
    value->markDeleted();

    if (m_activeQueryAnySamplesPassed == value) {
        m_activeQueryAnySamplesPassed = nullptr;
    }
    if (m_activeQueryAnySamplesPassedConservative == value) {
        m_activeQueryAnySamplesPassedConservative = nullptr;
    }
    if (m_activeQueryTransformFeedbackPrimitivesWritten == value) {
        m_activeQueryTransformFeedbackPrimitivesWritten = nullptr;
    }
}

GLboolean WebGL2RenderingContext::isQuery(Optional<WebGLQuery*> query)
{
    ENTER_CONTEXT_SCOPE(false);
    if (!query.hasValue()) {
        return false;
    }
    WebGLQuery* value = query.value();
    if (!isFromCurrentContext(value) || value->invalidated()) {
        return false;
    }
    if (!value->hasEverBeenBound()) {
        return false;
    }
    return gl()->isQuery(value->glObject());
}

void WebGL2RenderingContext::beginQuery(GLenum target, WebGLQuery* query)
{
    ENTER_CONTEXT_SCOPE();
    if (!query) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }
    if (!isFromCurrentContext(query)) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }
    if (query->isDeleted()) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }
    if (query->isActive()) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }
    if (query->hasEverBeenBound() && query->target() != target) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    WebGLQuery** activeSlot = nullptr;
    switch (target) {
    case GL_ANY_SAMPLES_PASSED:
        activeSlot = &m_activeQueryAnySamplesPassed;
        break;
    case GL_ANY_SAMPLES_PASSED_CONSERVATIVE:
        activeSlot = &m_activeQueryAnySamplesPassedConservative;
        break;
    case GL_TRANSFORM_FEEDBACK_PRIMITIVES_WRITTEN:
        activeSlot = &m_activeQueryTransformFeedbackPrimitivesWritten;
        break;
    default:
        setGLError(GL_INVALID_ENUM);
        return;
    }

    if (*activeSlot != nullptr) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    gl()->beginQuery(target, query->glObject());
    if (hasNewGLError()) {
        return;
    }

    query->setTarget(target);
    query->setHasEverBeenBound();
    query->setActive(true);
    query->setCanBeAvailable(false);
    *activeSlot = query;
}

void WebGL2RenderingContext::endQuery(GLenum target)
{
    ENTER_CONTEXT_SCOPE();
    WebGLQuery** activeSlot = nullptr;
    switch (target) {
    case GL_ANY_SAMPLES_PASSED:
        activeSlot = &m_activeQueryAnySamplesPassed;
        break;
    case GL_ANY_SAMPLES_PASSED_CONSERVATIVE:
        activeSlot = &m_activeQueryAnySamplesPassedConservative;
        break;
    case GL_TRANSFORM_FEEDBACK_PRIMITIVES_WRITTEN:
        activeSlot = &m_activeQueryTransformFeedbackPrimitivesWritten;
        break;
    default:
        setGLError(GL_INVALID_ENUM);
        return;
    }

    if (*activeSlot == nullptr) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    gl()->endQuery(target);
    if (hasNewGLError()) {
        return;
    }

    WebGLQuery* q = *activeSlot;
    q->setActive(false);
    *activeSlot = nullptr;

    if (Window* window = ownerWindow()) {
        window->requestAnimationFrame(
            [](void* data) {
                WebGLQuery* query = static_cast<WebGLQuery*>(data);
                query->setCanBeAvailable(true);
            },
            q);
    } else {
        q->setCanBeAvailable(true);
    }
}

WebGLQuery* WebGL2RenderingContext::getQuery(GLenum target, GLenum pname)
{
    ENTER_CONTEXT_SCOPE(nullptr);
    if (pname != GL_CURRENT_QUERY) {
        setGLError(GL_INVALID_ENUM);
        return nullptr;
    }
    switch (target) {
    case GL_ANY_SAMPLES_PASSED:
        return m_activeQueryAnySamplesPassed;
    case GL_ANY_SAMPLES_PASSED_CONSERVATIVE:
        return m_activeQueryAnySamplesPassedConservative;
    case GL_TRANSFORM_FEEDBACK_PRIMITIVES_WRITTEN:
        return m_activeQueryTransformFeedbackPrimitivesWritten;
    default:
        setGLError(GL_INVALID_ENUM);
        return nullptr;
    }
}

ScriptValue WebGL2RenderingContext::getQueryParameter(WebGLQuery* query,
                                                      GLenum pname)
{
    ENTER_CONTEXT_SCOPE(scriptNull());
    if (!query || !isFromCurrentContext(query) || query->isDeleted()) {
        setGLError(GL_INVALID_OPERATION);
        return scriptNull();
    }
    if (!query->hasEverBeenBound() || query->isActive()) {
        setGLError(GL_INVALID_OPERATION);
        return scriptNull();
    }

    switch (pname) {
    case GL_QUERY_RESULT_AVAILABLE: {
        if (!query->canBeAvailable()) {
            return createScriptValue(false);
        }
        GLuint available = 0;
        gl()->getQueryObjectuiv(query->glObject(), GL_QUERY_RESULT_AVAILABLE,
                                &available);
        if (hasNewGLError()) {
            return scriptNull();
        }
        return createScriptValue(available == GL_TRUE);
    }
    case GL_QUERY_RESULT: {
        GLuint result = 0;
        gl()->getQueryObjectuiv(query->glObject(), GL_QUERY_RESULT, &result);
        if (hasNewGLError()) {
            return scriptNull();
        }
        return createScriptValue(static_cast<double>(result));
    }
    default:
        setGLError(GL_INVALID_ENUM);
        return scriptNull();
    }
}

/* Sampler Objects */

WebGLSampler* WebGL2RenderingContext::createSampler()
{
    ENTER_CONTEXT_SCOPE(nullptr);
    GLuint sampler = 0;
    gl()->genSamplers(1, &sampler);
    return new WebGLSampler(scriptBindingInstance(), this, sampler);
}

void WebGL2RenderingContext::deleteSampler(Optional<WebGLSampler*> sampler)
{
    ENTER_CONTEXT_SCOPE();
    if (!sampler.hasValue()) {
        return;
    }
    WebGLSampler* value = sampler.value();
    if (!isFromCurrentContext(value)) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }
    if (value->isDeleted()) {
        return;
    }
    GLuint id = value->glObject();
    gl()->deleteSamplers(1, &id);
    value->markDeleted();

    for (size_t i = 0; i < m_samplerBindings.size(); ++i) {
        if (m_samplerBindings[i] == value) {
            gl()->bindSampler(static_cast<GLuint>(i), 0);
            m_samplerBindings[i] = nullptr;
        }
    }
}

GLboolean WebGL2RenderingContext::isSampler(Optional<WebGLSampler*> sampler)
{
    ENTER_CONTEXT_SCOPE(false);
    if (!sampler.hasValue()) {
        return false;
    }
    WebGLSampler* value = sampler.value();
    if (!isFromCurrentContext(value) || value->invalidated()) {
        return false;
    }
    return !value->isDeleted();
}

void WebGL2RenderingContext::bindSampler(GLuint unit,
                                         Optional<WebGLSampler*> sampler)
{
    ENTER_CONTEXT_SCOPE();
    GLint maxUnits = 0;
    gl()->getIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, &maxUnits);
    if (maxUnits <= 0) {
        maxUnits = 32;
    }
    if (unit >= static_cast<GLuint>(maxUnits)) {
        setGLError(GL_INVALID_VALUE);
        return;
    }

    if (sampler.hasValue()) {
        WebGLSampler* value = sampler.value();
        if (!isFromCurrentContext(value)) {
            setGLError(GL_INVALID_OPERATION);
            return;
        }
        if (value->isDeleted()) {
            setGLError(GL_INVALID_OPERATION);
            return;
        }

        gl()->bindSampler(unit, value->glObject());
        if (hasNewGLError()) {
            return;
        }
        if (unit >= m_samplerBindings.size()) {
            m_samplerBindings.resize(unit + 1);
        }
        m_samplerBindings[unit] = value;
    } else {
        gl()->bindSampler(unit, 0);
        if (hasNewGLError()) {
            return;
        }
        if (unit < m_samplerBindings.size()) {
            m_samplerBindings[unit] = nullptr;
        }
    }
}

void WebGL2RenderingContext::samplerParameteri(WebGLSampler* sampler,
                                               GLenum pname, GLint param)
{
    ENTER_CONTEXT_SCOPE();
    samplerParameteriImpl(sampler, pname, param);
}

void WebGL2RenderingContext::samplerParameteriImpl(WebGLSampler* sampler,
                                                   GLenum pname, GLint param)
{
    if (!sampler || !isFromCurrentContext(sampler) || sampler->isDeleted()) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    // EXT_texture_filter_anisotropic takes samplers in WebGL 2.
    if (pname == GL_TEXTURE_MAX_ANISOTROPY_EXT &&
        !isExtensionEnabled("EXT_texture_filter_anisotropic")) {
        setGLError(GL_INVALID_ENUM);
        return;
    }

    switch (pname) {
    case GL_TEXTURE_WRAP_S:
    case GL_TEXTURE_WRAP_T:
    case GL_TEXTURE_WRAP_R:
        if (param != GL_REPEAT && param != GL_CLAMP_TO_EDGE &&
            param != GL_MIRRORED_REPEAT) {
            setGLError(GL_INVALID_ENUM);
            return;
        }
        break;
    case GL_TEXTURE_MAG_FILTER:
        if (param != GL_NEAREST && param != GL_LINEAR) {
            setGLError(GL_INVALID_ENUM);
            return;
        }
        break;
    case GL_TEXTURE_MIN_FILTER:
        if (param != GL_NEAREST && param != GL_LINEAR &&
            param != GL_NEAREST_MIPMAP_NEAREST &&
            param != GL_LINEAR_MIPMAP_NEAREST &&
            param != GL_NEAREST_MIPMAP_LINEAR &&
            param != GL_LINEAR_MIPMAP_LINEAR) {
            setGLError(GL_INVALID_ENUM);
            return;
        }
        break;
    case GL_TEXTURE_COMPARE_MODE:
        if (param != GL_NONE && param != GL_COMPARE_REF_TO_TEXTURE) {
            setGLError(GL_INVALID_ENUM);
            return;
        }
        break;
    case GL_TEXTURE_COMPARE_FUNC:
        if (param != GL_LEQUAL && param != GL_GEQUAL && param != GL_LESS &&
            param != GL_GREATER && param != GL_EQUAL && param != GL_NOTEQUAL &&
            param != GL_ALWAYS && param != GL_NEVER) {
            setGLError(GL_INVALID_ENUM);
            return;
        }
        break;
    case GL_TEXTURE_MAX_ANISOTROPY_EXT:
    case GL_TEXTURE_MIN_LOD:
    case GL_TEXTURE_MAX_LOD:
        break;
    default:
        setGLError(GL_INVALID_ENUM);
        return;
    }

    gl()->samplerParameteri(sampler->glObject(), pname, param);
    // Validated above, so the driver takes it.
    if (pname == GL_TEXTURE_MIN_FILTER) {
        sampler->setMinFilter(param);
    } else if (pname == GL_TEXTURE_MAG_FILTER) {
        sampler->setMagFilterIsNearest(param == GL_NEAREST);
    } else if (pname == GL_TEXTURE_COMPARE_MODE) {
        sampler->setComparesDepth(param == GL_COMPARE_REF_TO_TEXTURE);
    }
}

GLenum WebGL2RenderingContext::samplerMinFilter(
    GLuint unit, const WebGLTexture* texture) const
{
    if (unit < m_samplerBindings.size() && m_samplerBindings[unit]) {
        return m_samplerBindings[unit]->minFilter();
    }
    return texture->minFilter();
}

bool WebGL2RenderingContext::samplerMatchesTexture(
    GLuint unit, GLenum type, const WebGLTexture* texture) const
{
    const GLenum face = texture->target() == GL_TEXTURE_CUBE_MAP
                            ? GL_TEXTURE_CUBE_MAP_POSITIVE_X
                            : texture->target();
    // Immutable storage has one internal format across all its levels,
    // including when TEXTURE_BASE_LEVEL is clamped to the storage.
    const auto* image = texture->getImageLevelInfo(
        face, texture->isImmutable() ? 0 : texture->baseLevel());
    if (!image) {
        return true;
    }
    const GLenum format = image->internalFormat;
    switch (type) {
    case GL_INT_SAMPLER_2D:
    case GL_INT_SAMPLER_3D:
    case GL_INT_SAMPLER_CUBE:
    case GL_INT_SAMPLER_2D_ARRAY:
        return WebGLFramebuffer::isSignedIntegerInternalFormat(format);
    case GL_UNSIGNED_INT_SAMPLER_2D:
    case GL_UNSIGNED_INT_SAMPLER_3D:
    case GL_UNSIGNED_INT_SAMPLER_CUBE:
    case GL_UNSIGNED_INT_SAMPLER_2D_ARRAY:
        return WebGLFramebuffer::isUnsignedIntegerInternalFormat(format);
    }

    const bool shadow = type == GL_SAMPLER_2D_SHADOW ||
                        type == GL_SAMPLER_CUBE_SHADOW ||
                        type == GL_SAMPLER_2D_ARRAY_SHADOW;
    switch (format) {
    case GL_DEPTH_COMPONENT:
    case GL_DEPTH_STENCIL:
    case GL_DEPTH_COMPONENT16:
    case GL_DEPTH_COMPONENT24:
    case GL_DEPTH_COMPONENT32F:
    case GL_DEPTH24_STENCIL8:
    case GL_DEPTH32F_STENCIL8: {
        const WebGLSampler* sampler =
            unit < m_samplerBindings.size() ? m_samplerBindings[unit] : nullptr;
        return shadow ==
               (sampler ? sampler->comparesDepth() : texture->comparesDepth());
    }
    default:
        return !shadow && !WebGLFramebuffer::isIntegerInternalFormat(format);
    }
}

bool WebGL2RenderingContext::isIncompleteForWebGL2(GLuint unit,
                                                   const WebGLTexture* texture)
{
    const GLenum face = texture->target() == GL_TEXTURE_CUBE_MAP
                            ? GL_TEXTURE_CUBE_MAP_POSITIVE_X
                            : texture->target();
    const auto* image = texture->getImageLevelInfo(
        face, texture->isImmutable() ? 0 : texture->baseLevel());
    if (!image) {
        return false;
    }
    const WebGLSampler* sampler =
        unit < m_samplerBindings.size() ? m_samplerBindings[unit] : nullptr;
    const GLenum minFilter =
        sampler ? sampler->minFilter() : texture->minFilter();
    const bool magNearest =
        sampler ? sampler->magFilterIsNearest() : texture->magFilterIsNearest();
    if (magNearest &&
        (minFilter == GL_NEAREST || minFilter == GL_NEAREST_MIPMAP_NEAREST)) {
        return false;
    }
    switch (image->internalFormat) {
    case GL_R32F:
    case GL_RG32F:
    case GL_RGB32F:
    case GL_RGBA32F:
        return !isExtensionEnabled("OES_texture_float_linear");
    case GL_DEPTH_COMPONENT:
    case GL_DEPTH_STENCIL:
    case GL_DEPTH_COMPONENT16:
    case GL_DEPTH_COMPONENT24:
    case GL_DEPTH_COMPONENT32F:
    case GL_DEPTH24_STENCIL8:
    case GL_DEPTH32F_STENCIL8:
        return !(sampler ? sampler->comparesDepth() : texture->comparesDepth());
    default:
        return false;
    }
}

void WebGL2RenderingContext::samplerParameterf(WebGLSampler* sampler,
                                               GLenum pname, GLfloat param)
{
    ENTER_CONTEXT_SCOPE();
    if (!sampler || !isFromCurrentContext(sampler) || sampler->isDeleted()) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    if (pname == GL_TEXTURE_MAX_ANISOTROPY_EXT &&
        !isExtensionEnabled("EXT_texture_filter_anisotropic")) {
        setGLError(GL_INVALID_ENUM);
        return;
    }

    switch (pname) {
    case GL_TEXTURE_MAX_ANISOTROPY_EXT:
    case GL_TEXTURE_MIN_LOD:
    case GL_TEXTURE_MAX_LOD:
        break;
    case GL_TEXTURE_WRAP_S:
    case GL_TEXTURE_WRAP_T:
    case GL_TEXTURE_WRAP_R:
    case GL_TEXTURE_MAG_FILTER:
    case GL_TEXTURE_MIN_FILTER:
    case GL_TEXTURE_COMPARE_MODE:
    case GL_TEXTURE_COMPARE_FUNC:
        samplerParameteriImpl(sampler, pname, static_cast<GLint>(param));
        return;
    default:
        setGLError(GL_INVALID_ENUM);
        return;
    }

    gl()->samplerParameterf(sampler->glObject(), pname, param);
}

ScriptValue WebGL2RenderingContext::getSamplerParameter(WebGLSampler* sampler,
                                                        GLenum pname)
{
    ENTER_CONTEXT_SCOPE(scriptNull());
    if (!sampler || !isFromCurrentContext(sampler) || sampler->isDeleted()) {
        setGLError(GL_INVALID_OPERATION);
        return scriptNull();
    }

    if (pname == GL_TEXTURE_MAX_ANISOTROPY_EXT &&
        !isExtensionEnabled("EXT_texture_filter_anisotropic")) {
        setGLError(GL_INVALID_ENUM);
        return scriptNull();
    }

    switch (pname) {
    case GL_TEXTURE_MAX_ANISOTROPY_EXT:
    case GL_TEXTURE_MIN_LOD:
    case GL_TEXTURE_MAX_LOD: {
        GLfloat param = 0.0f;
        gl()->getSamplerParameterfv(sampler->glObject(), pname, &param);
        if (hasNewGLError()) {
            return scriptNull();
        }
        return createScriptValue(static_cast<double>(param));
    }
    case GL_TEXTURE_WRAP_S:
    case GL_TEXTURE_WRAP_T:
    case GL_TEXTURE_WRAP_R:
    case GL_TEXTURE_MAG_FILTER:
    case GL_TEXTURE_MIN_FILTER:
    case GL_TEXTURE_COMPARE_MODE:
    case GL_TEXTURE_COMPARE_FUNC: {
        GLint param = 0;
        gl()->getSamplerParameteriv(sampler->glObject(), pname, &param);
        if (hasNewGLError()) {
            return scriptNull();
        }
        return createScriptValue(static_cast<GLenum>(param));
    }
    default:
        setGLError(GL_INVALID_ENUM);
        return scriptNull();
    }
}

/* Transform Feedback */

WebGLTransformFeedback* WebGL2RenderingContext::createTransformFeedback()
{
    ENTER_CONTEXT_SCOPE(nullptr);
    GLuint tf = 0;
    gl()->genTransformFeedbacks(1, &tf);
    return new WebGLTransformFeedback(scriptBindingInstance(), this, tf);
}

void WebGL2RenderingContext::deleteTransformFeedback(
    Optional<WebGLTransformFeedback*> tf)
{
    ENTER_CONTEXT_SCOPE();
    if (!tf.hasValue()) {
        return;
    }
    WebGLTransformFeedback* value = tf.value();
    if (!isFromCurrentContext(value)) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }
    if (value->isDeleted()) {
        return;
    }

    if (value->isActive()) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    GLuint id = value->glObject();
    gl()->deleteTransformFeedbacks(1, &id);
    value->markDeleted();
    // A deleted transform feedback object has no contents (OpenGL ES 3.0.6
    // §2.15.1), so a wrapper the page keeps holds no buffer either.
    value->bufferBindings().clear();

    if (m_boundTransformFeedback == value) {
        gl()->bindTransformFeedback(GL_TRANSFORM_FEEDBACK, 0);
        m_boundTransformFeedback = nullptr;
    }
}

GLboolean WebGL2RenderingContext::isTransformFeedback(
    Optional<WebGLTransformFeedback*> tf)
{
    ENTER_CONTEXT_SCOPE(false);
    if (!tf.hasValue()) {
        return false;
    }
    WebGLTransformFeedback* value = tf.value();
    if (!isFromCurrentContext(value) || value->invalidated()) {
        return false;
    }
    if (!value->hasEverBeenBound()) {
        return false;
    }
    return gl()->isTransformFeedback(value->glObject());
}

void WebGL2RenderingContext::bindTransformFeedback(
    GLenum target, Optional<WebGLTransformFeedback*> tf)
{
    ENTER_CONTEXT_SCOPE();
    if (target != GL_TRANSFORM_FEEDBACK) {
        setGLError(GL_INVALID_ENUM);
        return;
    }

    if (m_boundTransformFeedback && m_boundTransformFeedback->isActive() &&
        !m_boundTransformFeedback->isPaused()) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    if (tf.hasValue()) {
        WebGLTransformFeedback* value = tf.value();
        if (!isFromCurrentContext(value)) {
            setGLError(GL_INVALID_OPERATION);
            return;
        }
        if (value->isDeleted()) {
            setGLError(GL_INVALID_OPERATION);
            return;
        }

        gl()->bindTransformFeedback(target, value->glObject());
        if (hasNewGLError()) {
            return;
        }
        value->setHasEverBeenBound();
        m_boundTransformFeedback = value;
    } else {
        gl()->bindTransformFeedback(target, 0);
        if (hasNewGLError()) {
            return;
        }
        m_boundTransformFeedback = nullptr;
    }
}

void WebGL2RenderingContext::beginTransformFeedback(GLenum primitiveMode)
{
    ENTER_CONTEXT_SCOPE();
    if (primitiveMode != GL_POINTS && primitiveMode != GL_LINES &&
        primitiveMode != GL_TRIANGLES) {
        setGLError(GL_INVALID_ENUM);
        return;
    }

    Optional<WebGLProgram*> prog = getState()->webGLProgram();
    if (!prog.hasValue() || prog.value() == nullptr ||
        prog.value()->isDeleted()) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    // WebGL 2 forbids duplicate output buffers even for disjoint ranges
    // or binding points not used by the current program.
    const auto& bindings = transformFeedbackBufferBindings();
    for (size_t i = 0; i < bindings.size(); ++i) {
        if (!bindings[i]) {
            continue;
        }
        for (size_t j = 0; j < i; ++j) {
            if (bindings[j] && bindings[j]->buffer == bindings[i]->buffer) {
                setGLError(GL_INVALID_OPERATION);
                return;
            }
        }
    }

    if (m_boundTransformFeedback && m_boundTransformFeedback->isActive()) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }
    // Preserve earlier GL errors before recording this state transition.
    while (hasNewGLError()) {
    }
    gl()->beginTransformFeedback(primitiveMode);
    if (hasNewGLError()) {
        return;
    }
    m_activeTransformFeedbacks.push_back(m_boundTransformFeedback);
    if (m_boundTransformFeedback) {
        m_boundTransformFeedback->setActive(true);
        m_boundTransformFeedback->setPaused(false);
        m_boundTransformFeedback->setPrimitiveMode(primitiveMode);
        m_boundTransformFeedback->setRecordedVertices(0);
        m_boundTransformFeedback->setProgram(prog.value());
    } else {
        m_transformFeedbackPrimitiveMode = primitiveMode;
        m_transformFeedbackRecordedVertices = 0;
    }
}

void WebGL2RenderingContext::endTransformFeedback()
{
    ENTER_CONTEXT_SCOPE();
    auto active =
        std::find(m_activeTransformFeedbacks.begin(),
                  m_activeTransformFeedbacks.end(), m_boundTransformFeedback);
    if (active == m_activeTransformFeedbacks.end()) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }
    // Preserve earlier GL errors before recording this state transition.
    while (hasNewGLError()) {
    }
    gl()->endTransformFeedback();
    if (hasNewGLError()) {
        return;
    }
    m_activeTransformFeedbacks.erase(active);
    if (m_boundTransformFeedback) {
        m_boundTransformFeedback->setActive(false);
        m_boundTransformFeedback->setPaused(false);
        m_boundTransformFeedback->setProgram(nullptr);
    }
}

void WebGL2RenderingContext::pauseTransformFeedback()
{
    ENTER_CONTEXT_SCOPE();
    if (m_boundTransformFeedback) {
        if (!m_boundTransformFeedback->isActive() ||
            m_boundTransformFeedback->isPaused()) {
            setGLError(GL_INVALID_OPERATION);
            return;
        }
        gl()->pauseTransformFeedback();
        if (hasNewGLError()) {
            return;
        }
        m_boundTransformFeedback->setPaused(true);
    } else {
        gl()->pauseTransformFeedback();
    }
}

void WebGL2RenderingContext::resumeTransformFeedback()
{
    ENTER_CONTEXT_SCOPE();
    if (m_boundTransformFeedback) {
        if (!m_boundTransformFeedback->isActive() ||
            !m_boundTransformFeedback->isPaused()) {
            setGLError(GL_INVALID_OPERATION);
            return;
        }
        Optional<WebGLProgram*> prog = getState()->webGLProgram();
        if (!prog.hasValue() ||
            prog.value() != m_boundTransformFeedback->program()) {
            setGLError(GL_INVALID_OPERATION);
            return;
        }
        gl()->resumeTransformFeedback();
        if (hasNewGLError()) {
            return;
        }
        m_boundTransformFeedback->setPaused(false);
    } else {
        gl()->resumeTransformFeedback();
    }
}

WebGLActiveInfo* WebGL2RenderingContext::getTransformFeedbackVarying(
    WebGLProgram* program, GLuint index)
{
    ENTER_CONTEXT_SCOPE(nullptr);
    if (!validateProgramOrShader(program)) {
        return nullptr;
    }

    GLint maxVaryings = 0;
    gl()->getProgramiv(program->glObject(), GL_TRANSFORM_FEEDBACK_VARYINGS,
                       &maxVaryings);
    if (index >= static_cast<GLuint>(maxVaryings)) {
        setGLError(GL_INVALID_VALUE);
        return nullptr;
    }

    GLint maxLen = 0;
    gl()->getProgramiv(program->glObject(),
                       GL_TRANSFORM_FEEDBACK_VARYING_MAX_LENGTH, &maxLen);
    if (maxLen <= 0) {
        maxLen = 256;
    }

    std::vector<char> nameBuffer(maxLen + 1, 0);
    GLsizei length = 0;
    GLsizei size = 0;
    GLenum type = 0;

    gl()->getTransformFeedbackVarying(program->glObject(), index, maxLen,
                                      &length, &size, &type, nameBuffer.data());
    if (hasNewGLError()) {
        return nullptr;
    }

    length = programNameFromDriver(nameBuffer.data(), length);
    return new WebGLActiveInfo(
        scriptBindingInstance(), size, type,
        String::createASCIIString(nameBuffer.data(), length));
}

// WebGL2RenderingContextOverloads

bool WebGL2RenderingContext::isTransformFeedbackActiveUnpaused()
{
    if (m_boundTransformFeedback) {
        return m_boundTransformFeedback->isActive() &&
               !m_boundTransformFeedback->isPaused();
    }
    if (std::find(m_activeTransformFeedbacks.begin(),
                  m_activeTransformFeedbacks.end(),
                  nullptr) == m_activeTransformFeedbacks.end()) {
        return false;
    }
    GLboolean paused = GL_FALSE;
    gl()->getBooleanv(GL_TRANSFORM_FEEDBACK_PAUSED, &paused);
    return !paused;
}

// OpenGL ES 3.0.6 §2.15.2: the draw mode is the primitiveMode, and every
// buffer has room for the whole primitives it records.
bool WebGL2RenderingContext::validateTransformFeedbackDraw(
    GLenum mode, GLsizei count, GLsizei instanceCount)
{
    WebGLProgram* program = getState()->webGLProgram().valueOrNull();
    if (!program || count < 0 || instanceCount < 0 ||
        !isTransformFeedbackActiveUnpaused()) {
        return true;
    }
    WebGLTransformFeedback* tf = m_boundTransformFeedback;
    if (mode != (tf ? tf->primitiveMode() : m_transformFeedbackPrimitiveMode)) {
        setGLError(GL_INVALID_OPERATION,
                   "draw: mode is not the transform feedback primitiveMode");
        return false;
    }
    uint64_t perPrimitive = 1;
    if (mode == GL_LINES) {
        perPrimitive = 2;
    } else if (mode == GL_TRIANGLES) {
        perPrimitive = 3;
    }
    const uint64_t perInstance =
        static_cast<uint64_t>(count) / perPrimitive * perPrimitive;
    const uint64_t recorded =
        (tf ? tf->recordedVertices() : m_transformFeedbackRecordedVertices) +
        perInstance * static_cast<uint64_t>(instanceCount);
    const auto& strides = program->transformFeedbackStrides();
    const auto& bindings = transformFeedbackBufferBindings();
    for (size_t i = 0; i < strides.size() && i < bindings.size(); ++i) {
        const IndexedBufferBinding* binding = bindings[i];
        if (!binding || !binding->buffer || !strides[i]) {
            continue;
        }
        // A range reaching past the buffer ends with it.
        int64_t bytes = binding->buffer->byteLength() - binding->offset;
        if (binding->isRange) {
            bytes = std::min<int64_t>(bytes, binding->size);
        }
        const uint64_t room =
            static_cast<uint64_t>(std::max<int64_t>(bytes, 0)) / strides[i];
        if (recorded > room) {
            setGLError(GL_INVALID_OPERATION,
                       "draw: a transform feedback buffer is too small");
            return false;
        }
    }
    if (tf) {
        tf->setRecordedVertices(recorded);
    } else {
        m_transformFeedbackRecordedVertices = recorded;
    }
    return true;
}

bool WebGL2RenderingContext::validateDrawCallBuffers()
{
    Optional<WebGLProgram*> maybeProg = getState()->webGLProgram();
    if (!maybeProg.hasValue() || !maybeProg.value()) {
        return true;
    }

    WebGLProgram* program = maybeProg.value();
    const auto& outputs = transformFeedbackBufferBindings();
    if (!outputs.empty()) {
        const uint32_t inputs =
            getState()->arraysEnabled() & program->attribLocations();
        const size_t written = isTransformFeedbackActiveUnpaused()
                                   ? program->transformFeedbackBufferCount()
                                   : 0;
        for (size_t i = 0; i < outputs.size(); ++i) {
            if (!outputs[i]) {
                continue;
            }
            auto* buffer = outputs[i]->buffer;
            // Capturing uses the output even if no draw input reads it.
            if (i < written
                    ? hasNonFeedbackBinding(buffer)
                    : getState()->hasVertexAttribBuffer(buffer, inputs)) {
                setGLError(
                    GL_INVALID_OPERATION,
                    "draw: Transform feedback buffer has another binding");
                return false;
            }
        }
    }

    const auto& blocks = program->uniformBlocks();
    for (size_t i = 0; i < blocks.size(); i++) {
        GLint dataSize = blocks[i].dataSize;
        if (dataSize <= 0) {
            continue;
        }

        GLint binding = blocks[i].binding;
        if (binding < 0 ||
            static_cast<size_t>(binding) >= m_uniformBufferBindings.size() ||
            m_uniformBufferBindings[binding] == nullptr ||
            m_uniformBufferBindings[binding]->buffer == nullptr ||
            m_uniformBufferBindings[binding]->buffer->isDeleted()) {
            setGLError(GL_INVALID_OPERATION,
                       "draw: UniformBlock is not backed by a buffer.");
            return false;
        }

        IndexedBufferBinding* b = m_uniformBufferBindings[binding];
        if (containsIndexedBuffer(outputs, b->buffer)) {
            setGLError(GL_INVALID_OPERATION,
                       "draw: Uniform block reads a transform feedback buffer");
            return false;
        }
        WebGLsizeiptr totalBufferSize = b->buffer->byteLength();

        if (totalBufferSize == 0) {
            setGLError(GL_INVALID_OPERATION,
                       "draw: UniformBlock is backed by a buffer with no "
                       "data store.");
            return false;
        }

        WebGLsizeiptr effectiveSize = b->isRange ? b->size : totalBufferSize;
        if (effectiveSize < dataSize) {
            setGLError(GL_INVALID_OPERATION,
                       "draw: bound UNIFORM_BUFFER size is smaller than "
                       "active uniform block data size.");
            return false;
        }
    }
    return true;
}

void WebGL2RenderingContext::adjustShaderSourceForDriver(std::string& str)
{
    if (str.find("layout(packed)") != std::string::npos ||
        str.find("layout (packed)") != std::string::npos ||
        str.find("layout(shared)") != std::string::npos ||
        str.find("layout (shared)") != std::string::npos) {
        str = "#error WebGL2 does not allow packed or shared layouts\n" + str;
    }

    // WebGL2 uniform blocks default to std140 layout if unspecified.
    // If layout(...) is missing before "uniform BlockName {", inject
    // "layout(std140) ".
    std::string result;
    size_t lastPos = 0;
    size_t pos = 0;

    while ((pos = str.find("uniform", pos)) != std::string::npos) {
        // Check word boundary before "uniform"
        if (pos > 0 && (isalnum(str[pos - 1]) || str[pos - 1] == '_')) {
            pos += 7;
            continue;
        }

        // Must be followed by whitespace
        size_t afterUniform = pos + 7;
        if (afterUniform >= str.size() ||
            !(str[afterUniform] == ' ' || str[afterUniform] == '\t' ||
              str[afterUniform] == '\r' || str[afterUniform] == '\n')) {
            pos += 7;
            continue;
        }

        // Skip whitespace to find blockName
        size_t nameStart = afterUniform;
        while (nameStart < str.size() &&
               (str[nameStart] == ' ' || str[nameStart] == '\t' ||
                str[nameStart] == '\r' || str[nameStart] == '\n')) {
            nameStart++;
        }

        // Parse identifier
        size_t nameEnd = nameStart;
        while (nameEnd < str.size() &&
               (isalnum(str[nameEnd]) || str[nameEnd] == '_')) {
            nameEnd++;
        }

        // "uniform struct {" declares a struct uniform, not a block.
        if (nameEnd == nameStart ||
            str.compare(nameStart, nameEnd - nameStart, "struct") == 0) {
            pos += 7;
            continue;
        }

        // Skip whitespace after blockName
        size_t bracePos = nameEnd;
        while (bracePos < str.size() &&
               (str[bracePos] == ' ' || str[bracePos] == '\t' ||
                str[bracePos] == '\r' || str[bracePos] == '\n')) {
            bracePos++;
        }

        // Must be '{' for uniform block
        if (bracePos >= str.size() || str[bracePos] != '{') {
            pos = nameEnd;
            continue;
        }

        // Check if layout(...) exists before "uniform"
        bool hasLayout = false;
        size_t p = pos;
        while (p > 0 && (str[p - 1] == ' ' || str[p - 1] == '\t' ||
                         str[p - 1] == '\r' || str[p - 1] == '\n')) {
            p--;
        }
        if (p > 0 && str[p - 1] == ')') {
            int depth = 1;
            size_t q = p - 1;
            while (q > 0 && depth > 0) {
                q--;
                if (str[q] == ')')
                    depth++;
                else if (str[q] == '(')
                    depth--;
            }
            if (depth == 0) {
                size_t w = q;
                while (w > 0 && (str[w - 1] == ' ' || str[w - 1] == '\t'))
                    w--;
                if (w >= 6 && str.substr(w - 6, 6) == "layout") {
                    hasLayout = true;
                }
            }
        }

        result.append(str, lastPos, pos - lastPos);
        if (!hasLayout) {
            result += "layout(std140) ";
        }
        result.append(str, pos, (bracePos + 1) - pos);
        lastPos = bracePos + 1;
        pos = lastPos;
    }
    result.append(str, lastPos, str.length() - lastPos);
    str = result;
}

void WebGL2RenderingContext::drawRangeElements(GLenum mode, GLuint start,
                                               GLuint end, GLsizei count,
                                               GLenum type, WebGLintptr offset)
{
    // OpenGL ES 3.0.6 §2.9.3 keeps end < start an error; otherwise WebGL 2.0
    // lets the range be ignored and the call be drawElements, so a range the
    // indices do not respect never reaches a driver that trusts it.
    if (end < start) {
        setGLError(GL_INVALID_VALUE, "drawRangeElements: end < start");
        return;
    }
    // drawElements opens the context scope (WEBGL.md §5.1).
    WebGLRenderingContext::drawElements(mode, count, type, offset);
}

// The destination pixels [lo, hi) on one axis whose centres map into [0, size)
// of the source: d0 + (sigma - s0) * q / p - 1/2, sigma = 0 and size, rounded
// up when the axis keeps its direction and down plus one when it flips. Both
// ends stay within the destination rectangle, lo <= hi.
static void blitDestinationRange(int64_t s0, int64_t s1, int64_t d0, int64_t d1,
                                 int64_t size, int64_t& lo, int64_t& hi)
{
    const int64_t p = s1 - s0;
    const int64_t q = d1 - d0;
    const bool flips = (p < 0) != (q < 0);
    auto edge = [&](int64_t sigma) {
        int64_t num = (sigma - s0) * q;
        int64_t den = p;
        if (den < 0) {
            num = -num;
            den = -den;
        }
        int64_t quot = num / den;
        int64_t rem = num % den;
        if (rem < 0) {
            --quot;
            rem += den;
        }
        return d0 + quot + ((flips ? 2 * rem >= den : 2 * rem > den) ? 1 : 0);
    };
    const int64_t dMin = std::min(d0, d1);
    const int64_t dMax = std::max(d0, d1);
    lo = std::min(std::max(flips ? edge(size) : edge(0), dMin), dMax);
    hi = std::max(std::min(flips ? edge(0) : edge(size), dMax), lo);
}

void WebGL2RenderingContext::blitFramebuffer(GLint srcX0, GLint srcY0,
                                             GLint srcX1, GLint srcY1,
                                             GLint dstX0, GLint dstY0,
                                             GLint dstX1, GLint dstY1,
                                             GLbitfield mask, GLenum filter)
{
    ENTER_CONTEXT_SCOPE();
    completePendingJobs();

    if (filter != GL_NEAREST && filter != GL_LINEAR) {
        setGLError(GL_INVALID_ENUM, "filter must be GL_NEAREST or GL_LINEAR.");
        return;
    }

    if ((mask & ~(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT |
                  GL_STENCIL_BUFFER_BIT)) != 0) {
        setGLError(GL_INVALID_VALUE, "invalid mask bitfield.");
        return;
    }

    // WebGL 2.0 "blitFramebuffer rectangle width/height limitations"; it also
    // bounds the arithmetic of blitDestinationRange().
    for (int64_t extent : { int64_t(srcX1) - srcX0, int64_t(srcY1) - srcY0,
                            int64_t(dstX1) - dstX0, int64_t(dstY1) - dstY0 }) {
        if (extent > INT32_MAX || extent < -INT32_MAX) {
            setGLError(GL_INVALID_VALUE,
                       "rectangle width or height overflows GLint");
            return;
        }
    }

    if (filter == GL_LINEAR &&
        (mask & (GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT)) != 0) {
        setGLError(GL_INVALID_OPERATION,
                   "linear filter not allowed for depth/stencil blit.");
        return;
    }

    if (!validateFramebufferComplete(GL_READ_FRAMEBUFFER) ||
        !validateFramebufferComplete(GL_DRAW_FRAMEBUFFER)) {
        return;
    }

    WebGLFramebuffer* readFb =
        getBoundFramebuffer(GL_READ_FRAMEBUFFER).valueOrNull();
    WebGLFramebuffer* drawFb =
        getBoundFramebuffer(GL_DRAW_FRAMEBUFFER).valueOrNull();
    const auto hasImage = [this](const WebGLFramebuffer* fb,
                                 GLenum attachment) {
        if (fb) {
            return fb->attachedTexture(attachment) ||
                   fb->attachedRenderbuffer(attachment);
        }
        return attachment == GL_BACK ||
               (attachment == GL_DEPTH_ATTACHMENT && hasDepthBuffer()) ||
               (attachment == GL_STENCIL_ATTACHMENT && hasStencilBuffer());
    };

    // WebGL 2 blits ignore missing destinations. Each destination that has
    // an image needs the corresponding source, before any buffer is copied.
    if (((mask & GL_DEPTH_BUFFER_BIT) &&
         hasImage(drawFb, GL_DEPTH_ATTACHMENT) &&
         !hasImage(readFb, GL_DEPTH_ATTACHMENT)) ||
        ((mask & GL_STENCIL_BUFFER_BIT) &&
         hasImage(drawFb, GL_STENCIL_ATTACHMENT) &&
         !hasImage(readFb, GL_STENCIL_ATTACHMENT))) {
        setGLError(GL_INVALID_OPERATION,
                   "missing depth or stencil blit source");
        return;
    }
    if (mask & GL_COLOR_BUFFER_BIT) {
        const GLenum readBuf =
            readFb ? readFb->readBuffer() : m_defaultReadBuffer;
        const size_t count = drawFb ? drawFb->drawBufferCount() : 1;
        for (size_t i = 0; i < count; ++i) {
            const GLenum drawBuf =
                drawFb ? drawFb->drawBuffers()[i] : m_defaultDrawBuffer;
            if (!hasImage(drawFb, drawBuf)) {
                continue;
            }
            if (!hasImage(readFb, readBuf)) {
                setGLError(GL_INVALID_OPERATION, "missing color blit source");
                return;
            }
            if (!readFb || !drawFb) {
                continue;
            }
            const size_t readIdx = readBuf - GL_COLOR_ATTACHMENT0;
            const size_t drawIdx = drawBuf - GL_COLOR_ATTACHMENT0;
            if (readFb->isSameImageAs(readIdx, drawFb, drawIdx)) {
                setGLError(GL_INVALID_OPERATION, "identical color blit images");
                return;
            }
            if ((readFb->getColorAttachmentSamples(readIdx) > 0 ||
                 drawFb->getColorAttachmentSamples(drawIdx) > 0) &&
                readFb->getColorAttachmentFormat(readIdx) !=
                    drawFb->getColorAttachmentFormat(drawIdx)) {
                setGLError(GL_INVALID_OPERATION,
                           "multisample blit requires identical formats");
                return;
            }
        }
    }

    GLsizei readWidth = drawingBufferWidth();
    GLsizei readHeight = drawingBufferHeight();
    const bool outside =
        (!readFb || readFb->attachmentSize(readWidth, readHeight)) &&
        srcX0 != srcX1 && srcY0 != srcY1 && dstX0 != dstX1 && dstY0 != dstY1 &&
        (std::min(srcX0, srcX1) < 0 || std::max(srcX0, srcX1) > readWidth ||
         std::min(srcY0, srcY1) < 0 || std::max(srcY0, srcY1) > readHeight);
    if (!outside) {
        gl()->blitFramebuffer(srcX0, srcY0, srcX1, srcY1, dstX0, dstY0, dstX1,
                              dstY1, mask, filter);
        setNeedsComposite();
        return;
    }

    // WebGL 2.0 §4.7.4: a destination pixel whose centre maps outside the
    // source buffer stays untouched, while the scaling stays the one of the
    // rectangles as given (OpenGL ES 3.0.6 §4.3.3). The driver clips the
    // source in floating point and writes a pixel too many or too few, so the
    // exact set is scissored and the rectangles go to the driver unchanged.
    // shortcut: Mesa still clips the source against the buffer inside this
    // scissor, so a minifying blit can miss the outermost row or column of
    // the set; a shader blit would be exact.
    int64_t x0, x1, y0, y1;
    blitDestinationRange(srcX0, srcX1, dstX0, dstX1, readWidth, x0, x1);
    blitDestinationRange(srcY0, srcY1, dstY0, dstY1, readHeight, y0, y1);
    const bool scissorTest = gl()->isEnabled(GL_SCISSOR_TEST);
    GLint box[4];
    gl()->getIntegerv(GL_SCISSOR_BOX, box);
    if (scissorTest) {
        // The page's scissor test applies to a blit (OpenGL ES 3.0.6 §4.3.3).
        x0 = std::max<int64_t>(x0, box[0]);
        x1 = std::min<int64_t>(x1, int64_t(box[0]) + box[2]);
        y0 = std::max<int64_t>(y0, box[1]);
        y1 = std::min<int64_t>(y1, int64_t(box[1]) + box[3]);
    }
    GLsizei drawWidth = drawingBufferWidth();
    GLsizei drawHeight = drawingBufferHeight();
    if (!drawFb || drawFb->attachmentSize(drawWidth, drawHeight)) {
        x0 = std::max<int64_t>(x0, 0);
        x1 = std::min<int64_t>(x1, drawWidth);
        y0 = std::max<int64_t>(y0, 0);
        y1 = std::min<int64_t>(y1, drawHeight);
    }
    if (x1 <= x0 || y1 <= y0) {
        // Mesa writes outside an empty scissor box the destination straddles.
        // A zero-size blit draws nothing but keeps the driver's validation;
        // its two points match exactly when the rectangles do, as a
        // multisample read framebuffer requires (OpenGL ES 3.0.6 §4.3.3).
        const bool sameStart = srcX0 == dstX0 && srcY0 == dstY0;
        const GLint sx = sameStart ? srcX1 : srcX0;
        const GLint sy = sameStart ? srcY1 : srcY0;
        const GLint dx = sameStart ? dstX1 : dstX0;
        const GLint dy = sameStart ? dstY1 : dstY0;
        gl()->blitFramebuffer(sx, sy, sx, sy, dx, dy, dx, dy, mask, filter);
        return;
    }
    if (!scissorTest) {
        gl()->enable(GL_SCISSOR_TEST);
    }
    gl()->scissor(x0, y0, x1 - x0, y1 - y0);
    gl()->blitFramebuffer(srcX0, srcY0, srcX1, srcY1, dstX0, dstY0, dstX1,
                          dstY1, mask, filter);
    gl()->scissor(box[0], box[1], box[2], box[3]);
    if (!scissorTest) {
        gl()->disable(GL_SCISSOR_TEST);
    }
    setNeedsComposite();
}

void WebGL2RenderingContext::framebufferTextureLayer(
    GLenum target, GLenum attachment, Optional<WebGLTexture*> maybeTexture,
    GLint level, GLint layer)
{
    ENTER_CONTEXT_SCOPE();

    if (target != GL_FRAMEBUFFER && target != GL_READ_FRAMEBUFFER &&
        target != GL_DRAW_FRAMEBUFFER) {
        setGLError(GL_INVALID_ENUM);
        return;
    }
    // The default framebuffer of the given target cannot take attachments
    // (OpenGL ES 3.0 §4.4.2); in GL it is the canvas's drawing buffer.
    WebGLFramebuffer* fb = getBoundFramebuffer(target).valueOrNull();
    if (!fb) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    GLuint texName = 0;
    if (maybeTexture.hasValue()) {
        WebGLTexture* texture = maybeTexture.value();
        if (texture) {
            if (!isFromCurrentContext(texture) || texture->isDeleted()) {
                setGLError(GL_INVALID_OPERATION);
                return;
            }
            // OpenGL ES 3.0.6 §4.4.2.4: a 2D array texture's level is at most
            // log2 of MAX_TEXTURE_SIZE as reported.
            if (texture->target() == GL_TEXTURE_2D_ARRAY &&
                !validateTexLevelAndSize(GL_TEXTURE_2D_ARRAY, level, 0, 0)) {
                return;
            }
            texName = texture->glObject();
        }
    }

    hasNewGLError(); // Keep an earlier error from failing this call.
    if (attachment == GL_DEPTH_STENCIL_ATTACHMENT) {
        gl()->framebufferTextureLayer(target, GL_DEPTH_ATTACHMENT, texName,
                                      level, layer);
        gl()->framebufferTextureLayer(target, GL_STENCIL_ATTACHMENT, texName,
                                      level, layer);
    } else {
        gl()->framebufferTextureLayer(target, attachment, texName, level,
                                      layer);
    }
    // A rejected attach leaves the old image attached.
    if (hasNewGLError()) {
        return;
    }
    fb->setAttachmentTextureLayer(
        attachment, maybeTexture.hasValue() ? maybeTexture.value() : nullptr,
        level, layer);
    setNeedsComposite();
}

static bool isValidRenderbufferInternalFormat(GLenum internalformat)
{
    switch (internalformat) {
    case GL_R8:
    case GL_R8_SNORM:
    case GL_RG8:
    case GL_RG8_SNORM:
    case GL_RGB8:
    case GL_RGB8_SNORM:
    case GL_RGB565:
    case GL_RGBA4:
    case GL_RGB5_A1:
    case GL_RGBA8:
    case GL_RGBA8_SNORM:
    case GL_RGB10_A2:
    case GL_RGB10_A2UI:
    case GL_SRGB8:
    case GL_SRGB8_ALPHA8:
    case GL_R16F:
    case GL_RG16F:
    case GL_RGB16F:
    case GL_RGBA16F:
    case GL_R32F:
    case GL_RG32F:
    case GL_RGB32F:
    case GL_RGBA32F:
    case GL_R11F_G11F_B10F:
    case GL_RGB9_E5:
    case GL_R8I:
    case GL_R8UI:
    case GL_R16I:
    case GL_R16UI:
    case GL_R32I:
    case GL_R32UI:
    case GL_RG8I:
    case GL_RG8UI:
    case GL_RG16I:
    case GL_RG16UI:
    case GL_RG32I:
    case GL_RG32UI:
    case GL_RGB8I:
    case GL_RGB8UI:
    case GL_RGB16I:
    case GL_RGB16UI:
    case GL_RGB32I:
    case GL_RGB32UI:
    case GL_RGBA8I:
    case GL_RGBA8UI:
    case GL_RGBA16I:
    case GL_RGBA16UI:
    case GL_RGBA32I:
    case GL_RGBA32UI:
    case GL_RGB:
    case GL_RGBA:
    case GL_DEPTH_STENCIL:
    case GL_DEPTH_COMPONENT16:
    case GL_DEPTH_COMPONENT24:
    case GL_DEPTH_COMPONENT32F:
    case GL_DEPTH24_STENCIL8:
    case GL_DEPTH32F_STENCIL8:
    case GL_STENCIL_INDEX8:
        return true;
    default:
        return false;
    }
}

ScriptValue WebGL2RenderingContext::getInternalformatParameter(
    GLenum target, GLenum internalformat, GLenum pname)
{
    ENTER_CONTEXT_SCOPE(scriptNull());

    if (target != GL_RENDERBUFFER) {
        setGLError(GL_INVALID_ENUM, "target must be RENDERBUFFER");
        return scriptNull();
    }

    if (pname != GL_SAMPLES) {
        setGLError(GL_INVALID_ENUM, "pname must be SAMPLES");
        return scriptNull();
    }

    if (!isValidRenderbufferInternalFormat(internalformat)) {
        setGLError(GL_INVALID_ENUM, "internalformat not supported");
        return scriptNull();
    }

    if (WebGLFramebuffer::isIntegerInternalFormat(internalformat)) {
        return createScriptValue(
            createTypedArray<Escargot::Int32ArrayObjectRef>(
                scriptBindingInstance(), std::vector<int32_t>()));
    }

    GLint numSampleCounts = 0;
    gl()->getInternalformativ(target, internalformat, GL_NUM_SAMPLE_COUNTS, 1,
                              &numSampleCounts);
    if (hasNewGLError()) {
        return scriptNull();
    }
    if (numSampleCounts <= 0) {
        return createScriptValue(
            createTypedArray<Escargot::Int32ArrayObjectRef>(
                scriptBindingInstance(), std::vector<int32_t>()));
    }

    std::vector<int32_t> samples(numSampleCounts);
    gl()->getInternalformativ(target, internalformat, GL_SAMPLES,
                              numSampleCounts, samples.data());
    if (hasNewGLError()) {
        return scriptNull();
    }

    return createScriptValue(createTypedArray<Escargot::Int32ArrayObjectRef>(
        scriptBindingInstance(), samples));
}

void WebGL2RenderingContext::renderbufferStorageMultisample(
    GLenum target, GLsizei samples, GLenum internalformat, GLsizei width,
    GLsizei height)
{
    ENTER_CONTEXT_SCOPE();

    if (target != GL_RENDERBUFFER) {
        setGLError(GL_INVALID_ENUM);
        return;
    }

    if (width < 0 || height < 0 || samples < 0) {
        setGLError(GL_INVALID_VALUE);
        return;
    }

    if (!isRenderbufferFormatWebGL2(internalformat)) {
        setGLError(GL_INVALID_ENUM, "not a renderable sized format");
        return;
    }
    if (WebGLFramebuffer::isFloatColorFormat(internalformat)) {
        if (!isExtensionEnabled("EXT_color_buffer_float")) {
            setGLError(GL_INVALID_ENUM, "EXT_color_buffer_float not enabled");
            return;
        }
    }
    // WebGL 2.0: DEPTH_STENCIL storage is single-sampled.
    if (internalformat == GL_DEPTH_STENCIL && samples > 0) {
        setGLError(GL_INVALID_OPERATION, "DEPTH_STENCIL with samples");
        return;
    }

    GLint maxSize = 0;
    gl()->getIntegerv(GL_MAX_RENDERBUFFER_SIZE, &maxSize);
    if (maxSize > 0 && (width > maxSize || height > maxSize)) {
        setGLError(GL_INVALID_VALUE);
        return;
    }

    GLint maxSamples = 0;
    gl()->getIntegerv(GL_MAX_SAMPLES, &maxSamples);
    // OpenGL ES 3.0.6 §4.4.2.1; the driver judges the per-format maximum.
    if (maxSamples > 0 && samples > maxSamples) {
        setGLError(GL_INVALID_OPERATION, "samples exceeds MAX_SAMPLES");
        return;
    }

    Optional<WebGLRenderbuffer*> rb = boundRenderbuffer();
    if (!rb.hasValue() || rb.value() == nullptr || rb.value()->isDeleted()) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    GLenum glInternalFormat = internalformat;
    if (glInternalFormat == GL_DEPTH_STENCIL) {
        glInternalFormat = GL_DEPTH24_STENCIL8;
    }

    gl()->renderbufferStorageMultisample(target, samples, glInternalFormat,
                                         width, height);
    if (!hasNewGLError()) {
        rb.value()->setStorage(internalformat, width, height, samples);
        initializeRenderbuffer(rb.value());
    }
}

// GL_NO_ERROR, or the error of the first attachment that is not accepted.
static GLenum filterInvalidateAttachments(
    GLenum target, const GCAtomicVector<GLenum>& attachments, bool isDefaultFb,
    WebGLFramebuffer* userFb, bool hasDepth, bool hasStencil,
    GLint maxColorAttachments, std::vector<GLenum>& validAttachments)
{
    for (size_t i = 0; i < attachments.size(); ++i) {
        GLenum a = attachments[i];
        if (isDefaultFb) {
            if (a == GL_COLOR) {
                validAttachments.push_back(GL_COLOR_ATTACHMENT0);
            } else if (a == GL_DEPTH) {
                if (hasDepth) {
                    validAttachments.push_back(GL_DEPTH_ATTACHMENT);
                }
            } else if (a == GL_STENCIL) {
                if (hasStencil) {
                    validAttachments.push_back(GL_STENCIL_ATTACHMENT);
                }
            } else {
                return GL_INVALID_ENUM;
            }
        } else {
            if (a >= GL_COLOR_ATTACHMENT0 &&
                a < static_cast<GLenum>(GL_COLOR_ATTACHMENT0 +
                                        maxColorAttachments)) {
                if (userFb && userFb->attachedTexture(a)) {
                    validAttachments.push_back(a);
                }
            } else if (a >= GL_COLOR_ATTACHMENT0 &&
                       a < GL_COLOR_ATTACHMENT0 + 32) {
                // OpenGL ES 3.0.6 §4.5: COLOR_ATTACHMENTm, m >=
                // MAX_COLOR_ATTACHMENTS.
                return GL_INVALID_OPERATION;
            } else if (a == GL_DEPTH_ATTACHMENT || a == GL_STENCIL_ATTACHMENT ||
                       a == GL_DEPTH_STENCIL_ATTACHMENT) {
                if (userFb && userFb->attachedRenderBuffer()) {
                    validAttachments.push_back(a);
                }
            } else {
                return GL_INVALID_ENUM;
            }
        }
    }
    return GL_NO_ERROR;
}

void WebGL2RenderingContext::invalidateFramebuffer(
    GLenum target, GCAtomicVector<GLenum> attachments)
{
    ENTER_CONTEXT_SCOPE();

    if (target != GL_FRAMEBUFFER && target != GL_READ_FRAMEBUFFER &&
        target != GL_DRAW_FRAMEBUFFER) {
        setGLError(GL_INVALID_ENUM);
        return;
    }

    GLint maxColorAttachments = 0;
    gl()->getIntegerv(GL_MAX_COLOR_ATTACHMENTS, &maxColorAttachments);

    WebGLFramebuffer* userFb = getBoundFramebuffer(target).valueOrNull();

    std::vector<GLenum> validAttachments;
    if (GLenum error = filterInvalidateAttachments(
            target, attachments, !userFb, userFb, hasDepthBuffer(),
            hasStencilBuffer(), maxColorAttachments, validAttachments)) {
        setGLError(error);
        return;
    }

    if (!validAttachments.empty()) {
        gl()->invalidateFramebuffer(target, validAttachments.size(),
                                    validAttachments.data());
    }
}

void WebGL2RenderingContext::invalidateSubFramebuffer(
    GLenum target, GCAtomicVector<GLenum> attachments, GLint x, GLint y,
    GLsizei width, GLsizei height)
{
    ENTER_CONTEXT_SCOPE();

    if (target != GL_FRAMEBUFFER && target != GL_READ_FRAMEBUFFER &&
        target != GL_DRAW_FRAMEBUFFER) {
        setGLError(GL_INVALID_ENUM);
        return;
    }

    if (width < 0 || height < 0) {
        setGLError(GL_INVALID_VALUE);
        return;
    }

    GLint maxColorAttachments = 0;
    gl()->getIntegerv(GL_MAX_COLOR_ATTACHMENTS, &maxColorAttachments);

    WebGLFramebuffer* userFb = getBoundFramebuffer(target).valueOrNull();

    std::vector<GLenum> validAttachments;
    if (GLenum error = filterInvalidateAttachments(
            target, attachments, !userFb, userFb, hasDepthBuffer(),
            hasStencilBuffer(), maxColorAttachments, validAttachments)) {
        setGLError(error);
        return;
    }

    if (!validAttachments.empty()) {
        gl()->invalidateSubFramebuffer(target, validAttachments.size(),
                                       validAttachments.data(), x, y, width,
                                       height);
    }
}

void WebGL2RenderingContext::readBuffer(GLenum src)
{
    ENTER_CONTEXT_SCOPE();

    GLint maxColorAttachments = 0;
    gl()->getIntegerv(GL_MAX_COLOR_ATTACHMENTS, &maxColorAttachments);

    if (!m_readFramebuffer) {
        if (src == GL_BACK) {
            m_defaultReadBuffer = GL_BACK;
            gl()->readBuffer(GL_COLOR_ATTACHMENT0);
            return;
        }
        if (src == GL_NONE) {
            m_defaultReadBuffer = GL_NONE;
            gl()->readBuffer(GL_NONE);
            return;
        }
        if (src >= GL_COLOR_ATTACHMENT0 &&
            src < static_cast<GLenum>(GL_COLOR_ATTACHMENT0 + 16)) {
            setGLError(GL_INVALID_OPERATION);
            return;
        }
        setGLError(GL_INVALID_ENUM);
        return;
    }

    if (src == GL_NONE) {
        m_readFramebuffer.value()->setReadBuffer(GL_NONE);
        gl()->readBuffer(GL_NONE);
        return;
    }

    if (src >= GL_COLOR_ATTACHMENT0 &&
        src < static_cast<GLenum>(GL_COLOR_ATTACHMENT0 + maxColorAttachments)) {
        m_readFramebuffer.value()->setReadBuffer(src);
        gl()->readBuffer(src);
        return;
    }

    if (src >=
            static_cast<GLenum>(GL_COLOR_ATTACHMENT0 + maxColorAttachments) &&
        src < static_cast<GLenum>(GL_COLOR_ATTACHMENT0 + 16)) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    if (src == GL_BACK) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    setGLError(GL_INVALID_ENUM);
}

// OpenGL ES 3.0.6 §4.2.3: drawbuffer is a draw buffer for COLOR and 0 for
// DEPTH and STENCIL. WebGL 2.0 clearBuffer: "if there's not enough elements
// in values starting at srcOffset, generate INVALID_VALUE" -- four for COLOR,
// one for DEPTH and STENCIL, all of which the driver reads.
bool WebGL2RenderingContext::validateClearBuffer(GLenum buffer,
                                                 GLint drawbuffer,
                                                 size_t length,
                                                 unsigned long long srcOffset)
{
    GLint maxDrawBuffers = 1;
    if (buffer == GL_COLOR) {
        gl()->getIntegerv(GL_MAX_DRAW_BUFFERS, &maxDrawBuffers);
    }
    if (buffer == GL_COLOR ? drawbuffer < 0 || drawbuffer >= maxDrawBuffers
                           : drawbuffer != 0) {
        setGLError(GL_INVALID_VALUE, "drawbuffer is out of range");
        return false;
    }
    const size_t needed = buffer == GL_COLOR ? 4 : 1;
    if (srcOffset > length || length - srcOffset < needed) {
        setGLError(GL_INVALID_VALUE, "not enough values after srcOffset");
        return false;
    }
    return true;
}

void WebGL2RenderingContext::clearBufferfv(GLenum buffer, GLint drawbuffer,
                                           Float32List values,
                                           unsigned long long srcOffset)
{
    throwIfNotConverted(values);
    ENTER_CONTEXT_SCOPE();
    completePendingJobs();
    if (buffer != GL_COLOR && buffer != GL_DEPTH) {
        setGLError(GL_INVALID_ENUM, "buffer must be GL_COLOR or GL_DEPTH.");
        return;
    }
    std::vector<GLfloat> floats;
    const GLfloat* data;
    size_t length;
    if (values.isFloat32ArrayValue()) {
        const ScriptFloat32Array arr = values.getFloat32ArrayValue();
        data = reinterpret_cast<const GLfloat*>(arr->rawBuffer());
        length = arr->arrayLength();
    } else {
        const GCAtomicVector<double> seq = values.getSequenceOfGLfloatValue();
        floats.assign(seq.begin(), seq.end());
        data = floats.data();
        length = floats.size();
    }
    if (!validateClearBuffer(buffer, drawbuffer, length, srcOffset) ||
        !validateFramebufferComplete(GL_DRAW_FRAMEBUFFER)) {
        return;
    }

    if (buffer == GL_COLOR) {
        Optional<WebGLFramebuffer*> maybeFb =
            getBoundFramebuffer(GL_DRAW_FRAMEBUFFER);
        if (maybeFb.hasValue() && maybeFb.value()) {
            WebGLFramebuffer* fb = maybeFb.value();
            const GLenum* drawBuffers = fb->drawBuffers();
            size_t count = fb->drawBufferCount();
            GLenum b = drawbuffer < static_cast<GLint>(count)
                           ? drawBuffers[drawbuffer]
                           : (drawbuffer == 0 ? GL_COLOR_ATTACHMENT0 : GL_NONE);
            if (b >= GL_COLOR_ATTACHMENT0 && b < GL_COLOR_ATTACHMENT0 + 16) {
                size_t idx = b - GL_COLOR_ATTACHMENT0;
                GLenum fmt = fb->getColorAttachmentFormat(idx);
                if (WebGLFramebuffer::isIntegerInternalFormat(fmt)) {
                    setGLError(
                        GL_INVALID_OPERATION,
                        "clearBufferfv not allowed on integer color buffers.");
                    return;
                }
            }
        }
    }

    gl()->clearBufferfv(buffer, drawbuffer, data + srcOffset);
    setNeedsComposite();
}

void WebGL2RenderingContext::clearBufferiv(GLenum buffer, GLint drawbuffer,
                                           Int32List values,
                                           unsigned long long srcOffset)
{
    throwIfNotConverted(values);
    ENTER_CONTEXT_SCOPE();
    completePendingJobs();
    if (buffer != GL_COLOR && buffer != GL_STENCIL) {
        setGLError(GL_INVALID_ENUM, "buffer must be GL_COLOR or GL_STENCIL.");
        return;
    }
    GCAtomicVector<int32_t> seq;
    const GLint* data;
    size_t length;
    if (values.isInt32ArrayValue()) {
        const ScriptInt32Array arr = values.getInt32ArrayValue();
        data = reinterpret_cast<const GLint*>(arr->rawBuffer());
        length = arr->arrayLength();
    } else {
        seq = values.getSequenceOfGLintValue();
        data = seq.data();
        length = seq.size();
    }
    if (!validateClearBuffer(buffer, drawbuffer, length, srcOffset) ||
        !validateFramebufferComplete(GL_DRAW_FRAMEBUFFER)) {
        return;
    }

    if (buffer == GL_COLOR) {
        Optional<WebGLFramebuffer*> maybeFb =
            getBoundFramebuffer(GL_DRAW_FRAMEBUFFER);
        if (!maybeFb.hasValue() || !maybeFb.value()) {
            setGLError(GL_INVALID_OPERATION,
                       "clearBufferiv not allowed on default framebuffer.");
            return;
        }
        WebGLFramebuffer* fb = maybeFb.value();
        const GLenum* drawBuffers = fb->drawBuffers();
        size_t count = fb->drawBufferCount();
        GLenum b = drawbuffer < static_cast<GLint>(count)
                       ? drawBuffers[drawbuffer]
                       : (drawbuffer == 0 ? GL_COLOR_ATTACHMENT0 : GL_NONE);
        if (b >= GL_COLOR_ATTACHMENT0 && b < GL_COLOR_ATTACHMENT0 + 16) {
            size_t idx = b - GL_COLOR_ATTACHMENT0;
            GLenum fmt = fb->getColorAttachmentFormat(idx);
            if (!WebGLFramebuffer::isSignedIntegerInternalFormat(fmt)) {
                setGLError(GL_INVALID_OPERATION,
                           "clearBufferiv only allowed on signed integer "
                           "color buffers.");
                return;
            }
        }
    }

    gl()->clearBufferiv(buffer, drawbuffer, data + srcOffset);
    setNeedsComposite();
}

void WebGL2RenderingContext::clearBufferuiv(GLenum buffer, GLint drawbuffer,
                                            Uint32List values,
                                            unsigned long long srcOffset)
{
    throwIfNotConverted(values);
    ENTER_CONTEXT_SCOPE();
    completePendingJobs();
    if (buffer != GL_COLOR) {
        setGLError(GL_INVALID_ENUM, "buffer must be GL_COLOR.");
        return;
    }
    GCAtomicVector<uint32_t> seq;
    const GLuint* data;
    size_t length;
    if (values.isUint32ArrayValue()) {
        const ScriptUint32Array arr = values.getUint32ArrayValue();
        data = reinterpret_cast<const GLuint*>(arr->rawBuffer());
        length = arr->arrayLength();
    } else {
        seq = values.getSequenceOfGLuintValue();
        data = seq.data();
        length = seq.size();
    }
    if (!validateClearBuffer(buffer, drawbuffer, length, srcOffset) ||
        !validateFramebufferComplete(GL_DRAW_FRAMEBUFFER)) {
        return;
    }

    {
        Optional<WebGLFramebuffer*> maybeFb =
            getBoundFramebuffer(GL_DRAW_FRAMEBUFFER);
        if (!maybeFb.hasValue() || !maybeFb.value()) {
            setGLError(GL_INVALID_OPERATION,
                       "clearBufferuiv not allowed on default framebuffer.");
            return;
        }
        WebGLFramebuffer* fb = maybeFb.value();
        const GLenum* drawBuffers = fb->drawBuffers();
        size_t count = fb->drawBufferCount();
        GLenum b = drawbuffer < static_cast<GLint>(count)
                       ? drawBuffers[drawbuffer]
                       : (drawbuffer == 0 ? GL_COLOR_ATTACHMENT0 : GL_NONE);
        if (b >= GL_COLOR_ATTACHMENT0 && b < GL_COLOR_ATTACHMENT0 + 16) {
            size_t idx = b - GL_COLOR_ATTACHMENT0;
            GLenum fmt = fb->getColorAttachmentFormat(idx);
            if (!WebGLFramebuffer::isUnsignedIntegerInternalFormat(fmt)) {
                setGLError(GL_INVALID_OPERATION,
                           "clearBufferuiv only allowed on unsigned integer "
                           "color buffers.");
                return;
            }
        }
    }

    gl()->clearBufferuiv(buffer, drawbuffer, data + srcOffset);
    setNeedsComposite();
}

void WebGL2RenderingContext::clearBufferfi(GLenum buffer, GLint drawbuffer,
                                           GLfloat depth, GLint stencil)
{
    ENTER_CONTEXT_SCOPE();
    completePendingJobs();
    if (buffer != GL_DEPTH_STENCIL) {
        setGLError(GL_INVALID_ENUM, "buffer must be GL_DEPTH_STENCIL.");
        return;
    }
    if (drawbuffer != 0) {
        setGLError(GL_INVALID_VALUE, "drawbuffer must be 0 for DEPTH_STENCIL.");
        return;
    }
    if (!validateFramebufferComplete(GL_DRAW_FRAMEBUFFER)) {
        return;
    }
    gl()->clearBufferfi(buffer, drawbuffer, depth, stencil);
    setNeedsComposite();
}

void WebGL2RenderingContext::bufferData(GLenum target,
                                        ScriptArrayBufferView srcData,
                                        GLenum usage,
                                        unsigned long long srcOffset,
                                        GLuint length)
{
    ENTER_CONTEXT_SCOPE();

    const size_t srcLength = srcData->isDataViewObject()
                                 ? srcData->byteLength()
                                 : srcData->arrayLength();
    if (!isValidBufferTarget(target)) {
        setGLError(GL_INVALID_ENUM);
        return;
    }
    if (!getState()->getBoundBuffer(target).hasValue()) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }
    if (srcOffset > srcLength || length > srcLength - srcOffset) {
        setGLError(GL_INVALID_VALUE);
        return;
    }

    if (!validateBufferAccess(target, BufferAccess::ReplaceDataStore)) {
        return;
    }

    // WebGL 2.0 section 3.7.3: an empty sub-source still replaces the
    // buffer's storage. Validate before subtracting or forming a pointer.
    const size_t copyLength = length ? length : srcLength - srcOffset;
    const size_t elementSize = viewElementSize(srcData);
    const size_t copyByteLength = copyLength * elementSize;
    if (copyByteLength >
        static_cast<uint64_t>(std::numeric_limits<GLsizeiptr>::max())) {
        setGLError(GL_OUT_OF_MEMORY);
        return;
    }

    // The recorded size follows the GL's buffer only when this call
    // succeeded, and an earlier error must not fail it.
    hasNewGLError();
    gl()->bufferData(target, copyByteLength,
                     copyLength ? srcData->rawBuffer() + srcOffset * elementSize
                                : nullptr,
                     usage);
    if (!bufferDataSucceeded(target)) {
        return;
    }

    Optional<WebGLBuffer*> maybeBound = getState()->getBoundBuffer(target);
    if (maybeBound.hasValue() && maybeBound.value()) {
        maybeBound.value()->setByteLength(copyByteLength);
    }
}

void WebGL2RenderingContext::bufferSubData(GLenum target,
                                           WebGLintptr dstByteOffset,
                                           ScriptArrayBufferView srcData,
                                           unsigned long long srcOffset,
                                           GLuint length)
{
    ENTER_CONTEXT_SCOPE();

    const size_t srcLength = srcData->isDataViewObject()
                                 ? srcData->byteLength()
                                 : srcData->arrayLength();
    if (!isValidBufferTarget(target)) {
        setGLError(GL_INVALID_ENUM);
        return;
    }
    if (!getState()->getBoundBuffer(target).hasValue()) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }
    if (dstByteOffset < 0 || srcOffset > srcLength ||
        length > srcLength - srcOffset) {
        setGLError(GL_INVALID_VALUE);
        return;
    }
    if (!validateBufferAccess(target, BufferAccess::Use)) {
        return;
    }

    const size_t copyLength = length ? length : srcLength - srcOffset;
    const size_t elementSize = viewElementSize(srcData);
    const size_t copyByteLength = copyLength * elementSize;
    // The size bufferData recorded, not a GL query, so that no unrelated
    // pending GL error drops the upload.
    const uint64_t bufSize =
        getState()->getBoundBuffer(target).value()->byteLength();
    if (!isRangeWithin(dstByteOffset, copyByteLength, bufSize)) {
        setGLError(GL_INVALID_VALUE);
        return;
    }

    // A no-op upload must still validate its target and ranges (section
    // 3.7.3); avoid pointer arithmetic on a zero-length backing store.
    if (!copyLength) {
        return;
    }
    gl()->bufferSubData(target, clampToGLintptr(dstByteOffset), copyByteLength,
                        srcData->rawBuffer() + srcOffset * elementSize);
}

#ifndef GL_INTERNALFORMAT_SUPPORTED
#define GL_INTERNALFORMAT_SUPPORTED 0x826F
#endif

bool WebGL2RenderingContext::checkInternalFormat(GLint internalFormat,
                                                 GLenum format, GLenum type)
{
    if (!Pixel::isKnownFormatWebGL2(format) ||
        !Pixel::isKnownTypeWebGL2(type)) {
        setGLError(GL_INVALID_ENUM, "format or type is not an accepted token");
        return false;
    }
    // internalformat is an int, not an enum (OpenGL ES 3.0.6 §3.8.3); the
    // ES 3.0 reference pages make an unknown one INVALID_VALUE.
    if (!Pixel::isKnownInternalFormatWebGL2(internalFormat)) {
        setGLError(GL_INVALID_VALUE, "internalformat is not an accepted token");
        return false;
    }

    if (!Pixel::isInternalFormatValid(internalFormat, format, type, 2)) {
        setGLError(GL_INVALID_OPERATION,
                   StringUtils::formatString(
                       "The given parameters, internal format (0x%04X), format "
                       "(0x%04X), and type (0x%04X), are not valid.",
                       internalFormat, format, type)
                       .c_str());
        return false;
    }

    return true;
}

bool WebGL2RenderingContext::isSrcDataValid(ScriptArrayBufferView srcData,
                                            GLenum type)
{
    return (srcData->isInt8ArrayObject() && type == GL_BYTE) ||
           (srcData->isUint8ArrayObject() && type == GL_UNSIGNED_BYTE) ||
           (srcData->isUint8ClampedArrayObject() && type == GL_UNSIGNED_BYTE) ||
           (srcData->isInt16ArrayObject() && type == GL_SHORT) ||
           (srcData->isUint16ArrayObject() &&
            (type == GL_UNSIGNED_SHORT || type == GL_UNSIGNED_SHORT_5_6_5 ||
             type == GL_UNSIGNED_SHORT_5_5_5_1 ||
             type == GL_UNSIGNED_SHORT_4_4_4_4 || type == GL_HALF_FLOAT)) ||
           (srcData->isInt32ArrayObject() && type == GL_INT) ||
           (srcData->isUint32ArrayObject() &&
            (type == GL_UNSIGNED_INT || type == GL_UNSIGNED_INT_5_9_9_9_REV ||
             type == GL_UNSIGNED_INT_2_10_10_10_REV ||
             type == GL_UNSIGNED_INT_10F_11F_11F_REV ||
             type == GL_UNSIGNED_INT_24_8)) ||
           (srcData->isFloat32ArrayObject() && type == GL_FLOAT);
}

size_t WebGL2RenderingContext::getBytesPerPixel(GLenum format, GLenum type)
{
    return Pixel::getBytesPerPixel(format, type, 2);
}

void WebGL2RenderingContext::texStorage2D(GLenum target, GLsizei levels,
                                          GLenum internalformat, GLsizei width,
                                          GLsizei height)
{
    ENTER_CONTEXT_SCOPE();

    if (target != GL_TEXTURE_2D && target != GL_TEXTURE_CUBE_MAP) {
        setGLError(GL_INVALID_ENUM, "target is invalid.");
        return;
    }

    if (!Pixel::isSizedInternalFormat(internalformat) &&
        !isCompressedFormatEnabled(internalformat)) {
        setGLError(GL_INVALID_ENUM,
                   "internalformat is not a sized internal format.");
        return;
    }

    // New storage is cleared with sub-image uploads, which ETC1 does not take.
    if (internalformat == kCOMPRESSED_RGB_ETC1_WEBGL) {
        setGLError(GL_INVALID_ENUM, "ETC1 is for compressedTexImage2D only.");
        return;
    }

    if (levels <= 0 || width <= 0 || height <= 0) {
        setGLError(GL_INVALID_VALUE, "dimensions must be greater than 0.");
        return;
    }
    // WebGL 2.0 texStorage2D: the pseudo-code calls compressedTexImage2D for
    // a compressed format, whose level 0 rules then apply.
    if (!validateTexLevelAndSize(target, 0, width, height) ||
        !validateCompressedTexDimensions(internalformat, 0, width, height)) {
        return;
    }

    GLsizei maxDim2D = std::max(width, height);
    GLsizei maxLevels2D = 0;
    while (maxDim2D > 0) {
        maxLevels2D++;
        maxDim2D >>= 1;
    }
    if (levels > maxLevels2D) {
        setGLError(GL_INVALID_OPERATION,
                   "levels is too large for the given dimensions.");
        return;
    }

    if (!hasBoundTexture(target)) {
        setGLError(
            GL_INVALID_OPERATION,
            StringUtils::formatString("target (0x%04X) is not bound.", target)
                .c_str());
        return;
    }

    WebGLTexture* texture = getBoundTextureObject(target);
    if (texture && texture->isImmutable()) {
        setGLError(GL_INVALID_OPERATION, "Texture is already immutable.");
        return;
    }

    gl()->texStorage2D(target, levels, internalformat, width, height);
    if (hasNewGLError()) {
        return;
    }
    if (texture) {
        initializeTextureStorage(target, texture, levels, internalformat, width,
                                 height, 1);
        texture->setStorage2D(target, levels, internalformat, width, height);
    }
}

void WebGL2RenderingContext::texStorage3D(GLenum target, GLsizei levels,
                                          GLenum internalformat, GLsizei width,
                                          GLsizei height, GLsizei depth)
{
    ENTER_CONTEXT_SCOPE();

    if (target != GL_TEXTURE_3D && target != GL_TEXTURE_2D_ARRAY) {
        setGLError(GL_INVALID_ENUM, "target is invalid.");
        return;
    }

    if (!Pixel::isSizedInternalFormat(internalformat) &&
        !isCompressedFormatEnabled(internalformat)) {
        setGLError(GL_INVALID_ENUM,
                   "internalformat is not a sized internal format.");
        return;
    }

    // New storage is cleared with sub-image uploads, which ETC1 does not take.
    if (internalformat == kCOMPRESSED_RGB_ETC1_WEBGL) {
        setGLError(GL_INVALID_ENUM, "ETC1 is for compressedTexImage2D only.");
        return;
    }

    if (!isCompressedFormatValidForTarget(target, internalformat)) {
        setGLError(GL_INVALID_OPERATION,
                   StringUtils::formatString("compressed format (0x%04X) "
                                             "cannot be used with TEXTURE_3D.",
                                             internalformat)
                       .c_str());
        return;
    }

    if (levels <= 0 || width <= 0 || height <= 0 || depth <= 0) {
        setGLError(GL_INVALID_VALUE, "dimensions must be greater than 0.");
        return;
    }
    if (!validateTexLevelAndSize(target, 0, width, height) ||
        !validateCompressedTexDimensions(internalformat, 0, width, height)) {
        return;
    }

    GLsizei maxDim3D = std::max(width, std::max(height, depth));
    GLsizei maxLevels3D = 0;
    while (maxDim3D > 0) {
        maxLevels3D++;
        maxDim3D >>= 1;
    }
    if (levels > maxLevels3D) {
        setGLError(GL_INVALID_OPERATION,
                   "levels is too large for the given dimensions.");
        return;
    }

    if (!hasBoundTexture(target)) {
        setGLError(
            GL_INVALID_OPERATION,
            StringUtils::formatString("target (0x%04X) is not bound.", target)
                .c_str());
        return;
    }

    WebGLTexture* texture = getBoundTextureObject(target);
    if (texture && texture->isImmutable()) {
        setGLError(GL_INVALID_OPERATION, "Texture is already immutable.");
        return;
    }

    gl()->texStorage3D(target, levels, internalformat, width, height, depth);
    if (hasNewGLError()) {
        return;
    }
    if (texture) {
        initializeTextureStorage(target, texture, levels, internalformat, width,
                                 height, depth);
        texture->setStorage3D(target, levels, internalformat, width, height,
                              depth);
    }
}

void WebGL2RenderingContext::texImage2D(GLenum target, GLint level,
                                        GLint internalformat, GLsizei width,
                                        GLsizei height, GLint border,
                                        GLenum format, GLenum type,
                                        Optional<ScriptArrayBufferView> pixels)
{
    WebGLRenderingContext::texImage2D(target, level, internalformat, width,
                                      height, border, format, type, pixels);
}

void WebGL2RenderingContext::texImage2D(GLenum target, GLint level,
                                        GLint internalformat, GLenum format,
                                        GLenum type, TexImageSource source)
{
    WebGLRenderingContext::texImage2D(target, level, internalformat, format,
                                      type, source);
}

void WebGL2RenderingContext::texImage2D(GLenum target, GLint level,
                                        GLint internalformat, GLsizei width,
                                        GLsizei height, GLint border,
                                        GLenum format, GLenum type,
                                        WebGLintptr pboOffset)
{
    ENTER_CONTEXT_SCOPE();

    if (!validateTexLevelAndSize(target, level, width, height)) {
        return;
    }

    WebGLTexture* texture = getBoundTextureObject(target);
    if (texture && texture->isImmutable()) {
        setGLError(GL_INVALID_OPERATION, "Texture is immutable.");
        return;
    }

    if (!hasBoundTexture(target)) {
        setGLError(
            GL_INVALID_OPERATION,
            StringUtils::formatString("target (0x%04X) is not bound.", target)
                .c_str());
        return;
    }

    if (!checkUnpackFromBuffer()) {
        return;
    }

    if (pboOffset < 0) {
        setGLError(GL_INVALID_VALUE, "negative offset");
        return;
    }

    size_t requiredBytes = 0;
    size_t rowStride = 0;
    if (!computeRequiredUnpackBytes(target, width, height, 1, format, type,
                                    requiredBytes, rowStride)) {
        return;
    }

    GLint bufferSize = 0;
    gl()->getBufferParameteriv(GL_PIXEL_UNPACK_BUFFER, GL_BUFFER_SIZE,
                               &bufferSize);
    if (!isRangeWithin(pboOffset, requiredBytes, bufferSize)) {
        setGLError(GL_INVALID_OPERATION, "buffer too small");
        return;
    }

    gl()->texImage2D(target, level, internalformat, width, height, border,
                     format, type,
                     reinterpret_cast<const void*>(clampToGLintptr(pboOffset)));
    if (texture && !hasNewGLError()) {
        texture->setImageLevelInfo(target, level, internalformat, width, height,
                                   1);
    }
}

void WebGL2RenderingContext::texImage2D(GLenum target, GLint level,
                                        GLint internalformat, GLsizei width,
                                        GLsizei height, GLint border,
                                        GLenum format, GLenum type,
                                        TexImageSource source)
{
    ENTER_CONTEXT_SCOPE();

    if (!validateTexLevelAndSize(target, level, width, height)) {
        return;
    }

    WebGLTexture* texture = getBoundTextureObject(target);
    if (!hasBoundTexture(target)) {
        setGLError(
            GL_INVALID_OPERATION,
            StringUtils::formatString("target (0x%04X) is not bound.", target)
                .c_str());
        return;
    }

    if (border != 0) {
        setGLError(GL_INVALID_VALUE, "border must be 0.");
        return;
    }

    if (!checkInternalFormat(internalformat, format, type)) {
        return;
    }
    if (!Pixel::isTexImageSourceInternalFormat(internalformat)) {
        setGLError(GL_INVALID_VALUE, "internalformat takes no TexImageSource");
        return;
    }

    GLint skipPixels = 0;
    GLint skipRows = 0;
    gl()->getIntegerv(GL_UNPACK_SKIP_PIXELS, &skipPixels);
    gl()->getIntegerv(GL_UNPACK_SKIP_ROWS, &skipRows);

    handleTexImageWithImageSource(
        target, format, type, source,
        [&](const TexImageHelper* helper) {
            STARFISH_ASSERT(helper != nullptr);
            gl()->texImage2D(
                target, level, helper->dataFormat().valueOr(internalformat),
                width, height, 0, helper->dataFormat().valueOr(format), type,
                helper->data());
        },
        skipPixels, skipRows, width, height, 1, 0);

    if (texture && !hasNewGLError()) {
        texture->setImageLevelInfo(target, level, internalformat, width, height,
                                   1);
    }
}

void WebGL2RenderingContext::texImage2D(GLenum target, GLint level,
                                        GLint internalformat, GLsizei width,
                                        GLsizei height, GLint border,
                                        GLenum format, GLenum type,
                                        ScriptArrayBufferView srcData,
                                        unsigned long long srcOffset)
{
    ENTER_CONTEXT_SCOPE();

    if (!validateTexLevelAndSize(target, level, width, height)) {
        return;
    }

    WebGLTexture* texture = getBoundTextureObject(target);
    if (texture && texture->isImmutable()) {
        setGLError(GL_INVALID_OPERATION, "Texture is immutable.");
        return;
    }

    if (!hasBoundTexture(target)) {
        setGLError(
            GL_INVALID_OPERATION,
            StringUtils::formatString("target (0x%04X) is not bound.", target)
                .c_str());
        return;
    }

    if (border != 0) {
        setGLError(GL_INVALID_VALUE, "border must be 0.");
        return;
    }

    if (!checkInternalFormat(internalformat, format, type)) {
        return;
    }

    handleTexImageWithArrayBufferView(
        target, level, width, height, 1, format, type, srcData, srcOffset,
        [&](const TexImageHelper* helper) {
            STARFISH_ASSERT(helper != nullptr);
            gl()->texImage2D(target, level, internalformat, width, height, 0,
                             format, type, helper->data());
        });

    if (texture && !hasNewGLError()) {
        texture->setImageLevelInfo(target, level, internalformat, width, height,
                                   1);
    }
}

void WebGL2RenderingContext::texImage3D(GLenum target, GLint level,
                                        GLint internalformat, GLsizei width,
                                        GLsizei height, GLsizei depth,
                                        GLint border, GLenum format,
                                        GLenum type, WebGLintptr pboOffset)
{
    ENTER_CONTEXT_SCOPE();

    if (!validateTexLevelAndSize(target, level, width, height)) {
        return;
    }

    WebGLTexture* texture = getBoundTextureObject(target);
    if (texture && texture->isImmutable()) {
        setGLError(GL_INVALID_OPERATION, "Texture is immutable.");
        return;
    }

    if (!hasBoundTexture(target)) {
        setGLError(
            GL_INVALID_OPERATION,
            StringUtils::formatString("target (0x%04X) is not bound.", target)
                .c_str());
        return;
    }

    if (!checkUnpackFromBuffer()) {
        return;
    }

    if (pboOffset < 0) {
        setGLError(GL_INVALID_VALUE, "negative offset");
        return;
    }

    size_t requiredBytes = 0;
    size_t rowStride = 0;
    if (!computeRequiredUnpackBytes(target, width, height, depth, format, type,
                                    requiredBytes, rowStride)) {
        return;
    }

    GLint bufferSize = 0;
    gl()->getBufferParameteriv(GL_PIXEL_UNPACK_BUFFER, GL_BUFFER_SIZE,
                               &bufferSize);
    if (!isRangeWithin(pboOffset, requiredBytes, bufferSize)) {
        setGLError(GL_INVALID_OPERATION, "buffer too small");
        return;
    }

    gl()->texImage3D(target, level, internalformat, width, height, depth,
                     border, format, type,
                     reinterpret_cast<const void*>(clampToGLintptr(pboOffset)));

    if (texture && !hasNewGLError()) {
        texture->setImageLevelInfo(target, level, internalformat, width, height,
                                   depth);
    }
}

void WebGL2RenderingContext::texImage3D(GLenum target, GLint level,
                                        GLint internalformat, GLsizei width,
                                        GLsizei height, GLsizei depth,
                                        GLint border, GLenum format,
                                        GLenum type, TexImageSource source)
{
    ENTER_CONTEXT_SCOPE();

    if (!validateTexLevelAndSize(target, level, width, height)) {
        return;
    }

    WebGLTexture* texture = getBoundTextureObject(target);
    if (!hasBoundTexture(target)) {
        setGLError(
            GL_INVALID_OPERATION,
            StringUtils::formatString("target (0x%04X) is not bound.", target)
                .c_str());
        return;
    }

    if (border != 0) {
        setGLError(GL_INVALID_VALUE, "border must be 0.");
        return;
    }

    if (!checkInternalFormat(internalformat, format, type)) {
        return;
    }
    if (!Pixel::isTexImageSourceInternalFormat(internalformat)) {
        setGLError(GL_INVALID_VALUE, "internalformat takes no TexImageSource");
        return;
    }

    GLint skipPixels = 0;
    GLint skipRows = 0;
    GLint imageHeight = 0;
    gl()->getIntegerv(GL_UNPACK_SKIP_PIXELS, &skipPixels);
    gl()->getIntegerv(GL_UNPACK_SKIP_ROWS, &skipRows);
    gl()->getIntegerv(GL_UNPACK_IMAGE_HEIGHT, &imageHeight);

    handleTexImageWithImageSource(
        target, format, type, source,
        [&](const TexImageHelper* helper) {
            STARFISH_ASSERT(helper != nullptr);
            gl()->texImage3D(
                target, level, helper->dataFormat().valueOr(internalformat),
                width, height, depth, 0, helper->dataFormat().valueOr(format),
                type, helper->data());
        },
        skipPixels, skipRows, width, height, depth, imageHeight);

    if (texture && !hasNewGLError()) {
        texture->setSize(width, height);
        texture->setImageLevelInfo(target, level, internalformat, width, height,
                                   depth);
    }
}

void WebGL2RenderingContext::texImage3D(GLenum target, GLint level,
                                        GLint internalformat, GLsizei width,
                                        GLsizei height, GLsizei depth,
                                        GLint border, GLenum format,
                                        GLenum type,
                                        Optional<ScriptArrayBufferView> srcData)
{
    ENTER_CONTEXT_SCOPE();

    if (target != GL_TEXTURE_3D && target != GL_TEXTURE_2D_ARRAY) {
        setGLError(GL_INVALID_ENUM, "target is invalid.");
        return;
    }

    if (!validateTexLevelAndSize(target, level, width, height)) {
        return;
    }

    if (border != 0) {
        setGLError(GL_INVALID_VALUE, "border must be 0.");
        return;
    }

    if (internalformat == 0x8227 /* GL_RG */) {
        setGLError(GL_INVALID_VALUE,
                   "unsized GL_RG format not allowed in texImage3D");
        return;
    }

    if (!checkInternalFormat(internalformat, format, type)) {
        return;
    }

    WebGLTexture* texture = getBoundTextureObject(target);
    if (!hasBoundTexture(target)) {
        setGLError(
            GL_INVALID_OPERATION,
            StringUtils::formatString("target (0x%04X) is not bound.", target)
                .c_str());
        return;
    }

    bool allocated = false;
    handleTexImageWithArrayBufferView(
        target, level, width, height, depth, format, type, srcData, 0,
        [&](const TexImageHelper* helper) {
            STARFISH_ASSERT(helper != nullptr);
            gl()->texImage3D(target, level, internalformat, width, height,
                             depth, 0, format, type, helper->data());
        },
        [&]() {
            gl()->texImage3D(target, level, internalformat, width, height,
                             depth, 0, format, type, nullptr);
            allocated = true;
        });

    if (texture && !hasNewGLError()) {
        texture->setImageLevelInfo(target, level, internalformat, width, height,
                                   depth);
        if (allocated) {
            initializeTextureLevel(target, level, width, height, depth, format,
                                   type);
        }
    }
}

void WebGL2RenderingContext::texImage3D(
    GLenum target, GLint level, GLint internalformat, GLsizei width,
    GLsizei height, GLsizei depth, GLint border, GLenum format, GLenum type,
    ScriptArrayBufferView srcData, unsigned long long srcOffset)
{
    ENTER_CONTEXT_SCOPE();

    if (target != GL_TEXTURE_3D && target != GL_TEXTURE_2D_ARRAY) {
        setGLError(GL_INVALID_ENUM, "target is invalid.");
        return;
    }

    if (!validateTexLevelAndSize(target, level, width, height)) {
        return;
    }

    if (border != 0) {
        setGLError(GL_INVALID_VALUE, "border must be 0.");
        return;
    }

    if (internalformat == 0x8227 /* GL_RG */) {
        setGLError(GL_INVALID_VALUE,
                   "unsized GL_RG format not allowed in texImage3D");
        return;
    }

    if (!checkInternalFormat(internalformat, format, type)) {
        return;
    }

    WebGLTexture* texture = getBoundTextureObject(target);
    if (!hasBoundTexture(target)) {
        setGLError(
            GL_INVALID_OPERATION,
            StringUtils::formatString("target (0x%04X) is not bound.", target)
                .c_str());
        return;
    }

    handleTexImageWithArrayBufferView(
        target, level, width, height, depth, format, type, srcData, srcOffset,
        [&](const TexImageHelper* helper) {
            STARFISH_ASSERT(helper != nullptr);
            gl()->texImage3D(target, level, internalformat, width, height,
                             depth, 0, format, type, helper->data());
        });

    if (texture && !hasNewGLError()) {
        texture->setSize(width, height);
        texture->setImageLevelInfo(target, level, internalformat, width, height,
                                   depth);
    }
}

void WebGL2RenderingContext::texSubImage3D(GLenum target, GLint level,
                                           GLint xoffset, GLint yoffset,
                                           GLint zoffset, GLsizei width,
                                           GLsizei height, GLsizei depth,
                                           GLenum format, GLenum type,
                                           WebGLintptr pboOffset)
{
    ENTER_CONTEXT_SCOPE();

    if (target != GL_TEXTURE_3D && target != GL_TEXTURE_2D_ARRAY) {
        setGLError(GL_INVALID_ENUM, "target is invalid.");
        return;
    }

    if (!hasBoundTexture(target)) {
        setGLError(
            GL_INVALID_OPERATION,
            StringUtils::formatString("target (0x%04X) is not bound.", target)
                .c_str());
        return;
    }

    if (!checkUnpackFromBuffer()) {
        return;
    }

    if (pboOffset < 0) {
        setGLError(GL_INVALID_VALUE, "negative offset");
        return;
    }

    size_t requiredBytes = 0;
    size_t rowStride = 0;
    if (!computeRequiredUnpackBytes(target, width, height, depth, format, type,
                                    requiredBytes, rowStride)) {
        return;
    }

    GLint bufferSize = 0;
    gl()->getBufferParameteriv(GL_PIXEL_UNPACK_BUFFER, GL_BUFFER_SIZE,
                               &bufferSize);
    if (!isRangeWithin(pboOffset, requiredBytes, bufferSize)) {
        setGLError(GL_INVALID_OPERATION, "buffer too small");
        return;
    }

    gl()->texSubImage3D(
        target, level, xoffset, yoffset, zoffset, width, height, depth, format,
        type, reinterpret_cast<const void*>(clampToGLintptr(pboOffset)));
}

void WebGL2RenderingContext::texSubImage3D(GLenum target, GLint level,
                                           GLint xoffset, GLint yoffset,
                                           GLint zoffset, GLsizei width,
                                           GLsizei height, GLsizei depth,
                                           GLenum format, GLenum type,
                                           TexImageSource source)
{
    ENTER_CONTEXT_SCOPE();

    if (target != GL_TEXTURE_3D && target != GL_TEXTURE_2D_ARRAY) {
        setGLError(GL_INVALID_ENUM, "target is invalid.");
        return;
    }

    if (!hasBoundTexture(target)) {
        setGLError(
            GL_INVALID_OPERATION,
            StringUtils::formatString("target (0x%04X) is not bound.", target)
                .c_str());
        return;
    }

    GLint skipPixels = 0;
    GLint skipRows = 0;
    GLint imageHeight = 0;
    gl()->getIntegerv(GL_UNPACK_SKIP_PIXELS, &skipPixels);
    gl()->getIntegerv(GL_UNPACK_SKIP_ROWS, &skipRows);
    gl()->getIntegerv(GL_UNPACK_IMAGE_HEIGHT, &imageHeight);

    handleTexImageWithImageSource(
        target, format, type, source,
        [&](const TexImageHelper* helper) {
            STARFISH_ASSERT(helper != nullptr);
            gl()->texSubImage3D(
                target, level, xoffset, yoffset, zoffset, width, height, depth,
                helper->dataFormat().valueOr(format), type, helper->data());
        },
        skipPixels, skipRows, width, height, depth, imageHeight);
}

void WebGL2RenderingContext::texSubImage3D(
    GLenum target, GLint level, GLint xoffset, GLint yoffset, GLint zoffset,
    GLsizei width, GLsizei height, GLsizei depth, GLenum format, GLenum type,
    Optional<ScriptArrayBufferView> srcData, unsigned long long srcOffset)
{
    ENTER_CONTEXT_SCOPE();

    if (target != GL_TEXTURE_3D && target != GL_TEXTURE_2D_ARRAY) {
        setGLError(GL_INVALID_ENUM, "target is invalid.");
        return;
    }

    if (!Pixel::isKnownFormatWebGL2(format) ||
        !Pixel::isKnownTypeWebGL2(type)) {
        setGLError(GL_INVALID_ENUM, "format or type is invalid.");
        return;
    }

    if (!hasBoundTexture(target)) {
        setGLError(
            GL_INVALID_OPERATION,
            StringUtils::formatString("target (0x%04X) is not bound.", target)
                .c_str());
        return;
    }

    if (!srcData.hasValue()) {
        setGLError(GL_INVALID_VALUE, "srcData is null.");
        return;
    }

    handleTexImageWithArrayBufferView(
        target, level, width, height, depth, format, type, srcData, srcOffset,
        [&](const TexImageHelper* helper) {
            STARFISH_ASSERT(helper != nullptr);
            gl()->texSubImage3D(target, level, xoffset, yoffset, zoffset, width,
                                height, depth, format, type, helper->data());
        });
}

void WebGL2RenderingContext::texSubImage2D(GLenum target, GLint level,
                                           GLint xoffset, GLint yoffset,
                                           GLsizei width, GLsizei height,
                                           GLenum format, GLenum type,
                                           WebGLintptr pboOffset)
{
    ENTER_CONTEXT_SCOPE();

    if (!hasBoundTexture(target)) {
        setGLError(
            GL_INVALID_OPERATION,
            StringUtils::formatString("target (0x%04X) is not bound.", target)
                .c_str());
        return;
    }

    if (!checkUnpackFromBuffer()) {
        return;
    }

    if (pboOffset < 0) {
        setGLError(GL_INVALID_VALUE, "negative offset");
        return;
    }

    size_t requiredBytes = 0;
    size_t rowStride = 0;
    if (!computeRequiredUnpackBytes(target, width, height, 1, format, type,
                                    requiredBytes, rowStride)) {
        return;
    }

    GLint bufferSize = 0;
    gl()->getBufferParameteriv(GL_PIXEL_UNPACK_BUFFER, GL_BUFFER_SIZE,
                               &bufferSize);
    if (!isRangeWithin(pboOffset, requiredBytes, bufferSize)) {
        setGLError(GL_INVALID_OPERATION, "buffer too small");
        return;
    }

    gl()->texSubImage2D(
        target, level, xoffset, yoffset, width, height, format, type,
        reinterpret_cast<const void*>(clampToGLintptr(pboOffset)));
}

void WebGL2RenderingContext::texSubImage2D(GLenum target, GLint level,
                                           GLint xoffset, GLint yoffset,
                                           GLsizei width, GLsizei height,
                                           GLenum format, GLenum type,
                                           TexImageSource source)
{
    ENTER_CONTEXT_SCOPE();

    if (!hasBoundTexture(target)) {
        setGLError(
            GL_INVALID_OPERATION,
            StringUtils::formatString("target (0x%04X) is not bound.", target)
                .c_str());
        return;
    }

    GLint skipPixels = 0;
    GLint skipRows = 0;
    gl()->getIntegerv(GL_UNPACK_SKIP_PIXELS, &skipPixels);
    gl()->getIntegerv(GL_UNPACK_SKIP_ROWS, &skipRows);

    handleTexImageWithImageSource(
        target, format, type, source,
        [&](const TexImageHelper* helper) {
            STARFISH_ASSERT(helper != nullptr);
            gl()->texSubImage2D(target, level, xoffset, yoffset, width, height,
                                helper->dataFormat().valueOr(format), type,
                                helper->data());
        },
        skipPixels, skipRows, width, height, 1, 0);
}

void WebGL2RenderingContext::texSubImage2D(GLenum target, GLint level,
                                           GLint xoffset, GLint yoffset,
                                           GLsizei width, GLsizei height,
                                           GLenum format, GLenum type,
                                           ScriptArrayBufferView srcData,
                                           unsigned long long srcOffset)
{
    ENTER_CONTEXT_SCOPE();

    if (!hasBoundTexture(target)) {
        setGLError(
            GL_INVALID_OPERATION,
            StringUtils::formatString("target (0x%04X) is not bound.", target)
                .c_str());
        return;
    }

    handleTexImageWithArrayBufferView(
        target, level, width, height, 1, format, type, srcData, srcOffset,
        [&](const TexImageHelper* helper) {
            STARFISH_ASSERT(helper != nullptr);
            gl()->texSubImage2D(target, level, xoffset, yoffset, width, height,
                                format, type, helper->data());
        });
}

void WebGL2RenderingContext::texSubImage2D(
    GLenum target, GLint level, GLint xoffset, GLint yoffset, GLsizei width,
    GLsizei height, GLenum format, GLenum type,
    Optional<ScriptArrayBufferView> pixels)
{
    WebGLRenderingContext::texSubImage2D(target, level, xoffset, yoffset, width,
                                         height, format, type, pixels);
}

void WebGL2RenderingContext::texSubImage2D(GLenum target, GLint level,
                                           GLint xoffset, GLint yoffset,
                                           GLenum format, GLenum type,
                                           TexImageSource source)
{
    WebGLRenderingContext::texSubImage2D(target, level, xoffset, yoffset,
                                         format, type, source);
}

// The offset overloads read the bound PIXEL_UNPACK_BUFFER, whose data is
// neither flipped nor premultiplied (WebGL 2.0, "Pixel store parameter
// constraints").
bool WebGL2RenderingContext::checkUnpackFromBuffer()
{
    if (!checkUnpackBufferBinding(true)) {
        return false;
    }
    if (unpackFlipY() || unpackPremultiplyAlpha()) {
        setGLError(GL_INVALID_OPERATION,
                   "UNPACK_FLIP_Y_WEBGL or UNPACK_PREMULTIPLY_ALPHA_WEBGL is "
                   "set for an upload from a PIXEL_UNPACK_BUFFER.");
        return false;
    }
    return true;
}

// srcOffset and srcLengthOverride count elements of srcData; a zero
// srcLengthOverride takes the rest of the view.
bool WebGL2RenderingContext::sliceCompressedTexData(
    ScriptArrayBufferView srcData, unsigned long long srcOffset,
    GLuint srcLengthOverride, const uint8_t*& data, size_t& byteLength)
{
    if (!checkUnpackBufferBinding(false)) {
        return false;
    }

    size_t length = srcData->isDataViewObject() ? srcData->byteLength()
                                                : srcData->arrayLength();
    size_t elementSize = viewElementSize(srcData);
    if (srcOffset > length || srcLengthOverride > length - srcOffset) {
        setGLError(GL_INVALID_VALUE,
                   "srcOffset or srcLengthOverride is out of range.");
        return false;
    }
    size_t count = srcLengthOverride ? srcLengthOverride : length - srcOffset;
    data = srcData->rawBuffer() + srcOffset * elementSize;
    byteLength = count * elementSize;
    return true;
}

void WebGL2RenderingContext::compressedTexImage2D(
    GLenum target, GLint level, GLenum internalformat, GLsizei width,
    GLsizei height, GLint border, GLsizei imageSize, WebGLintptr offset)
{
    ENTER_CONTEXT_SCOPE();

    if (checkUnpackBufferBinding(true)) {
        compressedTexImage(
            target, false, level, internalformat, width, height, 1, border,
            imageSize, reinterpret_cast<const void*>(clampToGLintptr(offset)));
    }
}

void WebGL2RenderingContext::compressedTexImage2D(
    GLenum target, GLint level, GLenum internalformat, GLsizei width,
    GLsizei height, GLint border, ScriptArrayBufferView srcData,
    unsigned long long srcOffset, GLuint srcLengthOverride)
{
    ENTER_CONTEXT_SCOPE();

    const uint8_t* data;
    size_t byteLength;
    if (sliceCompressedTexData(srcData, srcOffset, srcLengthOverride, data,
                               byteLength)) {
        compressedTexImage(target, false, level, internalformat, width, height,
                           1, border, byteLength, data);
    }
}

void WebGL2RenderingContext::compressedTexSubImage2D(
    GLenum target, GLint level, GLint xoffset, GLint yoffset, GLsizei width,
    GLsizei height, GLenum format, GLsizei imageSize, WebGLintptr offset)
{
    ENTER_CONTEXT_SCOPE();

    if (checkUnpackBufferBinding(true)) {
        compressedTexSubImage(
            target, false, level, xoffset, yoffset, 0, width, height, 1, format,
            imageSize, reinterpret_cast<const void*>(clampToGLintptr(offset)));
    }
}

void WebGL2RenderingContext::compressedTexSubImage2D(
    GLenum target, GLint level, GLint xoffset, GLint yoffset, GLsizei width,
    GLsizei height, GLenum format, ScriptArrayBufferView srcData,
    unsigned long long srcOffset, GLuint srcLengthOverride)
{
    ENTER_CONTEXT_SCOPE();

    const uint8_t* data;
    size_t byteLength;
    if (sliceCompressedTexData(srcData, srcOffset, srcLengthOverride, data,
                               byteLength)) {
        compressedTexSubImage(target, false, level, xoffset, yoffset, 0, width,
                              height, 1, format, byteLength, data);
    }
}

void WebGL2RenderingContext::compressedTexImage3D(GLenum target, GLint level,
                                                  GLenum internalformat,
                                                  GLsizei width, GLsizei height,
                                                  GLsizei depth, GLint border,
                                                  GLsizei imageSize,
                                                  WebGLintptr offset)
{
    ENTER_CONTEXT_SCOPE();

    if (checkUnpackBufferBinding(true)) {
        compressedTexImage(
            target, true, level, internalformat, width, height, depth, border,
            imageSize, reinterpret_cast<const void*>(clampToGLintptr(offset)));
    }
}

void WebGL2RenderingContext::compressedTexImage3D(
    GLenum target, GLint level, GLenum internalformat, GLsizei width,
    GLsizei height, GLsizei depth, GLint border, ScriptArrayBufferView srcData,
    unsigned long long srcOffset, GLuint srcLengthOverride)
{
    ENTER_CONTEXT_SCOPE();

    const uint8_t* data;
    size_t byteLength;
    if (sliceCompressedTexData(srcData, srcOffset, srcLengthOverride, data,
                               byteLength)) {
        compressedTexImage(target, true, level, internalformat, width, height,
                           depth, border, byteLength, data);
    }
}

void WebGL2RenderingContext::compressedTexSubImage3D(
    GLenum target, GLint level, GLint xoffset, GLint yoffset, GLint zoffset,
    GLsizei width, GLsizei height, GLsizei depth, GLenum format,
    GLsizei imageSize, WebGLintptr offset)
{
    ENTER_CONTEXT_SCOPE();

    if (checkUnpackBufferBinding(true)) {
        compressedTexSubImage(
            target, true, level, xoffset, yoffset, zoffset, width, height,
            depth, format, imageSize,
            reinterpret_cast<const void*>(clampToGLintptr(offset)));
    }
}

void WebGL2RenderingContext::compressedTexSubImage3D(
    GLenum target, GLint level, GLint xoffset, GLint yoffset, GLint zoffset,
    GLsizei width, GLsizei height, GLsizei depth, GLenum format,
    ScriptArrayBufferView srcData, unsigned long long srcOffset,
    GLuint srcLengthOverride)
{
    ENTER_CONTEXT_SCOPE();

    const uint8_t* data;
    size_t byteLength;
    if (sliceCompressedTexData(srcData, srcOffset, srcLengthOverride, data,
                               byteLength)) {
        compressedTexSubImage(target, true, level, xoffset, yoffset, zoffset,
                              width, height, depth, format, byteLength, data);
    }
}

void WebGL2RenderingContext::uniform1fv(
    Optional<WebGLUniformLocation*> location, Float32List data,
    unsigned long long srcOffset, GLuint srcLength)
{
    implementUniformNfv(1, &GL::uniform1fv, location, data, srcOffset,
                        srcLength);
}

void WebGL2RenderingContext::uniform2fv(
    Optional<WebGLUniformLocation*> location, Float32List data,
    unsigned long long srcOffset, GLuint srcLength)
{
    implementUniformNfv(2, &GL::uniform2fv, location, data, srcOffset,
                        srcLength);
}

void WebGL2RenderingContext::uniform3fv(
    Optional<WebGLUniformLocation*> location, Float32List data,
    unsigned long long srcOffset, GLuint srcLength)
{
    implementUniformNfv(3, &GL::uniform3fv, location, data, srcOffset,
                        srcLength);
}

void WebGL2RenderingContext::uniform4fv(
    Optional<WebGLUniformLocation*> location, Float32List data,
    unsigned long long srcOffset, GLuint srcLength)
{
    implementUniformNfv(4, &GL::uniform4fv, location, data, srcOffset,
                        srcLength);
}

void WebGL2RenderingContext::uniform1iv(
    Optional<WebGLUniformLocation*> location, Int32List data,
    unsigned long long srcOffset, GLuint srcLength)
{
    implementUniformNiv(1, &GL::uniform1iv, location, data, srcOffset,
                        srcLength);
}

void WebGL2RenderingContext::uniform2iv(
    Optional<WebGLUniformLocation*> location, Int32List data,
    unsigned long long srcOffset, GLuint srcLength)
{
    implementUniformNiv(2, &GL::uniform2iv, location, data, srcOffset,
                        srcLength);
}

void WebGL2RenderingContext::uniform3iv(
    Optional<WebGLUniformLocation*> location, Int32List data,
    unsigned long long srcOffset, GLuint srcLength)
{
    implementUniformNiv(3, &GL::uniform3iv, location, data, srcOffset,
                        srcLength);
}

void WebGL2RenderingContext::uniform4iv(
    Optional<WebGLUniformLocation*> location, Int32List data,
    unsigned long long srcOffset, GLuint srcLength)
{
    implementUniformNiv(4, &GL::uniform4iv, location, data, srcOffset,
                        srcLength);
}

void WebGL2RenderingContext::uniformMatrix2fv(
    Optional<WebGLUniformLocation*> location, GLboolean transpose,
    Float32List data, unsigned long long srcOffset, GLuint srcLength)
{
    implementUniformMatrixMxNfv(2, 2, &GL::uniformMatrix2fv, location,
                                transpose, data, srcOffset, srcLength);
}

void WebGL2RenderingContext::uniformMatrix3fv(
    Optional<WebGLUniformLocation*> location, GLboolean transpose,
    Float32List data, unsigned long long srcOffset, GLuint srcLength)
{
    implementUniformMatrixMxNfv(3, 3, &GL::uniformMatrix3fv, location,
                                transpose, data, srcOffset, srcLength);
}

void WebGL2RenderingContext::uniformMatrix4fv(
    Optional<WebGLUniformLocation*> location, GLboolean transpose,
    Float32List data, unsigned long long srcOffset, GLuint srcLength)
{
    implementUniformMatrixMxNfv(4, 4, &GL::uniformMatrix4fv, location,
                                transpose, data, srcOffset, srcLength);
}

static bool isSupportedReadPixelsFormat(GLenum format)
{
    switch (format) {
    case GL_ALPHA:
    case GL_RGB:
    case GL_RGBA:
    case GL_RGBA_INTEGER:
    case GL_RGB_INTEGER:
    case GL_RG:
    case GL_RG_INTEGER:
    case GL_RED:
    case GL_RED_INTEGER:
        return true;
    default:
        return false;
    }
}

static bool isSupportedReadPixelsType(GLenum type, size_t& alignment)
{
    switch (type) {
    case GL_UNSIGNED_BYTE:
    case GL_BYTE:
        alignment = 1;
        return true;
    case GL_UNSIGNED_SHORT:
    case GL_SHORT:
    case GL_HALF_FLOAT:
    case GL_UNSIGNED_SHORT_5_6_5:
    case GL_UNSIGNED_SHORT_4_4_4_4:
    case GL_UNSIGNED_SHORT_5_5_5_1:
        alignment = 2;
        return true;
    case GL_UNSIGNED_INT:
    case GL_INT:
    case GL_FLOAT:
    case GL_UNSIGNED_INT_2_10_10_10_REV:
    case GL_UNSIGNED_INT_10F_11F_11F_REV:
    case GL_UNSIGNED_INT_5_9_9_9_REV:
        alignment = 4;
        return true;
    default:
        return false;
    }
}

bool WebGL2RenderingContext::isReadBufferNone()
{
    if (!m_readFramebuffer) {
        return m_defaultReadBuffer == GL_NONE;
    }
    return m_readFramebuffer.value()->readBuffer() == GL_NONE;
}

void WebGL2RenderingContext::readPixels(GLint x, GLint y, GLsizei width,
                                        GLsizei height, GLenum format,
                                        GLenum type,
                                        Optional<ScriptArrayBufferView> dstData)
{
    if (isReadBufferNone()) {
        setGLError(GL_INVALID_OPERATION, "readBuffer is GL_NONE");
        return;
    }
    // OpenGL ES 3.0 §4.3.2: anything outside the read formats and types is
    // INVALID_ENUM, ahead of the format/type combination check.
    size_t alignment = 1;
    if (!isSupportedReadPixelsFormat(format) ||
        !isSupportedReadPixelsType(type, alignment)) {
        setGLError(GL_INVALID_ENUM);
        return;
    }
    WebGLRenderingContext::readPixels(x, y, width, height, format, type,
                                      dstData);
}

void WebGL2RenderingContext::readPixels(GLint x, GLint y, GLsizei width,
                                        GLsizei height, GLenum format,
                                        GLenum type, WebGLintptr offset)
{
    ENTER_CONTEXT_SCOPE();
    completePendingJobs();

    if (isReadBufferNone()) {
        setGLError(GL_INVALID_OPERATION, "readBuffer is GL_NONE");
        return;
    }

    if (width < 0 || height < 0 || offset < 0) {
        setGLError(GL_INVALID_VALUE);
        return;
    }

    size_t alignment = 1;
    if (!isSupportedReadPixelsFormat(format) ||
        !isSupportedReadPixelsType(type, alignment)) {
        setGLError(GL_INVALID_ENUM);
        return;
    }

    GLint packBuffer = 0;
    gl()->getIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &packBuffer);
    if (!packBuffer) {
        setGLError(GL_INVALID_OPERATION, "PIXEL_PACK_BUFFER is not bound");
        return;
    }
    if (!validateBufferAccess(GL_PIXEL_PACK_BUFFER, BufferAccess::Use)) {
        return;
    }

    if (offset % alignment != 0) {
        setGLError(GL_INVALID_OPERATION, "Offset not aligned");
        return;
    }

    size_t requiredSize = 0;
    if (!computeRequiredPackBytes(width, height, format, type, requiredSize)) {
        return;
    }
    GLint bufferSize = 0;
    gl()->getBufferParameteriv(GL_PIXEL_PACK_BUFFER, GL_BUFFER_SIZE,
                               &bufferSize);
    if (!isRangeWithin(offset, requiredSize, bufferSize)) {
        setGLError(GL_INVALID_OPERATION, "Buffer not large enough");
        return;
    }

    if (!validateFramebufferComplete(GL_READ_FRAMEBUFFER)) {
        return;
    }

    readFromReadFramebuffer([&] {
        gl()->readPixels(x, y, width, height, format, type,
                         reinterpret_cast<void*>(clampToGLintptr(offset)));
    });
}

void WebGL2RenderingContext::readPixels(GLint x, GLint y, GLsizei width,
                                        GLsizei height, GLenum format,
                                        GLenum type,
                                        ScriptArrayBufferView dstData,
                                        unsigned long long dstOffset)
{
    ENTER_CONTEXT_SCOPE();
    completePendingJobs();

    if (isReadBufferNone()) {
        setGLError(GL_INVALID_OPERATION, "readBuffer is GL_NONE");
        return;
    }

    if (width < 0 || height < 0) {
        setGLError(GL_INVALID_VALUE);
        return;
    }

    size_t alignment = 1;
    if (!isSupportedReadPixelsFormat(format) ||
        !isSupportedReadPixelsType(type, alignment)) {
        setGLError(GL_INVALID_ENUM);
        return;
    }

    GLint packBuffer = 0;
    gl()->getIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &packBuffer);
    if (packBuffer) {
        setGLError(GL_INVALID_OPERATION, "PIXEL_PACK_BUFFER is bound");
        return;
    }

    ScriptArrayBufferView pixelsView = dstData;
    bool isTypeMatched = false;
    if (type == GL_UNSIGNED_BYTE) {
        isTypeMatched = (pixelsView->isUint8ArrayObject() ||
                         pixelsView->isUint8ClampedArrayObject());
    } else if (type == GL_UNSIGNED_SHORT_5_6_5 ||
               type == GL_UNSIGNED_SHORT_4_4_4_4 ||
               type == GL_UNSIGNED_SHORT_5_5_5_1 || type == GL_UNSIGNED_SHORT ||
               type == GL_HALF_FLOAT) {
        isTypeMatched = pixelsView->isUint16ArrayObject();
    } else if (type == GL_BYTE) {
        isTypeMatched = pixelsView->isInt8ArrayObject();
    } else if (type == GL_SHORT) {
        isTypeMatched = pixelsView->isInt16ArrayObject();
    } else if (type == GL_INT) {
        isTypeMatched = pixelsView->isInt32ArrayObject();
    } else if (type == GL_UNSIGNED_INT) {
        isTypeMatched = pixelsView->isUint32ArrayObject();
    } else if (type == GL_FLOAT) {
        isTypeMatched = pixelsView->isFloat32ArrayObject();
    }

    if (!isTypeMatched) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    bool isIntegerFormat =
        (format == GL_RGBA_INTEGER || format == GL_RGB_INTEGER ||
         format == GL_RG_INTEGER || format == GL_RED_INTEGER);
    bool isIntegerType =
        (type == GL_INT || type == GL_UNSIGNED_INT || type == GL_SHORT ||
         type == GL_UNSIGNED_SHORT || type == GL_BYTE ||
         type == GL_UNSIGNED_BYTE || type == GL_UNSIGNED_INT_2_10_10_10_REV);
    bool isNormalizedFloatFormat = (format == GL_RGBA || format == GL_RGB ||
                                    format == GL_RG || format == GL_RED);
    bool isNormalizedFloatType =
        (type == GL_UNSIGNED_BYTE || type == GL_BYTE || type == GL_FLOAT ||
         type == GL_HALF_FLOAT || type == GL_UNSIGNED_SHORT_5_6_5 ||
         type == GL_UNSIGNED_SHORT_4_4_4_4 ||
         type == GL_UNSIGNED_SHORT_5_5_5_1 ||
         type == GL_UNSIGNED_INT_2_10_10_10_REV);
    bool isValidCombination =
        (isNormalizedFloatFormat && isNormalizedFloatType) ||
        (isIntegerFormat && isIntegerType);

    if (!isValidCombination) {
        setGLError(GL_INVALID_OPERATION);
        return;
    }

    size_t elementSize = viewElementSize(dstData);
    size_t elementCount = dstData->isDataViewObject() ? dstData->byteLength()
                                                      : dstData->arrayLength();

    if (dstOffset > elementCount) {
        setGLError(GL_INVALID_VALUE, "dstOffset is out of bounds");
        return;
    }

    size_t byteLengthOfPixels = 0;
    if (!computeRequiredPackBytes(width, height, format, type,
                                  byteLengthOfPixels)) {
        return;
    }
    size_t remainingBytes = dstData->byteLength() - (dstOffset * elementSize);

    if (remainingBytes < byteLengthOfPixels) {
        setGLError(GL_INVALID_OPERATION, "buffer view is too small");
        return;
    }

    if (!validateFramebufferComplete(GL_READ_FRAMEBUFFER)) {
        return;
    }

    GLvoid* data = dstData->rawBuffer() + (dstOffset * elementSize);
    readFromReadFramebuffer(
        [&] { gl()->readPixels(x, y, width, height, format, type, data); });
}

void WebGL2RenderingContext::copyTexSubImage3D(GLenum target, GLint level,
                                               GLint xoffset, GLint yoffset,
                                               GLint zoffset, GLint x, GLint y,
                                               GLsizei width, GLsizei height)
{
    ENTER_CONTEXT_SCOPE();
    completePendingJobs();

    if (target != GL_TEXTURE_3D && target != GL_TEXTURE_2D_ARRAY) {
        setGLError(GL_INVALID_ENUM, "Invalid texture target");
        return;
    }

    if (level < 0 || xoffset < 0 || yoffset < 0 || zoffset < 0 || width < 0 ||
        height < 0) {
        setGLError(GL_INVALID_VALUE, "negative offset or dimension");
        return;
    }

    WebGLTexture* texture = getBoundTextureObject(target);
    if (!texture || !hasBoundTexture(target)) {
        setGLError(GL_INVALID_OPERATION, "No texture bound to target");
        return;
    }

    if (!validateFramebufferComplete(GL_READ_FRAMEBUFFER)) {
        return;
    }

    // OpenGL ES 3.0.6 §4.4.3.2: the destination is the image the read
    // buffer reads.
    WebGLFramebuffer* readFb =
        getBoundFramebuffer(GL_READ_FRAMEBUFFER).valueOrNull();
    if (readFb && readFb->readBufferIs(texture, target, level, zoffset)) {
        setGLError(GL_INVALID_OPERATION,
                   "Feedback loop detected in copyTexSubImage3D");
        return;
    }

    const TextureImageLevelInfo* destination =
        texture->getImageLevelInfo(target, level);
    CopyRect rect = { xoffset, yoffset, x, y, width, height };
    if (!clipCopyToReadFramebuffer(
            destination, destination ? destination->depth : 0, zoffset, rect)) {
        return;
    }
    readFromReadFramebuffer([&] {
        gl()->copyTexSubImage3D(target, level, rect.xoffset, rect.yoffset,
                                zoffset, rect.x, rect.y, rect.width,
                                rect.height);
    });
}

} // namespace Starfish

#endif // defined(STARFISH_ENABLE_CANVAS) && defined(STARFISH_ENABLE_WEBGL)
