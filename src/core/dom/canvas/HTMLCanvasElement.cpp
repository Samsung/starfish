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

#ifdef STARFISH_ENABLE_CANVAS

#include "StarfishConfig.h"
#include "Starfish.h"
#include "binding/ScriptWrappable.h"
#include "core/dom/canvas/CanvasRenderingContext.h"
#include "core/dom/canvas/HTMLCanvasElement.h"
#include "binding/generated/CanvasRenderingContext2DOrWebGLRenderingContextOrWebGL2RenderingContextOrImageBitmapRenderingContextUnion.h"
#include "core/modules/canvas/Canvas.h"
#include "core/modules/canvas/image/ImageEncoder.h"
#include "core/dom/canvas/webgl/WebGLRenderingContext.h"
#include "core/dom/canvas/webgl/WebGL2RenderingContext.h"
#include "core/dom/canvas/CanvasRenderingContext2D.h"
#include "core/dom/canvas/ImageBitmapRenderingContext.h"
#include "core/dom/DOMException.h"
#include "StaticStrings.h"
#include "core/dom/Document.h"
#include "core/dom/ExecutionContext.h"
#if defined(STARFISH_ENABLE_WEBAUDIO)
#include "core/modules/mediastream/CanvasCaptureMediaStreamTrack.h"
#include "core/modules/mediastream/MediaStream.h"
#endif

