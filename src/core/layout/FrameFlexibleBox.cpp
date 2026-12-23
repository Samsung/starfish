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
#include "Starfish.h"

#include "core/style/Style.h"
#include "core/style/ComputedStyle.h"
#include "core/dom/Node.h"
#include "core/layout/FrameFlexibleBox.h"
#include "core/layout/FrameTableBox.h"

namespace Starfish {

// CSS Flexbox sums the margin boxes of the items as they are, so a negative one
// gives its space to the others. FrameBox::outerWidth() and outerHeight() floor
// it at zero, which is for floats.
static LayoutUnit marginBoxWidth(const FrameBox* item)
{
    return item->width() + item->marginWidth();
}

static LayoutUnit marginBoxHeight(const FrameBox* item)
{
    return item->height() + item->marginHeight();
}

void* FrameFlexibleBox::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(FrameFlexibleBox));
    bool& typeInited = GCDescriptorCache<FrameFlexibleBox>::inited;
    GC_descr& descr = GCDescriptorCache<FrameFlexibleBox>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(FrameFlexibleBox)] = { 0 };
        FrameFlexibleBox::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(FrameFlexibleBox));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

FlexFormattingContext::FlexFormattingContext(
    LayoutContext& ctx, FrameFlexibleBox* container, LayoutUnit availableWidth,
    bool shouldRespectPercentageWidthOnComputingBasisSize)
    : m_layoutContext(ctx)
    , m_container(container)
    , m_isMainAxisInInlineAxis(m_container->isMainAxisInInlineAxis())
    , m_isLtrDirection(m_container->isLtrDirection())
    , m_isTtbDirection(m_container->isTtbDirection())
    , m_isSingleLine(m_container->isSingleLine())
    , m_shouldRespectPercentageWidthOnComputingBasisSize(
          shouldRespectPercentageWidthOnComputingBasisSize)
    , m_currentLineIdx(SIZE_MAX)
    , m_mainGap(0)
    , m_crossGap(0)
{
    addNewLine(); // Add initial line.
    computeAvailableSpace(availableWidth);

    LayoutUnit columnGap, rowGap;
    if (m_container->style()->columnGap().isSpecified()) {
        columnGap = m_container->style()->columnGap().specifiedValue(
            availableWidth, container->node());
    }
    if (m_container->style()->rowGap().isSpecified()) {
        LayoutUnit blockSize = m_isMainAxisInInlineAxis ? m_availableCrossSize
                                                        : m_availableMainSize;
        if (blockSize == intMaxForLayoutUnit) {
            blockSize = 0;
        }
        rowGap = m_container->style()->rowGap().specifiedValue(
            blockSize, container->node());
    }
    if (m_isMainAxisInInlineAxis) {
        m_mainGap = columnGap;
        m_crossGap = rowGap;
    } else {
        m_mainGap = rowGap;
        m_crossGap = columnGap;
    }
}

void FlexFormattingContext::computeAvailableSpace(LayoutUnit availableWidth)
{
    Length height = m_container->style()->height();
    bool parentHasFixedHeight =
        m_layoutContext.parentHasFixedHeight(m_container);
    LayoutUnit contentHeight = intMaxForLayoutUnit;

    if (height.isDefinite(parentHasFixedHeight)) {
        LayoutUnit parentContentHeight;
        if (parentHasFixedHeight) {
            parentContentHeight =
                m_layoutContext.parentFixedHeight(m_container);
        }
        contentHeight = height.specifiedValue(parentContentHeight, m_container);
        contentHeight =
            m_container->contentHeightAfterApplyingBoxSizing(contentHeight);
    } else if (height.isAuto() && m_container->isAbsolutePositioned()) {
        LengthData offset = m_container->style()->offset();
        Length top = offset.top();
        Length bottom = offset.bottom();
        if (top.isSpecified() && bottom.isSpecified()) {
            FrameBox* cb = containingBlock(m_container);
            LayoutUnit parentHeight = cb->contentHeight() + cb->paddingHeight();
            LayoutUnit t = top.specifiedValue(parentHeight, m_container);
            LayoutUnit b = bottom.specifiedValue(parentHeight, m_container);
            contentHeight = parentHeight - t - b -
                            m_container->paddingHeight() -
                            m_container->borderHeight();
        }
    }

    // css-sizing-4 5.1: the height the container's preferred aspect ratio
    // gives from its width is the space its items are laid out in.
    if (contentHeight == intMaxForLayoutUnit) {
        double ratio = m_container->preferredAspectRatio();
        if (ratio) {
            contentHeight = m_container->contentHeightFromAspectRatio(
                ratio, m_container->contentWidth());
        }
    }

    if (m_isMainAxisInInlineAxis) {
        m_availableMainSize = availableWidth;
        m_availableCrossSize = contentHeight;
    } else {
        m_availableMainSize = contentHeight;
        m_availableCrossSize = availableWidth;
    }
}

LayoutUnit FlexFormattingContext::basisSize(FrameBox* flexItem)
{
    auto cache = m_layoutContext.testBasisSizeCache(
        flexItem, m_isMainAxisInInlineAxis,
        m_isMainAxisInInlineAxis ? m_availableMainSize : m_availableCrossSize,
        m_shouldRespectPercentageWidthOnComputingBasisSize);
    if (cache) {
        return cache.value();
    }

    // Cross-pass reuse: computing the base size lays out the item's whole
    // subtree, so when nothing in the subtree is dirty and the measurement
    // inputs are unchanged since the previous layout pass, reuse that result.
    // A raised childNeedsLayout bit means a measurement (flex basis, grid
    // track sizing) has laid out frames below the item since its last final
    // layout and restored them to clean, so the tree holds geometry from
    // other inputs: the base size itself would still be right, but the
    // automatic-minimum floor applied to it afterwards
    // (FrameBox::heightAfterApplyingMinMaxHeights()) reads the item's current
    // content height and line boxes, so the subtree has to be laid out for
    // these inputs again.
    if (!flexItem->needsLayout() && !flexItem->childNeedsLayout()) {
        FlexItemMeasureMemo* memo = flexItem->flexItemMeasureMemo();
        FlexItemMeasureMemo::BasisEntry* entry =
            memo ? memo->findBasis(
                       m_availableMainSize, m_availableCrossSize,
                       m_shouldRespectPercentageWidthOnComputingBasisSize)
                 : nullptr;
        if (entry) {
            // Leave the item as the skipped measurement would have: see
            // FlexItemMeasureMemo::BasisEntry::m_contentHeight.
            if (entry->m_hasContentHeight) {
                flexItem->setContentHeight(entry->m_contentHeight);
            }
            m_layoutContext.registerToBasisSizeCache(
                flexItem,
                m_isMainAxisInInlineAxis ? m_availableMainSize
                                         : m_availableCrossSize,
                entry->m_seenPercent,
                m_shouldRespectPercentageWidthOnComputingBasisSize,
                entry->m_value);
            return entry->m_value;
        }
    }

    bool wasCleanBeforeMeasure = !flexItem->needsLayout();
    bool laidOutContentHeight = false;
    auto basisSize = m_container->basisSize(
        m_layoutContext, m_availableMainSize, m_availableCrossSize, flexItem,
        m_shouldRespectPercentageWidthOnComputingBasisSize,
        &laidOutContentHeight);
    if (wasCleanBeforeMeasure) {
        flexItem->clearNeedsLayoutIgnoringBasisComputation();
    }
    if (FlexItemMeasureMemo* measuredMemo = flexItem->flexItemMeasureMemo()) {
        measuredMemo->m_firstLine.m_valid = false;
    }

    flexItem->ensureFlexItemMeasureMemo()->storeBasis(
        m_availableMainSize, m_availableCrossSize,
        m_shouldRespectPercentageWidthOnComputingBasisSize, basisSize.second,
        basisSize.first, laidOutContentHeight, flexItem->contentHeight());

    m_layoutContext.registerToBasisSizeCache(
        flexItem,
        m_isMainAxisInInlineAxis ? m_availableMainSize : m_availableCrossSize,
        basisSize.second, m_shouldRespectPercentageWidthOnComputingBasisSize,
        basisSize.first);
    return basisSize.first;
}

