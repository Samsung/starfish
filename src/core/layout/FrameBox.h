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

#ifndef __StarfishFrameBox__
#define __StarfishFrameBox__

#include "core/layout/Frame.h"

namespace Starfish {

class Canvas;
class CanvasSurface;
class Compositor;
class LineBox;
class HTMLElement;

struct HorizontalInfoForAbsoluteBlockBox {
    LayoutUnit m_contentWidth;
    LayoutUnit m_absX;
    LayoutUnit m_left;
    LayoutUnit m_right;

    HorizontalInfoForAbsoluteBlockBox(LayoutUnit contentWidth, LayoutUnit absX,
                                      LayoutUnit left, LayoutUnit right)
        : m_contentWidth(contentWidth)
        , m_absX(absX)
        , m_left(left)
        , m_right(right)
    {
    }
};

struct VerticalInfoForAbsoluteBlockBox {
    LayoutUnit m_contentHeight;
    LayoutUnit m_absY;
    LayoutUnit m_top;
    LayoutUnit m_bottom;

    VerticalInfoForAbsoluteBlockBox(LayoutUnit contentHeight, LayoutUnit absY,
                                    LayoutUnit top, LayoutUnit bottom)
        : m_contentHeight(contentHeight)
        , m_absY(absY)
        , m_top(top)
        , m_bottom(bottom)
    {
    }
};

#define FRAMEBOX_RAREDATA_TAG 0x3
// Cross-layout-pass memo of a flex item's measurement results. The flex
// algorithm sizes an item by laying out its whole subtree (flex base size,
// automatic minimum size); with nested flex containers those measurements
// recurse at every level. When the item's subtree is not dirty
// (!needsLayout()) and the measurement inputs match, the previous pass's
// result is still valid, so the subtree layout can be skipped entirely.
// Plain data (LayoutUnit is fixed-point int) -- no GC pointers.
struct FlexItemMeasureMemo : public gc {
    // The flex algorithm measures one item under several distinct available
    // sizes within a single pass (e.g. fit-content probe vs. final cross
    // size), so keep a few entries per kind, round-robin replaced.
    static const size_t kEntryCount = 4;

    struct BasisEntry {
        LayoutUnit m_availMain;
        LayoutUnit m_availCross;
        LayoutUnit m_value;
        // The item's content height as the measurement left it, when the
        // measurement laid the item out at its content height. Reusing the
        // entry skips that layout, so the caller restores this instead: the
        // automatic-minimum floor applied to the base size afterwards
        // (FrameBox::heightAfterApplyingMinMaxHeights()) caps itself by
        // contentHeight(), which otherwise still holds whatever the previous
        // pass ended with, e.g. the size the item was grown to.
        LayoutUnit m_contentHeight;
        bool m_hasContentHeight : 1;
        bool m_seenPercent : 1;
        bool m_respectPercentWidth : 1;
        bool m_valid : 1;
    };

    struct AutoMinEntry {
        LayoutUnit m_availCross;
        LayoutUnit m_value;
        bool m_respectPercentWidth : 1;
        bool m_valid : 1;
    };

    // Results of a final (non-measurement) subtree layout of the item at a
    // fixed main size, slot 0 for cross-size auto, slot 1 for a stretched
    // (fixed) cross size. When the item is clean and the inputs match, the
    // subtree geometry from that layout is still valid.
    struct FinalEntry {
        LayoutUnit m_mainSize;             // border-box main size fixed
        LayoutUnit m_crossFixed;           // fixed cross size (slot 1)
        LayoutUnit m_containingBlockWidth; // percent/auto resolution base
        // Container's available cross size when the layout ran. In a row
        // container the item's own (non-fixed) height and its descendants'
        // percentage heights resolve against it, and it flips between
        // indefinite (hypothetical pass) and definite (stretched pass) with
        // every other key field unchanged.
        LayoutUnit m_containerAvailCross;
        LayoutUnit m_resultWidth;
        LayoutUnit m_resultHeight;
        unsigned char m_resolveMask;
        bool m_valid : 1;
    };

    // Preferred (max-content) width of a grid container. Computing it runs a
    // full grid track sizing that lays out and dirties every grid item (see
    // FrameGridBox::computePreferredWidth()), so reusing it for a clean grid
    // also keeps the whole subtree clean.
    struct GridPreferredWidthEntry {
        LayoutUnit m_availableWidth;
        LayoutUnit m_value;
        bool m_valid : 1;
    };

    // Result of LayoutContext::lookupFirstLineOrDefiniteHeight() for the
    // item: a full-subtree scan used to floor a column flex item's automatic
    // minimum height. Valid while the item is clean and its width is
    // unchanged; any real subtree layout invalidates it (layoutFlexItem
    // clears it after a full run, real damage clears the whole memo).
    struct FirstLineEntry {
        LayoutUnit m_width;
        LayoutUnit m_value;
        bool m_hasValue : 1;
        bool m_valid : 1;
    };

    BasisEntry m_basis[kEntryCount];
    AutoMinEntry m_autoMin[kEntryCount];
    FinalEntry m_final[2];
    GridPreferredWidthEntry m_gridPreferredWidth[2];
    FirstLineEntry m_firstLine;
    unsigned char m_basisNext;
    unsigned char m_autoMinNext;
    unsigned char m_gridPwNext;

    FlexItemMeasureMemo()
    {
        clear();
    }

    void clear()
    {
        for (size_t i = 0; i < kEntryCount; i++) {
            m_basis[i].m_valid = false;
            m_autoMin[i].m_valid = false;
        }
        m_final[0].m_valid = false;
        m_final[1].m_valid = false;
        m_gridPreferredWidth[0].m_valid = false;
        m_gridPreferredWidth[1].m_valid = false;
        m_firstLine.m_valid = false;
        m_basisNext = 0;
        m_autoMinNext = 0;
        m_gridPwNext = 0;
    }

