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
#include "core/style/Style.h"
#include "Canvas.h"
#include "CanvasFillStrokeSource.h"
#include "core/dom/canvas/ImageSmoothingQuality.h"
#include "Starfish.h"
#include "core/page/WebView.h"
#include "core/modules/renderer/Renderer.h"
#include "core/style/Style.h"
#include "core/style/ComputedStyle.h"
#include "core/dom/canvas/CanvasDirection.h"
#include "core/dom/canvas/CanvasTextAlign.h"
#include "core/dom/canvas/CanvasTextBaseline.h"
#include "core/modules/canvas/CanvasShadowData.h"
#include "core/modules/canvas/image/BufferedNativeImageData.h"
#include "core/modules/canvas/ShadowBlur.h"
#include "core/style/UnitHelper.h"
#include "core/modules/canvas/Path.h"

namespace Starfish {

LayoutRect computeVisibleShadowRect(const LayoutRect& owner,
                                    const CanvasShadowData& shadow)
{
    LayoutRect ret = owner;
    if (!shadow.inset()) {
        float radiusOffset = 0.0f;
        if (shadow.radius()) {
            radiusOffset = shadow.radius();
            radiusOffset =
                ShadowBlur::computeKernelSizeAtStdDeviation(radiusOffset / 2);
        }
        float sd = shadow.spreadDistance();
        LayoutRect rect(owner.x() + shadow.offsetX() - radiusOffset - sd,
                        owner.y() + shadow.offsetY() - radiusOffset - sd,
                        ceil(owner.width() + sd * 2 + radiusOffset * 2),
                        ceil(owner.height() + sd * 2 + radiusOffset * 2));

        ret.unite(rect);
    }
    return ret;
}

size_t CanvasSurface::g_totalAllocatedCanvasSurfaceSize = 0;
#ifndef STARFISH_CANVAS_SURFACE_TILE_SIZE
// Painting a tile is not proportional to its area: every tile repeats the
// stacking-context walk, the surface allocation and the compositor draw call
// for the same content. 128px tiles split a scrolling list into hundreds of
// tiles and spend most of the scroll budget on that per-tile overhead, while
// 256px tiles cover the same pixels with a quarter of the tiles. Measured on a
// Family Hub device (long list, 20px/frame auto-scroll): tile fill 15.9 ->
// 6.4 ms/frame, whole render pass 72.5 -> 55.4 ms/frame, 16 -> 21 fps, with no
// increase in RSS (128.0 -> 127.6 MB). Reconfirmed on a production build on
// the 192.168.0.9 device (rAF list scroll): 128px 24.8 fps, 256px 44.7 fps,
// 512px 52.9 fps. The theoretical downside of large tiles - coarser repaint
// granularity for small damage - did not show up in any measured scenario
// (512px also stayed ahead with the animated-glow screen, 9.3 vs 8.9 fps),
// and the list scroll profile shows the remaining tile cost is the repeated
// per-tile stacking-context walk, which fewer tiles cut directly.
#define STARFISH_CANVAS_SURFACE_TILE_SIZE 128
#endif

size_t CanvasSurface::g_canvasSurfaceTileSize =
    STARFISH_CANVAS_SURFACE_TILE_SIZE;

class CanvasSurfaceSimple : public CanvasSurface {
public:
    CanvasSurfaceSimple(Renderer* renderer, size_t w, size_t h,
                        float additionalPixelRatio)
        : CanvasSurface(additionalPixelRatio)
    {
        m_renderer = renderer;
        m_width = w;
        m_height = h;
        m_bufferStride = m_bufferWidth = m_width = -1;
        m_bufferHeight = m_height = -1;
        m_buffer = nullptr;
        m_lastDevicePixelRatio = -1;

        attachNativeBuffer(w, h, CanvasSurface::PlainElement);
        GC_REGISTER_FINALIZER_NO_ORDER(
            this,
            [](void* obj, void* cd) {
                CanvasSurfaceSimple* s = (CanvasSurfaceSimple*)obj;
                s->detachNativeBuffer();
            },
            NULL, NULL, NULL);
    }

    virtual void detachNativeBuffer() override
    {
        if (m_buffer) {
            g_totalAllocatedCanvasSurfaceSize -=
                m_bufferWidth * m_bufferHeight * sizeof(uint32_t);
            free(m_buffer);
            m_buffer = nullptr;
            m_width = 0;
            m_height = 0;
            m_bufferStride = m_bufferWidth = m_width = 0;
            m_bufferHeight = m_height = 0;
        }
    }

