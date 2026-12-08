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

#ifndef __StarfishFrame__
#define __StarfishFrame__

#include "core/util/PoolAllocator.h"

#include <unordered_map>

namespace Starfish {

class Canvas;
class ComputedStyle;
class Document;
class Frame;
class FrameBox;
class PaintPassMemos;
class FrameBlockBox;
class FrameFlexibleBox;
class FrameGridBox;
class FrameInline;
class FrameLineBreak;
class FrameReplaced;
class FrameDocument;
class FrameTableObjectBox;
class FrameTableBox;
class FrameTableCaptionBox;
class FrameTableCellBox;
class FrameTableColBox;
class FrameTableRowBox;
class FrameTableSectionBox;
class FrameInputBox;
class FrameSelectBox;
class FrameOptionBox;
class FrameSVGBox;
class FrameSVGSVGBox;
class FrameSVGClipPathBox;
class FrameSVGMaskBox;
class FrameSVGViewportContextBox;
class FrameText;
class FrameCounterText;
class FrameQuoteText;
#ifdef STARFISH_ENABLE_CANVAS
class FrameReplacedCanvas;
#endif
class InlineTextBox;
class InlineNonReplacedBox;
class InlineBoxLayoutParentBox;
class LineBox;
class LineFormattingContext;
class Node;
class Element;
class StackingContext;

enum PaintingStage {
    PaintingNormalFlowBlock,     // the in-flow, non-inline-level,
                                 // non-positioned descendants.
    PaintingNonPositionedFloats, // the non-positioned float
    PaintingReplacedBlock,       // block-level replaced elements
    PaintingNormalFlowInline,    // the in-flow, inline-level, non-positioned
                                 // descendants, including inline tables and
                                 // inline blocks.
    PaintingStageEnd
};

enum HitTestStage {
    HitTestPositionedElements,
    HitTestNormalFlowInline,
    HitTestNonPositionedFloats,
    HitTestNormalFlowBlock,
    HitTestStageEnd,
};

class LineBox;
class MarginInfo;
class FloatingBoxInfo;
struct TextToken;

struct MarginCollapseResult {
    LayoutUnit m_advanceY;
    LayoutUnit m_normalFlowHeightAdvance;
};

FrameBlockBox* blockContainer(Frame* currentFrame);
FrameBlockBox* containingFrameBlockBox(Frame* currentFrame);
FrameBox* containingBlock(Frame* currentFrame);

class MarginInfo {
public:
    MarginInfo(LayoutUnit topBorderPadding, LayoutUnit bottomBorderPadding,
               bool isNewContext, Length height)
    {
        m_canCollapseWithChildren = !isNewContext;
        m_canCollapseTopWithChildren =
            m_canCollapseWithChildren && !topBorderPadding;
        m_canCollapseBottomWithChildren = m_canCollapseWithChildren &&
                                          !bottomBorderPadding &&
                                          height.isAuto();
        m_atTopSideOfBlock = true;
    }

    void setMaxPositiveMarginTop(LayoutUnit m)
    {
        m_maxPositiveMarginTop = m;
    }

    LayoutUnit maxPositiveMarginTop() const
    {
        return m_maxPositiveMarginTop;
    }

    void setMaxNegativeMarginTop(LayoutUnit m)
    {
        m_maxNegativeMarginTop = m;
    }

    LayoutUnit maxNegativeMarginTop() const
    {
        return m_maxNegativeMarginTop;
    }

    void setPositiveMargin(LayoutUnit m)
    {
        m_positiveMargin = m;
    }

    LayoutUnit positiveMargin() const
    {
        return m_positiveMargin;
    }

    void setNegativeMargin(LayoutUnit m)
    {
        m_negativeMargin = m;
    }

    LayoutUnit negativeMargin() const
    {
        return m_negativeMargin;
    }

    void setMargin(LayoutUnit pos, LayoutUnit neg)
    {
        STARFISH_ASSERT(pos >= 0 && neg >= 0);
        m_positiveMargin = pos;
        m_negativeMargin = neg;
    }

    void setMargin(LayoutUnit val)
    {
        if (val >= 0) {
            setMargin(val, 0);
        } else {
            setMargin(0, -val);
        }
    }

    bool canCollapseTopWithChildren() const
    {
        return m_canCollapseTopWithChildren;
    }

    void setAtTopSideOfBlock(bool b)
    {
        m_atTopSideOfBlock = b;
    }

    bool atTopSideOfBlock() const
    {
        return m_atTopSideOfBlock;
    }

    bool canCollapseWithMarginTop() const
    {
        return m_atTopSideOfBlock && m_canCollapseTopWithChildren;
    }

    bool canCollapseWithMarginBottom() const
    {
        return m_canCollapseBottomWithChildren;
    }

    bool canCollapseBottomWithChildren() const
    {
        return m_canCollapseBottomWithChildren;
    }

    void setCanCollapseBottomWithChildren(bool v)
    {
        m_canCollapseBottomWithChildren = v;
    }

    bool m_canCollapseWithChildren;
    bool m_canCollapseTopWithChildren;
    bool m_canCollapseBottomWithChildren;
    bool m_atTopSideOfBlock;
    LayoutUnit m_maxPositiveMarginTop;
    LayoutUnit m_maxNegativeMarginTop;
    LayoutUnit m_positiveMargin;
    LayoutUnit m_negativeMargin;
};

struct PreferredWidthKey {
    LayoutUnit m_availableWidth;
    // How a box measuring itself sizes (see PreferredWidthContext::owner()),
    // 0 for a contribution to another box.
    uint8_t m_ownerMode;
    Frame* m_frame;

    PreferredWidthKey()
        : PreferredWidthKey(0, nullptr, 0)
    {
    }

    PreferredWidthKey(LayoutUnit availableWidth, Frame* frame,
                      uint8_t ownerMode)
        : m_availableWidth(availableWidth)
        , m_ownerMode(ownerMode)
        , m_frame(frame)
    {
    }
};
}; // namespace Starfish

namespace std {
template <>
struct hash<Starfish::PreferredWidthKey> {
    size_t operator()(Starfish::PreferredWidthKey const& x) const
    {
        std::size_t seed = 0;
        hash_combine(seed, x.m_availableWidth.toInt());
        hash_combine(seed, x.m_ownerMode);
        hash_combine(seed, x.m_frame);
        return seed;
    }
};

template <>
struct equal_to<Starfish::PreferredWidthKey> {
    bool operator()(Starfish::PreferredWidthKey const& a,
                    Starfish::PreferredWidthKey const& b) const
    {
        return a.m_availableWidth == b.m_availableWidth &&
               a.m_ownerMode == b.m_ownerMode && a.m_frame == b.m_frame;
    }
};
} // namespace std

namespace Starfish {

struct PreferredWidthValue {
    LayoutUnit m_preferredWidth;
    LayoutUnit m_preferredMinWidth;

    PreferredWidthValue()
        : PreferredWidthValue(0, 0)
    {
    }

    PreferredWidthValue(LayoutUnit preferredWidth, LayoutUnit preferredMinWidth)
        : m_preferredWidth(preferredWidth)
        , m_preferredMinWidth(preferredMinWidth)
    {
    }
};

class LayoutContext {
public:
    struct AscenderInfo {
        FrameBlockBox* m_block;
        size_t m_lineIndex;
    };

    LayoutContext(Starfish* starfish, FrameDocument* frameDocument)
        : m_starfish(starfish)
        , m_frameDocument(frameDocument)
        , m_basisItemWithAutoMinHeight(nullptr)
        , m_viewportWidthDamaged(false)
        , m_viewportHeightDamaged(false)
        , m_isQuickLayout(false)
        , m_inComputingBasisSize(false)
    {
        establishBlockFormattingContext(true, true);
    }

    ~LayoutContext()
    {
        removeBlockFormattingContext();
        STARFISH_ASSERT(m_blockFormattingContextInfo.size() == 0);
        STARFISH_ASSERT(m_absolutePositionedBoxes.size() == 0);
        STARFISH_ASSERT(m_relativePositionedBoxes.size() == 0);
    }

    Starfish* starfish()
    {
        return m_starfish;
    }

    FrameDocument* frameDocument()
    {
        return m_frameDocument;
    }

    void establishBlockFormattingContext(bool isNormalFlow, bool isRoot = false)
    {
        if (!isNormalFlow || isRoot) {
            std::vector<FrameBlockBox*>* s = new (
                m_poolAllocator.allocate(sizeof(std::vector<FrameBlockBox*>)))
                std::vector<FrameBlockBox*>();
            std::vector<FloatingBoxInfo>* s2 = new (
                m_poolAllocator.allocate(sizeof(std::vector<FloatingBoxInfo>)))
                std::vector<FloatingBoxInfo>();
            std::unordered_map<FrameBlockBox*, LayoutUnit>* s3 =
                new (m_poolAllocator.allocate(
                    sizeof(std::unordered_map<FrameBlockBox*, LayoutUnit>)))
                    std::unordered_map<FrameBlockBox*, LayoutUnit>();
            std::unordered_map<Frame*, FrameBlockBox*>* s4 =
                new (m_poolAllocator.allocate(
                    sizeof(std::unordered_map<Frame*, FrameBlockBox*>)))
                    std::unordered_map<Frame*, FrameBlockBox*>();
            std::vector<FrameBlockBox*>* s5 = new (
                m_poolAllocator.allocate(sizeof(std::vector<FrameBlockBox*>)))
                std::vector<FrameBlockBox*>();
            std::unordered_map<FrameBlockBox*,
                               std::pair<AscenderInfo, LayoutUnit>>* s6 =
                new (m_poolAllocator.allocate(sizeof(
                    std::unordered_map<FrameBlockBox*,
                                       std::pair<AscenderInfo, LayoutUnit>>)))
                    std::unordered_map<FrameBlockBox*,
                                       std::pair<AscenderInfo, LayoutUnit>>();
            std::unordered_map<FrameTableCellBox*,
                               std::pair<AscenderInfo, LayoutUnit>>* s7 =
                new (m_poolAllocator.allocate(sizeof(
                    std::unordered_map<FrameTableCellBox*,
                                       std::pair<AscenderInfo, LayoutUnit>>)))
                    std::unordered_map<FrameTableCellBox*,
                                       std::pair<AscenderInfo, LayoutUnit>>();
            std::unordered_map<PreferredWidthKey, PreferredWidthValue>* s8 =
                new (m_poolAllocator.allocate(
                    sizeof(std::unordered_map<PreferredWidthKey,
                                              PreferredWidthValue>)))
                    std::unordered_map<PreferredWidthKey,
                                       PreferredWidthValue>();
            std::unordered_map<FrameBox*, LayoutUnit>* s9 =
                new (m_poolAllocator.allocate(
                    sizeof(std::unordered_map<FrameBox*, LayoutUnit>)))
                    std::unordered_map<FrameBox*, LayoutUnit>();
            m_blockFormattingContextInfo.emplace_back(
                isNormalFlow, isRoot, s, s2, s3, s4, s5, s6, s7, s8, s9);
        } else {
            BlockFormattingContext& back = m_blockFormattingContextInfo.back();
            std::vector<FloatingBoxInfo>* s = new (
                m_poolAllocator.allocate(sizeof(std::vector<FloatingBoxInfo>)))
                std::vector<FloatingBoxInfo>();
            m_blockFormattingContextInfo.emplace_back(
                isNormalFlow, isRoot, back.m_inlineBlockBoxStack, s,
                back.m_lineBoxAscenders, back.m_firstLineCandidates,
                back.m_blockBoxAligningAtFirstBaselineStack,
                back.m_firstLineAscenders, back.m_tempAscenders,
                back.m_preferredWidthValues, back.m_contentHeights);
        }
    }

