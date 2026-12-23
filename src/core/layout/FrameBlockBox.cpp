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
#include "core/dom/Document.h"
#include "core/dom/HTMLBodyElement.h"
#include "core/dom/HTMLDialogElement.h"
#include "core/dom/Node.h"
#include "core/dom/Element.h"
#include "core/layout/FrameBlockBox.h"
#include "core/layout/FrameDocument.h"
#include "core/layout/FrameFlexibleBox.h"
#include "core/layout/FrameGridBox.h"
#include "core/layout/FrameInline.h"
#include "core/layout/FrameOptionBox.h"
#include "core/layout/FrameTableBox.h"
#include "core/layout/FrameTableCellBox.h"
#include "core/layout/FrameText.h"
#include "core/layout/StackingContext.h"
#include "core/page/Window.h"
#include "core/modules/canvas/Canvas.h"

namespace Starfish {

void* FrameBlockBoxRareData::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(FrameBlockBoxRareData));
    bool& typeInited = GCDescriptorCache<FrameBlockBoxRareData>::inited;
    GC_descr& descr = GCDescriptorCache<FrameBlockBoxRareData>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(FrameBlockBoxRareData)] = { 0 };
        FrameBlockBoxRareData::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(FrameBlockBoxRareData));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

LayoutUnit FrameBlockBox::scrollLeft()
{
    if (node()) {
        return node()->asElement()->scrollLeft(false);
    }
    return 0;
}

LayoutUnit FrameBlockBox::scrollTop()
{
    if (node()) {
        return node()->asElement()->scrollTop(false);
    }
    return 0;
}

class BlockFormattingContextBlock {
public:
    BlockFormattingContextBlock(Frame* frm, LayoutContext& ctx)
        : m_ctx(ctx)
        , m_needs(false)
    {
        if (frm->needToEstablishBlockFormattingContext()) {
            m_needs = true;
            m_ctx.establishBlockFormattingContext(frm->isNormalFlow());
        }
    }
    ~BlockFormattingContextBlock()
    {
        if (m_needs) {
            m_ctx.removeBlockFormattingContext();
        }
    }

    LayoutContext& m_ctx;
    bool m_needs;
};

void FrameBlockBox::computeContentWidth(LayoutContext& ctx, FrameBox* cb,
                                        LayoutUnit containgBlockContentWidth)
{
    if (needToEstablishKindsOfFormattingContext()) {
        if (!shouldLayout(ctx, Frame::ResolveWidth, cb)) {
            return;
        }
    } else if (canSkipOutOfFlowLayout(ctx, Frame::ResolveWidth, cb)) {
        return;
    }

    LayoutContextQuickLayoutStateMaker m(ctx, false);

    if (isFrameTableBox()) {
        FrameTableBox* tableBox = asFrameTableBox();
        tableBox->computeTableWidth(ctx);
    } else {
        LengthData offset = style()->offset();
        Length left = offset.left();
        Length right = offset.right();
        Length width = style()->width();
        LayoutUnit contentWidth;

        // css-sizing-4 5.1: with a preferred aspect ratio, an auto width
        // follows from a definite height instead of stretching or
        // shrinking to fit.
        Optional<LayoutUnit> widthFromRatio;
        double ratio = 0;
        if (width.isIntrinsicOrAuto()) {
            ratio = preferredAspectRatio();
            if (ratio && !widthIsStretchedByInsets()) {
                Optional<LayoutUnit> height = definiteContentHeight(ctx, cb);
                if (height) {
                    widthFromRatio =
                        contentWidthFromAspectRatio(ratio, height.value());
                }
            }
        }

        if (widthFromRatio) {
            contentWidth = widthFromRatio.value();
        } else if (width.isIntrinsicOrAuto()) {
            bool shouldComputeWithNormalBlockWidthRule =
                isNormalFlow() && !isAtomicInlineLevel() &&
                !width.isIntrinsic();
            LayoutUnit lastKnownWidth = containgBlockContentWidth - mbpWidth();
            if (isFlexItem()) {
                bool isColumnFlexDirection =
                    cb->asFrameFlexibleBox()->isColumnDirection();
                // CSS Flexbox 1 section 9.4: only stretch-aligned items
                // use the flex line's cross size; align-self overrides
                // the container's align-items.
                bool needToStrechWidth =
                    cb->style()->flexWrap() ==
                        FlexWrapValue::NoWrapFlexWrapValue &&
                    style()->alignSelf() == StretchAlignItemValue;

                shouldComputeWithNormalBlockWidthRule =
                    isColumnFlexDirection && needToStrechWidth;
                if (style()->flexShrink() == 0) {
                    lastKnownWidth = intMaxForLayoutUnit;
                }
            }

            if (width.isIntrinsic()) {
                contentWidth =
                    intrinsicContentWidth(ctx, width, lastKnownWidth);
            } else if (isAbsolutePositioned() && width.isAuto() &&
                       left.isSpecified() && right.isSpecified() &&
                       !(node() && node()->isHTMLButtonElement())) {
                LayoutUnit l =
                    left.specifiedValue(containgBlockContentWidth, this);
                LayoutUnit r =
                    right.specifiedValue(containgBlockContentWidth, this);
                LayoutUnit w =
                    std::max(LayoutUnit(0),
                             containgBlockContentWidth - l - r - mbpWidth());
                contentWidth = w;
            } else if (shouldComputeWithNormalBlockWidthRule) {
                LengthData margin = style()->margin();
                if (isFlexItem() &&
                    (margin.left().isAuto() || margin.right().isAuto())) {
                    PreferredWidthContext p(ctx, nullptr, this, this,
                                            lastKnownWidth);
                    p.computePreferredWidth();
                    contentWidth = p.preferredWidth();
                } else {
                    contentWidth = std::max(
                        containgBlockContentWidth - mbpWidth(), LayoutUnit(0));
                }
            } else {
                PreferredWidthContext p(ctx, nullptr, this, this,
                                        lastKnownWidth);
                p.computePreferredWidth();
                contentWidth = p.preferredWidth();
            }
        } else {
            contentWidth =
                width.specifiedValue(containgBlockContentWidth, this);
            contentWidth = contentWidthAfterApplyingBoxSizing(contentWidth);
        }

        if (ratio) {
            contentWidth = widthAfterApplyingAspectRatioConstraints(
                ctx, cb, ratio, contentWidth,
                containgBlockContentWidth - mbpWidth(),
                widthFromRatio.hasValue());
        }

        setContentWidthConsideringMinMaxWidths(ctx, contentWidth,
                                               containgBlockContentWidth);
    }
}

