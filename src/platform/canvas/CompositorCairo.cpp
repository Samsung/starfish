/*
 * Copyright (c) 2017-present Samsung Electronics Co., Ltd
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
#include "platform/canvas/CairoRecording.h"

#include "Starfish.h"

#include <vector>
#include <cairo.h>

#include "core/style/Style.h"
#include "core/modules/canvas/Canvas.h"
#include "core/modules/canvas/image/NativeImageData.h"
#include "core/page/WebView.h"
#include "core/modules/renderer/Renderer.h"
#include "core/modules/canvas/CompositorFactory.h"
#include "core/modules/canvas/Compositor.h"
#include "core/modules/profiling/Profiling.h"
#include "platform/canvas/CanvasCairoUtils.h"

#define CAIRO_FORMAT CAIRO_FORMAT_ARGB32

namespace Starfish {

class CompositorImplCairo : public Compositor, public gc {
    void initFromBuffer(void* buffer, int width, int height, int stride)
    {
        m_surface = cairo_image_surface_create_for_data(
            (unsigned char*)buffer, CAIRO_FORMAT, width, height, stride);
        cairo_surface_set_device_scale(
            m_surface, m_webView->screenInfo().devicePixelRatio,
            m_webView->screenInfo().devicePixelRatio);
        m_canvas = cairo_create(m_surface);
        m_width = width;
        m_height = height;
    }

public:
    CompositorImplCairo(WebView* view, cairo_surface_t* surface, int w, int h)
        : m_webView(view)
        , m_stateSize(0)
        , m_surface(cairo_surface_reference(surface))
        , m_canvas(cairo_create(surface))
        , m_width(w)
        , m_height(h)
        , m_shouldDestroyCairo(true)
        , m_shouldDestroySurface(true)
        , m_maskCount(0)
    {
        cairo_surface_set_device_scale(m_surface,
                                       view->screenInfo().devicePixelRatio,
                                       view->screenInfo().devicePixelRatio);
        m_opacityVector.push_back(1);
        cairo_set_antialias(m_canvas, CAIRO_ANTIALIAS_FAST);
        save();
    }

    CompositorImplCairo(WebView* webView, CanvasSurface* data)
    {
        m_webView = webView;
        m_canvas = nullptr;
        m_surface = nullptr;
        m_shouldDestroyCairo = true;
        m_shouldDestroySurface = true;
        m_maskCount = 0;

        initFromBuffer(data->mapBuffer(), data->bufferWidth(),
                       data->bufferHeight(), data->bufferStride());

        m_stateSize = 0;
        m_opacityVector.push_back(1);
        cairo_set_antialias(m_canvas, CAIRO_ANTIALIAS_FAST);
        save();
    }

    ~CompositorImplCairo()
    {
        restore();
        STARFISH_ASSERT(m_stateSize == 0);
        if (m_shouldDestroyCairo) {
            cairo_destroy(m_canvas);
        }
        cairo_surface_flush(m_surface);
        if (m_shouldDestroySurface) {
            cairo_surface_destroy(m_surface);
        }
    }

    void checkError()
    {
#ifndef NDEBUG
        auto status = cairo_status(m_canvas);
        if (status != CAIRO_STATUS_SUCCESS) {
            STARFISH_LOG_ERROR("%s", cairo_status_to_string(status));
            STARFISH_ASSERT_NOT_REACHED();
        }
#endif
    }

    virtual void clearColor(const Unit::Color& clr)
    {
        cairo_save(m_canvas);
        cairo_set_source_rgba(m_canvas, clr.R(), clr.G(), clr.B(), clr.A());
        cairo_set_operator(m_canvas, CAIRO_OPERATOR_SOURCE);
        cairo_paint(m_canvas);
        cairo_restore(m_canvas);
    }

    // state
    virtual void save()
    {
        checkError();
        m_stateSize++;
        cairo_save(m_canvas);
    }

    // pop state stack and restore state
    virtual void restore()
    {
        checkError();
        m_stateSize--;
        cairo_restore(m_canvas);
    }

    // transformations (default transform is the identity matrix)
    virtual void scale(double x, double y)
    {
        cairo_scale(m_canvas, x, y);
    }

    virtual void rotate(double angle)
    {
        cairo_rotate(m_canvas, angle);
    }

    virtual void translate(double x, double y)
    {
        cairo_translate(m_canvas, x, y);
    }

    virtual void translate(LayoutUnit x, LayoutUnit y)
    {
        translate(x.toDouble(), y.toDouble());
    }

    virtual void beginOpacityLayer(float c, const Unit::Rect& rt)
    {
        save();
        clip(rt);
        m_opacityVector.push_back(c * m_opacityVector.back());
    }

    virtual void endOpacityLayer()
    {
        m_opacityVector.pop_back();
        restore();
    }

    virtual void clip(const Unit::Rect& rt)
    {
        cairo_rectangle(m_canvas, rt.x(), rt.y(), rt.width(), rt.height());
        cairo_clip(m_canvas);
    }

    virtual void setFillColor(const Unit::Color& clr)
    {
        Unit::Color c = clr;
        c.m_a = c.m_a * m_opacityVector.back();
        cairo_set_source_rgba(m_canvas, c.R(), c.G(), c.B(), c.A());
    }

    virtual void punchHole(const Unit::Rect& rt)
    {
        STARFISH_ASSERT(m_canvas);
        float xx = rt.x(), yy = rt.y(), ww = rt.width(), hh = rt.height();
        drawCairoRect(xx, yy, ww, hh, true);
    }

    void drawCairoRect(float xx, float yy, float ww, float hh,
                       bool isHole = false)
    {
        cairo_save(m_canvas);
        if (isHole) {
            cairo_set_source_rgba(m_canvas, 0, 0, 0, 0);
            cairo_set_operator(m_canvas, CAIRO_OPERATOR_SOURCE);
        }
        cairo_translate(m_canvas, xx, yy);
        cairo_rectangle(m_canvas, 0, 0, ww, hh);
        cairo_fill(m_canvas);
        cairo_restore(m_canvas);
    }

    virtual void drawRect(const Unit::Rect& rt)
    {
        STARFISH_ASSERT(m_canvas);
        float xx = rt.x(), yy = rt.y(), ww = rt.width(), hh = rt.height();
        drawCairoRect(xx, yy, ww, hh);
    }

    virtual void drawRect(const LayoutRect& rt)
    {
        STARFISH_ASSERT(m_canvas);
        int xx = 0, yy = 0, ww = 0, hh = 0;
        LayoutUnit rx = rt.x();
        LayoutUnit ry = rt.y();

        xx = rx.floor();
        yy = ry.floor();
        ww = snapSizeToPixel(rt.width(), rx);
        hh = snapSizeToPixel(rt.height(), ry);
        drawCairoRect(xx, yy, ww, hh);
    }

    void drawImageCairo(cairo_surface_t* localSurface, const Unit::Rect& dst,
                        double surfaceWidth, double surfaceHeight,
                        bool isFromSurface = false)
    {
        float xx = dst.x();
        float yy = dst.y();
        float ww = dst.width();
        float hh = dst.height();

        if (!surfaceWidth || !surfaceHeight || !ww || !hh) {
            return;
        }

        cairo_save(m_canvas);

        cairo_pattern_t* resizePattern;
        cairo_matrix_t matrix;

        resizePattern = cairo_pattern_create_for_surface(localSurface);
        cairo_translate(m_canvas, xx, yy);

        cairo_matrix_init_identity(&matrix);
        cairo_matrix_scale(&matrix, surfaceWidth / ww, surfaceHeight / hh);
        cairo_pattern_set_matrix(resizePattern, &matrix);
        cairo_pattern_set_filter(resizePattern, CAIRO_FILTER_FAST);
        checkError();
        cairo_set_source(m_canvas, resizePattern);

        cairo_matrix_t t;
        cairo_get_matrix(m_canvas, &t);
        double x, y;
        double minX, minY, maxX, maxY;
        x = dst.x();
        y = dst.y();
        cairo_matrix_transform_point(&t, &x, &y);
        minX = x;
        minY = y;
        maxX = x;
        maxY = y;

        x = dst.maxX();
        y = dst.y();
        cairo_matrix_transform_point(&t, &x, &y);
        minX = std::min(x, minX);
        minY = std::min(y, minY);
        maxX = std::min(x, maxX);
        maxY = std::max(y, maxY);

        x = dst.x();
        y = dst.maxY();
        cairo_matrix_transform_point(&t, &x, &y);
        minX = std::min(x, minX);
        minY = std::min(y, minY);
        maxX = std::min(x, maxX);
        maxY = std::max(y, maxY);

        x = dst.maxX();
        y = dst.maxY();
        cairo_matrix_transform_point(&t, &x, &y);
        minX = std::min(x, minX);
        minY = std::min(y, minY);
        maxX = std::min(x, maxX);
        maxY = std::max(y, maxY);
        if (std::abs(minX - maxX) < 65535 && std::abs(minY - maxY) < 65535) {
            cairo_paint_with_alpha(m_canvas, m_opacityVector.back());
        }

        cairo_pattern_destroy(resizePattern);
        cairo_restore(m_canvas);
        checkError();
    }

    void drawDebugLine(double xx, double yy, double ww, double hh)
    {
        cairo_save(m_canvas);

        cairo_set_source_rgba(m_canvas, 1, 1, 0, 1);
        cairo_rectangle(m_canvas, xx, yy, ww, hh);
        cairo_stroke(m_canvas);

        cairo_restore(m_canvas);
    }

    virtual void addMaskSurface(CanvasSurface* maskSurface,
                                const SkMatrix& drawToMask, float maskWidth,
                                float maskHeight) override
    {
        STARFISH_ASSERT(m_maskCount < maxMaskSurfaces);
        m_masks[m_maskCount++] = { maskSurface, drawToMask, maskWidth,
                                   maskHeight };
    }

    virtual void clearMaskSurfaces() override
    {
        m_maskCount = 0;
    }

    virtual void drawSurface(CanvasSurface* data,
                             const Unit::Rect& dst) override
    {
        cairo_surface_t* image;
        image = cairo_image_surface_create_for_data(
            (unsigned char*)data->mapBuffer(), CAIRO_FORMAT_ARGB32,
            data->bufferWidth(), data->bufferHeight(), data->bufferStride());
        checkError();

        if (m_maskCount) {
            float xx = dst.x();
            float yy = dst.y();
            float ww = dst.width();
            float hh = dst.height();

            // The user space origin is at (xx, yy) of the drawing
            // coordinates; map it through drawToMask into mask pixels.
            SkMatrix toMaskPixels[maxMaskSurfaces];
            // A collapsed or non-finite mask mapping leaves the masked layer
            // with no area; cairo would also reject the pattern matrix and
            // put the context into an error state.
            bool drawable =
                data->bufferWidth() && data->bufferHeight() && ww && hh;
            for (size_t i = 0; i < m_maskCount; i++) {
                CanvasSurface* mask = m_masks[i].surface;
                toMaskPixels[i] = m_masks[i].drawToMask;
                toMaskPixels[i].preTranslate(xx, yy);
                toMaskPixels[i].postScale(
                    mask->bufferWidth() / m_masks[i].width,
                    mask->bufferHeight() / m_masks[i].height);
                drawable = drawable && toMaskPixels[i].isFinite() &&
                           toMaskPixels[i].invert(nullptr);
            }
            if (drawable) {
                cairo_save(m_canvas);

                cairo_pattern_t* resizePattern =
                    cairo_pattern_create_for_surface(image);
                cairo_translate(m_canvas, xx, yy);

                cairo_matrix_t matrix;
                cairo_matrix_init_identity(&matrix);
                cairo_matrix_scale(&matrix, (double)data->bufferWidth() / ww,
                                   (double)data->bufferHeight() / hh);
                cairo_pattern_set_matrix(resizePattern, &matrix);
                cairo_pattern_set_filter(resizePattern, CAIRO_FILTER_FAST);
                checkError();

                // Each further mask is applied to the group masked so far.
                for (size_t i = 1; i < m_maskCount; i++) {
                    cairo_push_group(m_canvas);
                }
                cairo_set_source(m_canvas, resizePattern);
                for (size_t i = 0; i < m_maskCount; i++) {
                    if (i) {
                        cairo_pop_group_to_source(m_canvas);
                    }
                    CanvasSurface* mask = m_masks[i].surface;
                    cairo_surface_t* maskImage =
                        cairo_image_surface_create_for_data(
                            (unsigned char*)mask->mapBuffer(),
                            CAIRO_FORMAT_ARGB32, mask->bufferWidth(),
                            mask->bufferHeight(), mask->bufferStride());

                    cairo_pattern_t* maskPattern =
                        cairo_pattern_create_for_surface(maskImage);
                    cairo_matrix_t maskMatrix;
                    cairo_matrix_init(&maskMatrix, toMaskPixels[i].getScaleX(),
                                      toMaskPixels[i].getSkewY(),
                                      toMaskPixels[i].getSkewX(),
                                      toMaskPixels[i].getScaleY(),
                                      toMaskPixels[i].getTranslateX(),
                                      toMaskPixels[i].getTranslateY());
                    cairo_pattern_set_matrix(maskPattern, &maskMatrix);

                    cairo_mask(m_canvas, maskPattern);

                    cairo_pattern_destroy(maskPattern);
                    cairo_surface_finish(maskImage);
                    cairo_surface_destroy(maskImage);
                    mask->unmapBufferAndNotifyUpdatedRegion(0, 0, 0, 0);
                }
                cairo_pattern_destroy(resizePattern);

                cairo_restore(m_canvas);
                checkError();
            }
        } else {
            drawImageCairo(image, dst, data->bufferWidth(),
                           data->bufferHeight(), true);
        }

        cairo_surface_finish(image);
        cairo_surface_destroy(image);
        data->unmapBufferAndNotifyUpdatedRegion(0, 0, 0, 0);
    }

    virtual void postMatrix(const SkMatrix& matrix)
    {
        cairo_matrix_t result_matrix;
        cairo_matrix_init_identity(&result_matrix);

        cairo_matrix_t a_matrix;
        cairo_matrix_t b_matrix;
        cairo_get_matrix(m_canvas, &a_matrix);
        checkError();
        cairo_matrix_init(&b_matrix, matrix.getScaleX(), matrix.getSkewY(),
                          matrix.getSkewX(), matrix.getScaleY(),
                          matrix.getTranslateX(), matrix.getTranslateY());
        cairo_matrix_multiply(&result_matrix, &b_matrix, &a_matrix);
        cairo_set_matrix(m_canvas, &result_matrix);
        checkError();
    }

    virtual SkMatrix currentTransformMatrix()
    {
        cairo_matrix_t matrix;
        cairo_get_matrix(m_canvas, &matrix);

        SkMatrix m = SkMatrix::I();
        m.set(0, matrix.xx);
        m.set(1, matrix.yx);
        m.set(2, matrix.x0);
        m.set(3, matrix.xy);
        m.set(4, matrix.yy);
        m.set(5, matrix.y0);

        return m;
    }

    virtual void applyMatrixTo(LayoutLocation& lp)
    {
        double x = lp.x();
        double y = lp.y();
        cairo_matrix_t a_matrix;

        cairo_get_matrix(m_canvas, &a_matrix);
        cairo_matrix_transform_point(&a_matrix, &x, &y);
        lp.setX(x);
        lp.setY(y);
    }

    virtual void applyMatrixTo(LayoutRect& lp)
    {
        double x = lp.x();
        double y = lp.y();
        cairo_matrix_t a_matrix;

        cairo_get_matrix(m_canvas, &a_matrix);
        cairo_matrix_transform_point(&a_matrix, &x, &y);
        lp.setX(x);
        lp.setY(y);
    }

    virtual void resetMatrixAndClip()
    {
        cairo_reset_clip(m_canvas);
        cairo_identity_matrix(m_canvas);
    }

    virtual void resetClip()
    {
        cairo_reset_clip(m_canvas);
    }

    virtual void moveTo(float x, float y)
    {
        cairo_move_to(m_canvas, x, y);
    }

    virtual void lineTo(float x, float y)
    {
        cairo_line_to(m_canvas, x, y);
    }

    virtual void arcNegative(double xc, double yc, double radius, double angle1,
                             double angle2)
    {
        cairo_arc_negative(m_canvas, xc, yc, radius, angle1, angle2);
    }

    virtual void setFillRule(bool nonZero)
    {
        cairo_set_fill_rule(m_canvas, nonZero ? CAIRO_FILL_RULE_WINDING
                                              : CAIRO_FILL_RULE_EVEN_ODD);
    }

    virtual void clipPath()
    {
        cairo_clip(m_canvas);
    }

    virtual void setBlendMode(BlendMode blendMode)
    {
        cairo_set_operator(
            m_canvas, CanvasCairoUtils::blendModeToCairoOperator(blendMode));
    }

protected:
    WebView* m_webView;
    std::vector<float> m_opacityVector;
    size_t m_stateSize;
    cairo_surface_t* m_surface;
    cairo_t* m_canvas;
    unsigned m_width;
    unsigned m_height;
    bool m_shouldDestroyCairo;
    bool m_shouldDestroySurface;
    MaskSurface m_masks[maxMaskSurfaces];
    size_t m_maskCount;
};

Compositor* createCairoRecordingCompositor(WebView* view,
                                           cairo_surface_t* surface, int width,
                                           int height)
{
    return new CompositorImplCairo(view, surface, width, height);
}

uint32_t CompositorFactory::maximumTextureSizeCairo()
{
    return 65535;
}

Compositor* CompositorFactory::create2dCairo(WebView* wv,
                                             CompositorContext* ctx,
                                             CanvasSurface* surface)
{
    return new CompositorImplCairo(wv, surface);
}

Compositor* CompositorFactory::create3dCairo(WebView* wv,
                                             CompositorContext* ctx)
{
    STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
}

bool CompositorFactory::supportsFilterEffectCairo(size_t textureWidth,
                                                  size_t textureHeight)
{
    return false;
}

void CompositorFactory::destroyCompositorContextCairo(
    Renderer* renderer, CompositorContext* ctxInput)
{
}

CompositorContext* CompositorFactory::initCompositorContextCairo(
    Renderer* renderer)
{
    return nullptr;
}

} // namespace Starfish

#endif