    void removeBlockFormattingContext()
    {
        auto& lastBFC = m_blockFormattingContextInfo.back();
        if (lastBFC.m_isRoot || !lastBFC.m_isNormalFlow) {
            lastBFC.m_inlineBlockBoxStack->~vector();
            lastBFC.m_lineBoxAscenders->~unordered_map();
            lastBFC.m_firstLineCandidates->~unordered_map();
            lastBFC.m_blockBoxAligningAtFirstBaselineStack->~vector();
            lastBFC.m_firstLineAscenders->~unordered_map();
            lastBFC.m_tempAscenders->~unordered_map();
            lastBFC.m_preferredWidthValues->~unordered_map();
            lastBFC.m_contentHeights->~unordered_map();
        }

        lastBFC.m_floatBoxes->~vector();
        m_blockFormattingContextInfo.pop_back();
    }

    void registerFloatingBox(FrameBox* box);
    void unregisterFloatingBoxes(size_t from);
    LayoutUnit clearedDistanceToFloatBottom(LayoutUnit yPosition,
                                            ClearValue clearValue,
                                            size_t* idx = nullptr);
    LayoutUnit nextDistanceToFloatBottom(LayoutUnit yPosition,
                                         LayoutUnit height);
    void resetLastTopLoc();
    LayoutUnit lastTopLoc();
    std::pair<LayoutUnit, LayoutUnit> horizontalBoundaryBetweenFloatingBoxes(
        LayoutUnit yPosition, LayoutUnit height, LayoutUnit left,
        LayoutUnit right);
    bool isCollidedWithFloatingBoxes(LayoutLocation loc, FrameBox* box,
                                     LayoutUnit leftBoundary,
                                     LayoutUnit rightBoundary);
    size_t floatingBoxesSize();
    void reCacheFloatingBoxes(size_t from);
    void reCacheFloatingBoxesByXDiff(size_t from, LayoutUnit xDiff);
    static LayoutUnit parentContentWidth(Frame* currentFrame);
    static bool parentHasFixedHeight(Frame* currentFrame);
    static LayoutUnit parentFixedHeight(Frame* currentFrame,
                                        bool isQuirksMode = false);
    LayoutUnit specifiedVerticalValue(Frame* f, Length l);

    void pushInlineBlockBox(FrameBlockBox* blockBox)
    {
        m_blockFormattingContextInfo.back().m_inlineBlockBoxStack->push_back(
            blockBox);
    }

    void popInlineBlockBox()
    {
        m_blockFormattingContextInfo.back().m_inlineBlockBoxStack->pop_back();
    }

    void advanceLineBoxAscender(LayoutUnit a);
    void registerLineBoxAscender(FrameBlockBox* blockBox, LineBox* lb,
                                 LayoutUnit ascender);
    Optional<LayoutUnit> lineBoxAscender(FrameBlockBox* box);

    void pushBlockBoxAligningAtFirstBaseline(FrameBlockBox* blockBox)
    {
        m_blockFormattingContextInfo.back()
            .m_blockBoxAligningAtFirstBaselineStack->push_back(blockBox);
    }

    void popBlockBoxAligningAtFirstBaseline()
    {
        m_blockFormattingContextInfo.back()
            .m_blockBoxAligningAtFirstBaselineStack->pop_back();
    }

    // True while some enclosing box reads line ascenders back from the
    // layout walk of its content: an inline-level box being placed in its
    // line (m_inlineBlockBoxStack) or a flex item / table cell aligned at
    // its first baseline (m_blockBoxAligningAtFirstBaselineStack). Those
    // ascenders are registered by descendants' inline layout
    // (registerLineBoxAscender), so no descendant may skip its walk then.
    bool isCollectingAscenders()
    {
        BlockFormattingContext& c = m_blockFormattingContextInfo.back();
        return !c.m_inlineBlockBoxStack->empty() ||
               !c.m_blockBoxAligningAtFirstBaselineStack->empty();
    }

    void registerFirstLineAscender(FrameBlockBox* owner, LineBox* lineBox,
                                   LayoutUnit ascender);
    Optional<std::pair<LineBox*, LayoutUnit>> firstLineAscender(
        FrameBlockBox* blockBox);

    void tempReigsterFirstLineAscender(
        FrameTableCellBox* cellBox,
        std::pair<LineBox*, LayoutUnit> ascenderInfo);
    Optional<std::pair<LineBox*, LayoutUnit>> tempFirstLineAscender(
        FrameTableCellBox* cellBox);

    Optional<PreferredWidthValue> preferredWidthInfo(PreferredWidthKey key);
    void registerPreferredWidthInfo(PreferredWidthKey key,
                                    PreferredWidthValue value);

    void registerAbsolutePositionedBox(FrameBox* box);

    // Blocks that completed a real layout this pass: the only ones whose
    // scroll rect can have changed (FrameBlockBox::computeScrollRectIfNeeded).
    void registerBlockForScrollRectUpdate(FrameBlockBox* box)
    {
        m_blocksForScrollRectUpdate.push_back(box);
    }
    const std::vector<FrameBlockBox*>& blocksForScrollRectUpdate() const
    {
        return m_blocksForScrollRectUpdate;
    }

    void layoutRegisteredAbsolutePositionedBoxes(
        FrameBlockBox* containingBlock);

    void clearRegisteredAbsolutePositionedBoxes(FrameBlockBox* containingBlock);

    // Drops every registration whose containing block is subtreeRoot or lies
    // under it.
    void clearRegisteredAbsolutePositionedBoxesWithin(Frame* subtreeRoot);

    void addToRelativePositionedBoxes(FrameBox* box, bool dueToSelf);

    void layoutRegisteredRelativePositionedBoxes(
        FrameBlockBox* containingBlock);
    void layoutRelativePositionedBox(FrameBox* box, bool dueToSelf);

    void setMarginCollapseResult(FrameBox* f, const MarginCollapseResult& r)
    {
        m_marginCollapseResult[f] = r;
    }

    const MarginCollapseResult& marginCollapseResult(FrameBox* f)
    {
        return m_marginCollapseResult[f];
    }

    void setMarginInfo(FrameBlockBox* f, MarginInfo* marginInfo)
    {
        m_marginInfo[f] = marginInfo;
    }

    MarginInfo* marginInfo(FrameBlockBox* f)
    {
        return m_marginInfo[f];
    }

    void setMaxPositiveMarginTop(LayoutUnit m)
    {
        m_blockFormattingContextInfo.back().m_maxPositiveMarginTop = m;
    }

    LayoutUnit maxPositiveMarginTop()
    {
        return m_blockFormattingContextInfo.back().m_maxPositiveMarginTop;
    }

    void setMaxNegativeMarginTop(LayoutUnit m)
    {
        m_blockFormattingContextInfo.back().m_maxNegativeMarginTop = m;
    }

    LayoutUnit maxNegativeMarginTop()
    {
        return m_blockFormattingContextInfo.back().m_maxNegativeMarginTop;
    }

    void setMaxMarginTop(LayoutUnit pos, LayoutUnit neg)
    {
        STARFISH_ASSERT(pos >= 0 && neg >= 0);
        m_blockFormattingContextInfo.back().m_maxPositiveMarginTop = pos;
        m_blockFormattingContextInfo.back().m_maxNegativeMarginTop = neg;
    }

    void setMaxPositiveMarginBottom(LayoutUnit m)
    {
        m_blockFormattingContextInfo.back().m_maxPositiveMarginBottom = m;
    }

    LayoutUnit maxPositiveMarginBottom()
    {
        return m_blockFormattingContextInfo.back().m_maxPositiveMarginBottom;
    }

    void setMaxNegativeMarginBottom(LayoutUnit m)
    {
        m_blockFormattingContextInfo.back().m_maxNegativeMarginBottom = m;
    }

    LayoutUnit maxNegativeMarginBottom()
    {
        return m_blockFormattingContextInfo.back().m_maxNegativeMarginBottom;
    }

    void setMaxMarginBottom(LayoutUnit pos, LayoutUnit neg)
    {
        STARFISH_ASSERT(pos >= 0 && neg >= 0);
        m_blockFormattingContextInfo.back().m_maxPositiveMarginBottom = pos;
        m_blockFormattingContextInfo.back().m_maxNegativeMarginBottom = neg;
    }

    bool canFloatCollapseWithMarginTop(size_t idx);

    bool checkIfThisIsFirstLineCandidate(FrameBlockBox* blockBox);
    void registerFirstLineCandidate(FrameBlockBox* blockBox);

    void registerContentHeight(FrameBox* box, LayoutUnit contentHeight);
    LayoutUnit contentHeight(FrameBox* box);

    Optional<LayoutUnit> lookupFirstLineOrDefiniteHeight(FrameBox* box);

