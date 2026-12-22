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

#ifndef __StarfishCanvas__
#define __StarfishCanvas__

#define STARFISH_CANVAS_LENGTH_MAX 65535

#include <SkMatrix.h>

#include "core/modules/canvas/TextDecorationData.h"
#include "core/modules/canvas/CanvasFillStrokeSource.h"
#include "core/modules/canvas/CanvasShadowData.h"
#include "core/modules/canvas/BlendMode.h"
#include "core/modules/canvas/image/SVGNativeImageData.h"
#include "core/dom/canvas/CanvasLineCap.h"
#include "core/dom/canvas/CanvasLineJoin.h"

namespace Starfish {

class Frame;
class NativeImageData;
class Renderer;
class NativeGradient;
class Path;

struct GradientDrawingInfo;

enum class CanvasTextAlign;
enum class CanvasTextBaseline;
enum class CanvasDirection;
enum class ImageSmoothingQuality;

// https://drafts.fxtf.org/compositing/#compositemode

enum class CanvasCompositeOperator {
    Clear,
    Copy,
    SourceOver,
    DestinationOver,
    SourceIn,
    DestinationIn,
    SourceOut,
    DestinationOut,
    SourceAtop,
    DestinationAtop,
    XOR,
    Lighter,
    PlusDarker,
    PlusLighter
};

enum class CanvasLayerMode {
    SubLayer,
    Mask,
};

namespace CanvasCompositing {

    static const char* const canvasCompositeOperatorNames[] = {
        "clear",       "copy",
        "source-over", "destination-over",
        "source-in",   "destination-in",
        "source-out",  "destination-out",
        "source-atop", "destination-atop",
        "xor",         "lighter",
        "plus-darker", "plus-lighter"
    };

    const int sizeOfCanvasCompositeOperatorNames =
        sizeof(canvasCompositeOperatorNames) /
        sizeof(*canvasCompositeOperatorNames);

} // namespace CanvasCompositing

class CanvasState : public gc {
public:
    CanvasState();
    void* operator new(size_t size)
    {
        STARFISH_ASSERT(size == sizeof(CanvasState));
        bool& typeInited = GCDescriptorCache<CanvasState>::inited;
        GC_descr& descr = GCDescriptorCache<CanvasState>::descr;
        if (typeInited == false) {
            GC_word obj_bitmap[GC_BITMAP_SIZE(CanvasState)] = { 0 };
            CanvasState::fillGCDescriptor(obj_bitmap);
            descr = GC_make_descriptor(obj_bitmap, GC_WORD_LEN(CanvasState));
            typeInited = true;
        }
        return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
    }
    void* operator new[](size_t size) = delete;

    CanvasFillStrokeSource* m_fillSource;
    CanvasFillStrokeSource* m_strokeSource;
    Font* m_font;
    TextDecorationData m_textDecorationData;
    SkMatrix m_pathTM;
    float m_globalAlpha;
    CanvasCompositeOperator m_compositeOperator;
    BlendMode m_blendMode;
    double m_dashOffset;
    GCAtomicVector<double> m_dashes;
    CanvasTextAlign m_canvasTextAlign;
    CanvasTextBaseline m_canvasTextBaseline;
    CanvasDirection m_canvasDirection;
    String* m_canvasFontOrginalStr;
    bool m_imageSmoothingEnabled;
    ImageSmoothingQuality m_imageSmoothingQuality;
    size_t m_canvasFontState;
    bool m_visible;
    bool m_hasNonInvertableCTM;
    CanvasShadowData m_shadowData;

    void* m_maskPattern;
    void* m_maskPatternData;
    bool m_shouldRemoveImmediately;
    SkMatrix m_maskTM;

    CanvasLayerMode m_layerMode;
    float m_layerOpacity;
    Unit::Rect m_layerRect;

protected:
    static inline void fillGCDescriptor(GC_word* obj_bitmap)
    {
        STARFISH_ASSERT(obj_bitmap != nullptr);

        GC_set_bit(obj_bitmap, GC_WORD_OFFSET(CanvasState, m_fillSource));
        GC_set_bit(obj_bitmap, GC_WORD_OFFSET(CanvasState, m_strokeSource));
        GC_set_bit(obj_bitmap, GC_WORD_OFFSET(CanvasState, m_font));
        GC_set_bit(obj_bitmap, GC_WORD_OFFSET(CanvasState, m_dashes));
        GC_set_bit(obj_bitmap,
                   GC_WORD_OFFSET(CanvasState, m_canvasFontOrginalStr));
        GC_set_bit(obj_bitmap, GC_WORD_OFFSET(CanvasState, m_maskPatternData));
    }
};

class CanvasSurface : public gc {
public:
    virtual ~CanvasSurface()
    {
    }