bool FrameBlockBox::isInsideRelativePositionedInline()
{
    if (node() && node()->renderingBoxParentNode()) {
        Node* nd = node()->renderingBoxParentNode();
        return nd->frame() != nullptr && nd->frame()->isFrameInline() &&
               nd->style()->position() == RelativePositionValue;
    }
    return false;
}

void FrameBlockBox::addToRelativePositionedBoxesIfNeeded(LayoutContext& ctx)
{
    if (isInFlowPositioned()) {
        ctx.addToRelativePositionedBoxes(this, true);
    }

    if (isInsideRelativePositionedInline()) {
        ctx.addToRelativePositionedBoxes(this, false);
    }
}

void FrameBlockBox::computeContentHeight(LayoutContext& ctx, FrameBox* cb)
{
    LayoutUnit top = paddingTop() + borderTop();
    LayoutUnit bottom = paddingBottom() + borderBottom();
    // A height given by the preferred aspect ratio keeps the children's
    // bottom margins inside, the way a specified height does.
    Length heightForMargins = style()->height();
    if (heightForMargins.isAuto() && preferredAspectRatio()) {
        heightForMargins = Length(Length::Fixed, 0);
    }
    MarginInfo marginInfo(top, bottom,
                          needToEstablishBlockFormattingContext() ||
                              isFrameDocument(),
                          heightForMargins);
    ctx.setMarginInfo(this, &marginInfo);

    // The content of a multi-column container was moved into its columns
    // after it was laid out, so it is laid out again rather than walked.
    if (needToEstablishKindsOfFormattingContext() &&
        !isMultiColumnContainer()) {
        if (!shouldLayout(ctx, LayoutWantToResolve::ResolveHeight, cb)) {
            bool isQuickLayout = ctx.isQuickLayout();
            bool skippedWalk = canSkipCleanSubtreeLayout(ctx);
            if (skippedWalk) {
                // Only what the parent reads back from the walk.
                if (isFrameTableCellBox() || isFlexItem() ||
                    isFrameButtonBox()) {
                    ctx.registerContentHeight(this, contentHeight());
                }
            } else {
                LayoutContextQuickLayoutStateMaker m(ctx, true);
                quickLayout(ctx);
            }
            if (blockContainer(this)->hasBlockFlow() ||
                blockContainer(this)
                    ->needToEstablishKindsOfFormattingContext()) {
                // Back out whatever relative offset the previous pass
                // applied - own or inherited from an enclosing relatively
                // positioned inline - before it is registered and applied
                // again below.
                if (isQuickLayout && (isInFlowPositioned() ||
                                      isInsideRelativePositionedInline())) {
                    ctx.applyInvertOffsetBeforeApplyingRelativePositionInQuickLayout(
                        this);
                }
                addToRelativePositionedBoxesIfNeeded(ctx);
            }
            // The walk's resetChildrenVerticalPositions() backed out the
            // relative offsets of the line boxes' children; re-registering
            // them here re-applies those offsets. A skipped walk left them
            // applied, so they must not be registered again.
            if (!skippedWalk) {
                addToRelativePositionedBoxes(ctx);
            }
            return;
        }
    } else if (canSkipOutOfFlowLayout(ctx, LayoutWantToResolve::ResolveHeight,
                                      cb)) {
        // Nothing to hand back to a containing block: an out-of-flow box
        // takes part in no margin collapsing and is not a flex item or table
        // cell.
        return;
    }

    // The content is laid out below; its registrations re-derive the bit.
    clearHasPositionedDescendantAnchoredAbove();

    LayoutContextQuickLayoutStateMaker m(ctx, false);

    if (isFrameTableBox()) {
        asFrameTableBox()->layoutTable(ctx);
    } else if (isFrameFlexibleBox()) {
        asFrameFlexibleBox()->layoutFlex(ctx);

        ctx.registerContentHeight(this, contentHeight());

        if (isAbsolutePositioned()) {
            Length height = style()->height();
            LengthData offset = style()->offset();
            Length top = offset.top();
            Length bottom = offset.bottom();
            if (height.isAuto() && top.isSpecified() && bottom.isSpecified()) {
                LayoutUnit parentHeight =
                    cb->contentHeight() + cb->paddingHeight();
                LayoutUnit t = top.specifiedValue(parentHeight, this);
                LayoutUnit b = bottom.specifiedValue(parentHeight, this);
                LayoutUnit contentHeight =
                    parentHeight - t - b - paddingHeight() - borderHeight();

                setContentHeightConsideringMinMaxHeights(ctx, contentHeight,
                                                         parentHeight);
            }
        }
    } else if (isFrameGridBox()) {
        asFrameGridBox()->layoutGrid(ctx);
        ctx.registerContentHeight(this, contentHeight());
    } else {
        LayoutUnit contentHeight;
        LayoutUnit parentHeight;
        Length height = style()->height();

        if (isMultiColumnContainer()) {
            contentHeight = layoutColumns(ctx);
        } else if (hasBlockFlow()) {
            contentHeight = layoutBlock(ctx);
        } else {
            contentHeight = layoutInline(ctx);
        }
        if (hasSizeContainment()) {
            contentHeight = 0;
        }

        if (!ctx.inComputingBasisSize() &&
            (isFrameTableCellBox() || isFlexItem() || isFrameButtonBox())) {
            ctx.registerContentHeight(this, contentHeight);
        }

        if (isAbsolutePositioned()) {
            LayoutUnit autoHeight = contentHeight;
            parentHeight = cb->contentHeight() + cb->paddingHeight();
            if (height.isAuto()) {
                LengthData offset = style()->offset();
                Length top = offset.top();
                Length bottom = offset.bottom();
                // css-sizing-4 5.1: the preferred aspect ratio decides an
                // auto height from the width, also against both insets,
                // unless that height is what gave the width.
                bool widthIsFromHeight = style()->width().isIntrinsicOrAuto() &&
                                         !widthIsStretchedByInsets();
                if (top.isSpecified() && bottom.isSpecified() &&
                    (!preferredAspectRatio() || widthIsFromHeight)) {
                    LayoutUnit t = top.specifiedValue(parentHeight, this);
                    LayoutUnit b = bottom.specifiedValue(parentHeight, this);
                    contentHeight =
                        parentHeight - t - b - paddingHeight() - borderHeight();
                } else {
                    contentHeight =
                        contentHeightWithAspectRatio(ctx, contentHeight);
                }
            } else {
                contentHeight = height.specifiedValue(parentHeight, this);
                contentHeight =
                    contentHeightAfterApplyingBoxSizing(contentHeight);
            }

            setContentHeightConsideringMinMaxHeights(
                ctx, contentHeight, parentHeight, true, autoHeight);
        } else {
            computeContentHeight(ctx, contentHeight);
        }
    }
    addToRelativePositionedBoxesIfNeeded(ctx);
}

