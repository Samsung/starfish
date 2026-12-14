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

#ifndef __StarfishCompositor__
#define __StarfishCompositor__

#include <SkMatrix.h>

#include "core/modules/canvas/BlendMode.h"

namespace Starfish {

enum class StarfishRendererType;

class NativeImageData;
class Renderer;
class Canvas;
class CanvasSurface;
class Compositor;

class CompositorContext {
public:
    virtual ~CompositorContext()
    {
    }
    virtual void willRendering() = 0;
    virtual void didRendering() = 0;
    virtual bool takeNeedsSync()
    {
        return false;
    }
    virtual void onIdle() = 0;
    // Orders the current (shared) context's following GL commands after the
    // last composited frame without blocking the CPU.
    virtual void waitForLastFrameOnGPU() = 0;
};

class Compositor {
protected:
    Compositor()
    {
    }

public:
    static Compositor* create3D(WebView* webview, CompositorContext* ctx);
    static Compositor* create2D(WebView* webview, CompositorContext* ctx,
                                CanvasSurface* surface);
    static CompositorContext* initCompositorContext(Renderer* renderer);
    static void destroyCompositorContext(Renderer* renderer,
                                         CompositorContext* ctx);

    static uint32_t maximumTextureSize(WebView* view);
    static uint32_t maximumTextureSize(StarfishRendererType rendererType);

    static bool supportsFilterEffect(WebView* view, size_t textureWidth,
                                     size_t textureHeight);

    virtual ~Compositor()
    {
    }

    virtual void clearColor(const Unit::Color& clr) = 0;

    // state
    virtual void save() = 0;    // push state on state stack
    virtual void restore() = 0; // pop state stack and restore state
    // transformations (default transform is the identity matrix)
    virtual void scale(double x, double y) = 0;
    virtual void rotate(double angle) = 0;
    virtual void translate(double x, double y) = 0;
    virtual void translate(LayoutUnit x, LayoutUnit y) = 0;
    virtual void postMatrix(const SkMatrix& matrix) = 0;
    virtual SkMatrix currentTransformMatrix() = 0;

    virtual void clip(const Unit::Rect& rt) = 0;

    // Current accumulated clip rectangle in logical-screen coordinates (the
    // same space as applyMatrixTo produces). A HW video overlay is a separate
    // layer that the page clip does not affect, so the overlay path reads this
    // to shrink the plane to the actually-visible region. A disengaged
    // Optional means the compositor does not track the clip (callers fall
    // back to the viewport); an engaged empty rect means genuinely clipped
    // to nothing.
    virtual Optional<Unit::Rect> currentClipRect()
    {
        return Optional<Unit::Rect>();
    }

    // reset transform matrix & clip
    virtual void resetMatrixAndClip() = 0;
    // reset transform clip
    virtual void resetClip() = 0;

    virtual void setFillColor(const Unit::Color& clr) = 0;
    void beginOpacityLayer(float c, const LayoutRect& rt)
    {
        beginOpacityLayer(c,
                          Unit::Rect(rt.x(), rt.y(), rt.width(), rt.height()));
    }
    virtual void beginOpacityLayer(float c, const Unit::Rect& rt) = 0;
    virtual void endOpacityLayer() = 0;

    virtual void drawRect(const Unit::Rect& rt) = 0;
    virtual void drawRect(const LayoutRect& rt) = 0;
    virtual void punchHole(const Unit::Rect& rt) = 0;

    // Masks a backend multiplies when drawing one surface.
    static const size_t maxMaskSurfaces = 2;
    struct MaskSurface {
        CanvasSurface* surface;
        SkMatrix drawToMask;
        float width;
        float height;
    };
    // drawToMask maps the current drawing coordinates to the mask owner's
    // local coordinates, whose box is maskWidth x maskHeight. The masks added
    // until clearMaskSurfaces() multiply.
    virtual void addMaskSurface(CanvasSurface* maskSurface,
                                const SkMatrix& drawToMask, float maskWidth,
                                float maskHeight)
    {
    }
    virtual void clearMaskSurfaces()
    {
    }

    virtual void drawSurface(CanvasSurface* data, const Unit::Rect& dst) = 0;

    virtual void applyMatrixTo(LayoutLocation& lp) = 0;
    virtual void applyMatrixTo(LayoutRect& lp) = 0;

    virtual void setBlendMode(BlendMode blendMode) = 0;

    // those methods are needed for border-radius and clip-path clipping
    virtual void moveTo(float x, float y) = 0;
    virtual void lineTo(float x, float y) = 0;
    virtual void arcNegative(double xc, double yc, double radius, double angle1,
                             double angle2) = 0;
    // The rule clipPath() fills the path by, nonzero or else even-odd.
    virtual void setFillRule(bool nonZero) = 0;
    virtual void clipPath() = 0;

    // One CSS filter function, in the units of the surfaces drawn.
    struct FilterOperation {
        enum Kind { ColorMatrix, Blur, DropShadow };
        Kind kind;
        // ColorMatrix: a row-major 4x5 matrix on unpremultiplied colors.
        // Blur: the standard deviation. DropShadow: the offset, the standard
        // deviation, then the color's red, green, blue and alpha in [0, 1].
        float values[20];
    };

    // The surfaces drawn next go through these, each taking the result of
    // the one before (Filter Effects 1).
    virtual void enableFilterEffect(const FilterOperation* operations,
                                    size_t count)
    {
    }
};
} // namespace Starfish

#endif