    enum CanvasSurfaceFlag {
        PlainElement = 0,
        PreferEGLImage = 1,
        PreferUnitedTexture = 1 << 1, // don't split texture if possible
        PreferRetainCPUBufferWhenUnmap = 1 << 2,
        ReleaseNativeBufferOnIdle = 1 << 3,
        CompactRepeatedRows = 1 << 4
    };
    static CanvasSurface* create(Renderer* renderer, size_t w, size_t h,
                                 float additionalPixelRatio = 1,
                                 CanvasSurfaceFlag flag = PlainElement);
    static CanvasSurface* createCanvasTarget(uint8_t* buffer, size_t w,
                                             size_t h, size_t stride);

    virtual bool attachNativeBuffer(
        size_t w, size_t h,
        CanvasSurfaceFlag flag = PlainElement) = 0; // returns surface updated
    virtual void detachNativeBuffer() = 0;

    struct MappedNativeBuffer {
        uint8_t* m_bufferAddress;
        size_t m_mappedBufferX;
        size_t m_mappedBufferY;
        size_t m_mappedBufferWidth;
        size_t m_mappedBufferHeight;
        size_t m_mappedBufferStride;
    };

    // this function try to map area you specified. but not every port can map
    // area you specified.
    // so you should look {x, y, width, height} of return value
    virtual MappedNativeBuffer mapBuffer(size_t bufferX, size_t bufferY,
                                         size_t bufferWidth,
                                         size_t bufferHeight) = 0;
    uint8_t* mapBuffer() // maps whole area
    {
        MappedNativeBuffer m = mapBuffer(0, 0, bufferWidth(), bufferHeight());
        STARFISH_ASSERT(m.m_mappedBufferStride == bufferStride());
        STARFISH_ASSERT(m.m_mappedBufferWidth == bufferWidth());
        STARFISH_ASSERT(m.m_mappedBufferHeight == bufferHeight());
        STARFISH_ASSERT(m.m_mappedBufferX == 0);
        STARFISH_ASSERT(m.m_mappedBufferY == 0);
        return m.m_bufferAddress;
    }
    virtual void unmapBufferAndNotifyUpdatedRegion(size_t x, size_t y, size_t w,
                                                   size_t h)
    {
    }

    virtual size_t width() = 0;
    virtual size_t height() = 0;

    virtual size_t bufferWidth() = 0;
    virtual size_t bufferHeight() = 0;
    virtual size_t bufferStride() = 0;

    virtual void attachPlatformExternalBuffer(void* buffer)
    {
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }

    float additionalPixelRatio()
    {
        return m_additionalPixelRatio;
    }

    static size_t g_totalAllocatedCanvasSurfaceSize;
    static size_t g_canvasSurfaceTileSize;

#if defined(STARFISH_ENABLE_TEST)
    virtual void dump(const char* path)
    {
        STARFISH_UNIMPLEMENTED();
    }
#endif

    void setFlipYNeeded(bool flipY)
    {
        m_flipYNeeded = flipY;
    }

    bool isFlipYNeeded()
    {
        return m_flipYNeeded;
    }

protected:
    CanvasSurface(float additionalPixelRatio)
        : m_additionalPixelRatio(additionalPixelRatio)
    {
    }

    float m_additionalPixelRatio;
    CanvasSurfaceFlag m_flag = PlainElement;
    bool m_flipYNeeded = false;
};

namespace CanvasSurfaceFactory {
#if !defined(STARFISH_HEADLESS)
    CanvasSurface* createGL(Renderer* renderer, size_t w, size_t h,
                            float additionalPixelRatio,
                            CanvasSurface::CanvasSurfaceFlag flag);
    void detachGLSurfaces(Renderer* renderer);
    void releaseIdleGLBuffers(Renderer* renderer);
#endif
    CanvasSurface* createSimple(Renderer* renderer, size_t w, size_t h,
                                float additionalPixelRatio,
                                CanvasSurface::CanvasSurfaceFlag flag);