void FrameBlockBox::computeContentHeight(LayoutContext& ctx,
                                         LayoutUnit contentHeight)
{
    LayoutUnit autoHeight = contentHeight;
    bool parentHasFixedHeight = ctx.parentHasFixedHeight(this);
    LayoutUnit parentHeight;
    if (parentHasFixedHeight) {
        parentHeight = ctx.parentFixedHeight(this);
    } else {
        parentHeight = contentHeight;
    }

    Length height = style()->height();
    if (ctx.frameDocument()->node()->asDocument()->inQuirksMode()) {
        if (node() && node()->isHTMLBodyElement() && height.isAuto()) {
            LayoutUnit contentHeightForQuirks = ctx.frameDocument()
                                                    ->node()
                                                    ->asDocument()
                                                    ->window()
                                                    ->innerHeight() -
                                                paddingHeight() -
                                                borderHeight() - marginHeight();
            if (contentHeightForQuirks > contentHeight) {
                parentHeight = ctx.frameDocument()
                                   ->node()
                                   ->asDocument()
                                   ->window()
                                   ->innerHeight();
                contentHeight = contentHeightForQuirks;
            }
        }
        if (!parentHasFixedHeight && height.isPercent()) {
            parentHasFixedHeight = true;
            parentHeight = ctx.parentFixedHeight(this, true);
        }
    }

    if (!parentHasFixedHeight && height.isPercent() && !isFlexItem()) {
        FrameBox* parent = containingBlock(this);
        float percent = height.percent();
        bool everyAscendentHavePercentBeforeMeetFixedMaxHeight = true;
        LayoutUnit fixedHeight;
        while (true) {
            auto parentHeight = parent->style()->height();
            auto parentMaxHeight = parent->style()->maxHeight();

            if (parentHeight.isPercent()) {
                percent *= parentHeight.percent();
            } else if (parentMaxHeight.isPercent()) {
                percent *= parentMaxHeight.percent();
            } else if (parentMaxHeight.isFixed()) {
                fixedHeight = parentMaxHeight.fixed();
                break;
            } else {
                everyAscendentHavePercentBeforeMeetFixedMaxHeight = false;
                break;
            }

            parent = containingBlock(parent);
            if (!parent) {
                everyAscendentHavePercentBeforeMeetFixedMaxHeight = false;
                break;
            }
        }
        if (percent && everyAscendentHavePercentBeforeMeetFixedMaxHeight &&
            fixedHeight < contentHeight) {
            parentHasFixedHeight = true;
            parentHeight = fixedHeight * percent;
        }
    }

    // This code ignores the percent for the grid itme.
    // Because the grid item don't need parent's height
    // to compute the height of the grid item.
    if (this->isGridItem() && height.isPercent()) {
        parentHeight = contentHeight;
    }

    if (height.isDefinite(parentHasFixedHeight)) {
        contentHeight = height.specifiedValue(parentHeight, this);
        contentHeight = contentHeightAfterApplyingBoxSizing(contentHeight);
    } else {
        contentHeight = contentHeightWithAspectRatio(ctx, contentHeight);
    }

    setContentHeightConsideringMinMaxHeights(ctx, contentHeight, parentHeight,
                                             parentHasFixedHeight, autoHeight);

    // CSS2 §17.5.3: the height of a cell is a minimum; its content, not
    // what overflows the content, still fits.
    if (isFrameTableCellBox() && autoHeight > this->contentHeight()) {
        setContentHeight(autoHeight);
    }
}

bool FrameBlockBox::hasInlineSizeContainment()
{
    return style()->containerType() != NormalContainerTypeValue &&
           !isAnonymous() && !isFrameTableCellBox();
}

bool FrameBlockBox::hasSizeContainment()
{
    return style()->containerType() == SizeContainerTypeValue &&
           hasInlineSizeContainment();
}

bool FrameBlockBox::widthIsStretchedByInsets()
{
    if (!isAbsolutePositioned() || !style()->width().isAuto() ||
        !style()->height().isAuto()) {
        return false;
    }
    LengthData offset = style()->offset();
    return offset.left().isSpecified() && offset.right().isSpecified();
}

LayoutUnit FrameBlockBox::contentHeightWithAspectRatio(LayoutContext& ctx,
                                                       LayoutUnit contentHeight)
{
    double ratio = preferredAspectRatio();
    if (!ratio) {
        return contentHeight;
    }

    // css-sizing-4 5.1: an auto height follows from the width through the
    // preferred aspect ratio. The automatic minimum size still lets the
    // content grow the box, unless it scrolls or has its own min-height.
    LayoutUnit ratioHeight =
        contentHeightFromAspectRatio(ratio, contentWidth());
    bool minHeightIsAuto = style()->minHeight().isAuto() ||
                           ctx.basisItemWithAutoMinHeight() == this;
    if (!minHeightIsAuto ||
        appliedOverflowY() >= OverflowValue::HiddenOverflow) {
        return ratioHeight;
    }
    return std::max(ratioHeight, contentHeight);
}

static LayoutLocation relativeLocation(LayoutContext& ctx, Frame* f,
                                       LayoutSize parentSize)
{
    LayoutUnit x = 0;
    LayoutUnit y = 0;
    LengthData offset = f->style()->offset();
    Length left = offset.left();
    Length right = offset.right();
    Length top = offset.top();
    Length bottom = offset.bottom();

    // left, right
    if (!left.isAuto() && !right.isAuto()) {
        if (f->style()->direction() == LtrDirectionValue) {
            x = left.specifiedValue(parentSize.width(), f);
        } else {
            x = -right.specifiedValue(parentSize.width(), f);
        }
    } else if (!left.isAuto()) {
        x = left.specifiedValue(parentSize.width(), f);
    } else if (!right.isAuto()) {
        x = -right.specifiedValue(parentSize.width(), f);
    }

    // NOTE: In latest css spec, relative position is decided after the size of
    // containing block is fixed with recursive calculation, while the position
    // is decided "before" the containing block's size is fixed in nodewebkit
    // or Chrome. we can compute percentage of top, bottom offset correctly
    // but, modern browsers(webkit, blink, gecko..) are not compute position
    // correctly yet we change implementations follow modern browsers

    // top, bottom
    /*
    // original code
    if (!top.isAuto() && !bottom.isAuto()) {
        y = top.specifiedValue(parentHeight);
    } else if (!top.isAuto() && bottom.isAuto()) {
        y = top.specifiedValue(parentHeight);
    } else if (top.isAuto() && !bottom.isAuto()) {
        y = -bottom.specifiedValue(parentHeight);
    }*/

    if (!top.isAuto() && !bottom.isAuto()) {
        y = ctx.specifiedVerticalValue(f, top);
    } else if (!top.isAuto()) {
        y = ctx.specifiedVerticalValue(f, top);
    } else if (!bottom.isAuto()) {
        y = -ctx.specifiedVerticalValue(f, bottom);
    }

    return LayoutLocation(x, y);
}

