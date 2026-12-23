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

#ifndef __StarfishComputeOverflow__
#define __StarfishComputeOverflow__

#include "core/layout/FrameBox.h"
#include "core/modules/canvas/Canvas.h"
#include "core/layout/FrameBlockBox.h"
#include "core/layout/FrameDocument.h"
#include "core/layout/FrameReplaced.h"
#include "core/layout/StackingContext.h"
#include "core/page/BrowsingContext.h"
#include "core/dom/Document.h"
#include "core/dom/HTMLIFrameElement.h"

namespace Starfish {

// Walks up from a box and tells which ancestors clip it with their overflow and
// move it with their scroll offset. An out-of-flow box skips the ones below its
// containing block, which the walk follows from there on.
struct OverflowStatus {
    // The box the walk follows, if it is out of flow.
    Frame* m_outOfFlowBox;
    // Whether the scroll offset of the last ancestor applies.
    bool m_canScroll;

    explicit OverflowStatus(Frame* box)
        : m_canScroll(false)
    {
        follow(box);
    }

    // Steps to the next ancestor, or to the box itself in the first step, and
    // returns whether its overflow applies.
    bool canApplyOverflow(Frame* ancestor, bool considerIFrame = true)
    {
        m_canScroll = false;
        if (!ancestor) {
            return false;
        }

        if (!ancestor->style()) {
            STARFISH_ASSERT(ancestor->isLineBox());
            return false;
        }

        if (m_outOfFlowBox &&
            !ancestor->canBeContainingBlockOfAbsolutePositionedBox(
                m_outOfFlowBox)) {
            return false;
        }

        // The viewport does not scroll the fixed boxes it contains.
        m_canScroll =
            !(ancestor->isFrameDocument() && followsFixedPositionedBox());
        follow(ancestor);

        return ancestor->shouldApplyOverflow() ||
               (considerIFrame && ancestor->isFrameReplaced() &&
                ancestor->asFrameReplaced()->isFrameReplacedIFrame());
    }

    bool followsFixedPositionedBox() const
    {
        return m_outOfFlowBox &&
               m_outOfFlowBox->style()->position() == FixedPositionValue;
    }

private:
    void follow(Frame* box)
    {
        m_outOfFlowBox =
            box->isAbsolutePositioned() && !isContainedByInline(box) ? box
                                                                     : nullptr;
    }

    // Such a box moves with the line its containing block is on. The walk may
    // not meet that inline box: a block-level box is put in the line box.
    static bool isContainedByInline(Frame* box)
    {
        for (Frame* f = box->parent(); f && f->isFrameInline();
             f = f->parent()) {
            if (f->canBeContainingBlockOfAbsolutePositionedBox(box)) {
                return true;
            }
        }
        return false;
    }
};

class JustCheckOveflow {
public:
    void restore()
    {
    }
    void endOpacityLayer()
    {
    }
};

template <typename T, const bool forDrawScrollBar = false>
class ComputeOverflow {
private:
    std::vector<std::pair<Frame*, std::pair<bool, bool>>>
        m_canApplyOverflowOrScrolls;

    void insertIntoCanApplyOverflowOrScrolls(Frame* f, std::pair<bool, bool> v)
    {
        auto len = m_canApplyOverflowOrScrolls.size();
        for (size_t i = 0; i < len; i++) {
            if (m_canApplyOverflowOrScrolls[i].first == f) {
                m_canApplyOverflowOrScrolls[i].second = v;
                return;
            }
        }
        m_canApplyOverflowOrScrolls.push_back(std::make_pair(f, v));
    }

    std::pair<bool, bool> readFromCanApplyOverflowOrScrolls(Frame* f)
    {
        auto len = m_canApplyOverflowOrScrolls.size();
        for (size_t i = 0; i < len; i++) {
            if (m_canApplyOverflowOrScrolls[i].first == f) {
                return m_canApplyOverflowOrScrolls[i].second;
            }
        }
        return std::make_pair(false, false);
    }

    bool needToRestore(StackingContext* stackingContext)
    {
        Frame* parentFrame = stackingContext->owner()->layoutParent();

        while (parentFrame) {
            if ((parentFrame->shouldApplyOverflow() &&
                 (!parentFrame->needToEstablishStackingContext() ||
                  (parentFrame->isFrameBox() &&
                   !parentFrame->asFrameBox()->canOwnsStackingContext()))) ||
                (parentFrame->style() &&
                 parentFrame->style()->position() == FixedPositionValue)) {
                return true;
            }
            parentFrame = parentFrame->layoutParent();
        }

        return false;
    }