    CanvasSurface* createCanvasTargetSimple(uint8_t* buffer, size_t w, size_t h,
                                            size_t stride);
}; // namespace CanvasSurfaceFactory

struct DrawImageInfo {
    double hScale;
    double vScale;
    BorderImageRepeatValue hRepeat;
    BorderImageRepeatValue vRepeat;
};

struct CanvasRenderTargetInfo {
    uint8_t* m_buffer;
    size_t m_width;
    size_t m_height;
    size_t m_stride;
    float m_devicePixelRatio;

    CanvasRenderTargetInfo(uint8_t* buffer = nullptr, size_t width = 0,
                           size_t height = 0, size_t stride = 0,
                           float devicePixelRatio = 1)
        : m_buffer(buffer)
        , m_width(width)
        , m_height(height)
        , m_stride(stride)
        , m_devicePixelRatio(devicePixelRatio)
    {
    }
};

// Box geometry is laid out in fractional CSS pixels, but box decorations,
// replaced content and overflow clips are painted on the device pixel grid,
// so an edge looks the same wherever the box lands and whichever layer it is
// painted into. Each edge of the local rect is rounded to the nearest device
// pixel, but a side longer than four LayoutUnits keeps at least one device
// pixel so a thin box does not vanish, as in Chrome (SnapSizeToPixel); a
// shorter one is layout residue and stays empty. Only axis-aligned matrices
// are snapped: under rotation or skew there is no grid to snap to.
inline Unit::Rect snapRectToDeviceGrid(const SkMatrix& ctm,
                                       const Unit::Rect& rt)
{
    auto tp = ctm.getType();
    if ((tp & SkMatrix::TypeMask::kAffine_Mask) ||
        (tp & SkMatrix::TypeMask::kPerspective_Mask) || ctm.getScaleX() <= 0 ||
        ctm.getScaleY() <= 0) {
        return rt;
    }
    auto snapSpan = [](double start, double length, double scale,
                       double translate, double& snappedStart,
                       double& snappedLength) {
        double begin = std::round(start * scale + translate);
        double end = std::round((start + length) * scale + translate);
        if (end <= begin && length * scale > 4.0 / kFixedPointDenominator) {
            end = begin + 1;
        }
        snappedStart = (begin - translate) / scale;
        snappedLength = (end - begin) / scale;
    };
    double x, y, w, h;
    snapSpan(rt.x(), rt.width(), ctm.getScaleX(), ctm.getTranslateX(), x, w);
    snapSpan(rt.y(), rt.height(), ctm.getScaleY(), ctm.getTranslateY(), y, h);
    return Unit::Rect(x, y, w, h);
}

class Canvas : public gc {
protected:
    Canvas()
    {
    }

public:
    enum CanvasFlag {
        PlainElement = 0,
        CanvasElement = 1,
    };
    static Canvas* create(WebView* webView, CanvasSurface* data,
                          CanvasFlag flag = PlainElement);
    static Canvas* create(WebView* webView, NativeImageData* data);
    static Canvas* create(uint8_t* data, size_t w, size_t h, size_t stride,
                          float devicePixelRatio = 1);

    virtual ~Canvas()
    {
    }

    virtual void clearColor(const Unit::Color& clr) = 0;
    virtual void flush() = 0;
    // state
    virtual void save();    // push state on state stack
    virtual void restore(); // pop state stack and restore state

    virtual void beginTextClip(const Unit::Rect& rect) = 0;
    virtual void beginTextClipContent() = 0;
    virtual void endTextClip() = 0;

    bool isTextMaskPainting() const
    {
        return m_isTextMaskPainting;
    }

    void setTextMaskPainting(bool v)
    {
        m_isTextMaskPainting = v;
    }

    // transformations (default transform is the identity matrix)
    virtual void scale(double x, double y) = 0;
    virtual void rotate(double angle) = 0;
    virtual void translate(double x, double y) = 0;
    virtual void translate(LayoutUnit x, LayoutUnit y) = 0;
    virtual void postMatrix(const SkMatrix& matrix) = 0;
    virtual void setMatrix(const SkMatrix& matrix) = 0;
    virtual SkMatrix currentTransformMatrix() = 0;