void LayoutContext::applyRelativePosition(FrameBox* box)
{
    if (box->style()->position() == PositionValue::StickyPositionValue) {
        // The sticky offset depends on scrollports laid out after this box,
        // so it is computed after layout; re-apply the one last computed.
        LayoutLocation loc = frameDocument()->stickyOffset(box);
        box->moveX(loc.x());
        box->moveY(loc.y());
        return;
    }

    FrameBox* bc = blockContainer(box);
    LayoutUnit parentWidth = bc->contentWidth();
    LayoutUnit parentHeight = bc->contentHeight();

    LayoutLocation loc =
        relativeLocation(*this, box, LayoutSize(parentWidth, parentHeight));

    box->moveX(loc.x());
    box->moveY(loc.y());
}

void LayoutContext::applyRelativePositionInlineCase(Frame* origin,
                                                    FrameBox* box)
{
    FrameBox* bc = blockContainer(origin);
    LayoutUnit parentWidth = bc->contentWidth();
    LayoutUnit parentHeight = bc->contentHeight();

    LayoutLocation loc =
        relativeLocation(*this, origin, LayoutSize(parentWidth, parentHeight));
    LengthData offset = box->style()->offset();

    if (offset.left().isAuto() && offset.right().isAuto()) {
        box->moveX(loc.x());
    }
    if (offset.top().isAuto() && offset.bottom().isAuto()) {
        box->moveY(loc.y());
    }
}

LayoutRect FrameBlockBox::computeVisibleRectForScroll()
{
    LayoutRect visibleRect =
        LayoutRect(borderLeft(), borderTop(), contentWidth() + paddingWidth(),
                   contentHeight() + paddingHeight());
    SkMatrix loc = SkMatrix::I();
    Frame::ComputeVisibleRectContext vctx(
        Frame::ComputeVisibleRectContext::Scrolling, this, loc, visibleRect);
    if (hasBlockFlow()) {
        Frame* child = firstChild();
        while (child) {
            child->computeVisibleRect(vctx);
            child = child->next();
        }
    } else {
        for (size_t i = 0; i < m_lineBoxes.size(); i++) {
            m_lineBoxes[i]->computeVisibleRect(vctx);
        }
    }

    return visibleRect;
}

static void collectUselessInlineBoxes(LayoutContext& ctx, FrameBox* f)
{
    auto& boxes = f->asInlineBoxLayoutParentBox()->boxes();
    for (size_t i = 0; i < boxes.size(); i++) {
        if (boxes[i]->isInlineTextBox()) {
            ctx.pushIntoInlineTextBoxPool(boxes[i]->asInlineTextBox());
        } else if (boxes[i]->isInlineBoxLayoutParentBox()) {
            collectUselessInlineBoxes(ctx, boxes[i]);
        } else {
            boxes[i]->setLayoutParent(boxes[i]->parent());
        }
    }

    if (f->isInlineNonReplacedBox()) {
        f->asInlineNonReplacedBox()->boxes().clear();
        ctx.pushIntoInlineNonReplacedBoxPool(f->asInlineNonReplacedBox());
    }
}

void FrameBlockBox::clearLineBoxes(LayoutContext& ctx)
{
    for (size_t i = 0; i < m_lineBoxes.size(); i++) {
        collectUselessInlineBoxes(ctx, m_lineBoxes[i]);
        ctx.pushIntoLineBoxPool(m_lineBoxes[i]);
    }

    m_lineBoxes.clear();
}

void FrameBlockBox::quickLayout(LayoutContext& ctx)
{
    invalidateScrollExtentOfContent();
    // The walk below re-registers every positioned descendant, which re-marks
    // this box if one is still anchored above it.
    clearHasPositionedDescendantAnchoredAbove();
    if (!needToEstablishKindsOfFormattingContext()) {
        Frame::quickLayout(ctx);
    }

    if (isFrameTableCellBox() || isFlexItem() || isFrameButtonBox()) {
        ctx.registerContentHeight(this, contentHeight());
    }

    if (hasBlockFlow()) {
        Frame* child = firstChild();
        while (child) {
            if (child->isFrameBox() && child->isInFlowPositioned()) {
                auto box = child->asFrameBox();
                bool dueToSelf = true;
                if (box->node() && box->node()->renderingBoxParentNode()) {
                    Node* nd = box->node()->renderingBoxParentNode();
                    if (nd->frame() && nd->frame()->isFrameInline() &&
                        nd->style()->position() == RelativePositionValue) {
                        dueToSelf = false;
                    }
                }

                ctx.applyInvertOffsetBeforeApplyingRelativePositionInQuickLayout(
                    box);
                ctx.addToRelativePositionedBoxes(box, dueToSelf);
            }

            if (child->needToEstablishKindsOfFormattingContext()) {
                child->layout(ctx, ResolveAll);
                if (child->isFrameBlockBox()) {
                    // clear remaining abs-postioned boxes
                    ctx.clearRegisteredAbsolutePositionedBoxes(
                        child->asFrameBlockBox());
                }
            } else if (child->isFrameBlockBox() &&
                       child->asFrameBlockBox()->canSkipCleanSubtreeLayout(
                           ctx)) {
                // What Frame::quickLayout would have done for it. Damage
                // flags deeper in the skipped subtree are left as they are:
                // a block clears its own at the start of its next layout(),
                // and they are only ever read through a containing block
                // that is being laid out.
                child->clearContentWidthDamaged();
                child->clearContentHeightDamaged();
                child->clearPaddingWidthDamaged();
                child->clearPaddingHeightDamaged();
            } else {
                child->quickLayout(ctx);
            }

            child = child->next();
        }
    } else {
        LineFormattingContext lCtx(this, ctx, true);
        for (size_t i = 0; i < m_lineBoxes.size(); i++) {
            if (i == m_lineBoxes.size() - 1) {
                lCtx.markIsLastLineBox();
            }
            m_lineBoxes[i]->quickInlineLayout(&lCtx);
            m_lineBoxes[i]->resetChildrenVerticalPositions(ctx);
            lCtx.computeVerticalProperties(m_lineBoxes[i], false);
            lCtx.registerInlineContent(m_lineBoxes[i], nullptr);
            m_lineBoxes[i]->coordinateVerticalProperties(&lCtx, 0);
        }
        addToRelativePositionedBoxes(ctx);
    }

    clearChildNeedsLayout(ctx);

    if (!needToEstablishKindsOfFormattingContext()) {
        ctx.layoutRegisteredAbsolutePositionedBoxes(this);
        ctx.layoutRegisteredRelativePositionedBoxes(this);
    }
}