    GridPreferredWidthEntry* findGridPreferredWidth(LayoutUnit availableWidth)
    {
        for (size_t i = 0; i < 2; i++) {
            GridPreferredWidthEntry& e = m_gridPreferredWidth[i];
            if (e.m_valid && e.m_availableWidth == availableWidth) {
                return &e;
            }
        }
        return nullptr;
    }

    void storeGridPreferredWidth(LayoutUnit availableWidth, LayoutUnit value)
    {
        GridPreferredWidthEntry* e = findGridPreferredWidth(availableWidth);
        if (!e) {
            e = &m_gridPreferredWidth[m_gridPwNext];
            m_gridPwNext = (m_gridPwNext + 1) % 2;
        }
        e->m_availableWidth = availableWidth;
        e->m_value = value;
        e->m_valid = true;
    }

    BasisEntry* findBasis(LayoutUnit availMain, LayoutUnit availCross,
                          bool respectPercentWidth)
    {
        for (size_t i = 0; i < kEntryCount; i++) {
            BasisEntry& e = m_basis[i];
            if (e.m_valid && e.m_availMain == availMain &&
                e.m_availCross == availCross &&
                e.m_respectPercentWidth == respectPercentWidth) {
                return &e;
            }
        }
        return nullptr;
    }

    void storeBasis(LayoutUnit availMain, LayoutUnit availCross,
                    bool respectPercentWidth, bool seenPercent,
                    LayoutUnit value, bool hasContentHeight,
                    LayoutUnit contentHeight)
    {
        BasisEntry* e = findBasis(availMain, availCross, respectPercentWidth);
        if (!e) {
            e = &m_basis[m_basisNext];
            m_basisNext = (m_basisNext + 1) % kEntryCount;
        }
        e->m_availMain = availMain;
        e->m_availCross = availCross;
        e->m_value = value;
        e->m_hasContentHeight = hasContentHeight;
        e->m_contentHeight = contentHeight;
        e->m_seenPercent = seenPercent;
        e->m_respectPercentWidth = respectPercentWidth;
        e->m_valid = true;
    }

    AutoMinEntry* findAutoMin(LayoutUnit availCross, bool respectPercentWidth)
    {
        for (size_t i = 0; i < kEntryCount; i++) {
            AutoMinEntry& e = m_autoMin[i];
            if (e.m_valid && e.m_availCross == availCross &&
                e.m_respectPercentWidth == respectPercentWidth) {
                return &e;
            }
        }
        return nullptr;
    }

    void storeAutoMin(LayoutUnit availCross, bool respectPercentWidth,
                      LayoutUnit value)
    {
        AutoMinEntry* e = findAutoMin(availCross, respectPercentWidth);
        if (!e) {
            e = &m_autoMin[m_autoMinNext];
            m_autoMinNext = (m_autoMinNext + 1) % kEntryCount;
        }
        e->m_availCross = availCross;
        e->m_value = value;
        e->m_respectPercentWidth = respectPercentWidth;
        e->m_valid = true;
    }

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;
};

struct FrameBoxRareData : public gc {
    size_t m_frameBoxRareDataTag;
    Frame* m_layoutParent;
    LayoutBoxSurroundData m_padding, m_border, m_margin;
    StackingContext* m_stackingContext;
    FlexItemMeasureMemo* m_flexItemMeasureMemo;
    // The scrolling extent of this box's content (descendants, not the box
    // itself) in the box's own coordinate space, as the scroll-rect walk
    // last computed it. Valid until the box is laid out again; see
    // FrameBlockBox::computeVisibleRect().
    LayoutRect m_scrollExtentOfContent;
    bool m_scrollExtentOfContentValid;

    FrameBoxRareData(Frame* layoutParent)
        : m_frameBoxRareDataTag(FRAMEBOX_RAREDATA_TAG)
        , m_layoutParent(layoutParent)
        , m_stackingContext(nullptr)
        , m_flexItemMeasureMemo(nullptr)
        , m_scrollExtentOfContentValid(false)
    {
    }

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

protected:
    static inline void fillGCDescriptor(GC_word* desc)
    {
        GC_set_bit(desc, GC_WORD_OFFSET(FrameBoxRareData, m_layoutParent));
        GC_set_bit(desc, GC_WORD_OFFSET(FrameBoxRareData, m_stackingContext));
        GC_set_bit(desc,
                   GC_WORD_OFFSET(FrameBoxRareData, m_flexItemMeasureMemo));
    }
};

enum PaintingInlineStage {
    PaintingInlineBox,
    PaintingAtomicInlineBoxButInlineReplaced,
    PaintingInlineReplaced,
    PaintingInlineStageEnd
};

LayoutRect computeBoxExtent(LayoutRect rt, const SkMatrix& m);
// The extent |box| limits its content to, for |bound| in its coordinates
// mapped by |m|. css-overflow-3 #overflow-properties: nothing is clipped
// along a visible axis of overflow: clip, so that axis is unbounded, which a
// size of LayoutUnit::max() marks.
LayoutRect computeOverflowBoundExtent(FrameBox* box, const LayoutRect& bound,
                                      const SkMatrix& m);
// |rect| limited to such an extent along its bounded axes.
LayoutRect limitToOverflowBound(const LayoutRect& rect, LayoutRect bound);

class FrameBox : public Frame {
    friend struct MBPRestorer;
    friend struct MinMaxWidthHeightRestorer;

public:
    FrameBox(Node* node, ComputedStyle* style)
        : Frame(node, style)
        , m_layoutParent(nullptr)
        , m_frameRect(0, 0, 0, 0)
    {
    }

    virtual bool isFrameBox() const
    {
        return true;
    }

#ifdef STARFISH_ENABLE_TEST
    virtual void dump(int depth)
    {
        Frame::dump(depth);
        printf(" LYTP[%p] ", layoutParent());
        printf("Box[%g,%g,%g,%g] ", x().toFloat(), y().toFloat(),
               width().toFloat(), height().toFloat());
        printf("PDD[%g,%g,%g,%g] ", paddingTop().toFloat(),
               paddingRight().toFloat(), paddingBottom().toFloat(),
               paddingLeft().toFloat());
        printf("BDR[%g,%g,%g,%g] ", borderTop().toFloat(),
               borderRight().toFloat(), borderBottom().toFloat(),
               borderLeft().toFloat());
        printf("MGN[%g,%g,%g,%g]", marginTop().toFloat(),
               marginRight().toFloat(), marginBottom().toFloat(),
               marginLeft().toFloat());
    }
#endif