// CSS Flexbox §4.5: Automatic Minimum Size of Flex Items.
// Returns the content-based size suggestion that should floor the item's
// hypothetical main size when its used min main-size is `auto` and it is not a
// scroll container in the main axis. Returns 0 when the automatic minimum does
// not apply (so callers can safely std::max() it).
//
// Without this floor, a flex-basis:0 item inside a container with an indefinite
// main size (e.g. an auto-height column flex container) collapses to 0 because
// there is no positive free space to grow into, leaving siblings stacked at the
// same position.
LayoutUnit FlexFormattingContext::automaticMinimumMainSize(FrameBox* flexItem)
{
    if (m_isMainAxisInInlineAxis) {
        if (!flexItem->style()->minWidth().isAuto() ||
            flexItem->appliedOverflowX() >= OverflowValue::HiddenOverflow) {
            return 0;
        }
    } else {
        // In the block axis the content-based keywords keep the automatic
        // minimum: only the caller knowing the auto height resolves them.
        if (!flexItem->style()->minHeight().isIntrinsicOrAuto() ||
            flexItem->appliedOverflowY() >= OverflowValue::HiddenOverflow) {
            return 0;
        }
    }

    // Computing the content size suggestion below lays out the item's whole
    // subtree; with nested flex containers that recursion multiplies at every
    // level, so reuse the result within this layout pass. Style and fonts are
    // stable for the lifetime of a LayoutContext, and the main size is always
    // indefinite on this path, so (item, cross size) identifies the result.
    auto cache = m_layoutContext.testFlexAutoMinMainSizeCache(
        flexItem, m_availableCrossSize,
        m_shouldRespectPercentageWidthOnComputingBasisSize);
    if (cache) {
        return cache.value();
    }

    // Cross-pass reuse, same reasoning as in basisSize(): the content size
    // suggestion is a function of the item's clean subtree and the available
    // cross size (the main size is always indefinite on this path).
    if (!flexItem->needsLayout()) {
        FlexItemMeasureMemo* memo = flexItem->flexItemMeasureMemo();
        FlexItemMeasureMemo::AutoMinEntry* entry =
            memo ? memo->findAutoMin(
                       m_availableCrossSize,
                       m_shouldRespectPercentageWidthOnComputingBasisSize)
                 : nullptr;
        if (entry) {
            m_layoutContext.registerToFlexAutoMinMainSizeCache(
                flexItem, m_availableCrossSize,
                m_shouldRespectPercentageWidthOnComputingBasisSize,
                entry->m_value);
            return entry->m_value;
        }
    }

    // The content size suggestion is the min-content size in the main axis. For
    // a column container the main axis is the block axis, so the result depends
    // on the item's cross size (its width). Per CSS Flexbox §9.2, a definite
    // cross size must be used here; only an auto-and-indefinite cross size
    // falls back to fit-content. A stretch-aligned item in a container with a
    // definite cross size has a definite (stretched) cross size, so measure at
    // that width/height. Otherwise the item (e.g. a nested flex container)
    // would be sized to its fit-content cross size, wrapping its text and
    // overstating the main size.
    bool didFixCrossSize = false;
    if (m_availableCrossSize != intMaxForLayoutUnit &&
        isStretchedAlongCrossAxis(flexItem)) {
        flexItem->computeBorderMarginPadding(m_layoutContext,
                                             m_availableCrossSize);
        bool contentBox = flexItem->style()->boxSizing() ==
                          BoxSizingValue::ContentBoxBoxSizingValue;
        LayoutUnit crossSize;
        if (m_isMainAxisInInlineAxis) {
            crossSize =
                m_availableCrossSize -
                (contentBox ? flexItem->mbpHeight() : flexItem->marginHeight());
        } else {
            crossSize =
                m_availableCrossSize -
                (contentBox ? flexItem->mbpWidth() : flexItem->marginWidth());
        }
        if (crossSize < 0) {
            crossSize = 0;
        }
        // The cross-axis size is auto here (required for stretch), so it is
        // safe to restore it to auto afterwards.
        if (m_isMainAxisInInlineAxis) {
            flexItem->style()->setHeight(
                Length(Length::Fixed, crossSize.toFloat()));
        } else {
            flexItem->style()->setWidth(
                Length(Length::Fixed, crossSize.toFloat()));
        }
        didFixCrossSize = true;
    }

    // Compute the content size suggestion by sizing the item with a content
    // flex basis. We call the base-size computation directly (not the cached
    // basisSize() wrapper) since the cache key does not include flex-basis.
    FlexBasisData savedBasis = flexItem->style()->flexBasis();
    flexItem->style()->setFlexBasis(FlexBasisData(FlexBasisData::Content));
    flexItem->markNeedsLayout();
    LayoutUnit contentSuggestion =
        m_container
            ->basisSize(m_layoutContext, m_availableMainSize,
                        m_availableCrossSize, flexItem,
                        m_shouldRespectPercentageWidthOnComputingBasisSize)
            .first;
    flexItem->style()->setFlexBasis(savedBasis);
    if (didFixCrossSize) {
        if (m_isMainAxisInInlineAxis) {
            flexItem->style()->setHeight(Length());
        } else {
            flexItem->style()->setWidth(Length());
        }
    }
    flexItem->markNeedsLayout();
    if (FlexItemMeasureMemo* measuredMemo = flexItem->flexItemMeasureMemo()) {
        measuredMemo->m_firstLine.m_valid = false;
    }
    // The regular basis-size cache entry for this item stays valid: it was
    // computed with the item's real style, which is fully restored above, and
    // the content-basis measurement itself registers nothing (it bypasses the
    // caching wrapper). Evicting it here would force every later basisSize()
    // call in this pass -- the flexible-length resolution loop queries it
    // repeatedly -- to re-lay out the item's whole subtree.

    if (contentSuggestion == intMaxForLayoutUnit) {
        flexItem->ensureFlexItemMeasureMemo()->storeAutoMin(
            m_availableCrossSize,
            m_shouldRespectPercentageWidthOnComputingBasisSize, 0);
        m_layoutContext.registerToFlexAutoMinMainSizeCache(
            flexItem, m_availableCrossSize,
            m_shouldRespectPercentageWidthOnComputingBasisSize, 0);
        return 0;
    }

    // §4.5: cap the content-based minimum by the specified size suggestion --
    // the item's preferred main size, when it is definite and not auto. The
    // container main size is indefinite on this path, so a percentage preferred
    // size is not definite and yields no cap (isDefinite(false)).
    Length preferredMain = m_isMainAxisInInlineAxis
                               ? flexItem->style()->width()
                               : flexItem->style()->height();
    if (!preferredMain.isAuto() && preferredMain.isDefinite(false)) {
        // BMP is needed for the box-sizing conversion below; basisSize()'s
        // MBPRestorer restores it to its pre-call state, so recompute it here.
        // Percentages resolve against the inline size, matching the base used
        // for the same call in computeMainSize().
        flexItem->computeBorderMarginPadding(
            m_layoutContext, m_isMainAxisInInlineAxis ? m_availableMainSize
                                                      : m_availableCrossSize);
        LayoutUnit specified =
            preferredMain.specifiedValue(m_availableMainSize, m_container);
        specified =
            m_isMainAxisInInlineAxis
                ? flexItem->contentWidthAfterApplyingBoxSizing(specified)
                : flexItem->contentHeightAfterApplyingBoxSizing(specified);
        contentSuggestion = std::min(contentSuggestion, specified);
    }

    flexItem->ensureFlexItemMeasureMemo()->storeAutoMin(
        m_availableCrossSize,
        m_shouldRespectPercentageWidthOnComputingBasisSize, contentSuggestion);

    m_layoutContext.registerToFlexAutoMinMainSizeCache(
        flexItem, m_availableCrossSize,
        m_shouldRespectPercentageWidthOnComputingBasisSize, contentSuggestion);
    return contentSuggestion;
}

// Mirrors the stretch determination in computeCrossSize(): an item stretches
// along the cross axis when align-self is stretch, its cross-axis size is auto,
// and its cross-axis margins are not auto.
bool FlexFormattingContext::isStretchedAlongCrossAxis(FrameBox* flexItem)
{
    if (flexItem->style()->alignSelf() != StretchAlignItemValue) {
        return false;
    }
    LengthData margin = flexItem->style()->margin();
    if (m_isMainAxisInInlineAxis) {
        return flexItem->style()->height().isAuto() && !margin.top().isAuto() &&
               !margin.bottom().isAuto();
    }
    return flexItem->style()->width().isAuto() && !margin.left().isAuto() &&
           !margin.right().isAuto();
}

void FlexFormattingContext::clearBasisSizeFromCache(FrameBox* flexItem)
{
    m_layoutContext.unregisterToBasisSizeCache(
        flexItem,
        m_isMainAxisInInlineAxis ? m_availableMainSize : m_availableCrossSize);
}

void FlexFormattingContext::computeMainSize()
{
    std::vector<FrameBox*> orderedFlexItems = m_container->orderedFlexItems();
    LayoutUnit lineMainSize;
    LayoutUnit maxMainSize = 0;

    auto iter = orderedFlexItems.begin();

    while (iter != orderedFlexItems.end()) {
        FlexLine& flexLine = m_flexLines[m_currentLineIdx];
        std::vector<FrameBox*>& flexItems = flexLine.m_flexItems;
        FrameBox* flexItem = *iter;
        LayoutUnit mainSize = basisSize(flexItem);
        LayoutUnit requiredMainSizeForItemInFlexLine;

        STARFISH_ASSERT(mainSize != intMaxForLayoutUnit);

        // When the container's main size is indefinite, flexible lengths cannot
        // grow into free space, so the hypothetical main size must be floored
        // by the item's automatic minimum size (CSS Flexbox §4.5). Otherwise a
        // flex-basis:0 item collapses to 0 and siblings overlap.
        if (m_availableMainSize == intMaxForLayoutUnit) {
            mainSize = std::max(mainSize, automaticMinimumMainSize(flexItem));
        }

        if (m_isMainAxisInInlineAxis) {
            flexItem->computeBorderMarginPadding(m_layoutContext,
                                                 m_availableMainSize);
            flexItem->setContentWidthConsideringMinMaxWidths(
                m_layoutContext, mainSize, m_availableMainSize);

            requiredMainSizeForItemInFlexLine = marginBoxWidth(flexItem);
        } else {
            flexItem->computeBorderMarginPadding(m_layoutContext,
                                                 m_availableCrossSize);
            bool parentHasFixedHeight =
                m_layoutContext.parentHasFixedHeight(flexItem);

            flexItem->setContentHeightConsideringMinMaxHeights(
                m_layoutContext, mainSize, m_availableMainSize,
                parentHasFixedHeight);

            requiredMainSizeForItemInFlexLine = marginBoxHeight(flexItem);
        }

        if (flexItems.size()) {
            requiredMainSizeForItemInFlexLine += m_mainGap;
        }

        bool canPlaceToFlexLine =
            (lineMainSize + requiredMainSizeForItemInFlexLine <=
             m_availableMainSize);
        if (m_isSingleLine || (lineMainSize == 0) || canPlaceToFlexLine) {
            if (flexItems.size() > 0) {
                lineMainSize += m_mainGap;
                flexLine.m_sumOfMainGapInComputeMainSize += m_mainGap;
            }
            flexItems.push_back(flexItem);
            if (m_isMainAxisInInlineAxis) {
                lineMainSize += marginBoxWidth(flexItem);
            } else {
                lineMainSize += marginBoxHeight(flexItem);
            }
        } else {
            // Add new flexLine and Retry to put this flexitem on new flexLine.
            maxMainSize = std::max(maxMainSize, lineMainSize);
            flexLine.m_lineWidth = lineMainSize;
            addNewLine();
            lineMainSize = 0;
            continue;
        }

        iter++;
    }

    FlexLine& flexLine = m_flexLines[m_currentLineIdx];
    std::vector<FrameBox*>& flexItems = flexLine.m_flexItems;
    if (flexItems.size() == 0) {
        m_currentLineIdx--;
    } else {
        maxMainSize = std::max(maxMainSize, lineMainSize);
        flexLine.m_lineWidth = lineMainSize;
    }

    if (!m_isMainAxisInInlineAxis) {
        m_container->computeContentHeight(
            m_layoutContext,
            m_container->hasSizeContainment() ? LayoutUnit(0) : maxMainSize);
        if (m_availableMainSize == intMaxForLayoutUnit) {
            m_availableMainSize = m_container->contentHeight();
        }
    }
    STARFISH_ASSERT(m_availableMainSize != intMaxForLayoutUnit);
}

bool FlexFormattingContext::isMainSizeFlexible(FrameBox* flexItem,
                                               bool usingGrowFactor)
{
    if (usingGrowFactor) {
        if (flexItem->style()->flexGrow() == 0) {
            return false;
        } else {
            if (m_isMainAxisInInlineAxis) {
                if (basisSize(flexItem) > flexItem->contentWidth()) {
                    return false;
                }
            } else {
                if (basisSize(flexItem) > flexItem->contentHeight()) {
                    return false;
                }
            }
        }
    } else {
        if (flexItem->style()->flexShrink() == 0) {
            return false;
        } else {
            if (m_isMainAxisInInlineAxis) {
                if (basisSize(flexItem) < flexItem->contentWidth()) {
                    return false;
                }
            } else {
                if (basisSize(flexItem) < flexItem->contentHeight()) {
                    return false;
                }
            }
        }
    }

    return true;
}

LayoutUnit FlexFormattingContext::sumOfUsedupMainSize(
    std::vector<FrameBox*>& flexItems, std::vector<bool> isFrozens)
{
    LayoutUnit usedupMainSize;
    for (size_t i = 0; i < flexItems.size(); i++) {
        FrameBox* flexItem = flexItems[i];
        if (isFrozens[i]) {
            if (m_isMainAxisInInlineAxis) {
                usedupMainSize += marginBoxWidth(flexItem);
            } else {
                usedupMainSize += marginBoxHeight(flexItem);
            }
        } else {
            if (m_isMainAxisInInlineAxis) {
                usedupMainSize += basisSize(flexItem) + flexItem->mbpWidth();
            } else {
                usedupMainSize += basisSize(flexItem) + flexItem->mbpHeight();
            }
        }
    }

    return usedupMainSize;
}