static bool absolutePositionIgnorableFlexJustifyContentValue(
    JustifyContentValue value)
{
    if (value == JustifyContentValue::NormalJustifyContentValue ||
        value == JustifyContentValue::StartJustifyContentValue ||
        value == JustifyContentValue::FlexStartJustifyContentValue ||
        value == JustifyContentValue::SpaceBetweenJustifyContentValue) {
        return false;
    }
    return true;
}

void FrameBlockBox::layout(LayoutContext& ctx,
                           Frame::LayoutWantToResolve resolveWhat)
{
    invalidateScrollExtentOfContent();
    BlockFormattingContextBlock blockFormattingContextBlock(this, ctx);
    FrameBox* cb = containingBlock(this);
    LayoutUnit parentContentWidth = cb->contentWidth();

    // https://html.spec.whatwg.org/multipage/interactive-elements.html#dom-dialog-showmodal
    // https://html.spec.whatwg.org/multipage/interactive-elements.html#centered-alignment
    // When the dialog is center-aligned, assume that its parent is
    // frameDocument
    bool isDialogInShowModal = false;
    if (node() && node()->isHTMLDialogElement() &&
        node()->asHTMLDialogElement()->isInShowModal()) {
        cb = ctx.frameDocument();
        parentContentWidth = cb->contentWidth();
        isDialogInShowModal = true;
    }

    // Determine the horizontal margins and the width of this object.
    if (resolveWhat & Frame::LayoutWantToResolve::ResolveWidth) {
        clearContentWidthDamaged();
        DirectionValue parentDirection;
        if (isAbsolutePositioned()) {
            parentDirection = blockContainer(this)->style()->direction();
        } else {
            parentDirection = cb->style()->direction();
        }
        LayoutUnit oldContentWidth = contentWidth();

        computeBorderMarginPadding(ctx, parentContentWidth);

        if (isAbsolutePositioned()) {
            // 10.3.7 Absolutely positioned, non-replaced elements
            STARFISH_ASSERT(!isAnonymous());

            HorizontalInfoForAbsoluteBlockBox data =
                calHorizontalInfoRelativeToContainingBlock(ctx, cb);

            LengthData offset = style()->offset();
            Length left = offset.left();
            Length right = offset.right();
            Length width = style()->width();
            bool isPseudoElementFrame =
                (node() && node()->isElement() &&
                 node()->asElement()->isPseudoElement());

            if (left.isAuto() && right.isAuto()) {
                if (width.isAuto()) {
                    if (parentDirection == LtrDirectionValue) {
                        computeContentWidth(
                            ctx, cb, data.m_contentWidth - data.m_absX - x());
                    } else {
                        computeContentWidth(ctx, cb, x() + data.m_absX);
                    }
                } else {
                    computeContentWidth(ctx, cb, data.m_contentWidth);
                }

                if (parent()->isAnonymous() &&
                    parent()->parent()->isFrameFlexibleBox() &&
                    !parent()->isFlexItem()) {
                    moveToStaticPositionForAbsolutedPositionedBoxHorizontally(
                        this);
                } else {
                    if (parentDirection == LtrDirectionValue) {
                        moveX(FrameBox::marginLeft());
                    } else {
                        moveX(-FrameBox::width() - FrameBox::marginRight());
                    }
                }
            } else if (!left.isAuto() && !right.isAuto()) {
                computeContentWidth(ctx, cb, data.m_contentWidth);
                if (width.isAuto()) {
                    if (parent()->isAnonymous() &&
                        parent()->parent()->isFrameFlexibleBox() &&
                        !parent()->isFlexItem() && !isPseudoElementFrame &&
                        absolutePositionIgnorableFlexJustifyContentValue(
                            parent()->parent()->style()->justifyContent())) {
                        moveToStaticPositionForAbsolutedPositionedBoxHorizontally(
                            this);
                    } else {
                        setX(data.m_left + FrameBox::marginLeft() -
                             data.m_absX);
                    }
                } else {
                    computeHorizontalMargin(data.m_contentWidth - data.m_left -
                                                data.m_right,
                                            parentDirection);
                    LengthData margin = style()->margin();
                    Length marginLeft = margin.left();
                    Length marginRight = margin.right();
                    bool relativeToLeft = false;

                    if (marginLeft.isAuto() && marginRight.isAuto()) {
                        relativeToLeft = parentDirection ==
                                         DirectionValue::LtrDirectionValue;
                    } else if (marginLeft.isAuto()) {
                        relativeToLeft = false;
                    } else if (marginRight.isAuto()) {
                        relativeToLeft = true;
                    } else {
                        relativeToLeft = parentDirection ==
                                         DirectionValue::LtrDirectionValue;
                    }

                    if (relativeToLeft) {
                        setX(data.m_left + FrameBox::marginLeft() -
                             data.m_absX);
                    } else {
                        setX(parentContentWidth - FrameBox::width() -
                             data.m_right - FrameBox::marginRight() -
                             data.m_absX);
                    }
                }
            } else {
                if (width.isAuto()) {
                    computeContentWidth(ctx, cb,
                                        data.m_contentWidth - data.m_left -
                                            data.m_right);
                } else {
                    computeContentWidth(ctx, cb, data.m_contentWidth);
                }

                if (left.isSpecified()) {
                    setX(data.m_left + FrameBox::marginLeft() - data.m_absX);
                } else {
                    setX(data.m_contentWidth - data.m_right -
                         FrameBox::width() - FrameBox::marginRight() -
                         data.m_absX);
                }
            }
        } else {
            // 10.3.3 Block-level, non-replaced elements in normal flow
            // 10.3.5 Floating, non-replaced elements
            computeContentWidth(ctx, cb, parentContentWidth);
            if (isNormalFlow() && isBlockLevel() && !isFlexItem()) {
                computeHorizontalMargin(parentContentWidth, parentDirection);
            }
        }

        if (oldContentWidth != contentWidth()) {
            markContentWidthDamaged();
        } else {
            clearContentWidthDamaged();
        }
    }

    if (!(Frame::LayoutWantToResolve::ResolveHeight & resolveWhat)) {
        return;
    }

    clearContentHeightDamaged();
    LayoutUnit oldContentHeight = contentHeight();

    computeContentHeight(ctx, cb);

    if (oldContentHeight != contentHeight()) {
        markContentHeightDamaged();
    } else {
        clearContentHeightDamaged();
    }

    if (isFrameButtonBox()) {
        doAdditionalLayout(ctx);
    }

    if (isAbsolutePositioned()) {
        VerticalInfoForAbsoluteBlockBox data =
            calVerticalInfoRelativeToContainingBlock(ctx, cb);

        LengthData offset = style()->offset();
        Length top = offset.top();
        Length bottom = offset.bottom();

        if (isDialogInShowModal) {
            // Split the vertical space equally to top and bottom in the next
            // step
            top = Length(Length::Fixed, 0);
            bottom = Length(Length::Fixed, 0);
        }

        // 10.6.4 Absolutely positioned, non-replaced elements
        if (top.isAuto() && bottom.isAuto()) {
            // static location computed in normal flow processing
            if (parent()->isAnonymous() &&
                parent()->parent()->isFrameFlexibleBox() &&
                !parent()->isFlexItem()) {
                moveToStaticPositionForAbsolutedPositionedBoxVertically(this);
            } else {
                moveY(marginTop());
            }
        } else if (!top.isAuto() && bottom.isAuto()) {
            setY(data.m_top - data.m_absY + marginTop());
        } else if (top.isAuto() && !bottom.isAuto()) {
            setY(data.m_contentHeight - data.m_bottom - outerHeight() -
                 data.m_absY + marginTop());
        } else {
            computeVerticalMargin(data.m_contentHeight - data.m_top -
                                  data.m_bottom);
            setY(data.m_top - data.m_absY + marginTop());
        }
    }

    // layout absolute positioned blocks. The table does it for its cells,
    // after vertical-align has moved their content.
    if (!(ctx.inComputingBasisSize() || ctx.isModifiedStyleFlexItem(this) ||
          isFrameTableCellBox())) {
        ctx.layoutRegisteredAbsolutePositionedBoxes(this);
    }

    // layout relative positioned blocks
    ctx.layoutRegisteredRelativePositionedBoxes(this);

    if (m_flags.m_hasBiggerContentThanFrameWidth) {
        frameBlockBoxRareData()->m_scrollWidth = 0;
        m_flags.m_hasBiggerContentThanFrameWidth = false;
    }
    if (m_flags.m_hasBiggerContentThanFrameHeight) {
        frameBlockBoxRareData()->m_scrollHeight = 0;
        m_flags.m_hasBiggerContentThanFrameHeight = false;
    }

    // Once per pass: the flag stays raised until the pass's scroll-rect
    // update (or a scrollWidth/scrollHeight read) consumes it, so a block
    // laid out several times in a pass (flex measurements, table passes) is
    // registered on the first.
    if (!m_flags.m_needsToComputeScrollVisbleRect) {
        m_flags.m_needsToComputeScrollVisbleRect = true;
        ctx.registerBlockForScrollRectUpdate(this);
    }

    clearChildNeedsLayout(ctx);
    clearNeedsLayout(ctx);
}

