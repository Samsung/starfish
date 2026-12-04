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
#include "core/dom/Node.h"
#include "core/dom/HTMLImageElement.h"
#include "core/dom/HTMLInputElement.h"
#include "core/page/WebView.h"
#include "core/layout/FrameReplacedImage.h"
#include "core/layout/svg/FrameSVGSVGBox.h"
#include "core/modules/canvas/Canvas.h"
#include "core/modules/canvas/image/NativeImageData.h"
#include "core/modules/canvas/image/CompressedNativeImageData.h"
#include "core/modules/canvas/image/AnimatedGIFNativeImageData.h"
#include "core/modules/canvas/image/SVGNativeImageData.h"

#include "platform/loader/ResourceLoader.h"

namespace Starfish {
Optional<NativeImageData*> FrameReplacedImage::imageData()
{
    if (node()->isHTMLImageElement()) {
        return node()->asHTMLImageElement()->imageData();
    }
    auto resource = node()->asHTMLInputElement()->imageButtonResource();
    return resource ? resource.value()->imageData() : nullptr;
}

void FrameReplacedImage::paintReplaced(Canvas* canvas)
{
    STARFISH_ASSERT(canvas != nullptr);

    FrameReplaced::paintReplaced(canvas);

    if (canvas->canRejectPainting(LayoutRect(0, 0, width(), height()))) {
        return;
    }

    auto id = imageData();

    if (id) {
        if (id->isCompressedNativeImageData() &&
            id->asCompressedNativeImageData()->hasCompressedData()) {
            node()->webView()->putURLIntoActiveImageURLsInRenderingSet(
                id->asCompressedNativeImageData()->compressedImageURL());
        }
    } else if (node()->isHTMLImageElement() &&
               node()->asHTMLImageElement()->imageResource()) {
        node()->webView()->putURLIntoActiveImageURLsInRenderingSet(
            node()
                ->asHTMLImageElement()
                ->imageResource()
                ->url()
                ->urlString()
                ->toUTF8NonGCString());
    }

    if (id) {
        if (id->width() < ExtraSmallNativeImageSize &&
            id->height() < ExtraSmallNativeImageSize && id->isEmptyImage()) {
            return;
        }

        auto svgAlign = id->preserveAspectRatioAlign();
        if (svgAlign == NativeImageData::None) {
            Unit::Rect frameRect = Unit::Rect(
                borderLeft() + paddingLeft(), borderTop() + paddingTop(),
                width() - borderWidth() - paddingWidth(),
                height() - borderHeight() - paddingHeight());
            frameRect = canvas->snapRectToDevicePixels(frameRect);

            if (style()->hasObjectSizing()) {
                canvas->save();
                canvas->clip(frameRect);
                LayoutRect imgRect =
                    computeObjectFit(id->width(), id->height());
                canvas->drawImage(id.value(),
                                  canvas->snapRectToDevicePixels(Unit::Rect(
                                      imgRect.x(), imgRect.y(), imgRect.width(),
                                      imgRect.height())),
                                  style()->imageRendering());
                canvas->restore();
            } else {
                canvas->drawImage(id.value(), frameRect,
                                  style()->imageRendering());
            }
        } else {
            canvas->translate(borderLeft() + paddingLeft(),
                              borderTop() + paddingTop());

            LayoutUnit containerWidth =
                width() - borderWidth() - paddingWidth();
            LayoutUnit containerHeight =
                height() - borderHeight() - paddingHeight();

            if (containerWidth == LayoutUnit(0) ||
                containerHeight == LayoutUnit(0)) {
                return;
            }

            LayoutUnit imageDstWidth;
            LayoutUnit imageDstHeight;

            if (id->isSVGNativeImageData()) {
                imageDstWidth = containerWidth;
                imageDstHeight = containerHeight;
            } else {
                if (containerWidth / containerHeight >
                    (float)id->width() / (float)id->height()) {
                    imageDstWidth = containerHeight * (float)id->width() /
                                    (float)id->height();
                    imageDstHeight = containerHeight;
                } else {
                    imageDstWidth = containerWidth;
                    imageDstHeight = containerWidth * (float)id->height() /
                                     (float)id->width();
                }
            }

            LayoutUnit remainX = containerWidth - imageDstWidth;
            LayoutUnit remainY = containerHeight - imageDstHeight;

            LayoutUnit x, y;

            if (svgAlign == NativeImageData::xMinYMin) {
            } else if (svgAlign == NativeImageData::xMidYMin) {
                x = remainX / 2;
            } else if (svgAlign == NativeImageData::xMaxYMin) {
                x = remainX;
            } else if (svgAlign == NativeImageData::xMinYMid) {
                y = remainY / 2;
            } else if (svgAlign == NativeImageData::xMidYMid) {
                x = remainX / 2;
                y = remainY / 2;
            } else if (svgAlign == NativeImageData::xMaxYMid) {
                x = remainX;
                y = remainY / 2;
            } else if (svgAlign == NativeImageData::xMinYMax) {
                y = remainY;
            } else if (svgAlign == NativeImageData::xMidYMax) {
                x = remainX / 2;
                y = remainY;
            } else if (svgAlign == NativeImageData::xMaxYMax) {
                x = remainX;
                y = remainY;
            }

            Unit::Rect frameRect =
                Unit::Rect(x, y, imageDstWidth, imageDstHeight);
            frameRect = canvas->snapRectToDevicePixels(frameRect);
            if (style()->hasObjectSizing()) {
                canvas->save();
                canvas->clip(frameRect);
                LayoutRect imgRect =
                    computeObjectFit(id->width(), id->height());
                canvas->drawImage(id.value(),
                                  canvas->snapRectToDevicePixels(Unit::Rect(
                                      imgRect.x(), imgRect.y(), imgRect.width(),
                                      imgRect.height())),
                                  style()->imageRendering());
                canvas->restore();
            } else {
                canvas->drawImage(id.value(), frameRect,
                                  style()->imageRendering());
            }
        }
    }
}

IntrinsicSize FrameReplacedImage::intrinsicSize()
{
    IntrinsicSize result;
    auto id = imageData();
    if (id) {
        if (id->isSVGNativeImageData()) {
            auto* svg = id->asSVGNativeImageData()->frameSVGSVGBox();
            return svg->intrinsicSize();
        }
        result.m_hasAspectRatio = true;
        result.m_isContentExists = true;
        result.m_intrinsicContentSize = LayoutSize(id->width(), id->height());
    } else {
        result.m_hasAspectRatio = false;
        result.m_isContentExists = false;
        result.m_intrinsicContentSize = LayoutSize(15, 15);
    }
    return result;
}
} // namespace Starfish
