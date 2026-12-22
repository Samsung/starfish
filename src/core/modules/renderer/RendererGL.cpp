/*
 * Copyright (c) 2018-present Samsung Electronics Co., Ltd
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

#if !defined(STARFISH_HEADLESS)

#include <SkMatrix.h>

#include "Starfish.h"

#include "core/animation/AnimationTask.h"
#include "core/dom/MouseEvent.h"
#include "core/dom/KeyboardEvent.h"
#include "core/modules/canvas/Canvas.h"
#include "core/modules/canvas/Compositor.h"
#include "core/modules/threading/Locker.h"
#include "core/modules/message_loop/MessageLoop.h"

#include "core/page/BrowsingContext.h"
#include "core/page/Window.h"
#include "core/page/WebView.h"
#include "core/modules/message_loop/Timer.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/modules/renderer/Renderer.h"
#include "core/modules/renderer/GLRenderTargetCallbacks.h"
#include "platform/event/PlatformKeyEventData.h"
#include "core/modules/renderer/RendererFactory.h"

namespace Starfish {

#if defined(STARFISH_ENABLE_TEST)
std::function<void()> g_screenShotCallback;
std::string g_screenShotPath;
class RendererGL;
void screenShotImpl(Renderer* renderer, const char* path,
                    std::function<void()> callback);
void screenShotInRendering(WebView* wv, const char* path,
                           std::function<void()> callback)
{
    // A headless view never renders a frame, so the callback would never run.
    if (wv->starfish()->isHeadless()) {
        STARFISH_UNSUPPORTED("Capture a screenshot of a headless view");
    }
    g_screenShotCallback = callback;
    g_screenShotPath = path;
    return;
}
#endif

class RendererGL : public Renderer {
public:
    RendererGL(Starfish* starfish, uint32_t width, uint32_t height)
        : Renderer(starfish, StarfishRendererType::kOpenGL)
        , m_width(width)
        , m_height(height)
        , m_glPaintingSurface(nullptr)
        , m_didPaintingOrCompositing(true)
        , m_isMouseLbuttonDown(true)
        , m_isKeyDown(true)
        , m_mayNeedsSync(false)
    {
        m_offsetYDueToSoftwareKeyboard = 0;
        m_currentContext = kEmptyContextOrUnknown;
    }

    void ensureCompositorContext()
    {
        STARFISH_ASSERT(!m_compositorContext);
        m_compositorContext = Compositor::initCompositorContext(this);
    }

    virtual uint32_t width() override
    {
        return m_width;
    }

    virtual uint32_t height() override
    {
        return m_height;
    }

    virtual void resizeTo(uint32_t w, uint32_t h) override
    {
        if (w != m_width || h != m_height) {
            waitForReplayReads();
            m_width = w;
            m_height = h;
            Renderer::resizeTo(w, h);
        }
    }

    virtual void destroy() override
    {
        waitForReplayReads();
        // Another WebView can have rendered most recently on this thread.
        // Context-local cleanup must run in this renderer's own context.
        if (m_compositorContext) {
            makeCurrent();
        }
        CanvasSurfaceFactory::detachGLSurfaces(this);
        m_glPaintingSurface = nullptr;

        Renderer::destroy();
    }

    virtual bool captureScreenshotRGBA(std::vector<uint8_t>& outRGBA,
                                       uint32_t& outW, uint32_t& outH) override
    {
        const uint32_t w = width();
        const uint32_t h = height();
        if (!w || !h || w > SIZE_MAX / 4 / h || !canRendering() ||
            m_capturePixels || externalGLRenderTarget()) {
            return false;
        }

        webView()->setNeedsFullRepainting();
        if (webView()->didCompositeBefore()) {
            webView()->markNeedsCompositeConsiderInRendering();
        }
        outRGBA.clear();
        m_capturePixels = &outRGBA;
        rendering();
        m_capturePixels = nullptr;
        if (outRGBA.size() != (size_t)w * h * 4 || width() != w ||
            height() != h) {
            return false;
        }

        const size_t rowLength = (size_t)w * 4;
        // glReadPixels origin is bottom-left; flip vertically so the result is
        // top-to-bottom RGBA.
        for (uint32_t y = 0; y < h / 2; y++) {
            uint8_t* a = &outRGBA[rowLength * y];
            uint8_t* b = &outRGBA[rowLength * (h - 1 - y)];
            for (size_t x = 0; x < rowLength; x++) {
                std::swap(a[x], b[x]);
            }
        }

        outW = w;
        outH = h;
        return true;
    }

    virtual RenderResult rendering() override
    {
        if (!m_recordsFrameCommands ||
            m_recordedFrameState == RecordedFrameState::Synchronous) {
            return renderGLFrame();
        }
        if (m_recordedFrameState == RecordedFrameState::FinalOutputAllowed) {
            // The outer request owns the consumer's output target.
            return RenderResult();
        }
        struct FrameScope {
            RecordedFrameState& state;
            ~FrameScope()
            {
                state = RecordedFrameState::Idle;
            }
        } scope{ m_recordedFrameState };
        // A rendered handler can start another render in this invocation.
        m_recordedFrameState = m_renderingFinishedCallback
                                   ? RecordedFrameState::Synchronous
                                   : RecordedFrameState::FinalOutputAllowed;
        m_submittedFinalOutput = false;
        return renderGLFrame();
    }

    RenderResult renderGLFrame()
    {
        if (UNLIKELY(!canRendering())) {
            return RenderResult();
        }

        // An embedder can switch native contexts between frames. Invalidate
        // the thread cache before script so even the same WebGL context has
        // to bind again. Only the replay resource API allows unbound
        // acquisition.
        if (replayState() && m_compositorContext) {
            s_lastBinder = nullptr;
            m_currentContext = kEmptyContextOrUnknown;
        } else {
            makeCurrent();
        }
        STARFISH_ASSERT(m_compositorContext);

        auto* targetCallbacks = m_glRenderTargetCallbacks.acquire
                                    ? &m_glRenderTargetCallbacks
                                    : nullptr;
        if (targetCallbacks) {
            ExternalGLRenderTarget target{};
            if (!targetCallbacks->acquire(target)) {
                return RenderResult();
            }
            setExternalGLRenderTarget(target);
            constexpr GLenum framebufferTarget = 0x8D40; // GL_FRAMEBUFFER
            if (!recordsCompositorCommands()) {
                gl()->bindFramebuffer(framebufferTarget, target.framebuffer);
            }
        }

        m_compositorContext->willRendering();

        // With recorded commands a paint-only frame is uploaded and replayed
        // below, after the page finishes painting.
        const bool recorded = recordsCompositorCommands();
        RenderResult ret = recorded ? renderFrame({}) : Renderer::rendering();
        if (ret.didPaintingOrCompositing) {
            if (!m_submittedFinalOutput && !webView()->didCompositeBefore()) {
                m_glPaintingSurface->unmapBufferAndNotifyUpdatedRegion(
                    (int)ret.updateRect.x(), (int)ret.updateRect.y(),
                    (int)ret.updateRect.width(), (int)ret.updateRect.height());
                float oldDPR = webView()->screenInfo().devicePixelRatio;
                webView()->mutableScreenInfo().devicePixelRatio = 1;
                Compositor* c =
                    Compositor::create3D(webView(), m_compositorContext);
                c->clearColor(Unit::Color(0, 0, 0, 0));
                c->drawSurface(m_glPaintingSurface,
                               Unit::Rect(0, 0, width(), height()));
                finishOutputCompositor(c);
                webView()->mutableScreenInfo().devicePixelRatio = oldDPR;
            }
            if (recorded && m_renderingFinishedCallback) {
                m_renderingFinishedCallback(ret);
            }
            m_compositorContext->didRendering();
            swapBuffers();
        } else {
            if (shouldDrawOnEveryRenderingCallback()) {
                // We should draw every frame in GL backend for non-buffer mode
                if (webView()->didCompositeBefore()) {
                    m_webView->markNeedsCompositeConsiderInRendering();
                    Renderer::rendering();
                } else {
                    float oldDPR = webView()->screenInfo().devicePixelRatio;
                    webView()->mutableScreenInfo().devicePixelRatio = 1;
                    Compositor* c =
                        Compositor::create3D(webView(), m_compositorContext);
                    c->clearColor(Unit::Color(0, 0, 0, 0));
                    if (m_glPaintingSurface != nullptr) {
                        c->drawSurface(m_glPaintingSurface,
                                       Unit::Rect(0, 0, width(), height()));
                    }
                    finishOutputCompositor(c);
                    webView()->mutableScreenInfo().devicePixelRatio = oldDPR;
                }
                m_compositorContext->didRendering();
                swapBuffers();
            }
        }

#if defined(STARFISH_ENABLE_TEST)
        if (g_screenShotCallback) {
            screenShotImpl(this, g_screenShotPath.data(), g_screenShotCallback);
            g_screenShotCallback = nullptr;
        }
#endif
        clearExternalGLRenderTarget();
        if (targetCallbacks && targetCallbacks->release) {
            targetCallbacks->release(ret.didPaintingOrCompositing);
        }
        return ret;
    }

    virtual bool shouldDrawOnEveryRenderingCallback()
    {
        // if there is no setNeedsRenderingCallbask,
        // we can skip drawing at rendering
        return m_setNeedsRenderingCallback != nullptr;
    }

    virtual Canvas* preparePainting() override
    {
        LongTaskFinder p("RendererGL::preparePainting", 1);

        float DPR = webView()->screenInfo().devicePixelRatio;
        if (!m_glPaintingSurface) {
            webView()->setNeedsFullRepainting();
            m_glPaintingSurface =
                CanvasSurface::create(this, width() / DPR, height() / DPR);
        }
        if (m_glPaintingSurface->attachNativeBuffer(width() / DPR,
                                                    height() / DPR)) {
            webView()->setNeedsFullRepainting();
        }
        return Canvas::create(webView(), m_glPaintingSurface);
    }

    virtual void willCompositing() override
    {
        makeCurrent();
        if (m_glPaintingSurface) {
            STARFISH_LOG_INFO(
                "RendererGL::willCompositing - remove "
                "m_glPaintingSurface");
            m_glPaintingSurface->detachNativeBuffer();
            m_glPaintingSurface = nullptr;
        }
    }

    virtual Compositor* prepareCompositor() override
    {
        LongTaskFinder p("RendererGL::prepareCompositor", 1);
        if (m_glPaintingSurface) {
            STARFISH_LOG_INFO(
                "RendererGL::prepareCompositor - remove "
                "m_glPaintingSurface");
            m_glPaintingSurface->detachNativeBuffer();
            m_glPaintingSurface = nullptr;
        }
        return Compositor::create3D(webView(), m_compositorContext);
    }

    virtual bool makeCurrent() override
    {
        if (m_isDestroyed) {
            return false;
        }
        m_onMakeCurrent(this);
        s_lastBinder = this;
        m_currentContext = kEmptyContextOrUnknown;
        if (!m_compositorContext) {
            ensureCompositorContext();
        }
        return true;
    }

    virtual void swapBuffers() override
    {
        bool compositorNeedsSync = m_compositorContext->takeNeedsSync();
        m_onSwapBuffer(this, m_mayNeedsSync || compositorNeedsSync);
        m_mayNeedsSync = false;
    }

    virtual void mayNeedsSync() override
    {
        m_mayNeedsSync = true;
    }

    virtual uintptr_t createSharedContext() override
    {
        return m_onCreateSharedContext(this);
    }

    virtual bool destroyContext(uintptr_t context) override
    {
        return m_onDestroyContext(this, context);
    }

    virtual bool clearCurrentContext() override
    {
        if (!m_onClearCurrentContext || !m_onClearCurrentContext(this)) {
            return false;
        }
        s_lastBinder = this;
        m_currentContext = kEmptyContextOrUnknown;
        return true;
    }

    virtual bool makeCurrentWithContext(uintptr_t context) override
    {
        if (!m_onMakeCurrentWithContext(this, context)) {
            return false;
        }
        s_lastBinder = this;
        m_currentContext = context;
        return true;
    }

    virtual uintptr_t getCurrentContext() override
    {
        return s_lastBinder == this ? m_currentContext : kEmptyContextOrUnknown;
    }

    virtual void* getProcAddress(const char* name) override
    {
        return m_onGetProcAddress(this, name);
    }

    virtual bool isSupportedExtension(const char* extension) override
    {
        return m_onIsSupportedExtension(this, extension);
    }

    virtual TransformationMatrix screenMatrix() override
    {
        if (m_getScreenMatrix) {
            return m_getScreenMatrix(this);
        }
        return TransformationMatrix::identityMatrix();
    }

    virtual void pause() override
    {
        // release m_glPaintingSurface && m_compositorContext for reducing
        // memory usage
        makeCurrent();

        m_webView->clearDrawnBuffers();

        if (m_glPaintingSurface) {
            m_glPaintingSurface->detachNativeBuffer();
            m_glPaintingSurface = nullptr;
        }

        if (m_compositorContext) {
            m_compositorContext->onIdle();
        }
        Renderer::pause();
    }

    virtual void onClearDrawnBuffers() override
    {
        STARFISH_LOG_INFO("RendererGL::onClearDrawnBuffers");

        if (m_compositorContext) {
            makeCurrent();

            if (m_glPaintingSurface) {
                m_glPaintingSurface->detachNativeBuffer();
                m_glPaintingSurface = nullptr;
            }

            CanvasSurfaceFactory::releaseIdleGLBuffers(this);
            m_compositorContext->onIdle();
        }
    }

    uint32_t m_width;
    uint32_t m_height;
    CanvasSurface* m_glPaintingSurface;
    bool m_didPaintingOrCompositing;
    bool m_isMouseLbuttonDown;
    bool m_isKeyDown;
    bool m_mayNeedsSync;
    int m_offsetYDueToSoftwareKeyboard;
    uintptr_t m_currentContext;
    // The current context is per thread, not per renderer: once another
    // renderer binds one, m_currentContext no longer describes the thread.
    static thread_local RendererGL* s_lastBinder;
};

thread_local RendererGL* RendererGL::s_lastBinder = nullptr;

Renderer* RendererFactory::createGL(Starfish* starfish, uint32_t width,
                                    uint32_t height)
{
    return new RendererGL(starfish, width, height);
}

} // namespace Starfish
#endif