bool FrameBlockBox::canSkipOutOfFlowLayout(LayoutContext& ctx,
                                           LayoutWantToResolve resolveWhat,
                                           FrameBox* cb)
{
    // An out-of-flow box is laid out again whenever its containing block is;
    // its geometry only depends on that block's padding box (which
    // shouldLayout checks) and its own clean subtree.
    return isAbsolutePositioned() && canSkipCleanSubtreeLayout(ctx) &&
           !shouldLayout(ctx, resolveWhat, cb);
}

bool FrameBlockBox::canSkipCleanSubtreeLayout(LayoutContext& ctx)
{
    if (needsLayout() || childNeedsLayout()) {
        return false;
    }
    // Viewport-relative geometry (percent lengths, position:fixed) inside the
    // subtree is resolved by the walk's shouldLayout checks.
    if (ctx.viewportWidthDamaged() || ctx.viewportHeightDamaged()) {
        return false;
    }
    // Measurement passes run with temporarily modified styles; their
    // results must be recomputed, never reused.
    if (ctx.inComputingBasisSize() || ctx.isModifiedStyleFlexItem(this)) {
        return false;
    }
    // A positioned descendant anchored above this box is repositioned by
    // that ancestor only if the walk registers it again.
    if (hasPositionedDescendantAnchoredAbove()) {
        return false;
    }
    // Table layout drives its parts' geometry from the table; leave it alone.
    if (isFrameTableObjectBox() || isFrameDocument()) {
        return false;
    }
    // An enclosing inline-level box or baseline-aligned flex item derives its
    // baseline from line ascenders that the walk of its content registers.
    if (ctx.isCollectingAscenders()) {
        return false;
    }
#if !defined(NDEBUG)
    // Suppressed options keep their pending layout for when they are drawn.
    // Only frames that participated in layout must now be clean.
    iterateChildFrameBoxOnCondition([](FrameBox* box) {
        if (box->isFrameOptionBox() &&
            box->asFrameOptionBox()->isLayoutSuppressed()) {
            return false;
        }
        STARFISH_ASSERT(!box->needsLayout());
        return true;
    });
#endif
    return true;
}

void FrameBlockBox::computeScrollRectIfNeeded()
{
    auto overflowX = appliedOverflowX();
    if (isFrameDocument()) {
        overflowX = OverflowValue::AutoOverflow;
    }
    auto overflowY = appliedOverflowY();
    if (isFrameDocument()) {
        overflowY = OverflowValue::AutoOverflow;
    }

    if (overflowX >= HiddenOverflow || overflowY >= HiddenOverflow) {
        updateScrollWidthAndHeightIfNeeds(overflowX, overflowY);
    }

    if (overflowX >= HiddenOverflow) {
        LayoutUnit* u;
        if (node()->isElement()) {
            u = &node()->asElement()->ensureRareElementMembers()->m_scrollLeft;
        } else {
            STARFISH_ASSERT(node()->isDocument());
            u = &asFrameDocument()->m_scrollLeft;
        }
        // The scrollport is the padding box, so the borders do not count.
        LayoutUnit scrollWidth = this->scrollWidth();
        LayoutUnit scrollportWidth = width() - borderWidth();
        if (*u > scrollWidth - scrollportWidth) {
            *u = scrollWidth - scrollportWidth;
            if (*u < 0) {
                *u = 0;
            }
        }
    } else {
        if (node() && node()->isElement() && node()->hasRareMembers()) {
            node()->asElement()->ensureRareElementMembers()->m_scrollLeft = 0;
        }
    }

    if (overflowY >= HiddenOverflow) {
        LayoutUnit* u;
        if (node()->isElement()) {
            u = &node()->asElement()->ensureRareElementMembers()->m_scrollTop;
        } else {
            STARFISH_ASSERT(node()->isDocument());
            u = &asFrameDocument()->m_scrollTop;
        }
        LayoutUnit scrollHeight = this->scrollHeight();
        LayoutUnit scrollportHeight = height() - borderHeight();
        if (*u > scrollHeight - scrollportHeight) {
            *u = scrollHeight - scrollportHeight;
            if (*u < 0) {
                *u = 0;
            }
        }
    } else {
        if (node() && node()->isElement() && node()->hasRareMembers()) {
            node()->asElement()->ensureRareElementMembers()->m_scrollTop = 0;
        }
    }
}