void FlexFormattingContext::applyFlexFactor()
{
    if (m_container->lineClamp()) {
        return;
    }

    size_t lines = m_currentLineIdx + 1;
    enum Violations {
        None,
        Min,
        Max,
    };

    for (size_t i = 0; i < lines; i++) {
        FlexLine& flexLine = m_flexLines[i];
        std::vector<FrameBox*>& flexItems = flexLine.m_flexItems;
        std::vector<bool> isFrozens;
        std::vector<Violations> violations;
        LayoutUnit lineWidth = flexLine.m_lineWidth;
        if (lineWidth == m_availableMainSize) {
            continue;
        }

        bool usingGrowFactor = lineWidth < m_availableMainSize;
        bool isAllFrozen = true;
        isFrozens.resize(flexItems.size());
        violations.resize((flexItems.size()));

        for (size_t j = 0; j < flexItems.size(); j++) {
            FrameBox* flexItem = flexItems[j];

            if (!isMainSizeFlexible(flexItem, usingGrowFactor)) {
                isFrozens[j] = true;
            }
            isAllFrozen &= isFrozens[j];
        }

        LayoutUnit initialFreeSpace =
            m_availableMainSize - sumOfUsedupMainSize(flexItems, isFrozens);
        initialFreeSpace -= flexLine.m_sumOfMainGapInComputeMainSize;

        LayoutUnit remainingFreeSpace = initialFreeSpace;
        // Rows need none of this: the automatic minimum of their items is
        // the min-content width (css-flexbox-1 4.5), not just the first line.
        if (remainingFreeSpace < 0 && !m_isMainAxisInInlineAxis) {
            bool hasNonOverflowVisibleItem = false;
            bool everyItemHaveNonLengthFlexBasis = true;
            for (size_t j = 0; j < flexItems.size(); j++) {
                if (flexItems[j]->appliedOverflowY() >=
                    OverflowValue::HiddenOverflow) {
                    hasNonOverflowVisibleItem = true;
                }
                everyItemHaveNonLengthFlexBasis &=
                    !flexItems[j]->style()->flexBasis().isWidth();
            }
            if (hasNonOverflowVisibleItem && everyItemHaveNonLengthFlexBasis) {
                for (size_t j = 0; j < flexItems.size(); j++) {
                    if (flexItems[j]->appliedOverflowY() <
                        OverflowValue::HiddenOverflow) {
                        isFrozens[j] = true;
                        isAllFrozen &= isFrozens[j];
                    }
                }
            }
        }

        while (!isAllFrozen) {
            LayoutUnit unclampedSize;
            LayoutUnit clampedSize;
            float sumOfFactor = 0;
            LayoutUnit scaledFlexShrinkFactor;

            for (size_t j = 0; j < flexItems.size(); j++) {
                FrameBox* flexItem = flexItems[j];
                if (isFrozens[j]) {
                    continue;
                }

                if (usingGrowFactor) {
                    sumOfFactor += flexItem->style()->flexGrow();
                } else {
                    sumOfFactor += flexItem->style()->flexShrink();
                    scaledFlexShrinkFactor +=
                        flexItem->style()->flexShrink() * basisSize(flexItem);
                }
            }

            if (sumOfFactor < 1) {
                if (remainingFreeSpace > 0) {
                    remainingFreeSpace =
                        std::min(LayoutUnit(initialFreeSpace * sumOfFactor),
                                 remainingFreeSpace);
                } else {
                    remainingFreeSpace =
                        std::max(LayoutUnit(initialFreeSpace * sumOfFactor),
                                 remainingFreeSpace);
                }
            }

            if (remainingFreeSpace != 0) {
                for (size_t j = 0; j < flexItems.size(); j++) {
                    FrameBox* flexItem = flexItems[j];
                    if (isFrozens[j]) {
                        continue;
                    }

                    LayoutUnit targetMainSize, mainSize;
                    LayoutUnit flexItemBasisSize = basisSize(flexItem);
                    if (usingGrowFactor) {
                        float factor = flexItem->style()->flexGrow();
                        if (factor != 0) {
                            targetMainSize =
                                flexItemBasisSize +
                                (factor / sumOfFactor) * remainingFreeSpace;
                        }
                    } else {
                        float factor = flexItem->style()->flexShrink();
                        if (factor != 0) {
                            if (scaledFlexShrinkFactor != 0) {
                                targetMainSize = flexItemBasisSize +
                                                 (factor * flexItemBasisSize /
                                                  scaledFlexShrinkFactor) *
                                                     remainingFreeSpace;
                            } else {
                                targetMainSize =
                                    flexItemBasisSize +
                                    (factor / sumOfFactor) * remainingFreeSpace;
                            }
                        }
                    }

                    // shortcut: shrunk sizes still round up to whole pixels,
                    // drop once the auto minimum size (#min-size-auto) also
                    // applies to definite main sizes.
                    if (!usingGrowFactor) {
                        targetMainSize = std::ceil(targetMainSize.toDouble());
                    }

                    unclampedSize += targetMainSize;

                    // CSS Flexbox §9.7.4: while fixing min/max violations the
                    // item's content-box size is also floored at zero. Shrink
                    // factors can drive the target below zero when the line
                    // overflows the container; using it as-is would leave the
                    // box with a negative height/width.
                    LayoutUnit usedMainSize =
                        std::max(targetMainSize, LayoutUnit(0));

                    if (m_isMainAxisInInlineAxis) {
                        flexItem->setContentWidthConsideringMinMaxWidths(
                            m_layoutContext, usedMainSize, m_availableMainSize);
                        mainSize = flexItem->contentWidth();
                    } else {
                        flexItem->setContentHeightConsideringMinMaxHeights(
                            m_layoutContext, usedMainSize, m_availableMainSize);
                        mainSize = flexItem->contentHeight();
                    }

                    if (mainSize != flexItemBasisSize) {
                        clearBasisSizeFromCache(flexItem);
                    }

                    clampedSize += mainSize;

                    if (targetMainSize > mainSize) {
                        violations[j] = Max;
                    } else if (targetMainSize < mainSize) {
                        violations[j] = Min;
                    } else {
                        violations[j] = None;
                    }
                }
            }

            isAllFrozen = true;
            if (clampedSize != unclampedSize) {
                bool shouldMinFreeze = clampedSize > unclampedSize;
                for (size_t j = 0; j < flexItems.size(); j++) {
                    FrameBox* flexItem = flexItems[j];
                    if (isFrozens[j]) {
                        continue;
                    }

                    if ((shouldMinFreeze && violations[j] == Min) ||
                        (!shouldMinFreeze && violations[j] == Max)) {
                        isFrozens[j] = true;
                    } else {
                        isAllFrozen = false;
                    }
                }
            }

            if (!isAllFrozen) {
                sumOfFactor = 0;
                scaledFlexShrinkFactor = 0;
                remainingFreeSpace = m_availableMainSize -
                                     sumOfUsedupMainSize(flexItems, isFrozens);
                remainingFreeSpace -= flexLine.m_sumOfMainGapInComputeMainSize;
            }
        }
    }
}

void FlexFormattingContext::resolveMainMargin()
{
    size_t lines = m_currentLineIdx + 1;

    for (size_t i = 0; i < lines; i++) {
        FlexLine& flexLine = m_flexLines[i];
        std::vector<FrameBox*>& flexItems = flexLine.m_flexItems;
        LayoutUnit sumOfMainSize;
        size_t autoMarginCnt = 0;

        for (size_t j = 0; j < flexItems.size(); j++) {
            FrameBox* flexItem = flexItems[j];
            if (m_isMainAxisInInlineAxis) {
                LengthData margin = flexItem->style()->margin();
                if (sumOfMainSize <= m_availableMainSize &&
                    margin.left().isAuto()) {
                    autoMarginCnt++;
                }
                sumOfMainSize += marginBoxWidth(flexItem);
                if (sumOfMainSize <= m_availableMainSize &&
                    margin.right().isAuto()) {
                    autoMarginCnt++;
                }
            } else {
                LengthData margin = flexItem->style()->margin();
                if (sumOfMainSize <= m_availableMainSize &&
                    margin.top().isAuto()) {
                    autoMarginCnt++;
                }
                sumOfMainSize += marginBoxHeight(flexItem);
                if (sumOfMainSize <= m_availableMainSize &&
                    margin.bottom().isAuto()) {
                    autoMarginCnt++;
                }
            }
        }

        bool canResolve =
            m_availableMainSize >
            sumOfMainSize + flexLine.m_sumOfMainGapInComputeMainSize;

        if (canResolve && autoMarginCnt > 0) {
            LayoutUnit margin = (m_availableMainSize - sumOfMainSize -
                                 flexLine.m_sumOfMainGapInComputeMainSize) /
                                autoMarginCnt;

            for (size_t j = 0; j < flexItems.size(); j++) {
                FrameBox* flexItem = flexItems[j];
                if (m_isMainAxisInInlineAxis) {
                    LengthData marginL = flexItem->style()->margin();
                    if (marginL.left().isAuto()) {
                        flexItem->setMarginLeft(margin);
                        sumOfMainSize += margin;
                        autoMarginCnt--;
                    }

                    if (autoMarginCnt > 0 && marginL.right().isAuto()) {
                        flexItem->setMarginRight(margin);
                        sumOfMainSize += margin;
                        autoMarginCnt--;
                    }
                } else {
                    LengthData marginL = flexItem->style()->margin();
                    if (marginL.top().isAuto()) {
                        flexItem->setMarginTop(margin);
                        sumOfMainSize += margin;
                        autoMarginCnt--;
                    }

                    if (autoMarginCnt > 0 && marginL.bottom().isAuto()) {
                        flexItem->setMarginBottom(margin);
                        sumOfMainSize += margin;
                        autoMarginCnt--;
                    }
                }

                if (autoMarginCnt == 0) {
                    break;
                }
            }
        }
    }
}

