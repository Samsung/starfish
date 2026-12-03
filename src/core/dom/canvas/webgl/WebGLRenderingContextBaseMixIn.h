/*
 * Copyright (c) 2023-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishWebGLRenderingContextBaseMixIn__
#define __StarfishWebGLRenderingContextBaseMixIn__

#if defined(STARFISH_ENABLE_CANVAS) && defined(STARFISH_ENABLE_WEBGL)

#include "core/dom/canvas/CanvasRenderingContext.h"
#include "core/dom/canvas/webgl/gl/FramebufferTexture.h"
#include "core/dom/canvas/webgl/gl/GLContext.h"
#include <memory>

namespace Starfish {

class Canvas;
class CanvasSurface;
class HTMLCanvasElementOrOffscreenCanvas;
class OffscreenCanvas;
class WebView;
class Window;

class WebGLRenderingContextBaseMixIn : public CanvasRenderingContext {
public:
    WebGLRenderingContextBaseMixIn(HTMLCanvasElement* ownerHTMLCanvasElement);
    // An OffscreenCanvas is never composited: its drawing buffer is not
    // presented, so it is not cleared between frames either.
    WebGLRenderingContextBaseMixIn(OffscreenCanvas* ownerOffscreenCanvas);
    virtual ~WebGLRenderingContextBaseMixIn()
    {
    }

    void initialize() override;
    void flushForReadback() override;
    void onResize() override;
    CanvasSurface* surface() override;

    void resetSurface();
    void finalize();

protected:
    // Called with the context current right before it is destroyed, to free
    // GL objects the engine created in it on its own.
    virtual void releaseInternalGLObjects()
    {
    }

    // Called once from the GC finalizer, after finalize(), to free members
    // that live outside the GC heap and so are not reclaimed with the object.
    virtual void releaseOutOfHeapMembers()
    {
    }

public:
    void* operator new(size_t size)
    {
        bool& typeInited =
            GCDescriptorCache<WebGLRenderingContextBaseMixIn>::inited;
        GC_descr& descr =
            GCDescriptorCache<WebGLRenderingContextBaseMixIn>::descr;
        if (!typeInited) {
            GC_word desc[GC_BITMAP_SIZE(WebGLRenderingContextBaseMixIn)] = {
                0
            };
            WebGLRenderingContextBaseMixIn::fillGCDescriptor(desc);
            descr = GC_make_descriptor(
                desc, GC_WORD_LEN(WebGLRenderingContextBaseMixIn));
            typeInited = true;
        }
        return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
    }
    void* operator new[](size_t size) = delete;

    HTMLCanvasElementOrOffscreenCanvas canvas();

protected:
    static inline void fillGCDescriptor(GC_word* desc)
    {
        CanvasRenderingContext::fillGCDescriptor(desc);
        GC_set_bit(desc, GC_WORD_OFFSET(WebGLRenderingContextBaseMixIn,
                                        m_ownerHTMLCanvasElement));
        GC_set_bit(desc, GC_WORD_OFFSET(WebGLRenderingContextBaseMixIn,
                                        m_ownerOffscreenCanvas));
        GC_set_bit(desc, GC_WORD_OFFSET(WebGLRenderingContextBaseMixIn,
                                        m_canvasSurface));
    }

    // The view and the window of the owner.
    WebView* ownerWebView() const;
    Window* ownerWindow() const;
    // Asks for the drawing buffer to be presented (WebGL 1.0 §2.2).
    void setNeedsComposite();

    // Exactly one of the two owners is set.
    HTMLCanvasElement* m_ownerHTMLCanvasElement;
    OffscreenCanvas* m_ownerOffscreenCanvas;
    CanvasSurface* m_canvasSurface;
    std::shared_ptr<FramebufferTexture> m_framebufferTexture;
    GLContext m_context;
    bool m_isContextAttributesChecked;
    FrameBufferAttributes m_frameBufferAttributes;

private:
    WebGLRenderingContextBaseMixIn(ExecutionContext* executionContext,
                                   HTMLCanvasElement* ownerHTMLCanvasElement,
                                   OffscreenCanvas* ownerOffscreenCanvas);
};
} // namespace Starfish
#endif
#endif