void FrameBlockBox::updateScrollWidthAndHeightIfNeeds()
{
    auto overflowX = appliedOverflowX();
    if (isFrameDocument()) {
        overflowX = OverflowValue::AutoOverflow;
    }
    auto overflowY = appliedOverflowY();
    if (isFrameDocument()) {
        overflowY = OverflowValue::AutoOverflow;
    }
    updateScrollWidthAndHeightIfNeeds(overflowX, overflowY);
}

void FrameBlockBox::updateScrollWidthAndHeightIfNeeds(OverflowValue overflowX,
                                                      OverflowValue overflowY)
{
    if (m_flags.m_needsToComputeScrollVisbleRect) {
        m_flags.m_needsToComputeScrollVisbleRect = false;

        if (isFrameDocument()) {
            overflowX = OverflowValue::AutoOverflow;
            overflowY = OverflowValue::AutoOverflow;
        }

        LayoutRect visibleRect = computeVisibleRectForScroll();
        LayoutUnit scrollWidth = visibleRect.width();
        if (visibleRect.x() < 0) {
            scrollWidth += visibleRect.x();
        }

        if (scrollWidth > contentWidth() + paddingWidth()) {
            m_flags.m_hasBiggerContentThanFrameWidth = true;
            ensureFrameBoxRareData();
            frameBlockBoxRareData()->m_scrollWidth = scrollWidth;
        }

        LayoutUnit scrollHeight = visibleRect.height();
        if (visibleRect.y() < 0) {
            scrollHeight += visibleRect.y();
        }

        if (scrollHeight > contentHeight() + paddingHeight()) {
            m_flags.m_hasBiggerContentThanFrameHeight = true;
            ensureFrameBoxRareData();
            frameBlockBoxRareData()->m_scrollHeight = scrollHeight;
        }
    }
}

InlineNonReplacedBox* FrameBlockBox::firstInlineNonReplacedBox(FrameInline* f)
{
    InlineNonReplacedBox* ret = nullptr;

    if (hasBlockFlow()) {
        Frame* child = firstChild();
        while (child) {
            if ((ret = child->firstInlineNonReplacedBox(f))) {
                return ret;
            }

            child = child->next();
        }
    } else {
        for (size_t i = 0; i < m_lineBoxes.size(); i++) {
            if ((ret = m_lineBoxes[i]->firstInlineNonReplacedBox(f))) {
                return ret;
            }
        }
    }

    return ret;
}

void FrameBlockBox::establishesStackingContextIfNeedsAndComputingPaintingFlags()
{
    FrameBox::establishesStackingContextIfNeedsAndComputingPaintingFlags();

    if (hasBlockFlow()) {
        Frame* child = firstChild();
        while (child) {
            child->establishesStackingContextIfNeedsAndComputingPaintingFlags();
            child = child->next();
        }
    } else {
        markSeenNormalFlowInline();
        for (size_t i = 0; i < m_lineBoxes.size(); i++) {
            m_lineBoxes[i]
                ->establishesStackingContextIfNeedsAndComputingPaintingFlags();
        }
    }
}

void FrameBlockBox::computeVisibleRectOfContent(
    Frame::ComputeVisibleRectContext& ctx)
{
    if (hasBlockFlow()) {
        Frame* child = firstChild();
        while (child) {
            child->computeVisibleRect(ctx);
            child = child->next();
        }
    } else {
        for (size_t i = 0; i < m_lineBoxes.size(); i++) {
            m_lineBoxes[i]->computeVisibleRect(ctx);
        }
    }
}

void FrameBlockBox::computeVisibleRect(Frame::ComputeVisibleRectContext& ctx)
{
    Frame::ComputeVisibleRectContextFragment f(ctx, this);

    if (!tryUniteVisibleRect(ctx)) {
        return;
    }

    // The scroll-rect walk runs after every layout pass, from the document
    // and from each laid-out scroll container, and it only reaches a subtree
    // whose box does not clip (tryUniteVisibleRect stops at overflow boxes),
    // so nothing between here and the source clips or scrolls what is
    // gathered below. When the matrix down to this box is a pure translation
    // the content's extent in this box's own space is therefore reusable as
    // a whole: keep it on the boxes the layout pass can skip (formatting
    // context roots and out-of-flow boxes), and rebuild it only after the box
    // has been laid out again. Table parts keep the per-leaf walk, and so
    // does an overflow:clip box, the one clipping box the walk enters: its
    // clip bound lives in the outer context only.
    if (ctx.purpose == Frame::ComputeVisibleRectContext::Scrolling &&
        !(ctx.tranformMatrix.getType() & ~SkMatrix::kTranslate_Mask) &&
        !isFrameTableObjectBox() && !isFrameDocument() &&
        !shouldApplyOverflow() &&
        (needToEstablishKindsOfFormattingContext() || isAbsolutePositioned())) {
        if (!hasCachedScrollExtentOfContent()) {
            LayoutRect extent;
            SkMatrix identity = SkMatrix::I();
            Frame::ComputeVisibleRectContext content(
                Frame::ComputeVisibleRectContext::Scrolling, ctx.sourceFrameBox,
                identity, extent);
            content.extendBySourcePadding = false;
            content.fragmentBoxStack.push_back(this);
            computeVisibleRectOfContent(content);
            setCachedScrollExtentOfContent(extent);
        }
        const LayoutRect& extent = cachedScrollExtentOfContent();
        if (!extent.isEmpty()) {
            ctx.uniteRect(extent);
        }
        return;
    }

    computeVisibleRectOfContent(ctx);
}

static bool isNonSelfCollapsingHeight(LayoutContext& ctx, FrameBlockBox* box,
                                      const Length& heightLength)
{
    // NOTE: In case of percentage height,
    // if containing blocks' height is fixed, the block is not
    // self-collapsing block.
    // TODO: should we handle the case : calc(100% - 100% + 10px)
    if (((heightLength.isPercent() && !heightLength.isZero()) ||
         (heightLength.isCalc() && !heightLength.isCalcAndLengthOfType())) &&
        ctx.parentHasFixedHeight(box)) {
        return true;
    }
    return false;
}