void FlexFormattingContext::applyJustifyContent()
{
    size_t lines = m_currentLineIdx + 1;

    for (size_t i = 0; i < lines; i++) {
        FlexLine& flexLine = m_flexLines[i];
        std::vector<FrameBox*>& flexItems = flexLine.m_flexItems;
        LayoutUnit sumOfMainSize;

        for (size_t j = 0; j < flexItems.size(); j++) {
            FrameBox* flexItem = flexItems[j];
            if (m_isMainAxisInInlineAxis) {
                sumOfMainSize += marginBoxWidth(flexItem);
            } else {
                sumOfMainSize += marginBoxHeight(flexItem);
            }
        }

        sumOfMainSize += flexLine.m_sumOfMainGapInComputeMainSize;

        LayoutUnit offset;
        LayoutUnit separator;
        JustifyContentValue justifyContent =
            m_container->style()->justifyContent();
        switch (justifyContent) {
        case JustifyContentValue::NormalJustifyContentValue:
        case JustifyContentValue::StartJustifyContentValue:
        case JustifyContentValue::FlexStartJustifyContentValue:
        case JustifyContentValue::StretchJustifyContentValue:
            break;
        case JustifyContentValue::EndJustifyContentValue:
        case JustifyContentValue::FlexEndJustifyContentValue:
            offset = m_availableMainSize - sumOfMainSize;
            break;
        case JustifyContentValue::CenterJustifyContentValue:
            offset = (m_availableMainSize - sumOfMainSize) / 2;
            break;
        case JustifyContentValue::SpaceAroundJustifyContentValue:
            if (m_availableMainSize > sumOfMainSize) {
                offset = (m_availableMainSize - sumOfMainSize) /
                         (flexItems.size() * 2);
                separator = 2 * offset;
            } else {
                offset = (m_availableMainSize - sumOfMainSize) / 2;
            }
            break;
        case JustifyContentValue::SpaceBetweenJustifyContentValue:
            if (flexItems.size() > 1 && m_availableMainSize > sumOfMainSize) {
                separator = (m_availableMainSize - sumOfMainSize) /
                            (flexItems.size() - 1);
            }
            break;
        }

        if (m_isMainAxisInInlineAxis) {
            if (m_isLtrDirection) {
                LayoutUnit x = offset + m_container->borderLeft() +
                               m_container->paddingLeft();
                for (size_t j = 0; j < flexItems.size(); j++) {
                    FrameBox* flexItem = flexItems[j];
                    flexItem->setX(x + flexItem->marginLeft());
                    x += marginBoxWidth(flexItem) + separator + m_mainGap;
                }
            } else {
                LayoutUnit x = m_availableMainSize - offset +
                               m_container->borderLeft() +
                               m_container->paddingLeft();
                for (size_t j = 0; j < flexItems.size(); j++) {
                    FrameBox* flexItem = flexItems[j];
                    flexItem->setX(x - marginBoxWidth(flexItem) +
                                   flexItem->marginLeft());
                    x -= marginBoxWidth(flexItem) + separator + m_mainGap;
                }
            }
        } else {
            if (m_isTtbDirection) {
                LayoutUnit y = offset + m_container->borderTop() +
                               m_container->paddingTop();
                for (size_t j = 0; j < flexItems.size(); j++) {
                    FrameBox* flexItem = flexItems[j];
                    flexItem->setY(y + flexItem->marginTop());
                    y += marginBoxHeight(flexItem) + separator + m_mainGap;
                }
            } else {
                LayoutUnit y = m_availableMainSize - offset +
                               m_container->borderTop() +
                               m_container->paddingTop();
                for (size_t j = 0; j < flexItems.size(); j++) {
                    FrameBox* flexItem = flexItems[j];
                    flexItem->setY(y - marginBoxHeight(flexItem) +
                                   flexItem->marginTop());
                    y -= marginBoxHeight(flexItem) + separator + m_mainGap;
                }
            }
        }
    }
}

void FlexFormattingContext::layoutMain()
{
    computeMainSize();
    applyFlexFactor();
    resolveMainMargin();
    applyJustifyContent();
}

bool FlexFormattingContext::doesParticipateInFlexFormattingContext(
    Frame* flexItem)
{
    if (flexItem->isFrameBlockBox() && flexItem->isAnonymous()) {
        FrameBlockBox* blockBox = flexItem->asFrameBlockBox();
        Frame* c = blockBox->firstChild();
        while (c) {
            if (!c->isAbsolutePositioned() &&
                !(c->isFrameText() &&
                  c->asFrameText()->text()->containsOnlyWhitespace())) {
                return true;
            }

            c = c->next();
        }

        return false;
    }

    return true;
}

Optional<LayoutUnit> FlexFormattingContext::firstLineBoxYPosition(
    FrameBox* flexItem) const
{
    auto it = m_firstLineBoxYPositions.find(flexItem);
    if (it == m_firstLineBoxYPositions.end()) {
        return Optional<LayoutUnit>();
    }

    return it->second;
}

struct MainSizeFixer {
    MainSizeFixer(FrameBox* flexItem, bool isMainAxisInInlineAxis)
        : m_flexItem(flexItem)
        , m_isMainAxisInInlineAxis(isMainAxisInInlineAxis)
    {
    }

    ~MainSizeFixer()
    {
    }

    void fix()
    {
        if (m_isMainAxisInInlineAxis) {
            FrameBox* cb = containingBlock(m_flexItem);
            m_maxHeightBackup = m_flexItem->style()->maxHeight();
            if (cb->style()->flexWrap() == FlexWrapValue::NoWrapFlexWrapValue) {
                Length maxHeight = cb->style()->maxHeight();
                if (maxHeight.isFixed()) {
                    if (m_maxHeightBackup.isAuto() ||
                        (m_maxHeightBackup.isFixed() &&
                         maxHeight.fixed() < m_maxHeightBackup.fixed())) {
                        m_flexItem->style()->setMaxHeight(
                            cb->style()->maxHeight());
                    }
                }
            }

            m_mainSizeBackup = m_flexItem->style()->width();
            m_mainSizeLayoutBackup = m_flexItem->width();
            // width() is the border box. A table resolves its width again
            // from this length and adds its border and padding unless it
            // reads the length as the border box, so take those off.
            LayoutUnit pinnedWidth = m_mainSizeLayoutBackup;
            if (m_flexItem->isFrameTableBox()) {
                pinnedWidth -= m_flexItem->asFrameTableBox()->borderBoxWidth(
                    Length(Length::Fixed, 0), LayoutUnit());
            }
            m_flexItem->style()->setWidth(Length(Length::Fixed, pinnedWidth));
        } else {
            m_mainSizeBackup = m_flexItem->style()->height();
            m_mainSizeLayoutBackup = m_flexItem->height();
            m_flexItem->style()->setHeight(
                Length(Length::Fixed, m_mainSizeLayoutBackup));
        }
    }

    void restore()
    {
        if (m_isMainAxisInInlineAxis) {
            m_flexItem->style()->setWidth(m_mainSizeBackup);
            m_flexItem->setWidth(m_mainSizeLayoutBackup);
            m_flexItem->style()->setMaxHeight(m_maxHeightBackup);
        } else {
            m_flexItem->style()->setHeight(m_mainSizeBackup);
            m_flexItem->setHeight(m_mainSizeLayoutBackup);
        }
    }

    FrameBox* m_flexItem;
    Length m_mainSizeBackup;
    LayoutUnit m_mainSizeLayoutBackup;
    Length m_maxHeightBackup;
    bool m_isMainAxisInInlineAxis;
};

struct CrossSizeFixer {
    CrossSizeFixer(FrameBox* flexItem, bool isMainAxisInInlineAxis)
        : m_flexItem(flexItem)
        , m_isMainAxisInInlineAxis(isMainAxisInInlineAxis)

    {
    }
    ~CrossSizeFixer()
    {
    }

    void fix(LayoutUnit crossSize)
    {
        if (m_isMainAxisInInlineAxis) {
            m_flexItem->style()->setHeight(
                Length(Length::Fixed, crossSize.toFloat()));
        } else {
            m_flexItem->style()->setWidth(
                Length(Length::Fixed, crossSize.toFloat()));
        }
    }

    void restoreToAuto()
    {
        if (m_isMainAxisInInlineAxis) {
            m_flexItem->style()->setHeight(Length());
        } else {
            m_flexItem->style()->setWidth(Length());
        }
    }

    FrameBox* m_flexItem;
    bool m_isMainAxisInInlineAxis;
};

static bool frameIsWithinSubtree(Frame* frame, Frame* subtreeRoot)
{
    for (Frame* f = frame; f; f = f->parent()) {
        if (f == subtreeRoot) {
            return true;
        }
    }
    return false;
}

static void registerSkippedPositionedDescendants(LayoutContext& ctx,
                                                 FrameBox* flexItem, Frame* f)
{
    for (Frame* child = f->firstChild(); child; child = child->next()) {
        if (child->isFrameBox() && child->isAbsolutePositioned() &&
            !frameIsWithinSubtree(containingFrameBlockBox(child), flexItem)) {
            // A positioned box anchored outside the skipped subtree (e.g. the
            // viewport for position:fixed) must still be handed to its
            // containing block for repositioning; that layout also covers
            // positioned boxes nested inside it. One anchored inside the
            // subtree kept a valid position with the memo hit, and its
            // containing block is not laid out this pass, so it must not be
            // registered (LayoutContext requires every registered box to be
            // consumed).
            ctx.registerAbsolutePositionedBox(child->asFrameBox());
            continue;
        }
        // Every block on the way to such a box carries the mark.
        if (child->isFrameBlockBox() &&
            !child->asFrameBlockBox()->hasPositionedDescendantAnchoredAbove()) {
            continue;
        }
        registerSkippedPositionedDescendants(ctx, flexItem, child);
    }
}