    StackingContext* stackingContext()
    {
        if (hasRareData())
            return frameBoxRareData()->m_stackingContext;
        return nullptr;
    }

    const LayoutRect& frameRect()
    {
        return m_frameRect;
    }

    void setFrameRect(const LayoutRect& r)
    {
        m_frameRect = r;
    }

    // FrameRect including outline, box-shadow
    LayoutRect frameVisibleRect();

    // Whether overflow is clip in either axis; the other axis is then clip
    // or visible (see Node::appliedOverflow()).
    bool hasClipOverflowAxis()
    {
        auto ao = appliedOverflow();
        return ao.first == ClipOverflow || ao.second == ClipOverflow;
    }
    // Whether nothing is painted past the box by its overflow clip, which
    // a visible axis or a positive overflow-clip-margin allows.
    bool overflowClipIsWithinBox();
    // The rect content is clipped to when shouldApplyOverflow(), in box
    // coordinates: the padding box, or for overflow:clip the overflow clip
    // edge (css-overflow-3 #overflow-clip-margin). A visible axis is not
    // clipped: its span here is the box's own and must not be used.
    LayoutRect overflowClipEdgeRect();
    // Whether the point (box coordinates) is inside the overflow clip.
    bool overflowClipEdgeContains(LayoutUnit x, LayoutUnit y);
    // The rect to clip to on a canvas or compositor whose matrix is |ctm|.
    Unit::Rect overflowClipRect(const SkMatrix& ctm);
    // Whether the border-radius curves shape that clip: only when it is the
    // padding box in both axes.
    bool overflowClipFollowsBorderRadius();
    // Clips to overflowClipEdgeRect() and its border-radius curves.
    void applyOverflowClip(Canvas* canvas);
    // Whether the overflow clip hides the point (box coordinates) from the
    // hit test of this box's content.
    bool overflowClipExcludes(LayoutUnit x, LayoutUnit y)
    {
        if (!shouldApplyOverflow()) {
            return false;
        }
        if (hasClipOverflowAxis()) {
            return !overflowClipEdgeContains(x, y);
        }
        return FrameBox::hitTest(x, y, HitTestStageEnd) == nullptr;
    }
    LayoutRect frameVisibleOutlineRect(OutlineData* outline);
    LayoutRect frameVisibleShadowsRect(ShadowDataList* boxShadow);
    LayoutRect frameVisibleFilterRect(FilterFunctions* filter);

    LayoutRect frameScrollingRect();

    LayoutUnit x() const
    {
        return m_frameRect.x();
    }

    LayoutUnit y() const
    {
        return m_frameRect.y();
    }

    LayoutUnit width() const
    {
        return m_frameRect.width();
    }

    LayoutUnit height() const
    {
        return m_frameRect.height();
    }

    void setX(LayoutUnit x)
    {
        m_frameRect.setX(x);
    }

    void setY(LayoutUnit y)
    {
        m_frameRect.setY(y);
    }

    void moveX(LayoutUnit t)
    {
        setX(x() + t);
    }

    void moveY(LayoutUnit t)
    {
        setY(y() + t);
    }

    void setWidth(LayoutUnit width)
    {
        m_frameRect.setWidth(width);
    }

    void setHeight(LayoutUnit height)
    {
        m_frameRect.setHeight(height);
    }

    LayoutUnit widthAfterApplyingMinMaxWidths(
        LayoutContext& ctx, LayoutUnit width, LayoutUnit parentWidth,
        bool underComputingPreferredWidth);

    // The content width a min-content, max-content or fit-content sizing
    // keyword resolves to.
    LayoutUnit intrinsicContentWidth(LayoutContext& ctx, Length keyword,
                                     LayoutUnit availableWidth);

    // autoHeight, the content height for height: auto, resolves the
    // content-based keywords.
    LayoutUnit heightAfterApplyingMinMaxHeights(
        LayoutContext& ctx, LayoutUnit height, LayoutUnit parentHeight,
        bool parentHasFixedValue,
        Optional<LayoutUnit> autoHeight = Optional<LayoutUnit>());

    void setContentWidthConsideringMinMaxWidths(LayoutContext& ctx,
                                                LayoutUnit width,
                                                LayoutUnit parentWidth)
    {
        setContentWidth(
            widthAfterApplyingMinMaxWidths(ctx, width, parentWidth, false));
    }

    void setContentHeightConsideringMinMaxHeights(
        LayoutContext& ctx, LayoutUnit height, LayoutUnit parentHeight,
        bool parentHasFixedValue = true,
        Optional<LayoutUnit> autoHeight = Optional<LayoutUnit>())
    {
        setContentHeight(heightAfterApplyingMinMaxHeights(
            ctx, height, parentHeight, parentHasFixedValue, autoHeight));
    }

    LayoutUnit contentWidthAfterApplyingBoxSizing(LayoutUnit width)
    {
        if (style()->boxSizing() == BoxSizingValue::BorderBoxBoxSizingValue) {
            return std::max(width - paddingWidth() - borderWidth(),
                            LayoutUnit(0));
        }

        return width;
    }

    LayoutUnit borderBoxWidthAfterApplyingBoxSizing(LayoutUnit width)
    {
        return contentWidthAfterApplyingBoxSizing(width) + paddingWidth() +
               borderWidth();
    }

    LayoutUnit contentHeightAfterApplyingBoxSizing(LayoutUnit height)
    {
        if (style()->boxSizing() == BoxSizingValue::BorderBoxBoxSizingValue) {
            return std::max(height - paddingHeight() - borderHeight(),
                            LayoutUnit(0));
        }

        return height;
    }

