/*
 * Copyright (c) 2019-present Samsung Electronics Co., Ltd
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
#include "WindowOrWorkerGlobalScope.h"
#include "core/dom/ExecutionContext.h"
#include "core/dom/DOMException.h"
#include "core/util/Base64.h"
#include "core/page/WebBase.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "EscargotPublic.h"
#include "core/dom/StructuredSerializeOptions.h"
#include "core/serialize/Serializer.h"

#ifdef STARFISH_ENABLE_CANVAS
#include "core/style/Style.h"
#include "core/modules/canvas/Canvas.h"
#include "core/dom/DOMExceptionOr.h"
#include "core/page/WebView.h"
#include "core/modules/canvas/image/BufferedNativeImageData.h"
#include "core/modules/canvas/image/CompressedNativeImageData.h"
#include "core/dom/canvas/ImageSmoothingQuality.h"
#include "core/dom/canvas/CanvasImageSource.h"
#include "core/dom/canvas/HTMLCanvasElement.h"
#include "core/dom/canvas/OffscreenCanvas.h"
#include "core/modules/canvas/image/ImageDecoder.h"
#include "core/fetch/ResponseData.h"
#include "core/dom/ImageBitmap.h"
#include "core/dom/canvas/ImageData.h"
#include "core/fileapi/Blob.h"
#endif

namespace Starfish {
namespace WindowOrWorkerGlobalScope {

    String* btoa(ExecutionContext* executionContext, String* data)
    {
        // HTML binary strings represent each byte by its own code point.
        // https://html.spec.whatwg.org/multipage/webappapis.html#atob
        std::string bytes(data->length(), '\0');
        for (size_t i = 0; i < bytes.size(); ++i) {
            char32_t ch = data->charAt(i);
            if (ch > 0xff) {
                throw new DOMException(
                    executionContext, DOMException::INVALID_CHARACTER_ERR,
                    "The string contains a character outside the byte range.");
            }
            bytes[i] = static_cast<char>(ch);
        }
        auto encoded = Base64Utils::encodeBase64(bytes);
        return String::createASCIIString(encoded.data(), encoded.size());
    }

    String* atob(ExecutionContext* executionContext, String* data)
    {
        auto bytes = data->toUTF8NonGCString();
        if (!Base64Utils::forgivingBase64Decode(bytes)) {
            throw new DOMException(executionContext,
                                   DOMException::INVALID_CHARACTER_ERR,
                                   "The string is not valid base64.");
        }
        if (std::all_of(bytes.begin(), bytes.end(),
                        [](unsigned char ch) { return ch < 0x80; })) {
            return String::createASCIIString(bytes.data(), bytes.size());
        }
        BMPString chars;
        chars.resize(bytes.size());
        for (size_t i = 0; i < bytes.size(); ++i) {
            chars[i] = static_cast<unsigned char>(bytes[i]);
        }
        return new StringDataBMP(std::move(chars));
    }

    void queueMicrotask(ExecutionContext* executionContext,
                        ScriptObject callback)
    {
        struct Param : public gc {
            ExecutionContext* executionContext;
            ScriptObject callback;
        };

        Param* param = new Param();
        param->executionContext = executionContext;
        param->callback = callback;

        enqueueMicrotask(
            executionContext->scriptBindingInstance(),
            [](void* data) {
                Param* param = (Param*)data;
                callScriptFunction(
                    param->executionContext->scriptBindingInstance(),
                    Escargot::ValueRef::create(param->callback), nullptr, 0,
                    scriptUndefined());
            },
            param);
    }

    ScriptValue structuredClone(ExecutionContext* source,
                                ExecutionContext* destination,
                                ScriptValue value,
                                const StructuredSerializeOptions& options)
    {
        SerializeWithTransferResult serializedRecord;
        DeserializeWithTransferResult deserializedRecord;
        Serializer::serializeWithTransfer(source, value, options.transfer(),
                                          serializedRecord);
        // HTML deserializes into this's relevant realm even when the method
        // itself belongs to another same-origin global.
        serializedRecord.m_deserializer(destination, serializedRecord,
                                        deserializedRecord);
        return deserializedRecord.m_deserialized;
    }

#ifdef STARFISH_ENABLE_CANVAS

    struct ImageBitmapCreateContext {
        ImageBitmapCreateContext(ImageBitmapSource& image,
                                 ImageBitmapOptions& options, int32_t sx,
                                 int32_t sy, int32_t sw, int32_t sh)
            : m_image(image)
            , m_options(options)
            , m_sx(sx)
            , m_sy(sy)
            , m_sw(sw)
            , m_sh(sh)
            , m_hasSrcRect(true)
        {
            if (sw < 0) {
                m_sx = (int64_t)sx + sw;
                m_sw = -(int64_t)sw;
            }
            if (sh < 0) {
                m_sy = (int64_t)sy + sh;
                m_sh = -(int64_t)sh;
            }
        }
        ImageBitmapCreateContext(ImageBitmapSource& image,
                                 ImageBitmapOptions& options)
            : m_image(image)
            , m_options(options)
        {
        }

        ImageBitmapSource& m_image;
        ImageBitmapOptions& m_options;
        int64_t m_sx{ 0 }, m_sy{ 0 }, m_sw{ 0 }, m_sh{ 0 };
        bool m_hasSrcRect{ false };
    };

    static NULLABLE DOMException* isValidResizeValue(
        ExecutionContext* executionContext, ImageBitmapOptions& options)
    {
        DOMException* ret = nullptr;
        if ((options.hasResizeWidth() && options.resizeWidth() == 0) ||
            (options.hasResizeHeight() && options.resizeHeight() == 0)) {
            ret = new DOMException(executionContext,
                                   DOMException::Code::INVALID_STATE_ERR);
        }
        return ret;
    }

    static void resolvePromise(ExecutionContext* executionContext,
                               Promise* promise, ImageBitmap* imageBitmap)
    {
        executionContext->webBase()->messageLoop()->addIdler(
            executionContext->globalScope(),
            [](size_t handle, void* data, void* data1) {
                Promise* promise = (Promise*)data;
                promise->fulfill(((ImageBitmap*)data1)->scriptValue());
            },
            promise, imageBitmap);
    }

    static Promise* rejectPromiseWithDOMException(
        ExecutionContext* executionContext, Promise* promise,
        DOMException::Code code)
    {
        auto domException = new DOMException(executionContext, code);
        promise->reject(domException->scriptValue());
        return promise;
    }

    // sw and sh are at most 2^31 and a resize value below 2^32, so the
    // products fit in 64 bits.
    static void resolveOutputSize(uint64_t sw, uint64_t sh,
                                  ImageBitmapOptions& options,
                                  uint64_t& outputWidth, uint64_t& outputHight)
    {
        // The other dimension of a one-sided resize is "rounded up to the
        // nearest integer".
        if (options.hasResizeWidth()) {
            outputWidth = options.resizeWidth();
        } else if (!options.hasResizeWidth() && options.hasResizeHeight()) {
            outputWidth = (sw * options.resizeHeight() + sh - 1) / sh;
        } else {
            outputWidth = sw;
        }

        if (options.hasResizeHeight()) {
            outputHight = options.resizeHeight();
        } else if (!options.hasResizeHeight() && options.hasResizeWidth()) {
            outputHight = (sh * options.resizeWidth() + sw - 1) / sw;
        } else {
            outputHight = sh;
        }
    }

    static Optional<NativeImageData*>
    cropBitmapDataToSourceRectangleWithFormatting(
        ExecutionContext* executionContext, NativeImageData* srcImage,
        int64_t sx, int64_t sy, int64_t sw, int64_t sh,
        ImageBitmapOptions& options)
    {
        // https://html.spec.whatwg.org/multipage/imagebitmap-and-animations.html#cropped-to-the-source-rectangle-with-formatting
        if (srcImage == nullptr ||
            (!srcImage->width() || !srcImage->height())) {
            return nullptr;
        }

        uint64_t outputWidth, outputHight;
        resolveOutputSize(sw, sh, options, outputWidth, outputHight);

        auto destImage =
            BufferedNativeImageData::tryCreate(outputWidth, outputHight);
        if (!destImage) {
            return nullptr;
        }
        auto* target = destImage.value();
        Canvas* canvas = Canvas::create(target->data(), target->width(),
                                        target->height(), target->stride(), 1);

        canvas->clearColor(Unit::Color(0, 0, 0, 0));
        canvas->setImageSmoothingEnabled(true);
        canvas->setImageSmoothingQuality(options.toImageRenderingValue());

        ImageRenderingValue imageRenderingValue = toImageRenderingValue(
            canvas->imageSmoothingEnabled(), canvas->imageSmoothingQuality());

        if (options.getImageOrientation() == ImageOrientation::FlipY) {
            canvas->translate(0, outputHight);
            canvas->scale(1, -1);
        }
        // TODO : Apply colorSpaceConversion

        // The input sits on a transparent black plane: only the part of the
        // source rectangle over it is drawn, onto the matching part of the
        // output.
        const int64_t left = std::max<int64_t>(sx, 0);
        const int64_t top = std::max<int64_t>(sy, 0);
        const int64_t right =
            std::min<int64_t>(sx + sw, (int64_t)srcImage->width());
        const int64_t bottom =
            std::min<int64_t>(sy + sh, (int64_t)srcImage->height());
        if (left < right && top < bottom) {
            const double scaleX = (double)outputWidth / sw;
            const double scaleY = (double)outputHight / sh;
            double x = (left - sx) * scaleX, w = (right - left) * scaleX;
            double y = (top - sy) * scaleY, h = (bottom - top) * scaleY;
            // A part landing on less than a pixel covers the pixels it
            // touches instead: cairo fails to scale down to a sub-pixel size.
            if (w < 1) {
                const double end = x + w;
                x = floor(x);
                w = std::max(ceil(end), x + 1) - x;
            }
            if (h < 1) {
                const double end = y + h;
                y = floor(y);
                h = std::max(ceil(end), y + 1) - y;
            }
            DrawImageInfo drawImageInfo = {
                1.0, 1.0, BorderImageRepeatValue::StretchValue,
                BorderImageRepeatValue::StretchValue
            };
            canvas->drawImage(
                srcImage, Unit::Rect(left, top, right - left, bottom - top),
                Unit::Rect(x, y, w, h), drawImageInfo, imageRenderingValue);
        }
        canvas->flush();
        delete canvas;

        return destImage.value();
    }

    static NativeImageData* createNativeImageDataWithDecoding(
        const char* buffer, size_t buffer_size,
        uint32_t needsDownScaleImageResourceLargerThan, float devicePixelRatio)
    {
        NativeImageData* result = nullptr;
        ImageDecoder::DecodeResult decodeResult;
        ResponseBody internalBuffer;
        internalBuffer.insert(internalBuffer.begin(), buffer,
                              buffer + buffer_size);
        ImageDecoder id(internalBuffer, needsDownScaleImageResourceLargerThan,
                        devicePixelRatio);
        decodeResult = id.decode();

        if (!decodeResult.m_isSuccessful) {
            return nullptr;
        }

        result = CompressedNativeImageData::create(
            internalBuffer, UTF8StringDataNonGCStd(),
            needsDownScaleImageResourceLargerThan, devicePixelRatio,
            decodeResult.m_buffer, decodeResult.m_width, decodeResult.m_height,
            decodeResult.m_stride);
        return result;
    }

    static NativeImageData* createNativeImageDataWithoutDecoding(
        const char* buffer, size_t buffer_size, size_t width, size_t height,
        size_t stride, uint32_t needsDownScaleImageResourceLargerThan,
        float devicePixelRatio)
    {
        NativeImageData* result = nullptr;
        ResponseBody internalBuffer;
        internalBuffer.insert(internalBuffer.begin(), buffer,
                              buffer + buffer_size);
        result = CompressedNativeImageData::create(
            internalBuffer, UTF8StringDataNonGCStd(),
            needsDownScaleImageResourceLargerThan, devicePixelRatio,
            const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(buffer)),
            width, height, stride);
        return result;
    }

    Promise* createImageBitmapInternal(ExecutionContext* executionContext,
                                       ImageBitmapCreateContext context)
    {
        // https://html.spec.whatwg.org/multipage/imagebitmap-and-animations.html#dom-createimagebitmap
        Promise* promise =
            new Promise(executionContext->scriptBindingInstance());

        if (context.m_hasSrcRect) {
            if (!context.m_sw || !context.m_sh) {
                auto error =
                    scriptRangeError(executionContext->scriptBindingInstance(),
                                     String::fromUTF8("sw or sh is 0."));
                promise->reject(createScriptValue(error));
                return promise;
            }
        }

        auto domException =
            isValidResizeValue(executionContext, context.m_options);
        if (domException != nullptr) {
            promise->reject(domException->scriptValue());
            return promise;
        }

        NativeImageData* srcImage = nullptr;
        std::unique_ptr<NativeImageData> ownedSource;
        bool needsToSetOriginCleanFlag = false;
        bool setOriginCleanFlagValue = false;
        bool srcIsPremultiplied = true;
        uint32_t needsDownScaleImageResourceLargerThan = 0;
        float devicePixelRatio = 1;
        if (executionContext->hasDocument()) {
            auto* view = executionContext->webBase()->asWebView();
            needsDownScaleImageResourceLargerThan =
                view->needsDownScaleImageResourceLargerThan();
            devicePixelRatio = view->screenInfo().devicePixelRatio;
        }
        if (context.m_image
                .isHTMLImageElementOrSVGImageElementOrHTMLVideoElementOrHTMLCanvasElementOrImageBitmapOrOffscreenCanvasValue()) {
            auto canvasImageSource =
                context.m_image
                    .getHTMLImageElementOrSVGImageElementOrHTMLVideoElementOrHTMLCanvasElementOrImageBitmapOrOffscreenCanvasValue();
            // Check the usability of the image argument. If this throws an
            // exception or returns bad, then return p rejected with an
            // "InvalidStateError" DOMException.
            auto usability = CanvasImageSourceUtils::checkUsability(
                executionContext, canvasImageSource);

            if (usability.isDOMException() || !usability.asOtherType()) {
                return rejectPromiseWithDOMException(
                    executionContext, promise,
                    DOMException::Code::INVALID_STATE_ERR);
            }

            needsToSetOriginCleanFlag = true;
            if (canvasImageSource.isImageBitmapValue()) {
                // The bitmap as it is kept, not the copy the 2D canvas paints.
                ImageBitmap* bitmap = canvasImageSource.getImageBitmapValue();
                srcImage = bitmap->nativeImageData();
                srcIsPremultiplied = bitmap->isPremultiplied();
                setOriginCleanFlagValue = bitmap->originCleanFlag();
            } else {
                auto source = CanvasImageSourceUtils::toNativeImageData(
                    executionContext, canvasImageSource);
                srcImage = source.image;
                if (!srcImage &&
                    (canvasImageSource.isHTMLCanvasElementValue() ||
                     canvasImageSource.isOffscreenCanvasValue())) {
                    uint64_t width, height;
                    bool blank;
                    if (canvasImageSource.isHTMLCanvasElementValue()) {
                        auto* canvas =
                            canvasImageSource.getHTMLCanvasElementValue();
                        width = canvas->width();
                        height = canvas->height();
                        blank = !canvas->canvasRenderingContext();
                    } else {
                        auto* canvas =
                            canvasImageSource.getOffscreenCanvasValue();
                        width = canvas->width();
                        height = canvas->height();
                        blank = !canvas->context2D();
                    }
                    if (blank) {
                        if (auto pixels = BufferedNativeImageData::tryCreate(
                                width, height)) {
                            srcImage = pixels.value();
                            memset(srcImage->data(), 0, srcImage->bufferSize());
                            source.isCopy = true;
                        }
                    }
                }
                setOriginCleanFlagValue = source.originClean;
                if (source.isCopy) {
                    // Made for this call; the bitmap keeps its own cropped
                    // copy.
                    ownedSource.reset(srcImage);
                }
            }

        } else if (context.m_image.isBlobValue()) {
            auto blob = context.m_image.getBlobValue();
            // 1. Let imageData be the result of reading image's data. If an
            // error occurs during reading of the object, then reject p with an
            // "InvalidStateError" DOMException and abort these steps.
            if (blob == nullptr || blob->data() == nullptr ||
                blob->size() == 0) {
                return rejectPromiseWithDOMException(
                    executionContext, promise,
                    DOMException::Code::INVALID_STATE_ERR);
            }
            srcImage = createNativeImageDataWithDecoding(
                (const char*)blob->data(), (size_t)blob->size(),
                needsDownScaleImageResourceLargerThan, devicePixelRatio);

            // 3.If imageData is not in a supported image file format (e.g.,
            // it's not an image at all), or if imageData is corrupted in some
            // fatal way such that the image dimensions cannot be obtained
            // (e.g., a vector graphic with no intrinsic size), then reject p
            // with an "InvalidStateError" DOMException and abort these steps.
        } else if (context.m_image.isImageDataValue()) {
            auto imageData = context.m_image.getImageDataValue();
            size_t imagaDataWidth = imageData->width();
            size_t imagaDataHeight = imageData->height();
            size_t stride = imagaDataWidth * 4;
            // 2.If IsDetachedBuffer(buffer) is true, then return p rejected
            // with an "InvalidStateError" DOMException. A shrunk resizable
            // buffer no longer holds every pixel either.
            auto pixels = imageData->data();
            if (!pixels->rawBuffer() ||
                pixels->byteLength() / imagaDataHeight < stride) {
                return rejectPromiseWithDOMException(
                    executionContext, promise,
                    DOMException::Code::INVALID_STATE_ERR);
            }
            srcIsPremultiplied = false;
            uint8_t* srcPtr = pixels->rawBuffer();
            size_t bufferLength = stride * imagaDataHeight;
            uint8_t* dstPtr = (uint8_t*)malloc(bufferLength);
            if (!dstPtr) {
                return rejectPromiseWithDOMException(
                    executionContext, promise,
                    DOMException::Code::INVALID_STATE_ERR);
            }
#if defined(PORT_PIXEL_ORDER_RGBA)
            memcpy(dstPtr, srcPtr, bufferLength);
#else
            {
                for (size_t y = 0; y < imagaDataHeight; y++) {
                    for (size_t x = 0; x < imagaDataWidth; x++) {
                        uint8_t* srcPixel =
                            srcPtr + (y * imagaDataWidth * 4) + (x * 4);
                        uint8_t* dstPixel =
                            dstPtr + (y * imagaDataWidth * 4) + (x * 4);
                        uint8_t r, g, b, a;
                        r = srcPixel[0];
                        g = srcPixel[1];
                        b = srcPixel[2];
                        a = srcPixel[3];
                        dstPixel[2] = r;
                        dstPixel[1] = g;
                        dstPixel[0] = b;
                        dstPixel[3] = a;
                    }
                }
            }
#endif
            srcImage = createNativeImageDataWithoutDecoding(
                (char*)dstPtr, bufferLength, imagaDataWidth, imagaDataHeight,
                stride, needsDownScaleImageResourceLargerThan,
                devicePixelRatio);

        } else {
            STARFISH_UNIMPLEMENTED();
            return rejectPromiseWithDOMException(
                executionContext, promise,
                DOMException::Code::INVALID_STATE_ERR);
        }

        // cairo cannot read a source wider or taller than this.
        if (srcImage == nullptr ||
            srcImage->width() > BufferedNativeImageData::kMaxSide ||
            srcImage->height() > BufferedNativeImageData::kMaxSide) {
            return rejectPromiseWithDOMException(
                executionContext, promise,
                DOMException::Code::INVALID_STATE_ERR);
        }

        Optional<NativeImageData*> destImage;
        if (context.m_hasSrcRect) {
            destImage = cropBitmapDataToSourceRectangleWithFormatting(
                executionContext, srcImage, context.m_sx, context.m_sy,
                context.m_sw, context.m_sh, context.m_options);
        } else {
            destImage = cropBitmapDataToSourceRectangleWithFormatting(
                executionContext, srcImage, 0, 0, srcImage->width(),
                srcImage->height(), context.m_options);
        }

        if (!destImage) {
            return rejectPromiseWithDOMException(
                executionContext, promise,
                DOMException::Code::INVALID_STATE_ERR);
        }

        // HTML "cropped to the source rectangle with formatting"; "default"
        // keeps this engine's premultiplied form.
        // shortcut: a resized straight-alpha source is filtered as if
        // premultiplied; premultiply srcImage first if a test resizes one.
        const bool premultiplied =
            context.m_options.getPremultiplyAlpha() != PremultiplyAlpha::None;
        if (premultiplied && !srcIsPremultiplied) {
            convertImageBufferAsPremultipliedAlphaIfNeeds(
                destImage->data(), destImage->width(), destImage->stride(),
                destImage->height());
        } else if (!premultiplied && srcIsPremultiplied) {
            convertImageBufferAsUnmultipliedAlphaIfNeeds(
                destImage->data(), destImage->width(), destImage->stride(),
                destImage->height());
        }

        ImageBitmap* imageBitmap =
            new ImageBitmap(executionContext, destImage.value());
        imageBitmap->setPremultiplied(premultiplied);

        if (needsToSetOriginCleanFlag) {
            imageBitmap->setOriginCleanFlag(setOriginCleanFlagValue);
        }
        resolvePromise(executionContext, promise, imageBitmap);
        return promise;
    }

    Promise* createImageBitmap(ExecutionContext* executionContext,
                               ImageBitmapSource& image,
                               ImageBitmapOptions& options)
    {
        ImageBitmapCreateContext context(image, options);
        return createImageBitmapInternal(executionContext, context);
    }

    Promise* createImageBitmap(ExecutionContext* executionContext,
                               ImageBitmapSource& image, int32_t sx, int32_t sy,
                               int32_t sw, int32_t sh,
                               ImageBitmapOptions& options)
    {
        ImageBitmapCreateContext context(image, options, sx, sy, sw, sh);
        return createImageBitmapInternal(executionContext, context);
    }

#endif
} // namespace WindowOrWorkerGlobalScope
} // namespace Starfish