    virtual bool attachNativeBuffer(size_t w, size_t h,
                                    CanvasSurfaceFlag flag) override
    {
        float devicePixelRatio =
            m_renderer->webView()->screenInfo().devicePixelRatio *
            additionalPixelRatio();
        if (m_width != w || m_height != h ||
            m_lastDevicePixelRatio != devicePixelRatio) {
            detachNativeBuffer();
            m_width = w;
            m_height = h;
            m_lastDevicePixelRatio = devicePixelRatio;

            m_bufferWidth = std::max((size_t)1, (size_t)(w * devicePixelRatio));
            m_bufferHeight =
                std::max((size_t)1, (size_t)(h * devicePixelRatio));

            bool fits =
                m_bufferWidth <= SIZE_MAX / sizeof(uint32_t) / m_bufferHeight;
            m_buffer =
                fits ? (unsigned char*)calloc(m_bufferWidth * m_bufferHeight,
                                              sizeof(uint32_t))
                     : nullptr;
            if (!m_buffer) {
                // Keep a 1x1 transparent bitmap rather than abort: HTML lets
                // a 2D context lose its backing storage.
                // shortcut: no contextlost event, as context loss is not
                // implemented; fire it here once it is.
                m_bufferWidth = m_bufferHeight = 1;
                m_buffer = (unsigned char*)calloc(1, sizeof(uint32_t));
                STARFISH_RELEASE_ASSERT(m_buffer);
            }
            m_bufferStride = m_bufferWidth * 4;
            g_totalAllocatedCanvasSurfaceSize +=
                m_bufferWidth * m_bufferHeight * sizeof(uint32_t);
            return true;
        }
        return false;
    }

    virtual MappedNativeBuffer mapBuffer(size_t bufferX, size_t bufferY,
                                         size_t bufferWidth,
                                         size_t bufferHeight) override
    {
        CanvasSurface::MappedNativeBuffer b;
        b.m_bufferAddress = m_buffer;
        b.m_mappedBufferX = 0;
        b.m_mappedBufferY = 0;
        b.m_mappedBufferWidth = m_bufferWidth;
        b.m_mappedBufferHeight = m_bufferHeight;
        b.m_mappedBufferStride = m_bufferStride;

        return b;
    }

    virtual size_t width() override
    {
        return m_width;
    }

    virtual size_t height() override
    {
        return m_height;
    }

    virtual size_t bufferWidth() override
    {
        return m_bufferWidth;
    }

    virtual size_t bufferHeight() override
    {
        return m_bufferHeight;
    }

    virtual size_t bufferStride() override
    {
        return m_bufferStride;
    }

protected:
    Renderer* m_renderer;
    unsigned char* m_buffer;
    size_t m_width;
    size_t m_height;
    size_t m_bufferWidth;
    size_t m_bufferHeight;
    size_t m_bufferStride;
    float m_lastDevicePixelRatio;
};

class CanvasSurfaceCanvasTarget : public CanvasSurface {
public:
    CanvasSurfaceCanvasTarget(uint8_t* buffer, size_t w, size_t h,
                              size_t stride)
        : CanvasSurface(1)
    {
        m_width = w;
        m_height = h;
        m_bufferStride = stride;
        m_imageWidth = m_bufferWidth = m_width = w;
        m_imageHeight = m_bufferHeight = m_height = h;
        m_pixelRatio = 1;
        m_buffer = buffer;
    }

    void detachNativeBuffer() override
    {
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }

    bool attachNativeBuffer(size_t w, size_t h, CanvasSurfaceFlag flag) override
    {
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        return false;
    }

    virtual void resize(size_t w, size_t h)
    {
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }

    virtual MappedNativeBuffer mapBuffer(size_t bufferX, size_t bufferY,
                                         size_t bufferWidth,
                                         size_t bufferHeight) override
    {
        CanvasSurface::MappedNativeBuffer b;
        b.m_bufferAddress = m_buffer;
        b.m_mappedBufferX = 0;
        b.m_mappedBufferY = 0;
        b.m_mappedBufferWidth = m_bufferWidth;
        b.m_mappedBufferHeight = m_bufferHeight;
        b.m_mappedBufferStride = m_bufferStride;

        return b;
    }

    size_t width() override
    {
        return m_width;
    }

    size_t height() override
    {
        return m_height;
    }

    size_t bufferWidth() override
    {
        return m_bufferWidth;
    }

    size_t bufferHeight() override
    {
        return m_bufferHeight;
    }

    virtual size_t imageWidth()
    {
        return m_imageWidth;
    }

    virtual size_t imageHeight()
    {
        return m_imageHeight;
    }

    virtual size_t pixelRatio()
    {
        return m_pixelRatio;
    }