    void pushIntoLineBoxPool(LineBox* b);

    bool hasItemInLineBoxPool()
    {
        return m_lineBoxPool.size();
    }

    void* takeFromLineBoxPool()
    {
        void* ret = m_lineBoxPool.back();
        m_lineBoxPool.pop_back();
        return ret;
    }

    void pushIntoInlineTextBoxPool(InlineTextBox* b);

    bool hasItemInInlineTextBoxPool()
    {
        return m_inlineTextBoxPool.size();
    }

    void* takeFromInlineTextBoxPool()
    {
        void* ret = m_inlineTextBoxPool.back();
        m_inlineTextBoxPool.pop_back();
        return ret;
    }

    void pushIntoInlineNonReplacedBoxPool(InlineNonReplacedBox* b);

    bool hasItemInInlineNonReplacedBoxPool()
    {
        return m_inlineNonReplacedBoxPool.size();
    }

    void* takeFromInlineNonReplacedBoxPool()
    {
        void* ret = m_inlineNonReplacedBoxPool.back();
        m_inlineNonReplacedBoxPool.pop_back();
        return ret;
    }

    void markViewportWidthDamaged()
    {
        m_viewportWidthDamaged = true;
    }

    bool viewportWidthDamaged() const
    {
        return m_viewportWidthDamaged;
    }

    void markViewportHeightDamaged()
    {
        m_viewportHeightDamaged = true;
    }

    bool viewportHeightDamaged() const
    {
        return m_viewportHeightDamaged;
    }

    bool isQuickLayout()
    {
        return m_isQuickLayout;
    }

    void setIsQuickLayout(bool b)
    {
        m_isQuickLayout = b;
    }

    bool inComputingBasisSize()
    {
        return m_inComputingBasisSize;
    }

    void setInComputingBasisSize(bool b)
    {
        m_inComputingBasisSize = b;
    }

    // The flex item whose basis is being measured, when the zero min-height
    // the measurement installs stands in for `min-height: auto`.
    FrameBox* basisItemWithAutoMinHeight()
    {
        return m_basisItemWithAutoMinHeight;
    }

    void setBasisItemWithAutoMinHeight(FrameBox* flexItem)
    {
        m_basisItemWithAutoMinHeight = flexItem;
    }

    bool didResetTable(FrameTableBox* table)
    {
        auto it = m_didResetTables.find(table);
        return it != m_didResetTables.end();
    }

    void markDidResetTable(FrameTableBox* table)
    {
        m_didResetTables[table] = true;
    }

    void applyInvertOffsetBeforeApplyingRelativePositionInQuickLayout(
        FrameBox* fb);

    Optional<LayoutUnit> testBasisSizeCache(
        Frame* flexItem, bool isMainAxisInInlineAxis,
        LayoutUnit availableMainCrossSize,
        bool shouldRespectPercentageWidthOnComputingBasisSize);
    void registerToBasisSizeCache(
        Frame* flexItem, LayoutUnit availableMainCrossSize,
        bool seenPercentageWidth,
        bool shouldRespectPercentageWidthOnComputingBasisSize,
        LayoutUnit basisSize);
    void unregisterToBasisSizeCache(Frame* flexItem,
                                    LayoutUnit availableMainCrossSize);

    Optional<LayoutUnit> testFlexAutoMinMainSizeCache(
        Frame* flexItem, LayoutUnit availableCrossSize,
        bool shouldRespectPercentageWidthOnComputingBasisSize);
    void registerToFlexAutoMinMainSizeCache(
        Frame* flexItem, LayoutUnit availableCrossSize,
        bool shouldRespectPercentageWidthOnComputingBasisSize,
        LayoutUnit contentSuggestion);

    Optional<std::pair<LayoutUnit, LayoutUnit>> testGridItemPreferredWidthCache(
        Frame* gridItem, LayoutUnit availableWidth);
    void registerToGridItemPreferredWidthCache(Frame* gridItem,
                                               LayoutUnit availableWidth,
                                               LayoutUnit preferredWidth,
                                               LayoutUnit preferredMinWidth);
    void registerModifiedStyleFlexItem(Frame* flexItem);
    void unregisterModifiedStyleFlexItem(Frame* flexItem);
    bool isModifiedStyleFlexItem(Frame* flexItem);

private:
    struct BlockFormattingContext {
        BlockFormattingContext(
            bool isNormalFlow, bool isRoot,
            std::vector<FrameBlockBox*>* inlineBlockBoxStack,
            std::vector<FloatingBoxInfo>* floatBoxes,
            std::unordered_map<FrameBlockBox*, LayoutUnit>* lineBoxAscenders,
            std::unordered_map<Frame*, FrameBlockBox*>* firstLineCandidates,
            std::vector<FrameBlockBox*>* blockBoxAligningFirstLineStack,
            std::unordered_map<FrameBlockBox*,
                               std::pair<AscenderInfo, LayoutUnit>>*
                firstLineAscenders,
            std::unordered_map<FrameTableCellBox*,
                               std::pair<AscenderInfo, LayoutUnit>>*
                tempAscenders,
            std::unordered_map<PreferredWidthKey, PreferredWidthValue>*
                preferredWidthValues,
            std::unordered_map<FrameBox*, LayoutUnit>* contentHeights)
            : m_isRoot(isRoot)
            , m_isNormalFlow(isNormalFlow)
            , m_topLocOfFloatBox(intMinForLayoutUnit)
            , m_inlineBlockBoxStack(inlineBlockBoxStack)
            , m_floatBoxes(floatBoxes)
            , m_lineBoxAscenders(lineBoxAscenders)
            , m_firstLineCandidates(firstLineCandidates)
            , m_blockBoxAligningAtFirstBaselineStack(
                  blockBoxAligningFirstLineStack)
            , m_firstLineAscenders(firstLineAscenders)
            , m_tempAscenders(tempAscenders)
            , m_preferredWidthValues(preferredWidthValues)
            , m_contentHeights(contentHeights)
        {
        }
        bool m_isRoot;
        bool m_isNormalFlow;
        LayoutUnit m_maxPositiveMarginTop;
        LayoutUnit m_maxNegativeMarginTop;
        LayoutUnit m_maxPositiveMarginBottom;
        LayoutUnit m_maxNegativeMarginBottom;
        LayoutUnit m_topLocOfFloatBox;
        std::vector<FrameBlockBox*>* m_inlineBlockBoxStack;
        std::vector<FloatingBoxInfo>* m_floatBoxes;
        std::unordered_map<FrameBlockBox*, LayoutUnit>* m_lineBoxAscenders;
        std::unordered_map<Frame*, FrameBlockBox*>* m_firstLineCandidates;
        std::vector<FrameBlockBox*>* m_blockBoxAligningAtFirstBaselineStack;
        std::unordered_map<FrameBlockBox*, std::pair<AscenderInfo, LayoutUnit>>*
            m_firstLineAscenders;
        std::unordered_map<FrameTableCellBox*,
                           std::pair<AscenderInfo, LayoutUnit>>*
            m_tempAscenders;
        std::unordered_map<PreferredWidthKey, PreferredWidthValue>*
            m_preferredWidthValues;
        std::unordered_map<FrameBox*, LayoutUnit>* m_contentHeights;
    };

    Starfish* m_starfish;
    FrameDocument* m_frameDocument;

    PoolAllocator m_poolAllocator;

    // NOTE. we don't need gc_allocator here. because, FrameTree already has
    // a reference for Frames
    std::vector<BlockFormattingContext> m_blockFormattingContextInfo;
    std::map<FrameBlockBox*, std::vector<FrameBox*>> m_absolutePositionedBoxes;
    std::vector<FrameBlockBox*> m_blocksForScrollRectUpdate;
    std::map<FrameBlockBox*, std::vector<std::pair<FrameBox*, bool>>>
        m_relativePositionedBoxes;
    // TODO move these maps into BlockFormattingContext
    std::unordered_map<FrameBox*, MarginCollapseResult> m_marginCollapseResult;
    std::unordered_map<FrameBlockBox*, MarginInfo*> m_marginInfo;
    std::unordered_map<FrameTableBox*, bool> m_didResetTables;
    GCVector<LineBox*> m_lineBoxPool;
    GCVector<InlineTextBox*> m_inlineTextBoxPool;
    GCVector<InlineNonReplacedBox*> m_inlineNonReplacedBoxPool;

    struct CachedBasisSizeFlags {
        bool m_seenPercentageWidth : 1;
        bool m_shouldRespectPercentageWidthOnComputingBasisSize : 1;

        CachedBasisSizeFlags(
            bool seenPercentageWidth,
            bool shouldRespectPercentageWidthOnComputingBasisSize)
            : m_seenPercentageWidth(seenPercentageWidth)
            , m_shouldRespectPercentageWidthOnComputingBasisSize(
                  shouldRespectPercentageWidthOnComputingBasisSize)
        {
        }
    };
    // <availableMainCrossSize, CachedBasisSizeFlags, basisSize>
    typedef std::vector<
        std::tuple<LayoutUnit, CachedBasisSizeFlags, LayoutUnit>>
        CachedBasisSizeVector;
    std::unordered_map<Frame*, CachedBasisSizeVector> m_basisSizeCache;
    // <availableCrossSize, shouldRespectPercentageWidthOnComputingBasisSize,
    //  contentSuggestion> for FlexFormattingContext::automaticMinimumMainSize.
    // The main size is always indefinite on that path, so it is not a key.
    typedef std::vector<std::tuple<LayoutUnit, bool, LayoutUnit>>
        CachedFlexAutoMinMainSizeVector;
    std::unordered_map<Frame*, CachedFlexAutoMinMainSizeVector>
        m_flexAutoMinMainSizeCache;
    std::vector<Frame*> m_modifiedStyleFlexItems;

    // <availableWidth, result>
    typedef std::vector<std::tuple<LayoutUnit, LayoutUnit, LayoutUnit>>
        CachedGridItemPreferredWidthVector;
    std::unordered_map<Frame*, CachedGridItemPreferredWidthVector>
        m_gridItemPreferredWidthCache;

    FrameBox* m_basisItemWithAutoMinHeight;

    bool m_viewportWidthDamaged : 1;
    bool m_viewportHeightDamaged : 1;
    bool m_isQuickLayout : 1;
    bool m_inComputingBasisSize : 1;