    virtual CanvasLineCap lineCap() = 0;
    virtual void setLineCap(CanvasLineCap lineCap) = 0;
    virtual CanvasLineJoin lineJoin() = 0;
    virtual void setLineJoin(CanvasLineJoin lineJoin) = 0;
    virtual double miterLimit() = 0;
    virtual void setMiterLimit(double limit) = 0;

    virtual double shadowOffsetX() = 0;
    virtual void setShadowOffsetX(double offset) = 0;
    virtual double shadowOffsetY() = 0;
    virtual void setShadowOffsetY(double offset) = 0;
    virtual double shadowBlur() = 0;
    virtual void setShadowBlur(double blur) = 0;
    virtual Unit::Color shadowColor() = 0;
    virtual void setShadowColor(const Unit::Color& color) = 0;

    virtual bool imageSmoothingEnabled() = 0;
    virtual void setImageSmoothingEnabled(bool value) = 0;
    virtual ImageSmoothingQuality imageSmoothingQuality() = 0;
    virtual void setImageSmoothingQuality(ImageSmoothingQuality quality) = 0;

    virtual void clip(const Unit::Rect& rt) = 0;
    virtual LayoutRect pixelSnappedClip(const LayoutRect& rt)
    {
        clip(Unit::Rect(rt.x(), rt.y(), rt.width(), rt.height()));
        return rt;
    }

    virtual void unsetDevicePixelRatio() = 0;

    // reset transform matrix & clip
    virtual void resetMatrixAndClip(bool needsApplyDPR = true) = 0;
    // reset transform clip
    virtual void resetClip() = 0;
    virtual void resetMatrix(bool needsApplyDPR = true) = 0;

    virtual void setFillColor(const Unit::Color& clr) = 0;
    virtual void setFillSource(CanvasFillStrokeSource* source) = 0;
    virtual CanvasFillStrokeSource* fillSource() = 0;

    virtual void setStrokeColor(const Unit::Color& clr) = 0;
    virtual void setStrokeSource(CanvasFillStrokeSource* source) = 0;
    virtual CanvasFillStrokeSource* strokeSource() = 0;

    virtual void setGlobalAlpha(float c) = 0;
    virtual float globalAlpha() = 0;

    virtual void setCompositeOperator(CanvasCompositeOperator oper,
                                      BlendMode mode) = 0;
    virtual CanvasCompositeOperator compositeOperator() = 0;
    virtual BlendMode blendMode() = 0;

    void beginLayer(const LayoutRect& rt, float layerOpacity,
                    CanvasLayerMode mode)
    {
        beginLayer(Unit::Rect(rt.x(), rt.y(), rt.width(), rt.height()),
                   layerOpacity, mode);
    }
    virtual void beginLayer(const Unit::Rect& layerRect, float layerOpacity,
                            CanvasLayerMode mode) = 0;

    void beginOpacityLayer(float c, const LayoutRect& rt)
    {
        beginOpacityLayer(c,
                          Unit::Rect(rt.x(), rt.y(), rt.width(), rt.height()));
    }
    void beginOpacityLayer(float c, const Unit::Rect& rt)
    {
        beginLayer(rt, c, CanvasLayerMode::SubLayer);
    }
    void endOpacityLayer()
    {
        endLayer();
    }

    using LayerPixelModifyFunction = std::function<void(
        uint8_t* data, size_t width, size_t stride, size_t height)>;
    virtual void endLayer(LayerPixelModifyFunction fn = nullptr) = 0;

