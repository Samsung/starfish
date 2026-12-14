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
#include "core/dom/canvas/HTMLCanvasElement.h"
#include "core/dom/canvas/CanvasRenderingContext.h"
#include "core/dom/ExecutionContext.h"
#include "core/dom/Document.h"
#include "core/modules/canvas/Compositor.h"

#include <cmath>

namespace Starfish {

ScriptBindingInstance* CanvasRenderingContext::scriptBindingInstance()
{
    return executionContext()->scriptBindingInstance();
}

void CanvasRenderingContext::calculateDimension(uint32_t& outWidth,
                                                uint32_t& outHeight,
                                                const uint32_t elementWidth,
                                                const uint32_t elementHeight)
{
    auto* context = executionContext();
    const uint32_t maxTextureSize =
        context->hasDocument()
            ? Compositor::maximumTextureSize(context->document()->webView())
            : Compositor::maximumTextureSize(
                  context->starfish()->rendererType());
    calculateDimension(maxTextureSize, outWidth, outHeight, elementWidth,
                       elementHeight);
}

void CanvasRenderingContext::calculateDimension(WebView* view,
                                                uint32_t& outWidth,
                                                uint32_t& outHeight,
                                                const uint32_t elementWidth,
                                                const uint32_t elementHeight)
{
    calculateDimension(Compositor::maximumTextureSize(view), outWidth,
                       outHeight, elementWidth, elementHeight);
}

void CanvasRenderingContext::calculateDimension(uint32_t maxTextureSize,
                                                uint32_t& outWidth,
                                                uint32_t& outHeight,
                                                const uint32_t elementWidth,
                                                const uint32_t elementHeight)
{
    uint64_t width = elementWidth;
    uint64_t height = elementHeight;

    if (elementWidth == 0 || isInfOrNan(elementWidth)) {
        width = 1;
    }

    if (elementHeight == 0 || isInfOrNan(elementHeight)) {
        height = 1;
    }

    width = std::min<uint64_t>(width, maxTextureSize);
    height = std::min<uint64_t>(height, maxTextureSize);

    // HTML sets no bitmap size limit, but every pixel costs 4 bytes, so bound
    // the area as well, keeping the aspect ratio; like the texture limit
    // above, the smaller bitmap is then scaled onto the canvas.
    // shortcut: the 8K panel budget of kMaxGIFScreenPixels, in canvas pixels
    // rather than the device-pixel-ratio pixels a surface allocates: draws
    // are not scaled into a reduced bitmap, so a bound that tightens with
    // the ratio would cut off canvases up to 8K. Count those once they are.
    const double maxArea = 7680.0 * 4320;
    const double area = static_cast<double>(width) * height;
    if (area > maxArea) {
        double scale = std::sqrt(maxArea / area);
        width = std::max<uint64_t>(1, width * scale);
        height = std::max<uint64_t>(1, height * scale);
    }

    STARFISH_ASSERT(width != 0);
    STARFISH_ASSERT(height != 0);

    outWidth = width;
    outHeight = height;
}

} // namespace Starfish

#endif