void FlexFormattingContext::layoutFlexItem(
    FrameBox* flexItem, Frame::LayoutWantToResolve resolveWhat,
    Optional<LayoutUnit> crossSize, bool allowMemoSkip)
{
    STARFISH_ASSERT(flexItem != nullptr);

    // Cross-pass reuse: this call fixes the item's main (and possibly cross)
    // size and lays out its whole subtree. When the subtree is clean and the
    // previous final layout ran with the same inputs, the stored geometry is
    // still valid and the subtree layout can be skipped. Restricted to
    // statically positioned items so no per-pass relative-offset bookkeeping
    // is bypassed; line-clamp containers read child line boxes afterwards, so
    // they are excluded too.
    //
    // The item's own needsLayout bit is not enough to call the subtree clean:
    // the measurement protocols (flex basis, automatic minimum, grid track
    // sizing) lay out frames below it and then restore them to clean, which
    // leaves the tree holding measurement-time geometry that the memo does
    // not describe. Every such layout raises childNeedsLayout on the block
    // ancestors, and only a final layout of this item clears it, so a raised
    // bit means the subtree has been rewritten since the memo was stored.
    const bool wasCleanAtEntry = !flexItem->needsLayout();
    const size_t finalSlot = crossSize.hasValue() ? 1 : 0;
    LayoutUnit targetMainSize =
        m_isMainAxisInInlineAxis ? flexItem->width() : flexItem->height();
    LayoutUnit cbWidth = containingBlock(flexItem)->contentWidth();
    // Only outside a basis computation: measurement-time layouts run with
    // temporarily modified styles (e.g. the container's min/max sizes are
    // stripped while computing a base size), so their results must neither be
    // recorded nor reused as final subtree geometry.
    bool memoUsable =
        allowMemoSkip && !m_layoutContext.inComputingBasisSize() &&
        !m_container->lineClamp() && !flexItem->isAnonymous() &&
        flexItem->style()->position() == PositionValue::StaticPositionValue;

    if (memoUsable && !flexItem->needsLayout() &&
        !flexItem->childNeedsLayout()) {
        FlexItemMeasureMemo* memo = flexItem->flexItemMeasureMemo();
        if (memo) {
            FlexItemMeasureMemo::FinalEntry& e = memo->m_final[finalSlot];
            if (e.m_valid && e.m_mainSize == targetMainSize &&
                e.m_containingBlockWidth == cbWidth &&
                e.m_containerAvailCross == m_availableCrossSize &&
                (!crossSize.hasValue() ||
                 e.m_crossFixed == crossSize.value()) &&
                (resolveWhat & ~e.m_resolveMask) == 0) {
                flexItem->setWidth(e.m_resultWidth);
                flexItem->setHeight(e.m_resultHeight);
                // The skip bypasses the subtree walk that registers
                // absolutely/fixed positioned descendants, whose used
                // position depends on their containing block (the viewport
                // for position:fixed) rather than on this item's geometry.
                // They must still be repositioned by their containing block:
                // the viewport may have been resized, and this item may be
                // moved by the container while their stored offset is
                // relative to it.
                if (flexItem->isFrameBlockBox() &&
                    flexItem->asFrameBlockBox()
                        ->hasPositionedDescendantAnchoredAbove()) {
                    registerSkippedPositionedDescendants(m_layoutContext,
                                                         flexItem, flexItem);
                }
                return;
            }
        }
    }

    flexItem->markNeedsLayout();

    MainSizeFixer mainSizeFixer(flexItem, m_isMainAxisInInlineAxis);
    mainSizeFixer.fix();
    CrossSizeFixer crossSizeFixer(flexItem, m_isMainAxisInInlineAxis);
    if (crossSize.hasValue()) {
        crossSizeFixer.fix(crossSize.value());
    }
    m_layoutContext.registerModifiedStyleFlexItem(flexItem);

    if ((resolveWhat & Frame::ResolveWidth) != 0) {
        flexItem->layout(m_layoutContext, Frame::ResolveWidth);
    }

    if ((resolveWhat & Frame::ResolveHeight) != 0) {
        flexItem->markContentWidthDamaged();
        flexItem->layout(m_layoutContext, Frame::ResolveHeight);
    }

    m_layoutContext.unregisterModifiedStyleFlexItem(flexItem);
    if (crossSize.hasValue()) {
        crossSizeFixer.restoreToAuto();
    }
    mainSizeFixer.restore();

    if ((resolveWhat & Frame::ResolveHeight) != 0) {
        if (flexItem->isFrameBlockBox()) {
            m_layoutContext.layoutRegisteredAbsolutePositionedBoxes(
                flexItem->asFrameBlockBox());
        }
        flexItem->clearContentWidthDamaged();
    }

    if (wasCleanAtEntry && m_layoutContext.inComputingBasisSize()) {
        flexItem->clearNeedsLayoutIgnoringBasisComputation();
    }

    // The subtree was really laid out: any cached first-line scan of it is
    // stale now (see FrameBox::heightAfterApplyingMinMaxHeights()). A layout
    // at the item's hypothetical cross size (slot 0) also leaves the subtree
    // aligned to that size, so the stretched-pass entry (slot 1) no longer
    // describes the tree: the stretched pass that follows in this container
    // pass must lay the subtree out again instead of restoring the item's
    // box over children placed for the smaller cross size.
    if (FlexItemMeasureMemo* memo = flexItem->flexItemMeasureMemo()) {
        memo->m_firstLine.m_valid = false;
        if (finalSlot == 0) {
            memo->m_final[1].m_valid = false;
        }
    }

    if (memoUsable) {
        FlexItemMeasureMemo::FinalEntry& e =
            flexItem->ensureFlexItemMeasureMemo()->m_final[finalSlot];
        e.m_mainSize = targetMainSize;
        e.m_crossFixed =
            crossSize.hasValue() ? crossSize.value() : LayoutUnit();
        e.m_containingBlockWidth = cbWidth;
        e.m_containerAvailCross = m_availableCrossSize;
        e.m_resultWidth = flexItem->width();
        e.m_resultHeight = flexItem->height();
        e.m_resolveMask = (unsigned char)resolveWhat;
        e.m_valid = true;
    }
}

void FlexFormattingContext::computeCrossSize()
{
    size_t lines = m_currentLineIdx + 1;
    LayoutUnit sumOfCrossSize;
    std::vector<std::pair<size_t, FrameBox*>> flexItemsToStretchInfos;
    std::vector<LayoutUnit> lineCrossSizes;
    for (size_t i = 0; i < lines; i++) {
        FlexLine& flexLine = m_flexLines[i];
        std::vector<FrameBox*>& flexItems = flexLine.m_flexItems;
        LayoutUnit maxAscender = 0;
        LayoutUnit maxHypotheticalCrossSize = 0;

        for (size_t j = 0; j < flexItems.size(); j++) {
            FrameBox* flexItem = flexItems[j];
            bool shouldAlignAtFirstBaseline = false;
            LengthData margin = flexItem->style()->margin();

            if (flexItem->isFrameBlockBox() &&
                flexItem->style()->alignSelf() == BaselineAlignItemValue &&
                m_isMainAxisInInlineAxis && !margin.top().isAuto() &&
                !margin.bottom().isAuto()) {
                shouldAlignAtFirstBaseline = true;
            }

            if (shouldAlignAtFirstBaseline) {
                m_layoutContext.pushBlockBoxAligningAtFirstBaseline(
                    flexItem->asFrameBlockBox());
            }

            bool isStretchFlexItem = false;
            if (flexItem->style()->alignSelf() == StretchAlignItemValue) {
                if ((m_isMainAxisInInlineAxis &&
                     flexItem->style()->height().isAuto() &&
                     !margin.top().isAuto() && !margin.bottom().isAuto()) ||
                    (!m_isMainAxisInInlineAxis &&
                     flexItem->style()->width().isAuto() &&
                     !margin.left().isAuto() && !margin.right().isAuto())) {
                    flexItemsToStretchInfos.emplace_back(i, flexItem);
                    isStretchFlexItem = true;
                }
            }

            // No pre-markNeedsLayout here: layoutFlexItem marks (or, when the
            // clean item's memoized final layout matches, skips) by itself.
            // Baseline alignment reads the first-line ascender registered
            // during the subtree layout, so it must not be skipped.
            if (m_isMainAxisInInlineAxis) {
                auto resolveWhat = Frame::LayoutWantToResolve::ResolveHeight;
                // height of FrameReplaced is computed at ResolveWidth, and a
                // table distributes its columns there for the final main size.
                if (flexItem->isFrameReplaced() ||
                    flexItem->isFrameTableBox()) {
                    resolveWhat = Frame::LayoutWantToResolve::ResolveAll;
                }
                layoutFlexItem(flexItem, resolveWhat, NullOption,
                               !shouldAlignAtFirstBaseline);
            } else {
                auto resolveWhat = Frame::LayoutWantToResolve::ResolveWidth;
                if (!isStretchFlexItem) {
                    resolveWhat = Frame::LayoutWantToResolve::ResolveAll;
                }
                layoutFlexItem(flexItem, resolveWhat, NullOption,
                               !shouldAlignAtFirstBaseline);
            }

            if (shouldAlignAtFirstBaseline) {
                auto it = m_layoutContext.firstLineAscender(
                    flexItem->asFrameBlockBox());
                if (it.hasValue()) {
                    LineBox* flb = it.getValue().first;
                    LayoutUnit ascender = flb->absolutePoint(flexItem).y() +
                                          it.getValue().second +
                                          flexItem->marginTop();
                    m_firstLineBoxYPositions[flexItem] = ascender;
                    maxAscender = std::max(maxAscender, ascender);
                }
                m_layoutContext.popBlockBoxAligningAtFirstBaseline();
            }

            if (m_isMainAxisInInlineAxis) {
                maxHypotheticalCrossSize = std::max(maxHypotheticalCrossSize,
                                                    marginBoxHeight(flexItem));
            } else {
                maxHypotheticalCrossSize = std::max(maxHypotheticalCrossSize,
                                                    marginBoxWidth(flexItem));
            }
        }

        flexLine.m_lineHeight = maxHypotheticalCrossSize;
        flexLine.m_maxAscender = maxAscender;
        sumOfCrossSize += maxHypotheticalCrossSize;
    }

    if (lines > 1) {
        sumOfCrossSize += m_crossGap * (lines - 1);
    }

    if (m_container->style()->alignContent() == StretchAlignContentValue &&
        m_availableCrossSize != intMaxForLayoutUnit &&
        sumOfCrossSize < m_availableCrossSize && lines > 0) {
        LayoutUnit amountToStretchByLine =
            (m_availableCrossSize - sumOfCrossSize) / lines;

        for (size_t i = 0; i < lines; i++) {
            FlexLine& flexLine = m_flexLines[i];
            flexLine.m_lineHeight += amountToStretchByLine;
        }
        sumOfCrossSize = m_availableCrossSize;
    }

    if (m_isMainAxisInInlineAxis) {
        m_container->computeContentHeight(
            m_layoutContext,
            m_container->hasSizeContainment() ? LayoutUnit(0) : sumOfCrossSize);
        if (m_availableCrossSize == intMaxForLayoutUnit) {
            m_availableCrossSize = m_container->contentHeight();
        }
    }
    STARFISH_ASSERT(m_availableCrossSize != intMaxForLayoutUnit);

    if (lines == 1) {
        for (size_t i = 0; i < lines; i++) {
            FlexLine& flexLine = m_flexLines[i];
            if (m_isMainAxisInInlineAxis) {
                flexLine.m_lineHeight = m_container->contentHeight();
            } else {
                flexLine.m_lineHeight = m_container->contentWidth();
            }
        }
    }

    for (size_t i = 0; i < flexItemsToStretchInfos.size(); i++) {
        auto& flexItemsToStretchInfo = flexItemsToStretchInfos[i];
        size_t lineIdx = flexItemsToStretchInfo.first;
        FrameBox* flexItem = flexItemsToStretchInfo.second;
        // Invalid content height cache.
        m_layoutContext.registerContentHeight(flexItem, intMaxForLayoutUnit);
        FlexLine& flexLine = m_flexLines[lineIdx];
        ComputedStyle* style = flexItem->style();
        if (m_isMainAxisInInlineAxis) {
            bool shouldResizeFlexItem = false;
            LayoutUnit newCrossSize;
            if (style->boxSizing() ==
                BoxSizingValue::ContentBoxBoxSizingValue) {
                newCrossSize = flexLine.m_lineHeight - flexItem->mbpHeight();
                shouldResizeFlexItem =
                    flexItem->contentHeight() != newCrossSize;
            } else {
                newCrossSize = flexLine.m_lineHeight - flexItem->marginHeight();
                shouldResizeFlexItem = flexItem->height() != newCrossSize;
            }
            // Margins larger than the line leave nothing to stretch to.
            newCrossSize = std::max(LayoutUnit(0), newCrossSize);

            if (shouldResizeFlexItem) {
                // A replaced box computes both sides at ResolveWidth.
                layoutFlexItem(flexItem,
                               flexItem->isFrameReplaced()
                                   ? Frame::LayoutWantToResolve::ResolveAll
                                   : Frame::LayoutWantToResolve::ResolveHeight,
                               newCrossSize);
            }
        } else {
            bool shouldResizeFlexItem = false;
            LayoutUnit newCrossSize;
            if (style->boxSizing() ==
                BoxSizingValue::ContentBoxBoxSizingValue) {
                newCrossSize = flexLine.m_lineHeight - flexItem->mbpWidth();
                shouldResizeFlexItem = flexItem->contentWidth() != newCrossSize;
            } else {
                newCrossSize = flexLine.m_lineHeight - flexItem->marginWidth();
                shouldResizeFlexItem = flexItem->width() != newCrossSize;
            }

            if (shouldResizeFlexItem) {
                layoutFlexItem(flexItem, Frame::LayoutWantToResolve::ResolveAll,
                               newCrossSize);
            } else {
                layoutFlexItem(flexItem,
                               Frame::LayoutWantToResolve::ResolveAll);
            }
        }
    }
}