    virtual void setFont(Font* font) = 0;
    virtual void resetTextDecorationData() = 0;
    virtual void mergeTextDecorationData(ComputedStyle* style) = 0;
    virtual TextDecorationData textDecorationData() = 0;
    virtual void setTextDecorationData(TextDecorationData d) = 0;
    virtual void drawRect(const Unit::Rect& rt) = 0;
    virtual void drawRect(const LayoutRect& rt) = 0;
    virtual void strokeRect(const Unit::Rect& rt) = 0;
    virtual void strokeRect(const LayoutRect& rt) = 0;
    void drawPixelSnappedRect(const LayoutRect& rt)
    {
        drawRect(snapRectToDevicePixels(
            Unit::Rect(rt.x(), rt.y(), rt.width(), rt.height())));
    }
    // The grid is the one this canvas rasterises on: the device pixel ratio
    // times its layer buffer's own ratio. Content under a CSS transform that
    // scales is off that grid and left alone, as Chrome snaps before
    // transforms: snapping it would make a box's painted size follow the
    // transform and change on every frame of a scale animation.
    Unit::Rect snapRectToDevicePixels(const Unit::Rect& rt)
    {
        SkMatrix ctm = currentTransformMatrix();
        float gridScale = m_renderTargetInfo.m_devicePixelRatio;
        if (m_targetSurface) {
            gridScale *= m_targetSurface.value()->additionalPixelRatio();
        }
        if (ctm.getScaleX() != gridScale || ctm.getScaleY() != gridScale) {
            return rt;
        }
        return snapRectToDeviceGrid(ctm, rt);
    }

    virtual void drawRect(LayoutLocation p1, LayoutLocation p2,
                          LayoutLocation p3,
                          LayoutLocation p4) = 0; // left, top, right, bottom

    virtual void setDash(const GCAtomicVector<double>& dashes) = 0;
    virtual GCAtomicVector<double> dash() = 0;
    virtual double dashOffset() = 0;
    virtual void setDashOffset(double offset) = 0;

    virtual void punchHole(const Unit::Rect& rt) = 0;

    virtual void drawText(LayoutUnit x, LayoutUnit y, LayoutUnit stringWidth,
                          const StringView& text,
                          bool shouldSkipUnresolvedWebFont = true) = 0;
    virtual void drawStrokeText(LayoutUnit x, LayoutUnit y,
                                LayoutUnit stringWidth, const StringView& text,
                                bool shouldSkipUnresolvedWebFont = true) = 0;

    virtual void drawImage(
        uint8_t* image, size_t imageWidth, size_t imageStride,
        size_t imageHeight, const Unit::Rect& dst,
        ImageRenderingValue imageRenderingMode =
            ImageRenderingValue::ImageRenderingAutoValue) = 0;

    void drawImage(NativeImageData* data, const Unit::Rect& dst,
                   ImageRenderingValue imageRenderingMode =
                       ImageRenderingValue::ImageRenderingAutoValue)
    {
        if (data->isSVGNativeImageData()) {
            data->asSVGNativeImageData()->paintContent(this, dst,
                                                       imageRenderingMode);
        } else {
            drawNativeImageData(data, dst, imageRenderingMode);
        }
    }
    void drawImage(NativeImageData* data, const Unit::Rect& src,
                   const Unit::Rect& dst, const DrawImageInfo& borderinfo,
                   ImageRenderingValue imageRenderingMode =
                       ImageRenderingValue::ImageRenderingAutoValue)
    {
        if (data->isSVGNativeImageData()) {
            data->asSVGNativeImageData()->paintContent(
                this, src, dst, borderinfo, imageRenderingMode);
        } else {
            drawNativeImageData(data, src, dst, borderinfo, imageRenderingMode);
        }
    }

    void drawRepeatImage(NativeImageData* data, const Unit::Rect& dst,
                         float imageWidth, float imageHeight, bool xRepeat,
                         bool yRepeat,
                         ImageRenderingValue imageRenderingMode =
                             ImageRenderingValue::ImageRenderingAutoValue)
    {
        if (data->isSVGNativeImageData()) {
            data->asSVGNativeImageData()->paintRepeatContent(
                this, dst, imageWidth, imageHeight, xRepeat, yRepeat,
                imageRenderingMode);
        } else {
            drawRepeatNativeImageData(data, dst, imageWidth, imageHeight,
                                      xRepeat, yRepeat, imageRenderingMode);
        }
    }
    virtual void drawLinearGradient(const Unit::Rect& dst,
                                    GradientDrawingInfo* info,
                                    NativeGradient* gradient) = 0;
    virtual void drawRadialGradient(const Unit::Rect& dst,
                                    GradientDrawingInfo* info,
                                    NativeGradient* gradient) = 0;

    virtual void applyMatrixTo(LayoutLocation& lp) = 0;
    virtual void applyMatrixTo(LayoutRect& lp) = 0;

