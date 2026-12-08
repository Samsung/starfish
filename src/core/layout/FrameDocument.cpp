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

#include "StarfishConfig.h"
#include "Starfish.h"
#include "core/dom/Document.h"
#include "core/dom/HTMLElement.h"
#include "core/dom/HTMLHtmlElement.h"
#include "core/layout/FrameDocument.h"
#include "core/layout/StackingContext.h"
#include "core/modules/canvas/Canvas.h"
#include "core/page/Window.h"

namespace Starfish {

void* FrameDocument::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(FrameDocument));
    bool& typeInited = GCDescriptorCache<FrameDocument>::inited;
    GC_descr& descr = GCDescriptorCache<FrameDocument>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(FrameDocument)] = { 0 };
        FrameDocument::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(FrameDocument));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

void FrameDocument::layout(LayoutContext& ctx,
                           Frame::LayoutWantToResolve resolveWhat)
{
    int w = node()->asDocument()->window()->innerWidth();
    int h = node()->asDocument()->window()->innerHeight();
    int ow = 0, oh = 0;
    if (style()->width().isFixed()) {
        ow = style()->width().fixed();
    }
    if (style()->height().isFixed()) {
        oh = style()->height().fixed();
    }

    style()->setWidth(Length(Length::Fixed, w));
    style()->setHeight(Length(Length::Fixed, h));

    if (firstChild()) {
        STARFISH_ASSERT(firstChild() == lastChild());
        STARFISH_ASSERT(firstChild()->isRootElement());

        style()->setDirection(firstChild()->style()->direction());
        if (ow != w) {
            ctx.markViewportWidthDamaged();
        }
        if (oh != h) {
            ctx.markViewportHeightDamaged();
            // Viewport height changed (e.g. an iframe resize propagating a new
            // window inner height). Force the root element to fully relayout so
            // its and its descendants' viewport-relative sizes recompute; the
            // incremental-layout skip would otherwise keep a stale size when
            // the root/children have auto or flex-resolved heights.
            firstChild()->markNeedsLayout();
        }
        FrameBlockBox::layout(ctx, Frame::LayoutWantToResolve::ResolveAll);
    }
}

bool FrameDocument::scrollTo(LayoutUnit left, LayoutUnit top)
{
    bool isEffective = false;
    if (left > (scrollWidth() - width())) {
        left = scrollWidth() - width();
    }

    if (left < 0) {
        left = 0;
    }

    if (m_scrollLeft != left) {
        isEffective = true;
    }
    m_scrollLeft = left;

    if (top > (scrollHeight() - height())) {
        top = scrollHeight() - height();
    }

    if (top < 0) {
        top = 0;
    }

    if (m_scrollTop != top) {
        isEffective = true;
    }
    m_scrollTop = top;

    return isEffective;
}

LayoutLocation FrameDocument::stickyOffset(FrameBox* box)
{
    for (const StickyBox& sticky : m_stickyBoxes) {
        if (sticky.m_box == box) {
            return sticky.m_offset;
        }
    }
    m_stickyBoxes.push_back(StickyBox{ box, LayoutLocation() });
    return LayoutLocation();
}

static bool isScrollContainer(Frame* f, Document* document)
{
    if (!f->isFrameBlockBox() || (f->appliedOverflowX() == VisibleOverflow &&
                                  f->appliedOverflowY() == VisibleOverflow)) {
        return false;
    }
    // css-overflow-3 #overflow-propagation: under a root with visible
    // overflow, the body's overflow is the viewport's.
    if (f->node() && f->node() == document->body()) {
        ComputedStyle* root = document->rootElement()->style();
        return root->overflowX() != VisibleOverflow ||
               root->overflowY() != VisibleOverflow;
    }
    return true;
}

// The scrollport of the nearest scroll container, or of the viewport
// (css-position-3 #stickypos-insets), in the space of the returned box.
static FrameBox* stickyScrollport(FrameDocument* fd, FrameBox* box,
                                  LayoutRect& scrollport)
{
    Document* document = fd->node()->asDocument();
    for (Frame* f = box->layoutParent(); f != fd;) {
        if (f->style() && f->style()->position() == FixedPositionValue) {
            // A fixed subtree is laid out in viewport space, which the
            // viewport scroll does not move.
            scrollport = LayoutRect(0, 0, fd->width(), fd->height());
            return fd;
        }
        if (isScrollContainer(f, document)) {
            FrameBlockBox* scroller = f->asFrameBlockBox();
            scrollport =
                LayoutRect(scroller->borderLeft() + scroller->scrollLeft(),
                           scroller->borderTop() + scroller->scrollTop(),
                           scroller->width() - scroller->borderWidth(),
                           scroller->height() - scroller->borderHeight());
            return scroller;
        }
        // An absolutely positioned box does not scroll with the scroll
        // containers between it and its containing block.
        f = f->isAbsolutePositioned() ? containingBlock(f) : f->layoutParent();
    }
    scrollport = LayoutRect(fd->scrollLeft(), fd->scrollTop(), fd->width(),
                            fd->height());
    return fd;
}