void FlexFormattingContext::resolveCrossMargin()
{
    size_t lines = m_currentLineIdx + 1;

    for (size_t i = 0; i < lines; i++) {
        FlexLine& flexLine = m_flexLines[i];
        std::vector<FrameBox*>& flexItems = flexLine.m_flexItems;

        for (size_t j = 0; j < flexItems.size(); j++) {
            LayoutUnit lineCrossSize = flexLine.m_lineHeight;
            FrameBox* item = flexItems[j];

            LengthData marginL = item->style()->margin();
            if (m_isMainAxisInInlineAxis) {
                if (lineCrossSize > marginBoxHeight(item)) {
                    LayoutUnit margin = lineCrossSize - marginBoxHeight(item);
                    if (marginL.top().isAuto() && marginL.bottom().isAuto()) {
                        item->setMarginTop(margin / 2);
                        item->setMarginBottom(margin / 2);
                    } else if (marginL.top().isAuto()) {
                        item->setMarginTop(margin);
                    } else if (marginL.bottom().isAuto()) {
                        item->setMarginBottom(margin);
                    }
                }
            } else {
                if (lineCrossSize > marginBoxWidth(item)) {
                    LayoutUnit margin = lineCrossSize - marginBoxWidth(item);
                    if (marginL.left().isAuto() && marginL.right().isAuto()) {
                        item->setMarginLeft(margin / 2);
                        item->setMarginRight(margin / 2);
                    } else if (marginL.left().isAuto()) {
                        item->setMarginLeft(margin);
                    } else if (marginL.right().isAuto()) {
                        item->setMarginRight(margin);
                    }
                }
            }
        }
    }
}

void FlexFormattingContext::applyAlignSelf()
{
    size_t lines = m_currentLineIdx + 1;
    for (size_t i = 0; i < lines; i++) {
        FlexLine& flexLine = m_flexLines[i];
        std::vector<FrameBox*>& flexItems = flexLine.m_flexItems;
        LayoutUnit crossSize = flexLine.m_lineHeight;

        for (size_t j = 0; j < flexItems.size(); j++) {
            FrameBox* flexItem = flexItems[j];

            LayoutUnit offset;
            switch (flexItem->style()->alignSelf()) {
            case FlexEndAlignItemValue:
                if (m_isMainAxisInInlineAxis) {
                    offset = crossSize - marginBoxHeight(flexItem);
                } else {
                    offset = crossSize - marginBoxWidth(flexItem);
                }
                break;
            case CenterAlignItemValue:
                if (m_isMainAxisInInlineAxis) {
                    offset = (crossSize - marginBoxHeight(flexItem)) / 2;
                } else {
                    offset = (crossSize - marginBoxWidth(flexItem)) / 2;
                }
                break;
            case BaselineAlignItemValue:
                if (m_isMainAxisInInlineAxis) {
                    auto it = firstLineBoxYPosition(flexItem);
                    if (it.hasValue()) {
                        offset = flexLine.m_maxAscender - it.getValue();
                    } else {
                        offset = flexLine.m_maxAscender - flexItem->height();
                    }
                } else {
                    offset = 0;
                }
                break;
            default:
                offset = 0;
                break;
            }

            if (m_isMainAxisInInlineAxis) {
                if (m_isTtbDirection) {
                    flexItem->setY(offset);
                } else {
                    flexItem->setY(crossSize - offset -
                                   marginBoxHeight(flexItem));
                }

                flexItem->moveY(flexItem->marginTop());
            } else {
                if (m_isLtrDirection) {
                    flexItem->setX(offset);
                } else {
                    flexItem->setX(crossSize - offset -
                                   marginBoxWidth(flexItem));
                }

                flexItem->moveX(flexItem->marginLeft());
            }
        }
    }
}

void FlexFormattingContext::applyAlignContent()
{
    size_t lines = m_currentLineIdx + 1;
    if (!lines) {
        // Nothing to distribute: the container has no in-flow items.
        return;
    }
    LayoutUnit offset;
    LayoutUnit separator;
    AlignContentValue alignContent = m_container->style()->alignContent();
    LayoutUnit sumOfCrossSize;

    for (size_t i = 0; i < lines; i++) {
        FlexLine& line = m_flexLines[i];
        sumOfCrossSize += line.m_lineHeight;
    }

    if (lines > 1) {
        sumOfCrossSize += m_crossGap * (lines - 1);
    }

    switch (alignContent) {
    case FlexStartAlignContentValue:
        offset = 0;
        break;
    case FlexEndAlignContentValue:
        offset = m_availableCrossSize - sumOfCrossSize;
        break;
    case CenterAlignContentValue:
        offset = (m_availableCrossSize - sumOfCrossSize) / 2;
        break;
    case SpaceAroundAlignContentValue:
        if (m_availableCrossSize > sumOfCrossSize) {
            offset = (m_availableCrossSize - sumOfCrossSize) / (lines * 2);
            separator = 2 * offset;
        } else {
            offset = (m_availableCrossSize - sumOfCrossSize) / 2;
        }
        break;
    case SpaceBetweenAlignContentValue:
        if (lines > 1 && m_availableCrossSize > sumOfCrossSize) {
            separator = (m_availableCrossSize - sumOfCrossSize) / (lines - 1);
        }
        break;
    case StretchAlignContentValue:
        offset = 0;
        break;
    }

    if (m_isMainAxisInInlineAxis) {
        if (m_isTtbDirection) {
            LayoutUnit y =
                offset + m_container->borderTop() + m_container->paddingTop();
            for (size_t i = 0; i < lines; i++) {
                FlexLine& flexLine = m_flexLines[i];
                std::vector<FrameBox*>& flexItems = flexLine.m_flexItems;
                for (size_t j = 0; j < flexItems.size(); j++) {
                    FrameBox* item = flexItems[j];
                    item->moveY(y);
                }
                y += flexLine.m_lineHeight + separator + m_crossGap;
            }
        } else {
            LayoutUnit y = m_availableCrossSize - offset +
                           m_container->borderTop() + m_container->paddingTop();
            for (size_t i = 0; i < lines; i++) {
                FlexLine& flexLine = m_flexLines[i];
                std::vector<FrameBox*>& flexItems = flexLine.m_flexItems;
                for (size_t j = 0; j < flexItems.size(); j++) {
                    FrameBox* item = flexItems[j];
                    item->moveY(y - flexLine.m_lineHeight);
                }
                y -= flexLine.m_lineHeight + separator + m_crossGap;
            }
        }
    } else {
        if (m_isLtrDirection) {
            LayoutUnit x =
                offset + m_container->paddingLeft() + m_container->borderLeft();
            for (size_t i = 0; i < lines; i++) {
                FlexLine& flexLine = m_flexLines[i];
                std::vector<FrameBox*>& flexItems = flexLine.m_flexItems;
                for (size_t j = 0; j < flexItems.size(); j++) {
                    FrameBox* item = flexItems[j];
                    item->moveX(x);
                }
                x += flexLine.m_lineHeight + separator + m_crossGap;
            }
        } else {
            LayoutUnit x = m_availableCrossSize - offset +
                           m_container->paddingLeft() +
                           m_container->borderLeft();
            for (size_t i = 0; i < lines; i++) {
                FlexLine& flexLine = m_flexLines[i];
                std::vector<FrameBox*>& flexItems = flexLine.m_flexItems;
                for (size_t j = 0; j < flexItems.size(); j++) {
                    FrameBox* item = flexItems[j];
                    item->moveX(x - flexLine.m_lineHeight);
                }
                x -= flexLine.m_lineHeight + separator + m_crossGap;
            }
        }
    }
}

void FlexFormattingContext::layoutCross()
{
    computeCrossSize();
    resolveCrossMargin();
    applyAlignSelf();
    applyAlignContent();
}

FrameFlexibleBox::FrameFlexibleBox(Node* node, ComputedStyle* style)
    : FrameBlockBox(node, style)
{
}

bool FrameFlexibleBox::shouldLayout(LayoutContext& ctx,
                                    LayoutWantToResolve resolveWhat,
                                    FrameBox* containingBox)
{
    if (FrameBlockBox::shouldLayout(ctx, resolveWhat, containingBox)) {
        return true;
    }

    Frame* child = firstChild();
    while (child) {
        if (child->isFlexItem()) {
            if (child->needsLayout()) {
                return true;
            }
        }
        child = child->next();
    }

    return false;
}

struct MinMaxWidthHeightRestorer {
    MinMaxWidthHeightRestorer(FrameBox* b, bool isMainAxisInInlineAxis)
        : m_box(b)
        , m_isMainAxisInInlineAxis(isMainAxisInInlineAxis)
    {
        ComputedStyle* style = b->style();
        if (m_isMainAxisInInlineAxis) {
            m_minWidth = style->minWidth();
            m_maxWidth = style->maxWidth();
        } else {
            m_minHeight = style->minHeight();
            m_maxHeight = style->maxHeight();
        }
    }

    void initValues()
    {
        ComputedStyle* style = m_box->style();
        if (m_isMainAxisInInlineAxis) {
            style->setMinWidth(Length(Length::Fixed, 0));
            style->setMaxWidth(Length());
        } else {
            style->setMinHeight(Length(Length::Fixed, 0));
            style->setMaxHeight(Length());
        }
    }

    ~MinMaxWidthHeightRestorer()
    {
        ComputedStyle* style = m_box->style();
        if (m_isMainAxisInInlineAxis) {
            style->setMinWidth(m_minWidth);
            style->setMaxWidth(m_maxWidth);
        } else {
            style->setMinHeight(m_minHeight);
            style->setMaxHeight(m_maxHeight);
        }
    }

    FrameBox* m_box;
    Length m_minWidth;
    Length m_maxWidth;
    Length m_minHeight;
    Length m_maxHeight;
    bool m_isMainAxisInInlineAxis;
};

static void computeBorderMarginPaddingWithinFlexContext(
    LayoutContext& ctx, FrameBox* flexItem, LayoutUnit availableMainSize,
    LayoutUnit availableCrossSize, bool isMainAxisInInlineAxis)
{
    if (isMainAxisInInlineAxis) {
        flexItem->computeBorderMarginPadding(ctx, availableMainSize);
    } else {
        flexItem->computeBorderMarginPadding(ctx, availableCrossSize);
    }
}