    virtual void setVisible(bool visible) = 0;
    virtual void setNonInvertableCTM(bool validation) = 0;
    virtual bool hasNonInvertableCTM() = 0;
    virtual void setPathTransformMatrix(const SkMatrix& marix) = 0;
    virtual SkMatrix pathTransformMatrix() = 0;
    virtual void setOriginalFontStr(String* fontStr) = 0;
    virtual void setCanvasWebFontState(size_t version) = 0;
    virtual size_t canvasWebFontState() = 0;
    virtual Font* font() = 0;
    virtual String* originalFontStr() = 0;
    virtual void setCanvasTextAlign(CanvasTextAlign textAlign) = 0;
    virtual CanvasTextAlign canvasTextAlign() = 0;
    virtual void setCanvasTextBaseline(CanvasTextBaseline textBaseline) = 0;
    virtual CanvasTextBaseline canvasTextBaseline() = 0;
    virtual void setCanvasTextDirection(CanvasDirection textDirection) = 0;
    virtual CanvasDirection canvasTextDirection() = 0;

    virtual bool canRejectPainting(const LayoutRect& rect)
    {
        STARFISH_UNSUPPORTED("CanvasPath function: canRejectPainting");
        return false;
    }

    // Returns the bounding rect of the current clip in user-space
    // coordinates. Returns false when the backend cannot provide it;
    // callers must then paint without clip-based culling.
    virtual bool clipBoundingRect(LayoutRect& out)
    {
        return false;
    }

    // The same bounding box in double precision, which a scaled-down
    // transform can need; false when the backend cannot provide it.
    virtual bool clipExtents(double& x1, double& y1, double& x2, double& y2)
    {
        return false;
    }