bool FrameBlockBox::isSelfCollapsingBlock(LayoutContext& ctx)
{
    if (needToEstablishBlockFormattingContext()) {
        return false;
    }

    if (!isNecessaryBlockBox()) {
        return true;
    }

    if (heightComputed()) {
        return false;
    }

    if (paddingHeight() || borderHeight()) {
        return false;
    }

    // The preferred aspect ratio gives an auto height its own extent.
    if (preferredAspectRatio()) {
        return false;
    }

    if (isNonSelfCollapsingHeight(ctx, this, style()->height()) ||
        isNonSelfCollapsingHeight(ctx, this, style()->minHeight())) {
        return false;
    }

    Length heightLength = style()->height();
    Length minHeightLength = style()->minHeight();
    if ((heightLength.isAuto() || heightLength.isZero()) &&
        (minHeightLength.isAuto() || minHeightLength.isZero())) {
        Frame* child = firstChild();
        while (child) {
            if (!child->isNormalFlow()) {
                child = child->next();
                continue;
            }
            if (!child->isSelfCollapsingBlock(ctx)) {
                return false;
            }
            child = child->next();
        }
        return true;
    }
    return false;
}

Frame* FrameBlockBox::hitTestChildrenWith(LayoutUnit x, LayoutUnit y,
                                          HitTestStage s)
{
    if (overflowClipExcludes(x, y)) {
        return nullptr;
    }

    Frame* result = nullptr;
    if (hasBlockFlow()) {
        Frame* child = lastChild();
        while (child) {
            LayoutUnit cx = x - child->asFrameBox()->x();
            LayoutUnit cy = y - child->asFrameBox()->y();
            result = child->hitTest(cx, cy, s);
            if (result) {
                return result;
            }
            child = child->previous();
        }
    } else {
        auto iterL = m_lineBoxes.rbegin();
        while (iterL != m_lineBoxes.rend()) {
            LineBox& b = **iterL;
            LayoutUnit cx = x - b.m_frameRect.x();
            LayoutUnit cy = y - b.m_frameRect.y();
            auto iter = b.m_boxes.rbegin();
            while (iter != b.m_boxes.rend()) {
                FrameBox* childBox = *iter;
                LayoutUnit cx2 = cx - childBox->x();
                LayoutUnit cy2 = cy - childBox->y();
                result = childBox->hitTest(cx2, cy2, s);
                if (result) {
                    return result;
                }
                iter++;
            }
            iterL++;
        }
    }

    return result;
}

Frame* FrameBlockBox::hitTest(LayoutUnit x, LayoutUnit y, HitTestStage stage)
{
    if (needToEstablishStackingContext()) {
        return nullptr;
    }

    if (style()->visibility() == VisibilityValue::HiddenVisibilityValue) {
        return nullptr;
    }

    LayoutUnit childX = x + scrollLeft();
    LayoutUnit childY = y + scrollTop();

    Frame* result = nullptr;
    if (isPositioned()) {
        if (stage == HitTestPositionedElements) {
            HitTestStage s = HitTestStage::HitTestPositionedElements;
            while (s != HitTestStageEnd) {
                result = hitTestChildrenWith(childX, childY, s);
                if (result) {
                    return result;
                }
                s = (HitTestStage)(s + 1);
            }
            return FrameBox::hitTest(x, y, stage);
        }
    } else if (isInlineLevel() || isFlexItem()) {
        if (stage == HitTestNormalFlowInline) {
            HitTestStage s = HitTestStage::HitTestPositionedElements;
            while (s != HitTestStageEnd) {
                result = hitTestChildrenWith(childX, childY, s);
                if (result) {
                    return result;
                }
                s = (HitTestStage)(s + 1);
            }
            return FrameBox::hitTest(x, y, stage);
        }
    } else if (isFloating()) {
        if (stage == HitTestNonPositionedFloats) {
            HitTestStage s = HitTestStage::HitTestPositionedElements;
            while (s != HitTestStageEnd) {
                result = hitTestChildrenWith(childX, childY, s);
                if (result) {
                    return result;
                }
                s = (HitTestStage)(s + 1);
            }
            return FrameBox::hitTest(x, y, stage);
        }
    } else {
        if (stage == HitTestNormalFlowBlock) {
            if (overflowClipExcludes(x, y)) {
                return nullptr;
            }
            if (hasBlockFlow()) {
                Frame* result = nullptr;
                Frame* child = lastChild();
                while (child) {
                    LayoutUnit cx = childX - child->asFrameBox()->x();
                    LayoutUnit cy = childY - child->asFrameBox()->y();
                    result = child->hitTest(cx, cy, stage);
                    if (result) {
                        return result;
                    }
                    child = child->previous();
                }

                return FrameBox::hitTest(x, y, stage);
            } else {
                return isAnonymous() ? nullptr : FrameBox::hitTest(x, y, stage);
            }
        } else {
            return hitTestChildrenWith(childX, childY, stage);
        }
    }
    return nullptr;
}

void* FrameBlockBox::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(FrameBlockBox));
    bool& typeInited = GCDescriptorCache<FrameBlockBox>::inited;
    GC_descr& descr = GCDescriptorCache<FrameBlockBox>::descr;
    if (!typeInited) {
        GC_word obj_bitmap[GC_BITMAP_SIZE(FrameBlockBox)] = { 0 };
        FrameBlockBox::fillGCDescriptor(obj_bitmap);
        descr = GC_make_descriptor(obj_bitmap, GC_WORD_LEN(FrameBlockBox));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

#ifdef STARFISH_ENABLE_TEST
void FrameBlockBox::dump(int depth)
{
    FrameBox::dump(depth);
    if (!hasBlockFlow()) {
        if (m_lineBoxes.size() && m_lineBoxes[0]->m_boxes.size()) {
            for (size_t i = 0; i < m_lineBoxes.size(); i++) {
                puts("");
                for (int k = 0; k < depth + 1; k++) {
                    printf("  ");
                }
                // print 'LineBox' keyword in blue for debugging readability
                printf("\033[0;34mLineBox\033[0m[%p][%g,%g,%g,%g]\n",
                       m_lineBoxes[i], (float)m_lineBoxes[i]->m_frameRect.x(),
                       (float)m_lineBoxes[i]->m_frameRect.y(),
                       (float)m_lineBoxes[i]->m_frameRect.width(),
                       (float)m_lineBoxes[i]->m_frameRect.height());

                LineBox& lb = *m_lineBoxes[i];
                for (size_t k = 0; k < lb.m_boxes.size(); k++) {
                    FrameBox* childBox = lb.m_boxes[k];
                    for (int j = 0; j < depth + 2; j++) {
                        printf("  ");
                    }
                    childBox->dump(depth + 3);
                    if (k != lb.m_boxes.size() - 1) {
                        puts("");
                    }
                }
            }
        }
    }
}
#endif
} // namespace Starfish