std::pair<LayoutUnit, bool> FrameFlexibleBox::basisSize(
    LayoutContext& ctx, LayoutUnit availableMainSize,
    LayoutUnit availableCrossSize, FrameBox* flexItem,
    bool shouldRespectPercentageWidthOnComputingBasisSize,
    bool* laidOutContentHeight)
{
    LayoutContextComputingBasisSizeStateMaker marker(ctx, true, flexItem);

    bool isMainAxisInInlineAxis = this->isMainAxisInInlineAxis();
    LayoutUnit basisSize = intMaxForLayoutUnit;
    FlexBasisData flexBasis = flexItem->style()->flexBasis();
    // The measurement below zeroes the item's main-axis minimum; keep track
    // of an auto min-height, which a preferred aspect ratio sizes with.
    struct AutoMinHeightScope {
        AutoMinHeightScope(LayoutContext& ctx, FrameBox* flexItem)
            : m_ctx(ctx)
            , m_old(ctx.basisItemWithAutoMinHeight())
        {
            m_ctx.setBasisItemWithAutoMinHeight(flexItem);
        }
        ~AutoMinHeightScope()
        {
            m_ctx.setBasisItemWithAutoMinHeight(m_old);
        }
        LayoutContext& m_ctx;
        FrameBox* m_old;
    } autoMinHeightScope(
        ctx, !isMainAxisInInlineAxis &&
                     flexItem->style()->minHeight().isIntrinsicOrAuto()
                 ? flexItem
                 : nullptr);

    MinMaxWidthHeightRestorer restorer(flexItem, isMainAxisInInlineAxis);
    restorer.initValues();
    MBPRestorer restorer2(flexItem);
    bool applyLineClamp = shouldApplyLineClamp(flexItem);

    // A. If the item has a definite used flex basis, that’s the flex
    // base size.
    if (!applyLineClamp && flexBasis.isWidth()) {
        Length basisWidth = flexBasis.width();
        if (basisWidth.isDefinite(availableMainSize != intMaxForLayoutUnit)) {
            computeBorderMarginPaddingWithinFlexContext(
                ctx, flexItem, availableMainSize, availableCrossSize,
                isMainAxisInInlineAxis);

            basisSize = basisWidth.specifiedValue(availableMainSize, this);
            if (isMainAxisInInlineAxis) {
                basisSize =
                    flexItem->contentWidthAfterApplyingBoxSizing(basisSize);
            } else {
                basisSize =
                    flexItem->contentHeightAfterApplyingBoxSizing(basisSize);
            }
            return std::make_pair(basisSize, false);
        }
    }
    // An `auto` flex basis with an auto main size is used as `content`, and
    // so is a percentage one that has nothing definite to resolve against
    // (css-flexbox-1 7.2.3).
    if (!applyLineClamp &&
        (flexBasis.isContent() || flexBasis.isWidth() ||
         (flexBasis.isAuto() &&
          (isMainAxisInInlineAxis ? flexItem->style()->width()
                                  : flexItem->style()->height())
              .isAuto()))) {
        if (flexItem->isFrameReplaced()) {
            // B. If the flex item has an intrinsic aspect ratio, a used
            // flex basis of 'content', and a definite cross size.
            computeBorderMarginPaddingWithinFlexContext(
                ctx, flexItem, availableMainSize, availableCrossSize,
                isMainAxisInInlineAxis);

            LayoutUnit intrinsicWidth, intrinsicHeight;
            LayoutUnit parentContentWidth;
            bool hasAspectRatio;
            Length parentHeightLength;

            if (isMainAxisInInlineAxis &&
                availableCrossSize != intMaxForLayoutUnit) {
                parentHeightLength = Length(Length::Fixed, availableCrossSize);
            } else if (!isMainAxisInInlineAxis &&
                       availableMainSize != intMaxForLayoutUnit) {
                parentHeightLength = Length(Length::Fixed, availableMainSize);
            } else {
                parentHeightLength = Length(Length::Auto);
            }

            flexItem->asFrameReplaced()->computeIntrinsicSize(
                ctx, intrinsicWidth, intrinsicHeight, hasAspectRatio,
                parentContentWidth, parentHeightLength, false);

            // The definite cross size is the item's own: a specified one,
            // or the line's when the item is stretched to it -- not the
            // container's for an item that keeps its size.
            Optional<LayoutUnit> crossSize;
            ComputedStyle* itemStyle = flexItem->style();
            Length cross = isMainAxisInInlineAxis ? itemStyle->height()
                                                  : itemStyle->width();
            LengthData margin = itemStyle->margin();
            bool hasAutoCrossMargin =
                isMainAxisInInlineAxis
                    ? margin.top().isAuto() || margin.bottom().isAuto()
                    : margin.left().isAuto() || margin.right().isAuto();
            if (cross.isDefinite(availableCrossSize != intMaxForLayoutUnit)) {
                LayoutUnit specified =
                    cross.specifiedValue(availableCrossSize, flexItem);
                crossSize = isMainAxisInInlineAxis
                                ? flexItem->contentHeightAfterApplyingBoxSizing(
                                      specified)
                                : flexItem->contentWidthAfterApplyingBoxSizing(
                                      specified);
            } else if (cross.isAuto() &&
                       availableCrossSize != intMaxForLayoutUnit &&
                       isSingleLine() && !hasAutoCrossMargin &&
                       itemStyle->alignSelf() == StretchAlignItemValue) {
                crossSize =
                    std::max(LayoutUnit(0),
                             availableCrossSize - (isMainAxisInInlineAxis
                                                       ? flexItem->mbpHeight()
                                                       : flexItem->mbpWidth()));
            }

            // The ratio works on the cross size the item ends up with, so
            // its cross-axis minimum and maximum apply first (CSS 2 10.4);
            // only the main-axis ones are ignored for the flex base size.
            // An item that keeps its natural cross size is measured by the
            // layout below unless they change it.
            bool hasNaturalRatio =
                hasAspectRatio && intrinsicWidth > 0 && intrinsicHeight > 0;
            bool crossIsNatural = !crossSize && cross.isAuto();
            if (crossIsNatural && hasNaturalRatio) {
                crossSize =
                    isMainAxisInInlineAxis ? intrinsicHeight : intrinsicWidth;
            }
            bool crossIsClamped = false;
            if (crossSize) {
                bool percentIsDefinite =
                    availableCrossSize != intMaxForLayoutUnit;
                auto resolve = [&](const Length& length) {
                    LayoutUnit value =
                        length.specifiedValue(availableCrossSize, flexItem);
                    return isMainAxisInInlineAxis
                               ? flexItem->contentHeightAfterApplyingBoxSizing(
                                     value)
                               : flexItem->contentWidthAfterApplyingBoxSizing(
                                     value);
                };
                Length crossMin = isMainAxisInInlineAxis
                                      ? itemStyle->minHeight()
                                      : itemStyle->minWidth();
                Length crossMax = isMainAxisInInlineAxis
                                      ? itemStyle->maxHeight()
                                      : itemStyle->maxWidth();
                LayoutUnit clamped = crossSize.value();
                if (crossMax.isSpecified() &&
                    crossMax.isDefinite(percentIsDefinite)) {
                    clamped = std::min(clamped, resolve(crossMax));
                }
                if (crossMin.isSpecified() &&
                    crossMin.isDefinite(percentIsDefinite)) {
                    clamped = std::max(clamped, resolve(crossMin));
                }
                crossIsClamped = clamped != crossSize.value();
                if (crossIsNatural && !crossIsClamped) {
                    crossSize = Optional<LayoutUnit>();
                } else {
                    crossSize = clamped;
                }
            }

            // An SVG image reports a ratio even when it has neither a
            // size nor a viewBox; with an `auto` basis leave it to the
            // layout below, which knows its default object size.
            if (!flexBasis.isContent() && !crossIsClamped &&
                flexItem->asFrameReplaced()->isSVGImage()) {
                hasAspectRatio = false;
            }

            if (crossSize && hasAspectRatio && intrinsicWidth > 0 &&
                intrinsicHeight > 0) {
                if (isMainAxisInInlineAxis) {
                    basisSize =
                        crossSize.value() * (intrinsicWidth.toDouble() /
                                             intrinsicHeight.toDouble());
                } else {
                    basisSize =
                        crossSize.value() * (intrinsicHeight.toDouble() /
                                             intrinsicWidth.toDouble());
                }
                return std::make_pair(basisSize, false);
            }
            // Without an aspect ratio or a definite cross size the item
            // is measured below.
        }
    }

    // E. Otherwise, size the item into the available space using its used flex
    // basis in place of its main size, treating a value of content as
    // max-content. If a cross size is needed to determine the main size (e.g.
    // when the flex item’s main size is in its block axis) and the flex item’s
    // cross size is auto and not definite, in this calculation use fit-content
    // as the flex item’s cross size.

    FrameBox* containingBlockOfFlexItem = containingBlock(flexItem);
    LayoutUnit oldContainingBlockWidth =
        containingBlockOfFlexItem->contentWidth();
    bool containingBlockOfFlexItemContentWidthDamaged =
        containingBlockOfFlexItem->contentWidthDamaged();
    bool seenPercentageBasisSize = false;

    if (!applyLineClamp && isMainAxisInInlineAxis) {
        // Damage the containing-block width only when this measurement
        // actually changes it; a blanket damage flag forces every descendant
        // through full layout even when the measurement width is identical to
        // the last pass (e.g. re-measuring a dirty item whose container width
        // is stable), defeating all clean-subtree reuse below this item.
        if (availableMainSize != oldContainingBlockWidth) {
            containingBlockOfFlexItem->setContentWidth(availableMainSize);
            containingBlockOfFlexItem->markContentWidthDamaged();
        }

        Length oldWidth = flexItem->style()->width(), width;
        if (flexBasis.isAuto() || flexBasis.isWidth()) {
            if (flexBasis.isAuto() || flexBasis.width().isAuto()) {
                width = oldWidth;
                seenPercentageBasisSize |= width.isPercent();

                if (!shouldRespectPercentageWidthOnComputingBasisSize &&
                    width.isPercent()) {
                    width = Length();
                }
            } else if (width.isDefinite(
                           shouldRespectPercentageWidthOnComputingBasisSize)) {
                width = flexBasis.width();
            }
        }

        computeBorderMarginPaddingWithinFlexContext(
            ctx, flexItem, availableMainSize, availableCrossSize,
            isMainAxisInInlineAxis);

        flexItem->markNeedsLayout();
        flexItem->style()->setWidth(width);
        flexItem->layout(ctx, Frame::LayoutWantToResolve::ResolveWidth);
        flexItem->style()->setWidth(oldWidth);
        basisSize = flexItem->contentWidth();
    } else {
        Length maxWidth = restorer.m_maxWidth;
        LayoutUnit cbWidth = availableCrossSize;
        if (maxWidth.isSpecified()) {
            LayoutUnit specifiedMaxWidth =
                maxWidth.specifiedValue(availableCrossSize, flexItem);
            if (specifiedMaxWidth < availableCrossSize) {
                cbWidth = specifiedMaxWidth;
            }
        }

        Length oldHeight = flexItem->style()->height(), height;
        if (flexBasis.isAuto() || flexBasis.isWidth()) {
            if (flexBasis.isAuto() || flexBasis.width().isAuto()) {
                height = oldHeight;
                seenPercentageBasisSize |= height.isPercent();
            } else {
                height = flexBasis.width();
            }
        }

        computeBorderMarginPaddingWithinFlexContext(
            ctx, flexItem, availableMainSize, availableCrossSize,
            isMainAxisInInlineAxis);

        flexItem->markNeedsLayout();
        if (cbWidth != oldContainingBlockWidth) {
            containingBlockOfFlexItem->setContentWidth(cbWidth);
            containingBlockOfFlexItem->markContentWidthDamaged();
        }
        flexItem->layout(ctx, Frame::LayoutWantToResolve::ResolveWidth);
        flexItem->style()->setHeight(height);
        flexItem->layout(ctx, Frame::LayoutWantToResolve::ResolveHeight);
        flexItem->style()->setHeight(oldHeight);

        if (applyLineClamp) {
            LayoutUnit sumofLineBoxHeight;
            auto lc = lineClamp();
            flexItem->iterateChildFrameBoxOnCondition([&](FrameBox* box) {
                if (box->isFrameBlockBox() &&
                    !box->asFrameBlockBox()->style()->isAbsolutePositioned()) {
                    auto& lineBoxes = box->asFrameBlockBox()->lineBoxes();

                    for (size_t i = 0; i < lineBoxes.size() && lc; i++) {
                        sumofLineBoxHeight += lineBoxes[i]->height();
                        lc--;
                    }
                    return lc ? true : false;
                }
                return false;
            });
            flexItem->setContentHeight(sumofLineBoxHeight);
        }
        basisSize = flexItem->contentHeight();
        if (laidOutContentHeight) {
            *laidOutContentHeight = true;
        }
    }

    containingBlockOfFlexItem->setContentWidth(oldContainingBlockWidth);
    if (containingBlockOfFlexItemContentWidthDamaged) {
        containingBlockOfFlexItem->markContentWidthDamaged();
    } else {
        containingBlockOfFlexItem->clearContentWidthDamaged();
    }

    return std::make_pair(basisSize, seenPercentageBasisSize);
}

