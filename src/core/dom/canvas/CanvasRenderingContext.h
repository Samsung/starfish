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

#ifndef __StarfishCanvasRenderingContext__
#define __StarfishCanvasRenderingContext__

#ifdef STARFISH_ENABLE_CANVAS

#include "binding/ScriptWrappable.h"

namespace Starfish {
class CanvasSurface;
class CanvasRenderingContext : public ScriptWrappable {
public:
    CanvasRenderingContext(ExecutionContext* ownerExecutionContext)
        : ScriptWrappable(this)
        , m_executionContext(ownerExecutionContext)
        , m_originCleanFlag(false)
    {
    }

    virtual ~CanvasRenderingContext()
    {
    }

    bool originCleanFlag()
    {
        return m_originCleanFlag;
    }

    void setOriginCleanFlag(bool value)
    {
        m_originCleanFlag = value;
    }

    ExecutionContext* executionContext()
    {
        return m_executionContext;
    }

    virtual ScriptBindingInstance* scriptBindingInstance();
    virtual void initialize() = 0;
    // The size of the bitmap the engine keeps for a canvas element of the
    // given size, bounded by what the compositor can hold.
    static void calculateDimension(WebView* view, uint32_t& outWidth,
                                   uint32_t& outHeight,
                                   const uint32_t elementWidth,
                                   const uint32_t elementHeight);

    virtual CanvasSurface* surface() = 0;
    virtual void flushForReadback() = 0;
    virtual void flushForCompositing()
    {
        flushForReadback();
    }
    virtual void onResize() = 0;

protected:
    static inline void fillGCDescriptor(GC_word* desc)
    {
        GC_set_bit(desc, GC_WORD_OFFSET(CanvasRenderingContext,
                                        m_object)); // ScriptWrappable
        GC_set_bit(desc,
                   GC_WORD_OFFSET(CanvasRenderingContext, m_executionContext));
    }

    void calculateDimension(uint32_t& outWidth, uint32_t& outHeight,
                            const uint32_t elementWidth,
                            const uint32_t elementHeight);
    static void calculateDimension(uint32_t maxTextureSize, uint32_t& outWidth,
                                   uint32_t& outHeight,
                                   const uint32_t elementWidth,
                                   const uint32_t elementHeight);

    ExecutionContext* m_executionContext;
    bool m_originCleanFlag;
};
} // namespace Starfish

#endif
#endif