    void applyRelativePosition(FrameBox* box);
    void applyRelativePositionInlineCase(Frame* refF, FrameBox* box);
};

class FloatingBoxInfo {
public:
    FloatingBoxInfo(FrameBox* box, LayoutContext* ctx);
    void reCache(LayoutContext* ctx);

    FrameBox* box()
    {
        return m_box;
    }

    bool canLayoutParentCollapseWithMarginTop()
    {
        return m_canLayoutParentCollapseWithMarginTop;
    }

    bool isLeft()
    {
        return m_isLeft;
    }

    LayoutLocation loc()
    {
        return m_loc;
    }

    LayoutUnit top()
    {
        return m_top;
    }

    LayoutUnit bottom()
    {
        return m_bottom;
    }

    LayoutUnit horizontalBoundary()
    {
        return m_horizontalBoundary;
    }

private:
    FrameBox* m_box;
    bool m_isLeft;
    bool m_canLayoutParentCollapseWithMarginTop;
    LayoutLocation m_loc;
    LayoutUnit m_top;
    LayoutUnit m_bottom;
    LayoutUnit m_horizontalBoundary;
};

class LayoutContextQuickLayoutStateMaker {
public:
    LayoutContextQuickLayoutStateMaker(LayoutContext& ctx, bool inQuickLayout)
        : m_oldQuickLayoutState(ctx.isQuickLayout())
        , m_layoutContext(ctx)
    {
        m_layoutContext.setIsQuickLayout(inQuickLayout);
    }

    ~LayoutContextQuickLayoutStateMaker()
    {
        m_layoutContext.setIsQuickLayout(m_oldQuickLayoutState);
    }

private:
    bool m_oldQuickLayoutState;
    LayoutContext& m_layoutContext;
};

// measuredSubtree is the box the measurement lays out. The measurement is a
// throwaway pass: a block inside it that establishes a formatting context
// registers its absolutely positioned descendants but defers laying them out
// to its containing block's layout() (FrameBlockBox::layout skips that while
// a basis size is being computed), so the registrations outlive the
// measurement. They are only consumed if the final layout reaches the same
// containing block again, which a flex measurement memo hit skips; the
// leftover then trips LayoutContext's destructor. The final layout registers
// everything it lays out anew, so whatever the measurement queued under the
// measured box is dropped when it ends.
class LayoutContextComputingBasisSizeStateMaker {
public:
    LayoutContextComputingBasisSizeStateMaker(LayoutContext& ctx,
                                              bool inComputingBasisSize,
                                              Frame* measuredSubtree = nullptr)
        : m_oldInComputingBasisSize(ctx.inComputingBasisSize())
        , m_layoutContext(ctx)
        , m_measuredSubtree(measuredSubtree)
    {
        m_layoutContext.setInComputingBasisSize(inComputingBasisSize);
    }

    ~LayoutContextComputingBasisSizeStateMaker()
    {
        if (m_measuredSubtree) {
            m_layoutContext.clearRegisteredAbsolutePositionedBoxesWithin(
                m_measuredSubtree);
        }
        m_layoutContext.setInComputingBasisSize(m_oldInComputingBasisSize);
    }

private:
    bool m_oldInComputingBasisSize;
    LayoutContext& m_layoutContext;
    Frame* m_measuredSubtree;
};

enum HasFloat {
    HasNone,
    HasLeft,
    HasRight,
};

enum WordType {
    CollapsibleWhiteSpace,
    NonCollapsibleWhiteSpace,
    ForcedNewline,
    General,
};

class PreferredWidthContext {
public:
    PreferredWidthContext(LayoutContext& lc,
                          PreferredWidthContext* upperContext, Frame* frame,
                          Frame* owner, LayoutUnit lastKnownWidth)
        : m_layoutContext(lc)
        , m_upperContext(upperContext)
        , m_frame(frame)
        , m_owner(owner)
        , m_preferredWidthSoFar(0)
        , m_preferredMinWidthSoFar(0)
        , m_currentLineWidth(0)
        , m_textIndentWidth(0)
        , m_unprocessedStartingMBPWidth(0)
        , m_lastWhiteSpaceWidth(0)
        , m_wordWidth(0)
        , m_remainingWidth(std::max(lastKnownWidth, LayoutUnit(0)))
        , m_wordSoFar(0)
        , m_wordSpaces(0)
        , m_hasFloat(HasNone)
        , m_isWhiteSpaceAtLast(true)
        , m_isPendingWrapLine(false)
        , m_hasAppliedTextIndent(false)
        , m_ignoresOwnerAspectRatio(false)
        , m_measuresOwnerSize(false)
        , m_wordGoesOn(false)
        , m_isWordAtLast(false)
    {
    }

    Frame* owner() const
    {
        return m_owner;
    }

    void computePreferredWidth();

    LayoutContext& layoutContext()
    {
        return m_layoutContext;
    }

    PreferredWidthContext& nearestFloatContext();

    PreferredWidthContext* upperContext()
    {
        return m_upperContext;
    }

    LayoutUnit& floatLeftWidth()
    {
        return m_floatLeftWidth;
    }

    LayoutUnit& floatRightWidth()
    {
        return m_floatRightWidth;
    }

    void updatePreferredWidth(LayoutUnit r)
    {
        m_preferredWidthSoFar = std::max(m_preferredWidthSoFar, r);
    }

    void updatePreferredWidthConsiderMaxWidth(ComputedStyle* cs, LayoutUnit r)
    {
        if (cs) {
            auto maxWidth = cs->maxWidth();
            if (maxWidth.isSpecified() && maxWidth.isDefinite(false) &&
                m_preferredWidthSoFar > r) {
                m_preferredWidthSoFar = r;
            } else {
                updatePreferredWidth(r);
            }
        } else {
            updatePreferredWidth(r);
        }
    }

    LayoutUnit preferredWidth() const
    {
        return std::max(m_preferredWidthSoFar, m_preferredMinWidthSoFar);
    }

    void updatePreferredMinWidth(LayoutUnit w)
    {
        m_preferredMinWidthSoFar = std::max(m_preferredMinWidthSoFar, w);
    }

    // An inline box boundary is no soft wrap opportunity (css-text-3 §5.1):
    // a word that goes on into the next text or box end takes all of it,
    // and a box end right after a word joins it.
    void extendWord(LayoutUnit w)
    {
        if (m_wordGoesOn || m_isWordAtLast) {
            m_wordSoFar += w;
            updatePreferredMinWidth(m_wordSoFar);
        }
    }

    LayoutUnit currentLineWidth() const
    {
        return m_currentLineWidth;
    }

    void setCurrentLineWidth(LayoutUnit w)
    {
        m_currentLineWidth = w;
    }

    LayoutUnit textIndentWidth()
    {
        return m_textIndentWidth;
    }

    LayoutUnit widthAppliedByTextIndent(LayoutUnit w)
    {
        if (m_textIndentWidth != 0) {
            m_hasAppliedTextIndent |= true;
        }

        if (m_textIndentWidth >= 0 || -m_textIndentWidth < w) {
            w += m_textIndentWidth;
            m_textIndentWidth = 0;
        } else {
            m_textIndentWidth += w;
            w = 0;
        }

        return w;
    }

    void setTextIndentWidth(LayoutUnit w)
    {
        m_textIndentWidth = w;
    }

    LayoutUnit remainingWidth() const
    {
        return m_remainingWidth;
    }

    LayoutUnit preferredMinWidth() const
    {
        return m_preferredMinWidthSoFar;
    }

    LayoutUnit unprocessedStartingMBPWidth() const
    {
        return m_unprocessedStartingMBPWidth;
    }

    LayoutUnit mbpWidth(Frame* f);
    LayoutUnit leftMBPWidth(Frame* f);
    LayoutUnit rightMBPWidth(Frame* f);
    LayoutUnit startingMBPWidth(Frame* f);
    LayoutUnit endingMBPWidth(Frame* f);
    std::pair<LayoutUnit, LayoutUnit> preferredWidthsWithNewContext(Frame* f);

    int hasFloat() const
    {
        return m_hasFloat;
    }

    void setIsWhiteSpaceAtLast(bool isWhiteSpaceAtLast, LayoutUnit width)
    {
        m_isWhiteSpaceAtLast = isWhiteSpaceAtLast;
        if (isWhiteSpaceAtLast) {
            m_lastWhiteSpaceWidth = width;
        } else {
            m_lastWhiteSpaceWidth = 0;
        }
    }

    bool isWhiteSpaceAtLast() const
    {
        return m_isWhiteSpaceAtLast;
    }

    bool isPendingWrapLine() const
    {
        return m_isPendingWrapLine;
    }

    bool hasAppliedTextIndent() const
    {
        return m_hasAppliedTextIndent;
    }

    bool isFirstLineBox() const
    {
        return false;
    }

    void breakLine(bool wrapped, bool dueToBr)
    {
        finishLine(wrapped);
        setIsWhiteSpaceAtLast(true, 0);
        if (m_hasAppliedTextIndent || dueToBr) {
            m_textIndentWidth = 0;
        }
        m_currentLineWidth = 0;
        m_isPendingWrapLine = false;
    }

    void finishLine(bool wrapped)
    {
        if (wrapped) {
            removeDanglingSpace();
            updatePreferredWidth(
                std::max(m_remainingWidth, m_currentLineWidth));
        } else {
            updateCurrentLineWidthByWordWidth();
            removeDanglingSpace();
            updatePreferredWidth(m_currentLineWidth);
        }
    }

    void handleTextToken(TextToken& token);

    LayoutUnit minContentWidth(const TextToken& token, LayoutUnit wordWidth);

    void handleFloatingBox(Frame* f, LayoutUnit w);

    void updateCurrentLineWidthByWordWidth()
    {
        if (m_wordWidth == 0) {
            return;
        }

        if (canAppendToCurrentLine(m_wordWidth)) {
            m_currentLineWidth += m_wordWidth;
        } else {
            breakLine(true, false);
            m_currentLineWidth = m_wordWidth;
        }
        m_wordWidth = 0;
    }

    void updateCurrentLineWidth(Frame* f, LayoutUnit w,
                                WordType type = General);