    bool canBeNearestBufferedFrame(Frame* frame,
                                   StackingContext* childStackingContext)
    {
        return frame && frame->asFrameBox()->stackingContext() &&
               frame->asFrameBox()->stackingContext()->needsGraphicsBuffer() &&
               frame->asFrameBox()->stackingContext()->isAncestorOf(
                   childStackingContext);
    }

    void insertOverflowOrScroll(Frame* frame, OverflowStatus& status)
    {
        bool applyOverflow = status.canApplyOverflow(frame);
        if (forDrawScrollBar && !applyOverflow) {
            applyOverflow =
                frame && frame->style() && frame->style()->hasBorderRadius();
        }
        insertIntoCanApplyOverflowOrScrolls(
            frame, std::make_pair(applyOverflow, status.m_canScroll &&
                                                     frame->isFrameBlockBox()));
    }

    bool isFixedPosition(Frame* frame)
    {
        return frame && frame->style() &&
               frame->style()->position() == FixedPositionValue;
    }

    void translateIFrame(StackingContext* stackingContext)
    {
        FrameBox* iframeBox = stackingContext->owner()
                                  ->node()
                                  ->document()
                                  ->browsingContext()
                                  ->sourceElement()
                                  ->frame()
                                  ->asFrameBox();
        m_canvasOrCompositor->translate(
            iframeBox->borderLeft() + iframeBox->paddingLeft(),
            iframeBox->borderTop() + iframeBox->paddingTop());
    }

    void applyStyleClip(FrameBox* frameBox)
    {
        RectData* rect = frameBox->style()->clip();
        if (rect) {
            m_canvasOrCompositor->clip(
                rect->toRect(frameBox->width(), frameBox->height()));
        }
    }

    void clipIfNeedsGraphicsBuffer(
        StackingContext* stackingContext,
        const StackingContext::PaintingStackingContextContext& ctx)
    {
        StackingContext* parentStackingContext = stackingContext->parent();
        while (parentStackingContext) {
            if (parentStackingContext->needsGraphicsBuffer()) {
                LayoutRect visibleRect = parentStackingContext->visibleRect();
                LayoutUnit minX = visibleRect.x();
                LayoutUnit minY = visibleRect.y();

                if (ctx.willCompositing) {
                    m_canvasOrCompositor->pixelSnappedClip(ctx.layerClipRect);
                    m_canvasOrCompositor->translate(
                        -ctx.layerBaseX - ctx.layerScrollX,
                        -ctx.layerBaseY - ctx.layerScrollY);
                }
                m_canvasOrCompositor->translate(-minX, -minY);
                break;
            }
            parentStackingContext = parentStackingContext->parent();
        }
    }

    void postMatrixIfNeeds(StackingContext* stackingContext)
    {
        if (stackingContext) {
            SkMatrix m = stackingContext->transformMatrix();
            if (!m.isIdentity()) {
                auto o = stackingContext->transformOrigin();
                m_canvasOrCompositor->translate(o.x(), o.y());
                m_canvasOrCompositor->postMatrix(m);
                m_canvasOrCompositor->translate(-o.x(), -o.y());
            }
        }
    }

    void clipFrameBoxRect(FrameBox* frameBox)
    {
        Unit::Rect rect = frameBox->overflowClipRect(
            m_canvasOrCompositor->currentTransformMatrix());
        m_canvasOrCompositor->clip(snapClipRect(m_canvasOrCompositor, rect));
    }

    // A canvas clips by its own snapping rule, so the clip lines up with the
    // boxes it paints.
    static Unit::Rect snapClipRect(Canvas* canvas, const Unit::Rect& rect)
    {
        return canvas->snapRectToDevicePixels(rect);
    }

    template <typename U>
    static Unit::Rect snapClipRect(U* target, const Unit::Rect& rect)
    {
        return snapRectToDeviceGrid(target->currentTransformMatrix(), rect);
    }

    void clipBorderRadiusIfNeeds(FrameBox* frameBox)
    {
        if (frameBox->hasFrameBorderRadius() &&
            frameBox->overflowClipFollowsBorderRadius()) {
            const LayoutRect rect(0, 0, frameBox->width(), frameBox->height());
            frameBox->applyBorderRadiusClippingIfNeeds(m_canvasOrCompositor,
                                                       rect);
        }
    }

    void translatePosition(const LayoutUnit& x, const LayoutUnit& y)
    {
        m_canvasOrCompositor->translate(x, y);
    }

