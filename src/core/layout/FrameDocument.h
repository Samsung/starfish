/*
 * Copyright (c) 2016-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishFrameDocument__
#define __StarfishFrameDocument__

#include "core/layout/FrameBlockBox.h"

namespace Starfish {

class FrameDocument final : public FrameBlockBox {
    friend class FrameBlockBox;

public:
    FrameDocument(Node* node)
        : FrameBlockBox(node, nullptr)
        , m_countingOutdatedFlag(false)
        , m_quoteOutdatedFlag(false)
    {
    }

    virtual const char* name() override
    {
        return "FrameDocument";
    }

    virtual bool isFrameDocument() override
    {
        return true;
    }

    virtual void layout(LayoutContext& ctx,
                        Frame::LayoutWantToResolve resolveWhat) override;
    virtual void paintContent(PaintingContext& ctx) override;
    virtual Frame* hitTest(LayoutUnit x, LayoutUnit y,
                           HitTestStage stage) override;

    virtual LayoutUnit scrollLeft() override
    {
        return m_scrollLeft;
    }

    virtual LayoutUnit scrollTop() override
    {
        return m_scrollTop;
    }

    bool scrollTo(LayoutUnit left, LayoutUnit top);

    // The offset a position: sticky box carries on top of its normal-flow
    // position. Layout re-applies it like a relative offset; it changes only
    // in updateStickyOffsets().
    LayoutLocation stickyOffset(FrameBox* box);
    bool hasStickyBoxes() const
    {
        return !m_stickyBoxes.empty();
    }
    // The size of the scrollport a position: sticky box sticks to.
    LayoutSize stickyScrollportSize(FrameBox* box);
    enum class StickyMove {
        None,
        // Every moved box is composited from a buffer of its own: only where
        // the compositor places those buffers changed.
        Layers,
        Boxes,
    };
    // Recomputes the sticky offsets from the laid out scrollports and their
    // scroll offsets, moving the boxes.
    StickyMove updateStickyOffsets();

    void setCountingOutdatedFlag()
    {
        m_countingOutdatedFlag = true;
    }

    bool popCountingOutdatedFlag()
    {
        bool result = m_countingOutdatedFlag;
        m_countingOutdatedFlag = false;
        return result;
    }

    void setQuoteOutdatedFlag()
    {
        m_quoteOutdatedFlag = true;
    }

    bool popQuoteOutdatedFlag()
    {
        bool result = m_quoteOutdatedFlag;
        m_quoteOutdatedFlag = false;
        return result;
    }

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

protected:
    static inline void fillGCDescriptor(GC_word* desc)
    {
        FrameBlockBox::fillGCDescriptor(desc);
        GC_set_bit(desc, GC_WORD_OFFSET(FrameDocument, m_stickyBoxes));
    }

    // m_frame is the sticky box, or the FrameInline whose line fragments
    // all carry the offset.
    struct StickyBox {
        Frame* m_frame;
        LayoutLocation m_offset;
    };
    GCVector<StickyBox> m_stickyBoxes;
    LayoutUnit m_scrollLeft;
    LayoutUnit m_scrollTop;
    bool m_countingOutdatedFlag;
    bool m_quoteOutdatedFlag;
};
} // namespace Starfish

#endif