    void updateUnprocessedStartingMBPWidth(Frame* f);

    void computePreferredWidthInline(Frame* prent);

    LayoutUnit wordSpacing(const TextToken& token);

    // Measure the owner's content alone, without the width its preferred
    // aspect ratio gives it (the content-based minimum of such a box).
    void setIgnoresOwnerAspectRatio(bool b)
    {
        m_ignoresOwnerAspectRatio = b;
    }

    bool ignoresOwnerAspectRatio()
    {
        return m_ignoresOwnerAspectRatio;
    }

    // Measure the owner's min-/max-content size, which its min-width and
    // max-width don't clamp; they clamp its contributions (css-sizing-3
    // §5.1, §5.2).
    void setMeasuresOwnerSize(bool b)
    {
        m_measuresOwnerSize = b;
    }

    bool measuresOwnerSize()
    {
        return m_measuresOwnerSize;
    }

private:
    LayoutContext& m_layoutContext;
    PreferredWidthContext* m_upperContext;
    LayoutUnit m_floatLeftWidth;
    LayoutUnit m_floatRightWidth;
    Frame* m_frame;
    Frame* m_owner;
    LayoutUnit m_preferredWidthSoFar;
    LayoutUnit m_preferredMinWidthSoFar;
    LayoutUnit m_currentLineWidth;
    LayoutUnit m_textIndentWidth;
    LayoutUnit m_unprocessedStartingMBPWidth;
    LayoutUnit m_lastWhiteSpaceWidth;
    LayoutUnit m_wordWidth;
    LayoutUnit m_remainingWidth;
    // The min-content word so far, and white space that does not wrap,
    // which joins it only if the word goes on after it.
    LayoutUnit m_wordSoFar;
    LayoutUnit m_wordSpaces;
    int m_hasFloat;
    bool m_isWhiteSpaceAtLast;
    bool m_isPendingWrapLine;
    bool m_hasAppliedTextIndent;
    bool m_ignoresOwnerAspectRatio;
    bool m_measuresOwnerSize;
    bool m_wordGoesOn;
    bool m_isWordAtLast;

    bool canAppendToCurrentLineBox(LayoutUnit width);
    bool hasFloatingBoxAlreadyInLineBox() const
    {
        return m_hasFloat != HasNone;
    }

    bool canInsertFloatingBox(Frame* f);
    bool canAppendToCurrentLine(LayoutUnit width);

    void removeDanglingSpace()
    {
        m_currentLineWidth -= m_lastWhiteSpaceWidth;
    }
};

class PaintingContext {
public:
    explicit PaintingContext(Canvas* canvas, PaintPassMemos* memos = nullptr)
        : m_canvas(canvas)
        , m_paintingStage(PaintingNormalFlowBlock)
        , m_memos(memos)
    {
    }

    Canvas* m_canvas;
    PaintingStage m_paintingStage;
    // Memo tables of the paint pass this context belongs to, or null when
    // painting outside a WebView pass - the memoized values are then simply
    // recomputed.
    PaintPassMemos* m_memos;
};

class FrameTreeItemModel {
public:
    FrameTreeItemModel()
    {
        m_firstChild = m_lastChild = m_next = m_previous = m_parent = nullptr;
    }

    Frame* m_parent;

    Frame* m_previous;
    Frame* m_next;

    Frame* m_firstChild;
    Frame* m_lastChild;
};

class Frame : public gc {
    friend class LayoutContext;

public:
    void computeShouldApplyOverflow();
    bool shouldApplyOverflow()
    {
        return m_flags.m_shouldApplyOverflow;
    }

    // NOTE
    // when override this function,
    // you should call function at decendent's constructor
    // since we call computeStyle flags on Frame's constructor
    // in constructor, virtual function not working well
    // (this is a c++ spec)
    virtual void computeStyleFlags();

    virtual ~Frame()
    {
    }

    virtual bool isFrameBox() const
    {
        return false;
    }

    virtual bool isLineBox()
    {
        return false;
    }

    virtual bool isFrameBlockBox()
    {
        return false;
    }

    virtual bool isFrameFlexibleBox()
    {
        return false;
    }

    virtual bool isFrameGridBox()
    {
        return false;
    }

    virtual bool isFrameDocument()
    {
        return false;
    }

    bool isFrameText() const
    {
        return m_flags.m_isFrameText;
    }

    virtual bool isFrameCounterText() const
    {
        return false;
    }

    virtual bool isFrameQuoteText() const
    {
        return false;
    }

    virtual bool isFrameInline()
    {
        return false;
    }

    virtual bool isFrameLineBreak()
    {
        return false;
    }

    virtual bool isFrameReplaced()
    {
        return false;
    }

    virtual bool isInlineBox() const
    {
        return false;
    }

    virtual bool isInlineTextBox() const
    {
        return false;
    }

    virtual bool isInlineNonReplacedBox() const
    {
        return false;
    }

    virtual bool isInlineBoxLayoutParentBox() const
    {
        return false;
    }

    virtual bool isFrameTableObjectBox()
    {
        return false;
    }

    virtual bool isFrameTableBox()
    {
        return false;
    }

    virtual bool isFrameTableCaptionBox()
    {
        return false;
    }

    virtual bool isFrameTableColBox()
    {
        return false;
    }

    virtual bool isFrameTableSectionBox()
    {
        return false;
    }

    virtual bool isFrameTableRowBox()
    {
        return false;
    }

    virtual bool isFrameTableCellBox()
    {
        return false;
    }

    virtual bool isFrameInputBox()
    {
        return false;
    }

    virtual bool isFrameRangeBox()
    {
        return false;
    }

    virtual bool isFrameButtonBox()
    {
        return false;
    }

    virtual bool needsSVGGeometryAttributes()
    {
        return false;
    }

    virtual bool isFrameSVGSVGBox()
    {
        return false;
    }

    virtual bool isFrameSVGBox()
    {
        return false;
    }

    virtual bool isFrameSVGClipPathBox()
    {
        return false;
    }

    virtual bool isFrameSVGMaskBox()
    {
        return false;
    }

    virtual bool isFrameSVGInvisibleBox()
    {
        return false;
    }

    virtual bool isFrameSVGViewportContextBox()
    {
        return false;
    }

    virtual bool isFrameSelectBox()
    {
        return false;
    }

    virtual bool isFrameOptGroupBox()
    {
        return false;
    }

    virtual bool isFrameOptionBox()
    {
        return false;
    }

    virtual bool isFrameSVGGBox()
    {
        return false;
    }

#ifdef STARFISH_ENABLE_CANVAS
    virtual bool isFrameReplacedCanvas()
    {
        return false;
    }
#endif

    FrameText* asFrameText()
    {
        STARFISH_ASSERT(isFrameText());
        return (FrameText*)this;
    }

    FrameCounterText* asFrameCounterText()
    {
        STARFISH_ASSERT(isFrameCounterText());
        return (FrameCounterText*)this;
    }

    FrameQuoteText* asFrameQuoteText()
    {
        STARFISH_ASSERT(isFrameQuoteText());
        return (FrameQuoteText*)this;
    }

    FrameBox* asFrameBox()
    {
        STARFISH_ASSERT(isFrameBox());
        return (FrameBox*)this;
    }

    FrameReplaced* asFrameReplaced()
    {
        STARFISH_ASSERT(isFrameReplaced());
        return (FrameReplaced*)this;
    }

    FrameBlockBox* asFrameBlockBox()
    {
        STARFISH_ASSERT(isFrameBlockBox());
        return (FrameBlockBox*)this;
    }

    FrameDocument* asFrameDocument()
    {
        STARFISH_ASSERT(isFrameDocument());
        return (FrameDocument*)this;
    }

    FrameFlexibleBox* asFrameFlexibleBox()
    {
        STARFISH_ASSERT(isFrameFlexibleBox());
        return (FrameFlexibleBox*)this;
    }

    FrameGridBox* asFrameGridBox()
    {
        STARFISH_ASSERT(isFrameGridBox());
        return (FrameGridBox*)this;
    }

    FrameInline* asFrameInline()
    {
        STARFISH_ASSERT(isFrameInline());
        return (FrameInline*)this;
    }

    FrameLineBreak* asFrameLineBreak()
    {
        STARFISH_ASSERT(isFrameLineBreak());
        return (FrameLineBreak*)this;
    }

    LineBox* asLineBox()
    {
        STARFISH_ASSERT(isLineBox());
        return (LineBox*)this;
    }

    InlineTextBox* asInlineTextBox()
    {
        STARFISH_ASSERT(isInlineTextBox());
        return (InlineTextBox*)this;
    }

    InlineNonReplacedBox* asInlineNonReplacedBox()
    {
        STARFISH_ASSERT(isInlineNonReplacedBox());
        return (InlineNonReplacedBox*)this;
    }

    InlineBoxLayoutParentBox* asInlineBoxLayoutParentBox()
    {
        STARFISH_ASSERT(isInlineBoxLayoutParentBox());
        return (InlineBoxLayoutParentBox*)this;
    }
    FrameTableObjectBox* asFrameTableObjectBox()
    {
        STARFISH_ASSERT(isFrameTableObjectBox());
        return (FrameTableObjectBox*)this;
    }

    FrameTableBox* asFrameTableBox()
    {
        STARFISH_ASSERT(isFrameTableBox());
        return (FrameTableBox*)this;
    }

    FrameTableCaptionBox* asFrameTableCaptionBox()
    {
        STARFISH_ASSERT(isFrameTableCaptionBox());
        return (FrameTableCaptionBox*)this;
    }

    FrameTableSectionBox* asFrameTableSectionBox()
    {
        STARFISH_ASSERT(isFrameTableSectionBox());
        return (FrameTableSectionBox*)this;
    }

    FrameTableRowBox* asFrameTableRowBox()
    {
        STARFISH_ASSERT(isFrameTableRowBox());
        return (FrameTableRowBox*)this;
    }

    FrameTableCellBox* asFrameTableCellBox()
    {
        STARFISH_ASSERT(isFrameTableCellBox());
        return (FrameTableCellBox*)this;
    }

    FrameTableColBox* asFrameTableColBox()
    {
        STARFISH_ASSERT(isFrameTableColBox());
        return (FrameTableColBox*)this;
    }