    // https://drafts.csswg.org/css-sizing-4/#aspect-ratio
    // The preferred aspect ratio (width / height) relates the sides of the
    // box that 'box-sizing' names, or of the content box when the value
    // has `auto`; these convert one content side into the other.
    bool aspectRatioUsesBorderBox()
    {
        return style()->boxSizing() ==
                   BoxSizingValue::BorderBoxBoxSizingValue &&
               !style()->aspectRatioWithAuto();
    }

    LayoutUnit contentHeightFromAspectRatio(double ratio,
                                            LayoutUnit contentWidth)
    {
        if (aspectRatioUsesBorderBox()) {
            LayoutUnit borderBoxWidth =
                contentWidth + paddingWidth() + borderWidth();
            return std::max(LayoutUnit(borderBoxWidth.toFloat() / ratio) -
                                paddingHeight() - borderHeight(),
                            LayoutUnit(0));
        }

        return LayoutUnit(contentWidth.toFloat() / ratio);
    }

    LayoutUnit contentWidthFromAspectRatio(double ratio,
                                           LayoutUnit contentHeight)
    {
        if (aspectRatioUsesBorderBox()) {
            LayoutUnit borderBoxHeight =
                contentHeight + paddingHeight() + borderHeight();
            return std::max(LayoutUnit(borderBoxHeight.toFloat() * ratio) -
                                paddingWidth() - borderWidth(),
                            LayoutUnit(0));
        }

        return LayoutUnit(contentHeight.toFloat() * ratio);
    }

    // The preferred aspect ratio this box sizes an auto side with, or 0.
    // It does not apply to inline boxes and internal table boxes.
    double preferredAspectRatio()
    {
        if (isAnonymous() || isFrameTableCellBox()) {
            return 0;
        }
        return style()->preferredAspectRatio();
    }

    // The content height known before the content is laid out: a definite
    // 'height', or both insets of an absolutely positioned box, with the
    // min and max heights applied. Nothing for an auto height.
    Optional<LayoutUnit> definiteContentHeight(LayoutContext& ctx,
                                               FrameBox* cb);
    // A flex item that takes the cross size of its single-line row container.
    bool isStretchedRowFlexItem();

    // css-sizing-4 5.2-5.3: what the preferred aspect ratio adds to a width
    // that is not a specified length. Definite min and max heights carry
    // over to the width, and a width taken from the height
    // (`widthIsFromRatio`) does not go below the min-content width unless
    // the box scrolls or has its own min-width.
    LayoutUnit widthAfterApplyingAspectRatioConstraints(
        LayoutContext& ctx, FrameBox* cb, double ratio, LayoutUnit width,
        LayoutUnit availableWidth, bool widthIsFromRatio);

    enum CopyFlag {
        PositionCopy = 1 << 0,
        WidthAndHeightCopy = 1 << 1,
        MarginCopy = 1 << 2,
        BorderCopy = 1 << 3,
        PaddingCopy = 1 << 4,
        BorderBoxCopy = WidthAndHeightCopy | BorderCopy | PaddingCopy
    };

    enum BoxSide { TopSide, RightSide, BottomSide, LeftSide };

    void copyFrom(FrameBox* box, uint8_t flag)
    {
        bool copyPosition = flag & CopyFlag::PositionCopy;
        bool copyWidthAndHeight = flag & CopyFlag::WidthAndHeightCopy;
        bool copyMargin = flag & CopyFlag::MarginCopy;
        bool copyBorder = flag & CopyFlag::BorderCopy;
        bool copyPadding = flag & CopyFlag::PaddingCopy;

        if (copyPosition) {
            setX(box->x());
            setY(box->y());
        }

        if (copyWidthAndHeight) {
            setWidth(box->width());
            setHeight(box->height());
        }

        if (copyMargin) {
            setMarginTop(box->marginTop());
            setMarginBottom(box->marginBottom());
            setMarginLeft(box->marginLeft());
            setMarginRight(box->marginRight());
        }

        if (copyBorder) {
            setBorderTop(box->borderTop());
            setBorderBottom(box->borderBottom());
            setBorderLeft(box->borderLeft());
            setBorderRight(box->borderRight());
        }

        if (copyPadding) {
            setPaddingTop(box->paddingTop());
            setPaddingBottom(box->paddingBottom());
            setPaddingLeft(box->paddingLeft());
            setPaddingRight(box->paddingRight());
        }
    }

    void setContentWidth(LayoutUnit width)
    {
        m_frameRect.setWidth(width + paddingWidth() + borderWidth());
    }

    void setContentHeight(LayoutUnit height)
    {
        m_frameRect.setHeight(height + paddingHeight() + borderHeight());
    }

    void setPaddingTop(LayoutUnit t)
    {
        if (!hasRareData() && t == 0) {
            return;
        }
        ensureFrameBoxRareData()->m_padding.setTop(t);
    }

    void setPaddingRight(LayoutUnit t)
    {
        if (!hasRareData() && t == 0) {
            return;
        }
        ensureFrameBoxRareData()->m_padding.setRight(t);
    }

    void setPaddingBottom(LayoutUnit t)
    {
        if (!hasRareData() && t == 0) {
            return;
        }
        ensureFrameBoxRareData()->m_padding.setBottom(t);
    }

    void setPaddingLeft(LayoutUnit t)
    {
        if (!hasRareData() && t == 0) {
            return;
        }
        ensureFrameBoxRareData()->m_padding.setLeft(t);
    }

    LayoutUnit paddingTop() const
    {
        if (hasRareData()) {
            return frameBoxRareData()->m_padding.top();
        }
        return 0;
    }

    LayoutUnit paddingRight() const
    {
        if (hasRareData()) {
            return frameBoxRareData()->m_padding.right();
        }
        return 0;
    }

    LayoutUnit paddingBottom() const
    {
        if (hasRareData()) {
            return frameBoxRareData()->m_padding.bottom();
        }
        return 0;
    }

    LayoutUnit paddingLeft() const
    {
        if (hasRareData()) {
            return frameBoxRareData()->m_padding.left();
        }
        return 0;
    }

    void setBorderTop(LayoutUnit t)
    {
        if (!hasRareData() && t == 0) {
            return;
        }
        ensureFrameBoxRareData()->m_border.setTop(t);
    }