    // Generic canvas functions
    virtual void beginPath()
    {
        STARFISH_UNSUPPORTED("CanvasPath function: beginPath");
    }
    virtual void closePath()
    {
        STARFISH_UNSUPPORTED("CanvasPath function: closePath");
    }
    virtual void moveTo(float x, float y)
    {
        STARFISH_UNSUPPORTED("CanvasPath function: moveTo");
    }
    virtual void lineTo(float x, float y)
    {
        STARFISH_UNSUPPORTED("CanvasPath function: lineTo");
    }
    virtual void referencePath(Path*)
    {
        STARFISH_UNSUPPORTED("CanvasPath function: referencePath");
    }
    void rect(const Unit::Rect& rt)
    {
        moveTo(rt.x(), rt.y());
        lineTo(rt.maxX(), rt.y());
        lineTo(rt.maxX(), rt.maxY());
        lineTo(rt.x(), rt.maxY());
        lineTo(rt.x(), rt.y());
    }
    virtual void curveTo(float x1, float y1, float x2, float y2, float x3,
                         float y3)
    {
        STARFISH_UNSUPPORTED("CanvasPath function: curveTo");
    }
    virtual void quadraticCurveTo(float x1, float y1, float x2, float y2)
    {
        STARFISH_UNSUPPORTED("CanvasPath function: quadraticCurveTo");
    }
    virtual void arc(double xc, double yc, double radius, double angle1,
                     double angle2)
    {
        STARFISH_UNSUPPORTED("CanvasPath function: arc");
    }
    virtual void arcNegative(double xc, double yc, double radius, double angle1,
                             double angle2)
    {
        STARFISH_UNSUPPORTED("CanvasPath function: arcNegative");
    }
    virtual void stroke()
    {
        STARFISH_UNSUPPORTED("CanvasPath function: stroke");
    }
    virtual void strokePreserve()
    {
        STARFISH_UNSUPPORTED("CanvasPath function: strokePreserve");
    }
    virtual void strokePath(Path* path)
    {
        STARFISH_UNSUPPORTED("CanvasPath function: strokePath");
    }
    virtual void setFillRule(bool shouldUseNonZeroFillRule = true)
    {
        STARFISH_UNSUPPORTED("CanvasPath function: setFillRule");
    }
    virtual void fill()
    {
        STARFISH_UNSUPPORTED("CanvasPath function: fill");
    }
    virtual void fillPreserve()
    {
        STARFISH_UNSUPPORTED("CanvasPath function: fillPreserve");
    }
    virtual void fillPath(Path* path)
    {
        STARFISH_UNSUPPORTED("CanvasPath function: fillPath");
    }
    virtual void clipPath()
    {
        STARFISH_UNSUPPORTED("CanvasPath function: clipPath");
    }
    virtual void clipPath(Path* path)
    {
        STARFISH_UNSUPPORTED("CanvasPath function: clipPath(Path)");
    }
    virtual void clipPathPreserve()
    {
        STARFISH_UNSUPPORTED("CanvasPath function: clipPathPreserve");
    }
    virtual float lineWidth()
    {
        STARFISH_UNSUPPORTED("CanvasPath property: lineWidth");
        return 1.0f;
    }
    virtual void setLineWidth(float width)
    {
        STARFISH_UNSUPPORTED("CanvasPath function: setLineWidth");
    }
    virtual void setNeedsNoneAntialias()
    {
        STARFISH_UNSUPPORTED("CanvasPath function: setNeedsNoneAntialias");
    }
    virtual void setNeedsFastAntialias()
    {
        STARFISH_UNSUPPORTED("CanvasPath function: setNeedsFastAntialias");
    }
    virtual void setNeedsGoodQualityAntialias()
    {
        STARFISH_UNSUPPORTED(
            "CanvasPath function: setNeedsGoodQualityAntialias");
    }
    virtual void markDirtyRect(const Unit::Rect& rt)
    {
        STARFISH_UNSUPPORTED("CanvasPath function: markDirtyRect");
    }
    CanvasRenderTargetInfo& renderTargetInfo()
    {
        return m_renderTargetInfo;
    }
    virtual void maskNativeImage(NativeImageData* data, const Unit::Rect& dst,
                                 bool removeImmediately = true)
    {
        STARFISH_UNSUPPORTED("CanvasPath function: fillPreserve");
    }
    // Fills dst with color through the alpha of the src part of data, scaled
    // onto dst as drawImage() would draw it.
    virtual void fillWithImageAlpha(NativeImageData* data,
                                    const Unit::Rect& src,
                                    const Unit::Rect& dst,
                                    const Unit::Color& color)
    {
        STARFISH_UNSUPPORTED("Canvas function: fillWithImageAlpha");
    }
#if defined(STARFISH_ENABLE_TEST)
    virtual void dump(const char* path)
    {
        STARFISH_UNIMPLEMENTED();
    }
#endif
    // this function can be called from any thread
    static void resizeImage(uint8_t* orgBuffer, size_t orgWidth,
                            size_t orgHeight, size_t orgStride,
                            uint8_t* newBuffer, size_t newWidth,
                            size_t newHeight, size_t newStride);

protected:
    void drawFillRectShadow(float x, float y, float w, float h);
    void drawStrokeRectShadow(float x, float y, float w, float h);
    void drawRectShadowInner(float x, float y, float w, float h, bool isFill);
    void drawFillTextShadow(float x, float y, float stringWidth,
                            const StringView& sv);
    void drawStrokeTextShadow(float x, float y, float stringWidth,
                              const StringView& sv);
    void drawTextShadowInner(float x, float y, float stringWidth,
                             const StringView& sv, bool isFill);

    void drawFillPathShadow(Path* path);
    void drawStrokePathShadow(Path* path);
    void drawPathShadowInner(Path* path, bool isFill);

    void drawImageShadow(NativeImageData* data, const Unit::Rect& src,
                         const Unit::Rect& dst,
                         ImageRenderingValue imageRenderingMode);

    virtual void drawRectInner(float x, float y, float w, float h) = 0;
    virtual void drawStrokeRectInner(float x, float y, float w, float h) = 0;
    virtual void drawTextInner(float x, float y, float stringWidth,
                               const StringView& sv,
                               bool shouldSkipUnresolvedWebFont) = 0;
    virtual void drawStrokeTextInner(float x, float y, float stringWidth,
                                     const StringView& sv,
                                     bool shouldSkipUnresolvedWebFont) = 0;