namespace Starfish {

void HTMLCanvasElement::didAttributeChanged(QualifiedName name,
                                            Optional<String*> old,
                                            String* value,
                                            bool attributeCreated,
                                            bool attributeRemoved)
{
    HTMLElement::didAttributeChanged(name, old, value, attributeCreated,
                                     attributeRemoved);
    StaticStrings* ss = starfish()->staticStrings();
    if (ss->m_width == name || ss->m_height == name) {
        const bool isWidth = ss->m_width == name;
        const uint32_t previous =
            old ? String::parseInt(old.value())
                : (isWidth ? STARFISH_CANVAS_DEFAULT_WIDTH
                           : STARFISH_CANVAS_DEFAULT_HEIGHT);
        const bool isWebGL = m_contextMode == CanvasContextModeWebGL ||
                             m_contextMode == CanvasContextModeWebGL2;
        // Setting the size clears a 2D bitmap even when the size stays as it
        // was (HTML, "The canvas element"), but a WebGL drawing buffer only
        // when the size changes (WebGL 1.0 §2.2).
        if (m_canvasRenderingContext &&
            (!isWebGL || previous != (isWidth ? width() : height()))) {
            m_canvasRenderingContext->onResize();
        }
        setNeedsStyleRecalc();
        setNeedsLayout();
    }
}

void HTMLCanvasElement::styleForPresentationAttribute(
    CSSStyleValuePairVectorHolder& cssValues, MatchedStyleRules<>& matchedRules,
    Optional<const MutablePropertyValueList*> cssCustomValues)
{
    HTMLElement::styleForPresentationAttribute(cssValues, matchedRules,
                                               cssCustomValues);

    // https://html.spec.whatwg.org/multipage/rendering.html#attributes-for-embedded-content-and-images
    // The width and height attributes of a canvas give its natural size
    // (FrameReplacedCanvas::intrinsicSize()) and map to 'aspect-ratio' only,
    // so a CSS size on one side keeps the proportions of the bitmap.
    Optional<String*> maybeWidth =
        getAttribute(starfish()->staticStrings()->m_width);
    Optional<String*> maybeHeight =
        getAttribute(starfish()->staticStrings()->m_height);
    if (maybeWidth && maybeHeight) {
        CSSStyleValuePair pair;
        pair.setKeyKind(CSSStyleValuePair::KeyKind::AspectRatio);
        pair.setAspectRatioValue(
            AspectRatioData(String::parseInt(maybeWidth.getValue()),
                            String::parseInt(maybeHeight.getValue())),
            true);
        cssValues.push_back(pair);
    }
}

uint32_t HTMLCanvasElement::width()
{
    Optional<String*> width =
        getAttribute(starfish()->staticStrings()->m_width);
    if (!width.hasValue()) {
        return STARFISH_CANVAS_DEFAULT_WIDTH;
    }
    return String::parseInt(width.getValue());
}

void HTMLCanvasElement::setWidth(uint32_t value)
{
    setAttribute(starfish()->staticStrings()->m_width, String::fromInt(value));
}

uint32_t HTMLCanvasElement::height()
{
    Optional<String*> height =
        getAttribute(starfish()->staticStrings()->m_height);
    if (!height.hasValue()) {
        return STARFISH_CANVAS_DEFAULT_HEIGHT;
    }
    return String::parseInt(height.getValue());
}

void HTMLCanvasElement::setHeight(uint32_t value)
{
    setAttribute(starfish()->staticStrings()->m_height, String::fromInt(value));
}

Optional<RenderingContextBindindingUnion> HTMLCanvasElement::getContext(
    String* contextId, GCVector<ScriptValue> arguments)
{
    if (contextId->equals("2d")) {
        if (m_contextMode == CanvasContextModeNone) {
            m_contextMode = CanvasContextMode2D;
            m_canvasRenderingContext = new CanvasRenderingContext2D(this);
            m_canvasRenderingContext->setOriginCleanFlag(true);
        }
        if (m_contextMode == CanvasContextMode2D) {
            return RenderingContextBindindingUnion::
                createCanvasRenderingContext2D(
                    (CanvasRenderingContext2D*)m_canvasRenderingContext);
        }
    } else if (contextId->equals("bitmaprenderer")) {
        if (m_contextMode == CanvasContextModeNone) {
            m_contextMode = CanvasContextModeBitmapRenderer;
            m_canvasRenderingContext = new ImageBitmapRenderingContext(this);
            m_canvasRenderingContext->setOriginCleanFlag(true);
        }
        if (m_contextMode == CanvasContextModeBitmapRenderer) {
            return RenderingContextBindindingUnion::
                createImageBitmapRenderingContext(
                    (ImageBitmapRenderingContext*)m_canvasRenderingContext);
        }
#if defined(STARFISH_ENABLE_WEBGL)
    } else if (starfish()->isHeadless()) {
        // Headless has no GL context, so WebGL contexts cannot be created and
        // getContext() returns null. WebGL 1.0 section 2.1 also fires
        // webglcontextcreationerror first; that event is not implemented.
    } else if (contextId->equals("webgl") ||
               contextId->equals("experimental-webgl") ||
               contextId->equals("webgl2")) {
        const CanvasContextMode mode = contextId->equals("webgl2")
                                           ? CanvasContextModeWebGL2
                                           : CanvasContextModeWebGL;
        if (m_contextMode == CanvasContextModeNone) {
            // Converting the options runs script: it may throw, which leaves
            // the canvas as it is, or give the canvas its context first,
            // which then stays the only one.
            const WebGLContextAttributes attributes =
                WebGLRenderingContext::contextAttributesFromOptions(
                    executionContext()->scriptBindingInstance(),
                    arguments.empty() ? scriptUndefined() : arguments[0]);
            if (m_contextMode == CanvasContextModeNone) {
                WebGLRenderingContext* context;
                if (mode == CanvasContextModeWebGL) {
                    context = new WebGLRenderingContext(this);
                } else {
                    context = new WebGL2RenderingContext(this);
                }
                context->preInitialize(attributes);
                m_contextMode = mode;
                m_canvasRenderingContext = context;
                m_canvasRenderingContext->initialize();
                m_canvasRenderingContext->setOriginCleanFlag(true);
            }
        }
        if (m_contextMode != mode) {
            return nullptr;
        }
        if (mode == CanvasContextModeWebGL) {
            return RenderingContextBindindingUnion::createWebGLRenderingContext(
                static_cast<WebGLRenderingContext*>(m_canvasRenderingContext));
        }
        return RenderingContextBindindingUnion::createWebGL2RenderingContext(
            static_cast<WebGL2RenderingContext*>(m_canvasRenderingContext));
#endif
    }
    return nullptr;
}

#if defined(STARFISH_ENABLE_WEBAUDIO)
// https://w3c.github.io/mediacapture-fromelement/#dom-htmlcanvaselement-capturestream
MediaStream* HTMLCanvasElement::captureStream(double frameRequestRate)
{
    // "If the value is negative, the User Agent MUST throw a
    // NotSupportedError."
    if (frameRequestRate < 0) {
        throw new DOMException(executionContext(),
                               DOMException::NOT_SUPPORTED_ERR,
                               "Negative frame request rate");
    }
    // "If the canvas's origin-clean flag is false, throw a SecurityError."
    if (m_canvasRenderingContext &&
        !m_canvasRenderingContext->originCleanFlag()) {
        throw new DOMException(executionContext(), DOMException::SECURITY_ERR);
    }
    MediaStream* stream = new MediaStream(executionContext());
    stream->addTrack(
        new CanvasCaptureMediaStreamTrack(executionContext(), this));
    return stream;
}
#endif

String* HTMLCanvasElement::toDataURL(String* type)
{
    STARFISH_ASSERT(type != nullptr);
    return toDataURL(type, createScriptValue(DefaultQuality));
}

String* HTMLCanvasElement::toDataURL(String* type, ScriptValue quality)
{
    STARFISH_ASSERT(type != nullptr);
    // A canvas that has no rendering context yet still has a bitmap of its
    // size, initialized to transparent black, and that bitmap is origin-clean
    // (HTML, "The canvas element"); only a context can taint it.
    if (m_canvasRenderingContext &&
        !m_canvasRenderingContext->originCleanFlag()) {
        throw new DOMException(executionContext(), DOMException::SECURITY_ERR);
    }

    // A bitmap with no pixels, and a bitmap that cannot be serialized,
    // both yield "data:," (HTML, "toDataURL()").
    std::string result = "data:,";
    if (width() == 0 || height() == 0) {
        return String::fromUTF8(result.data(), result.size());
    }
#if !defined(STARFISH_HEADLESS)
    const uint8_t* pixels = nullptr;
    size_t pixelsStride = 0;
    uint32_t bitmapWidth = 0;
    uint32_t bitmapHeight = 0;
    std::vector<uint8_t> blankRow;
    // A 2D bitmap holds premultiplied colors, a WebGL drawing buffer only with
    // premultipliedAlpha (WebGL 1.0, "Premultiplied Alpha, Canvas APIs and
    // texImage2D").
    bool isPremultiplied = true;
    if (m_canvasRenderingContext) {
        m_canvasRenderingContext->flushForReadback();
        CanvasSurface* canvasSurface = m_canvasRenderingContext->surface();
        if (!canvasSurface) {
            return String::fromUTF8(result.data(), result.size());
        }
        bitmapWidth = canvasSurface->bufferWidth();
        bitmapHeight = canvasSurface->bufferHeight();
        pixels = canvasSurface->mapBuffer();
        pixelsStride = canvasSurface->bufferStride();
#if defined(STARFISH_ENABLE_WEBGL)
        if (m_contextMode == CanvasContextModeWebGL ||
            m_contextMode == CanvasContextModeWebGL2) {
            isPremultiplied =
                static_cast<WebGLRenderingContext*>(m_canvasRenderingContext)
                    ->hasPremultipliedDrawingBuffer();
        }
#endif
    } else {
        // Serialize the bitmap the engine would allocate for this element,
        // so an oversized canvas is bounded the same way as one that has a
        // context. Transparent black is all-zero in either pixel order, so
        // one zero row with a stride of 0 stands in for every row.
        CanvasRenderingContext::calculateDimension(
            webView(), bitmapWidth, bitmapHeight, width(), height());
        blankRow.resize(bitmapWidth * 4);
        pixels = blankRow.data();
    }
#if defined(PORT_PIXEL_ORDER_RGBA)
    ImageEncoder::ImageColorSpace colorSpace =
        ImageEncoder::ImageColorSpace::RGBA;
#else
    ImageEncoder::ImageColorSpace colorSpace =
        ImageEncoder::ImageColorSpace::BGRA;
#endif
    // The type is an ASCII case-insensitive MIME type match, and a type the
    // user agent does not support falls back to PNG (HTML, "A serialization
    // of the bitmap as a file"), so a feature test such as
    // toDataURL("image/webp") sees a PNG rather than an empty data: URL.
    std::vector<uint8_t> encoded;
    const char* mimeType = "image/png";
    if (type->equalsIgnoreCase("image/jpeg")) {
        // The quality argument is not applied; the encoder's default is used.
        mimeType = "image/jpeg";
        encoded =
            ImageEncoder::encodeJPEG(pixels, bitmapWidth, bitmapHeight,
                                     pixelsStride, colorSpace, isPremultiplied);
    } else {
        encoded =
            ImageEncoder::encodePNG(pixels, bitmapWidth, bitmapHeight,
                                    pixelsStride, colorSpace, isPremultiplied);
    }
    if (!encoded.empty()) {
        result = std::string("data:") + mimeType + ";base64," +
                 Base64Utils::encodeBase64(encoded);
    }
#endif
    return String::fromUTF8(result.data(), result.size());
}

#ifdef STARFISH_ENABLE_TEST
void HTMLCanvasElement::dump(String* path)
{
    if (m_canvasRenderingContext &&
        m_canvasRenderingContext->isCanvasRenderingContext2D()) {
        m_canvasRenderingContext->asCanvasRenderingContext2D()->dump(path);
    }
}
#endif

} // namespace Starfish

#endif