    void setBorderRight(LayoutUnit t)
    {
        if (!hasRareData() && t == 0) {
            return;
        }
        ensureFrameBoxRareData()->m_border.setRight(t);
    }

    void setBorderBottom(LayoutUnit t)
    {
        if (!hasRareData() && t == 0) {
            return;
        }
        ensureFrameBoxRareData()->m_border.setBottom(t);
    }

    void setBorderLeft(LayoutUnit t)
    {
        if (!hasRareData() && t == 0) {
            return;
        }
        ensureFrameBoxRareData()->m_border.setLeft(t);
    }

    LayoutUnit borderTop() const
    {
        if (hasRareData()) {
            return frameBoxRareData()->m_border.top();
        }
        return 0;
    }

    LayoutUnit borderRight() const
    {
        if (hasRareData()) {
            return frameBoxRareData()->m_border.right();
        }
        return 0;
    }

    LayoutUnit borderBottom() const
    {
        if (hasRareData()) {
            return frameBoxRareData()->m_border.bottom();
        }
        return 0;
    }

    LayoutUnit borderLeft() const
    {
        if (hasRareData()) {
            return frameBoxRareData()->m_border.left();
        }
        return 0;
    }

    void setMarginTop(LayoutUnit t)
    {
        if (!hasRareData() && t == 0) {
            return;
        }
        ensureFrameBoxRareData()->m_margin.setTop(t);
    }

    void setMarginRight(LayoutUnit t)
    {
        if (!hasRareData() && t == 0) {
            return;
        }
        ensureFrameBoxRareData()->m_margin.setRight(t);
    }

    void setMarginBottom(LayoutUnit t)
    {
        if (!hasRareData() && t == 0) {
            return;
        }
        ensureFrameBoxRareData()->m_margin.setBottom(t);
    }

    void setMarginLeft(LayoutUnit t)
    {
        if (!hasRareData() && t == 0) {
            return;
        }
        ensureFrameBoxRareData()->m_margin.setLeft(t);
    }

    LayoutUnit marginTop() const
    {
        if (hasRareData()) {
            return frameBoxRareData()->m_margin.top();
        }
        return 0;
    }

    LayoutUnit marginRight() const
    {
        if (hasRareData()) {
            return frameBoxRareData()->m_margin.right();
        }
        return 0;
    }

    LayoutUnit marginBottom() const
    {
        if (hasRareData()) {
            return frameBoxRareData()->m_margin.bottom();
        }
        return 0;
    }

    LayoutUnit marginLeft() const
    {
        if (hasRareData()) {
            return frameBoxRareData()->m_margin.left();
        }
        return 0;
    }

    LayoutUnit paddingWidth() const
    {
        if (hasRareData()) {
            return frameBoxRareData()->m_padding.left() +
                   frameBoxRareData()->m_padding.right();
        }
        return 0;
    }

    LayoutUnit paddingHeight() const
    {
        if (hasRareData()) {
            return frameBoxRareData()->m_padding.top() +
                   frameBoxRareData()->m_padding.bottom();
        }
        return 0;
    }

    LayoutUnit borderWidth() const
    {
        if (hasRareData()) {
            return frameBoxRareData()->m_border.left() +
                   frameBoxRareData()->m_border.right();
        }
        return 0;
    }

    LayoutUnit borderHeight() const
    {
        if (hasRareData()) {
            return frameBoxRareData()->m_border.top() +
                   frameBoxRareData()->m_border.bottom();
        }
        return 0;
    }

    LayoutUnit marginWidth() const
    {
        if (hasRareData()) {
            return frameBoxRareData()->m_margin.left() +
                   frameBoxRareData()->m_margin.right();
        }
        return 0;
    }

    LayoutUnit marginHeight() const
    {
        if (hasRareData()) {
            return frameBoxRareData()->m_margin.top() +
                   frameBoxRareData()->m_margin.bottom();
        }
        return 0;
    }

    virtual LayoutUnit leftMBPWidth()
    {
        if (hasRareData()) {
            return frameBoxRareData()->m_margin.left() +
                   frameBoxRareData()->m_border.left() +
                   frameBoxRareData()->m_padding.left();
        } else {
            return 0;
        }
    }

    virtual LayoutUnit rightMBPWidth()
    {
        if (hasRareData()) {
            return frameBoxRareData()->m_margin.right() +
                   frameBoxRareData()->m_border.right() +
                   frameBoxRareData()->m_padding.right();
        } else {
            return 0;
        }
    }

    LayoutUnit startingMBPWidth()
    {
        LayoutUnit w;
        if (style()->direction() == LtrDirectionValue) {
            w = leftMBPWidth();
        } else {
            w = rightMBPWidth();
        }
        return w;
    }

    LayoutUnit endingMBPWidth()
    {
        LayoutUnit w;
        if (style()->direction() == LtrDirectionValue) {
            w = rightMBPWidth();
        } else {
            w = leftMBPWidth();
        }
        return w;
    }

    LayoutUnit mbpWidth()
    {
        return marginWidth() + borderWidth() + paddingWidth();
    }

    LayoutUnit contentWidth() const
    {
        return m_frameRect.width() - paddingWidth() - borderWidth();
    }

    LayoutUnit mbpHeight()
    {
        return marginHeight() + borderHeight() + paddingHeight();
    }

    LayoutUnit contentHeight() const
    {
        return m_frameRect.height() - paddingHeight() - borderHeight();
    }

    HorizontalInfoForAbsoluteBlockBox
    calHorizontalInfoRelativeToContainingBlock(LayoutContext& ctx,
                                               FrameBox* cb);
    VerticalInfoForAbsoluteBlockBox calVerticalInfoRelativeToContainingBlock(
        LayoutContext& ctx, FrameBox* cb);
    void moveToStaticPositionForAbsolutedPositionedBoxHorizontally(
        FrameBox* box);
    void moveToStaticPositionForAbsolutedPositionedBoxVertically(FrameBox* box);