// One axis of css-position-3 #stickypos-insets: shifts the box edges
// [start, end] inside the scrollport less the insets, while the margin box
// stays within [cbStart, cbEnd]. The start inset wins when both apply.
// shortcut: the start side also wins in RTL, where the right inset should.
static LayoutUnit stickyShift(FrameBox* box, LayoutUnit start, LayoutUnit end,
                              const Length& startInset, const Length& endInset,
                              LayoutUnit portStart, LayoutUnit portSize,
                              LayoutUnit cbStart, LayoutUnit cbEnd)
{
    LayoutUnit shift;
    if (!endInset.isAuto()) {
        LayoutUnit limit = portStart + portSize -
                           LayoutUnit(endInset.specifiedValue(portSize, box));
        if (end > limit) {
            shift =
                -std::min(end - limit, std::max(LayoutUnit(), start - cbStart));
        }
    }
    if (!startInset.isAuto()) {
        LayoutUnit limit =
            portStart + LayoutUnit(startInset.specifiedValue(portSize, box));
        if (start + shift < limit) {
            shift += std::min(limit - (start + shift),
                              std::max(LayoutUnit(), cbEnd - (end + shift)));
        }
    }
    return shift;
}

static LayoutLocation computeStickyOffset(FrameDocument* fd, FrameBox* box,
                                          LayoutLocation applied)
{
    LayoutRect port;
    FrameBox* origin = stickyScrollport(fd, box, port);
    LayoutLocation at = box->absolutePoint(origin);
    LayoutUnit left = at.x() - applied.x();
    LayoutUnit top = at.y() - applied.y();

    // The containing block's content box; a scroll container's spans its
    // scrollable overflow.
    FrameBlockBox* cb = containingFrameBlockBox(box);
    LayoutLocation cbAt =
        cb == origin ? LayoutLocation() : cb->absolutePoint(origin);
    LayoutUnit cbLeft = cbAt.x() + cb->borderLeft() + cb->paddingLeft();
    LayoutUnit cbTop = cbAt.y() + cb->borderTop() + cb->paddingTop();
    LayoutUnit cbWidth = cb->contentWidth();
    LayoutUnit cbHeight = cb->contentHeight();
    if (cb == origin) {
        cbWidth = std::max(cbWidth, cb->scrollWidth() - cb->paddingWidth());
        cbHeight = std::max(cbHeight, cb->scrollHeight() - cb->paddingHeight());
    }

    LengthData insets = box->style()->offset();
    return LayoutLocation(stickyShift(box, left, left + box->width(),
                                      insets.left(), insets.right(), port.x(),
                                      port.width(), cbLeft + box->marginLeft(),
                                      cbLeft + cbWidth - box->marginRight()),
                          stickyShift(box, top, top + box->height(),
                                      insets.top(), insets.bottom(), port.y(),
                                      port.height(), cbTop + box->marginTop(),
                                      cbTop + cbHeight - box->marginBottom()));
}

static size_t frameDepth(Frame* f)
{
    size_t depth = 0;
    for (; f; f = f->layoutParent()) {
        depth++;
    }
    return depth;
}

bool FrameDocument::updateStickyOffsets()
{
    // Drop the boxes a frame tree rebuild or a style change left behind.
    for (size_t i = m_stickyBoxes.size(); i-- > 0;) {
        FrameBox* box = m_stickyBoxes[i].m_box;
        if (!box->node() || !box->node()->isInDocumentScope() ||
            box->node()->frame() != box ||
            box->style()->position() != StickyPositionValue) {
            m_stickyBoxes.erase(i);
        }
    }

    // Ancestors first: a nested sticky box sticks from where its sticky
    // ancestors ended up.
    std::sort(m_stickyBoxes.begin(), m_stickyBoxes.end(),
              [](const StickyBox& a, const StickyBox& b) {
                  return frameDepth(a.m_box) < frameDepth(b.m_box);
              });

    bool moved = false;
    for (StickyBox& sticky : m_stickyBoxes) {
        LayoutLocation offset =
            computeStickyOffset(this, sticky.m_box, sticky.m_offset);
        if (offset != sticky.m_offset) {
            sticky.m_box->moveX(offset.x() - sticky.m_offset.x());
            sticky.m_box->moveY(offset.y() - sticky.m_offset.y());
            sticky.m_box->invalidateAncestorsScrollExtentOfContent();
            sticky.m_offset = offset;
            moved = true;
        }
    }
    return moved;
}

void FrameDocument::paintContent(PaintingContext& ctx)
{
    STARFISH_ASSERT(ctx.m_paintingStage == PaintingStageEnd);
    STARFISH_ASSERT(firstChild() == lastChild());
    if (!firstChild()) {
        return;
    }
}

Frame* FrameDocument::hitTest(LayoutUnit x, LayoutUnit y, HitTestStage stage)
{
    STARFISH_ASSERT(stage == HitTestStageEnd);
    STARFISH_ASSERT(firstChild() == lastChild());
    if (!firstChild() || !firstChild()->asFrameBox()->stackingContext()) {
        return nullptr;
    }

    Frame* result =
        firstChild()->asFrameBox()->stackingContext()->hitTestStackingContext(
            x, y, node()->asDocument()->browsingContext());
    if (result) {
        return result;
    }
    return this;
}
} // namespace Starfish
