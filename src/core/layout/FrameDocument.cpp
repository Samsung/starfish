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
    // Line fragments come and go with every line layout; their inline stays.
    Frame* frame = box;
    if (box->isInlineNonReplacedBox()) {
        frame = box->asInlineNonReplacedBox()->origin();
    }
    for (const StickyBox& sticky : m_stickyBoxes) {
        if (sticky.m_frame == frame) {
            return sticky.m_offset;
        }
    }
    m_stickyBoxes.push_back(StickyBox{ frame, LayoutLocation() });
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

LayoutSize FrameDocument::stickyScrollportSize(FrameBox* box)
{
    LayoutRect scrollport;
    stickyScrollport(this, box, scrollport);
    return scrollport.size();
}

// One axis of css-position-3 #stickypos-insets: shifts the box edges
// [start, end] (left/top to right/bottom) inside the scrollport less the
// insets, while the margin box stays within [cbStart, cbEnd]. When both
// insets apply, the one on the containing block's start side wins: the start
// one unless the axis runs right to left (startWins false). The winner is
// applied last.
static LayoutUnit stickyShift(FrameBox* box, LayoutUnit start, LayoutUnit end,
                              const Length& startInset, const Length& endInset,
                              LayoutUnit portStart, LayoutUnit portSize,
                              LayoutUnit cbStart, LayoutUnit cbEnd,
                              bool startWins)
{
    LayoutUnit shift;
    auto applyStart = [&]() {
        if (startInset.isAuto()) {
            return;
        }
        LayoutUnit limit =
            portStart + LayoutUnit(startInset.specifiedValue(portSize, box));
        if (start + shift < limit) {
            shift += std::min(limit - (start + shift),
                              std::max(LayoutUnit(), cbEnd - (end + shift)));
        }
    };
    auto applyEnd = [&]() {
        if (endInset.isAuto()) {
            return;
        }
        LayoutUnit limit = portStart + portSize -
                           LayoutUnit(endInset.specifiedValue(portSize, box));
        if (end + shift > limit) {
            shift -= std::min(end + shift - limit,
                              std::max(LayoutUnit(), start + shift - cbStart));
        }
    };
    if (startWins) {
        applyEnd();
        applyStart();
    } else {
        applyStart();
        applyEnd();
    }
    return shift;
}

// boxes holds the sticky box, or every line fragment of a sticky inline,
// which shift together by the offset of their union.
static LayoutLocation computeStickyOffset(FrameDocument* fd,
                                          const GCVector<FrameBox*>& boxes,
                                          LayoutLocation applied)
{
    FrameBox* box = boxes[0];
    LayoutRect port;
    FrameBox* origin = stickyScrollport(fd, box, port);
    LayoutUnit left, top, right, bottom;
    for (size_t i = 0; i < boxes.size(); i++) {
        LayoutLocation at = boxes[i]->absolutePoint(origin);
        LayoutUnit x = at.x() - applied.x();
        LayoutUnit y = at.y() - applied.y();
        if (!i || x < left) {
            left = x;
        }
        if (!i || y < top) {
            top = y;
        }
        if (!i || x + boxes[i]->width() > right) {
            right = x + boxes[i]->width();
        }
        if (!i || y + boxes[i]->height() > bottom) {
            bottom = y + boxes[i]->height();
        }
    }
    // Margins push only block-level boxes off their containing block edges.
    bool hasMargins = !box->isInlineNonReplacedBox();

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

    LayoutUnit cbRight = cbLeft + cbWidth;
    LayoutUnit cbBottom = cbTop + cbHeight;
    if (hasMargins) {
        cbLeft += box->marginLeft();
        cbTop += box->marginTop();
        cbRight -= box->marginRight();
        cbBottom -= box->marginBottom();
    }

    LengthData insets = box->style()->offset();
    return LayoutLocation(
        stickyShift(box, left, right, insets.left(), insets.right(), port.x(),
                    port.width(), cbLeft, cbRight,
                    cb->style()->direction() ==
                        DirectionValue::LtrDirectionValue),
        stickyShift(box, top, bottom, insets.top(), insets.bottom(), port.y(),
                    port.height(), cbTop, cbBottom, true));
}