    virtual void drawPathInner(Path* path) = 0;
    virtual void drawStrokePathInner(Path* path) = 0;
    virtual void drawImageInner(
        NativeImageData* data, const Unit::Rect& dst,
        ImageRenderingValue imageRenderingMode =
            ImageRenderingValue::ImageRenderingAutoValue) = 0;
    virtual void drawImageInner(
        NativeImageData* data, const Unit::Rect& src, const Unit::Rect& dst,
        const DrawImageInfo& borderinfo,
        ImageRenderingValue imageRenderingMode =
            ImageRenderingValue::ImageRenderingAutoValue) = 0;
    virtual void drawNativeImageData(
        NativeImageData* data, const Unit::Rect& dst,
        ImageRenderingValue imageRenderingMode) = 0;
    virtual void drawNativeImageData(
        NativeImageData* data, const Unit::Rect& src, const Unit::Rect& dst,
        const DrawImageInfo& borderinfo,
        ImageRenderingValue imageRenderingMode) = 0;

    virtual void drawRepeatNativeImageData(
        NativeImageData* data, const Unit::Rect& dst, float imageWidth,
        float imageHeight, bool xRepeat, bool yRepeat,
        ImageRenderingValue imageRenderingMode) = 0;
    CanvasState* lastState()
    {
        STARFISH_ASSERT(m_state.size() != 0);
        return m_state[m_state.size() - 1];
    }
    CanvasRenderTargetInfo m_renderTargetInfo;
    Optional<CanvasSurface*> m_targetSurface;
    GCVector<CanvasState*> m_state{};
    GCVector<CanvasState*> m_stateMemoryPool{};
    bool m_shouldApplyCanvasFillStrokeSource{ false };
    bool m_isTextMaskPainting{ false };
};

ALWAYS_INLINE uint32_t convertPixelAsPremultiplyAlpha(uint32_t* pixel)
{
    STARFISH_ASSERT(STARFISH_PIXEL_A_INDEX == 3);
    uint8_t* u8 = reinterpret_cast<uint8_t*>(pixel);
    uint8_t a = u8[STARFISH_PIXEL_A_INDEX];
    return (uint32_t)(((uint32_t)((uint8_t)(u8[0]) * (a + 1)) >> 8) |
                      ((uint32_t)((uint8_t)(u8[1]) * (a + 1) >> 8) << 8) |
                      ((uint32_t)((uint8_t)(u8[2]) * (a + 1) >> 8) << 16) |
                      ((uint32_t)(a) << 24));
}

inline void convertImageBufferAsPremultipliedAlphaIfNeeds(uint8_t* ptr,
                                                          size_t width,
                                                          size_t stride,
                                                          size_t height)
{
#if defined(PORT_CANVAS_NEEDS_PREMULTIPLIED_ALPHA)
    for (size_t h = 0; h < height; h++) {
        uint32_t* u32ptr = reinterpret_cast<uint32_t*>(ptr);
        for (size_t w = 0; w < width; w++) {
            *u32ptr = convertPixelAsPremultiplyAlpha(u32ptr);
            u32ptr++;
        }
        ptr += stride;
    }
#endif
}

ALWAYS_INLINE uint16_t unpremultipliedComponentByte(uint8_t c, uint8_t a)
{
    uint16_t u16Color = c;
    // A color above its alpha is out of range; it saturates.
    return std::min<uint16_t>(255, (((u16Color << 8) - u16Color) + a - 1) / a);
}

inline void convertImageBufferAsUnmultipliedAlphaIfNeeds(uint8_t* ptr,
                                                         size_t width,
                                                         size_t stride,
                                                         size_t height)
{
#if defined(PORT_CANVAS_NEEDS_PREMULTIPLIED_ALPHA)
    for (size_t h = 0; h < height; h++) {
        uint32_t* u32ptr = reinterpret_cast<uint32_t*>(ptr);
        for (size_t w = 0; w < width; w++) {
            uint8_t* u8 = reinterpret_cast<uint8_t*>(u32ptr);
            STARFISH_ASSERT(STARFISH_PIXEL_A_INDEX == 3);
            uint8_t a = u8[STARFISH_PIXEL_A_INDEX];
            if (a && a != 255) {
                *u32ptr =
                    (uint32_t)(((uint32_t)unpremultipliedComponentByte(u8[0],
                                                                       a)) |
                               ((uint32_t)unpremultipliedComponentByte(u8[1], a)
                                << 8) |
                               ((uint32_t)unpremultipliedComponentByte(u8[2], a)
                                << 16) |
                               ((uint32_t)(a) << 24));
            }

            u32ptr++;
        }
        ptr += stride;
    }
#endif
}

} // namespace Starfish

#endif
