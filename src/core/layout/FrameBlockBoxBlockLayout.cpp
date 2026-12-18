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
#include "core/dom/Node.h"
#include "core/layout/FrameBlockBox.h"
#include "core/layout/FrameDocument.h"
#include "core/layout/FrameInline.h"
#include "core/layout/FrameText.h"
#include "core/modules/canvas/Canvas.h"

namespace Starfish {

static std::pair<LayoutUnit, LayoutUnit> estimateLogicalPosition(
    Frame* f, LayoutContext& ctx, MarginInfo* marginInfo, bool isSelfCollapsing,
    bool ignore)
{
    if (ignore) {
        return std::make_pair(0, 0);
    }

    LayoutUnit posTop = marginInfo->positiveMargin(),
               negTop = marginInfo->negativeMargin();

    if (f->asFrameBox()->marginTop() >= 0) {
        posTop = std::max(f->asFrameBox()->marginTop(), posTop);
    } else {
        negTop = std::max(-f->asFrameBox()->marginTop(), negTop);
    }

    if (isSelfCollapsing) {
        if (f->asFrameBox()->marginBottom() >= 0) {
            posTop = std::max(posTop, f->asFrameBox()->marginBottom());
        } else {
            negTop = std::max(negTop, -f->asFrameBox()->marginBottom());
        }
    }

    posTop = std::max(posTop, ctx.maxPositiveMarginTop());
    negTop = std::max(negTop, ctx.maxNegativeMarginTop());

    LayoutUnit topPosition = posTop - negTop;

    MarginCollapseResult r;
    if (marginInfo->canCollapseWithMarginTop()) {
        marginInfo->setMaxPositiveMarginTop(posTop);
        marginInfo->setMaxNegativeMarginTop(negTop);
    } else {
        r.m_advanceY += topPosition;
    }
    ctx.setMarginCollapseResult(f->asFrameBox(), r);

    return std::make_pair(posTop, negTop);
}

static void marginCollapse(Frame* f, LayoutContext& ctx, MarginInfo* marginInfo,
                           bool isSelfCollapsing, bool clearAffected,
                           LayoutUnit posTop, LayoutUnit negTop)
{
    ctx.setMaxMarginTop(0, 0);

    if (isSelfCollapsing) {
        marginInfo->setMargin(posTop, negTop);
    } else {
        marginInfo->setMargin(f->asFrameBox()->marginBottom());
        marginInfo->setPositiveMargin(std::max(marginInfo->positiveMargin(),
                                               ctx.maxPositiveMarginBottom()));
        marginInfo->setNegativeMargin(std::max(marginInfo->negativeMargin(),
                                               ctx.maxNegativeMarginBottom()));
        ctx.setMaxMarginBottom(0, 0);
    }

    if (marginInfo->atTopSideOfBlock()) {
        if (isSelfCollapsing) {
            if (clearAffected) {
                marginInfo->setAtTopSideOfBlock(false);
            }
        } else {
            marginInfo->setAtTopSideOfBlock(false);
        }
    }
}

static bool shouldAvoidFloatingBox(Frame* f)
{
    return f->isFrameReplaced() ||
           (f->node() && f->node()->isHTMLLegendElement()) ||
           f->needToEstablishBlockFormattingContext();
}

static bool shouldStretchWidth(Frame* f)
{
    STARFISH_ASSERT(shouldAvoidFloatingBox(f));
    return f->style()->width().isAuto() && !f->isFrameReplaced() &&
           !f->isFrameTableBox();
}

static void setXForDirection(FrameBlockBox* parent, FrameBox* child,
                             DirectionValue direction)
{
    LayoutUnit mX = 0;
    if (direction == LtrDirectionValue) {
        mX = child->marginLeft();
        child->setX(parent->paddingLeft() + parent->borderLeft() + mX);
    } else {
        mX = child->marginRight();
        child->setX(parent->width() - child->width() - mX -
                    parent->borderRight() - parent->paddingRight());
    }
}

LayoutUnit FrameBlockBox::layoutBlock(LayoutContext& ctx)
{
    LayoutLocation loc = absolutePoint(ctx.frameDocument());
    LayoutUnit yAbsPosition;
    LayoutUnit top = paddingTop() + borderTop();
    LayoutUnit bottom = paddingBottom() + borderBottom();
    LayoutUnit normalFlowHeight = 0, maxNormalFlowBottom = top;
    LayoutUnit marginTopOfClearedSelfCollapsingBlock = 0,
               maxMarginOfSelfCollapsingBlocks = 0,
               yPositionOfClearedSelfCollapsingBlock = 0;
    DirectionValue direction = style()->direction();
    bool wasClearedSelfCollapsingBlock = false;
    bool clearAffected = false;
    bool floatAffected = false;

    // m_lineBoxes must be initialized, because frame is reusable and it can be
    // either a block-flow or an inline-flow
    clearLineBoxes(ctx);

    MarginInfo* marginInfo = ctx.marginInfo(this);

    if (!marginInfo->canCollapseTopWithChildren()) {
        ctx.setMaxMarginTop(0, 0);
    }

    if (!firstChild()) {
        marginInfo->setMargin(0, 0);
    }

    for (Frame* child = firstChild(); child; child = child->next()) {
        STARFISH_ASSERT(child->isNormalFlow());
        yAbsPosition = loc.y() + normalFlowHeight + top;
        child->layout(ctx, Frame::LayoutWantToResolve::ResolveWidth);
        bool isSelfCollapsing = child->asFrameBox()->isSelfCollapsingBlock(ctx);
        LayoutUnit oldMaxPositiveMarginTop = marginInfo->maxPositiveMarginTop();
        LayoutUnit oldMaxNegativeMarginTop = marginInfo->maxNegativeMarginTop();

        estimateLogicalPosition(child, ctx, marginInfo, isSelfCollapsing,
                                false);
        LayoutUnit advanceY =
            ctx.marginCollapseResult(child->asFrameBox()).m_advanceY;

        LengthData margin = child->style()->margin();
        floatAffected = false;
        clearAffected = false;

        setXForDirection(this, child->asFrameBox(), direction);

    reLayoutFrameBox:
        size_t floatIdx;
        LayoutUnit clearedDistanceToFloatBottom =
            ctx.clearedDistanceToFloatBottom(yAbsPosition, child->usedClear(),
                                             &floatIdx);

        if (clearedDistanceToFloatBottom > 0) {
            // TODO : Study more cases which can set clearAffected to true.
            if (clearedDistanceToFloatBottom >
                    child->asFrameBox()->marginTop() ||
                !isSelfCollapsing) {
                clearAffected = true;
                if (marginInfo->canCollapseWithMarginTop()) {
                    marginInfo->setMaxPositiveMarginTop(
                        oldMaxPositiveMarginTop);
                    marginInfo->setMaxNegativeMarginTop(
                        oldMaxNegativeMarginTop);
                }
                MarginCollapseResult r =
                    ctx.marginCollapseResult(child->asFrameBox());
                r.m_advanceY = clearedDistanceToFloatBottom;
                ctx.setMarginCollapseResult(child->asFrameBox(), r);
                advanceY = r.m_advanceY;
            }
        }

        LayoutUnit childYFirstCandidate = normalFlowHeight + top + advanceY;
        child->asFrameBox()->setY(childYFirstCandidate);

        size_t floatSize = ctx.floatingBoxesSize();
        clearedDistanceToFloatBottom = ctx.clearedDistanceToFloatBottom(
            yAbsPosition + advanceY, BothClearValue);
        // TODO : Study more cases which can make margin collapse ignored.
        bool ignoreMarginCollapse =
            (clearAffected && marginInfo->canCollapseWithMarginTop() &&
             ctx.canFloatCollapseWithMarginTop(floatIdx)) ||
            (isSelfCollapsing &&
             (wasClearedSelfCollapsingBlock || clearAffected));
        bool reLayoutNeeded = clearedDistanceToFloatBottom > 0;

        child->layout(ctx, Frame::LayoutWantToResolve::ResolveHeight);
        // Basically, isSelfCollapsing isn't changed. But for the case that this
        // margin collapse of child box is ignored, and the margin parts
        // is included to height, even though it was originally self collapsing,
        // but it shouldn't behave like that.
        isSelfCollapsing = child->asFrameBox()->isSelfCollapsingBlock(ctx);

        std::pair<LayoutUnit, LayoutUnit> tops = estimateLogicalPosition(
            child, ctx, marginInfo, isSelfCollapsing, ignoreMarginCollapse);

        MarginCollapseResult r = ctx.marginCollapseResult(child->asFrameBox());
        if (advanceY != r.m_advanceY) {
            if (clearAffected && !ignoreMarginCollapse) {
                // Already advanceY is calculated considering clearance, if the
                // real margin collapsed y position is less than advanceY,
                // this position repeatedly is pulled down to the advanceY.
                // Therefore, in this case, relayout should not happen.
                if (advanceY < r.m_advanceY) {
                    reLayoutNeeded |= clearedDistanceToFloatBottom > 0;
                    advanceY = r.m_advanceY;
                } else {
                    reLayoutNeeded = false;
                }
            } else {
                reLayoutNeeded |= clearedDistanceToFloatBottom > 0;
                advanceY = r.m_advanceY;
            }

            if (reLayoutNeeded) {
                ctx.unregisterFloatingBoxes(floatSize);
                child->markNeedsLayout();
                goto reLayoutFrameBox;
            } else {
                LayoutUnit childY = normalFlowHeight + top + advanceY;
                child->asFrameBox()->setY(childY);
                if (childYFirstCandidate != childY) {
                    ctx.advanceLineBoxAscender(childY - childYFirstCandidate);
                }
                // if the y position of box has any changes, then the cached
                // position of float boxes which it is going to be used next
                // time
                // should also be recached.
                ctx.reCacheFloatingBoxes(floatSize);
            }
        }

        if (shouldAvoidFloatingBox(child)) {
            bool hasToStretchWidth = shouldStretchWidth(child);
            reLayoutNeeded = false;
            floatAffected = false;
            // TODO: Consider Rtl
            LayoutUnit leftBoundary = loc.x() + paddingLeft() + borderLeft();
            LayoutUnit rightBoundary = leftBoundary + contentWidth();
            LayoutLocation selfLoc =
                child->asFrameBox()->absolutePoint(ctx.frameDocument());
            LayoutUnit originalY = selfLoc.y();
        rePositionFloatAvoidingFrameBox:
            std::pair<LayoutUnit, LayoutUnit> boundaries =
                ctx.horizontalBoundaryBetweenFloatingBoxes(
                    selfLoc.y(), child->asFrameBox()->height(), leftBoundary,
                    rightBoundary);
            if ((boundaries.first != leftBoundary &&
                 selfLoc.x() < boundaries.first) ||
                (boundaries.second != rightBoundary &&
                 selfLoc.x() + child->asFrameBox()->width() >
                     boundaries.second)) {
                floatAffected |= true;
            }

            if (floatAffected) {
                LayoutUnit width = boundaries.second - boundaries.first;
                LayoutUnit nextDistanceToFloatBottom;
                if ((hasToStretchWidth && child->asFrameBox()->contentWidth() +
                                                  width -
                                                  child->asFrameBox()->width() >
                                              0) ||
                    (width >= child->asFrameBox()->width()) ||
                    ((nextDistanceToFloatBottom = ctx.nextDistanceToFloatBottom(
                          selfLoc.y(), child->asFrameBox()->height())) == 0)) {
                    LayoutUnit yDiff = selfLoc.y() - originalY;
                    child->asFrameBox()->moveY(yDiff);
                    if (hasToStretchWidth) {
                        child->asFrameBox()->moveX(boundaries.first -
                                                   selfLoc.x());
                        reLayoutNeeded = width != child->asFrameBox()->width();
                        child->asFrameBox()->setContentWidth(
                            child->asFrameBox()->contentWidth() + width -
                            child->asFrameBox()->width());
                    } else {
                        if (boundaries.first != leftBoundary &&
                            selfLoc.x() < boundaries.first) {
                            child->asFrameBox()->moveX(boundaries.first -
                                                       selfLoc.x());
                        }

                        if (boundaries.second != rightBoundary &&
                            selfLoc.x() + child->asFrameBox()->width() >
                                boundaries.second) {
                            child->asFrameBox()->moveX(
                                boundaries.second - selfLoc.x() -
                                child->asFrameBox()->width());
                        }
                    }

                    if (yDiff > 0) {
                        if (marginInfo->canCollapseWithMarginTop()) {
                            marginInfo->setMaxPositiveMarginTop(
                                oldMaxPositiveMarginTop);
                            marginInfo->setMaxNegativeMarginTop(
                                oldMaxNegativeMarginTop);
                        }
                    }

                    if (reLayoutNeeded) {
                        // In this case, the float box recache isn't needed.
                        // The only possible case there has floating box is the
                        // child box is FrameBlockBox, and this box
                        // established BlockFormattingContext. This means when
                        // the layout is finished, the floating box cached
                        // vector
                        // is already gone, because the vector belongs to block
                        // formatting context.
                        child->markNeedsLayout();
                        goto reLayoutFrameBox;
                    }
                } else {
                    selfLoc.setY(selfLoc.y() + nextDistanceToFloatBottom);
                    goto rePositionFloatAvoidingFrameBox;
                }
            }
        }

        marginCollapse(child, ctx, marginInfo, isSelfCollapsing, clearAffected,
                       tops.first, tops.second);

        if (isSelfCollapsing) {
            // ------------- <- containing block (CB)
            // | --------- |
            // | | float | |
            // | --------- |
            // | --------- |
            // | | clear | | <- self collapsing clear affected Block (SCC)
            // | --------- |
            // | --------- |
            // | | block | | <- self collapsing blocks (SCB1, SCB2, ...)
            // | --------- |
            // |    ...    |
            // -------------
            //
            // The height of CB is determined by this expression.
            // SCBn.maxMargin = max(SCBn.marginTop, SCBn.marginBottom)
            // height = max(max(max(SCB1.maxMargin, SCB2.maxMargin, ...,
            // SCBn.maxMargin), SCC.matginTop), 0)
            //
            if (clearAffected) {
                yPositionOfClearedSelfCollapsingBlock =
                    child->asFrameBox()->y();
                marginTopOfClearedSelfCollapsingBlock =
                    child->asFrameBox()->marginTop();
                maxMarginOfSelfCollapsingBlocks =
                    child->asFrameBox()->marginBottom();
                if (marginTopOfClearedSelfCollapsingBlock < 0) {
                    marginTopOfClearedSelfCollapsingBlock = 0;
                }
                if (maxMarginOfSelfCollapsingBlocks < 0) {
                    maxMarginOfSelfCollapsingBlocks = 0;
                }
                wasClearedSelfCollapsingBlock = true;
                markHeightComputed(true);
            } else if (wasClearedSelfCollapsingBlock) {
                maxMarginOfSelfCollapsingBlocks =
                    std::max(maxMarginOfSelfCollapsingBlocks,
                             child->asFrameBox()->marginTop());
                maxMarginOfSelfCollapsingBlocks =
                    std::max(maxMarginOfSelfCollapsingBlocks,
                             child->asFrameBox()->marginBottom());
            }

            if (wasClearedSelfCollapsingBlock) {
                LayoutUnit height = maxMarginOfSelfCollapsingBlocks -
                                    marginTopOfClearedSelfCollapsingBlock;
                if (height < 0) {
                    height = 0;
                }
                if (maxNormalFlowBottom <
                    height + yPositionOfClearedSelfCollapsingBlock) {
                    maxNormalFlowBottom =
                        height + yPositionOfClearedSelfCollapsingBlock;
                }
                normalFlowHeight =
                    height + yPositionOfClearedSelfCollapsingBlock - top;
            }
        } else {
            wasClearedSelfCollapsingBlock = false;
            if (maxNormalFlowBottom <
                child->asFrameBox()->height() + child->asFrameBox()->y()) {
                maxNormalFlowBottom =
                    child->asFrameBox()->height() + child->asFrameBox()->y();
            }
            normalFlowHeight =
                child->asFrameBox()->height() + child->asFrameBox()->y() - top;
        }
    }

    // NOTE: At this point, ctx.max[P/N]MarginTop has the collapsed margin
    // between collapsible ancestors and first descendants.
    ctx.setMaxMarginTop(marginInfo->maxPositiveMarginTop(),
                        marginInfo->maxNegativeMarginTop());
    // NOTE: At this point, ctx.max[P/N]MarginBottom has the collapsed margin
    // between this block and last descendants.
    ctx.setMaxMarginBottom(marginInfo->positiveMargin(),
                           marginInfo->negativeMargin());
    if (!marginInfo->canCollapseWithMarginBottom()) {
        auto r = ctx.marginCollapseResult(this);
        // CSS 2 8.3.1: when every child so far collapsed through, their
        // margins joined this block's top margin above; they take no room
        // inside the block as well.
        if (!marginInfo->canCollapseWithMarginTop()) {
            r.m_normalFlowHeightAdvance =
                ctx.maxPositiveMarginBottom() - ctx.maxNegativeMarginBottom();
        }
        ctx.setMarginCollapseResult(this, r);
        ctx.setMaxMarginBottom(0, 0);
    }

    if (needToEstablishBlockFormattingContext()) {
        LayoutUnit clearedDistanceToFloatBottom =
            ctx.clearedDistanceToFloatBottom(loc.y(), BothClearValue);
        if (clearedDistanceToFloatBottom > maxNormalFlowBottom) {
            maxNormalFlowBottom = clearedDistanceToFloatBottom;
        }
    }

    {
        auto r = ctx.marginCollapseResult(this);
        normalFlowHeight =
            maxNormalFlowBottom - top + r.m_normalFlowHeightAdvance;
    }

    return normalFlowHeight;
}

bool FrameBlockBox::isMultiColumnContainer()
{
    // Only plain block containers; flex, grid and table boxes, form controls
    // and the viewport keep laying out as they do.
    // The style is asked first: every block box comes here on each layout
    // and nearly none has columns.
    // A multi-column container is a formatting context root, which is a bit
    // of the frame, while the style keeps the columns in its rare data.
    return needToEstablishBlockFormattingContext() && style()->hasColumns() &&
           !isAnonymous() && !isFrameDocument() && !isFrameInputBox() &&
           !isFrameButtonBox() && !isFrameSelectBox() && !isFrameOptionBox() &&
           !isFrameOptGroupBox() && !isFrameTableObjectBox() &&
           !isFrameFlexibleBox() && !isFrameGridBox();
}

// A piece of the content that moves into a column as a whole: a line box or
// a box that is not broken inside.
struct ColumnPiece {
    FrameBox* m_box;
    // Border-box edges in the multi-column container, before the content is
    // moved into its column.
    LayoutUnit m_top;
    LayoutUnit m_bottom;
    // break-before/after: column asks for a new column before this piece.
    bool m_forcedBreakBefore;
    // The index of the broken block the piece is in, or noColumnBlock.
    uint32_t m_block;
};

static const uint32_t noColumnBlock = std::numeric_limits<uint32_t>::max();

// A block whose content is broken across columns. It has a single border
// box, which is placed where its first piece goes and made as tall as the
// columns that its pieces take.
struct ColumnBlock {
    FrameBlockBox* m_box;
    uint32_t m_parent;
    // Its pieces are m_firstPiece up to m_endPiece.
    uint32_t m_firstPiece;
    uint32_t m_endPiece;
    // The border-box top in the multi-column container.
    LayoutUnit m_top;
    // What the box keeps below its last piece.
    LayoutUnit m_trailing;
};

// Whether the content of a block in a column may be broken across columns.
// shortcut: boxes that establish a formatting context, have a fixed or
// maximum height, paint a background or border, or avoid breaks stay whole
// (monolithic) since a box has a single border box; upgrade with real block
// fragments.
static bool isFragmentableInColumns(FrameBox* box)
{
    if (!box->isFrameBlockBox() || box->isFrameReplaced() ||
        box->needToEstablishBlockFormattingContext() ||
        box->isFrameTableObjectBox() || box->isFrameFlexibleBox() ||
        box->isFrameGridBox() || box->isFrameInputBox() ||
        box->isFrameButtonBox() || box->isFrameSelectBox() ||
        !box->style()->height().isAuto() ||
        !box->style()->maxHeight().isAuto()) {
        return false;
    }
    // A box is moved whole, so one that paints its own decoration stays in
    // one piece rather than leaving its background behind its content.
    ComputedStyle* style = box->style();
    auto outline = style->outline();
    if (!style->backgroundColor().isTransparent() ||
        style->backgroundImage(0) || style->border().hasBorderStyle() ||
        style->boxShadow() || (outline && outline->isVisible())) {
        return false;
    }
    BreakValue inside = style->breakInside();
    return inside != AvoidBreakValue && inside != AvoidColumnBreakValue;
}

static void collectColumnPieces(FrameBlockBox* block, LayoutUnit top,
                                uint32_t blockIndex,
                                GCVector<ColumnPiece>& pieces,
                                GCVector<ColumnBlock>& blocks,
                                bool& forcedBreak)
{
    if (!block->hasBlockFlow()) {
        for (LineBox* line : block->lineBoxes()) {
            LayoutUnit y = top + line->y();
            LayoutUnit bottom = y + line->height();
            // A float goes with the line it was placed at, however far it
            // hangs below.
            for (FrameBox* box : line->boxes()) {
                if (box->isFloating()) {
                    bottom = std::max(bottom, y + box->y() + box->height() +
                                                  box->marginBottom());
                }
            }
            pieces.push_back({ line, y, bottom, forcedBreak, blockIndex });
            forcedBreak = false;
        }
        return;
    }
    for (Frame* child = block->firstChild(); child; child = child->next()) {
        if (!child->isFrameBox() || child->isAbsolutePositioned()) {
            continue;
        }
        FrameBox* box = child->asFrameBox();
        ComputedStyle* style = box->style();
        forcedBreak |= style->breakBefore() == ColumnBreakValue;
        LayoutUnit y = top + box->y();
        size_t firstPiece = pieces.size();
        uint32_t index = blocks.size();
        if (!isFragmentableInColumns(box) ||
            (!box->firstChild() &&
             !box->asFrameBlockBox()->lineBoxes().size())) {
            pieces.push_back(
                { box, y, y + box->height(), forcedBreak, blockIndex });
            forcedBreak = false;
        } else {
            blocks.push_back({ box->asFrameBlockBox(), blockIndex,
                               (uint32_t)firstPiece, 0, y, LayoutUnit() });
            collectColumnPieces(box->asFrameBlockBox(), y, index, pieces,
                                blocks, forcedBreak);
            if (pieces.size() == firstPiece) {
                // Only out-of-flow content: nothing of the block takes
                // room in a column.
                blocks.resize(index);
            } else {
                ColumnBlock& broken = blocks[index];
                broken.m_endPiece = pieces.size();
                broken.m_trailing = std::max(
                    LayoutUnit(), y + box->height() - pieces.back().m_bottom);
                // The column that the block starts takes its top edge,
                // not only that of its first piece.
                pieces[firstPiece].m_top =
                    std::min(pieces[firstPiece].m_top, y);
            }
        }
        forcedBreak |= style->breakAfter() == ColumnBreakValue;
    }
}

// Fills columns of the given height from the pieces and returns how many
// it takes. |stretch| gets the least extra height that would have kept a
// piece in the column it did not fit in (0 when none was pushed out).
static size_t fillColumns(const GCVector<ColumnPiece>& pieces,
                          LayoutUnit contentTop, LayoutUnit height,
                          size_t* columnOfPiece, LayoutUnit* stretch)
{
    size_t column = 0;
    LayoutUnit columnTop = contentTop;
    bool columnIsEmpty = true;
    *stretch = 0;
    for (size_t i = 0; i < pieces.size(); i++) {
        const ColumnPiece& piece = pieces[i];
        if (!columnIsEmpty) {
            LayoutUnit overflow = piece.m_bottom - columnTop - height;
            if (piece.m_forcedBreakBefore || overflow > 0) {
                if (!piece.m_forcedBreakBefore &&
                    (*stretch == 0 || overflow < *stretch)) {
                    *stretch = overflow;
                }
                column++;
                // The margin before a piece at the top of a column is
                // truncated (css-break-3 #break-margins).
                columnTop = piece.m_top;
            }
        }
        columnIsEmpty = false;
        if (columnOfPiece) {
            columnOfPiece[i] = column;
        }
    }
    return column + 1;
}

// The used column gap and the used column count N and width W.
// https://drafts.csswg.org/css-multicol-1/#pseudo-algorithm
static int32_t usedColumns(FrameBlockBox* box, LayoutUnit* gap,
                           LayoutUnit* columnWidth)
{
    ComputedStyle* style = box->style();
    LayoutUnit available = box->contentWidth();
    Length gapLength = style->columnGap();
    // `normal` is 1em in a multi-column container.
    *gap = LayoutUnit(gapLength.isAuto()
                          ? style->fontSize().fixed()
                          : gapLength.specifiedValue(available, box));
    *gap = std::max(*gap, LayoutUnit());

    // An absurd count is clamped; nothing fits that many columns anyway.
    const int32_t maxColumns = 1000;
    int32_t count = style->columnCount();
    Length widthLength = style->columnWidth();
    if (!widthLength.isAuto()) {
        float span = widthLength.fixed() + gap->toFloat();
        int32_t fit = 1;
        if (span > 0) {
            fit = std::max(
                1, static_cast<int32_t>(std::min<float>(
                       maxColumns, (available + *gap).toFloat() / span)));
        }
        count = count ? std::min(count, fit) : fit;
    }
    count = std::min(count, maxColumns);
    *columnWidth = std::max(
        LayoutUnit(), LayoutUnit((available + *gap).toFloat() / count) - *gap);
    return count;
}

// A spanner is an in-flow block-level descendant with column-span: all in
// the multicol container's own formatting context (css-multicol-1
// #column-span). shortcut: `contain` is not supported, so contained boxes
// do not stop the search; upgrade when containment lands.
static bool hasSpanner(FrameBox* box)
{
    for (Frame* child = box->firstChild(); child; child = child->next()) {
        if (!child->isFrameBox() || !child->isNormalFlow() ||
            !child->isBlockLevel()) {
            continue;
        }
        if (child->style()->columnSpan() == AllColumnSpanValue) {
            return true;
        }
        // A box that contains all its descendants (transform, filter)
        // keeps them from spanning.
        if (!child->needToEstablishKindsOfFormattingContext() &&
            !child->isContainingBlockOfFixedPositionedBox() &&
            !child->style()->hasFilter() && hasSpanner(child->asFrameBox())) {
            return true;
        }
    }
    return false;
}

// The content is laid out as one column of the used column width, cut at
// piece boundaries into columns of a common height and moved into place.
// shortcut: no column-span: all (the container lays out as one column when
// a child spans), no fragmentation inside lines, nested multicols or
// monolithic boxes, orphans/widows are taken as 1 and the container's
// min/max-content widths ignore the columns; upgrade with fragment-based
// layout.
LayoutUnit FrameBlockBox::layoutColumns(LayoutContext& ctx)
{
    ComputedStyle* style = this->style();
    LayoutUnit available = contentWidth();
    LayoutUnit gap, columnWidth;
    int32_t count = usedColumns(this, &gap, &columnWidth);
    ensureFrameBoxRareData();

    if (hasSpanner(this)) {
        frameBlockBoxRareData()->m_usedColumnCount = 0;
        return hasBlockFlow() ? layoutBlock(ctx) : layoutInline(ctx);
    }

    setContentWidth(columnWidth);
    LayoutUnit flowHeight =
        hasBlockFlow() ? layoutBlock(ctx) : layoutInline(ctx);
    setContentWidth(available);

    GCVector<ColumnPiece> pieces;
    GCVector<ColumnBlock> blocks;
    bool forcedBreak = false;
    collectColumnPieces(this, LayoutUnit(), noColumnBlock, pieces, blocks,
                        forcedBreak);
    if (pieces.empty()) {
        frameBlockBoxRareData()->m_usedColumnCount = 0;
        return flowHeight;
    }

    LayoutUnit contentTop = borderTop() + paddingTop();
    // A definite height bounds the columns; content beyond it goes into
    // overflow columns in the inline direction.
    // shortcut: a height from the insets of an absolutely positioned box
    // or from a stretching flex container is not known here, so such a box
    // balances its columns; upgrade when layout passes the used height in.
    Optional<LayoutUnit> definiteHeight;
    if (style->height().isFixed()) {
        definiteHeight =
            contentHeightAfterApplyingBoxSizing(style->height().fixed());
    } else if (style->height().isPercent() && !isAbsolutePositioned() &&
               ctx.parentHasFixedHeight(this)) {
        definiteHeight = contentHeightAfterApplyingBoxSizing(
            style->height().specifiedValue(ctx.parentFixedHeight(this), this));
    }
    if (style->maxHeight().isFixed()) {
        LayoutUnit max =
            contentHeightAfterApplyingBoxSizing(style->maxHeight().fixed());
        if (!definiteHeight || max < definiteHeight.value()) {
            definiteHeight = max;
        }
    }

    LayoutUnit total = pieces.back().m_bottom - contentTop;
    LayoutUnit height = total;
    LayoutUnit stretch;
    if (definiteHeight && style->columnFill() == AutoColumnFillValue) {
        height = definiteHeight.value();
    } else {
        // Balance: start from an even share and grow by the least amount
        // that keeps one more piece in its column until N columns hold all.
        height = LayoutUnit(total.toFloat() / count);
        for (size_t i = 0; i <= pieces.size(); i++) {
            if (fillColumns(pieces, contentTop, height, nullptr, &stretch) <=
                    (size_t)count ||
                !stretch) {
                break;
            }
            height += stretch;
        }
        if (definiteHeight && definiteHeight.value() < height) {
            height = definiteHeight.value();
        }
    }
    height = std::max(height, LayoutUnit());

    std::vector<size_t> columnOfPiece(pieces.size());
    size_t used =
        fillColumns(pieces, contentTop, height, columnOfPiece.data(), &stretch);

    // Columns run in the inline direction; in RTL the first column is the
    // rightmost, while the content was laid out against the left edge.
    bool isLtr = style->direction() == LtrDirectionValue;
    if (!isLtr) {
        LayoutUnit shift = available - columnWidth;
        if (hasBlockFlow()) {
            for (Frame* child = firstChild(); child; child = child->next()) {
                if (child->isFrameBox() && !child->isAbsolutePositioned()) {
                    child->asFrameBox()->moveX(shift);
                }
            }
        } else {
            for (LineBox* line : lineBoxes()) {
                line->moveX(shift);
            }
        }
    }

    // How far each piece goes from where the single column left it.
    std::vector<LayoutLocation> moveOfPiece(pieces.size());
    LayoutUnit tallest;
    LayoutUnit columnTop = contentTop;
    for (size_t i = 0; i < pieces.size(); i++) {
        size_t column = columnOfPiece[i];
        if (!i || column != columnOfPiece[i - 1]) {
            columnTop = column ? pieces[i].m_top : contentTop;
        }
        LayoutUnit dx = (columnWidth + gap) * (int)column;
        moveOfPiece[i] =
            LayoutLocation(isLtr ? dx : -dx, contentTop - columnTop);
        tallest = std::max(tallest, pieces[i].m_bottom - columnTop);
    }
    // A broken block goes with its first piece, and what is in it moves
    // against the block.
    auto moveOfBlock = [&](uint32_t block) {
        return block == noColumnBlock ? LayoutLocation()
                                      : moveOfPiece[blocks[block].m_firstPiece];
    };
    auto move = [](FrameBox* box, LayoutLocation to, LayoutLocation parent) {
        box->moveX(to.x() - parent.x());
        box->moveY(to.y() - parent.y());
    };
    for (const ColumnBlock& block : blocks) {
        LayoutLocation to = moveOfPiece[block.m_firstPiece];
        move(block.m_box, to, moveOfBlock(block.m_parent));
        LayoutUnit bottom;
        for (size_t i = block.m_firstPiece; i < block.m_endPiece; i++) {
            bottom = std::max(bottom, pieces[i].m_bottom + moveOfPiece[i].y());
        }
        block.m_box->setHeight(std::max(
            LayoutUnit(), bottom + block.m_trailing - block.m_top - to.y()));
    }
    for (size_t i = 0; i < pieces.size(); i++) {
        move(pieces[i].m_box, moveOfPiece[i], moveOfBlock(pieces[i].m_block));
    }

    frameBlockBoxRareData()->m_usedColumnCount =
        std::min<size_t>(used, std::numeric_limits<uint16_t>::max());
    return tallest;
}

void FrameBlockBox::paintBackgroundAndBorders(Canvas* canvas)
{
    FrameBox::paintBackgroundAndBorders(canvas);
    if (hasRareData() && frameBlockBoxRareData()->m_usedColumnCount > 1) {
        paintColumnRules(canvas);
    }
}

// Rules are drawn in the middle of each gap between two columns with
// content, over the height of the columns, above the background and borders
// of the container.
// https://drafts.csswg.org/css-multicol-1/#column-gaps-and-rules
// shortcut: groove, ridge, inset and outset rules are drawn solid; upgrade
// by sharing the border side painter.
void FrameBlockBox::paintColumnRules(Canvas* canvas)
{
    ComputedStyle* style = this->style();
    BorderValue rule = style->columnRule();
    if (!rule.hasBorderStyle()) {
        return;
    }
    LayoutUnit ruleWidth = rule.width().specifiedValue(LayoutUnit(), this);
    if (ruleWidth <= 0) {
        return;
    }
    LayoutUnit available = contentWidth();
    LayoutUnit gap, columnWidth;
    usedColumns(this, &gap, &columnWidth);
    size_t used = frameBlockBoxRareData()->m_usedColumnCount;

    canvas->save();
    canvas->setFillColor(style->columnRuleColor());
    bool isLtr = style->direction() == LtrDirectionValue;
    LayoutUnit top = borderTop() + paddingTop();
    LayoutUnit height = contentHeight();
    for (size_t i = 1; i < used; i++) {
        LayoutUnit edge = (columnWidth + gap) * (int)i - gap / 2;
        LayoutUnit center =
            isLtr ? borderLeft() + paddingLeft() + edge
                  : borderLeft() + paddingLeft() + available - edge;
        LayoutUnit x = center - ruleWidth / 2;
        switch (rule.style()) {
        case BorderStyleValue::DoubleBorderStyleValue: {
            LayoutUnit third = ruleWidth / 3;
            canvas->drawRect(LayoutRect(x, top, third, height));
            canvas->drawRect(
                LayoutRect(x + ruleWidth - third, top, third, height));
        } break;
        case BorderStyleValue::DottedBorderStyleValue:
        case BorderStyleValue::DashedBorderStyleValue: {
            LayoutUnit dash =
                rule.style() == BorderStyleValue::DottedBorderStyleValue
                    ? ruleWidth
                    : ruleWidth * 3;
            for (LayoutUnit y = top; y < top + height; y += dash * 2) {
                canvas->drawRect(LayoutRect(x, y, ruleWidth,
                                            std::min(dash, top + height - y)));
            }
        } break;
        default:
            canvas->drawRect(LayoutRect(x, top, ruleWidth, height));
            break;
        }
    }
    canvas->restore();
}
} // namespace Starfish