    void saveState()
    {
        m_canvasOrCompositor->save();
    }

public:
    template <typename U = T, typename = typename std::enable_if<std::is_same<
                                  JustCheckOveflow, U>::value>::type>
    ComputeOverflow(FrameBox* frame)
        : m_canvasOrCompositor(nullptr)
        , m_opacity(1)
    {
        m_canApplyOverflowOrScrolls.reserve(32);

        OverflowStatus status(frame);

        Frame* f = frame;
        while (f) {
            f = f->layoutParent();

            insertOverflowOrScroll(f, status);
        }
    }

    bool canApplyOverflow(Frame* f)
    {
        auto len = m_canApplyOverflowOrScrolls.size();
        for (size_t i = 0; i < len; i++) {
            if (m_canApplyOverflowOrScrolls[i].first == f) {
                return m_canApplyOverflowOrScrolls[i].second.first;
            }
        }
        return false;
    }

    template <typename U = T, typename = typename std::enable_if<
                                  std::is_same<Canvas, U>::value>::type>
    ComputeOverflow(
        U* canvas, StackingContext* childStackingContext,
        FrameBox* parentFrameBox,
        const StackingContext::PaintingStackingContextContext& paintingContext)
        : m_canvasOrCompositor(canvas)
        , m_opacity(1)
    {
        saveState();
        if (!parentFrameBox) {
            return;
        }

        FrameBox* childFrameBox = childStackingContext->owner();
        if (!isFixedPosition(childFrameBox)) {
            if (!needToRestore(childStackingContext)) {
                auto o = childFrameBox->absolutePointIncludingScroll(
                    parentFrameBox, false);
                translatePosition(o.x(), o.y());
                return;
            }
        }

        VectorWithInlineStorage<32, FrameBox*, std::allocator<FrameBox*>>
            frameList;
        m_canApplyOverflowOrScrolls.reserve(32);
        Frame* nearestBufferedFrame = nullptr;
        bool needToShareBuffer = true;

        {
            Frame* frame = childFrameBox;
            OverflowStatus status(frame);

            while (frame) {
                frameList.push_back(frame->asFrameBox());
                frame = frame->layoutParent();

                bool isNearestBufferedFrame = false;
                if (needToShareBuffer &&
                    canBeNearestBufferedFrame(frame, childStackingContext)) {
                    nearestBufferedFrame = frame;
                    needToShareBuffer = false;
                    isNearestBufferedFrame = true;
                }

                // We still need overflow/border-radius info for the buffered
                // frame itself so its rounded clip is re-applied after
                // resetMatrixAndClip wipes the canvas clip set by
                // fillGraphicsBufferContents.
                if (needToShareBuffer || isNearestBufferedFrame) {
                    insertOverflowOrScroll(frame, status);
                }
            }
        }

        // Flat path: the full apply loop below issues a translate + a
        // text-decoration merge (and clip machinery) per path box, ~18
        // boxes deep, once per stacking-context visit per tile fill.
        // When the path is a plain chain - no clips, no border-radius, no
        // abs/fixed positioning, no transforms, no iframes, and every merge
        // is a known no-op - the whole loop is equivalent to a single
        // translate by the summed offsets. Detect that case with one cheap
        // arithmetic pass and replace the per-box canvas work.
        {
            bool flat = true;
            LayoutUnit flatX = 0, flatY = 0;
            struct FlatClip {
                FrameBox* m_box;
                LayoutUnit m_offsetX, m_offsetY;
                FlatClip()
                    : m_box(nullptr)
                {
                }
            } flatClips[4];
            size_t flatClipCount = 0;
            // child->root order: boxes after the buffered frame are above it
            // and only contribute a merge in the apply loop.
            bool aboveBuffer = false;
            for (size_t i = 0; flat && i < frameList.size(); i++) {
                FrameBox* b = frameList[i];
                ComputedStyle* st = b->style();
                bool isBuffered = nearestBufferedFrame == b;

                if (st) {
                    if (b != childFrameBox &&
                        (b->shouldResetTextDecoration() ||
                         st->m_textDecorationMergeState != 1)) {
                        flat = false;
                        break;
                    }
                    if (st->isAbsolutePositioned() ||
                        st->position() == FixedPositionValue || st->clip()) {
                        flat = false;
                        break;
                    }
                    if (forDrawScrollBar && st->hasBorderRadius()) {
                        flat = false;
                        break;
                    }
                }
                if (aboveBuffer) {
                    continue;
                }
                if (isBuffered) {
                    aboveBuffer = true;
                    StackingContext* sc = b->stackingContext();
                    if (b->shouldApplyOverflow() &&
                        (!sc || !sc->inScrollWithGraphicsBufferActive())) {
                        flat = false;
                    }
                    continue;
                }

                StackingContext* sc = b->stackingContext();
                if (sc && b != childFrameBox) {
                    if (!sc->transformMatrix().isIdentity()) {
                        flat = false;
                        break;
                    }
                }
                if (sc && sc->isIFrameStackingContext()) {
                    flat = false;
                    break;
                }

                LayoutUnit scrollX = 0, scrollY = 0;
                if (b != childFrameBox && b->isFrameBlockBox()) {
                    scrollX = b->asFrameBlockBox()->scrollLeft();
                    scrollY = b->asFrameBlockBox()->scrollTop();
                }

                if (b != childFrameBox && b->shouldApplyOverflow()) {
                    // Overflow clip: with a pure-translate path the clip rect
                    // can be applied in buffer coordinates directly, without
                    // materializing the per-box canvas state. In the full
                    // loop the clip at box b sees the translates of every
                    // outer box (minus their scrolls) plus b's own position -
                    // in buffer coordinates that is
                    //   P(b) = total - (partialBefore(b) - scroll(b))
                    // where partialBefore(b) is the child-side running sum
                    // before b. total is only known after the walk, so record
                    // (partialBefore - scroll) and fix up at apply time.
                    if (flatClipCount >= 4) {
                        flat = false;
                        break;
                    }
                    flatClips[flatClipCount].m_box = b;
                    flatClips[flatClipCount].m_offsetX = flatX - scrollX;
                    flatClips[flatClipCount].m_offsetY = flatY - scrollY;
                    flatClipCount++;
                }

                flatX += b->x() - scrollX;
                flatY += b->y() - scrollY;
            }

            if (flat) {
                canvas->resetMatrixAndClip();
                canvas->resetTextDecorationData();
                if (!paintingContext.willCompositing) {
                    canvas->pixelSnappedClip(paintingContext.screenClipRect);
                }
                clipIfNeedsGraphicsBuffer(childStackingContext,
                                          paintingContext);
                // Apply the clips outermost-first (records are
                // child->root, so iterate backwards), translating to each
                // clip box's buffer position P(b) = total - recorded partial
                // so the border-box and border-radius clips run in their
                // box-local coordinates just like the full loop.
                LayoutUnit curX = 0, curY = 0;
                for (size_t i = flatClipCount; i > 0; i--) {
                    const FlatClip& fc = flatClips[i - 1];
                    FrameBox* cb = fc.m_box;
                    LayoutUnit px = flatX - fc.m_offsetX;
                    LayoutUnit py = flatY - fc.m_offsetY;
                    translatePosition(px - curX, py - curY);
                    curX = px;
                    curY = py;
                    clipFrameBoxRect(cb);
                    clipBorderRadiusIfNeeds(cb);
                }
                translatePosition(flatX - curX, flatY - curY);
                return;
            }
        }

        canvas->resetMatrixAndClip();
        canvas->resetTextDecorationData();

        if (!paintingContext.willCompositing) {
            canvas->pixelSnappedClip(paintingContext.screenClipRect);
        }
        clipIfNeedsGraphicsBuffer(childStackingContext, paintingContext);

        auto iter = frameList.rbegin();
        needToShareBuffer = nearestBufferedFrame ? false : true;
        while (iter != frameList.rend()) {
            FrameBox* frameBox = *iter;

            ComputedStyle* style = frameBox->style();
            if (style) {
                if (frameBox != childFrameBox) {
                    if (frameBox->shouldResetTextDecoration()) {
                        canvas->resetTextDecorationData();
                    } else {
                        canvas->mergeTextDecorationData(frameBox->style());
                    }
                }
            }

            if (nearestBufferedFrame && nearestBufferedFrame == frameBox) {
                needToShareBuffer = true;
            }

            if (!needToShareBuffer) {
                iter++;
                continue;
            }

            if (!(nearestBufferedFrame && nearestBufferedFrame == frameBox)) {
                translatePosition(frameBox->x(), frameBox->y());
            }

            if (style) {
                auto overflowOrScroll =
                    readFromCanApplyOverflowOrScrolls(frameBox);

                StackingContext* stackingContext = frameBox->stackingContext();
                if (frameBox != childFrameBox) {
                    if (frameBox != nearestBufferedFrame) {
                        postMatrixIfNeeds(stackingContext);
                    }

                    if (overflowOrScroll.first && childFrameBox != frameBox) {
                        // The buffer of a scrolling frame holds the whole
                        // scrollable content in unscrolled coordinates, and the
                        // scroll translate above is skipped for it. Clipping to
                        // its border box here would cut the content down to the
                        // first viewport-worth of pixels, so leave the clip to
                        // the compositor, which applies it when the buffer is
                        // drawn at its scrolled position.
                        if (frameBox != nearestBufferedFrame ||
                            !stackingContext ||
                            !stackingContext
                                 ->inScrollWithGraphicsBufferActive()) {
                            clipFrameBoxRect(frameBox);
                            clipBorderRadiusIfNeeds(frameBox);
                        }
                    }

                    if (style->isAbsolutePositioned()) {
                        applyStyleClip(frameBox);
                    }

                    if (overflowOrScroll.second) {
                        if (frameBox != nearestBufferedFrame ||
                            !frameBox->stackingContext()
                                 ->inScrollWithGraphicsBufferActive()) {
                            translatePosition(
                                -frameBox->asFrameBlockBox()->scrollLeft(),
                                -frameBox->asFrameBlockBox()->scrollTop());
                        }
                    }
                }

                if (stackingContext &&
                    stackingContext->isIFrameStackingContext() &&
                    nearestBufferedFrame != frameBox) {
                    translateIFrame(stackingContext);
                }
            }
            iter++;
        }
    }

