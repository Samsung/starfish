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

#ifndef __StarfishFrameFlexibleBox__
#define __StarfishFrameFlexibleBox__

#include "core/layout/FrameBlockBox.h"

namespace Starfish {

class ComputedStyle;
class FrameBox;
class FrameFlexibleBox;
class LineBox;

struct FlexLine {
    std::vector<FrameBox*> m_flexItems;
    LayoutUnit m_lineWidth;
    LayoutUnit m_lineHeight;
    LayoutUnit m_maxAscender;
    LayoutUnit m_sumOfMainGapInComputeMainSize;
    FlexLine()
        : m_lineWidth(0)
        , m_lineHeight(0)
        , m_maxAscender(0)
        , m_sumOfMainGapInComputeMainSize(0)
    {
    }
};

class FlexFormattingContext {
public:
    FlexFormattingContext(
        LayoutContext& ctx, FrameFlexibleBox* container,
        LayoutUnit availableWidth,
        bool shouldRespectPercentageWidthOnComputingBasisSize = true);

    void computeAvailableSpace(LayoutUnit availableWidth);

    LayoutUnit basisSize(FrameBox* flexItem);
    LayoutUnit automaticMinimumMainSize(FrameBox* flexItem);
    bool isStretchedAlongCrossAxis(FrameBox* flexItem);
    void clearBasisSizeFromCache(FrameBox* flexItem);
    LayoutUnit sumOfUsedupMainSize(std::vector<FrameBox*>& flexItems,
                                   std::vector<bool> isFrozens);
    void computeMainSize();
    bool isMainSizeFlexible(FrameBox* flexItem, bool usingGrowFactor);
    void applyFlexFactor();
    void resolveMainMargin();
    void applyJustifyContent();
    void layoutMain();

    void computeCrossSize();
    void resolveCrossMargin();
    void applyAlignSelf();
    void applyAlignContent();
    void layoutCross();

    void addNewLine()
    {
        m_currentLineIdx++;
        m_flexLines.emplace_back(FlexLine());
    }

    bool isMainAxisInInlineAxis() const
    {
        return m_isMainAxisInInlineAxis;
    }

    bool isLtrDirection() const
    {
        return m_isLtrDirection;
    }

    bool isSingleLine() const
    {
        return m_isSingleLine;
    }

    static bool doesParticipateInFlexFormattingContext(Frame* flexItem);
    Optional<LayoutUnit> firstLineBoxYPosition(FrameBox* flexItem) const;
    void layoutFlexItem(FrameBox* flexItem,
                        Frame::LayoutWantToResolve resolveWhat,
                        Optional<LayoutUnit> crossSize = nullptr,
                        bool allowMemoSkip = true);

private:
    LayoutContext& m_layoutContext;
    FrameFlexibleBox* m_container;
    bool m_isMainAxisInInlineAxis;
    bool m_isLtrDirection;
    bool m_isTtbDirection;
    bool m_isSingleLine;
    bool m_shouldRespectPercentageWidthOnComputingBasisSize;
    LayoutUnit m_availableMainSize;
    LayoutUnit m_availableCrossSize;
    size_t m_currentLineIdx;
    LayoutUnit m_mainGap;
    LayoutUnit m_crossGap;

    std::vector<FlexLine> m_flexLines;
    std::unordered_map<FrameBox*, LayoutUnit> m_firstLineBoxYPositions;
};

class FrameFlexibleBox final : public FrameBlockBox {
public:
    FrameFlexibleBox(Node* node, ComputedStyle* style);

    virtual const char* name() override
    {
        return "FrameFlexibleBox";
    }

    virtual bool isFrameFlexibleBox() override
    {
        return true;
    }

    virtual bool hasBlockFlow() override
    {
        return true;
    }

    virtual bool shouldLayout(LayoutContext& ctx,
                              LayoutWantToResolve resolveWhat,
                              FrameBox* containingBox) override;

    // <basisSize, seenPercentageWidth>. `laidOutContentHeight` is set when the
    // base size was measured by laying the item out at its content height in
    // a column container (so its contentHeight() is that measurement).
    std::pair<LayoutUnit, bool> basisSize(
        LayoutContext& ctx, LayoutUnit availableMainSize,
        LayoutUnit availableCrossSize, FrameBox* flexItem,
        bool shouldRespectPercentageWidthOnComputingBasisSize,
        bool* laidOutContentHeight = nullptr);
    bool isMainAxisInInlineAxis();
    bool isSingleLine();
    bool isLtrDirection();
    bool isTtbDirection();
    bool isColumnDirection();

    uint32_t lineClamp();
    bool shouldApplyLineClamp(FrameBox* flexItem);

    std::vector<FrameBox*> orderedFlexItems();
    FrameBox* firstBaselineItem(LayoutContext& ctx);

    virtual void computePreferredWidth(PreferredWidthContext& ctx) override;
    void layoutFlex(LayoutContext& ctx);

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

protected:
    bool isStandardMode();

    static inline void fillGCDescriptor(GC_word* desc)
    {
        FrameBlockBox::fillGCDescriptor(desc);
    }
};
} // namespace Starfish
#endif