// The absolute boxes under f whose containing block is the inline that owns
// fragments and that are not laid out inside those fragments: they are placed
// against the fragments, so they must shift with them.
static void collectAbsoluteBoxesOutsideFragments(
    Frame* f, const GCVector<FrameBox*>& fragments, GCVector<FrameBox*>& out)
{
    for (Frame* child = f->firstChild(); child; child = child->next()) {
        if (child->isAbsolutePositioned() && child->isFrameBox()) {
            bool inside = false;
            for (Frame* p = child->layoutParent(); p && !inside;
                 p = p->layoutParent()) {
                inside = std::find(fragments.begin(), fragments.end(), p) !=
                         fragments.end();
            }
            if (!inside) {
                out.push_back(child->asFrameBox());
            }
        } else if (!child->isPositioned()) {
            collectAbsoluteBoxesOutsideFragments(child, fragments, out);
        }
    }
}

static size_t frameDepth(Frame* f)
{
    size_t depth = 0;
    for (; f; f = f->layoutParent()) {
        depth++;
    }
    return depth;
}

FrameDocument::StickyMove FrameDocument::updateStickyOffsets()
{
    // Drop the boxes a frame tree rebuild or a style change left behind.
    for (size_t i = m_stickyBoxes.size(); i-- > 0;) {
        Frame* frame = m_stickyBoxes[i].m_frame;
        if (!frame->node() || !frame->node()->isInDocumentScope() ||
            frame->node()->frame() != frame ||
            frame->style()->position() != StickyPositionValue) {
            m_stickyBoxes.erase(i);
        }
    }

    // Ancestors first: a nested sticky box sticks from where its sticky
    // ancestors ended up.
    std::sort(m_stickyBoxes.begin(), m_stickyBoxes.end(),
              [](const StickyBox& a, const StickyBox& b) {
                  return frameDepth(a.m_frame) < frameDepth(b.m_frame);
              });

    bool moved = false;
    bool onlyLayers = true;
    GCVector<FrameBox*> boxes;
    for (StickyBox& sticky : m_stickyBoxes) {
        boxes.clear();
        if (sticky.m_frame->isFrameInline()) {
            Frame* inlineFrame = sticky.m_frame;
            if (Frame* container = inlineFrame->nearestAncestorFrameBox()) {
                container->asFrameBox()->iterateChildFrameBox(
                    [&](FrameBox* box) {
                        if (box->isInlineNonReplacedBox() &&
                            box->asInlineNonReplacedBox()->origin() ==
                                inlineFrame) {
                            boxes.push_back(box);
                        }
                    });
            }
            if (boxes.empty()) {
                continue;
            }
        } else {
            boxes.push_back(sticky.m_frame->asFrameBox());
        }

        LayoutLocation offset =
            computeStickyOffset(this, boxes, sticky.m_offset);
        if (offset == sticky.m_offset) {
            continue;
        }
        if (sticky.m_frame->isFrameInline()) {
            GCVector<FrameBox*> absolutes;
            collectAbsoluteBoxesOutsideFragments(sticky.m_frame, boxes,
                                                 absolutes);
            boxes.insert(boxes.end(), absolutes.begin(), absolutes.end());
        }
        for (FrameBox* box : boxes) {
            box->moveX(offset.x() - sticky.m_offset.x());
            box->moveY(offset.y() - sticky.m_offset.y());
            StackingContext* sc = box->stackingContext();
            if (sc) {
                sc->markScreenExtentDirty();
            }
            onlyLayers &= sc && sc->needsGraphicsBuffer();
        }
        // Line fragments are not in the frame tree; their inline is.
        sticky.m_frame->invalidateAncestorsScrollExtentOfContent();
        sticky.m_offset = offset;
        moved = true;
    }
    if (!moved) {
        return StickyMove::None;
    }
    return onlyLayers ? StickyMove::Layers : StickyMove::Boxes;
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