    size_t bufferStride() override
    {
        return m_bufferStride;
    }

protected:
    unsigned char* m_buffer;
    size_t m_width;
    size_t m_height;
    size_t m_imageWidth;
    size_t m_imageHeight;
    size_t m_bufferWidth;
    size_t m_bufferHeight;
    size_t m_bufferStride;
    size_t m_pixelRatio;
};

CanvasSurface* CanvasSurface::create(Renderer* renderer, size_t w, size_t h,
                                     float additionalPixelRatio,
                                     CanvasSurfaceFlag flag)
{
#if defined(STARFISH_HEADLESS)
    return CanvasSurfaceFactory::createSimple(renderer, w, h,
                                              additionalPixelRatio, flag);
#else
    StarfishRendererType rendererType = renderer->starfish()->rendererType();
    if (rendererType == StarfishRendererType::kOpenGL) {
        return CanvasSurfaceFactory::createGL(renderer, w, h,
                                              additionalPixelRatio, flag);
    } else if (rendererType == StarfishRendererType::kSoftware ||
               rendererType == StarfishRendererType::kHeadless) {
        return CanvasSurfaceFactory::createSimple(renderer, w, h,
                                                  additionalPixelRatio, flag);
    }
#endif
    STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    return nullptr;
}

CanvasSurface* CanvasSurface::createCanvasTarget(uint8_t* buffer, size_t w,
                                                 size_t h, size_t stride)
{
    return CanvasSurfaceFactory::createCanvasTargetSimple(buffer, w, h, stride);
}

CanvasSurface* CanvasSurfaceFactory::createSimple(
    Renderer* renderer, size_t w, size_t h, float additionalPixelRatio,
    CanvasSurface::CanvasSurfaceFlag flag)
{
    return new CanvasSurfaceSimple(renderer, w, h, additionalPixelRatio);
}

CanvasSurface* CanvasSurfaceFactory::createCanvasTargetSimple(uint8_t* buffer,
                                                              size_t w,
                                                              size_t h,
                                                              size_t stride)
{
    return new CanvasSurfaceCanvasTarget(buffer, w, h, stride);
}

CanvasState::CanvasState()
    : m_fillSource(new CanvasFillStrokeSource(Unit::Color()))
    , m_strokeSource(new CanvasFillStrokeSource(Unit::Color()))
    , m_font(nullptr)
    , m_textDecorationData()
    , m_pathTM(SkMatrix::I())
    , m_globalAlpha(1.0f)
    , m_compositeOperator(CanvasCompositeOperator::SourceOver)
    , m_blendMode(BlendMode::Normal)
    , m_dashOffset(0.0f)
    , m_dashes()
    , m_canvasTextAlign(CanvasTextAlign::Start)
    , m_canvasTextBaseline(CanvasTextBaseline::Alphabetic)
    , m_canvasDirection(CanvasDirection::Inherit)
    , m_canvasFontOrginalStr(nullptr)
    , m_imageSmoothingEnabled(true)
    , m_imageSmoothingQuality(ImageSmoothingQuality::Low)
    , m_canvasFontState(0)
    , m_visible(true)
    , m_hasNonInvertableCTM(false)
    , m_shadowData()
    , m_maskPattern(nullptr)
    , m_maskPatternData(nullptr)
    , m_shouldRemoveImmediately(true)
    , m_maskTM()
    , m_layerMode(CanvasLayerMode::Mask)
    , m_layerOpacity(1.0f)
{
}

void Canvas::save()
{
    CanvasState* state = nullptr;
    if (m_stateMemoryPool.size() != 0) {
        state = m_stateMemoryPool.back();
        m_stateMemoryPool.pop_back();
    } else {
        state = new CanvasState();
    }

    if (m_state.size() != 0) {
        auto lastState = m_state.back();
        state->m_fillSource = lastState->m_fillSource;
        state->m_strokeSource = lastState->m_strokeSource;
        state->m_layerOpacity = lastState->m_layerOpacity;
        state->m_font = lastState->m_font;
        state->m_visible = lastState->m_visible;
        state->m_textDecorationData = lastState->m_textDecorationData;
        state->m_hasNonInvertableCTM = lastState->m_hasNonInvertableCTM;
        state->m_pathTM = lastState->m_pathTM;
        state->m_globalAlpha = lastState->m_globalAlpha;
        state->m_compositeOperator = lastState->m_compositeOperator;
        state->m_blendMode = lastState->m_blendMode;
        state->m_dashOffset = lastState->m_dashOffset;
        state->m_dashes = lastState->m_dashes;
        state->m_canvasTextAlign = lastState->m_canvasTextAlign;
        state->m_canvasTextBaseline = lastState->m_canvasTextBaseline;
        state->m_canvasDirection = lastState->m_canvasDirection;
        state->m_canvasFontOrginalStr = lastState->m_canvasFontOrginalStr;
        state->m_imageSmoothingEnabled = lastState->m_imageSmoothingEnabled;
        state->m_imageSmoothingQuality = lastState->m_imageSmoothingQuality;
        state->m_canvasFontState = lastState->m_canvasFontState;
        state->m_shadowData = lastState->m_shadowData;
        state->m_maskPattern = nullptr;
        state->m_maskPatternData = nullptr;
    }
    m_state.push_back(state);
}

void Canvas::restore()
{
    auto toStore = m_state.back();
    memset(toStore, 0, sizeof(CanvasState));
    m_stateMemoryPool.push_back(toStore);
    m_state.erase(m_state.end() - 1);
    m_shouldApplyCanvasFillStrokeSource = true;

    while (m_state.size() * 2 < m_stateMemoryPool.size()) {
        m_stateMemoryPool.pop_back();
    }
}

namespace {
    // The pixels of a shadow buffer that can show, [left, right) x [top,
    // bottom) in buffer pixels.
    struct ShadowArea {
        double left, top, right, bottom;
        bool isEmpty() const
        {
            return !(left < right && top < bottom);
        }
        double width() const
        {
            return right - left;
        }
        double height() const
        {
            return bottom - top;
        }
    };
} // namespace

// A shadow buffer covers width x height pixels from (originX, originY) in
// user space. Only its pixels within the blur's reach of the clip (the canvas
// when there is none) can reach the canvas, so only those are allocated; the
// clip's user-space bounding box already accounts for the transform.
static ShadowArea visibleShadowArea(Canvas* canvas, double originX,
                                    double originY, double width, double height,
                                    float radius)
{
    ShadowArea area = { 0, 0, width, height };
    double x1, y1, x2, y2;
    if (canvas->clipExtents(x1, y1, x2, y2)) {
        // Three box passes of one kernel each, and a pixel of filtering when
        // the buffer is drawn.
        const double reach =
            (radius > 0
                 ? 3 * ShadowBlur::computeKernelSizeAtStdDeviation(radius / 2)
                 : 0) +
            2;
        area.left = std::max(area.left, floor(x1 - reach - originX));
        area.top = std::max(area.top, floor(y1 - reach - originY));
        area.right = std::min(area.right, ceil(x2 + reach - originX));
        area.bottom = std::min(area.bottom, ceil(y2 + reach - originY));
    }
    return area;
}

// shortcut: a shadow whose visible part still exceeds
// BufferedNativeImageData's limits, or whose buffers cannot be allocated, is
// not drawn (also in the text, path and image variants).
void Canvas::drawRectShadowInner(float x, float y, float width, float height,
                                 bool isFill)
{
    // fillRect() and strokeRect() draw a negative-size rectangle as is; its
    // shadow is the same rectangle.
    if (width < 0) {
        x += width;
        width = -width;
    }
    if (height < 0) {
        y += height;
        height = -height;
    }
    // Truncated as an int conversion would, without its range limit.
    float xx = std::trunc(x), yy = std::trunc(y), ww = std::trunc(width),
          hh = std::trunc(height);
    Unit::Rect shadowRect(0, 0, ww, hh);
    CanvasShadowData& shadow = lastState()->m_shadowData;
    auto shadowColor = shadow.color();
    float radius = shadow.radius();
    float shadowOffsetX = shadow.offsetX();
    float shadowOffsetY = shadow.offsetY();
    float radiusOffset = 0.0f;

    if (radius == 0) {
        save();
        if (isFill) {
            if (lastState()->m_fillSource->getColorValue().hasAlpha()) {
                shadowColor = Unit::Color(
                    shadowColor.r(), shadowColor.g(), shadowColor.b(),
                    shadowColor.a() *
                        lastState()->m_fillSource->getColorValue().a());
            }
            setFillColor(shadowColor);
            drawRectInner(shadowOffsetX + xx, shadowOffsetY + yy,
                          shadowRect.width(), shadowRect.height());
        } else {
            if (lastState()->m_strokeSource->getColorValue().hasAlpha()) {
                shadowColor = Unit::Color(
                    shadowColor.r(), shadowColor.g(), shadowColor.b(),
                    shadowColor.a() *
                        lastState()->m_strokeSource->getColorValue().a());
            }
            setStrokeColor(shadowColor);
            drawStrokeRectInner(shadowOffsetX + xx, shadowOffsetY + yy,
                                shadowRect.width(), shadowRect.height());
        }
        restore();
        return;
    } else {
        radiusOffset = std::min(ShadowBlur::RADIUS_LIMIT, radius);
        radiusOffset *= 2;
    }

    float shortSide = std::min(shadowRect.width(), shadowRect.height());
    bool canUseFastPath = (radius < shortSide / 2) && radius > 0 && isFill;

    if (canUseFastPath) {
        save();
        setNeedsNoneAntialias();
        size_t bufImageSize = (size_t)ceil(radiusOffset);
        NativeImageData* nativeImage =
            BufferedNativeImageData::create(bufImageSize, bufImageSize);
        Canvas* cv =
            Canvas::create(nativeImage->data(), nativeImage->width(),
                           nativeImage->height(), nativeImage->stride());
        cv->clearColor(Unit::Color(0, 0, 0, 0));
        cv->translate(ceil(radiusOffset / 2), ceil(radiusOffset / 2));
        cv->setFillColor(shadowColor);
        cv->drawRect(shadowRect);

        const bool blurred =
            ShadowBlur(nativeImage->data(), nativeImage->width(),
                       nativeImage->height(), nativeImage->stride())
                .process(radius / 2);
        delete cv;
        if (!blurred) {
            restore();
            delete nativeImage;
            return;
        }

        float offset = ceil(radiusOffset / 2);
        Unit::Rect imageRect(-offset + shadowOffsetX + xx,
                             -offset + shadowOffsetY + yy,
                             ceil(shadowRect.width() + radiusOffset),
                             ceil(shadowRect.height() + radiusOffset));

        float pieceSize = bufImageSize;

        // center

        // pick color from blurred buffer
        uint8_t* buf = nativeImage->data();
        size_t edgeHeight =
            (nativeImage->height() > 0 ? nativeImage->height() - 1 : 0);
        size_t edgeWidth =
            (nativeImage->width() > 0 ? nativeImage->width() - 1 : 0);
        size_t base = edgeHeight * nativeImage->stride() + edgeWidth * 4;
#ifdef PORT_PIXEL_ORDER_RGBA
        unsigned char r = buf[base];
        unsigned char g = buf[base + 1];
        unsigned char b = buf[base + 2];
        unsigned char a = buf[base + 3];
#else
        unsigned char b = buf[base];
        unsigned char g = buf[base + 1];
        unsigned char r = buf[base + 2];
        unsigned char a = buf[base + 3];
#endif

        setFillColor(Unit::Color(r, g, b, a));
        drawRectInner(imageRect.x() + pieceSize, imageRect.y() + pieceSize,
                      imageRect.width() - pieceSize * 2,
                      imageRect.height() - pieceSize * 2);

        // top-left
        Unit::Rect src;
        Unit::Rect dst;
        src = Unit::Rect(0, 0, pieceSize, pieceSize);
        dst = Unit::Rect(imageRect.x(), imageRect.y(), pieceSize, pieceSize);
        DrawImageInfo drawImageInfo = { 1.0, 1.0,
                                        BorderImageRepeatValue::StretchValue,
                                        BorderImageRepeatValue::StretchValue };
        drawImageInner(nativeImage, src, dst, drawImageInfo);

        // top-left -> top-right
        src = Unit::Rect(pieceSize - 1, 0, 1, pieceSize);
        dst = Unit::Rect(imageRect.x() + pieceSize, imageRect.y(),
                         imageRect.width() - pieceSize * 2, pieceSize);
        drawImageInner(nativeImage, src, dst, drawImageInfo);

        // top-right
        src = Unit::Rect(0, 0, pieceSize, pieceSize);
        dst = Unit::Rect(imageRect.maxX() - pieceSize, imageRect.y(), pieceSize,
                         pieceSize);
        save();
        translate(dst.x(), dst.y());
        dst.setX(0);
        dst.setY(0);
        translate(dst.width() / 2.f, dst.height() / 2.f);
        rotate(UnitHelper::convertFromDegToRad(90));
        translate(-dst.width() / 2.f, -dst.height() / 2.f);
        drawImageInner(nativeImage, src, dst, drawImageInfo);
        restore();

        // top-right -> bottom-right
        src = Unit::Rect(0, pieceSize - 1, pieceSize, 1);
        dst =
            Unit::Rect(imageRect.maxX() - pieceSize, imageRect.y() + pieceSize,
                       pieceSize, imageRect.height() - pieceSize * 2);
        save();
        translate(dst.x(), dst.y());
        dst.setX(0);
        dst.setY(0);
        translate(dst.width() / 2.f, dst.height() / 2.f);
        rotate(UnitHelper::convertFromDegToRad(180));
        translate(-dst.width() / 2.f, -dst.height() / 2.f);
        drawImageInner(nativeImage, src, dst, drawImageInfo);
        restore();

        // bottom-right
        src = Unit::Rect(0, 0, pieceSize, pieceSize);
        dst = Unit::Rect(imageRect.maxX() - pieceSize,
                         imageRect.maxY() - pieceSize, pieceSize, pieceSize);
        save();
        translate(dst.x(), dst.y());
        dst.setX(0);
        dst.setY(0);
        translate(dst.width() / 2.f, dst.height() / 2.f);
        rotate(UnitHelper::convertFromDegToRad(180));
        translate(-dst.width() / 2.f, -dst.height() / 2.f);
        drawImageInner(nativeImage, src, dst, drawImageInfo);
        restore();

        // bottom-right -> bottom-left
        src = Unit::Rect(pieceSize - 1, 0, 1, pieceSize);
        dst =
            Unit::Rect(imageRect.x() + pieceSize, imageRect.maxY() - pieceSize,
                       imageRect.width() - pieceSize * 2, pieceSize);
        save();
        translate(dst.x(), dst.y());
        dst.setX(0);
        dst.setY(0);
        translate(dst.width() / 2.f, dst.height() / 2.f);
        rotate(UnitHelper::convertFromDegToRad(180));
        translate(-dst.width() / 2.f, -dst.height() / 2.f);
        drawImageInner(nativeImage, src, dst, drawImageInfo);
        restore();

        // bottom-left
        src = Unit::Rect(0, 0, pieceSize, pieceSize);
        dst = Unit::Rect(imageRect.x(), imageRect.maxY() - pieceSize, pieceSize,
                         pieceSize);
        save();
        translate(dst.x(), dst.y());
        dst.setX(0);
        dst.setY(0);
        translate(dst.width() / 2.f, dst.height() / 2.f);
        rotate(UnitHelper::convertFromDegToRad(270));
        translate(-dst.width() / 2.f, -dst.height() / 2.f);
        drawImageInner(nativeImage, src, dst, drawImageInfo);
        restore();

        // bottom-left -> top-left
        src = Unit::Rect(0, pieceSize - 1, pieceSize, 1);
        dst = Unit::Rect(imageRect.x(), imageRect.y() + pieceSize, pieceSize,
                         imageRect.height() - pieceSize * 2);
        drawImageInner(nativeImage, src, dst, drawImageInfo);
        restore();

        delete nativeImage;
    } else {
        float offset = ceil(radiusOffset / 2);
        const float originX = -offset + shadowOffsetX + xx;
        const float originY = -offset + shadowOffsetY + yy;
        const ShadowArea area = visibleShadowArea(
            this, originX, originY, ceil(shadowRect.width() + radiusOffset),
            ceil(shadowRect.height() + radiusOffset), radius);
        if (area.isEmpty()) {
            return;
        }
        auto shadowImage =
            BufferedNativeImageData::tryCreate(area.width(), area.height());
        if (!shadowImage) {
            return;
        }
        NativeImageData* nativeImage = shadowImage.value();
        save();
        Canvas* cv =
            Canvas::create(nativeImage->data(), nativeImage->width(),
                           nativeImage->height(), nativeImage->stride());
        cv->clearColor(Unit::Color(0, 0, 0, 0));
        cv->translate(-area.left, -area.top);
        cv->translate(ceil(radiusOffset / 2), ceil(radiusOffset / 2));
        if (isFill) {
            cv->setFillColor(shadowColor);
            cv->drawRect(shadowRect);
        } else {
            cv->setShadowColor(shadowColor);
            cv->strokeRect(shadowRect);
        }

        const bool blurred =
            ShadowBlur(nativeImage->data(), nativeImage->width(),
                       nativeImage->height(), nativeImage->stride())
                .process(radius / 2);
        delete cv;

        if (blurred) {
            drawImageInner(nativeImage,
                           Unit::Rect(originX + area.left, originY + area.top,
                                      area.width(), area.height()));
        }
        restore();

        delete nativeImage;
    }
}

void Canvas::drawFillRectShadow(float x, float y, float width, float height)
{
    drawRectShadowInner(x, y, width, height, true);
}

void Canvas::drawStrokeRectShadow(float x, float y, float width, float height)
{
    drawRectShadowInner(x, y, width, height, false);
}

void Canvas::drawTextShadowInner(float x, float y, float stringWidth,
                                 const StringView& sv, bool isFill)
{
    CanvasShadowData& shadow = lastState()->m_shadowData;
    Font* font = lastState()->m_font;
    Unit::Color shadowColor = shadow.color();
    double width = ceil(stringWidth);
    double height = ceil((float)font->metrics().m_fontHeight);
    float radius = shadow.radius();
    float shadowOffsetX = shadow.offsetX();
    float shadowOffsetY = shadow.offsetY();
    float radiusOffset = 0.0f;

    if (radius == 0) {
        save();
        if (isFill) {
            if (lastState()->m_fillSource->getColorValue().hasAlpha()) {
                shadowColor = Unit::Color(
                    shadowColor.r(), shadowColor.g(), shadowColor.b(),
                    shadowColor.a() *
                        lastState()->m_fillSource->getColorValue().a());
            }
            setFillColor(shadowColor);
            drawTextInner(shadowOffsetX + x, shadowOffsetY + y, stringWidth, sv,
                          true);
        } else {
            if (lastState()->m_strokeSource->getColorValue().hasAlpha()) {
                shadowColor = Unit::Color(
                    shadowColor.r(), shadowColor.g(), shadowColor.b(),
                    shadowColor.a() *
                        lastState()->m_strokeSource->getColorValue().a());
            }
            setStrokeColor(shadowColor);
            drawStrokeTextInner(shadowOffsetX + x, shadowOffsetY + y,
                                stringWidth, sv, true);
        }
        restore();
        return;
    } else {
        radiusOffset = std::min(ShadowBlur::RADIUS_LIMIT, radius);
        radiusOffset *= 2;
    }

    auto imageWidth = width + ceil(radiusOffset);
    auto imageHeight = height + ceil(radiusOffset);
    float offset = ceil(radiusOffset / 2);
    const float originX = -offset + shadowOffsetX + x;
    const float originY = -offset + shadowOffsetY + y;
    const ShadowArea area = visibleShadowArea(this, originX, originY,
                                              imageWidth, imageHeight, radius);
    if (area.isEmpty()) {
        return;
    }
    auto shadowImage =
        BufferedNativeImageData::tryCreate(area.width(), area.height());
    if (!shadowImage) {
        return;
    }
    NativeImageData* nativeImage = shadowImage.value();
    Canvas* cv = Canvas::create(nativeImage->data(), nativeImage->width(),
                                nativeImage->height(), nativeImage->stride());
    cv->clearColor(Unit::Color(0, 0, 0, 0));
    cv->setFont(font);
    auto tdc = textDecorationData();
    tdc.setUnderLineColor(shadowColor);
    tdc.setLineThroughColor(shadowColor);
    cv->setTextDecorationData(tdc);
    cv->translate(-area.left, -area.top);
    cv->translate(ceil(radiusOffset / 2), ceil(radiusOffset / 2));
    if (isFill) {
        cv->setFillColor(shadowColor);
        cv->drawText(0, 0, stringWidth, sv);
    } else {
        cv->setStrokeColor(shadowColor);
        cv->drawStrokeText(0, 0, stringWidth, sv);
    }
    delete cv;

    if (radius > 0 && !ShadowBlur(nativeImage->data(), nativeImage->width(),
                                  nativeImage->height(), nativeImage->stride())
                           .process(radius / 2)) {
        delete nativeImage;
        return;
    }

    save();
    Unit::Rect rect(0, 0, area.width(), area.height());
    translate(originX + area.left, originY + area.top);
    drawImageInner(nativeImage, rect);
    delete nativeImage;
    restore();
}

void Canvas::drawFillTextShadow(float x, float y, float stringWidth,
                                const StringView& sv)
{
    drawTextShadowInner(x, y, stringWidth, sv, true);
}

void Canvas::drawStrokeTextShadow(float x, float y, float stringWidth,
                                  const StringView& sv)
{
    drawTextShadowInner(x, y, stringWidth, sv, false);
}

void Canvas::drawFillPathShadow(Path* path)
{
    drawPathShadowInner(path, true);
}

void Canvas::drawStrokePathShadow(Path* path)
{
    drawPathShadowInner(path, false);
}

void Canvas::drawPathShadowInner(Path* path, bool isFill)
{
    const CanvasShadowData& shadow = lastState()->m_shadowData;
    Unit::Color shadowColor = shadow.color();
    Unit::Rect boundRect;
    if (isFill) {
        boundRect = path->fillBoundingRect();
    } else {
        boundRect = path->strokeBoundingRect(
            { lineWidth() / 2, static_cast<float>(miterLimit()), lineCap(),
              lineJoin(), dash(), dashOffset() });
    }
    double width = ceil(boundRect.width());
    double height = ceil(boundRect.height());
    float radius = shadow.radius();
    float shadowOffsetX = shadow.offsetX();
    float shadowOffsetY = shadow.offsetY();
    float radiusOffset = 0.0f;

    if (radius <= 0) {
        save();
        translate(shadowOffsetX, shadowOffsetY);
        if (isFill) {
            if (lastState()->m_fillSource->getColorValue().hasAlpha()) {
                shadowColor = Unit::Color(
                    shadowColor.r(), shadowColor.g(), shadowColor.b(),
                    shadowColor.a() *
                        lastState()->m_fillSource->getColorValue().a());
            }
            setFillColor(shadowColor);
            drawPathInner(path);
        } else {
            if (lastState()->m_strokeSource->getColorValue().hasAlpha()) {
                shadowColor = Unit::Color(
                    shadowColor.r(), shadowColor.g(), shadowColor.b(),
                    shadowColor.a() *
                        lastState()->m_strokeSource->getColorValue().a());
            }
            setStrokeColor(shadowColor);
            drawStrokePathInner(path);
        }
        restore();
        return;
    }

    radiusOffset = std::min(ShadowBlur::RADIUS_LIMIT, radius);
    radiusOffset *= 2;

    auto imageWidth = width + ceil(radiusOffset);
    auto imageHeight = height + ceil(radiusOffset);
    float offset = ceil(radiusOffset / 2);
    const float originX = -offset + shadowOffsetX + boundRect.x();
    const float originY = -offset + shadowOffsetY + boundRect.y();
    const ShadowArea area = visibleShadowArea(this, originX, originY,
                                              imageWidth, imageHeight, radius);
    if (area.isEmpty()) {
        return;
    }
    auto shadowImage =
        BufferedNativeImageData::tryCreate(area.width(), area.height());
    if (!shadowImage) {
        return;
    }
    NativeImageData* nativeImage = shadowImage.value();
    Canvas* cv = Canvas::create(nativeImage->data(), nativeImage->width(),
                                nativeImage->height(), nativeImage->stride());
    cv->clearColor(Unit::Color(0, 0, 0, 0));
    cv->translate(-area.left, -area.top);
    cv->translate(-boundRect.x(), -boundRect.y());
    cv->translate(ceil(radiusOffset / 2), ceil(radiusOffset / 2));
    if (isFill) {
        cv->setFillColor(shadowColor);
        cv->drawPathInner(path);
    } else {
        cv->setStrokeColor(shadowColor);
        cv->setLineWidth(lineWidth());
        cv->drawStrokePathInner(path);
    }
    delete cv;

    if (!ShadowBlur(nativeImage->data(), nativeImage->width(),
                    nativeImage->height(), nativeImage->stride())
             .process(radius / 2)) {
        delete nativeImage;
        return;
    }

    save();
    Unit::Rect rect(0, 0, area.width(), area.height());
    translate(originX + area.left, originY + area.top);
    drawImageInner(nativeImage, rect);
    delete nativeImage;
    restore();
}

void Canvas::drawImageShadow(NativeImageData* data, const Unit::Rect& src,
                             const Unit::Rect& dst,
                             ImageRenderingValue imageRenderingMode)
{
    float xx = std::trunc(dst.x()), yy = std::trunc(dst.y()),
          ww = std::trunc(dst.width()), hh = std::trunc(dst.height());
    Unit::Rect shadowRect(0, 0, ww, hh);
    CanvasShadowData& shadow = lastState()->m_shadowData;
    auto shadowColor = shadow.color();
    float radius = shadow.radius();
    float shadowOffsetX = shadow.offsetX();
    float shadowOffsetY = shadow.offsetY();
    float radiusOffset = 0.0f;

    if (radius != 0) {
        radiusOffset = std::min(ShadowBlur::RADIUS_LIMIT, radius);
        radiusOffset *= 2;
    }
    float offset = ceil(radiusOffset / 2);
    const float originX = -offset + shadowOffsetX + xx;
    const float originY = -offset + shadowOffsetY + yy;
    const ShadowArea area = visibleShadowArea(
        this, originX, originY, ceil(shadowRect.width() + radiusOffset),
        ceil(shadowRect.height() + radiusOffset), radius);
    if (area.isEmpty()) {
        return;
    }
    auto shadowImage =
        BufferedNativeImageData::tryCreate(area.width(), area.height());
    if (!shadowImage) {
        return;
    }
    NativeImageData* nativeImage = shadowImage.value();
    save();
    Canvas* cv = Canvas::create(nativeImage->data(), nativeImage->width(),
                                nativeImage->height(), nativeImage->stride());
    cv->clearColor(Unit::Color(0, 0, 0, 0));
    cv->translate(-area.left, -area.top);
    cv->translate(ceil(radiusOffset / 2), ceil(radiusOffset / 2));
    // HTML canvas shadows: the shadow is the image's alpha as drawImage() lays
    // it on dst, in the shadow colour, then blurred.
    DrawImageInfo drawImageInfo = { 1.0, 1.0,
                                    BorderImageRepeatValue::StretchValue,
                                    BorderImageRepeatValue::StretchValue };
    cv->drawImage(data, src, shadowRect, drawImageInfo, imageRenderingMode);
    cv->setCompositeOperator(CanvasCompositeOperator::SourceIn,
                             BlendMode::Normal);
    cv->setFillColor(shadowColor);
    cv->drawRect(shadowRect);

    const bool blurred =
        ShadowBlur(nativeImage->data(), nativeImage->width(),
                   nativeImage->height(), nativeImage->stride())
            .process(radius / 2);
    delete cv;

    if (blurred) {
        drawImageInner(nativeImage,
                       Unit::Rect(originX + area.left, originY + area.top,
                                  area.width(), area.height()));
    }
    restore();

    delete nativeImage;
}
} // namespace Starfish