    FrameInputBox* asFrameInputBox()
    {
        STARFISH_ASSERT(isFrameInputBox());
        return (FrameInputBox*)this;
    }

    FrameSelectBox* asFrameSelectBox()
    {
        STARFISH_ASSERT(isFrameSelectBox());
        return (FrameSelectBox*)this;
    }

    FrameOptionBox* asFrameOptionBox()
    {
        STARFISH_ASSERT(isFrameOptionBox());
        return (FrameOptionBox*)this;
    }

    FrameSVGBox* asFrameSVGBox()
    {
        STARFISH_ASSERT(isFrameSVGBox());
        return (FrameSVGBox*)this;
    }

    FrameSVGSVGBox* asFrameSVGSVGBox()
    {
        STARFISH_ASSERT(isFrameSVGSVGBox());
        return (FrameSVGSVGBox*)this;
    }

    FrameSVGClipPathBox* asFrameSVGClipPathBox()
    {
        STARFISH_ASSERT(isFrameSVGClipPathBox());
        return (FrameSVGClipPathBox*)this;
    }

    FrameSVGMaskBox* asFrameSVGMaskBox()
    {
        STARFISH_ASSERT(isFrameSVGMaskBox());
        return (FrameSVGMaskBox*)this;
    }

    FrameSVGViewportContextBox* asFrameSVGViewportContextBox()
    {
        STARFISH_ASSERT(isFrameSVGViewportContextBox());
        return (FrameSVGViewportContextBox*)this;
    }

#ifdef STARFISH_ENABLE_CANVAS
    FrameReplacedCanvas* asFrameReplacedCanvas()
    {
        STARFISH_ASSERT(isFrameReplacedCanvas());
        return (FrameReplacedCanvas*)this;
    }
#endif

    bool isDirectDescendantOfTableCellBox()
    {
        for (Frame* p = this; p; p = p->parent()) {
            if (p->isFrameTableCellBox()) {
                return true;
            } else if (p->isFrameBlockBox()) {
                return false;
            }
        }
        return false;
    }

    ComputedStyle* style() const
    {
        if (UNLIKELY(isAnonymous())) {
            return m_styleWhenNodeIsAnonymous;
        } else {
            return node()->style();
        }
    }

    bool isTransformable()
    {
        // https://www.w3.org/TR/css-transforms-1/#transformable-element
        if (isFrameInline() || isInlineNonReplacedBox()) {
            return false;
        }
        return true;
    }

    Frame* firstLinePseudoComputedStyleOwnerFrame();
    ComputedStyle* createFirstLinePseudoComputedStyle(
        PseudoElementType pseudoId, ComputedStyle* parentStyle);
    ComputedStyle* cachedPseudoStyle(PseudoElementType pseudo,
                                     ComputedStyle* parentStyle);
    ComputedStyle* firstLineStyle(Frame* frame, ComputedStyle* frameStyle);
    std::pair<OverflowValue, OverflowValue> appliedOverflow();
    OverflowValue appliedOverflowX();
    OverflowValue appliedOverflowY();

    void updateComputedStyle(Node* refNode);

    inline Node* node() const
    {
        if (isFrameText()) {
            return nodeSlowCase();
        }
        if (isAnonymous()) {
            return nullptr;
        } else {
            return m_node;
        }
    }

    Node* nodeSlowCase() const;

    Node* nearstNotAnonymousNode() const
    {
        const Frame* cur = this;
        while (cur && !cur->node()) {
            cur = cur->parent();
        }

        if (cur) {
            return cur->node();
        } else {
            return nullptr;
        }
    }

    virtual void setParent(Frame* f)
    {
        frameTreeItemModel()->m_parent = f;
    }

    Frame* parent() const
    {
        return frameTreeItemModel()->m_parent;
    }

    virtual Frame* layoutParent() const
    {
        return parent();
    }

    Frame* nearestAncestorFrameBox() const;

    Frame* next() const
    {
        return frameTreeItemModel()->m_next;
    }

    Frame* previous() const
    {
        return frameTreeItemModel()->m_previous;
    }

    Frame* firstChild() const
    {
        return frameTreeItemModel()->m_firstChild;
    }

    Frame* lastChild() const
    {
        return frameTreeItemModel()->m_lastChild;
    }

    bool hasChildren() const
    {
        if (hasFrameTreeItemModel() && frameTreeItemModel()->m_firstChild) {
            return true;
        }
        return false;
    }

    void appendChild(Frame* newChild)
    {
        STARFISH_ASSERT(newChild->parent() == nullptr);

        newChild->setParent(this);
        Frame* lChild = lastChild();

        if (lChild) {
            newChild->frameTreeItemModel()->m_previous = lChild;
            lChild->frameTreeItemModel()->m_next = newChild;
        } else {
            frameTreeItemModel()->m_firstChild = newChild;
        }

        frameTreeItemModel()->m_lastChild = newChild;
    }

    void insertBefore(Optional<Frame*> nextChild, Frame* newChild)
    {
        STARFISH_ASSERT(!newChild->parent());

        if (!nextChild) {
            appendChild(newChild);
            return;
        }

        Frame* prev = nextChild->frameTreeItemModel()->m_previous;
        if (prev) {
            prev->frameTreeItemModel()->m_next = newChild;
        } else {
            frameTreeItemModel()->m_firstChild = newChild;
        }
        newChild->setParent(this);
        newChild->frameTreeItemModel()->m_previous = prev;
        newChild->frameTreeItemModel()->m_next = nextChild.value();
        nextChild->frameTreeItemModel()->m_previous = newChild;
    }

    void prependChild(Frame* newChild)
    {
        STARFISH_ASSERT(!newChild->parent());
        STARFISH_ASSERT(!newChild->previous());
        STARFISH_ASSERT(!newChild->next());

        Frame* oldFirst = firstChild();
        frameTreeItemModel()->m_firstChild = newChild;
        newChild->setParent(this);
        if (oldFirst) {
            oldFirst->frameTreeItemModel()->m_previous = newChild;
            newChild->frameTreeItemModel()->m_next = oldFirst;
        } else {
            frameTreeItemModel()->m_lastChild = newChild;
        }
    }

    void removeChild(Frame* oldChild)
    {
        STARFISH_ASSERT(oldChild);
        STARFISH_ASSERT(oldChild->parent() == this);

        if (oldChild->frameTreeItemModel()->m_previous) {
            oldChild->frameTreeItemModel()
                ->m_previous->frameTreeItemModel()
                ->m_next = oldChild->next();
        }
        if (oldChild->frameTreeItemModel()->m_next) {
            oldChild->frameTreeItemModel()
                ->m_next->frameTreeItemModel()
                ->m_previous = oldChild->previous();
        }

        if (frameTreeItemModel()->m_firstChild == oldChild) {
            frameTreeItemModel()->m_firstChild = oldChild->next();
        }
        if (frameTreeItemModel()->m_lastChild == oldChild) {
            frameTreeItemModel()->m_lastChild = oldChild->previous();
        }

        oldChild->frameTreeItemModel()->m_previous = nullptr;
        oldChild->frameTreeItemModel()->m_next = nullptr;
        oldChild->setParent(nullptr);
    }

    Frame* previousInPreOrder() const
    {
        if (Frame* f = previous()) {
            while (Frame* lastChild = f->lastChild()) {
                f = lastChild;
            }
            return f;
        }

        return parent();
    }

#ifdef STARFISH_ENABLE_TEST
    virtual void dump(int depth)
    {
        // print FrameNode type in blue for debugging readability
        printf("\033[0;32m%s[%p]\033[0m", name(), this);
        if (isFlexItem()) {
            printf("\033[0;36m[FlexItem]\033[0m");
        }
        if (isGridItem()) {
            printf("\033[0;36m[GridItem]\033[0m");
        }
        if (needToEstablishBlockFormattingContext()) {
            if (needsPainting()) {
                printf("[BLKFRMTCTX]");
            }
        }
        if (needsPainting()) {
            printf("[NPTG]");
        }
        if (isAnonymous()) {
            printf("[ANNON]");
        } else {
            printf(" ");
            node()->dump();
        }
    }
#endif

    virtual const char* name()
    {
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }

    enum LayoutWantToResolve {
        ResolveWidth = 1,
        ResolveHeight = 1 << 1,
        ResolveAll = ResolveWidth | ResolveHeight,
    };
    virtual void layout(LayoutContext& ctx, LayoutWantToResolve resolveWhat)
    {
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }
    virtual void quickLayout(LayoutContext& ctx)
    {
        clearContentWidthDamaged();
        clearContentHeightDamaged();
        clearPaddingWidthDamaged();
        clearPaddingHeightDamaged();
    }

    enum PaintingKind {
        NormalFlowBlockChild,
        NonPositionedFloats,
        NormalFlowInline,
        ReplacedBlock,
    };
    void computePaintingFlags();
    void seenPaintingKind(PaintingKind kind);
    void markSeenNormalFlowInline()
    {
        m_flags.m_seenNormalFlowInline = true;
    }

    virtual bool isSelfCollapsingBlock(LayoutContext& ctx)
    {
        return false;
    }

    virtual void computePreferredWidth(PreferredWidthContext& ctx)
    {
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }

    virtual void layoutInline(LineFormattingContext& ctx)
    {
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }

    virtual InlineNonReplacedBox* firstInlineNonReplacedBox(FrameInline* f)
    {
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }

    virtual FrameInline* firstFrameInline(Node* n)
    {
        FrameInline* ret = nullptr;

        Frame* child = firstChild();
        while (child) {
            if ((ret = child->firstFrameInline(n))) {
                return ret;
            }

            child = child->next();
        }

        return ret;
    }

    virtual FrameInline* lastFrameInline(Node* n)
    {
        FrameInline* ret = nullptr;

        Frame* child = lastChild();
        while (child) {
            if ((ret = child->lastFrameInline(n))) {
                return ret;
            }

            child = child->previous();
        }

        return ret;
    }

    virtual void establishesStackingContextIfNeedsAndComputingPaintingFlags()
    {
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }

    struct ComputeVisibleRectContext {
        enum ComputePurpose {
            Scrolling,
            GraphicsBufferBySelf,
            GraphicsBufferByOtherLayer
        };
        ComputePurpose purpose;
        bool ignoreTransformOnce;
        bool isVisibleRectCollapsible;
        StackingContext* sourceStackingContext;
        FrameBox* sourceFrameBox;
        SkMatrix& tranformMatrix;
        LayoutRect& result;
        std::vector<FrameBox*> fragmentBoxStack;
        // When set (stacking-context visibleRect composition), descendant
        // stacking contexts' subtrees are excluded from the frame-tree
        // traversal: their rects are composed from the child contexts'
        // own visibleRect() instead (see StackingContext.cpp).
        bool subtreeRectsFromChildContexts{ false };
        // Set while computing a context's content-only extent (the lazy
        // visibleRect() path): the owner box must not force-contribute its
        // own frame rect there - the caller re-unites frameVisibleRect()
        // into the final rect separately, and ancestors composing this
        // content-only rect must see what a per-leaf walk from them would
        // have seen (which subjects the box to the collapsible filter).
        bool contentOnlyExtent{ false };
        // Scrolling: uniteRect() pads the result by the source's right/bottom
        // padding whenever the extent grows. A nested walk that only gathers
        // a subtree's extent for its caller to unite must not, or the
        // caller's unite would pad it a second time.
        bool extendBySourcePadding{ true };
        std::vector<std::tuple<LayoutRect, FrameBox*>>
            boundMaxExtentDueToOverflow;
        std::unordered_set<FrameBox*> visbleRectComputedBox;

        ComputeVisibleRectContext(ComputePurpose purpose,
                                  StackingContext* sourceStackingContext,
                                  SkMatrix& tranformMatrix, LayoutRect& result);
        ComputeVisibleRectContext(ComputePurpose purpose,
                                  FrameBox* sourceFrameBox,
                                  SkMatrix& tranformMatrix, LayoutRect& result)
            : purpose(purpose)
            , ignoreTransformOnce(purpose >= GraphicsBufferBySelf ? true
                                                                  : false)
            , isVisibleRectCollapsible(purpose >= GraphicsBufferBySelf)
            , sourceStackingContext(nullptr)
            , sourceFrameBox(sourceFrameBox)
            , tranformMatrix(tranformMatrix)
            , result(result)
        {
        }

        void uniteRect(const LayoutRect& r);
        // For a rect that is an allowance rather than geometry: unites it
        // rounded out to whole pixels of the space `result` is in. Rounding
        // it before the mapping would not do, since any fractional offset on
        // the way (padding, text-indent) makes it fractional again.
        void uniteRectRoundedOut(const LayoutRect& r);

    private:
        void uniteMappedRect(LayoutRect tmp);
    };

    struct ComputeVisibleRectContextFragment {
        ComputeVisibleRectContext& ctx;
        FrameBox* fragmentBox;
        SkMatrix transformMatrixBefore;
        bool shouldStopComputingBecauseMatrixInvalidFromHere;
        bool overflowWasApplyed;
        ComputeVisibleRectContextFragment(ComputeVisibleRectContext& ctx,
                                          FrameBox* fragmentBox);
        ~ComputeVisibleRectContextFragment();
    };

    virtual void computeVisibleRect(ComputeVisibleRectContext& ctx)
    {
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }

    virtual bool isAlwaysInvisible()
    {
        return false;
    }

    // Whether this frame or anything below it would put pixels on screen.
    // False for a subtree that is entirely visibility:hidden (visibility is
    // overridable down the tree, so the whole subtree must be checked).
    // Callers querying many frames in one pass should share a cache: the
    // memoized recursion makes the total cost linear in the tree size
    // instead of quadratic. Entries are only valid within a single pass
    // (frames may be rebuilt between passes).
    bool subtreePaintsSomething(
        std::unordered_map<Frame*, bool>* cache = nullptr);

    void propagateMarkNeedsLayout(
        Optional<ComputedStyle*> newStyle = NullOption);
    // Marks the visibleRect of the stacking context this frame paints into
    // (and its ancestors) dirty for the next stacking-context properties
    // pass. Call from every mutation that requests that pass.
    void markAncestorStackingContextVisibleRectDirty();
    void markStackingContextScreenExtentDirty();
    // Drops the cached scroll extent of this box and every FrameBox above it
    // (FrameBox::invalidateScrollExtentOfContent): for a change that moves
    // content without a layout, such as a transform.
    void invalidateAncestorsScrollExtentOfContent();
    // Also raises childNeedsLayout on every FrameBlockBox above (see
    // childNeedsLayout below): a frame that needs layout must never sit under
    // a block the clean-subtree skip takes for clean, and this is the one
    // place that can guarantee it for every caller.
    void markNeedsLayout()
    {
        m_flags.m_needsLayout = true;
        markAncestorsChildNeedsLayout();
    }
    void clearNeedsLayout(LayoutContext& ctx)
    {
        if (ctx.inComputingBasisSize()) {
            return;
        }
        m_flags.m_needsLayout = false;
    }

    // A clean FrameBlockBox whose subtree holds no frame needing layout can
    // skip the quick-layout walk of that subtree. The bit is set on this
    // frame and every FrameBlockBox ancestor whenever a frame is marked for
    // layout (markNeedsLayout), and cleared when the block's subtree has
    // been laid out (fully or quickly) in a pass. The upward walk never
    // stops early: non-block frames don't carry the bit, so an ancestor's
    // set bit says nothing about the frames above it.
    bool childNeedsLayout() const
    {
        return m_flags.m_childNeedsLayout;
    }
    void clearChildNeedsLayout(LayoutContext& ctx)
    {
        if (ctx.inComputingBasisSize()) {
            return;
        }
        m_flags.m_childNeedsLayout = false;
    }
    void markAncestorsChildNeedsLayout();

    // For measurement protocols (flex basis, grid track sizing) that
    // force-mark a clean frame to lay it out: restores the flag afterwards so
    // the measurement leaves the dirty state as it found it. Inside a basis
    // computation clearNeedsLayout() is suppressed, which would otherwise
    // leave every measured-but-clean frame permanently dirty and defeat all
    // clean-subtree reuse on later passes. Real damage still wins: it marks
    // this frame again through propagateMarkNeedsLayout().
    void clearNeedsLayoutIgnoringBasisComputation()
    {
        m_flags.m_needsLayout = false;
    }

    bool needsLayout() const
    {
        return m_flags.m_needsLayout;
    }

    bool needsPainting() const
    {
        return m_flags.m_needsPainting;
    }

    void markNeedsPainting()
    {
        m_flags.m_needsPainting = true;
    }

    void clearNeedsPainting()
    {
        m_flags.m_needsPainting = false;
    }

    virtual bool shouldLayout(LayoutContext& ctx,
                              LayoutWantToResolve resolveWhat,
                              FrameBox* containingBox);

    void markContentWidthDamaged()
    {
        m_flags.m_contentWidthDamaged = true;
    }

    void clearContentWidthDamaged()
    {
        m_flags.m_contentWidthDamaged = false;
    }

    bool contentWidthDamaged() const
    {
        return m_flags.m_contentWidthDamaged;
    }

    void markPaddingWidthDamaged()
    {
        m_flags.m_paddingWidthDamaged = true;
    }

    void clearPaddingWidthDamaged()
    {
        m_flags.m_paddingWidthDamaged = false;
    }

    bool paddingWidthDamaged() const
    {
        return m_flags.m_paddingWidthDamaged;
    }

    void markContentHeightDamaged()
    {
        m_flags.m_contentHeightDamaged = true;
    }

    void clearContentHeightDamaged()
    {
        m_flags.m_contentHeightDamaged = false;
    }

    bool contentHeightDamaged() const
    {
        return m_flags.m_contentHeightDamaged;
    }

    void markPaddingHeightDamaged()
    {
        m_flags.m_paddingHeightDamaged = true;
    }

    void clearPaddingHeightDamaged()
    {
        m_flags.m_paddingHeightDamaged = false;
    }

    bool paddingHeightDamaged() const
    {
        return m_flags.m_paddingHeightDamaged;
    }

    virtual Frame* hitTest(LayoutUnit x, LayoutUnit y, HitTestStage stage)
    {
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }

    bool isAncestorOf(Frame* f)
    {
        while (f) {
            if (f == this) {
                return true;
            }
            f = f->layoutParent();
        }
        return false;
    }

    bool needToEstablishKindsOfFormattingContext()
    {
        if (needToEstablishBlockFormattingContext()) {
            return true;
        }
        ComputedStyle* cs = style();
        if (cs) {
            return cs->display() == DisplayValue::BoxDisplayValue ||
                   cs->display() == DisplayValue::FlexDisplayValue ||
                   cs->display() == DisplayValue::GridDisplayValue;
        }
        return false;
    }

    bool needToEstablishBlockFormattingContext() const
    {
        return m_flags.m_needToEstablishBlockFormattingContext;
    }

    virtual bool needToEstablishStackingContext()
    {
        return m_flags.m_needToEstablishStackingContext;
    }

    bool isPositioned();

    // Relative and sticky boxes: laid out in flow, then shifted by an offset
    // that layout applies and backs out alike.
    bool isInFlowPositioned();

    bool isSpecifiedZIndex();

    bool isNormalFlow()
    {
        ComputedStyle* style = Frame::style();
        if (!style) {
            return true;
        }

        PositionValue position = style->position();
        bool isAbsolutePositioned =
            (position == PositionValue::AbsolutePositionValue ||
             position == PositionValue::FixedPositionValue);
        bool isFloating = (style->floating() != FloatValue::NoneFloatValue);

        bool normalFlow = !isAbsolutePositioned;
        normalFlow &= !isFloating;
        return normalFlow;
    }

    bool isRootElement() const;

    bool isLeftMBPCleared() const
    {
        return m_flags.m_isLeftMBPCleared;
    }

    bool isRightMBPCleared() const
    {
        return m_flags.m_isRightMBPCleared;
    }

    void setLeftMBPCleared(bool b)
    {
        m_flags.m_isLeftMBPCleared = b;
    }

    void setRightMBPCleared(bool b)
    {
        m_flags.m_isRightMBPCleared = b;
    }

    bool needsGraphicsBuffer() const
    {
        return m_flags.m_needsGraphicsBuffer;
    }

    bool isAbsolutePositioned();

    bool isFloating();

