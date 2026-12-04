/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd
 *
 * This library is free software; you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 */

#ifndef __StarfishOffscreenCanvas__
#define __StarfishOffscreenCanvas__

#ifdef STARFISH_ENABLE_CANVAS

#include "core/dom/EventTarget.h"

#include "core/serialize/Serializer.h"

namespace Starfish {

class CanvasRenderingContext;
class OffscreenCanvasRenderingContext2D;
class
    OffscreenCanvasRenderingContext2DOrWebGLRenderingContextOrWebGL2RenderingContext;
class WebGLRenderingContext;
using OffscreenRenderingContext =
    OffscreenCanvasRenderingContext2DOrWebGLRenderingContextOrWebGL2RenderingContext;

class OffscreenCanvas : public EventTarget, public Transferable {
public:
    bool isTransferable() const override;
    Transferable* toTransferable() const override;
    TransferedData* transfer() override;
    void transferReceive(TransferedData*) override;
    OffscreenCanvas(ExecutionContext* executionContext, uint64_t width,
                    uint64_t height);
    void init(ScriptBindingInstance* instance, void* domObjectPointer) override;
    bool isOffscreenCanvas() const override;

    ExecutionContext* executionContext() const override
    {
        return m_executionContext;
    }

    uint64_t width() const
    {
        return m_width;
    }
    uint64_t height() const
    {
        return m_height;
    }
    void setWidth(uint64_t width);
    void setHeight(uint64_t height);

    Optional<OffscreenRenderingContext> getContext(String* contextId,
                                                   ScriptValue options);

    // The context, if it is a 2D one.
    Optional<OffscreenCanvasRenderingContext2D*> context2D();
    // The context, if it is a WebGL or a WebGL 2 one.
    Optional<WebGLRenderingContext*> contextWebGL();

private:
    enum class ContextMode : uint8_t { None, Canvas2D, WebGL, WebGL2 };

    void resetBitmap(bool isSizeChanged);

    ExecutionContext* m_executionContext;
    CanvasRenderingContext* m_context;
    ContextMode m_contextMode;
    uint64_t m_width;
    uint64_t m_height;
};

} // namespace Starfish

#endif
#endif
