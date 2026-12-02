/*
 * Copyright (c) 2015-present Samsung Electronics Co., Ltd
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
#include <cairo.h>
#include "platform/canvas/CairoRecording.h"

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
#include "core/modules/renderer/Renderer.h"
#include "core/modules/renderer/RendererFactory.h"

#ifdef STARFISH_ENABLE_TEST
extern Starfish::CanvasSurface* g_surfaceForScreehShot;
#endif

namespace Starfish {

class RendererSoftware : public Renderer {
public:
    RendererSoftware(Starfish* starfish, uint32_t width, uint32_t height)
        : Renderer(starfish, StarfishRendererType::kSoftware)
        , m_width(width)
        , m_height(height)
        , m_internalBuffer(nullptr)
        , m_stride(0)
    {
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
            m_width = w;
            m_height = h;
            Renderer::resizeTo(w, h);
        }
    }

    virtual void updateDrawingBufferAddress(void* buf, uint32_t stride) override
    {
        if (buf != nullptr) {
            Renderer::updateDrawingBufferAddress(buf, stride);
            m_stride = stride;
            m_internalBuffer = buf;
        }
    }

    virtual void* drawingBufferAddress() override
    {
        return m_internalBuffer;
    }

    virtual RenderResult rendering() override
    {
        if (!m_softwareRenderTargetCallbacks.acquire) {
            return Renderer::rendering();
        }
        if (UNLIKELY(!canRendering())) {
            return RenderResult();
        }
        SoftwareRenderTarget target{};
        if (!m_softwareRenderTargetCallbacks.acquire(target)) {
            return RenderResult();
        }
        if (!target.pixels || target.width < width() ||
            target.height < height() || target.stride < size_t(width()) * 4 ||
            target.stride > INT_MAX || target.stride % sizeof(uint32_t)) {
            m_softwareRenderTargetCallbacks.release(false);
            return RenderResult();
        }
        updateDrawingBufferAddress(target.pixels, target.stride);
        auto result = recordsCompositorCommands() ? renderRecordedFrame(target)
                                                  : Renderer::rendering();
        m_softwareRenderTargetCallbacks.release(
            result.didPaintingOrCompositing);
        m_internalBuffer = nullptr;
        return result;
    }

    RenderResult renderRecordedFrame(const SoftwareRenderTarget& target)
    {
        const int w = width(), h = height();
        cairo_rectangle_t bounds{ 0, 0, double(w), double(h) };
        auto* recording =
            cairo_recording_surface_create(CAIRO_CONTENT_COLOR_ALPHA, &bounds);
        m_recording = recording;
        auto result = renderFrame([&](const RenderResult& painted) {
            // The compositor uses a device scale, while damage and the
            // acquired target are both in device pixels.
            cairo_surface_set_device_scale(recording, 1, 1);
            const auto damage = painted.updateRect;
            compositorCommandCallbacks().submit(
                [recording, target, damage, w, h] {
                    cairo_surface_t* destination =
                        cairo_image_surface_create_for_data(
                            static_cast<unsigned char*>(target.pixels),
                            CAIRO_FORMAT_ARGB32, w, h, target.stride);
                    cairo_t* cr = cairo_create(destination);
                    cairo_rectangle(cr, damage.x(), damage.y(), damage.width(),
                                    damage.height());
                    cairo_clip(cr);
                    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
                    cairo_set_source_surface(cr, recording, 0, 0);
                    cairo_paint(cr);
                    cairo_destroy(cr);
                    cairo_surface_flush(destination);
                    cairo_surface_destroy(destination);
                });
            if (m_renderingFinishedCallback) {
                m_renderingFinishedCallback(painted);
            }
        });
        m_recording.reset();
        cairo_surface_destroy(recording);
        return result;
    }

    virtual Canvas* preparePainting() override
    {
        if (m_recording) {
            return createCairoRecordingCanvas(webView(), m_recording.value(),
                                              width(), height());
        }
#ifdef STARFISH_ENABLE_TEST
        {
            const char* path = getenv("SCREEN_SHOT");
            if (path && strlen(path) && g_fireOnloadEvent) {
                g_surfaceForScreehShot = CanvasSurface::create(
                    this, width() / webView()->screenInfo().devicePixelRatio,
                    height() / webView()->screenInfo().devicePixelRatio);
                Canvas* c = Canvas::create(webView(), g_surfaceForScreehShot);
                return c;
            }
        }
#endif
#if !defined(STARFISH_TIZEN_VERSION_5_0)
        if (!m_softwareRenderTargetCallbacks.acquire) {
            RenderInfo renderInfo = m_renderingPrepareCallback();
            updateDrawingBufferAddress(renderInfo.updatedBufferAddress,
                                       renderInfo.bufferStride);
        }
#endif
        CanvasSurface* target = CanvasSurface::createCanvasTarget(
            (uint8_t*)m_internalBuffer, m_width, m_height, m_stride);
        Canvas* canvas = Canvas::create(webView(), target);
        return canvas;
    }

    virtual Compositor* prepareCompositor() override
    {
        if (m_recording) {
            return createCairoRecordingCompositor(
                webView(), m_recording.value(), width(), height());
        }
#ifdef STARFISH_ENABLE_TEST
        {
            const char* path = getenv("SCREEN_SHOT");
            if (path && strlen(path) && g_fireOnloadEvent) {
                g_surfaceForScreehShot = CanvasSurface::create(
                    this, width() / webView()->screenInfo().devicePixelRatio,
                    height() / webView()->screenInfo().devicePixelRatio);
                return Compositor::create2D(webView(), m_compositorContext,
                                            g_surfaceForScreehShot);
            }
        }
#endif
#if !defined(STARFISH_TIZEN_VERSION_5_0)
        if (!m_softwareRenderTargetCallbacks.acquire) {
            RenderInfo renderInfo = m_renderingPrepareCallback();
            updateDrawingBufferAddress(renderInfo.updatedBufferAddress,
                                       renderInfo.bufferStride);
        }
#endif
        CanvasSurface* target = CanvasSurface::createCanvasTarget(
            (uint8_t*)m_internalBuffer, m_width, m_height, m_stride);
        return Compositor::create2D(webView(), m_compositorContext, target);
    }

    uint32_t m_width;
    uint32_t m_height;
    void* m_internalBuffer;
    Optional<cairo_surface_t*> m_recording;
    size_t m_stride;
};

Renderer* RendererFactory::createSoftware(Starfish* starfish, uint32_t width,
                                          uint32_t height)
{
    return new RendererSoftware(starfish, width, height);
}

} // namespace Starfish
#endif