    LayoutUnit outerWidth() const
    {
        LayoutUnit boxWidth = width() + marginWidth();
        if (boxWidth < 0) {
            return 0;
        }
        return boxWidth;
    }

    LayoutUnit outerHeight() const
    {
        LayoutUnit outerHeight = height() + marginHeight();
        if (outerHeight < 0) {
            return 0;
        }
        return outerHeight;
    }

    bool needsToEstablishStackingContextForScrolling();
    bool canOwnsStackingContext();
    bool needsToPaintBackgroundOrBorderOrBoxShadow();
    virtual void paintContent(PaintingContext& ctx);
    virtual void paintInlineContent(Canvas* canvas, PaintingInlineStage stage,
                                    LayoutUnit dx, LayoutUnit dy,
                                    PaintPassMemos* memos)
    {
    }

    bool canSkipPaintingStage(PaintingContext& ctx)
    {
        if (needToEstablishStackingContext()) {
            return true;
        }

        if (ctx.m_paintingStage == PaintingNormalFlowBlock) {
            if (!m_flags.m_seenNormalFlowBlockChild) {
                return true;
            }
        } else if (ctx.m_paintingStage == PaintingNonPositionedFloats) {
            if (!m_flags.m_seenNonPositionedFloats) {
                return true;
            }
        } else if (ctx.m_paintingStage == PaintingReplacedBlock) {
            if (!m_flags.m_seenReplacedBlock) {
                return true;
            }
        } else {
            STARFISH_ASSERT(ctx.m_paintingStage == PaintingNormalFlowInline);
            if (!m_flags.m_seenNormalFlowInline) {
                return true;
            }
        }

        return false;
    }

    virtual void paintChildrenWith(PaintingContext& ctx);
    virtual void paintBackgroundAndBorders(Canvas* canvas);
    virtual void paintTextForMask(Canvas* canvas);

    // Subtree paint extent in this box's own coordinate space: the union of
    // everything painted by paintContent() for this box and its non-stacking-
    // context descendants. Memoized for the paint pass in memos, which may be
    // null outside a pass; the walk is O(subtree) per box without the memo, so
    // callers inside a pass should always pass theirs.
    LayoutRect paintExtent(PaintPassMemos* memos);
    virtual void paintBoxShadows(Canvas* canvas);
    virtual void paintInsetBoxShadows(Canvas* canvas);

    virtual Unit::Rect makeRect(BoxValue box);
    // Clips |canvas|, in this box's coordinates, to |box| with its corners
    // rounded by the border radius.
    template <typename T>
    void clipToBox(T canvas, BoxValue box);
    // Clips |canvas| (or a compositor), in this box's local coordinates, to
    // the clip-path <basic-shape> or <geometry-box>.
    template <typename T>
    void clipToClipPathShape(T canvas, ClipPathShape* shape);
    static void paintBackground(
        Canvas* canvas, FrameBox* box, HTMLElement* rootOrBodyelement,
        Optional<const Unit::Rect*> cellPaintingArea = NullOption);
    static void paintGradient(Canvas* canvas, FrameBox* box,
                              ImageValue* imageValue, Unit::Rect dst,
                              const float& width, const float& height,
                              bool repeatX, bool repeatY,
                              ImageRenderingValue imageRenderingValue);
    void paintBorders(Canvas* canvas, const LayoutRect& rect);
    // Paints one side's border style over the whole of |band|, a strip
    // as thick as the border, with square ends.
    static void paintBorderBand(Canvas* canvas, BoxSide side,
                                const LayoutRect& band, BorderStyleValue style,
                                Unit::Color color);
    void paintOutline(Canvas* canvas);

    virtual Frame* hitTest(LayoutUnit x, LayoutUnit y, HitTestStage stage)
    {
        if (x >= 0 && x < m_frameRect.width() && y >= 0 &&
            y < m_frameRect.height()) {
            if (style()->pointerEvents() >=
                PointerEventsValue::PointerEventsAutoValue) {
                if (UNLIKELY(s_hitTestSkipped != nullptr) &&
                    std::find(s_hitTestSkipped->begin(),
                              s_hitTestSkipped->end(),
                              this) != s_hitTestSkipped->end()) {
                    return nullptr;
                }
                return this;
            }
            return nullptr;
        }
        return nullptr;
    }

    // Boxes a hit test must look through, so that repeated tests report every
    // box under a point from the topmost down (Document.elementsFromPoint).
    static thread_local const GCVector<Frame*>* s_hitTestSkipped;

    virtual Frame* hitTestChildrenWith(LayoutUnit x, LayoutUnit y,
                                       HitTestStage stage)
    {
        if (overflowClipExcludes(x, y)) {
            return nullptr;
        }

        Frame* child = lastChild();
        Frame* result = nullptr;
        while (child) {
            LayoutUnit cx = x - child->asFrameBox()->x();
            LayoutUnit cy = y - child->asFrameBox()->y();
            result = child->hitTest(cx, cy, stage);
            if (result) {
                return result;
            }
            child = child->previous();
        }
        return result;
    }

    LayoutLocation absolutePoint(FrameBox* top)
    {
        LayoutLocation l(0, 0);
        Frame* p = this;
        while (top != p) {
            l.setX(l.x() + p->asFrameBox()->x());
            l.setY(l.y() + p->asFrameBox()->y());
            p = p->layoutParent();
        }
        return l;
    }

    LayoutRect absoluteRect(FrameBox* top)
    {
        return LayoutRect(absolutePoint(top), frameRect().size());
    }

    LayoutLocation absolutePointIncludingScroll(
        FrameBox* top, bool includesScrollPropertyOfTop = true);
    LayoutRect absoluteRectIncludingScroll(
        FrameBox* top, bool includesScrollPropertyOfTop = true)
    {
        return LayoutRect(
            absolutePointIncludingScroll(top, includesScrollPropertyOfTop),
            frameRect().size());
    }

    Optional<LayoutBoxSurroundData> collapsedBorderWidths();
    void computeBorderMarginPadding(LayoutContext& ctx,
                                    LayoutUnit parentContentWidth);