    // `float` and `clear` with the flow-relative values resolved to a
    // physical side.
    FloatValue usedFloating();
    ClearValue usedClear();

    void markFlexItem();

    void markGridItem();

    bool isFlexItem() const
    {
        return m_flags.m_isFlexItem;
    }

    bool isGridItem() const
    {
        return m_flags.m_isGridItem;
    }

    bool isAnonymous() const
    {
        return m_flags.m_isAnonymous;
    }

    bool isRunningOpacityAnimation();
    bool isRunningTransformAnimation();
    void markRunningOpacityAnimation();
    void markRunningTransformAnimation();
    void clearRunningOpacityAnimation();
    void clearRunningTransformAnimation();

    bool isBlockLevel(bool originally = false)
    {
        DisplayValue display;
        if (originally) {
            display = style()->originalDisplay();
        } else {
            display = style()->display();
        }

        return (display == DisplayValue::BlockDisplayValue) ||
               (display == DisplayValue::FlowRootDisplayValue) ||
               (display == DisplayValue::ListItemDisplayValue) ||
               (display == DisplayValue::TableDisplayValue) ||
               (display == DisplayValue::TableCaptionDisplayValue) ||
               (display == DisplayValue::TableRowDisplayValue) ||
               (display == DisplayValue::TableRowGroupDisplayValue) ||
               (display == DisplayValue::TableCellDisplayValue) ||
               (display == DisplayValue::TableColumnDisplayValue) ||
               (display == DisplayValue::TableColumnGroupDisplayValue) ||
               (display == DisplayValue::TableFooterGroupDisplayValue) ||
               (display == DisplayValue::TableHeaderGroupDisplayValue) ||
               (display == DisplayValue::BoxDisplayValue) ||
               (display == DisplayValue::FlexDisplayValue) ||
               (display == DisplayValue::GridDisplayValue);
    }

    bool isInlineLevel()
    {
        DisplayValue display = style()->display();

        return (display == DisplayValue::InlineDisplayValue) ||
               (display == DisplayValue::InlineListItemDisplayValue) ||
               (display == DisplayValue::InlineBlockDisplayValue) ||
               (display == DisplayValue::InlineTableDisplayValue) ||
               (display == DisplayValue::InlineBoxDisplayValue) ||
               (display == DisplayValue::InlineFlexDisplayValue) ||
               (display == DisplayValue::InlineGridDisplayValue);
    }

    bool isAtomicInlineLevel()
    {
        if (!isInlineLevel()) {
            return false;
        }

        return !isInlineBox() && !isFrameInline() && !isFrameText();
    }

    bool canBeContainingBlockOfAbsolutePositionedBox(Frame* child)
    {
        STARFISH_ASSERT(child->isAbsolutePositioned());

        if (isFrameDocument()) {
            return true;
        }

        if (!style()) {
            return false;
        }

        if (child->style()->position() != FixedPositionValue &&
            isPositioned()) {
            return true;
        }
        return isContainingBlockOfFixedPositionedBox();
    }

    // Whether this box holds position: fixed descendants, and with them
    // absolutely positioned ones, without being positioned itself.
    bool isContainingBlockOfFixedPositionedBox()
    {
        if (!style()) {
            return false;
        }

        if (style()->hasTransforms(this)) {
            return true;
        }

        // will-change: transform creates a containing block for
        // position: fixed (and absolute) descendants, matching the behavior
        // of an actual transform. transform does not apply to non-
        // transformable elements (inline, inline-non-replaced), so
        // will-change: transform must not promote them either.
        if (!isTransformable()) {
            return false;
        }
        WillChangeData* wc = style()->willChange();
        return wc && wc->transform();
    }

    bool canHaveFirstLineOrFirstLetterStyle()
    {
        if (isFrameBlockBox()) {
            if (isFrameTableBox() || isFrameTableRowBox() ||
                isFrameTableSectionBox() || isFrameTableColBox() ||
                isFrameFlexibleBox() || isFrameGridBox()) {
                return false;
            }
            return true;
        }
        return false;
    }

    bool shouldResetTextDecoration()
    {
        return !isNormalFlow() ||
               (style()->display() == DisplayValue::InlineBlockDisplayValue) ||
               (style()->display() == DisplayValue::InlineTableDisplayValue);
    }

    Element* offsetParent();
    LayoutUnit offsetLeft()
    {
        return adjustedPositionRelativeToOffsetParent().x();
    }

    LayoutUnit offsetTop()
    {
        return adjustedPositionRelativeToOffsetParent().y();
    }

    LayoutUnit lineHeight();

    // CSS2 §17.6.2: a table in the collapsing border model has no padding.
    bool isPaddingIgnored()
    {
        return isFrameTableBox() &&
               style()->borderCollapse() ==
                   BorderCollapseValue::CollapseBorderCollapseValue;
    }

    bool shouldWrapLines()
    {
        // When true, break lines as necessary to fill line boxes
        return style()->whiteSpace() & WhiteSpaceValue::PreLineWhiteSpaceValue;
    }

    bool shouldPreserveWhiteSpaces()
    {
        // When true, preserve sequences of white space (Anti-collapsing)
        return style()->whiteSpace() & WhiteSpaceValue::PreWhiteSpaceValue;
    }

    bool shouldIgnoreNewlineChar()
    {
        // When true, newline characters are handled as other whitespace
        return style()->whiteSpace() & WhiteSpaceValue::NoWrapWhiteSpaceValue;
    }

    ComputedStyle* style(Frame* parent, ComputedStyle* parentStyle,
                         bool isFirstLine)
    {
        if (isFirstLine) {
            if (ComputedStyle* style = firstLineStyle(parent, parentStyle)) {
                return style;
            }
        }
        return Frame::style();
    }

    Document* document();
    LayoutLocation adjustedPositionRelativeToOffsetParent();

    FrameBox* findNearestAssociateBox();

    bool hasFrameBorderRadius();
    BorderRadiusData frameBorderRadius();

    bool didSpiltFrameInline()
    {
        return m_flags.m_isCollapsedOrDidSpiltFrameInline;
    }

    void markDidSpiltFrameInline()
    {
        m_flags.m_isCollapsedOrDidSpiltFrameInline = true;
    }

protected:
    Frame(Node* node, ComputedStyle* s);

    static inline void fillGCDescriptor(GC_word* obj_bitmap)
    {
        GC_set_bit(obj_bitmap, GC_WORD_OFFSET(Frame, m_node));
    }

    virtual bool hasFrameTreeItemModel() const
    {
        return false;
    }

    virtual FrameTreeItemModel* frameTreeItemModel()
    {
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }

    const FrameTreeItemModel* frameTreeItemModel() const
    {
        return const_cast<Frame*>(this)->frameTreeItemModel();
    }

    struct FrameFlags {
        bool m_needsLayout : 1;
        bool m_needsPainting : 1;
        bool m_isAnonymous : 1;

        // https://www.w3.org/TR/CSS21/visuren.html#block-formatting
        // Floats, absolutely positioned elements, block containers (such as
        // inline-blocks, table-cells, and table-captions) that are not block
        // boxes, and block boxes with 'overflow' other than 'visible' (except
        // when that value has been propagated to the viewport) establish new
        // block formatting contexts for their contents.
        bool m_needToEstablishBlockFormattingContext : 1;
        bool m_needsGraphicsBuffer : 1;

        // https://www.w3.org/TR/CSS21/visuren.html#propdef-z-index
        // Other stacking contexts are generated by any positioned element
        // (including relatively positioned elements) having a computed value of
        // 'z-index' other than 'auto'. Stacking contexts are not necessarily
        // related to containing blocks. In future levels of CSS, other
        // properties may introduce stacking contexts, for example 'opacity'
        // [CSS3COLOR].
        bool m_needToEstablishStackingContext : 1;

        bool m_isLeftMBPCleared : 1;
        bool m_isRightMBPCleared : 1;

        bool m_isFlexItem : 1;
        bool m_isGridItem : 1;
        bool m_isFrameText : 1;

        bool m_seenNormalFlowBlockChild : 1;
        bool m_seenNonPositionedFloats : 1;
        bool m_seenReplacedBlock : 1;
        bool m_seenNormalFlowInline : 1;
        bool m_shouldApplyOverflow : 1;

        // special flag for FrameBlockBox
        bool m_heightComputed : 1;
        bool m_hasBiggerContentThanFrameWidth : 1;
        bool m_hasBiggerContentThanFrameHeight : 1;
        bool m_needsToComputeScrollVisbleRect : 1;
        // Shared bit (FrameFlags is full):
        // - InlineBox: this box carries ::first-line style.
        // - FrameBlockBox: a positioned descendant is anchored to a
        //   containing block above this box, so its subtree can't be skipped
        //   by the clean-subtree layout skip (see canSkipCleanSubtreeLayout).
        bool m_isFirstLineOrHasPositionedDescendantAnchoredAbove : 1;
        // special flag for InlineTextBox
        CharDirection m_direction : 2;
        // special flag for InlineNonReplacedBox & for others
        // we can share two flags because
        // 1. InlineNonReplacedBox never split FrameInline
        // 2. isCollapsed is readed in only inline-layout
        // 2. didSpiltFrameInline is readed in only FrameTreeBuilder
        bool m_isCollapsedOrDidSpiltFrameInline : 1;
        bool m_seenNormalFlowInlineBox : 1;
        bool m_seenNormalFlowInlineBlockBox : 1;
        bool m_seenNormalFlowInlineReplaced : 1;

        bool m_contentWidthDamaged : 1;
        bool m_paddingWidthDamaged : 1;
        bool m_contentHeightDamaged : 1;
        bool m_paddingHeightDamaged : 1;

        // Some frame in this subtree (self included) was marked for layout
        // since this frame last completed a layout pass. Maintained on
        // FrameBlockBox only (markAncestorsChildNeedsLayout).
        bool m_childNeedsLayout : 1;
    } m_flags;

#if !defined(COMPILER_MSVC)
    STARFISH_COMPILE_ASSERT(sizeof(FrameFlags) <= sizeof(uint32_t),
                            "keep FrameFlags small");
#endif
    union {
        Node* m_node;
        ComputedStyle* m_styleWhenNodeIsAnonymous;
    };
};
} // namespace Starfish

#endif
