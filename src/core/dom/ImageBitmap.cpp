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
#include "core/dom/ExecutionContext.h"
#include "core/modules/canvas/image/NativeImageData.h"
#include "core/dom/ImageBitmap.h"
#include "core/dom/DOMException.h"
#ifdef STARFISH_ENABLE_CANVAS
#include "core/modules/canvas/Canvas.h"
#include "core/modules/canvas/image/BufferedNativeImageData.h"
#endif

namespace Starfish {

ImageBitmap::ImageBitmap(ExecutionContext* executionContext,
                         NativeImageData* nativeImageData)
    : ScriptWrappable(this)
    , m_executionContext(executionContext)
    , m_nativeImageData(nativeImageData)
{
    STARFISH_ASSERT(executionContext != nullptr);
}

ScriptBindingInstance* ImageBitmap::scriptBindingInstance()
{
    return m_executionContext->scriptBindingInstance();
}

uint32_t ImageBitmap::width()
{
    if (isDetached()) {
        return 0;
    }
    return m_nativeImageData->width();
}

uint32_t ImageBitmap::height()
{
    if (isDetached()) {
        return 0;
    }
    return m_nativeImageData->height();
}

void ImageBitmap::close()
{
    setDetached();
    m_nativeImageData = nullptr;
    m_premultipliedImageData = nullptr;
}

#ifdef STARFISH_ENABLE_CANVAS
NativeImageData* ImageBitmap::premultipliedImageData()
{
    if (m_isPremultiplied || !m_nativeImageData) {
        return m_nativeImageData;
    }
    // Kept, so a page that paints the bitmap every frame copies it once; the
    // copy's pixels are malloc'ed, out of the GC's sight.
    if (!m_premultipliedImageData) {
        const size_t width = m_nativeImageData->width();
        const size_t height = m_nativeImageData->height();
        NativeImageData* copy = BufferedNativeImageData::create(width, height);
        STARFISH_ASSERT(copy->stride() == m_nativeImageData->stride());
        memcpy(copy->data(), m_nativeImageData->data(), copy->bufferSize());
        convertImageBufferAsPremultipliedAlphaIfNeeds(copy->data(), width,
                                                      copy->stride(), height);
        m_premultipliedImageData = copy;
    }
    return m_premultipliedImageData;
}
#endif

#ifdef STARFISH_ENABLE_CANVAS
namespace {
    // GC heaps are thread-local. Only pixel bytes cross the agent boundary,
    // never the sender's native image or graphics context.
    class BitmapPixels {
    public:
        explicit BitmapPixels(ImageBitmap* bitmap)
            : m_width(bitmap->width())
            , m_height(bitmap->height())
            , m_premultiplied(bitmap->isPremultiplied())
        {
            auto* image = bitmap->nativeImageData();
            size_t rowBytes = static_cast<size_t>(m_width) * 4;
            m_bytes =
                static_cast<uint8_t*>(GC_MALLOC_ATOMIC(rowBytes * m_height));
            for (size_t row = 0; row < m_height; ++row) {
                memcpy(m_bytes + row * rowBytes,
                       image->data() + row * image->stride(), rowBytes);
            }
        }

        ImageBitmap* restore(ExecutionContext* context) const
        {
            auto image = BufferedNativeImageData::tryCreate(m_width, m_height);
            if (!image) {
                throw new DOMException(context, DOMException::DATA_CLONE_ERR);
            }
            size_t rowBytes = static_cast<size_t>(m_width) * 4;
            for (size_t row = 0; row < m_height; ++row) {
                memcpy(image.value()->data() + row * image.value()->stride(),
                       m_bytes + row * rowBytes, rowBytes);
            }
            auto* bitmap = new ImageBitmap(context, image.value());
            bitmap->setPremultiplied(m_premultiplied);
            return bitmap;
        }

    private:
        uint8_t* m_bytes;
        uint32_t m_width, m_height;
        bool m_premultiplied;
    };

    class SerializedBitmap final : public SerializedPlatformObjectData,
                                   public BitmapPixels {
    public:
        using BitmapPixels::BitmapPixels;
        ScriptWrappable* createDeserializingInstance(
            ExecutionContext* context, DeserializingMap&) const override
        {
            return restore(context);
        }
    };

    class TransferredBitmap final : public TransferedPlatformObjectData,
                                    public BitmapPixels {
    public:
        using BitmapPixels::BitmapPixels;
        ScriptWrappable* createTransferReceivingInstance(
            ExecutionContext* context) const override
        {
            return restore(context);
        }
    };
} // namespace
#endif

SerializedData* ImageBitmap::serialize(SerializingMap&)
{
#ifdef STARFISH_ENABLE_CANVAS
    // HTML forbids sending pixels from a non-origin-clean bitmap.
    if (originCleanFlag() && !isDetached()) {
        return new SerializedBitmap(this);
    }
#endif
    return nullptr;
}

void ImageBitmap::deserialize(SerializedData*, DeserializingMap&) const
{
}

TransferedData* ImageBitmap::transfer()
{
#ifdef STARFISH_ENABLE_CANVAS
    if (originCleanFlag() && !isDetached()) {
        auto* record = new TransferredBitmap(this);
        close();
        return record;
    }
#endif
    return nullptr;
}

void ImageBitmap::transferReceive(TransferedData*)
{
}

} // namespace Starfish