    void computeHorizontalMargin(LayoutUnit parentContentWidth,
                                 DirectionValue parentDirection);
    void computeVerticalMargin(LayoutUnit parentContentHeight);

    virtual InlineNonReplacedBox* firstInlineNonReplacedBox(FrameInline* f)
    {
        return nullptr;
    }

    virtual void establishesStackingContextIfNeedsAndComputingPaintingFlags();
    virtual void computeVisibleRect(Frame::ComputeVisibleRectContext& ctx);
    virtual bool isVisible();

    bool isBoxesInvisibleFromHere();
    bool tryUniteVisibleRect(Frame::ComputeVisibleRectContext& ctx);

    void clearStackingContextIfNeeds();

    virtual void paintStackingContextContent(Canvas* canvas,
                                             PaintPassMemos* memos);
    virtual void willCompositeStackingContext(Compositor* c)
    {
    }

    virtual void didCompositeStackingContext(Compositor* c)
    {
    }

    // Called when this box's stacking context is skipped/culled for a frame
    // (empty visible rect, extent off-screen, whole subtree visibility:hidden,
    // or non-invertible composite matrix) instead of being composited. A video
    // on a HW overlay plane uses this to hide the plane, which the web
    // compositor does not drive.
    virtual void didCullStackingContext()
    {
    }

    virtual LayoutRect overflowRepaintRect()
    {
        LayoutRect rect(0, 0, width(), height());
        if (hasClipOverflowAxis()) {
            // The overflow clip edge can lie outside the border box.
            rect.unite(overflowClipEdgeRect());
        }
        return rect;
    }

    SkMatrix computeScreenMatrix(bool includesScrollOnTop = false);
    LayoutRect computeScreenExtent();

    SkMatrix computeMatrixOnGraphicsBuffer(bool includesScrollOnTop = true);
    SkMatrix computeMatrixOnWindow();
    SkMatrix computeMatrixOnGraphicsBufferOnGraphicsBuffer();

    static unsigned constexpr maxChildFrameBoxIteratorSize = sizeof(size_t) * 5;
    class ChildFrameBoxIterator {
    public:
        virtual ~ChildFrameBoxIterator()
        {
        }

        virtual FrameBox* next() = 0;
        virtual bool hasNext() = 0;
    };

    class ChildFrameBoxIteratorBase : public ChildFrameBoxIterator {
    public:
        ChildFrameBoxIteratorBase(FrameBox* pos)
            : pos(pos)
        {
        }

        virtual FrameBox* next() override
        {
            auto ret = pos;
            auto next = pos->next();
            if (next) {
                pos = next->asFrameBox();
            } else {
                pos = nullptr;
            }
            return ret;
        }

        virtual bool hasNext() override
        {
            return pos != nullptr;
        }

        FrameBox* pos;
    };
    STARFISH_COMPILE_ASSERT(sizeof(ChildFrameBoxIteratorBase) <
                                maxChildFrameBoxIteratorSize,
                            "");

    class ChildFrameBoxIteratorNull : public ChildFrameBoxIterator {
    public:
        ChildFrameBoxIteratorNull()
        {
        }

        virtual FrameBox* next() override
        {
            return nullptr;
        }

        virtual bool hasNext() override
        {
            return false;
        }
    };
    STARFISH_COMPILE_ASSERT(sizeof(ChildFrameBoxIteratorBase) <
                                maxChildFrameBoxIteratorSize,
                            "");

    // This iterator not using GC alloctor
    // use return value only temporary
    virtual ChildFrameBoxIterator* childFrameBoxIterator(void* mem)
    {
        auto fs = firstChild();
        if (fs) {
            return new (mem) ChildFrameBoxIteratorBase(fs->asFrameBox());
        }
        return new (mem) ChildFrameBoxIteratorNull();
    }

    void iterateChildFrameBox(const std::function<void(FrameBox*)>& fn)
    {
        fn(this);
        auto iter = childFrameBoxIterator(alloca(maxChildFrameBoxIteratorSize));
        while (iter->hasNext()) {
            auto box = iter->next();
            box->iterateChildFrameBox(fn);
        }
    }

    void iterateChildFrameBoxOnCondition(
        const std::function<bool(FrameBox*)>& fn)
    {
        if (fn(this)) {
            auto iter =
                childFrameBoxIterator(alloca(maxChildFrameBoxIteratorSize));
            while (iter->hasNext()) {
                auto box = iter->next();
                box->iterateChildFrameBoxOnCondition(fn);
            }
        }
    }

    virtual void setParent(Frame* f)
    {
        Frame::setParent(f);
        setLayoutParent(f);
    }

    void setLayoutParent(Frame* f)
    {
        if (hasRareData()) {
            frameBoxRareData()->m_layoutParent = f;
        } else {
            m_layoutParent = f;
        }
    }

    virtual Frame* layoutParent() const
    {
        if (hasRareData()) {
            return frameBoxRareData()->m_layoutParent;
        }
        return m_layoutParent;
    }

    virtual Optional<CanvasSurface*> contentSurface()
    {
        return nullptr;
    }

    template <typename T>
    void applyBorderRadiusClippingIfNeeds(T canvas, const LayoutRect& rect,
                                          float spreadDistance = 0,
                                          bool inset = false);
    template <typename T>
    void applyBorderRadius(T canvas, const LayoutRect& rect,
                           float spreadDistance = 0, bool inset = false);
    BorderRadiusFixedData computeFixedBorderRadius(const LayoutRect& rect,
                                                   float spreadDistance,
                                                   bool inset);

    // outline-width + outline-offset
    LayoutUnit outlineThickness();

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

    void computeBorderRadiusProperties(
        const BorderRadiusData& br, const LayoutRect& rect,
        float& topLeftHorizontal, float& topRightHorizontal,
        float& topLeftVertical, float& bottomLeftVertical,
        float& topRightVertical, float& bottomRightVertical,
        float& bottomLeftHorizontal, float& bottomRightHorizontal);

protected:
    static inline void fillGCDescriptor(GC_word* obj_bitmap)
    {
        Frame::fillGCDescriptor(obj_bitmap);
        GC_set_bit(obj_bitmap, GC_WORD_OFFSET(FrameBox, m_layoutParent));
    }