bool FrameFlexibleBox::isMainAxisInInlineAxis()
{
    if (isStandardMode()) {
        FlexDirectionValue flexDirection = style()->flexDirection();
        return (flexDirection == RowFlexDirectionValue) ||
               (flexDirection == RowReverseFlexDirectionValue);
    } else {
        BoxOrientValue boxOrient = style()->boxOrient();
        return boxOrient == BoxOrientValue::HorizontalBoxOrientValue;
    }
}

bool FrameFlexibleBox::isSingleLine()
{
    FlexWrapValue flexWrap = style()->flexWrap();
    return flexWrap == NoWrapFlexWrapValue;
}

bool FrameFlexibleBox::isLtrDirection()
{
    DirectionValue direction = style()->direction();

    if (isMainAxisInInlineAxis()) {
        if (isStandardMode()) {
            FlexDirectionValue flexDirection = style()->flexDirection();
            if (direction == LtrDirectionValue) {
                return flexDirection == RowFlexDirectionValue;
            } else {
                return flexDirection == RowReverseFlexDirectionValue;
            }
        } else {
            BoxOrientValue boxOrient = style()->boxOrient();
            if (direction == LtrDirectionValue) {
                return boxOrient == BoxOrientValue::HorizontalBoxOrientValue;
            } else {
                STARFISH_UNIMPLEMENTED();
                return true;
            }
        }
    } else {
        FlexWrapValue flexWrap = style()->flexWrap();
        if (direction == LtrDirectionValue) {
            return flexWrap != WrapReverseFlexWrapValue;
        } else {
            return flexWrap == WrapReverseFlexWrapValue;
        }
    }
}

bool FrameFlexibleBox::isTtbDirection()
{
    if (isMainAxisInInlineAxis()) {
        FlexWrapValue flexWrap = style()->flexWrap();
        return flexWrap != WrapReverseFlexWrapValue;
    } else {
        if (isStandardMode()) {
            FlexDirectionValue flexDirection = style()->flexDirection();
            return flexDirection == ColumnFlexDirectionValue;
        } else {
            BoxOrientValue boxOrient = style()->boxOrient();
            return boxOrient == BoxOrientValue::VerticalBoxOrientValue;
        }
    }
}

bool FrameFlexibleBox::isColumnDirection()
{
    if (isStandardMode()) {
        FlexDirectionValue direction = style()->flexDirection();
        return direction == FlexDirectionValue::ColumnFlexDirectionValue ||
               direction == FlexDirectionValue::ColumnReverseFlexDirectionValue;
    } else {
        BoxOrientValue boxOrient = style()->boxOrient();
        return boxOrient == BoxOrientValue::VerticalBoxOrientValue;
    }
}

uint32_t FrameFlexibleBox::lineClamp()
{
    if (isStandardMode()) {
        if (style()->flexDirection() == ColumnFlexDirectionValue) {
            return style()->lineClamp();
        }
    } else {
        if (style()->boxOrient() == BoxOrientValue::VerticalBoxOrientValue) {
            return style()->lineClamp();
        }
    }

    return 0;
}

bool FrameFlexibleBox::shouldApplyLineClamp(FrameBox* flexItem)
{
    return lineClamp() && flexItem->isFlexItem() &&
           !flexItem->isFrameReplaced() &&
           !flexItem->style()->height().isFixed();
}

std::vector<FrameBox*> FrameFlexibleBox::orderedFlexItems()
{
    std::vector<FrameBox*> items;
    for (Frame* child = firstChild(); child; child = child->next()) {
        if (child->isFlexItem()) {
            items.push_back(child->asFrameBox());
        }
    }

    std::stable_sort(items.begin(), items.end(), [](FrameBox* a, FrameBox* b) {
        return a->style()->order() < b->style()->order();
    });
    return items;
}

// The item that gives the container its first baseline: one that takes part in
// baseline alignment in the top line, or else the item that starts that line.
// https://drafts.csswg.org/css-flexbox-1/#flex-baselines
FrameBox* FrameFlexibleBox::firstBaselineItem(LayoutContext& ctx)
{
    std::vector<FrameBox*> items = orderedFlexItems();
    if (items.empty()) {
        return nullptr;
    }

    bool isRow = isMainAxisInInlineAxis();
    bool isInlineAxisReversed =
        isLtrDirection() != (style()->direction() == LtrDirectionValue);
    bool isBlockAxisReversed = !isTtbDirection();

    size_t begin = 0;
    size_t end = items.size();
    if (!isSingleLine()) {
        // The lines are gone after the layout. An item that does not follow
        // the one before it along the main axis starts a new line.
        auto mainEdges = [&](FrameBox* item) {
            LayoutLocation offset = ctx.relativePositionOffset(item);
            LayoutUnit start = isRow
                                   ? item->x() - offset.x() - item->marginLeft()
                                   : item->y() - offset.y() - item->marginTop();
            LayoutUnit end =
                start + (isRow ? marginBoxWidth(item) : marginBoxHeight(item));
            return (isRow ? isLtrDirection() : isTtbDirection())
                       ? std::make_pair(start, end)
                       : std::make_pair(-end, -start);
        };
        auto startsLine = [&](size_t i) {
            return mainEdges(items[i]).first < mainEdges(items[i - 1]).second;
        };
        if (isRow ? isBlockAxisReversed : isInlineAxisReversed) {
            begin = end - 1;
            while (begin > 0 && !startsLine(begin)) {
                begin--;
            }
        } else {
            end = 1;
            while (end < items.size() && !startsLine(end)) {
                end++;
            }
        }
    }

    if (isRow) {
        for (size_t i = begin; i < end; i++) {
            if (items[i]->style()->alignSelf() == BaselineAlignItemValue) {
                return items[i];
            }
        }
    }
    return items[(isRow ? isInlineAxisReversed : isBlockAxisReversed) ? end - 1
                                                                      : begin];
}

void FrameFlexibleBox::layoutFlex(LayoutContext& ctx)
{
    FlexFormattingContext flexFormattingContext(ctx, this, contentWidth());

    do {
        flexFormattingContext.layoutMain();
        if (ctx.inComputingBasisSize() && !isMainAxisInInlineAxis()) {
            // FrameFlexibleBox content height is computed on layoutMain when
            // !isMainAxisInInlineAxis()
            break;
        }
        flexFormattingContext.layoutCross();
    } while (0);

    Frame* child = firstChild();

    while (child) {
        if (!child->isFlexItem()) {
            // to register absolute positioned box
            child->layout(ctx, Frame::LayoutWantToResolve::ResolveAll);
        } else if (child->isFrameBox()) {
            if (shouldApplyLineClamp(child->asFrameBox())) {
                auto lc = lineClamp();
                child->asFrameBox()->iterateChildFrameBoxOnCondition(
                    [&](FrameBox* box) {
                        if (box->isFrameBlockBox() &&
                            !box->asFrameBlockBox()
                                 ->style()
                                 ->isAbsolutePositioned() &&
                            box->asFrameBlockBox()->style()->direction() !=
                                DirectionValue::RtlDirectionValue) {
                            auto& lineBoxes =
                                box->asFrameBlockBox()->lineBoxes();

                            if (!lineBoxes.size()) {
                                return lc ? true : false;
                            }

                            for (size_t i = 0; i < lineBoxes.size() - 1 && lc;
                                 i++) {
                                lc--;
                                if (lc == 0) {
                                    auto* line = lineBoxes[i];
                                    auto* ellipsis = ctx.starfish()
                                                         ->staticStrings()
                                                         ->m_overflowString;
                                    if (line->clampJustifiedText(ellipsis)) {
                                        break;
                                    }
                                    auto lineBoxContentWidth =
                                        line->contentWidth();
                                    auto& boxes = line->boxes();
                                    for (size_t j = boxes.size() - 1;
                                         j != SIZE_MAX; j--) {
                                        if (boxes[j]->isInlineTextBox()) {
                                            auto overflowString =
                                                ctx.starfish()
                                                    ->staticStrings()
                                                    ->m_overflowString;
                                            auto fnt =
                                                boxes[j]->style()->font();
                                            auto inlineTextBoxWidth =
                                                boxes[j]->width();

                                            StringView text =
                                                boxes[j]
                                                    ->asInlineTextBox()
                                                    ->text();

                                            auto overflowStringWidth =
                                                fnt->measureText(
                                                    overflowString);
                                            auto textWidth =
                                                fnt->measureText(text);
                                            auto oldTextWidth = textWidth;
                                            auto sum =
                                                textWidth + overflowStringWidth;

                                            while (text.length() &&
                                                   sum > lineBoxContentWidth) {
                                                text.setEnd(text.end() - 1);
                                                textWidth =
                                                    fnt->measureText(text);
                                                sum = textWidth +
                                                      overflowStringWidth;
                                            }
                                            boxes[j]
                                                ->asInlineTextBox()
                                                ->setText(
                                                    text.substring()->concat(
                                                        overflowString));
                                        }
                                    }
                                }
                            }
                            return lc ? true : false;
                        }
                        return false;
                    });
            }
        }
        child = child->next();
    }
}

bool FrameFlexibleBox::isStandardMode()
{
    DisplayValue display = style()->display();
    return display == DisplayValue::FlexDisplayValue ||
           display == DisplayValue::InlineFlexDisplayValue;
}

} // namespace Starfish