    template <typename U = T, typename = typename std::enable_if<
                                  std::is_same<Compositor, U>::value>::type>
    ComputeOverflow(U* compositor, StackingContext* childStackingContext,
                    FrameBox* parentFrameBox)
        : m_canvasOrCompositor(compositor)
        , m_opacity(1)
    {
        saveState();
        if (!parentFrameBox) {
            return;
        }

        FrameBox* childFrameBox = childStackingContext->owner();
        VectorWithInlineStorage<32, FrameBox*, std::allocator<FrameBox*>>
            frameList;
        m_canApplyOverflowOrScrolls.reserve(32);

        {
            Frame* frame = childFrameBox;
            OverflowStatus status(frame);

            while (frame) {
                frameList.push_back(frame->asFrameBox());
                frame = frame->layoutParent();

                insertOverflowOrScroll(frame, status);
            }
        }

        compositor->resetMatrixAndClip();
        float opacity = 1;

        auto iter = frameList.rbegin();
        while (iter != frameList.rend()) {
            FrameBox* frameBox = *iter;
            translatePosition(frameBox->x(), frameBox->y());

            ComputedStyle* style = frameBox->style();
            if (style) {
                auto overflowOrScroll =
                    readFromCanApplyOverflowOrScrolls(frameBox);

                StackingContext* stackingContext = frameBox->stackingContext();
                postMatrixIfNeeds(stackingContext);

                if (stackingContext) {
                    float n = style->opacity();
                    if (n != 1) {
                        opacity = opacity * n;
                    }

                    SkMatrix test;
                    if (!compositor->currentTransformMatrix().invert(&test)) {
                        compositor->postMatrix(SkMatrix::InvalidMatrix());
                        return;
                    }

                    if (style->mixBlendMode() != BlendMode::Normal) {
                        compositor->setBlendMode(style->mixBlendMode());
                    }
                }

                if (overflowOrScroll.first && childFrameBox != frameBox) {
                    clipFrameBoxRect(frameBox);
                    clipBorderRadiusIfNeeds(frameBox);
                }

                if (childStackingContext->owner() == frameBox &&
                    childStackingContext->inScrollWithGraphicsBufferActive()) {
                    clipBorderRadiusIfNeeds(frameBox);
                }

                if (style->isAbsolutePositioned()) {
                    applyStyleClip(frameBox);
                }

                if (overflowOrScroll.second &&
                    childStackingContext->owner() != frameBox) {
                    translatePosition(
                        -frameBox->asFrameBlockBox()->scrollLeft(),
                        -frameBox->asFrameBlockBox()->scrollTop());
                }

                if (stackingContext &&
                    stackingContext->isIFrameStackingContext()) {
                    translateIFrame(stackingContext);
                }
            }
            iter++;
        }

        m_opacity = opacity;
        if (m_opacity != 1) {
            if (childStackingContext->isOwnerBackgroundDrawnByCompositor()) {
                compositor->beginOpacityLayer(
                    m_opacity,
                    childFrameBox->makeRect(BoxValue::PaddingBoxBoxValue));
            } else {
                compositor->beginOpacityLayer(
                    m_opacity, childStackingContext->compositedVisibleRect());
            }
        }
    }

    ~ComputeOverflow()
    {
        if (m_opacity != 1) {
            m_canvasOrCompositor->endOpacityLayer();
        }
        m_canvasOrCompositor->restore();
    }

    T* canvasOrCompositor()
    {
        return m_canvasOrCompositor;
    }

private:
    T* m_canvasOrCompositor;
    float m_opacity;
};

} // namespace Starfish

#endif