    static void paintBackgroundLayers(
        Canvas* canvas, FrameBox* box, NULLABLE HTMLElement* rootOrBodyelement,
        ComputedStyle* style, Optional<const Unit::Rect*> cellPaintingArea);

    void applyBorderShapeClippingUsedInPaintingBoxShadow(
        const Unit::Rect& shadowRect, const Unit::Rect& borderRect,
        const Unit::Rect& imageRect, Canvas* canvas);

    bool hasCachedScrollExtentOfContent() const
    {
        return hasRareData() &&
               frameBoxRareData()->m_scrollExtentOfContentValid;
    }
    const LayoutRect& cachedScrollExtentOfContent() const
    {
        return frameBoxRareData()->m_scrollExtentOfContent;
    }
    void setCachedScrollExtentOfContent(const LayoutRect& extent)
    {
        FrameBoxRareData* data = ensureFrameBoxRareData();
        data->m_scrollExtentOfContent = extent;
        data->m_scrollExtentOfContentValid = true;
    }
    bool hasRareData() const
    {
        size_t* ptr = (size_t*)m_layoutParent;
        if (ptr && *ptr == FRAMEBOX_RAREDATA_TAG) {
            return true;
        }
        return false;
    }

    virtual FrameBoxRareData* createRareData()
    {
        return new FrameBoxRareData(m_layoutParent);
    }

public:
    // Any layout of this box may move or resize what is inside it. The cache
    // otherwise rests on the clean-subtree layout skip's guarantees: content
    // under a box that was neither laid out nor quick-laid has not moved,
    // except through a positioned descendant anchored above the box (which
    // FrameBlockBox::hasPositionedDescendantAnchoredAbove keeps from being
    // skipped) or through a transform change, which drops the caches
    // explicitly (Frame::invalidateAncestorsScrollExtentOfContent).
    void invalidateScrollExtentOfContent()
    {
        if (hasRareData()) {
            frameBoxRareData()->m_scrollExtentOfContentValid = false;
        }
    }

    FlexItemMeasureMemo* flexItemMeasureMemo()
    {
        return hasRareData()
                   ? ((FrameBoxRareData*)m_layoutParent)->m_flexItemMeasureMemo
                   : nullptr;
    }

    FlexItemMeasureMemo* ensureFlexItemMeasureMemo()
    {
        FrameBoxRareData* rareData = ensureFrameBoxRareData();
        if (!rareData->m_flexItemMeasureMemo) {
            rareData->m_flexItemMeasureMemo = new FlexItemMeasureMemo();
        }
        return rareData->m_flexItemMeasureMemo;
    }

protected:
    FrameBoxRareData* ensureFrameBoxRareData()
    {
        if (hasRareData()) {
            return (FrameBoxRareData*)m_layoutParent;
        }
        m_layoutParent = (Frame*)createRareData();
        return (FrameBoxRareData*)m_layoutParent;
    }

    FrameBoxRareData* frameBoxRareData() const
    {
        STARFISH_ASSERT(hasRareData());
        return (FrameBoxRareData*)m_layoutParent;
    }

    Frame* m_layoutParent;

    // content + padding + border
    LayoutRect m_frameRect;
};

struct MBPRestorer {
    MBPRestorer(FrameBox* b)
        : m_box(b)
        , m_hasRareData(b->hasRareData())
        , m_paddingWidthDamaged(b->paddingWidthDamaged())
        , m_paddingHeightDamaged(b->paddingHeightDamaged())
    {
        if (m_hasRareData) {
            m_margin = m_box->frameBoxRareData()->m_margin;
            m_border = m_box->frameBoxRareData()->m_border;
            m_padding = m_box->frameBoxRareData()->m_padding;
        }
    }

    ~MBPRestorer()
    {
        if (m_hasRareData) {
            m_box->frameBoxRareData()->m_margin = m_margin;
            m_box->frameBoxRareData()->m_border = m_border;
            m_box->frameBoxRareData()->m_padding = m_padding;
        } else if (m_hasRareData && m_box->hasRareData()) {
            m_box->frameBoxRareData()->m_margin = LayoutBoxSurroundData();
            m_box->frameBoxRareData()->m_border = LayoutBoxSurroundData();
            m_box->frameBoxRareData()->m_padding = LayoutBoxSurroundData();
        }

        m_box->m_flags.m_paddingWidthDamaged = m_paddingWidthDamaged;
        m_box->m_flags.m_paddingHeightDamaged = m_paddingHeightDamaged;
    }

    FrameBox* m_box;
    bool m_hasRareData;
    bool m_paddingWidthDamaged;
    bool m_paddingHeightDamaged;
    LayoutBoxSurroundData m_margin;
    LayoutBoxSurroundData m_border;
    LayoutBoxSurroundData m_padding;
};

class WebView;
struct ScreenMatrixCache;

// While a scope is alive, FrameBox::computeScreenMatrix() memoizes the part
// of its ancestor walk above each stacking-context owner, so sibling and
// descendant layers stop re-walking the same chain to the root. Only open a
// scope where layout, scroll offsets and stacking-context transform matrices
// are fixed for its whole lifetime (one properties pass, one repaint
// tracking pass); the cache is dropped when the scope ends.
class ScreenMatrixCacheScope {
public:
    explicit ScreenMatrixCacheScope(WebView* webView);
    ~ScreenMatrixCacheScope();
    // Drops the cache before the end of the enclosing block, for a scope
    // whose tail runs work that can move boxes again (script observers
    // measuring elements after the paint pass, which lay out on demand).
    void end();
    ScreenMatrixCacheScope(const ScreenMatrixCacheScope&) = delete;
    ScreenMatrixCacheScope& operator=(const ScreenMatrixCacheScope&) = delete;

private:
    WebView* m_webView;
    ScreenMatrixCache* m_previous;
};
} // namespace Starfish

#endif
