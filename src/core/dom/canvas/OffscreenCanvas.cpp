/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd
 *
 * This library is free software; you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 */

#ifdef STARFISH_ENABLE_CANVAS

#include "StarfishConfig.h"
#include "Starfish.h"
#include "binding/generated/OffscreenCanvasRenderingContext2DOrWebGLRenderingContextOrWebGL2RenderingContextUnion.h"
#include "core/dom/DOMException.h"
#include "core/dom/ExecutionContext.h"
#include "core/dom/canvas/OffscreenCanvas.h"
#include "core/dom/canvas/OffscreenCanvasRenderingContext2D.h"
#include "core/dom/canvas/webgl/WebGL2RenderingContext.h"
#include "core/dom/canvas/webgl/WebGLRenderingContext.h"
#include "core/page/WebBase.h"

namespace Starfish {

OffscreenCanvas::OffscreenCanvas(ExecutionContext* executionContext,
                                 uint64_t width, uint64_t height)
    : m_executionContext(executionContext)
    , m_context(nullptr)
    , m_contextMode(ContextMode::None)
    , m_width(width)
    , m_height(height)
{
}

Optional<OffscreenCanvasRenderingContext2D*> OffscreenCanvas::context2D()
{
    if (m_contextMode != ContextMode::Canvas2D) {
        return NullOption;
    }
    return static_cast<OffscreenCanvasRenderingContext2D*>(m_context);
}

Optional<WebGLRenderingContext*> OffscreenCanvas::contextWebGL()
{
#if defined(STARFISH_ENABLE_WEBGL)
    if (m_contextMode == ContextMode::WebGL ||
        m_contextMode == ContextMode::WebGL2) {
        return static_cast<WebGLRenderingContext*>(m_context);
    }
#endif
    return NullOption;
}

class TransferredOffscreenCanvas final : public TransferedPlatformObjectData {
public:
    TransferredOffscreenCanvas(uint64_t width, uint64_t height)
        : m_width(width)
        , m_height(height)
    {
    }
    ScriptWrappable* createTransferReceivingInstance(
        ExecutionContext* context) const override
    {
        return new OffscreenCanvas(context, m_width, m_height);
    }

private:
    uint64_t m_width, m_height;
};

TransferedData* OffscreenCanvas::transfer()
{
    if (m_context) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR);
    }
    auto* record = new TransferredOffscreenCanvas(m_width, m_height);
    m_width = m_height = 0;
    return record;
}

void OffscreenCanvas::transferReceive(TransferedData*)
{
}

void OffscreenCanvas::setWidth(uint64_t width)
{
    const bool isChanged = m_width != width;
    m_width = width;
    resetBitmap(isChanged);
}

void OffscreenCanvas::setHeight(uint64_t height)
{
    const bool isChanged = m_height != height;
    m_height = height;
    resetBitmap(isChanged);
}

void OffscreenCanvas::resetBitmap(bool isSizeChanged)
{
    // Setting the size clears a 2D bitmap even when the size stays as it was
    // (HTML, "The OffscreenCanvas interface"). A WebGL drawing buffer is made
    // anew only when the size changes (WebGL 1.0 §2.2), and is never tainted.
    if (!m_context || (!isSizeChanged && contextWebGL())) {
        return;
    }
    m_context->onResize();
    m_context->setOriginCleanFlag(true);
}

// A context stays the canvas's only one: asking for it again returns it, and
// asking for another kind returns null (HTML, "getContext()").
Optional<OffscreenRenderingContext> OffscreenCanvas::getContext(
    String* contextId, ScriptValue options)
{
    if (isDetached()) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR);
    }
    if (contextId->isEmpty()) {
        throw new DOMException(executionContext(),
                               DOMException::SCRIPT_TYPE_ERR,
                               "Invalid OffscreenCanvas context type");
    }
    if (contextId->equals("2d")) {
        if (m_contextMode == ContextMode::None) {
            m_context = new OffscreenCanvasRenderingContext2D(this);
            m_contextMode = ContextMode::Canvas2D;
        }
        if (m_contextMode == ContextMode::Canvas2D) {
            return OffscreenRenderingContext::
                createOffscreenCanvasRenderingContext2D(context2D().value());
        }
#if defined(STARFISH_ENABLE_WEBGL)
    } else if (contextId->equals("webgl") || contextId->equals("webgl2")) {
        // The WebGL drawing buffer uses the window renderer.
        if (!executionContext()->webBase()->isWebView() ||
            executionContext()->starfish()->isHeadless()) {
            return NullOption;
        }
        const ContextMode mode = contextId->equals("webgl")
                                     ? ContextMode::WebGL
                                     : ContextMode::WebGL2;
        if (m_contextMode == ContextMode::None) {
            // Converting the options runs script. It may throw, which leaves
            // the canvas as it is; give the canvas its context first, which
            // then stays the only one; or detach the canvas, which cannot
            // get a context any more.
            const WebGLContextAttributes attributes =
                WebGLRenderingContext::contextAttributesFromOptions(
                    executionContext()->scriptBindingInstance(), options);
            if (isDetached()) {
                throw new DOMException(executionContext(),
                                       DOMException::INVALID_STATE_ERR);
            }
            if (m_contextMode == ContextMode::None) {
                WebGLRenderingContext* context;
                if (mode == ContextMode::WebGL) {
                    context = new WebGLRenderingContext(this);
                } else {
                    context = new WebGL2RenderingContext(this);
                }
                context->preInitialize(attributes);
                context->initialize();
                context->setOriginCleanFlag(true);
                m_context = context;
                m_contextMode = mode;
            }
        }
        if (m_contextMode != mode) {
            return NullOption;
        }
        if (mode == ContextMode::WebGL) {
            return OffscreenRenderingContext::createWebGLRenderingContext(
                contextWebGL().value());
        }
        return OffscreenRenderingContext::createWebGL2RenderingContext(
            static_cast<WebGL2RenderingContext*>(m_context));
#endif
    }
    return NullOption;
}

OffscreenCanvasRenderingContext2D::OffscreenCanvasRenderingContext2D(
    OffscreenCanvas* owner)
    : CanvasRenderingContext2DMixIn(owner->executionContext(), NullOption)
    , m_owner(owner)
{
    initialize();
    setOriginCleanFlag(true);
}

void OffscreenCanvasRenderingContext2D::initialize()
{
    initializeBitmap(std::min<uint64_t>(m_owner->width(), UINT32_MAX),
                     std::min<uint64_t>(m_owner->height(), UINT32_MAX));
}

} // namespace Starfish

#endif
