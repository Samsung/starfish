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
#include "core/dom/CharacterData.h"
#include "core/dom/Node.h"
#include "core/dom/HTMLInputElement.h"
#include "core/dom/HTMLTableElement.h"
#include "core/dom/Scrolling.h"
#include "core/dom/svg/SVGSVGElement.h"
#include "core/page/Window.h"
#include "core/page/WebView.h"
#include "core/layout/FrameBlockBox.h"
#include "core/layout/FrameBlockBoxInlineLayout.h"
#include "core/layout/FrameDocument.h"
#include "core/layout/FrameFlexibleBox.h"
#include "core/layout/FrameInline.h"
#include "core/layout/FrameTableBox.h"
#include "core/layout/FrameTableSectionBox.h"
#include "core/layout/FrameGridBox.h"
#include "core/layout/svg/FrameSVGSVGBox.h"
#include "core/layout/StackingContext.h"
#include "core/modules/canvas/Canvas.h"
#include "core/modules/canvas/CanvasShadowData.h"
#include "core/util/LineBreakerIteratorPool.h"
#include "core/modules/canvas/ShadowBlur.h"
#include "core/modules/canvas/image/NativeImageData.h"
#include "core/modules/canvas/image/BufferedNativeImageData.h"

namespace Starfish {

LayoutUnit Frame::lineHeight()
{
    ComputedStyle* cs = style();
    auto font = cs->font();
    auto metrics = font->metrics();
    LayoutUnit fontSize = metrics.m_ascender - metrics.m_descender;

    if (!cs->hasNormalLineHeight()) {
        Length lineHeight = cs->lineHeight();
        if (lineHeight.isSpecified()) {
            return lineHeight.specifiedValue(fontSize, this);
        } else if (lineHeight.isInheritableNumber()) {
            return font->size() * lineHeight.inheritableNumber();
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
    }

    return fontSize;
}

void* LineBox::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(LineBox));
    bool& typeInited = GCDescriptorCache<LineBox>::inited;
    GC_descr& descr = GCDescriptorCache<LineBox>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(LineBox)] = { 0 };
        LineBox::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(LineBox));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

void LineFormattingContext::computeVerticalProperties(FrameBox* parentBox,
                                                      bool dueToBr)
{
    LayoutUnit ascender;
    LayoutUnit descender;
    ComputedStyle* parentStyle;
    bool hasBoxOtherThanText = false;
    bool hasBoxOtherThanCollapsedInlineNonReplacedBox = false;
    bool hasNormalFlowChild = false;

    GCVector<FrameBox*>& boxes =
        parentBox->asInlineBoxLayoutParentBox()->boxes();
    if (parentBox->isLineBox()) {
        parentStyle =
            m_block->style(m_block, m_block->style(), isFirstLineBox());
    } else {
        parentStyle = parentBox->style();
    }

    ascender = parentStyle->font()->metrics().m_ascender;
    descender = parentStyle->font()->metrics().m_descender;

    // 1. set relative y-pos from baseline (only if it needs)
    // 2. find max ascender and descender
    LayoutUnit maxAscenderSoFar = 0;
    LayoutUnit maxDescenderSoFar = intMaxForLayoutUnit;
    for (size_t k = 0; k < boxes.size(); k++) {
        FrameBox* box = boxes[k];
        if (!box->isNormalFlow()) {
            continue;
        } else {
            hasNormalFlowChild = true;
        }
        VerticalAlignValue va = box->style()->verticalAlign();
        if (box->isInlineTextBox()) {
            hasBoxOtherThanCollapsedInlineNonReplacedBox = true;

            // Text under a `display: contents` element carries that
            // element's font and line-height, not this box's, so it has to
            // size the line itself -- as it would have inside the inline box
            // the element does not generate (css-display-3 #unbox). Read the
            // text's own style: InlineTextBox::style() may hand back a
            // ::first-line style arranged against a different parent.
            if (box->Frame::style()->parentIsBoxless()) {
                hasBoxOtherThanText = true;
                const auto& metrics = box->style()->font()->metrics();
                LayoutUnit halfLeading =
                    (box->lineHeight() - metrics.m_fontHeight) / 2;
                maxAscenderSoFar = std::max(metrics.m_ascender + halfLeading,
                                            maxAscenderSoFar);
                maxDescenderSoFar = std::min(metrics.m_descender - halfLeading,
                                             maxDescenderSoFar);
            }
        } else if (box->isInlineNonReplacedBox()) {
            hasBoxOtherThanText = true;
            InlineNonReplacedBox* rb = box->asInlineNonReplacedBox();
            if (!rb->isCollapsed()) {
                hasBoxOtherThanCollapsedInlineNonReplacedBox = true;
            }

            if (va == VerticalAlignValue::BaselineVAlignValue) {
                maxAscenderSoFar = std::max(LineFormattingContext::ascender(rb),
                                            maxAscenderSoFar);
                maxDescenderSoFar = std::min(
                    LineFormattingContext::descender(rb), maxDescenderSoFar);
            } else if (va == VerticalAlignValue::TopVAlignValue) {
                // NO WORK TO DO
            } else if (va == VerticalAlignValue::BottomVAlignValue) {
                // NO WORK TO DO
            } else if (va == VerticalAlignValue::MiddleVAlignValue) {
                LayoutUnit halfHeight = rb->height() / 2;
                LayoutUnit halfXHeight =
                    (parentStyle->font()->metrics().m_xheightRate *
                     parentStyle->font()->size()) /
                    2;
                rb->setY(halfHeight + halfXHeight);
                maxAscenderSoFar =
                    std::max(halfHeight + halfXHeight, maxAscenderSoFar);
                maxDescenderSoFar = std::min(-1 * (halfHeight - halfXHeight),
                                             maxDescenderSoFar);
            } else if (va == VerticalAlignValue::SubVAlignValue) {
                rb->setY(descender + LineFormattingContext::ascender(rb));
                maxAscenderSoFar =
                    std::max(descender + LineFormattingContext::ascender(rb),
                             maxAscenderSoFar);
                maxDescenderSoFar =
                    std::min(descender + LineFormattingContext::descender(rb),
                             maxDescenderSoFar);
            } else if (va == VerticalAlignValue::SuperVAlignValue) {
                // Placing a superscript is font and browser dependent.
                // We place superscript above the baseline by 1/2 of
                // ascender (following blink)
                // (i.e, the baseline of superscript is aligned with 1/2 of
                // the ascender)
                rb->setY(ascender / 2 + LineFormattingContext::ascender(rb));
                maxAscenderSoFar =
                    std::max(ascender / 2 + LineFormattingContext::ascender(rb),
                             maxAscenderSoFar);
                maxDescenderSoFar = std::min(
                    ascender / 2 + LineFormattingContext::descender(rb),
                    maxDescenderSoFar);
            } else if (va == VerticalAlignValue::TextTopVAlignValue) {
                maxDescenderSoFar =
                    std::min(ascender - rb->height(), maxDescenderSoFar);
            } else if (va == VerticalAlignValue::TextBottomVAlignValue) {
                maxAscenderSoFar =
                    std::max(descender + rb->height(), maxAscenderSoFar);
            } else if (va == VerticalAlignValue::NumericVAlignValue) {
                Length len = box->style()->verticalAlignLength();
                LayoutUnit y;
                if (len.isSpecified()) {
                    y = LineFormattingContext::ascender(rb) +
                        len.specifiedValue(box->lineHeight(), box);
                }
                maxAscenderSoFar = std::max(y, maxAscenderSoFar);
                maxDescenderSoFar =
                    std::min(y - rb->height(), maxDescenderSoFar);
                rb->setY(y);
            } else {
                STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
            }
        } else if (box->isFrameReplaced()) {
            hasBoxOtherThanText = true;
            hasBoxOtherThanCollapsedInlineNonReplacedBox = true;
            LayoutUnit outerHeight = box->outerHeight();
            if (va == VerticalAlignValue::BaselineVAlignValue) {
                maxAscenderSoFar = std::max(outerHeight, maxAscenderSoFar);
            } else if (va == VerticalAlignValue::TopVAlignValue) {
                // NO WORK TO DO
            } else if (va == VerticalAlignValue::BottomVAlignValue) {
                // NO WORK TO DO
            } else if (va == VerticalAlignValue::MiddleVAlignValue) {
                LayoutUnit halfHeight = outerHeight / 2;
                LayoutUnit halfXHeight =
                    (parentStyle->font()->metrics().m_xheightRate *
                     parentStyle->font()->size()) /
                    2;
                box->setY(halfHeight + halfXHeight);
                maxAscenderSoFar =
                    std::max(halfHeight + halfXHeight, maxAscenderSoFar);
                maxDescenderSoFar = std::min(-1 * (halfHeight - halfXHeight),
                                             maxDescenderSoFar);
            } else if (va == VerticalAlignValue::SubVAlignValue) {
                box->setY(descender + outerHeight);
                maxAscenderSoFar =
                    std::max(descender + outerHeight, maxAscenderSoFar);
            } else if (va == VerticalAlignValue::SuperVAlignValue) {
                box->setY(ascender / 2 + outerHeight);
                maxAscenderSoFar =
                    std::max(ascender / 2 + outerHeight, maxAscenderSoFar);
            } else if (va == VerticalAlignValue::TextTopVAlignValue) {
                maxDescenderSoFar =
                    std::min(ascender - outerHeight, maxDescenderSoFar);
            } else if (va == VerticalAlignValue::TextBottomVAlignValue) {
                maxAscenderSoFar =
                    std::max(descender + outerHeight, maxAscenderSoFar);
            } else if (va == VerticalAlignValue::NumericVAlignValue) {
                Length len = box->style()->verticalAlignLength();
                LayoutUnit amount;
                if (len.isSpecified()) {
                    amount = outerHeight +
                             len.specifiedValue(box->lineHeight(), box);
                }
                maxAscenderSoFar = std::max(amount, maxAscenderSoFar);
                maxDescenderSoFar =
                    std::min(amount - outerHeight, maxDescenderSoFar);
                box->setY(amount);
            } else {
                STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
            }
        } else if (box->isFrameBlockBox() && box->isInlineLevel()) {
            hasBoxOtherThanText = true;
            hasBoxOtherThanCollapsedInlineNonReplacedBox = true;
            LayoutUnit outerHeight = box->outerHeight();
            if (va == VerticalAlignValue::BaselineVAlignValue) {
                LayoutUnit ascender =
                    inlineBlockAscender(box->asFrameBlockBox());
                LayoutUnit descender =
                    -(box->height() - ascender) - box->marginBottom();
                maxAscenderSoFar =
                    std::max(ascender + box->marginTop(), maxAscenderSoFar);
                maxDescenderSoFar = std::min(descender, maxDescenderSoFar);
            } else if (va == VerticalAlignValue::TopVAlignValue) {
                // NO WORK TO DO
            } else if (va == VerticalAlignValue::BottomVAlignValue) {
                // NO WORK TO DO
            } else if (va == VerticalAlignValue::MiddleVAlignValue) {
                LayoutUnit halfHeight = outerHeight / 2;
                LayoutUnit halfXHeight =
                    (parentStyle->font()->metrics().m_xheightRate *
                     parentStyle->font()->size()) /
                    2;
                box->setY(halfHeight + halfXHeight);
                maxAscenderSoFar =
                    std::max(halfHeight + halfXHeight, maxAscenderSoFar);
                maxDescenderSoFar = std::min(-1 * (halfHeight - halfXHeight),
                                             maxDescenderSoFar);
            } else if (va == VerticalAlignValue::SubVAlignValue) {
                // TODO : Need Implement Here
                STARFISH_UNSUPPORTED("css property: vertical-align with sub");
            } else if (va == VerticalAlignValue::SuperVAlignValue) {
                // TODO : Need Implement Here
                STARFISH_UNSUPPORTED("css property: vertical-align with super");
            } else if (va == VerticalAlignValue::TextTopVAlignValue) {
                maxDescenderSoFar =
                    std::min(ascender - outerHeight, maxDescenderSoFar);
            } else if (va == VerticalAlignValue::TextBottomVAlignValue) {
                maxAscenderSoFar =
                    std::max(descender + outerHeight, maxAscenderSoFar);
            } else if (va == VerticalAlignValue::NumericVAlignValue) {
                Length len = box->style()->verticalAlignLength();
                LayoutUnit amount;
                if (len.isSpecified()) {
                    amount = inlineBlockAscender(box->asFrameBlockBox()) +
                             box->marginTop() +
                             len.specifiedValue(box->lineHeight(), box);
                }
                maxAscenderSoFar = std::max(amount, maxAscenderSoFar);
                maxDescenderSoFar =
                    std::min(amount - outerHeight, maxDescenderSoFar);
                box->setY(amount);
            } else {
                STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
            }
        }
    }

    if (parentBox->isLineBox()) {
        LineBox* lineBox = parentBox->asLineBox();
        if (!hasNormalFlowChild) {
            if (dueToBr) {
                LineFormattingContext::setAscDescender(
                    lineBox, parentStyle->font()->metrics().m_ascender,
                    parentStyle->font()->metrics().m_descender);
                return;
            }

            LineFormattingContext::setAscDescender(lineBox, 0, 0);
            return;
        }

        if (!hasBoxOtherThanCollapsedInlineNonReplacedBox) {
            LineFormattingContext::setAscDescender(lineBox, 0, 0);
            return;
        }
    }

    // Consider parent's font ascender/descender
    LayoutUnit maxAscender = std::max(maxAscenderSoFar, ascender);
    LayoutUnit maxDescender = std::min(maxDescenderSoFar, descender);

    // If maxDescenderSoFar is initial value(=intMaxForLayoutUnit), set it to 0.
    maxDescenderSoFar = maxDescenderSoFar.toInt() == intMaxForLayoutUnit
                            ? LayoutUnit(0)
                            : maxDescenderSoFar;

    // 3. adjusting the line height
    if (!parentStyle->hasNormalLineHeight()) {
        LayoutUnit lineHeight;
        if (parentBox->isLineBox()) {
            lineHeight = m_block->lineHeight();
        } else {
            lineHeight = parentBox->lineHeight();
        }
        LayoutUnit diff =
            (lineHeight - parentStyle->font()->metrics().m_fontHeight) / 2;
        LayoutUnit ascenderShouldBe =
            parentStyle->font()->metrics().m_ascender + diff;
        LayoutUnit descenderShouldBe =
            parentStyle->font()->metrics().m_descender - diff;

        if (hasBoxOtherThanText) {
            maxAscender = std::max(maxAscenderSoFar, ascenderShouldBe);
            maxDescender = std::min(maxDescenderSoFar, descenderShouldBe);
        } else {
            // Only Text Children
            maxAscender = ascenderShouldBe;
            maxDescender = descenderShouldBe;
        }
    }

    // VA: top/bottom
    for (size_t k = 0; k < boxes.size(); k++) {
        FrameBox* box = boxes[k];
        VerticalAlignValue va = box->style()->verticalAlign();

        // Ignore non normalFlow
        if (!box->isNormalFlow()) {
            continue;
        }

        // Ignore inlineBox's marginHeight
        LayoutUnit marginHeight;
        if (!box->isInlineBox()) {
            marginHeight = box->marginHeight();
        }

        // Update maxAsc & maxDes
        if (!box->isInlineTextBox()) {
            if (va == VerticalAlignValue::TopVAlignValue) {
                maxDescender = std::min(
                    maxAscender - (box->height() + marginHeight), maxDescender);
            } else if (va == VerticalAlignValue::BottomVAlignValue) {
                maxAscender = std::max(
                    maxDescender + (box->height() + marginHeight), maxAscender);
            }
        }
    }

    if (parentBox->isInlineNonReplacedBox()) {
        InlineNonReplacedBox* inrb = parentBox->asInlineNonReplacedBox();
        if (!hasNormalFlowChild) {
            if (inrb->width() == 0 && inrb->marginLeft() == 0 &&
                inrb->marginRight() == 0 && inrb->paddingLeft() == 0 &&
                inrb->paddingRight() == 0 && inrb->borderLeft() == 0 &&
                inrb->borderRight() == 0) {
                inrb->markCollapsed();
                LineFormattingContext::setAscDescender(inrb, maxAscender,
                                                       maxDescender);
                return;
            }
        }
    }

    LayoutUnit height = maxAscender - maxDescender;
    for (size_t k = 0; k < boxes.size(); k++) {
        FrameBox* f = boxes[k];

        if (!f->isNormalFlow()) {
            continue;
        }

        if (f->isInlineTextBox()) {
            /*
            InlineTextBox* ib = f->asInlineTextBox();
            if (UNLIKELY(descenderInOut == 0)) {
                if (height <
                    ib->asInlineTextBox()->style()->font()->metrics()
                    .m_fontHeight)
                {
                    ib->setY((height -
                        ib->asInlineTextBox()->style()->font()->metrics()
                            .m_fontHeight
                    +
                    ib->asInlineTextBox()->style()->font()->metrics()
                            .m_descender) /
                    2);
                } else {
                    ib->setY(height -
                        ib->asInlineTextBox()->style()->font()->metrics()
                        .m_fontHeight
                    -
                    ib->asInlineTextBox()->style()->font()->metrics()
                        .m_descender);
                }
            } else {
                ib->setY(height + maxDescender - ib->height() -
                ib->asInlineTextBox()->style()->font()->metrics().m_descender);
            } */
            InlineTextBox* ib = f->asInlineTextBox();
            ib->setY(maxAscender - ib->style()->font()->metrics().m_ascender);
        } else {
            VerticalAlignValue va = f->style()->verticalAlign();
            LayoutUnit marginTop, marginRight, marginBottom, marginLeft;
            if (!f->isInlineBox()) {
                marginTop = f->marginTop();
                marginRight = f->marginRight();
                marginBottom = f->marginBottom();
                marginLeft = f->marginLeft();
            }
            if (va == VerticalAlignValue::BaselineVAlignValue) {
                if (f->isInlineNonReplacedBox()) {
                    f->setY(height + maxDescender - f->height() -
                            LineFormattingContext::descender(
                                f->asInlineNonReplacedBox()));
                } else if (f->isFrameReplaced()) {
                    // TODO use this code for when replaced content does not
                    // have content
                    /*
                    LayoutUnit asc = ib->marginTop() +
                    ib->asInlineReplacedBox()->replacedBox()->borderTop()
                    +
                    ib->asInlineReplacedBox()->replacedBox()->paddingTop()
                    +
                    ib->asInlineReplacedBox()->replacedBox()->contentHeight();
                    ib->setY(height + maxDescender - asc +
                    ib->marginTop()); */
                    f->setY(maxAscender - f->height() - marginBottom);
                } else {
                    STARFISH_ASSERT(f->isFrameBlockBox() && f->isInlineLevel());
                    f->setY(maxAscender -
                            inlineBlockAscender(f->asFrameBlockBox()));
                }
                // 4. convert a y pos relative to the baseline to a y pos
                // relative to the top-left corner of the box
            } else if (va == VerticalAlignValue::TopVAlignValue) {
                f->setY(marginTop);
            } else if (va == VerticalAlignValue::BottomVAlignValue) {
                f->setY(height - f->height() - marginBottom);
            } else if (va == VerticalAlignValue::MiddleVAlignValue) {
                f->setY(maxAscender - f->y() + marginTop);
            } else if (va == VerticalAlignValue::SubVAlignValue) {
                f->setY(maxAscender - f->y() + marginTop);
            } else if (va == VerticalAlignValue::SuperVAlignValue) {
                // pascender / 2 + ib->asInlineNonReplacedBox()->ascender()
                f->setY(maxAscender - f->y() + marginTop);
            } else if (va == VerticalAlignValue::TextTopVAlignValue) {
                f->setY(maxAscender - ascender + marginTop);
            } else if (va == VerticalAlignValue::TextBottomVAlignValue) {
                f->setY(maxAscender - descender - f->height() - marginBottom);
            } else if (va == VerticalAlignValue::NumericVAlignValue) {
                f->setY(maxAscender - f->y() + marginTop);
            } else {
                STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
            }
        }
    }

    LineFormattingContext::setAscDescender(
        parentBox->asInlineBoxLayoutParentBox(), maxAscender, maxDescender);
}

static char charDirection(char32_t c)
{
    auto property = u_getIntPropertyValue(c, UCHAR_BIDI_CLASS);
    if ((property == U_RIGHT_TO_LEFT) || (property == U_RIGHT_TO_LEFT_ARABIC) ||
        (property == U_RIGHT_TO_LEFT_EMBEDDING) ||
        (property == U_RIGHT_TO_LEFT_OVERRIDE)) {
        return 0;
    } else if ((property == U_LEFT_TO_RIGHT) ||
               (property == U_LEFT_TO_RIGHT_EMBEDDING) ||
               (property == U_LEFT_TO_RIGHT_OVERRIDE)) {
        return 1;
    } else {
        return 2;
    }
}

static CharDirection charDirFromICUDir(UBiDiDirection dir)
{
    if (dir == UBIDI_LTR) {
        return CharDirection::Ltr;
    } else if (dir == UBIDI_RTL) {
        return CharDirection::Rtl;
    } else if (dir == UBIDI_NEUTRAL) {
        return CharDirection::Neutral;
    } else {
        STARFISH_ASSERT(dir == UBIDI_MIXED);
        return CharDirection::Mixed;
    }
}

static UBiDiDirection getTextDir(const StringView& sv, size_t start, size_t end)
{
    UBiDiDirection dir;
    StringView(sv.string(), start, end)
        .peekUTF16Buffer(
            [](const char16_t* buf, size_t len, void* data) -> size_t {
                *((UBiDiDirection*)data) =
                    ubidi_getBaseDirection((const UChar*)buf, len);
                return 0;
            },
            &dir);
    return dir;
}

static bool startsWithNewlineChar(const StringView& sv)
{
    return String::isNewline(sv.originalString()->charAt(sv.start()));
}

static bool isHyphen(char32_t d)
{
    return d == 0x2010 || d == '-';
}

static bool isSoftHyphen(char32_t d)
{
    return d == 0x00AD;
}

static bool isNumberChar(char32_t d)
{
    if (('0' <= d && d <= '9') ||
        (0x0660 <= d && d <= 0x0669)       // 0 to 9 in Arabic
        || (0x06F0 <= d && d <= 0x06F9)) { // 0 to 9 in Extended Arabic
        return true;
    } else {
        return false;
    }
}

static bool isNumber(String* text, size_t start, size_t end)
{
    for (unsigned i = start; i < end; i++) {
        if (isNumberChar(text->charAt(i))) {
        } else {
            return false;
        }
    }
    return true;
}

static bool isNumber(const TextRun& run)
{
    const StringView& sv = run.m_stringView;
    return isNumber(sv.originalString(), sv.start(), sv.end());
}

// https://www.w3.org/TR/css-text-3/#line-breaking
static bool isSoftWrapOpportunity(char32_t d)
{
    if (d < 127) {
        return false;
    }

    auto blockNumber = ublock_getCode(d);

    switch (blockNumber) {
    // korean
    case UBLOCK_HANGUL_JAMO:
    case UBLOCK_HANGUL_COMPATIBILITY_JAMO:
    case UBLOCK_HANGUL_SYLLABLES:
    case UBLOCK_HANGUL_JAMO_EXTENDED_A:
    case UBLOCK_HANGUL_JAMO_EXTENDED_B:
    // japanese
    case UBLOCK_KATAKANA:
    case UBLOCK_HIRAGANA:
    // left cjk
    case UBLOCK_CJK_RADICALS_SUPPLEMENT:
    case UBLOCK_CJK_SYMBOLS_AND_PUNCTUATION:
    case UBLOCK_CJK_COMPATIBILITY:
    case UBLOCK_CJK_UNIFIED_IDEOGRAPHS_EXTENSION_A:
    case UBLOCK_CJK_UNIFIED_IDEOGRAPHS:
    case UBLOCK_YI_SYLLABLES:
    case UBLOCK_YI_RADICALS:
    case UBLOCK_CJK_COMPATIBILITY_IDEOGRAPHS:
    case UBLOCK_CJK_COMPATIBILITY_FORMS:
    case UBLOCK_CJK_UNIFIED_IDEOGRAPHS_EXTENSION_B:
    case UBLOCK_CJK_COMPATIBILITY_IDEOGRAPHS_SUPPLEMENT:
    case UBLOCK_KATAKANA_PHONETIC_EXTENSIONS:
    case UBLOCK_CJK_UNIFIED_IDEOGRAPHS_EXTENSION_C:
    case UBLOCK_CJK_UNIFIED_IDEOGRAPHS_EXTENSION_D:
    // others
    case UBLOCK_THAI:
    case UBLOCK_LAO:
    case UBLOCK_KHMER:
    case UBLOCK_KHMER_SYMBOLS:
        return true;
    default:
        return false;
    }
}

static ULineBreak lineBreakClass(char32_t c)
{
    return (ULineBreak)u_getIntPropertyValue(c, UCHAR_LINE_BREAK);
}

// UAX #14 LB9: a combining mark takes the class of its base.
static bool isCombining(char32_t c)
{
    ULineBreak lb = lineBreakClass(c);
    int8_t gc = u_charType(c);
    return lb == U_LB_COMBINING_MARK || lb == U_LB_ZWJ ||
           (lb == U_LB_COMPLEX_CONTEXT &&
            (gc == U_NON_SPACING_MARK || gc == U_COMBINING_SPACING_MARK));
}

// UAX #14 classes that take no break before them (LB8a-LB13, LB19,
// LB21-LB23a).
static bool prohibitsBreakBefore(char32_t c)
{
    switch (lineBreakClass(c)) {
    case U_LB_CLOSE_PUNCTUATION:
    case U_LB_CLOSE_PARENTHESIS:
    case U_LB_EXCLAMATION:
    case U_LB_INFIX_NUMERIC:
    case U_LB_BREAK_SYMBOLS:
    case U_LB_NONSTARTER:
    case U_LB_BREAK_AFTER:
    case U_LB_HYPHEN:
    case U_LB_INSEPARABLE:
    case U_LB_POSTFIX_NUMERIC:
    case U_LB_QUOTATION:
    case U_LB_GLUE:
    case U_LB_WORD_JOINER:
        return true;
    default:
        return isCombining(c);
    }
}

// UAX #14 classes that take no break after them (LB8a, LB11-LB14, LB19,
// LB21, LB23a).
static bool prohibitsBreakAfter(char32_t c)
{
    switch (lineBreakClass(c)) {
    case U_LB_OPEN_PUNCTUATION:
    case U_LB_QUOTATION:
    case U_LB_GLUE:
    case U_LB_WORD_JOINER:
    case U_LB_ZWJ:
    case U_LB_BREAK_BEFORE:
    case U_LB_PREFIX_NUMERIC:
        return true;
    default:
        return false;
    }
}

// word-break: break-all treats letters and numbers as ideographic
// characters (css-text-3 §5.2).
static bool isBreakAllLetter(char32_t c)
{
    switch (lineBreakClass(c)) {
    case U_LB_ALPHABETIC:
    case U_LB_AMBIGUOUS:
    case U_LB_HEBREW_LETTER:
    case U_LB_NUMERIC:
    case U_LB_COMPLEX_CONTEXT:
    case U_LB_IDEOGRAPHIC:
    case U_LB_CONDITIONAL_JAPANESE_STARTER:
    case U_LB_H2:
    case U_LB_H3:
    case U_LB_JL:
    case U_LB_JV:
    case U_LB_JT:
        return !isCombining(c);
    default:
        return false;
    }
}

// UAX #14 with letters as ID breaks between them and on either side of
// punctuation that does not glue to them.
static bool isBreakAllOpportunity(char32_t before, char32_t after)
{
    if (isBreakAllLetter(after)) {
        return !prohibitsBreakAfter(before);
    }
    return isBreakAllLetter(before) && !prohibitsBreakBefore(after);
}

// East Asian Width Ambiguous, Fullwidth or Wide (UAX #11).
static bool isWideOrAmbiguous(char32_t c)
{
    int width = u_getIntPropertyValue(c, UCHAR_EAST_ASIAN_WIDTH);
    return width == U_EA_AMBIGUOUS || width == U_EA_FULLWIDTH ||
           width == U_EA_WIDE;
}

// The character before end in text, a combining mark judged by its base
// (UAX #14 LB9).
static char32_t baseCharBefore(String* text, size_t end)
{
    size_t i = end - 1;
    while (i > 0 && isCombining(text->charAt(i))) {
        i--;
    }
    return text->charAt(i);
}

// The breaks line-break: loose adds to the normal ones (css-text-3 §5.3).
// The one after a prefix only lifts the rule against breaking after it, the
// others only those against breaking before `after`; the other UAX #14 rules
// still hold, `before` being a base character.
// shortcut: the content language is not checked, so the breaks for Chinese
// and Japanese apply to any text; check it once layout knows the language.
static bool isLooseOpportunity(char32_t before, char32_t after, bool breakAll)
{
    ULineBreak lbBefore = lineBreakClass(before);
    if (lbBefore == U_LB_PREFIX_NUMERIC) {
        return isWideOrAmbiguous(before) && !prohibitsBreakBefore(after);
    }
    if (prohibitsBreakAfter(before)) {
        return false;
    }
    switch (after) {
    // CJK hyphen-like characters and iteration marks
    case 0x301C:
    case 0x30A0:
    case 0x3005:
    case 0x303B:
    case 0x309D:
    case 0x309E:
    case 0x30FD:
    case 0x30FE:
    // centered punctuation
    case 0x30FB:
    case 0xFF1A:
    case 0xFF1B:
    case 0xFF65:
    case 0x203C:
    case 0x2047:
    case 0x2048:
    case 0x2049:
    case 0xFF01:
    case 0xFF1F:
        return true;
    // hyphens after an ideograph, or a letter break-all takes as one
    case 0x2010:
    case 0x2013:
        return lbBefore == U_LB_IDEOGRAPHIC ||
               (breakAll && isBreakAllLetter(before));
    }
    ULineBreak lb = lineBreakClass(after);
    return lb == U_LB_CONDITIONAL_JAPANESE_STARTER ||
           (lb == U_LB_INSEPARABLE && lbBefore == U_LB_INSEPARABLE) ||
           (lb == U_LB_POSTFIX_NUMERIC && isWideOrAmbiguous(after));
}

// The first character after f in its inline formatting context, across
// inline box boundaries, or 0 when anything else comes first. ancestor is
// set to the nearest common ancestor of f and that character.
static char32_t firstCharAfter(Frame* f, Frame*& ancestor)
{
    ancestor = f->parent();
    while (true) {
        while (!f->next()) {
            f = f->parent();
            if (!f->isFrameInline()) {
                return 0;
            }
            if (f == ancestor) {
                ancestor = f->parent();
            }
        }
        f = f->next();
        while (f->isFrameInline() && f->firstChild()) {
            f = f->firstChild();
        }
        if (f->isFrameText()) {
            String* text = f->asFrameText()->text();
            if (text->length()) {
                return text->charAt(0);
            }
        } else if (!f->isFrameInline() && !f->isAbsolutePositioned()) {
            return 0;
        }
    }
}

// Whether a soft wrap opportunity follows the word that ends at end of f's
// text (css-text-3 §5.1), where wraps is whether f's text wraps; past its
// last character, white-space on the nearest common ancestor of the two
// characters decides instead. A word ends at a UAX #14 break; line layout and
// the min-content size both take those after a hyphen, after or before a
// CJK character and under word-break: break-all. shortcut: other UAX #14
// breaks are ignored; honor them here to take them in both. An inline box
// boundary is no opportunity itself, so the characters around it decide.
static bool isSoftWrapOpportunityAfter(FrameText* f, size_t end, bool wraps)
{
    String* text = f->text();
    char32_t c = text->charAt(end - 1);
    char32_t next;
    if (end < text->length()) {
        next = text->charAt(end);
    } else {
        Frame* ancestor;
        next = firstCharAfter(f, ancestor);
        if (next) {
            wraps = ancestor->shouldWrapLines();
        }
    }
    if (!wraps) {
        return false;
    }
    LineBreakValue lineBreak = f->style()->lineBreak();
    // line-break: anywhere breaks around every character (css-text-3 §5.2).
    if (isSoftHyphen(c) || isHyphen(c) ||
        lineBreak == LineBreakValue::AnywhereLineBreakValue) {
        return true;
    }
    WordBreakValue wb = f->style()->wordBreak();
    bool breakAll = wb == WordBreakValue::BreakAllWordBreakValue;
    if (lineBreak == LineBreakValue::LooseLineBreakValue && next &&
        isLooseOpportunity(baseCharBefore(text, end), next, breakAll)) {
        return true;
    }
    if (end < text->length()) {
        return breakAll ||
               ((isSoftWrapOpportunity(c) || isSoftWrapOpportunity(next)) &&
                wb != WordBreakValue::KeepAllWordBreakValue);
    }
    if (!next) {
        return breakAll || (isSoftWrapOpportunity(c) &&
                            wb != WordBreakValue::KeepAllWordBreakValue);
    }
    if (breakAll && isBreakAllOpportunity(baseCharBefore(text, end), next)) {
        return true;
    }
    return (isSoftWrapOpportunity(c) || isSoftWrapOpportunity(next)) &&
           wb != WordBreakValue::KeepAllWordBreakValue &&
           !prohibitsBreakAfter(c) && !prohibitsBreakBefore(next);
}

static bool isWhiteSpace(const TextRun& run)
{
    const StringView& sv = run.m_stringView;
    return sv.originalString()->containsOnlyWhitespace(sv.start(), sv.end());
}

static bool isWord(FrameBox* box)
{
    if (box->isInlineTextBox()) {
        const TextRun& tr = box->asInlineTextBox()->textRun();
        return !isWhiteSpace(tr);
    }

    return false;
}

static bool hasIsolateBidiContent(ComputedStyle* style)
{
    if (style->unicodeBidi() == UnicodeBidiValue::IsolateUnicodeBidiValue) {
        return true;
    } else if (style->unicodeBidi() ==
               UnicodeBidiValue::EmbedUnicodeBidiValue) {
        return true;
    }
    return false;
}

static FrameBox* fetchContentForResolveBidi(FrameBox* box)
{
    if (box->isInlineNonReplacedBox()) {
        InlineNonReplacedBox* b = box->asInlineNonReplacedBox();
        if (hasIsolateBidiContent(b->style())) {
            return b;
        }
        if (b->boxes().size()) {
            STARFISH_ASSERT(b->boxes().size() == 1);
            return fetchContentForResolveBidi(b->boxes()[0]);
        }
    }

    return box;
}

void LineFormattingContext::splitInlineBoxes(GCVector<FrameBox*>& boxes)
{
    for (size_t i = 0; i < boxes.size(); i++) {
        FrameBox* box = boxes[i];
        if (box->isInlineNonReplacedBox()) {
            InlineNonReplacedBox* inrb = box->asInlineNonReplacedBox();
            if (!(hasIsolateBidiContent(inrb->style()))) {
                splitInlineBoxes(inrb->boxes());
                // split every content for resolve bidi after
                auto& boxesToCopy = inrb->boxes();
                if (boxesToCopy.size()) {
                    boxes.erase(boxes.begin() + i);

                    size_t insertPos = i;

                    for (size_t j = 0; j < boxesToCopy.size(); j++) {
                        InlineNonReplacedBox* newBox = new InlineNonReplacedBox(
                            this, inrb, isFirstLineBox());
                        newBox->setY(inrb->y());
                        newBox->insertInlineBox(boxesToCopy[j]);
                        if (boxesToCopy[j]->isNormalFlow()) {
                            newBox->setWidth(boxesToCopy[j]->width());
                            newBox->setHeight(inrb->height());
                        } else {
                            STARFISH_ASSERT(
                                boxesToCopy[j]->isAbsolutePositioned());
                            markAbsolutePositionedBoxLayoutParent(newBox);
                        }

                        setInlineBoxIndex(newBox,
                                          inlineBoxIndex(boxesToCopy[j]));
                        newBox->setLayoutParent(inrb->layoutParent());
                        boxes.insert(boxes.begin() + insertPos++, newBox);
                    }

                    i += (boxesToCopy.size() - 1);
                } else {
                    inrb->setWidth(0);
                }
            }
        }
    }
}

CharDirection LineFormattingContext::contentDir(FrameBox* box)
{
    if (box->isInlineTextBox()) {
        return box->asInlineTextBox()->charDirection();
    } else if (box->isInlineNonReplacedBox()) {
        InlineNonReplacedBox* inrb = box->asInlineNonReplacedBox();
        if (hasIsolateBidiContent(inrb->style())) {
            // when unicode-bidi property is isolate, we should return
            // neutral direction
            return CharDirection::Neutral;
        } else {
            const auto& boxes = inrb->boxes();
            for (size_t i = 0; i < boxes.size(); i++) {
                CharDirection dir = contentDir(boxes[i]);
                if (dir == CharDirection::Ltr) {
                    return CharDirection::Ltr;
                } else if (dir == CharDirection::Rtl) {
                    return CharDirection::Rtl;
                } else { // neutral
                }
            }
            return CharDirection::Neutral;
        }
    } else if (box->isFrameBox()) {
        auto iter = m_computedDirectionValuePerFrame.find(box);
        if (iter != m_computedDirectionValuePerFrame.end()) {
            return (iter->second == DirectionValue::LtrDirectionValue)
                       ? CharDirection::Ltr
                       : CharDirection::Rtl;
        } else {
            return CharDirection::Neutral;
        }
    } else {
        return CharDirection::Neutral;
    }
}

void InlineBoxLayoutParentBox::setLeftMBPs(LineFormattingContext* ctx)
{
    for (size_t i = 0; i < m_boxes.size(); i++) {
        FrameBox* box = m_boxes[i];
        if (box->isInlineNonReplacedBox()) {
            InlineNonReplacedBox* inrb = box->asInlineNonReplacedBox();
            inrb->setLeftMBPs(ctx);

            if (inrb->style()->direction() == LtrDirectionValue) {
                if (!ctx->isSetLeftMBP(inrb) &&
                    ctx->isProcessedStartingMBP(inrb)) {
                    inrb->setOrgLeftMBP(ctx);
                    ctx->markSetLeftMBP(inrb);
                } else if (inrb->style()->boxDecorationBreak() !=
                           SliceBoxDecorationBreakValue) {
                    inrb->setOrgLeftMBP(ctx);
                } else {
                    inrb->unsetLeftMBP();
                }
            } else {
                if (!ctx->isSetLeftMBP(inrb) &&
                    ctx->isProcessedEndingMBP(inrb)) {
                    inrb->setOrgLeftMBP(ctx);
                    ctx->markSetLeftMBP(inrb);
                } else if (inrb->style()->boxDecorationBreak() !=
                           SliceBoxDecorationBreakValue) {
                    inrb->setOrgLeftMBP(ctx);
                } else {
                    inrb->unsetLeftMBP();
                }
            }
        }
    }
}

void InlineBoxLayoutParentBox::setRightMBPs(LineFormattingContext* ctx)
{
    for (size_t i = m_boxes.size() - 1; i != SIZE_MAX; i--) {
        FrameBox* box = m_boxes[i];
        if (box->isInlineNonReplacedBox()) {
            InlineNonReplacedBox* inrb = box->asInlineNonReplacedBox();
            inrb->setRightMBPs(ctx);

            if (inrb->style()->direction() == LtrDirectionValue) {
                if (!ctx->isSetRightMBP(inrb) &&
                    ctx->isProcessedEndingMBP(inrb)) {
                    inrb->setOrgRightMBP(ctx);
                    ctx->markSetRightMBP(inrb);
                } else if (inrb->style()->boxDecorationBreak() !=
                           SliceBoxDecorationBreakValue) {
                    inrb->setOrgRightMBP(ctx);
                } else {
                    inrb->unsetRightMBP();
                }
            } else {
                if (!ctx->isSetRightMBP(inrb) &&
                    ctx->isProcessedStartingMBP(inrb)) {
                    inrb->setOrgRightMBP(ctx);
                    ctx->markSetRightMBP(inrb);
                } else if (inrb->style()->boxDecorationBreak() !=
                           SliceBoxDecorationBreakValue) {
                    inrb->setOrgRightMBP(ctx);
                } else {
                    inrb->unsetRightMBP();
                }
            }
        }
    }
}

void InlineBoxLayoutParentBox::resetChildrenVerticalPositions(
    LayoutContext& ctx)
{
    for (size_t i = 0; i < m_boxes.size(); i++) {
        if (m_boxes[i]->isFloating()) {
            if (m_boxes[i]->isInFlowPositioned()) {
                auto box = m_boxes[i];
                ctx.applyInvertOffsetBeforeApplyingRelativePositionInQuickLayout(
                    box);
                bool dueToSelf = true;
                if (box->node() && box->node()->renderingBoxParentNode()) {
                    Node* nd = box->node()->renderingBoxParentNode();
                    if (nd->frame() && nd->frame()->isFrameInline() &&
                        nd->style()->position() == RelativePositionValue) {
                        dueToSelf = false;
                    }
                }
                ctx.addToRelativePositionedBoxes(box, dueToSelf);
            }
        } else {
            // Not only floats: every inline-level box positioned relatively
            // by itself is handed back to its containing block below
            // (addToRelativePositionedBoxes) and moved by its offset again,
            // so its previous offset must be backed out here too, or it
            // creeps by that offset on every quick layout. Inline blocks back
            // theirs out in their own layout (computeContentHeight), text
            // boxes move with the inline box that carries the position.
            FrameBox* box = m_boxes[i];
            if (box->isAbsolutePositioned()) {
                LengthData offset = box->style()->offset();
                if (!offset.top().isAuto() || !offset.bottom().isAuto()) {
                    // With an offset given, the box's y is set outright
                    // against the padding box of its containing block, so it
                    // already carries the correction for this line box's own
                    // position inside that block. Zeroing it drops that
                    // correction, and nothing puts it back when the
                    // containing block establishes a formatting context:
                    // quickLayout then skips
                    // layoutRegisteredAbsolutePositionedBoxes. A box left at
                    // its static position keeps the reset, which is what its
                    // later moveY() offsets from.
                    continue;
                }
            }
            if (!box->isInlineTextBox() && !box->isFrameBlockBox() &&
                box->isInFlowPositioned()) {
                ctx.applyInvertOffsetBeforeApplyingRelativePositionInQuickLayout(
                    box);
            }
            box->setY(0);
        }
    }
}

// https://drafts.csswg.org/css-align-3/#baseline-export
Optional<LayoutUnit> FrameBlockBox::baseline(LayoutContext& ctx, bool isLast)
{
    // A button or a single-line text field keeps the baseline of its text
    // whatever its overflow is.
    bool isScrollContainer = appliedOverflowX() >= HiddenOverflow &&
                             !isFrameButtonBox() &&
                             !(node() && node()->isHTMLInputElement() &&
                               node()->asHTMLInputElement()->isEditableType());
    bool isBlockContainer =
        !isFrameGridBox() &&
        !(isFrameFlexibleBox() && !asFrameFlexibleBox()->lineClamp());
    if (isLast && isScrollContainer && isBlockContainer) {
        return height() + marginBottom();
    }

    Optional<LayoutUnit> result;
    if (isFrameFlexibleBox() || isFrameGridBox()) {
        // An inline-block takes the first baseline of these, too.
        FrameBox* item = isFrameGridBox()
                             ? asFrameGridBox()->firstItem()
                             : asFrameFlexibleBox()->firstBaselineItem(ctx);
        if (item) {
            if (item->isFrameBlockBox()) {
                result = item->asFrameBlockBox()->baseline(ctx, false);
            }
            result = result.valueOr(item->height()) + item->y() -
                     ctx.relativePositionOffset(item).y();
        }
    } else if (hasBlockFlow()) {
        // shortcut: the last line of a multi-column container counts even if
        // another column ends lower, and a table row has the baseline of its
        // first line whatever the vertical-align of its cells is.
        Frame* child = isLast ? lastChild() : firstChild();
        if (isFrameTableBox()) {
            child = asFrameTableBox()->firstNonEmptySectionBoxInVisualOrder();
        }
        for (; child && !result.hasValue();
             child = isLast ? child->previous() : child->next()) {
            // CSS 2 leaves tables out of the baseline of an inline-block.
            if (!child->isFrameBlockBox() ||
                (isLast && child->isFrameTableBox())) {
                continue;
            }
            FrameBlockBox* block = child->asFrameBlockBox();
            result = block->baseline(ctx, isLast);
            if (result.hasValue()) {
                result = result.value() + block->y() -
                         ctx.relativePositionOffset(block).y();
            }
        }
    } else {
        for (size_t i = 0; i < m_lineBoxes.size() && !result.hasValue(); i++) {
            LineBox* line =
                m_lineBoxes[isLast ? m_lineBoxes.size() - 1 - i : i];
            result = line->ascender();
            if (result.hasValue()) {
                result = result.value() + line->y();
            }
        }
    }

    if (result.hasValue() && isScrollContainer) {
        result = std::min(std::max(result.value(), LayoutUnit()), height());
    }
    return result;
}

LayoutUnit FrameBlockBox::ascenderInLine(LayoutContext& ctx)
{
    if (style()->display() == InlineTableDisplayValue) {
        return asFrameTableBox()->calBaseline(ctx);
    }
    // A box without a baseline has its bottom margin edge there.
    return baseline(ctx, true).valueOr(height() + marginBottom());
}

void InlineBoxLayoutParentBox::quickInlineLayout(LineFormattingContext* ctx)
{
    for (size_t i = 0; i < m_boxes.size(); i++) {
        FrameBox* box = m_boxes[i];
        if (box->isInlineTextBox()) {
            continue;
        } else if (box->isInlineNonReplacedBox()) {
            InlineNonReplacedBox* inrb = box->asInlineNonReplacedBox();
            inrb->quickInlineLayout(ctx);
            inrb->resetChildrenVerticalPositions(ctx->m_layoutContext);
            ctx->computeVerticalProperties(inrb, false);
        } else {
            if (box->isAbsolutePositioned()) {
                // FIXME: related to Issue #2264
                // In quicklayout(), x value of the box has already been
                // computed, but the x value is recomputed and incremented twice
                // in FrameBlockBox::layout(), when left (or right) value is
                // missing and margin-left (or margin-right) is specified.
                // Below is an ad-hoc fix which should be removed after
                // fixing quicklayout().
                LengthData offset = box->style()->offset();
                Length left = offset.left();
                Length right = offset.right();
                if (left.isAuto() && right.isAuto()) {
                    DirectionValue parentDirection =
                        blockContainer(box)->style()->direction();
                    if (box->parent()->isAnonymous() &&
                        box->parent()->parent()->isFrameFlexibleBox() &&
                        !box->parent()->isFlexItem()) {
                        // DO NOTHING
                    } else {
                        if (parentDirection == LtrDirectionValue) {
                            box->moveX(-box->FrameBox::marginLeft());
                        } else {
                            box->moveX(box->FrameBox::width() +
                                       box->FrameBox::marginRight());
                        }
                    }
                }
                // <-- Issue #2264
                ctx->m_layoutContext.registerAbsolutePositionedBox(box);
            } else if (box->isFloating()) {
                box->layout(ctx->m_layoutContext,
                            LayoutWantToResolve::ResolveAll);
            } else if (box->isFrameBlockBox()) {
                box->layout(ctx->m_layoutContext,
                            LayoutWantToResolve::ResolveAll);
                ctx->registerInlineBlockAscender(
                    box->asFrameBlockBox()->ascenderInLine(
                        ctx->m_layoutContext),
                    box->asFrameBlockBox());
            } else {
                if (box->needToEstablishKindsOfFormattingContext()) {
                    box->layout(ctx->m_layoutContext,
                                LayoutWantToResolve::ResolveAll);
                } else {
                    box->quickLayout(ctx->m_layoutContext);
                }
            }
        }
    }
}

void LineFormattingContext::resolveBidi(DirectionValue parentDir,
                                        GCVector<FrameBox*>& boxes)
{
    STARFISH_ASSERT(
        (m_currentLayoutParent->isInlineNonReplacedBox() &&
         hasIsolateBidiContent(
             m_currentLayoutParent->asInlineNonReplacedBox()->style())) ||
        m_currentLanguageDirection.isMixed());
    splitInlineBoxes(boxes);

    if (parentDir == DirectionValue::RtlDirectionValue) {
        // find inline Text Boxes has only number for
        // <LTR> <Number> <RTL> case
        // Number following LTR Text should be LTR
        // <LTR> <Number> <RTL> -> <LTR> <Number-LTR not neutral> <RTL>
        for (size_t i = 0; i < boxes.size(); i++) {
            FrameBox* box = fetchContentForResolveBidi(boxes[i]);
            if (box->isInlineTextBox()) {
                InlineTextBox* itb = box->asInlineTextBox();
                if (isNumber(itb->textRun())) {
                    for (size_t j = i - 1; j != SIZE_MAX; j--) {
                        FrameBox* box2 = fetchContentForResolveBidi(boxes[j]);
                        if (box2->isInlineTextBox()) {
                            InlineTextBox* itb2 = box2->asInlineTextBox();
                            if (itb2->charDirection() == CharDirection::Ltr) {
                                itb->setCharDirection(CharDirection::Ltr);
                                break;
                            } else if (itb2->charDirection() ==
                                       CharDirection::Rtl) {
                                break;
                            }
                        }
                    }
                }
            }
        }
    } else {
        // find inline Text Boxes has only number for
        // <RTL> <Number> <LTR> case
        // Number following RTL Text should be RTL
        // <RTL> <Number> <LTR> -> <RTL> <Number-RTL not neutral> <LTR>
        for (size_t i = 0; i < boxes.size(); i++) {
            FrameBox* box = fetchContentForResolveBidi(boxes[i]);
            if (box->isInlineTextBox()) {
                InlineTextBox* itb = box->asInlineTextBox();
                if (isNumber(itb->textRun())) {
                    for (size_t j = i - 1; j != SIZE_MAX; j--) {
                        FrameBox* box2 = fetchContentForResolveBidi(boxes[j]);
                        if (box2->isInlineTextBox()) {
                            InlineTextBox* itb2 = box2->asInlineTextBox();
                            if (itb2->charDirection() == CharDirection::Rtl) {
                                itb->setCharDirection(CharDirection::Rtl);
                                break;
                            } else if (itb2->charDirection() ==
                                       CharDirection::Ltr) {
                                break;
                            }
                        }
                    }
                }
            }
        }
    }

#ifndef NDEBUG
    for (size_t i = 0; i < boxes.size(); i++) {
        FrameBox* box = fetchContentForResolveBidi(boxes[i]);
        if (box->isInlineTextBox()) {
            InlineTextBox* itb = box->asInlineTextBox();
            STARFISH_ASSERT(itb->charDirection() != CharDirection::Mixed);
        }
    }
#endif

    if (parentDir == DirectionValue::LtrDirectionValue) {
        GCVector<FrameBox*> oldBoxes = std::move(boxes);
        boxes.reserve(oldBoxes.size());
        std::vector<FrameBox*> rtlStorage; // use normal allocator because
                                           // oldBoxes has strong reference

        CharDirection currentDirection = CharDirection::Ltr;
        for (size_t i = 0; i < oldBoxes.size(); i++) {
            CharDirection currentDirectionBefore = currentDirection;
            FrameBox* box = fetchContentForResolveBidi(oldBoxes[i]);
            CharDirection dir = contentDir(box);
            if (dir == CharDirection::Neutral) {
                CharDirection nextDir = CharDirection::Ltr;
                for (size_t j = i + 1; j < oldBoxes.size(); j++) {
                    nextDir =
                        contentDir(fetchContentForResolveBidi(oldBoxes[j]));
                    if (nextDir != CharDirection::Neutral) {
                        break;
                    }
                }

                if (currentDirection == CharDirection::Rtl &&
                    nextDir == CharDirection::Neutral) {
                    currentDirection = CharDirection::Ltr;
                } else if (currentDirection == CharDirection::Rtl &&
                           nextDir == CharDirection::Ltr) {
                    currentDirection = CharDirection::Ltr;
                }

                if (box->isInlineTextBox()) {
                    InlineTextBox* itb = box->asInlineTextBox();
                    if (!isWhiteSpace(itb->textRun())) {
                        if (isNumber(itb->textRun())) {
                            currentDirection = currentDirectionBefore;
                        }
                        itb->setCharDirection(currentDirection);
                    }
                }
            } else {
                currentDirection = dir;
            }

            if (currentDirection == CharDirection::Ltr) {
                if (rtlStorage.size()) {
                    boxes.insert(boxes.end(), rtlStorage.begin(),
                                 rtlStorage.end());
                    rtlStorage.clear();
                }
                boxes.push_back(oldBoxes[i]);
            } else {
                rtlStorage.insert(rtlStorage.begin(), oldBoxes[i]);
            }
        }

        if (rtlStorage.size()) {
            boxes.insert(boxes.end(), rtlStorage.begin(), rtlStorage.end());
            rtlStorage.clear();
        }
    } else {
        GCVector<FrameBox*> oldBoxes = std::move(boxes);
        boxes.reserve(oldBoxes.size());
        std::vector<FrameBox*> ltrStorage; // use normal allocator because
                                           // oldBoxes has strong reference

        CharDirection currentDirection = CharDirection::Rtl;
        for (size_t i = 0; i < oldBoxes.size(); i++) {
            CharDirection currentDirectionBefore = currentDirection;
            FrameBox* box = fetchContentForResolveBidi(oldBoxes[i]);
            CharDirection dir = contentDir(box);
            if (dir == CharDirection::Neutral) {
                CharDirection nextDir = CharDirection::Rtl;
                for (size_t j = i + 1; j < oldBoxes.size(); j++) {
                    nextDir =
                        contentDir(fetchContentForResolveBidi(oldBoxes[j]));
                    if (nextDir != CharDirection::Neutral) {
                        break;
                    }
                }

                if (currentDirection == CharDirection::Ltr &&
                    nextDir == CharDirection::Neutral) {
                    currentDirection = CharDirection::Rtl;
                } else if (currentDirection == CharDirection::Ltr &&
                           nextDir == CharDirection::Rtl) {
                    currentDirection = CharDirection::Rtl;
                }

                if (box->isInlineTextBox()) {
                    InlineTextBox* itb = box->asInlineTextBox();
                    if (!isWhiteSpace(itb->textRun())) {
                        if (isNumber(itb->textRun())) {
                            currentDirection = currentDirectionBefore;
                        }
                        itb->setCharDirection(currentDirection);
                    }
                }
            } else {
                currentDirection = dir;
            }

            if (currentDirection == CharDirection::Rtl) {
                if (ltrStorage.size()) {
                    boxes.insert(boxes.begin(), ltrStorage.begin(),
                                 ltrStorage.end());
                    ltrStorage.clear();
                }
                boxes.insert(boxes.begin(), oldBoxes[i]);
            } else {
                ltrStorage.push_back(oldBoxes[i]);
            }
        }

        if (ltrStorage.size()) {
            boxes.insert(boxes.begin(), ltrStorage.begin(), ltrStorage.end());
            ltrStorage.clear();
        }
    }
    // reverse parenthesis chars
    static const char parenthesisMap[] = {
        0, 0, 0,  0,  0, 0,  0, 0, 0, 0,   0, 0,   0, 0, 0, 0,  0, 0,  0,
        0, 0, 0,  0,  0, 0,  0, 0, 0, 0,   0, 0,   0, 0, 0, 0,  0, 0,  0,
        0, 0, 41, 40, 0, 0,  0, 0, 0, 0,   0, 0,   0, 0, 0, 0,  0, 0,  0,
        0, 0, 0,  62, 0, 60, 0, 0, 0, 0,   0, 0,   0, 0, 0, 0,  0, 0,  0,
        0, 0, 0,  0,  0, 0,  0, 0, 0, 0,   0, 0,   0, 0, 0, 93, 0, 91, 0,
        0, 0, 0,  0,  0, 0,  0, 0, 0, 0,   0, 0,   0, 0, 0, 0,  0, 0,  0,
        0, 0, 0,  0,  0, 0,  0, 0, 0, 125, 0, 123, 0, 0
    };

    for (size_t i = 0; i < boxes.size(); i++) {
        FrameBox* box = fetchContentForResolveBidi(boxes[i]);
        if (box->isInlineTextBox()) {
            InlineTextBox* itb = box->asInlineTextBox();
            if (itb->charDirection() == CharDirection::Rtl) {
                const StringView& sv = itb->textRun().m_stringView;
                auto data = sv.bufferAccessData();
                bool shouldReplaceString = false;
                for (size_t j = 0; j < data.length; j++) {
                    char32_t ch = data.charAt(j);
                    if (ch < 128) {
                        if (parenthesisMap[ch]) {
                            shouldReplaceString = true;
                            break;
                        }
                    }
                }

                if (shouldReplaceString) {
                    StringBuilder builder;
                    for (size_t j = 0; j < data.length; j++) {
                        char32_t ch = data.charAt(j);
                        if (ch < 128) {
                            if (parenthesisMap[ch]) {
                                ch = (char32_t)parenthesisMap[ch];
                            }
                        }
                        builder.appendChar(ch);
                    }
                    itb->setText(builder.finalize());
                }
            }
        }
    }
}

static void removeBoxFromLine(FrameBox* box)
{
    if (box->layoutParent()->isLineBox()) {
        auto& boxes = box->layoutParent()->asLineBox()->boxes();
        boxes.erase(std::find(boxes.begin(), boxes.end(), box));
    } else {
        InlineNonReplacedBox* parent =
            box->layoutParent()->asInlineNonReplacedBox();
        auto& boxes = parent->boxes();
        while (true) {
            parent->setWidth(parent->width() - box->width());
            if (parent->layoutParent()->isLineBox()) {
                break;
            }
            parent = parent->layoutParent()->asInlineNonReplacedBox();
        }
        boxes.erase(std::find(boxes.begin(), boxes.end(), box));
    }
}

LineFormattingContext::LineFormattingContext(FrameBlockBox* block,
                                             LayoutContext& ctx, bool forQuick)
    : m_leftBoundary(0)
    , m_rightBoundary(0)
    , m_absPosition(0)
    , m_lineBoxX(0)
    , m_lineBoxY(0)
    , m_currentLineWidth(0)
    , m_textIndentWidth(0)
    , m_lineBoxWidth(0)
    , m_unprocessedStartingMBPWidth(0)
    , m_block(block)
    , m_layoutContext(ctx)
    , m_currentLayoutParent(nullptr)
    , m_isPendingBreakLine(false)
    , m_endsWithForcedBreak(false)
    , m_isWhiteSpaceAtLast(false)
    , m_isSoftWrapOpportunityAtLast(false)
    , m_isSoftHyphenAtLast(false)
    , m_canConcatWord(false)
    , m_isLastLineBox(false)
    , m_isFirstLineCandidate(false)
    , m_shouldConsiderTextOverflow(false)
    , m_inlineBoxIndex(0)
    , m_pendingFloatingBoxNumsBeforeCurrentLine(0)
    , m_floatingBoxesSizeBeforeCurrentLine(0)
    , m_lastLineHasFloatValue(0)
{
    if (forQuick) {
        return;
    }

    m_absPosition = block->absolutePoint(m_layoutContext.frameDocument());
    m_leftBoundary =
        m_absPosition.x() + block->paddingLeft() + block->borderLeft();
    m_rightBoundary = m_leftBoundary + block->contentWidth();
    m_lineBoxY = block->paddingTop() + block->borderTop();

    m_block->clearLineBoxes(m_layoutContext);
    resetLineBox();
    if (!block->isAnonymous() || ctx.checkIfThisIsFirstLineCandidate(block)) {
        m_isFirstLineCandidate = true;
        Length textIndent = block->style()->textIndent();
        FrameBox* cb = containingBlock(block);
        m_textIndentWidth =
            textIndent.specifiedValue(cb->contentWidth(), block);
    }

    {
        ComputedStyle* style = m_block->notAnonymousBlockStyle();
        TextOverflowData textOverflowData = style->textOverflow();
        m_shouldConsiderTextOverflow =
            !textOverflowData.hasClipValue() &&
            style->overflowX() != OverflowValue::VisibleOverflow &&
            (!(style->whiteSpace() & WhiteSpaceValue::PreLineWhiteSpaceValue));
    }
}

void LineFormattingContext::registerInlineContent(LineBox* line,
                                                  FrameLineBreak* br)
{
    bool hasNormalFlowContent = br != nullptr;
    for (size_t i = 0; i < line->boxes().size(); i++) {
        if (line->boxes()[i]->isNormalFlow()) {
            hasNormalFlowContent = true;
            break;
        }
    }
    if (hasNormalFlowContent) {
        if (m_isFirstLineCandidate) {
            m_layoutContext.registerFirstLineCandidate(m_block);
            m_isFirstLineCandidate = false;
        }
        line->setAscender(ascender(line));
        m_layoutContext.registerFirstLineAscender(m_block, line,
                                                  ascender(line));
    }
}

void* InlineBoxLayoutParentBox::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(InlineBoxLayoutParentBox));
    bool& typeInited = GCDescriptorCache<InlineBoxLayoutParentBox>::inited;
    GC_descr& descr = GCDescriptorCache<InlineBoxLayoutParentBox>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(InlineBoxLayoutParentBox)] = { 0 };
        InlineBoxLayoutParentBox::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(InlineBoxLayoutParentBox));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

void InlineBoxLayoutParentBox::computeVisibleRect(
    Frame::ComputeVisibleRectContext& ctx)
{
    FrameBox::ComputeVisibleRectContextFragment f(ctx, this);

    if (!isLineBox() && !tryUniteVisibleRect(ctx)) {
        return;
    }
    for (size_t i = 0; i < m_boxes.size(); i++) {
        m_boxes[i]->computeVisibleRect(ctx);
    }
}

FrameBox* InlineBoxLayoutParentBox::firstInlineBox()
{
    for (size_t i = 0; i < m_boxes.size(); i++) {
        if (m_boxes[i]->isInlineTextBox()) {
            return m_boxes[i];
        } else if (m_boxes[i]->isInlineNonReplacedBox()) {
            FrameBox* r =
                m_boxes[i]->asInlineNonReplacedBox()->firstInlineBox();
            if (r) {
                return r;
            }
        } else if (m_boxes[i]->isNormalFlow()) {
            return m_boxes[i];
        }
    }

    return nullptr;
}

FrameBox* InlineBoxLayoutParentBox::lastInlineBox()
{
    for (size_t i = m_boxes.size() - 1; i != SIZE_MAX; i--) {
        if (m_boxes[i]->isInlineTextBox()) {
            return m_boxes[i];
        } else if (m_boxes[i]->isInlineNonReplacedBox()) {
            FrameBox* r = m_boxes[i]->asInlineNonReplacedBox()->lastInlineBox();
            if (r) {
                return r;
            }
        } else if (m_boxes[i]->isNormalFlow()) {
            return m_boxes[i];
        }
    }

    return nullptr;
}

static bool isCollapsibleWhiteSpace(FrameBox* box)
{
    if (!box) {
        return true;
    }

    if (box->isInlineTextBox()) {
        const TextRun& run = box->asInlineTextBox()->textRun();
        return run.m_stringView.originalString()->equals(String::spaceString);
    }

    return false;
}

static bool isForcedNewLine(FrameBox* box)
{
    if (!box) {
        return true;
    }

    if (box->isInlineTextBox()) {
        const TextRun& run = box->asInlineTextBox()->textRun();
        return run.m_stringView.originalString()->equals(String::emptyString);
    }

    return false;
}

void InlineBoxLayoutParentBox::removeDanglingSpace(LineFormattingContext* ctx)
{
    FrameBox* last = lastInlineBox();
    while (last) {
        if (isCollapsibleWhiteSpace(last)) {
            // Ignore last whitespace when wrapping lines.
            removeBoxFromLine(last);
            ctx->m_currentLineWidth -= last->outerWidth();
        } else {
            break;
        }
        last = lastInlineBox();
    }
}

bool InlineBoxLayoutParentBox::isAbsolutePositionedBoxLayoutParent(
    LineFormattingContext* ctx)
{
    if (ctx->absolutePositionedBoxLayoutParentCnt(this) == 0) {
        auto iter = m_boxes.begin();

        while (iter != m_boxes.end()) {
            FrameBox* box = *iter;
            if (box->isInlineNonReplacedBox()) {
                if (!box->asInlineNonReplacedBox()
                         ->isAbsolutePositionedBoxLayoutParent(ctx)) {
                    return false;
                }
            }

            iter++;
        }

        return true;
    }

    return false;
}

bool InlineBoxLayoutParentBox::hasNonFrameTextBoxes(LineFormattingContext* ctx)
{
    auto iter = m_boxes.begin();
    while (iter != m_boxes.end()) {
        FrameBox* box = *iter;
        if (box->isInlineNonReplacedBox()) {
            if (box->asInlineNonReplacedBox()->hasNonFrameTextBoxes(ctx)) {
                return true;
            }
        } else if (!box->isInlineTextBox() && (box->width() || box->height())) {
            return true;
        }
        iter++;
    }
    return false;
}

bool InlineBoxLayoutParentBox::containOnlyEmptyInlineNonReplacedBoxes(
    LineFormattingContext* ctx)
{
    if (m_boxes.size() == 0) {
        return true;
    }

    auto iter = m_boxes.rbegin();

    while (iter != m_boxes.rend()) {
        FrameBox* last = *iter;
        if (last->isInlineNonReplacedBox()) {
            InlineNonReplacedBox* inrb = last->asInlineNonReplacedBox();
            if (inrb->width() == 0 && inrb->marginLeft() == 0 &&
                inrb->marginRight() == 0 && inrb->paddingLeft() == 0 &&
                inrb->paddingRight() == 0 && inrb->borderLeft() == 0 &&
                inrb->borderRight() == 0 &&
                inrb->isAbsolutePositionedBoxLayoutParent(ctx) &&
                !inrb->hasNonFrameTextBoxes(ctx)) {
                iter++;
                continue;
            }
        }

        return false;
    }

    return true;
}

void InlineBoxLayoutParentBox::layoutInlineBoxes(LineFormattingContext* ctx,
                                                 LayoutUnit start)
{
    LayoutUnit x = start;
    for (size_t k = 0; k < m_boxes.size(); k++) {
        FrameBox* childBox = m_boxes[k];
        if (childBox->isNormalFlow()) {
            childBox->setX(x + childBox->marginLeft());
            if (childBox->isInlineNonReplacedBox()) {
                childBox->asInlineNonReplacedBox()->layoutInlineBoxes(
                    ctx, childBox->borderLeft() + childBox->paddingLeft());
            }

            x += (childBox->outerWidth() + ctx->wordSpacing(childBox, this));
        } else if (childBox->isAbsolutePositioned()) {
            childBox->setX(x);
        }
    }
}

void InlineBoxLayoutParentBox::coordinateVerticalProperties(
    LineFormattingContext* ctx, LayoutUnit yOffset)
{
    for (size_t i = 0; i < m_boxes.size(); i++) {
        FrameBox* box = m_boxes[i];
        if (box->isInlineNonReplacedBox()) {
            LayoutUnit newYOffset =
                ctx->ascender(box->asInlineNonReplacedBox()) -
                box->style()->font()->metrics().m_ascender - box->borderTop() -
                box->paddingTop();
            box->moveY(-yOffset + newYOffset);
            box->setContentHeight(box->style()->font()->metrics().m_ascender -
                                  box->style()->font()->metrics().m_descender);
            box->asInlineBoxLayoutParentBox()->coordinateVerticalProperties(
                ctx, newYOffset);
        } else {
            box->moveY(-yOffset);
        }
    }
}

void InlineBoxLayoutParentBox::addToRelativePositionedBoxes(LayoutContext& ctx)
{
    for (size_t k = 0; k < m_boxes.size(); k++) {
        FrameBox* childBox = m_boxes[k];
        STARFISH_ASSERT(childBox != nullptr);
        if (!childBox->isFrameBlockBox() || childBox->isFloating()) {
            if (childBox->isInFlowPositioned()) {
                ctx.addToRelativePositionedBoxes(childBox, true);
            }

            if (childBox->isInlineNonReplacedBox()) {
                childBox->asInlineNonReplacedBox()
                    ->addToRelativePositionedBoxes(ctx);
            }
        }
    }
}

void InlineBoxLayoutParentBox::moveToNewLineBox(LineFormattingContext* ctx,
                                                FrameBox* box, LineBox* lineBox)
{
    LayoutLocation loc = box->absolutePoint(lineBox);
    m_boxes.erase(std::find(m_boxes.begin(), m_boxes.end(), box));
    box->setX(loc.x());
    box->setY(0);
    ctx->unMarkAbsolutePositionedBoxLayoutParent(this);
    lineBox->insertInlineBox(box);
    ctx->markAbsolutePositionedBoxLayoutParent(lineBox);
}

void InlineBoxLayoutParentBox::mergeInlineTextBoxes(LineFormattingContext* ctx)
{
    if (ctx->m_shouldConsiderTextOverflow || ctx->m_block->isFrameInputBox()) {
        return;
    }

    auto& boxes = this->boxes();
    auto it = boxes.begin();
    InlineTextBox* first = nullptr;
    if (isLineBox() || !hasIsolateBidiContent(style())) {
        if (ctx->m_languageDirections[ctx->m_block].isMixed()) {
            return;
        }
    } else {
        if (ctx->m_languageDirections[asInlineNonReplacedBox()->origin()]
                .isMixed()) {
            return;
        }
    }

    if (isLineBox()) {
        if (ctx->m_block->style()->wordSpacing() != Length(Length::Fixed, 0)) {
            return;
        }
    } else {
        if (this->style()->wordSpacing() != Length(Length::Fixed, 0)) {
            return;
        }
    }

    LayoutUnit totalWidth;
    StringBuilder builder;
    // Node coverage of the boxes merged so far: whether they all show text of
    // the same node, and whether they show it as one contiguous slice that
    // reads exactly like the node's text (so the merged box can simply view
    // that slice, keeping per-character offsets and skipping the copy).
    bool sameNode = true;
    bool contiguousNodeText = true;
    size_t nodeStart = 0, nodeEnd = 0;
    auto accumulate = [&](InlineTextBox* textBox) {
        if (!first) {
            sameNode = textBox->coversNodeText();
            contiguousNodeText = sameNode;
            nodeStart = textBox->nodeStart();
            nodeEnd = textBox->nodeEnd();
        } else {
            sameNode = sameNode && textBox->coversNodeText() &&
                       textBox->node() == first->node();
            contiguousNodeText = contiguousNodeText && sameNode &&
                                 textBox->nodeStart() == nodeEnd;
            nodeStart = std::min(nodeStart, textBox->nodeStart());
            nodeEnd = std::max(nodeEnd, textBox->nodeEnd());
        }
        if (contiguousNodeText && !textBox->hasExactNodeText()) {
            // A collapsed white-space box shows " " for the node's
            // white-space run; it reads like the node only when that run is
            // a single space.
            StringView tv = textBox->text();
            String* nodeText = textBox->nodeText();
            contiguousNodeText =
                nodeText && tv.length() == 1 &&
                textBox->nodeEnd() - textBox->nodeStart() == 1 &&
                nodeText->charAt(textBox->nodeStart()) == ' ' &&
                tv.charAt(0) == ' ';
        }
    };
    auto finishMerge = [&]() {
        if (contiguousNodeText) {
            first->setText(StringView(first->nodeText(), nodeStart, nodeEnd));
        } else {
            first->setText(builder.finalizeToStringView());
            if (sameNode) {
                first->setNodeRange(nodeStart, nodeEnd);
            } else {
                first->setNodeRange(0, 0);
            }
        }
        first->setWidth(totalWidth);
        builder.clear();
        first = nullptr;
        totalWidth = 0;
    };
    while (it != boxes.end()) {
        FrameBox* box = *it;

        if (box->isInlineTextBox()) {
            InlineTextBox* textBox = box->asInlineTextBox();
            totalWidth += textBox->width();
            StringView sv = textBox->text();
            builder.appendString(sv);
            accumulate(textBox);
            if (first) {
                ctx->m_layoutContext.pushIntoInlineTextBoxPool(
                    (*it)->asInlineTextBox());
                it = boxes.erase(it);
                continue;
            } else {
                first = textBox;
            }
        } else {
            if (first) {
                finishMerge();
            }
            if (box->isInlineNonReplacedBox()) {
                box->asInlineNonReplacedBox()->mergeInlineTextBoxes(ctx);
            }
        }
        it++;
    }

    if (first) {
        finishMerge();
    }
}

void InlineBoxLayoutParentBox::paintInlineContent(Canvas* canvas,
                                                  PaintingInlineStage stage,
                                                  LayoutUnit dx, LayoutUnit dy,
                                                  PaintPassMemos* memos)
{
    if (stage == PaintingInlineBox && !m_flags.m_seenNormalFlowInlineBox) {
        return;
    } else if (stage == PaintingAtomicInlineBoxButInlineReplaced &&
               !m_flags.m_seenNormalFlowInlineBlockBox) {
        return;
    } else if (stage == PaintingInlineReplaced &&
               !m_flags.m_seenNormalFlowInlineReplaced) {
        return;
    }

    for (size_t k = 0; k < m_boxes.size(); k++) {
        FrameBox* childBox = m_boxes[k];
        if (childBox->needToEstablishStackingContext()) {
            continue;
        }

        LayoutUnit cdx = childBox->x();
        LayoutUnit cdy = childBox->y();
        dx += cdx;
        dy += cdy;

        if (childBox->isInlineNonReplacedBox()) {
            canvas->save();

            if (childBox->shouldResetTextDecoration()) {
                canvas->resetTextDecorationData();
            } else {
                canvas->mergeTextDecorationData(childBox->style());
            }

            if (childBox->style()->visibility() ==
                VisibilityValue::HiddenVisibilityValue) {
                canvas->setVisible(false);
            } else {
                canvas->setVisible(true);
            }

            childBox->paintInlineContent(canvas, stage, dx, dy, memos);

            canvas->restore();
        } else if (childBox->isInlineTextBox()) {
            childBox->paintInlineContent(canvas, stage, dx, dy, memos);
        } else if (childBox->isFrameReplaced()) {
            if (stage == PaintingAtomicInlineBoxButInlineReplaced &&
                childBox->isFloating()) {
                PaintingContext ctx(canvas, memos);
                ctx.m_paintingStage = PaintingNonPositionedFloats;
                canvas->translate(dx, dy);
                childBox->paintContent(ctx);
                canvas->translate(-dx, -dy);
            } else if (stage == PaintingAtomicInlineBoxButInlineReplaced &&
                       childBox->isAtomicInlineLevel()) { // inline-block
                PaintingContext ctx(canvas, memos);
                ctx.m_paintingStage = PaintingNormalFlowInline;
                canvas->translate(dx, dy);
                childBox->paintContent(ctx);
                canvas->translate(-dx, -dy);
            } else if (stage == PaintingInlineReplaced) {
                PaintingContext ctx(canvas, memos);
                ctx.m_paintingStage = PaintingNormalFlowInline;
                canvas->translate(dx, dy);
                childBox->paintContent(ctx);
                canvas->translate(-dx, -dy);
            }

        } else if (childBox->isAtomicInlineLevel() || childBox->isFloating()) {
            if (stage == PaintingAtomicInlineBoxButInlineReplaced) {
                STARFISH_ASSERT(childBox->isFrameBlockBox());
                canvas->save();

                canvas->translate(dx, dy);
                PaintingContext ctx(canvas, memos);
                childBox->paintBackgroundAndBorders(canvas);

                if (childBox->shouldResetTextDecoration()) {
                    canvas->resetTextDecorationData();
                } else {
                    canvas->mergeTextDecorationData(childBox->style());
                }

                bool overflowApplied = childBox->shouldApplyOverflow();

                if (childBox->style()->visibility() ==
                    VisibilityValue::HiddenVisibilityValue) {
                    canvas->setVisible(false);
                } else {
                    canvas->setVisible(true);
                }

                STARFISH_ASSERT(!childBox->needToEstablishStackingContext());

                if (overflowApplied) {
                    canvas->save();
                    childBox->applyOverflowClip(canvas);
                    canvas->translate(
                        -childBox->asFrameBlockBox()->scrollLeft(),
                        -childBox->asFrameBlockBox()->scrollTop());
                }

                while (ctx.m_paintingStage != PaintingStageEnd) {
                    childBox->paintChildrenWith(ctx);
                    ctx.m_paintingStage =
                        (PaintingStage)(ctx.m_paintingStage + 1);
                }

                if (overflowApplied) {
                    canvas->restore();
                    if (childBox->node() && childBox->node()->isElement()) {
                        Scrolling::paintScrollbars<Canvas*>(
                            childBox->node()->asElement()->rareMembers()
                                ? childBox->node()
                                      ->asElement()
                                      ->rareMembers()
                                      ->m_scrolling
                                : nullptr,
                            canvas, childBox->asFrameBlockBox(),
                            childBox->appliedOverflowX(),
                            childBox->appliedOverflowY());
                    }
                }

                canvas->restore();
            }
        } else {
            childBox->paintInlineContent(canvas, stage, dx, dy, memos);
        }

        dx -= cdx;
        dy -= cdy;
    }
}

void LineFormattingContext::markInlineBoxIndex(FrameBox* box)
{
    setInlineBoxIndex(box, m_inlineBoxIndex);
    m_inlineBoxIndex++;
}

static bool dontClear(int hasFloat, Frame* f)
{
    ClearValue clear = f->usedClear();
    return (clear == LeftClearValue && (hasFloat & HasLeft) == 0) ||
           (clear == RightClearValue && (hasFloat & HasRight) == 0) ||
           (clear == BothClearValue && hasFloat == HasNone);
}

bool LineFormattingContext::canInsertFloatingBox(FrameBox* f,
                                                 bool allowPendingFloatingBox)
{
    if (!allowPendingFloatingBox) {
        if (m_pendingFloatingBoxes.size() > 0) {
            return false;
        }
    }

    FloatingBoxLayoutContext* fbCtx =
        &m_floatingBoxLayoutContexts[m_floatingBoxLayoutContexts.size() - 1];

    if (f->usedClear() == NoneClearValue || dontClear(fbCtx->m_hasFloat, f)) {
    } else {
        makeFloatingBoxLayoutContextDueToClearIfNeeds(f);
    }

    LineBox* lineBox = currentLine();
    fbCtx =
        &m_floatingBoxLayoutContexts[m_floatingBoxLayoutContexts.size() - 1];

    return m_absPosition.y() + lineBox->y() + fbCtx->m_y >=
           m_layoutContext.lastTopLoc();
}

void LineFormattingContext::makeFloatingBoxLayoutContext(LayoutUnit yDiff)
{
    LayoutUnit oldLineBoxX = m_lineBoxX;
    LayoutUnit oldLineBoxWidth = m_lineBoxWidth;
    layoutLineBox(yDiff, 0);
    m_lineBoxX = oldLineBoxX;
    m_lineBoxWidth = oldLineBoxWidth;
    currentLine()->setX(m_lineBoxX);
    currentLine()->setWidth(m_lineBoxWidth);
}

void LineFormattingContext::makeFloatingBoxLayoutContextDueToClearIfNeeds(
    FrameBox* box)
{
    LayoutUnit clearedDistanceToFloatBottom =
        m_layoutContext.clearedDistanceToFloatBottom(
            m_absPosition.y() + m_lineBoxY, box->usedClear());

    if (clearedDistanceToFloatBottom == 0) {
        return;
    }

    makeFloatingBoxLayoutContext(clearedDistanceToFloatBottom);
}

void LineFormattingContext::insertPendingFloatingBoxes()
{
    bool onlyAllowBeforeCurrentLine = m_pendingInlineBoxes.size() > 0;

    auto iter = m_pendingFloatingBoxes.begin();
    while (iter != m_pendingFloatingBoxes.end()) {
        FrameBox* box = *iter;
        if ((m_pendingFloatingBoxNumsBeforeCurrentLine > 0 ||
             !onlyAllowBeforeCurrentLine) &&
            canInsertFloatingBox(box, true) &&
            canAppendToCurrentLine(box, box->outerWidth())) {
            insertFloatingBoxAndReLayoutLineBoxIfNeeds(box);

            iter = m_pendingFloatingBoxes.erase(iter);

            m_pendingFloatingBoxNumsBeforeCurrentLine--;
            if (m_pendingFloatingBoxNumsBeforeCurrentLine == SIZE_MAX) {
                m_pendingFloatingBoxNumsBeforeCurrentLine = 0;
            }

            continue;
        }

        break;
    }
}

void LineFormattingContext::insertAbsolutePositionedBoxes()
{
    LineBox* lineBox = currentLine();
    DirectionValue dir = m_block->style()->direction();
    FrameBox* firstInlineBox = lineBox->firstInlineBox();
    size_t nextInlineBoxIndex = SIZE_MAX;
    if (m_pendingInlineBoxes.size() > 0) {
        nextInlineBoxIndex = inlineBoxIndex((*m_pendingInlineBoxes.begin()));
    }

    auto iter = m_absolutePositionedBoxes.begin();

    while (iter != m_absolutePositionedBoxes.end()) {
        FrameBox* box = *iter;

        if (nextInlineBoxIndex != SIZE_MAX) {
            if (nextInlineBoxIndex < inlineBoxIndex(box)) {
                // Absolute positioned box can be located on the same line box
                // if it appeared earlier than the first inline box of
                // pending inline boxes.
                break;
            }
        }

        if (box->isBlockLevel(true)) {
            if (dir == DirectionValue::LtrDirectionValue) {
                box->setX(m_leftBoundary - m_absPosition.x() - m_lineBoxX);
            } else {
                box->setX(m_rightBoundary - m_absPosition.x() - m_lineBoxX);
            }

            if (firstInlineBox) {
                if (inlineBoxIndex(firstInlineBox) < inlineBoxIndex(box)) {
                    box->setY(lineBox->height());
                } else {
                    box->setY(0);
                }
            } else {
                box->setY(0);
            }
            lineBox->insertInlineBox(box);
            markAbsolutePositionedBoxLayoutParent(lineBox);
        } else {
            box->layoutParent()->asInlineBoxLayoutParentBox()->moveToNewLineBox(
                this, box, lineBox);
        }

        iter = m_absolutePositionedBoxes.erase(iter);
    }
}

void LineFormattingContext::layoutLineBox(LayoutUnit yDiff, LayoutUnit height)
{
    LineBox* lineBox = currentLine();
    m_lastLineHasFloatValue = HasNone;
    std::pair<LayoutUnit, LayoutUnit> boundaries =
        m_layoutContext.horizontalBoundaryBetweenFloatingBoxes(
            m_absPosition.y() + m_lineBoxY + yDiff, height, m_leftBoundary,
            m_rightBoundary);
    if (boundaries.first > m_leftBoundary) {
        m_lastLineHasFloatValue |= HasLeft;
        m_lineBoxX = boundaries.first - m_absPosition.x();
    } else {
        m_lineBoxX = m_leftBoundary - m_absPosition.x();
    }

    if (m_rightBoundary > boundaries.second) {
        m_lastLineHasFloatValue |= HasRight;
        m_lineBoxWidth = boundaries.second - m_leftBoundary;
    } else {
        m_lineBoxWidth = m_rightBoundary - m_leftBoundary;
    }
    m_lineBoxWidth -= (m_lineBoxX - m_leftBoundary + m_absPosition.x());

    lineBox->setX(m_lineBoxX);
    lineBox->setY(m_lineBoxY);
    lineBox->setWidth(m_lineBoxWidth);

    if (m_floatingBoxLayoutContexts.size() == 0) {
        m_floatingBoxLayoutContexts.emplace_back(m_lastLineHasFloatValue, yDiff,
                                                 m_lineBoxX, m_lineBoxWidth);
    } else {
        if (m_floatingBoxLayoutContexts[m_floatingBoxLayoutContexts.size() - 1]
                .m_y < yDiff) {
            m_floatingBoxLayoutContexts.emplace_back(
                m_lastLineHasFloatValue, yDiff, m_lineBoxX, m_lineBoxWidth);
        }
    }
}

void LineFormattingContext::insertFloatingBoxAndReLayoutLineBoxIfNeeds(
    FrameBox* box)
{
    FloatingBoxLayoutContext& fbCtx = *m_floatingBoxLayoutContexts.rbegin();
    // CSS 2.2 §9.5: a zero-height float still has a position, but a line
    // starting at its outer bottom does not wrap around it.
    bool affectsLine = box->outerHeight() > 0;
    LayoutUnit oldLineBoxX = m_lineBoxX;
    LayoutUnit x;
    if (box->usedFloating() == LeftFloatValue) {
        x = fbCtx.m_originalLineBoxX + fbCtx.m_accumulatedLeftFloatingBoxWidth +
            box->marginLeft();
        if (affectsLine) {
            fbCtx.m_hasFloat |= HasLeft;
            fbCtx.m_accumulatedLeftFloatingBoxWidth += box->outerWidth();
            if (fbCtx.m_y == 0 && box->outerWidth() > 0) {
                m_lineBoxX = fbCtx.m_originalLineBoxX +
                             fbCtx.m_accumulatedLeftFloatingBoxWidth;
            }
        }
    } else {
        LayoutUnit rightFloatX =
            fbCtx.m_originalLineBoxX + fbCtx.m_originalLineBoxWidth -
            fbCtx.m_accumulatedRightFloatingBoxWidth - box->outerWidth();
        LayoutUnit marginLeft = std::max(LayoutUnit(0), box->marginLeft());
        LayoutUnit marginRight = box->marginRight();
        if (marginRight < 0) {
            marginLeft = std::max(marginLeft, -marginRight - box->width());
        }

        x = rightFloatX + marginLeft;
        if (affectsLine) {
            fbCtx.m_hasFloat |= HasRight;
            fbCtx.m_accumulatedRightFloatingBoxWidth += box->outerWidth();
        }
    }

    if (affectsLine && fbCtx.m_y == 0 && box->outerWidth() > 0) {
        m_lineBoxWidth = fbCtx.m_originalLineBoxWidth -
                         fbCtx.m_accumulatedLeftFloatingBoxWidth -
                         fbCtx.m_accumulatedRightFloatingBoxWidth;
    }
    if (oldLineBoxX != m_lineBoxX) {
        reCacheFloatingBoxes(oldLineBoxX - m_lineBoxX);
    }
    box->setX(x - m_lineBoxX);
    box->setY(fbCtx.m_y + box->marginTop());
    currentLine()->insertInlineBox(box);
    m_layoutContext.registerFloatingBox(box);
}

// css-text-3 §7.2: the last line of the block and a line ending in a forced
// break take text-align-last; `auto` there means the text-align value, with
// justify falling back to start.
TextAlignValue LineFormattingContext::usedTextAlign(bool isLastLine)
{
    ComputedStyle* style = m_block->style();
    TextAlignValue textAlign = style->textAlign();
    if (!isLastLine) {
        return textAlign == JustifyAllTextAlignValue ? JustifyTextAlignValue
                                                     : textAlign;
    }
    switch (style->textAlignLast()) {
    case StartTextAlignLastValue:
        return StartTextAlignValue;
    case EndTextAlignLastValue:
        return EndTextAlignValue;
    case LeftTextAlignLastValue:
        return LeftTextAlignValue;
    case RightTextAlignLastValue:
        return RightTextAlignValue;
    case CenterTextAlignLastValue:
        return CenterTextAlignValue;
    case JustifyTextAlignLastValue:
        return JustifyTextAlignValue;
    case AutoTextAlignLastValue:
    // shortcut: match-parent is laid out as auto rather than as the parent's
    // text-align-last; resolve it from the parent style if pages need it.
    case MatchParentTextAlignLastValue:
        break;
    }
    if (textAlign == JustifyTextAlignValue) {
        return StartTextAlignValue;
    }
    return textAlign == JustifyAllTextAlignValue ? JustifyTextAlignValue
                                                 : textAlign;
}

// The count of word separators (U+0020, U+00A0) a box shows: the
// justification opportunities of inter-word justification (css-text-3 §7.4).
// A word never holds one, as the tokenizer splits words at white space and
// gives each no-break space a box of its own.
static size_t wordSeparatorCount(FrameBox* box)
{
    if (!box->isInlineTextBox()) {
        return 0;
    }
    StringView text = box->asInlineTextBox()->text();
    size_t count = 0;
    for (size_t i = 0; i < text.length(); i++) {
        char32_t c = text.charAt(i);
        if (c == ' ' || String::isNonBreakingSpace(c)) {
            count++;
        } else if (!String::isSpace(c)) {
            return 0;
        }
    }
    return count;
}

// Separators after the last content of the line hang or are removed, so
// they are no opportunities (css-text-3 §4.1.3, §7.4).
static void countJustificationOpportunities(InlineBoxLayoutParentBox* parent,
                                            size_t& count, size_t& trailing,
                                            LayoutUnit& trailingWidth)
{
    for (FrameBox* box : parent->boxes()) {
        if (!box->isNormalFlow()) {
            continue;
        }
        if (box->isInlineNonReplacedBox()) {
            countJustificationOpportunities(box->asInlineNonReplacedBox(),
                                            count, trailing, trailingWidth);
            continue;
        }
        if (size_t n = wordSeparatorCount(box)) {
            trailing += n;
            trailingWidth += box->width();
        } else if (!box->isInlineTextBox() ||
                   box->asInlineTextBox()->text().length()) {
            count += trailing;
            trailing = 0;
            trailingWidth = 0;
        }
    }
}

// Widens the first `count` separators so that they take `space` in all, and
// returns the width added to `parent`.
static LayoutUnit expandJustificationOpportunities(
    InlineBoxLayoutParentBox* parent, size_t count, LayoutUnit space,
    size_t& done)
{
    LayoutUnit added;
    for (FrameBox* box : parent->boxes()) {
        if (done == count) {
            break;
        }
        if (!box->isNormalFlow()) {
            continue;
        }
        LayoutUnit extra;
        if (box->isInlineNonReplacedBox()) {
            extra = expandJustificationOpportunities(
                box->asInlineNonReplacedBox(), count, space, done);
        } else if (size_t n = wordSeparatorCount(box)) {
            n = std::min(n, count - done);
            LayoutUnit before, after;
            before.setRawValue(static_cast<long long>(space.rawValue()) *
                               static_cast<long long>(done) /
                               static_cast<long long>(count));
            done += n;
            after.setRawValue(static_cast<long long>(space.rawValue()) *
                              static_cast<long long>(done) /
                              static_cast<long long>(count));
            extra = after - before;
        }
        box->setWidth(box->width() + extra);
        added += extra;
    }
    return added;
}

// Distributes the free space of the line among its justification
// opportunities; returns whether any was widened.
bool LineFormattingContext::justifyLine(LineBox* line)
{
    // shortcut: inter-character is laid out as inter-word; split text into
    // typographic character units once pages need it.
    if (m_block->style()->textJustify() == NoneTextJustifyValue) {
        return false;
    }
    size_t count = 0, trailing = 0;
    LayoutUnit trailingWidth;
    countJustificationOpportunities(line, count, trailing, trailingWidth);
    LayoutUnit space =
        m_lineBoxWidth - m_currentLineWidth + trailingWidth - m_textIndentWidth;
    if (!count || space <= 0) {
        return false;
    }
    size_t done = 0;
    expandJustificationOpportunities(line, count, space, done);
    m_currentLineWidth += space;
    return true;
}

LayoutUnit LineFormattingContext::offsetApplyingTextAlign(
    TextAlignValue textAlign)
{
    DirectionValue direction = m_block->style()->direction();
    LayoutUnit offset;

    if (textAlign == LeftTextAlignValue ||
        (textAlign == StartTextAlignValue && direction == LtrDirectionValue) ||
        (textAlign == EndTextAlignValue && direction == RtlDirectionValue)) {
        if (direction == LtrDirectionValue) {
            offset = m_textIndentWidth;
        } else {
            if (m_lineBoxWidth - m_currentLineWidth > m_textIndentWidth) {
                offset = 0;
            } else {
                offset =
                    (m_lineBoxWidth - m_currentLineWidth - m_textIndentWidth);
            }
        }
    } else if (textAlign == TextAlignValue::RightTextAlignValue ||
               (textAlign == StartTextAlignValue &&
                direction == RtlDirectionValue) ||
               (textAlign == EndTextAlignValue &&
                direction == LtrDirectionValue)) {
        if (direction == LtrDirectionValue) {
            if (m_lineBoxWidth - m_currentLineWidth > m_textIndentWidth) {
                offset = (m_lineBoxWidth - m_currentLineWidth);
            } else {
                offset = m_textIndentWidth;
            }
        } else {
            offset = (m_lineBoxWidth - m_currentLineWidth - m_textIndentWidth);
        }
    } else {
        STARFISH_ASSERT(textAlign == TextAlignValue::CenterTextAlignValue);
        if (direction == LtrDirectionValue) {
            if (m_lineBoxWidth - m_currentLineWidth > m_textIndentWidth) {
                offset =
                    (m_lineBoxWidth - m_currentLineWidth + m_textIndentWidth) /
                    2;
            } else {
                offset = m_textIndentWidth;
            }
        } else {
            if (m_lineBoxWidth - m_currentLineWidth > m_textIndentWidth) {
                offset =
                    (m_lineBoxWidth - m_currentLineWidth - m_textIndentWidth) /
                    2;
            } else {
                offset =
                    (m_lineBoxWidth - m_currentLineWidth - m_textIndentWidth);
            }
        }
    }

    return offset;
}

bool LineFormattingContext::computeHorizontalProperties(bool isLastLine)
{
    LineBox* back = m_block->m_lineBoxes.back();
    DirectionValue direction = m_block->style()->direction();
    TextAlignValue textAlign = usedTextAlign(isLastLine);
    bool justified = false;
    if (textAlign == JustifyTextAlignValue) {
        // Before bidi reordering, which copies widths into the split boxes.
        justified = justifyLine(back);
        // A justified line is full but for hanging white space, so it is
        // aligned to start; content that cannot be stretched is aligned as
        // text-align-all says (css-text-3 §7.4), start if that is justify.
        TextAlignValue all = m_block->style()->textAlign();
        textAlign = justified || all == JustifyTextAlignValue ||
                            all == JustifyAllTextAlignValue
                        ? StartTextAlignValue
                        : all;
    }

    if (m_currentLanguageDirection.isMixed()) {
        resolveBidi(direction, back->boxes());
    }
    m_currentLayoutParent->setLeftMBPs(this);
    m_currentLayoutParent->setRightMBPs(this);

    back->setX(m_lineBoxX);
    back->setWidth(m_lineBoxWidth);
    LayoutUnit offset = offsetApplyingTextAlign(textAlign);
    back->layoutInlineBoxes(this, offset);
    return justified;
}

LayoutUnit LineFormattingContext::distanceToNextLineBox(FrameLineBreak* br,
                                                        bool hasMoreInlineBoxes)
{
    LineBox* lineBox = currentLine();
    STARFISH_ASSERT(lineBox != nullptr);
    LayoutUnit distance = lineBox->height();
    FloatingBoxLayoutContext& fbCtx = (*m_floatingBoxLayoutContexts.rbegin());

    if (fbCtx.m_hasFloat != HasNone) {
        if (br != nullptr) {
            distance = std::max(
                distance, m_layoutContext.clearedDistanceToFloatBottom(
                              m_absPosition.y() + m_lineBoxY, br->usedClear()));
            lineBox->setHeight(distance);
        } else {
            if (m_currentLineWidth == 0) {
                distance = m_layoutContext.nextDistanceToFloatBottom(
                    m_absPosition.y() + m_lineBoxY, distance);
            }
        }
    }

    if (!hasMoreInlineBoxes && distance == 0 &&
        m_pendingFloatingBoxes.size() > 0) {
        // if there are only pending float box and the height which y diff for
        // the next linebox is zero, then it goes infinite loop. It happens
        // because 2 things. First, the rule that float box can't be inserted
        // into the line box when the last top position of float box whose
        // direction is the same with the direction of float box we are trying
        // to insert. Second, this kind of float box can't be detected by using
        // current y position of line box and its height.
        LayoutUnit curYPos = m_absPosition.y() + m_lineBoxY;
        LayoutUnit yToPos = m_layoutContext.lastTopLoc();
        distance = yToPos - curYPos;
    }

    return distance;
}

template <typename Iter>
void LineFormattingContext::sortInlineBoxes(Iter& iter)
{
    std::sort(iter.begin(), iter.end(), [&](FrameBox* a, FrameBox* b) {
        return inlineBoxIndex(a) > inlineBoxIndex(b);
    });
}

void LineFormattingContext::removeAllInlineBoxes()
{
    LineBox* lineBox = currentLine();
    auto iter = lineBox->boxes().begin();

    bool hasAlreadyPendingInlineBoxes = (m_pendingInlineBoxes.size() > 0);
    size_t index = 0;

    while (iter != lineBox->boxes().end()) {
        FrameBox* box = *iter;
        if (box->isFloating()) {
            iter++;
            continue;
        } else if (box->isAbsolutePositioned()) {
            unMarkAbsolutePositionedBoxLayoutParent(lineBox);
        }

        // already its x, y positions are somehow determined, so we have to
        // reset the values.
        box->setX(0);
        box->setY(0);
        if (!hasAlreadyPendingInlineBoxes) {
            m_pendingInlineBoxes.push_back(box);
        } else {
            m_pendingInlineBoxes.insert(m_pendingInlineBoxes.begin() + index,
                                        box);
            index++;
        }

        iter = lineBox->boxes().erase(iter);
    }

    if (m_block->style()->direction() == RtlDirectionValue) {
        // Bidi reordering may have left the removed boxes in visual order.
        // They are laid out again from the front, so they go back to the
        // order they were first inserted in.
        std::sort(m_pendingInlineBoxes.begin(), m_pendingInlineBoxes.end(),
                  [&](FrameBox* a, FrameBox* b) {
                      return inlineBoxIndex(a) < inlineBoxIndex(b);
                  });
        sortInlineBoxes(lineBox->boxes());
    }

#ifndef NDEBUG
    iter = lineBox->boxes().begin();
    // LineBox should only contain floating boxes.
    STARFISH_ASSERT(
        std::all_of(lineBox->boxes().cbegin(), lineBox->boxes().cend(),
                    [](FrameBox* box) { return box->isFloating(); }));

    // Pending inline boxes should be put by the order as they were initially
    // inserted into the line box.
    size_t lastInlineboxIndex = SIZE_MAX;
    STARFISH_ASSERT(std::all_of(m_pendingInlineBoxes.begin(),
                                m_pendingInlineBoxes.end(), [&](FrameBox* box) {
                                    if (lastInlineboxIndex != SIZE_MAX) {
                                        return inlineBoxIndex(box) >
                                               lastInlineboxIndex;
                                    }
                                    lastInlineboxIndex = inlineBoxIndex(box);
                                    return true;
                                }));
#endif
}

// CSS Text's emergency wrap opportunities occur between typographic
// character units. ICU supplies extended grapheme boundaries in UTF-16;
// layout indexes the original String by code point.
class GraphemeBoundaries {
public:
    explicit GraphemeBoundaries(const StringView& text)
        : m_start(text.start())
        , m_length(text.length())
        , m_isASCII(text.bufferAccessData().hasASCIIData())
    {
        // ASCII word tokens have a break between each pair of characters.
        if (m_isASCII) {
            return;
        }

        const auto data = text.bufferAccessData();
        UTF16StringDataNonGCStd utf16;
        const char16_t* buffer;
        size_t length;
        if (data.bufferDataKind == StringBufferAccessData::BMPData) {
            buffer = data.utf16Data();
            length = data.length;
        } else {
            utf16 = text.toUTF16NonGCString();
            buffer = utf16.data();
            length = utf16.size();
        }

        if (length <= INT32_MAX) {
            UErrorCode status = U_ZERO_ERROR;
            auto closeIterator = [](UBreakIterator* iterator) {
                ubrk_close(iterator);
            };
            std::unique_ptr<UBreakIterator, decltype(closeIterator)> iterator(
                ubrk_open(UBRK_CHARACTER, "", buffer,
                          static_cast<int32_t>(length), &status),
                closeIterator);
            if (U_SUCCESS(status)) {
                size_t index = 0;
                int32_t offset = 0;
                int32_t boundary;
                while ((boundary = ubrk_next(iterator.get())) != UBRK_DONE) {
                    while (offset < boundary) {
                        offset += data.charAt(index++) > 0xFFFF ? 2 : 1;
                    }
                    m_ends.push_back(m_start + index);
                }
                return;
            }
        }

        // Keep the range intact if ICU cannot segment it.
        m_ends.push_back(text.end());
    }

    size_t count() const
    {
        return m_isASCII ? m_length : m_ends.size();
    }

    size_t endAt(size_t index) const
    {
        return m_isASCII ? m_start + index + 1 : m_ends[index];
    }

private:
    size_t m_start;
    size_t m_length;
    bool m_isASCII;
    std::vector<size_t> m_ends;
};

bool LineBox::clampJustifiedText(String* ellipsis)
{
    auto* style = layoutParent()->style();
    auto alignment = style->textAlign();
    auto& children = boxes();
    if ((alignment != JustifyTextAlignValue &&
         alignment != JustifyAllTextAlignValue) ||
        style->textJustify() == NoneTextJustifyValue || children.empty() ||
        !std::all_of(children.begin(), children.end(), [](FrameBox* box) {
            return box->isInlineTextBox() &&
                   box->asInlineTextBox()->charDirection() !=
                       CharDirection::Rtl;
        })) {
        return false;
    }

    // CSS Overflow 4 measures the ellipsis together with the surviving text
    // for justification. Recover the advances of the plain text runs first.
    LayoutUnit removedExpansion;
    for (auto* child : children) {
        child->moveX(-removedExpansion);
        if (wordSeparatorCount(child)) {
            auto advance = child->style()->font()->measureText(
                child->asInlineTextBox()->text());
            removedExpansion += child->width() - advance;
            child->setWidth(advance);
        }
    }

    while (true) {
        auto* last = children.back()->asInlineTextBox();
        auto* font = last->style()->font();
        StringView text = last->text();
        if (wordSeparatorCount(last)) {
            text.setEnd(text.start());
        }
        auto available =
            contentWidth() - last->x() - font->measureText(ellipsis);
        if (text.length() && font->measureText(text) > available) {
            GraphemeBoundaries boundaries(text);
            auto remaining = boundaries.count();
            do {
                --remaining;
                text.setEnd(remaining ? boundaries.endAt(remaining - 1)
                                      : text.start());
            } while (remaining && font->measureText(text) > available);
        }

        if (text.length() || children.size() == 1) {
            last->setText(text.substring()->concat(ellipsis));
            last->setWidth(font->measureText(last->text()));
            break;
        }
        children.pop_back();
    }

    size_t count = 0;
    size_t trailing = 0;
    LayoutUnit trailingWidth;
    countJustificationOpportunities(this, count, trailing, trailingWidth);
    auto* last = children.back();
    auto space = contentWidth() - last->x() - last->width();
    if (count && space > 0) {
        size_t done = 0;
        expandJustificationOpportunities(this, count, space, done);
        LayoutUnit expansion;
        for (auto* child : children) {
            child->moveX(expansion);
            if (wordSeparatorCount(child)) {
                expansion +=
                    child->width() - child->style()->font()->measureText(
                                         child->asInlineTextBox()->text());
            }
        }
    }
    return true;
}

void LineFormattingContext::insertPendingInlineBoxes()
{
    auto iter = m_pendingInlineBoxes.begin();

    while (iter != m_pendingInlineBoxes.end()) {
        FrameBox* box = *iter;
        STARFISH_ASSERT(box->isNormalFlow() || box->isAbsolutePositioned());

        if (!(m_currentLineWidth == 0 && isCollapsibleWhiteSpace(box))) {
            // TODO: consider if continuous box can form a word, these
            // should be on the same line
            if (box->isAbsolutePositioned()) {
                handleAbsoluteBox(box, true, false);
            } else {
                if (!canAppendToCurrentLine(box, box->outerWidth())) {
                    if (!breakableWord(box)) {
                        break;
                    }
                    if (auto prefix =
                            splitInlineTextBox(box->asInlineTextBox())) {
                        insertInlineBox(prefix.value());
                        break;
                    }
                    if (m_currentLineWidth != 0 ||
                        hasFloatingBoxAlreadyInLineBox(box)) {
                        break;
                    }
                }

                insertInlineBox(box);
            }
        }

        iter = m_pendingInlineBoxes.erase(iter);
        continue;
    }
}

// NOTE When word-wrap value is break-word or anywhere, we do not concat word
// TODO Support word concat for break-word and anywhere word-wrap values
static bool canConcatWordIn(FrameBlockBox* block,
                            InlineBoxLayoutParentBox* parent)
{
    ComputedStyle* style =
        parent->isLineBox() ? block->style() : parent->style();
    return style->wordWrap() == NormalWordWrapValue;
}

void LineFormattingContext::updateCurrentLayoutParent(Frame* parent)
{
    m_currentLayoutParent = parent->asInlineBoxLayoutParentBox();
    if (m_currentLayoutParent->isLineBox() ||
        !hasIsolateBidiContent(m_currentLayoutParent->style())) {
        m_currentLanguageDirection = m_languageDirections[m_block];
    } else {
        m_currentLanguageDirection =
            m_languageDirections[m_currentLayoutParent->asInlineNonReplacedBox()
                                     ->origin()];
    }

    m_canConcatWord = canConcatWordIn(m_block, m_currentLayoutParent);
}

void LineFormattingContext::resetLineBox()
{
    LineBox* lineBox;
    if (m_layoutContext.hasItemInLineBoxPool()) {
        lineBox = new (m_layoutContext.takeFromLineBoxPool()) LineBox(m_block);
    } else {
        lineBox = new LineBox(m_block);
    }
    m_block->m_lineBoxes.push_back(lineBox);
    m_floatingBoxLayoutContexts.clear();
    layoutLineBox(0, 0);
    m_currentLineWidth = 0;
    if (m_pendingInlineBoxes.size() == 0) {
        m_pendingFloatingBoxNumsBeforeCurrentLine =
            m_pendingFloatingBoxes.size();
    }
    m_isPendingBreakLine = false;
    m_endsWithForcedBreak = false;
    m_isSoftHyphenAtLast = false;
    m_isWhiteSpaceAtLast = true;
    m_isSoftWrapOpportunityAtLast = false;
    m_floatingBoxesSizeBeforeCurrentLine = m_layoutContext.floatingBoxesSize();
}

void LineFormattingContext::reCacheFloatingBoxes(LayoutUnit xDiff)
{
    LineBox* back = currentLine();

    back->setX(m_lineBoxX);

    for (size_t i = 0; i < back->boxes().size(); i++) {
        FrameBox* childBox = back->boxes()[i];
        if (childBox->isNormalFlow()) {
            continue;
        } else if (childBox->isAbsolutePositioned()) {
            continue;
        } else {
            STARFISH_ASSERT(childBox->isFloating());
            childBox->moveX(xDiff);
        }
    }

    m_layoutContext.reCacheFloatingBoxes(m_floatingBoxesSizeBeforeCurrentLine);
}

bool LineFormattingContext::isAnyOfInlineBoxesCollidedWithFloatingBoxes()
{
    LineBox* lineBox = currentLine();
    auto iter = lineBox->boxes().begin();

    while (iter != lineBox->boxes().end()) {
        if ((*iter)->isFloating()) {
            iter++;
            continue;
        }

        FrameBox* box = *iter;

        // Check boundary as if inline boxes are not vertical aligned yet, so we
        // don't consider box->y() here.
        if (m_layoutContext.isCollidedWithFloatingBoxes(
                LayoutLocation(m_absPosition.x() + m_lineBoxX + box->x(),
                               m_absPosition.y() + m_lineBoxY),
                box, m_leftBoundary, m_rightBoundary)) {
            return true;
        }

        iter++;
    }

    return false;
}

void LineFormattingContext::finishLineForLineBox(FrameLineBreak* br,
                                                 bool isLastLine)
{
    LineBox* back = currentLine();
    computeVerticalProperties(back, br != nullptr);
    LayoutUnit height = back->height();

    FloatingBoxLayoutContext& fbCtx = *m_floatingBoxLayoutContexts.begin();
    if (fbCtx.m_hasFloat != HasNone && m_pendingFloatingBoxes.size() > 0 &&
        height > 0) {
        LayoutUnit nextDistanceToFloatBottom =
            m_layoutContext.nextDistanceToFloatBottom(
                m_absPosition.y() + m_lineBoxY, 0);
        FloatingBoxLayoutContext* lastFbCtx =
            &(*m_floatingBoxLayoutContexts.rbegin());
        if (nextDistanceToFloatBottom != 0 &&
            height > nextDistanceToFloatBottom &&
            nextDistanceToFloatBottom > lastFbCtx->m_y) {
            makeFloatingBoxLayoutContext(nextDistanceToFloatBottom);
            insertPendingFloatingBoxes();
            removeAllInlineBoxes();
            m_currentLineWidth = 0;
            insertPendingInlineBoxes();

            finishLineForLineBox(br, isLastLine);
            return;
        }
    }

    back->removeDanglingSpace(this);
    // Should check if there has enough space for pending block box due to
    // removing white space from above function `removeDanglingSpaceFromLine`
    insertPendingFloatingBoxes();
    back->coordinateVerticalProperties(this, 0);
    bool justified = computeHorizontalProperties(
        br || m_endsWithForcedBreak ||
        (isLastLine && m_pendingInlineBoxes.empty()));
    registerInlineContent(back, br);

    if (m_layoutContext.isCollidedWithFloatingBoxes(
            LayoutLocation(m_absPosition.x() + m_lineBoxX,
                           m_absPosition.y() + m_lineBoxY),
            back, m_leftBoundary, m_rightBoundary)) {
        if (isAnyOfInlineBoxesCollidedWithFloatingBoxes()) {
            removeAllInlineBoxes();
            LayoutUnit oldLineBoxX = m_lineBoxX;
            layoutLineBox(0, height);
            if (oldLineBoxX != m_lineBoxX) {
                reCacheFloatingBoxes(oldLineBoxX - m_lineBoxX);
            }
            m_currentLineWidth = 0;
            insertPendingInlineBoxes();

            finishLineForLineBox(br, isLastLine);
            return;
        }
    }

    insertAbsolutePositionedBoxes();
    // A merged box would draw its text with no room at the widened
    // separators.
    if (!justified) {
#ifdef STARFISH_ENABLE_TEST
        if (!(getenv("PIXEL_TEST") && strlen(getenv("PIXEL_TEST")))) {
            back->mergeInlineTextBoxes(this);
        }
#else
        back->mergeInlineTextBoxes(this);
#endif
    }

    LayoutUnit yDiff = distanceToNextLineBox(
        br, !isLastLine || m_pendingInlineBoxes.size() > 0);
    m_lineBoxY += yDiff;

    if (isLastLine) {
        STARFISH_ASSERT(m_absolutePositionedBoxes.size() == 0 ||
                        m_pendingInlineBoxes.size() > 0);
        if (m_pendingInlineBoxes.size() > 0 ||
            m_pendingFloatingBoxes.size() > 0) {
            breakLineForLineBox(nullptr, isLastLine, true);
        }
    }
}

void LineFormattingContext::breakLineForLineBox(FrameLineBreak* br,
                                                bool isLastLine,
                                                bool skipFinishLine)
{
    if (!skipFinishLine) {
        finishLineForLineBox(br, isLastLine);
    }

    if (m_currentLineWidth > 0 || br != nullptr) {
        m_textIndentWidth = 0;
    }
    resetLineBox();
    if (m_currentLayoutParent->isLineBox()) {
        updateCurrentLayoutParent(currentLine());
    }

    insertPendingFloatingBoxes();
    insertPendingInlineBoxes();

    if (m_pendingInlineBoxes.size() > 0) {
        breakLineForLineBox(nullptr, isLastLine, false);
    } else if (isLastLine) {
        finishLineForLineBox(nullptr, isLastLine);
    }
}

bool PreferredWidthContext::canInsertFloatingBox(Frame* f)
{
    return (f->usedClear() == NoneClearValue || dontClear(m_hasFloat, f));
}

bool PreferredWidthContext::canAppendToCurrentLineBox(LayoutUnit width)
{
    LayoutUnit remainingWidth =
        (m_remainingWidth - m_currentLineWidth - m_unprocessedStartingMBPWidth -
         m_textIndentWidth);
    return width <= remainingWidth;
}

bool PreferredWidthContext::canAppendToCurrentLine(LayoutUnit width)
{
    return (!hasFloatingBoxAlreadyInLineBox() && m_currentLineWidth == 0) ||
           canAppendToCurrentLineBox(width);
}

bool LineFormattingContext::canAppendToCurrentLineBox(FrameBox* f,
                                                      LayoutUnit width)
{
    if (f->isFloating()) {
        FloatingBoxLayoutContext& fbCtx = *m_floatingBoxLayoutContexts.rbegin();
        LayoutUnit remainedWidth = fbCtx.m_originalLineBoxWidth -
                                   fbCtx.m_accumulatedLeftFloatingBoxWidth -
                                   fbCtx.m_accumulatedRightFloatingBoxWidth;

        // if (there is no float left and right boxes side &&
        // there is no content in linebox) {
        // we should insert float box into linebox
        // }
        if (m_currentLineWidth == 0 &&
            (m_block->contentWidth() == fbCtx.m_originalLineBoxWidth) &&
            fbCtx.m_accumulatedLeftFloatingBoxWidth == 0 &&
            fbCtx.m_accumulatedRightFloatingBoxWidth == 0) {
            return true;
        } else if (fbCtx.m_y == 0) {
            return width <= (remainedWidth - m_currentLineWidth -
                             m_unprocessedStartingMBPWidth);
        } else {
            return width <= remainedWidth;
        }
    } else {
        LayoutUnit remainingWidth =
            (m_lineBoxWidth - m_currentLineWidth -
             m_unprocessedStartingMBPWidth - m_textIndentWidth);
        LayoutUnit ws = wordSpacing(f, m_currentLayoutParent);
        bool ret = (width + ws) <= remainingWidth;

        if (!ret && f->isInlineTextBox()) {
            InlineTextBox* itb = f->asInlineTextBox();
            if (isWhiteSpace(itb->textRun())) {
                String* str = itb->textRun().m_stringView.originalString();
                if (str != String::spaceString) {
                    // NonCollapsibleWhiteSpace
                    itb->setWidth(itb->width() - (width - remainingWidth));
                    return true;
                }
            }
        }

        return ret;
    }
}

bool LineFormattingContext::hasFloatingBoxAlreadyInLineBox(Frame* f)
{
    if (f->isFloating()) {
        FloatingBoxLayoutContext& fbCtx =
            (*m_floatingBoxLayoutContexts.rbegin());
        return fbCtx.m_hasFloat != HasNone;
    } else {
        FloatingBoxLayoutContext& fbCtx =
            (*m_floatingBoxLayoutContexts.begin());
        return fbCtx.m_hasFloat != HasNone;
    }
}

bool LineFormattingContext::breakableWord(FrameBox* box) const
{
    return isWord(box) && !m_canConcatWord &&
           (box->asInlineTextBox()->text().length() > 1);
}

bool LineFormattingContext::shouldWrapLines(Frame* f, Frame* layoutParent)
{
    if ((f->isFrameText() || f->isInlineTextBox()) &&
        f->Frame::style()->parentIsBoxless()) {
        // Text under a `display: contents` element wraps per that element's
        // `white-space`, which its own style carries (css-text-3: the
        // property applies to text); the layout parent's value would be the
        // box parent's. Everywhere else the layout parent decides, as it does
        // for a textarea's inner editor whose box overrides the text's value.
        return f->shouldWrapLines();
    }
    if (layoutParent->isLineBox()) {
        return m_block->shouldWrapLines();
    }
    return layoutParent->shouldWrapLines();
}

// TODO: when concatenating word, we should check if word to concatenate
// is shouldWrapLines.
bool LineFormattingContext::canAppendToCurrentLine(FrameBox* box,
                                                   LayoutUnit width)
{
    // A soft wrap opportunity of text that wraps allows a break even before
    // text that does not (css-text-3 §5.1).
    bool wrapLine = box->isFloating() || m_isSoftWrapOpportunityAtLast ||
                    shouldWrapLines(box, box->layoutParent());
    return (!hasFloatingBoxAlreadyInLineBox(box) && m_currentLineWidth == 0 &&
            !breakableWord(box)) ||
           !wrapLine || canAppendToCurrentLineBox(box, width);
}

void LineFormattingContext::handleSoftHyphenate(bool hyphenateOnLine)
{
    if (!m_isSoftHyphenAtLast) {
        return;
    }

    // It can behave different depending on the language.
    // Please refer to http://unicode.org/reports/tr14/#SoftHyphen
    InlineBoxLayoutParentBox* parent;
    if (isWordProcessing()) {
        parent = (*m_word.boxes().begin())
                     ->layoutParent()
                     ->asInlineBoxLayoutParentBox();
    } else {
        parent = m_currentLayoutParent;
    }
    InlineTextBox* itb = (*parent->boxes().rbegin())->asInlineTextBox();
    const StringView& sv = itb->textRun().m_stringView;
    size_t start = sv.start();
    size_t end = sv.end();
    STARFISH_ASSERT(isSoftHyphen(sv.originalString()->charAt(end - 1)));
    StringBuilder builder;
    builder.appendSubString(sv.originalString(), start, end - 1);
    if (hyphenateOnLine) {
        builder.appendChar((char32_t)0x2010);
    }
    String* newStr = builder.finalize();
    itb->setText(newStr);
    LayoutUnit width = itb->width();
    itb->setWidth(itb->style()->font()->measureText(
        itb->asInlineTextBox()->textRun().m_stringView));
    itb->setHeight(itb->style()->font()->metrics().m_fontHeight);
    m_currentLineWidth += itb->width() - width;
    m_isSoftHyphenAtLast = false;
}

void LineFormattingContext::insertWord(Frame* next)
{
    if (!isWordProcessing()) {
        handleSoftHyphenate(false);
        return;
    }

    STARFISH_ASSERT(m_canConcatWord);
    // Collapsible white space ending the word hangs (css-text-3 §4.1.3).
    LayoutUnit width = m_word.width();
    for (auto it = m_word.boxes().rbegin();
         it != m_word.boxes().rend() && isCollapsibleWhiteSpace(*it); it++) {
        width -= (*it)->outerWidth();
    }
    if (canAppendToCurrentLine(m_word.boxes()[0], width)) {
        handleSoftHyphenate(false);
        auto& boxes = m_word.boxes();
        auto iter = boxes.begin();
        GCVector<FrameBox*> floats;
        updateCurrentLayoutParent(boxes[0]->layoutParent());

        while (true) {
            FrameBox* box = nullptr;
            if (iter != boxes.end()) {
                box = *iter;
            }

            while (m_currentLayoutParent->isInlineNonReplacedBox()) {
                if (iter != boxes.end()) {
                    InlineBoxLayoutParentBox* layoutParent =
                        box->layoutParent()->asInlineBoxLayoutParentBox();
                    if (!layoutParent->isLineBox() &&
                        layoutParent->asInlineNonReplacedBox()->origin() ==
                            m_currentLayoutParent->asInlineNonReplacedBox()
                                ->origin()) {
                        break;
                    }
                } else if (next) {
                    Frame* parent = next->parent();
                    if (parent->isFrameInline() &&
                        parent->asFrameInline() ==
                            m_currentLayoutParent->asInlineNonReplacedBox()
                                ->origin()) {
                        break;
                    }
                }

                finishLineForInlineNonReplacedBox(nullptr, true);
                updateCurrentLayoutParent(
                    m_currentLayoutParent->layoutParent());
                if (m_currentLayoutParent->isLineBox()) {
                    break;
                }
            }

            if (!box) {
                break;
            }

            if (box->isInlineNonReplacedBox()) {
                m_currentLayoutParent->insertInlineBox(box);
                if (m_currentLayoutParent->isLineBox()) {
                    markInlineBoxIndex(box);
                }
                updateCurrentLayoutParent(box);
            } else {
                if (box->isAbsolutePositioned()) {
                    handleAbsoluteBox(box, true, true);
                } else if (box->isFloating()) {
                    floats.push_back(box);
                } else {
                    insertInlineBox(box);
                    markInlineBoxIndex(box);
                }
            }

            iter++;
        }

        m_word.clear();
        for (FrameBox* f : floats) {
            tryInsertFloatingBox(f);
        }
    } else {
        if (isFirstLineBox() && m_block->node() &&
            m_block->node()->style()->seenPseudoElement(
                PseudoElementType::PseudoElementFirstLine)) {
            m_word.unmarkFirstLine();
        }

        handleSoftHyphenate(true);

        auto& boxes = m_word.boxes();
        updateCurrentLayoutParent(boxes[0]->layoutParent());
        breakLine(nullptr);
        boxes[0]->setLayoutParent(m_currentLayoutParent);
        insertWord(next);
    }
}

LayoutUnit LineFormattingContext::wordSpacing(
    FrameBox* box, InlineBoxLayoutParentBox* parentBox)
{
    if (box->isInlineTextBox() &&
        (isWhiteSpace(box->asInlineTextBox()->textRun()) ||
         String::isNonBreakingSpace(
             box->asInlineTextBox()->text().charAt(0)))) {
        if (parentBox->isLineBox()) {
            return m_block->style()->usedSpacing(
                m_block->style()->wordSpacing(),
                m_block->nearstNotAnonymousNode());
        } else {
            return parentBox->style()->usedSpacing(
                parentBox->style()->wordSpacing(),
                parentBox->nearstNotAnonymousNode());
        }
    }
    return 0;
}

LayoutUnit PreferredWidthContext::wordSpacing(const TextToken& token)
{
    int cnt = 0;
    for (size_t i = token.m_start; i < token.m_end; i++) {
        if (String::isSpace(token.m_frameText->text()->charAt(i)) ||
            String::isNonBreakingSpace(token.m_frameText->text()->charAt(i))) {
            cnt++;
        }
    }

    ComputedStyle* style = token.m_frameText->parent()->style();
    return cnt * style->usedSpacing(
                     style->wordSpacing(),
                     token.m_frameText->parent()->nearstNotAnonymousNode());
}

void LineFormattingContext::insertInlineBox(FrameBox* box)
{
    m_isSoftWrapOpportunityAtLast = false;
    m_currentLayoutParent->insertInlineBox(box);
    if (m_currentLayoutParent->isInlineNonReplacedBox()) {
        InlineNonReplacedBox* self =
            m_currentLayoutParent->asInlineNonReplacedBox();
        self->setWidth(self->width() + box->outerWidth());
        self->processStartingMBP(this);
    }

    m_currentLineWidth +=
        (box->outerWidth() + wordSpacing(box, m_currentLayoutParent));
    setIsWhiteSpaceAtLast(isCollapsibleWhiteSpace(box));
}

Optional<InlineTextBox*> LineFormattingContext::splitInlineTextBox(
    InlineTextBox* textBox)
{
    StringView text = textBox->text();
    GraphemeBoundaries boundaries(text);
    if (boundaries.count() < 2) {
        return NullOption;
    }

    LayoutUnit remainingWidth =
        (m_lineBoxWidth - m_currentLineWidth - m_unprocessedStartingMBPWidth -
         m_textIndentWidth);
    auto font = textBox->style()->font();
    StringView prefix(text);
    LayoutUnit prefixWidth;
    // The whole word already overflowed. If no prefix fits, keep the first
    // cluster intact and let it overflow so that layout makes progress.
    for (size_t i = boundaries.count() - 1; i > 0; --i) {
        prefix.setEnd(boundaries.endAt(i - 1));
        prefixWidth = font->measureText(prefix);
        if (prefixWidth <= remainingWidth) {
            break;
        }
    }

    auto prefixBox = new InlineTextBox(textBox);
    prefixBox->setLayoutParent(m_currentLayoutParent);
    prefixBox->setText(prefix);
    prefixBox->setWidth(prefixWidth);
    prefixBox->setHeight(font->metrics().m_fontHeight);

    StringView suffix(text);
    suffix.setStart(prefix.end());
    textBox->setText(suffix);
    textBox->setWidth(font->measureText(suffix));
    return prefixBox;
}

void LineFormattingContext::tryInsertInlineBox(FrameBox* box)
{
    // NOTE When word-wrap value is break-word, we do not concat word
    // TODO Support word concat for break-word word-wrap value
    // White space reaching here while a word is pending does not wrap, so it
    // goes on with the word.
    if (m_canConcatWord && (isWord(box) || isWordProcessing())) {
        m_word.concat(box);
        setIsWhiteSpaceAtLast(isCollapsibleWhiteSpace(box));
        return;
    }

    STARFISH_ASSERT(m_word.isEmpty());

    if (isForcedNewLine(box)) {
        m_endsWithForcedBreak = true;
        if (box->shouldPreserveWhiteSpaces() && box->shouldWrapLines()) {
            if (m_isPendingBreakLine) {
                breakLine(nullptr);
            } else {
                if (m_currentLayoutParent->boxes().size() == 0) {
                    m_isPendingBreakLine = true;
                } else {
                    breakLine(nullptr);
                }
            }
        } else {
            m_isPendingBreakLine = true;
        }
    } else {
        if (!canAppendToCurrentLine(box, box->outerWidth())) {
            if (isCollapsibleWhiteSpace(box)) {
                m_isPendingBreakLine = true;
                return;
            }

            if (breakableWord(box)) {
                if (m_currentLineWidth != 0) {
                    breakLine(nullptr);
                    tryInsertInlineBox(box);
                    return;
                }

                if (auto prefix = splitInlineTextBox(box->asInlineTextBox())) {
                    insertInlineBox(prefix.value());
                    markInlineBoxIndex(prefix.value());
                    breakLine(nullptr);
                    tryInsertInlineBox(box);
                    return;
                }

                // Like a single code point, a single cluster can overflow an
                // empty line if no float is narrowing it.
                if (!hasFloatingBoxAlreadyInLineBox(box)) {
                    insertInlineBox(box);
                    markInlineBoxIndex(box);
                    return;
                }
            }

            breakLine(nullptr);
            if (!canAppendToCurrentLineBox(box, box->outerWidth()) &&
                m_lastLineHasFloatValue == HasFloat::HasNone) {
                insertInlineBox(box);
                markInlineBoxIndex(box);
            } else {
                tryInsertInlineBox(box);
            }
            return;
        }
    }

    insertInlineBox(box);
    markInlineBoxIndex(box);
}

// CSS2 §9.5.1 does not settle where a float met in a run that does not wrap
// goes. A run that starts the line cannot move, so the float goes where it
// occurs, as high as possible (rule 8). A run that can still move to the
// next line (an opportunity precedes it on a line with content) carries the
// float, and insertWord() places it after the run, as WPT float-nowrap-9
// expects (unlike Chrome, which places it where it occurs).
void LineFormattingContext::insertWordBefore(FrameBox* box)
{
    if (box->isFloating() && isWordProcessing() &&
        !shouldWrapLines(box, m_currentLayoutParent)) {
        FrameBox* first = m_word.boxes()[0];
        if (m_currentLineWidth > 0 &&
            (m_isSoftWrapOpportunityAtLast ||
             shouldWrapLines(first, first->layoutParent()))) {
            return;
        }
    }
    insertWord(box);
}

void LineFormattingContext::tryInsertFloatingBox(FrameBox* box)
{
    if (isWordProcessing()) {
        m_word.concat(box);
        return;
    }

    if (canInsertFloatingBox(box, false) &&
        canAppendToCurrentLine(box, box->outerWidth())) {
        insertFloatingBoxAndReLayoutLineBoxIfNeeds(box);
    } else {
        m_pendingFloatingBoxes.push_back(box);
    }
}

void LineFormattingContext::registerAbsolutePositionedBox(FrameBox* box)
{
    m_layoutContext.registerAbsolutePositionedBox(box);
    markInlineBoxIndex(box);

    m_absolutePositionedBoxes.push_back(box);
}

void LineFormattingContext::breakLine(FrameLineBreak* br)
{
    if (m_currentLayoutParent->isLineBox()) {
        breakLineForLineBox(br, false, false);
    } else {
        breakLineForInlineNonReplacedBox(br);
    }
}

void* LineFormattingContext::allocateInlineTextBox()
{
    if (m_layoutContext.hasItemInInlineTextBoxPool()) {
        return m_layoutContext.takeFromInlineTextBoxPool();
    } else {
        return InlineTextBox::operator new(sizeof(InlineTextBox));
    }
}

void* LineFormattingContext::allocateInlineNonReplacedBox()
{
    if (m_layoutContext.hasItemInInlineNonReplacedBoxPool()) {
        return m_layoutContext.takeFromInlineNonReplacedBoxPool();
    } else {
        return InlineNonReplacedBox::operator new(sizeof(InlineNonReplacedBox));
    }
}

void LineFormattingContext::generateInlineTextBox(TextToken& token)
{
    FrameText* f = token.m_frameText;
    String* srcTxt = f->text();
    size_t offset = token.m_start;
    size_t nextOffset = token.m_end;
    LayoutUnit textWidth = token.width();
    ComputedStyle* style = token.style();
    bool isFirstLine = token.isFirstLine();
    const std::vector<TextRun>& runs = m_textRunsPerFrameText[f];

    if (token.isWhiteSpace()) {
        CharDirection dir = CharDirection::Ltr;
        for (size_t i = 0; i < runs.size(); i++) {
            if (runs[i].m_stringView.start() <= offset &&
                offset + 1 <= runs[i].m_stringView.end()) {
                dir = runs[i].m_direction;
                break;
            }
        }
        String* source = String::spaceString;
        size_t start = 0, end = 1;
        if (token.m_type == WordType::NonCollapsibleWhiteSpace) {
            source = srcTxt;
            start = offset;
            end = nextOffset;
        } else if (token.m_type == WordType::ForcedNewline) {
            source = String::emptyString;
            start = end = 0;
        }
        InlineTextBox* ib = new (allocateInlineTextBox())
            InlineTextBox(f, TextRun(source, start, end, dir), isFirstLine);
        ib->setNodeRange(offset, nextOffset);
        ib->setLayoutParent(m_currentLayoutParent);
        ib->setWidth(textWidth);
        ib->setHeight(f->style()->font()->metrics().m_fontHeight);
        tryInsertInlineBox(ib);
    } else if (m_currentLanguageDirection.isMixed()) {
        size_t startPos = offset;
        size_t endPos = nextOffset;

        std::set<size_t> splitPosition;

        for (size_t i = 0; i < runs.size(); i++) {
            TextRun r = runs[i];
            if (offset < r.m_stringView.start() &&
                r.m_stringView.start() < nextOffset) {
                splitPosition.insert(r.m_stringView.start());
            }
            if (offset < r.m_stringView.end() &&
                r.m_stringView.end() < nextOffset) {
                splitPosition.insert(r.m_stringView.end());
            }
        }

        if (splitPosition.size()) {
            size_t start = offset;
            size_t end = SIZE_MAX;
            auto iter = splitPosition.begin();
            while (iter != splitPosition.end()) {
                end = *iter;

                CharDirection dir = CharDirection::Ltr;
                for (size_t i = 0; i < runs.size(); i++) {
                    if (runs[i].m_stringView.start() <= start &&
                        end <= runs[i].m_stringView.end()) {
                        dir = runs[i].m_direction;
                        break;
                    }
                }

                InlineTextBox* ib = new (allocateInlineTextBox()) InlineTextBox(
                    f, TextRun(srcTxt, start, end, dir), isFirstLine);
                ib->setLayoutParent(m_currentLayoutParent);
                ib->setWidth(style->font()->measureText(
                    ib->asInlineTextBox()->textRun().m_stringView));
                ib->setHeight(f->style()->font()->metrics().m_fontHeight);
                tryInsertInlineBox(ib);
                start = end;
                iter++;
            }
            STARFISH_ASSERT(end != SIZE_MAX);
            if (end != nextOffset) {
                CharDirection dir = CharDirection::Ltr;
                for (size_t i = 0; i < runs.size(); i++) {
                    if (runs[i].m_stringView.start() <= end &&
                        nextOffset <= runs[i].m_stringView.end()) {
                        dir = runs[i].m_direction;
                        break;
                    }
                }
                InlineTextBox* ib = new (allocateInlineTextBox()) InlineTextBox(
                    f, TextRun(srcTxt, end, nextOffset, dir), isFirstLine);
                ib->setLayoutParent(m_currentLayoutParent);
                ib->setWidth(style->font()->measureText(
                    ib->asInlineTextBox()->textRun().m_stringView));
                ib->setHeight(f->style()->font()->metrics().m_fontHeight);
                tryInsertInlineBox(ib);
            }
        } else {
            CharDirection dir = CharDirection::Ltr;
            for (size_t i = 0; i < runs.size(); i++) {
                if (runs[i].m_stringView.start() <= offset &&
                    nextOffset <= runs[i].m_stringView.end()) {
                    dir = runs[i].m_direction;
                    break;
                }
            }
            InlineTextBox* ib = new (allocateInlineTextBox()) InlineTextBox(
                f, TextRun(srcTxt, offset, nextOffset, dir), isFirstLine);
            ib->setLayoutParent(m_currentLayoutParent);
            ib->setWidth(textWidth);
            ib->setHeight(f->style()->font()->metrics().m_fontHeight);
            tryInsertInlineBox(ib);
        }
    } else {
        CharDirection dir = CharDirection::Ltr;
        if (m_currentLanguageDirection.isRtlOnly()) {
            dir = CharDirection::Rtl;
        }
        InlineTextBox* ib = new (allocateInlineTextBox()) InlineTextBox(
            f, TextRun(srcTxt, offset, nextOffset, dir), isFirstLine);
        ib->setLayoutParent(m_currentLayoutParent);
        ib->setWidth(textWidth);
        ib->setHeight(f->style()->font()->metrics().m_fontHeight);
        tryInsertInlineBox(ib);
    }
}

void LineFormattingContext::handleAbsoluteBox(FrameBox* box, bool canInsert,
                                              bool canRegister)
{
    if (canInsert) {
        if (canRegister) {
            registerAbsolutePositionedBox(box);
        }

        if (!box->isBlockLevel(true)) {
            m_currentLayoutParent->insertInlineBox(box);
        }

        markAbsolutePositionedBoxLayoutParent(m_currentLayoutParent);
    } else {
        box->setLayoutParent(m_currentLayoutParent);
        STARFISH_ASSERT(m_canConcatWord);
        m_word.concat(box);
    }
}

void LineFormattingContext::handleTextToken(TextToken& token)
{
    if (m_isPendingBreakLine) {
        breakLine(nullptr);
    }

    FrameText* f = token.m_frameText;
    // Text that does not wrap has no soft wrap opportunity within it
    // (css-text-3 §5.1): it goes on with the word, as one unbreakable run.
    // shortcut: an atomic inline, a soft hyphen or overflow-wrap: break-word
    // still splits the run; carry them in the word to keep the run whole.
    bool wraps = shouldWrapLines(f, m_currentLayoutParent);
    // With no word pending, this only takes out a soft hyphen ending the
    // previous word.
    if (token.m_type != WordType::General &&
        (wraps || token.m_type == WordType::ForcedNewline ||
         !isWordProcessing())) {
        insertWord(f);
    }

    if (token.m_type == WordType::CollapsibleWhiteSpace &&
        isWhiteSpaceAtLast()) {
        return;
    }

    String* text = f->text();
    for (size_t cur = token.m_start; cur < token.m_end;) {
        // A no-break space is a box of its own, which takes word-spacing.
        size_t end = cur + 1;
        if (!String::isNonBreakingSpace(text->charAt(cur))) {
            while (end < token.m_end &&
                   !String::isNonBreakingSpace(text->charAt(end))) {
                end++;
            }
        }
        TextToken t(f, cur, end, token.m_type, token.m_isFirstLine);
        generateInlineTextBox(t);
        cur = end;
    }

    if (token.m_type == WordType::General) {
        // A soft hyphen is taken out of the text when the next word comes,
        // even where lines do not wrap.
        char32_t c = text->charAt(token.m_end - 1);
        // From here on, whether a line may break after the word.
        wraps = isSoftWrapOpportunityAfter(f, token.m_end, wraps);
        if (!wraps && !isSoftHyphen(c)) {
            return;
        }
        insertWord(f);
        m_isSoftHyphenAtLast = isSoftHyphen(c);
    }
    if (wraps) {
        m_isSoftWrapOpportunityAtLast = true;
    }
}

static void nextToken(std::vector<int32_t>::iterator& iter, int32_t& cur,
                      int32_t next)
{
    if (next >= *iter) {
        iter++;
    }
    cur = next;
}

template <typename T>
size_t utf16ToUtf32(const T* UTF16, const T* bufferEnd, char32_t& uc);

template <typename Context>
static void tokenizeText(Starfish* starfish, FrameText* f, Context& ctx)
{
    // TODO : Consider direction
    String* txt = f->text();

    bool collapseSpace = !f->shouldPreserveWhiteSpaces();
    bool collapseNewline = f->shouldIgnoreNewlineChar();
    bool breakAll =
        f->style()->wordBreak() == WordBreakValue::BreakAllWordBreakValue;
    LineBreakValue lineBreak = f->style()->lineBreak();
    bool addsBreaks = breakAll ||
                      lineBreak == LineBreakValue::LooseLineBreakValue ||
                      lineBreak == LineBreakValue::AnywhereLineBreakValue;

    auto breaker = starfish->lineBreakIteratorPool()->get(
        "en-US", LineBreakIteratorModeUAX14, false);
    std::vector<int32_t> locs;

    struct Data {
        String* txt;
        UBreakIterator* breaker;
        std::vector<int32_t>* locs;
    } d;
    d.txt = txt;
    d.breaker = breaker;
    d.locs = &locs;

    txt->peekUTF16Buffer(
        [](const char16_t* str, size_t length, void* callbackData) -> size_t {
            Data* d = (Data*)callbackData;

            UErrorCode err = U_ZERO_ERROR;
            ubrk_setText(d->breaker, (const UChar*)str, length, &err);

            int32_t cur = 0;
            int32_t next = 0;

            StringBufferAccessData data = d->txt->bufferAccessData();
            if (data.bufferDataKind == StringBufferAccessData::ASCIIData) {
                while ((next = ubrk_next(d->breaker)) != UBRK_DONE) {
                    d->locs->push_back(next);
                }
            } else {
                int32_t len = length;
                int32_t prev = 0;
                int32_t offset = 0;
                const UChar* buffer = (const UChar*)str;
                // printf("diff : %d\n", (int)(txt->length() - len));

                while ((next = ubrk_next(d->breaker)) != UBRK_DONE) {
                    if (next == len) {
                        d->locs->push_back(d->txt->length());
                    } else {
                        while (prev < next) {
                            char32_t t;
                            size_t required =
                                utf16ToUtf32(buffer + prev, buffer + len, t);
                            offset -= (required - 1);
                            prev += required;
                        }
                        d->locs->push_back(next + offset);
                        // printf("loc : %d\n", (int)d->locs->back());
                        STARFISH_ASSERT(prev == next);
                    }
                }
            }
            return 0;
        },
        &d);

    int32_t cur = 0;
    int32_t next = 0;

    auto iter = locs.begin();
    WordType type = WordType::CollapsibleWhiteSpace;

    while (iter != locs.end()) {
        next = *iter;

        if (!collapseNewline && String::isNewline(txt->charAt(cur))) {
            type = WordType::ForcedNewline;
        } else if (isSeparator(txt->charAt(cur))) {
            // Mostly white-spaces in text are collapsed.
            // But the text in <pre> or depending on CSS white-space property,
            // user agent should preserve white-spaces in text.

            int32_t offset = cur + 1;

            while (offset < next && isSeparator(txt->charAt(offset))) {
                if (!collapseNewline &&
                    String::isNewline(txt->charAt(offset))) {
                    break;
                }
                offset++;
            }

            next = offset;

            if (collapseSpace) {
                if (type == WordType::CollapsibleWhiteSpace && cur != 0) {
                    nextToken(iter, cur, next);
                    continue;
                }
                type = WordType::CollapsibleWhiteSpace;
            } else {
                type = WordType::NonCollapsibleWhiteSpace;
            }
        } else {
            int32_t offset = cur + 1;
            int32_t base = cur;

            while (offset < next && !isSeparator(txt->charAt(offset))) {
                if (addsBreaks) {
                    // shortcut: a typographic character unit is taken as a
                    // character and its combining marks, so line-break:
                    // anywhere may split other grapheme clusters; break at
                    // grapheme boundaries once such text needs it.
                    char32_t c = txt->charAt(offset);
                    char32_t b = txt->charAt(base);
                    if (!isCombining(c) &&
                        (lineBreak == LineBreakValue::AnywhereLineBreakValue ||
                         (breakAll && isBreakAllOpportunity(b, c)) ||
                         (lineBreak == LineBreakValue::LooseLineBreakValue &&
                          isLooseOpportunity(b, c, breakAll)))) {
                        break;
                    }
                    if (!isCombining(c)) {
                        base = offset;
                    }
                }
                offset++;
            }

            next = offset;
            type = WordType::General;
        }

        TextToken token = TextToken(f, cur, next, type, ctx.isFirstLineBox());
        ctx.handleTextToken(token);
        nextToken(iter, cur, next);
    }
}

void* FrameTextRareData::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(FrameTextRareData));
    bool& typeInited = GCDescriptorCache<FrameTextRareData>::inited;
    GC_descr& descr = GCDescriptorCache<FrameTextRareData>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(FrameTextRareData)] = { 0 };
        FrameTextRareData::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(FrameTextRareData));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

FrameText::FrameText(Node* node, ComputedStyle* style)
    : Frame(node, style)
{
    m_flags.m_isFrameText = true;
}

void FrameText::setText(String* text)
{
    STARFISH_ASSERT(text);
    if (hasRareData()) {
        frameTextRareData()->m_text = text;
    }
}

bool FrameText::isFrameInlineOrEmptyText(Frame* f)
{
    if (f->isFrameInline()) {
        return true;
    }

    if (!f->isFrameText()) {
        return false;
    }

    return f->asFrameText()->text()->isEmpty();
}

char32_t FrameText::previousChar()
{
    Frame* prevText = previousInPreOrder();
    for (; prevText; prevText = prevText->previousInPreOrder()) {
        if (!isFrameInlineOrEmptyText(prevText)) {
            break;
        }
    }

    char32_t prev = ' ';
    if (prevText && prevText->isFrameText()) {
        String* str = prevText->asFrameText()->text();
        size_t len = str->length();
        prev = str->charAt(len - 1);
    }

    return prev;
}

void FrameText::transformText(String* text)
{
    STARFISH_ASSERT(text);

    if (!hasRareData()) {
        m_node = (Node*)new FrameTextRareData(m_node);
    }

    if (style()->textTransform() == CapitalizeTextTransformValue) {
        setText(makeCapitalized(text, previousChar()));
    } else if (style()->textTransform() == UppercaseTextTransformValue) {
        setText(text->toUpper());
    } else if (style()->textTransform() == LowercaseTextTransformValue) {
        setText(text->toLower());
    }
}

String* FrameText::makeCapitalized(String* txt, char32_t prev)
{
    auto breaker = node()->starfish()->lineBreakIteratorPool()->get(
        "en-US", LineBreakIteratorModeUAX14, false);
    std::vector<int32_t> locs;

    struct Data {
        String* txt;
        UBreakIterator* breaker;
        std::vector<int32_t>* locs;
    } d;
    d.txt = txt;
    d.breaker = breaker;
    d.locs = &locs;

    txt->peekUTF16Buffer(
        [](const char16_t* str, size_t length, void* callbackData) -> size_t {
            Data* d = (Data*)callbackData;

            UErrorCode err = U_ZERO_ERROR;
            ubrk_setText(d->breaker, (const UChar*)str, length, &err);

            int32_t cur = 0;
            int32_t next = 0;

            StringBufferAccessData data = d->txt->bufferAccessData();
            if (data.bufferDataKind == StringBufferAccessData::ASCIIData) {
                while ((next = ubrk_next(d->breaker)) != UBRK_DONE) {
                    d->locs->push_back(next);
                }
            } else {
                int32_t len = length;
                int32_t prev = 0;
                int32_t offset = 0;
                const UChar* buffer = (const UChar*)str;
                // printf("diff : %d\n", (int)(txt->length() - len));

                while ((next = ubrk_next(d->breaker)) != UBRK_DONE) {
                    if (next == len) {
                        d->locs->push_back(d->txt->length());
                    } else {
                        while (prev < next) {
                            char32_t t;
                            size_t required =
                                utf16ToUtf32(buffer + prev, buffer + len, t);
                            offset -= (required - 1);
                            prev += required;
                        }
                        d->locs->push_back(next + offset);
                        // printf("loc : %d\n", (int)locs.back());
                        STARFISH_ASSERT(prev == next);
                    }
                }
            }

            return 0;
        },
        &d);

    int32_t cur = 0;
    int32_t next = 0;
    auto iter = locs.begin();

    StringBuilder sb;
    char32_t c = txt->charAt(cur);
    while (iter != locs.end()) {
        next = *iter;
        if (String::isNewline(c)) {
        } else if (isSeparator(c) || String::isNonBreakingSpace(c) ||
                   String::isPunctuation(c)) {
            int32_t offset = cur + 1;

            c = txt->charAt(offset);
            while (offset < next &&
                   (isSeparator(c) || String::isNonBreakingSpace(c) ||
                    String::isPunctuation(c))) {
                if (String::isNewline(c)) {
                    break;
                }
                c = txt->charAt(++offset);
            }
            next = offset;
        } else {
            int32_t offset;
            if (isSeparator(prev) || String::isNonBreakingSpace(prev) ||
                String::isPunctuation(prev)) {
                c = txt->charAt(cur);
                sb.appendChar((char32_t)u_totitle(c));
                offset = ++cur;
            } else {
                offset = cur;
                prev = ' ';
            }

            c = txt->charAt(offset);
            while (offset < next &&
                   !(isSeparator(c) || String::isNonBreakingSpace(c) ||
                     String::isPunctuation(c))) {
                c = txt->charAt(++offset);
            }

            next = offset;
        }

        sb.appendSubString(txt, cur, next);
        nextToken(iter, cur, next);
        c = txt->charAt(cur);
    }

    return sb.finalize();
}

void FrameText::layoutInline(LineFormattingContext& ctx)
{
    // split the text into tokens using the ICU divider, and for each
    // token, execute the following function
    tokenizeText(ctx.m_layoutContext.starfish(), this, ctx);
}

void FrameReplaced::layoutInline(LineFormattingContext& ctx)
{
    if (ctx.m_isPendingBreakLine) {
        ctx.breakLine(nullptr);
    }

    ctx.insertWordBefore(this);

    setLayoutParent(ctx.m_currentLayoutParent);
    layout(ctx.m_layoutContext, Frame::LayoutWantToResolve::ResolveAll);

    if (isFloating()) {
        ctx.tryInsertFloatingBox(this);
    } else {
        ctx.tryInsertInlineBox(this);
    }
}

void FrameBlockBox::layoutInline(LineFormattingContext& ctx)
{
    if (ctx.m_isPendingBreakLine) {
        ctx.breakLine(nullptr);
    }

    ctx.insertWordBefore(this);

    if (isFloating()) {
        setLayoutParent(ctx.m_currentLayoutParent);
        layout(ctx.m_layoutContext, Frame::LayoutWantToResolve::ResolveAll);

        ctx.tryInsertFloatingBox(this);
    } else {
        STARFISH_ASSERT(isInlineLevel());
        // inline-block, inline-table, inline-flex
        setLayoutParent(ctx.m_currentLayoutParent);
        layout(ctx.m_layoutContext, Frame::LayoutWantToResolve::ResolveAll);
        ctx.registerInlineBlockAscender(ascenderInLine(ctx.m_layoutContext),
                                        this);
        ctx.tryInsertInlineBox(this);
    }
}

void FrameLineBreak::layoutInline(LineFormattingContext& ctx)
{
    ctx.insertWord(this);
    ctx.breakLine(this);
}

void FrameInline::layoutInline(LineFormattingContext& ctx)
{
    // There are different policies between browsers. In chrome, soft hyphen
    // isn't visible when FrameInline comes next, not in fire-fox, though.
    // Here we follow the policy of chrome.
    ctx.handleSoftHyphenate(false);
    if (style()->wordWrap() != NormalWordWrapValue) {
        ctx.insertWord(this);
    }

    InlineNonReplacedBox* inlineBox = new (ctx.allocateInlineNonReplacedBox())
        InlineNonReplacedBox(&ctx, this, ctx.isFirstLineBox());

    if (ctx.isWordProcessing()) {
        inlineBox->setLayoutParent(ctx.m_currentLayoutParent);
        ctx.m_word.concat(inlineBox);
    } else {
        ctx.m_currentLayoutParent->insertInlineBox(inlineBox);
    }

    if (ctx.m_currentLayoutParent->isLineBox()) {
        if (!ctx.isWordProcessing()) {
            ctx.markInlineBoxIndex(inlineBox);
        }
        inlineBox->layoutInline(ctx);
        STARFISH_ASSERT(ctx.isWordProcessing() ||
                        ctx.m_unprocessedStartingMBPWidth == 0);
    } else {
        inlineBox->layoutInline(ctx);
    }

    ctx.updateCurrentLayoutParent(ctx.m_currentLayoutParent->layoutParent());
}

void LineFormattingContext::layoutInline(Frame* origin)
{
    for (Frame* f = origin->firstChild(); f; f = f->next()) {
        // Don't put any inline box leaving pending inline boxes ahead.
        STARFISH_ASSERT(m_pendingInlineBoxes.size() == 0);

        if (f->isAbsolutePositioned() && f->isFrameBox()) {
            if (m_isPendingBreakLine) {
                breakLine(nullptr);
            }

            handleAbsoluteBox(f->asFrameBox(), m_word.isEmpty(), true);
        } else {
            f->layoutInline(*this);
        }
    }
}

void LineFormattingContext::collectComputeDirectionsCandidate(
    Frame* parent, std::vector<Frame*>& frames)
{
    for (Frame* f = parent->firstChild(); f; f = f->next()) {
        if (!f->isNormalFlow()) {
            continue;
        }
        if (f->isFrameInline()) {
            if (hasIsolateBidiContent(f->style())) {
                frames.push_back(f);
                computeDirection(f, f->style()->direction());
            } else {
                collectComputeDirectionsCandidate(f, frames);
            }
        } else {
            frames.push_back(f);
        }
    }
}

static void breakTextRun(std::vector<TextRun>& runs, size_t breakRunIndex,
                         size_t breakTextIndex)
{
    TextRun target = runs[breakRunIndex];
    runs.erase(runs.begin() + breakRunIndex);

    size_t start = target.m_stringView.start();
    size_t end = breakTextIndex + 1;
    runs.insert(runs.begin() + breakRunIndex++,
                TextRun(target.m_stringView.originalString(), start, end,
                        charDirFromICUDir(
                            getTextDir(target.m_stringView, start, end))));

    start = breakTextIndex + 1;
    end = target.m_stringView.end();
    runs.insert(runs.begin() + breakRunIndex,
                TextRun(target.m_stringView.originalString(), start, end,
                        charDirFromICUDir(
                            getTextDir(target.m_stringView, start, end))));
}

static void textBidiResolver(FrameText* frameText,
                             DirectionValue directionValue,
                             std::vector<TextRun>& runs)
{
    UBiDi* bidi = ubidi_open();
    UTF16StringDataNonGCStd str = frameText->text()->toUTF16NonGCString();
    UErrorCode err = U_ZERO_ERROR;
    // The paragraph embedding level comes from 'direction', not from the
    // first strong character (UAX9 HL1, css-writing-modes-4 §2.4.1);
    // neutrals at a paragraph end then take the base direction.
    ubidi_setPara(bidi, (const UChar*)str.data(), (int32_t)str.length(),
                  directionValue == DirectionValue::LtrDirectionValue
                      ? UBIDI_LTR
                      : UBIDI_RTL,
                  nullptr, &err);
    STARFISH_ASSERT(U_SUCCESS(err));
    size_t total = ubidi_countRuns(bidi, &err);
    STARFISH_ASSERT(U_SUCCESS(err));
    if (total == 1) {
        UBiDiDirection dir = getTextDir(
            StringView(frameText->text(), 0, frameText->text()->length()), 0,
            frameText->text()->length());
        runs.emplace_back(frameText->text(), 0, frameText->text()->length(),
                          charDirFromICUDir(dir));
    } else {
        int32_t start = 0;
        int32_t end;
        size_t utf32Pos = 0;
        for (size_t i = 0; i < total; i++) {
            ubidi_getLogicalRun(bidi, start, &end, nullptr);
            UBiDiDirection dir = ubidi_getBaseDirection(
                (const UChar*)str.data() + start, end - start);
            size_t utf32Len = 0;

            /* U16_NEXT post-increments */
            for (size_t i = start; i < (size_t)end;) {
                char16_t c;
                U16_NEXT((const UChar*)str.data(), i, (size_t)end, c);
                utf32Len++;
            }

            runs.emplace_back(frameText->text(), utf32Pos, utf32Pos + utf32Len,
                              charDirFromICUDir(dir));
            utf32Pos += utf32Len;

            start = end;
        }
    }
    ubidi_close(bidi);

    for (size_t i = 0; i < runs.size(); i++) {
        if (isNumber(runs[i])) {
            runs[i].m_direction = CharDirection::Neutral;
            continue;
        }

        // check it has leading neutral chars
        char32_t first = runs[i].m_stringView.originalString()->charAt(
            runs[i].m_stringView.start());
        if ((runs[i].m_stringView.end() - runs[i].m_stringView.start()) > 1 &&
            charDirection(first) == 2 && !isNumberChar(first)) {
            breakTextRun(runs, i, runs[i].m_stringView.start());
            i--;
            continue;
        }

        // check it has trailing neutral chars
        if (runs[i].m_stringView.end() - runs[i].m_stringView.start() > 1) {
            size_t lastPos = runs[i].m_stringView.end() - 1;
            char32_t last =
                runs[i].m_stringView.originalString()->charAt(lastPos);
            if (charDirection(last) == 2 && !isNumberChar(last)) {
                breakTextRun(runs, i, lastPos - 1);
                i--;
                continue;
            }
        }
    }
}

void LineFormattingContext::computeDirection(Frame* parent,
                                             DirectionValue direction)
{
    std::vector<Frame*> frames;
    collectComputeDirectionsCandidate(parent, frames);
    LanguageDirection ld;
    ld.markDirection(direction);

    DirectionValue currentDirection = direction;
    bool everMetNonNeutralThing = false;
    std::vector<Frame*> pendingNeutralFrames;
    std::vector<std::pair<TextRun, FrameText*>> pendingTextRuns;
    DirectionValue directionWhenNeutralMeets = direction;

    auto putOffNeutral = [&](Frame* f) {
        if (pendingNeutralFrames.size() == 0) {
            directionWhenNeutralMeets = currentDirection;
        }
        pendingNeutralFrames.push_back(f);
    };

    auto flushNeutral = [&](DirectionValue dir) {
        DirectionValue result;
        if (direction == LtrDirectionValue) {
            if (directionWhenNeutralMeets == RtlDirectionValue &&
                dir == RtlDirectionValue) {
                result = RtlDirectionValue;
            } else {
                result = LtrDirectionValue;
            }
        } else {
            if (directionWhenNeutralMeets == LtrDirectionValue &&
                dir == LtrDirectionValue) {
                result = LtrDirectionValue;
            } else {
                result = RtlDirectionValue;
            }
        }

        for (size_t i = 0; i < pendingNeutralFrames.size(); i++) {
            m_computedDirectionValuePerFrame[pendingNeutralFrames[i]] = result;
        }

        CharDirection ch =
            (result == DirectionValue::LtrDirectionValue ? CharDirection::Ltr
                                                         : CharDirection::Rtl);
        for (size_t i = 0; i < pendingTextRuns.size(); i++) {
            TextRun run = pendingTextRuns[i].first;
            FrameText* origin = pendingTextRuns[i].second;
            TextRun newRun(run.m_stringView.originalString(),
                           run.m_stringView.start(), run.m_stringView.end(),
                           ch);
            m_textRunsPerFrameText[origin].emplace_back(newRun);
        }

        pendingNeutralFrames.clear();
        pendingTextRuns.clear();
        currentDirection = dir;
    };

    for (size_t i = 0; i < frames.size(); i++) {
        Frame* f = frames[i];
        if (f->isFrameText()) {
            String* txt = f->asFrameText()->text();
            std::vector<TextRun> runs;
            textBidiResolver(f->asFrameText(), direction, runs);

            for (size_t i = 0; i < runs.size(); i++) {
                TextRun run = runs[i];
                if (run.m_direction == CharDirection::Neutral) {
                    if (isNumber(run)) {
                        continue;
                    }
                    // When shouldIgnoreNewlineChar() is true, ignore
                    // newline characters, otherwise flush pending neutrals
                    //
                    // NOTE: textBidiResolver() guarantees that
                    // single TextRun with newline-char has length of 1.
                    if (!f->asFrameText()->shouldIgnoreNewlineChar() &&
                        startsWithNewlineChar(run.m_stringView)) {
                        STARFISH_ASSERT(run.m_stringView.length() == 1);
                        everMetNonNeutralThing = true;
                        flushNeutral(direction);
                        continue;
                    }
                    if (pendingTextRuns.size() == 0) {
                        directionWhenNeutralMeets = currentDirection;
                    }
                    pendingTextRuns.push_back(
                        std::make_pair(run, f->asFrameText()));
                } else {
                    STARFISH_ASSERT(run.m_direction == CharDirection::Ltr ||
                                    run.m_direction == CharDirection::Rtl);
                    everMetNonNeutralThing = true;
                    m_textRunsPerFrameText[f->asFrameText()].emplace_back(
                        run.m_stringView.originalString(),
                        run.m_stringView.start(), run.m_stringView.end(),
                        run.m_direction);

                    ld.markDirection(run.m_direction);

                    flushNeutral(run.m_direction == CharDirection::Ltr
                                     ? DirectionValue::LtrDirectionValue
                                     : DirectionValue::RtlDirectionValue);
                }
            }

        } else if (f->isFrameBox()) {
            if (everMetNonNeutralThing) {
                putOffNeutral(f);
            } else {
                m_computedDirectionValuePerFrame[f] = direction;
            }
        } else if (f->isFrameInline()) {
            if (f->style()->unicodeBidi() ==
                UnicodeBidiValue::EmbedUnicodeBidiValue) {
                everMetNonNeutralThing = true;
                flushNeutral(f->style()->direction());
            } else if (f->style()->unicodeBidi() ==
                       UnicodeBidiValue::IsolateUnicodeBidiValue) {
                if (everMetNonNeutralThing) {
                    putOffNeutral(f);
                } else {
                    m_computedDirectionValuePerFrame[f] = direction;
                }
            } else {
                STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
            }
        } else if (f->isFrameLineBreak()) {
            everMetNonNeutralThing = true;
            flushNeutral(direction);
        }
    }

    flushNeutral(direction);
    m_languageDirections.emplace(parent, ld);
}

void* InlineNonReplacedBox::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(InlineNonReplacedBox));
    bool& typeInited = GCDescriptorCache<InlineNonReplacedBox>::inited;
    GC_descr& descr = GCDescriptorCache<InlineNonReplacedBox>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(InlineNonReplacedBox)] = { 0 };
        InlineNonReplacedBox::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(InlineNonReplacedBox));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

InlineNonReplacedBox::InlineNonReplacedBox(LineFormattingContext* ctx,
                                           InlineNonReplacedBox* inlineBox,
                                           bool isFirstLine)
    : InlineNonReplacedBox(inlineBox, inlineBox->origin(), isFirstLine)
{
    ctx->m_inlineNonReplacedBoxMBPStatus[this] =
        ctx->m_inlineNonReplacedBoxMBPStatus[inlineBox];
    ctx->setAscDescender(this, ctx->ascender(inlineBox),
                         ctx->descender(inlineBox));

    if (inlineBox->hasRareData()) {
        ensureFrameBoxRareData()->m_margin =
            inlineBox->frameBoxRareData()->m_margin;
        ensureFrameBoxRareData()->m_border =
            inlineBox->frameBoxRareData()->m_border;
        ensureFrameBoxRareData()->m_padding =
            inlineBox->frameBoxRareData()->m_padding;
    }

    if (inlineBox->rareData() &&
        (inlineBox->rareData()->m_orgBorder.hasNonZeroEdge() ||
         inlineBox->rareData()->m_orgPadding.hasNonZeroEdge() ||
         inlineBox->rareData()->m_orgMargin.hasNonZeroEdge())) {
        m_rareData = new InlineNonReplacedBoxRareData(m_origin);
        m_rareData->m_orgMargin = inlineBox->m_rareData->m_orgMargin;
        m_rareData->m_orgBorder = inlineBox->m_rareData->m_orgBorder;
        m_rareData->m_orgPadding = inlineBox->m_rareData->m_orgPadding;
    }
}

InlineNonReplacedBox::InlineNonReplacedBox(LineFormattingContext* ctx,
                                           FrameInline* frame, bool isFirstLine)
    : InlineNonReplacedBox(frame, frame, isFirstLine)
{
    ctx->m_inlineNonReplacedBoxMBPStatus[this] =
        adoptRef(new InlineNonReplacedBoxMBPStatusHolder());
}

void InlineNonReplacedBox::setOrgLeftMBP(
    LineFormattingContext* lineFormattingContext)
{
    if (rareData() || marginLeft() || borderLeft() || paddingLeft()) {
        if (!rareData()) {
            m_rareData = new InlineNonReplacedBoxRareData(m_origin);
        }
        m_rareData->m_orgMargin.setLeft(marginLeft());
        m_rareData->m_orgBorder.setLeft(borderLeft());
        m_rareData->m_orgPadding.setLeft(paddingLeft());
    }

    LayoutUnit w;
    moveX(marginLeft());
    LayoutUnit bp = borderLeft() + paddingLeft();
    w += marginLeft() + bp;
    setWidth(width() + bp);

    if (w > 0) {
        FrameBox* parent = layoutParent()->asFrameBox();
        while (parent->isInlineNonReplacedBox()) {
            parent->setWidth(parent->width() + w);
            parent = parent->layoutParent()->asFrameBox();
        }
    }
}

void InlineNonReplacedBox::setOrgRightMBP(
    LineFormattingContext* lineFormattingContext)
{
    if (rareData() || marginRight() || borderRight() || paddingRight()) {
        if (!rareData()) {
            m_rareData = new InlineNonReplacedBoxRareData(m_origin);
        }
        m_rareData->m_orgMargin.setRight(marginRight());
        m_rareData->m_orgBorder.setRight(borderRight());
        m_rareData->m_orgPadding.setRight(paddingRight());
    }

    LayoutUnit w = marginRight();
    LayoutUnit bp = borderRight() + paddingRight();
    w += bp;
    setWidth(width() + bp);

    if (w > 0) {
        FrameBox* parent = layoutParent()->asFrameBox();
        while (parent->isInlineNonReplacedBox()) {
            parent->setWidth(parent->width() + w);
            parent = parent->layoutParent()->asFrameBox();
        }
    }
}

void InlineNonReplacedBox::processStartingMBP(
    LineFormattingContext* lineFormattingContext)
{
    InlineNonReplacedBox* current = this;
    while (current) {
        if (!lineFormattingContext->isProcessedStartingMBP(current)) {
            LayoutUnit unprocessedStartingMBPWidth =
                current->startingMBPWidth();
            lineFormattingContext->m_currentLineWidth +=
                unprocessedStartingMBPWidth;
            lineFormattingContext->m_unprocessedStartingMBPWidth -=
                unprocessedStartingMBPWidth;
            lineFormattingContext->markProcessedStartingMBP(current);
        } else {
            break;
        }

        if (current->layoutParent()->isLineBox()) {
            break;
        }

        current = current->layoutParent()->asInlineNonReplacedBox();
    }
}

void InlineNonReplacedBox::processEndingMBP(
    LineFormattingContext* lineFormattingContext)
{
    LayoutUnit unprocessedEndingMBP = endingMBPWidth();
    lineFormattingContext->m_currentLineWidth += unprocessedEndingMBP;
    lineFormattingContext->markProcessedEndingMBP(this);
}

void LineFormattingContext::finishLineForInlineNonReplacedBox(
    FrameLineBreak* br, bool isLastNode)
{
    InlineNonReplacedBox* self =
        m_currentLayoutParent->asInlineNonReplacedBox();

    if (isLastNode) {
        self->processStartingMBP(this);
        self->processEndingMBP(this);
        handleSoftHyphenate(false);
    }

    InlineNonReplacedBox* current = self;
    InlineBoxLayoutParentBox* parent =
        current->layoutParent()->asInlineBoxLayoutParentBox();
    while (current) {
        parent->setWidth(parent->width() + current->width());

        computeVerticalProperties(current, br);

        if (parent->isLineBox()) {
            break;
        }

        if (isLastNode) {
            break;
        }

        current = parent->asInlineNonReplacedBox();
        parent = current->layoutParent()->asInlineBoxLayoutParentBox();
    }

    if (hasIsolateBidiContent(self->style())) {
        resolveBidi(self->style()->direction(), self->boxes());
    }
}

void LineFormattingContext::breakLineForInlineNonReplacedBox(FrameLineBreak* br)
{
    InlineNonReplacedBox* self =
        m_currentLayoutParent->asInlineNonReplacedBox();

    if (self->boxes().size() == 0 && self->layoutParent()->isLineBox()) {
        auto& boxes = currentLine()->boxes();
        boxes.erase(std::find(boxes.begin(), boxes.end(), self));

        updateCurrentLayoutParent(currentLine());
        breakLineForLineBox(br, false, false);
        updateCurrentLayoutParent(self);

        currentLine()->insertInlineBox(self);
        return;
    }

    finishLineForInlineNonReplacedBox(br, false);

    InlineNonReplacedBox* newSelf = new (allocateInlineNonReplacedBox())
        InlineNonReplacedBox(this, self, false);
    FrameBox* parent = self->layoutParent()->asFrameBox();
    InlineNonReplacedBox* current = newSelf;
    while (parent->isInlineNonReplacedBox()) {
        InlineNonReplacedBox* newInrb = new (allocateInlineNonReplacedBox())
            InlineNonReplacedBox(this, parent->asInlineNonReplacedBox(), false);
        newInrb->insertInlineBox(current);
        current = newInrb;
        parent = parent->layoutParent()->asFrameBox();
    }

    updateCurrentLayoutParent(currentLine());
    breakLineForLineBox(br, false, false);
    updateCurrentLayoutParent(newSelf);

    currentLine()->insertInlineBox(current);
    markInlineBoxIndex(current);
}

bool LineFormattingContext::removeLastLineBoxIfEmpty()
{
    LineBox* lastLine = currentLine();

    lastLine->removeDanglingSpace(this);
    if (lastLine->containOnlyEmptyInlineNonReplacedBoxes(this)) {
        if (m_pendingFloatingBoxes.size() == 0 &&
            m_pendingInlineBoxes.size() == 0 &&
            absolutePositionedBoxLayoutParentCnt(lastLine) == 0) {
            m_block->m_lineBoxes.erase(m_block->m_lineBoxes.end() - 1);
            return true;
        } else {
            lastLine->boxes().clear();
        }
    }

    return false;
}

LayoutUnit LineFormattingContext::contentHeightForBlock()
{
    LayoutUnit top = m_block->paddingTop() + m_block->borderTop();
    LayoutUnit bottom;
    LayoutUnit height;

    auto riter = m_block->m_lineBoxes.rbegin();
    while (riter != m_block->m_lineBoxes.rend()) {
        LineBox* lineBox = *riter;
        STARFISH_ASSERT(lineBox != nullptr);

        if (lineBox->height() != 0) {
            bottom = lineBox->y() + lineBox->height();
            break;
        }

        riter++;
    }

    if (m_block->needToEstablishBlockFormattingContext()) {
        bottom = std::max(bottom, m_layoutContext.clearedDistanceToFloatBottom(
                                      m_absPosition.y(), BothClearValue));
    }

    if (bottom > 0) {
        return bottom - top;
    }

    return LayoutUnit(0);
}

// css-ui-3 text-overflow: the first atomic inline-level element on a line is
// clipped rather than ellipsed, and the ellipsis never reaches into it.
// shortcut: a later overflowing atomic inline is still ellipsed inside
// instead of hidden whole; hide it once paint can skip an atomic box.
static bool isFirstAtomicInlineOnLine(FrameBox* box)
{
    if (box->isLineBox() || box->isInlineBox() ||
        !box->layoutParent()->isInlineBoxLayoutParentBox() ||
        !box->isAtomicInlineLevel()) {
        return false;
    }
    for (FrameBox* child = box;; child = child->layoutParent()->asFrameBox()) {
        Frame* parent = child->layoutParent();
        if (!parent->isInlineBoxLayoutParentBox()) {
            return false;
        }
        for (FrameBox* b : parent->asInlineBoxLayoutParentBox()->boxes()) {
            if (b->isNormalFlow()) {
                if (b != child) {
                    return false;
                }
                break;
            }
        }
        if (parent->isLineBox()) {
            return true;
        }
    }
}

LayoutUnit FrameBlockBox::layoutInline(LayoutContext& ctx)
{
    if (!isNecessaryBlockBox()) {
        return LayoutUnit(0);
    }

    LineFormattingContext lineFormattingContext(this, ctx, false);

    // compute directions
    lineFormattingContext.computeDirection(this, style()->direction());

    lineFormattingContext.updateCurrentLayoutParent(
        lineFormattingContext.currentLine());

    lineFormattingContext.layoutInline(this);

    if (lineFormattingContext.isWordProcessing()) {
        lineFormattingContext.insertWord(nullptr);
    }
    bool lastLineRemoved = lineFormattingContext.removeLastLineBoxIfEmpty();
    if (!lastLineRemoved) {
        lineFormattingContext.finishLineForLineBox(nullptr, true);
    }

    STARFISH_ASSERT(lineFormattingContext.m_pendingFloatingBoxes.size() == 0 &&
                    lineFormattingContext.m_pendingInlineBoxes.size() == 0 &&
                    lineFormattingContext.m_absolutePositionedBoxes.size() ==
                        0 &&
                    lineFormattingContext.m_word.isEmpty());

    {
        ComputedStyle* style = notAnonymousBlockStyle();
        TextOverflowData textOverflowData = style->textOverflow();
        bool needsTestingTextOverflow =
            lineFormattingContext.m_shouldConsiderTextOverflow;
        bool isLtr = lineFormattingContext.m_block->style()->direction() ==
                     DirectionValue::LtrDirectionValue;
        if (needsTestingTextOverflow) {
            String* overflowString;
            if (textOverflowData.hasEllipsisValue()) {
                overflowString = ctx.frameDocument()
                                     ->node()
                                     ->webView()
                                     ->starfish()
                                     ->staticStrings()
                                     ->m_overflowString;
            } else {
                overflowString = textOverflowData.stringValue();
            }
            // css-overflow-4 "ellipsis scrolling": scrolling reveals more
            // content, so the ellipsis sits at the scrolled edge and goes
            // away once the end of the content is in view.
            // An anonymous block scrolls with its parent, unless that is SVG
            // text, which is not a scroll container.
            Frame* scroller = isAnonymous() ? parent() : this;
            LayoutUnit scrolled;
            if (scroller->isFrameBlockBox()) {
                scrolled = scroller->asFrameBlockBox()->scrollLeft();
            }
            // Scroll offsets are whole pixels, so the last fraction of a
            // pixel of the content can never be scrolled into view.
            LayoutUnit unreachable = scrolled > 0
                                         ? LayoutUnit(1)
                                         : LayoutUnit(LayoutUnit::epsilon());
            LayoutUnit rightBoundary = width() -
                                       (borderRight() + paddingRight()) +
                                       scrolled + unreachable;
            LayoutUnit leftBoundary = (borderLeft() + paddingLeft()) +
                                      scrolled - LayoutUnit::epsilon();

            while (true) {
                bool seenHiddenText = false;
                if (isLtr) {
                    iterateChildFrameBoxOnCondition([&](FrameBox* box) {
                        if (box != this && isFirstAtomicInlineOnLine(box)) {
                            return false;
                        }
                        LayoutRect absRect;
                        if (box->isInlineTextBox() &&
                            (absRect = box->absoluteRect(this)).maxX() >=
                                rightBoundary) {
                            if (!box->asInlineTextBox()
                                     ->isHiddenByTextOverflow()) {
                                LayoutUnit diff =
                                    absRect.maxX() - width() - scrolled +
                                    (borderRight() + paddingRight());
                                box->asInlineTextBox()
                                    ->markNeedsConsiderTextOverflow(
                                        overflowString, true, diff);
                                seenHiddenText = seenHiddenText |
                                                 box->asInlineTextBox()
                                                     ->isHiddenByTextOverflow();
                                if (box->asInlineTextBox()
                                        ->isHiddenByTextOverflow()) {
                                    rightBoundary =
                                        std::min(absRect.x(), rightBoundary);
                                }
                            }
                        }
                        return true;
                    });
                } else {
                    iterateChildFrameBoxOnCondition([&](FrameBox* box) {
                        if (box != this && isFirstAtomicInlineOnLine(box)) {
                            return false;
                        }
                        LayoutRect absRect;
                        if (box->isInlineTextBox() &&
                            (absRect = box->absoluteRect(this)).x() <=
                                leftBoundary) {
                            box->asInlineTextBox()
                                ->markNeedsConsiderTextOverflow(overflowString,
                                                                false, 0);
                            if (!box->asInlineTextBox()
                                     ->isHiddenByTextOverflow()) {
                                LayoutUnit diff =
                                    (borderLeft() + paddingLeft()) + scrolled -
                                    absRect.x();

                                box->asInlineTextBox()
                                    ->markNeedsConsiderTextOverflow(
                                        overflowString, false, diff);
                                seenHiddenText = seenHiddenText |
                                                 box->asInlineTextBox()
                                                     ->isHiddenByTextOverflow();
                                if (box->asInlineTextBox()
                                        ->isHiddenByTextOverflow()) {
                                    leftBoundary = std::max(
                                        absRect.maxX() +
                                            box->style()->font()->measureText(
                                                overflowString),
                                        leftBoundary);
                                }
                            }
                        }
                        return true;
                    });
                }

                if (!seenHiddenText) {
                    break;
                }
            }
        }
    }

    addToRelativePositionedBoxes(ctx);

    return lineFormattingContext.contentHeightForBlock();
}

void FrameBlockBox::addToRelativePositionedBoxes(LayoutContext& ctx)
{
    auto iter = m_lineBoxes.begin();

    while (iter != m_lineBoxes.end()) {
        LineBox* lineBox = *iter;
        STARFISH_ASSERT(lineBox != nullptr);

        if (lineBox->boxes().size() == 0) {
            if (lineBox->height() == 0) {
                iter = m_lineBoxes.erase(iter);
                continue;
            }
        }

        lineBox->addToRelativePositionedBoxes(ctx);
        iter++;
    }
}

void InlineNonReplacedBox::layoutInline(LineFormattingContext& ctx)
{
    LayoutUnit inlineContentWidth = ctx.m_block->contentWidth();

    computeBorderMarginPadding(ctx.m_layoutContext, inlineContentWidth);
    setTopBottomOrgMBP();
    ctx.m_unprocessedStartingMBPWidth += startingMBPWidth();

    ctx.updateCurrentLayoutParent(this);
    ctx.layoutInline(origin());

    // The word ends here if it cannot go on into the parent's text.
    if (ctx.isWordProcessing() &&
        !canConcatWordIn(ctx.m_block, ctx.m_currentLayoutParent->layoutParent()
                                          ->asInlineBoxLayoutParentBox())) {
        ctx.insertWord(origin()->lastChild());
    }
    if (!ctx.isWordProcessing()) {
        ctx.finishLineForInlineNonReplacedBox(nullptr, true);
    }
}

void PreferredWidthContext::computePreferredWidth()
{
    // A box measuring itself may size differently from its contribution to
    // another box, so the two are cached apart.
    uint8_t ownerMode = 0;
    if (m_frame == m_owner) {
        ownerMode =
            1 | m_ignoresOwnerAspectRatio << 1 | m_measuresOwnerSize << 2;
    }
    PreferredWidthKey key(m_remainingWidth, m_frame, ownerMode);
    auto it = m_layoutContext.preferredWidthInfo(key);
    if (it.hasValue()) {
        updatePreferredWidth(it.getValue().m_preferredWidth);
        updatePreferredMinWidth(it.getValue().m_preferredMinWidth);
        return;
    }
    m_frame->computePreferredWidth(*this);
    // Replaced boxes append to the line when measured on their own.
    // Block boxes already finish their line before applying min/max widths.
    if (m_frame->isFrameReplaced()) {
        finishLine(false);
    }

    PreferredWidthValue value(preferredWidth(), preferredMinWidth());
    m_layoutContext.registerPreferredWidthInfo(key, value);
}

// https://drafts.csswg.org/css-text-4/#valdef-overflow-wrap-anywhere
// Unlike `break-word`, the wrap opportunities `anywhere` adds inside a word
// count toward the min-content size. Use the same boundaries as line layout.
LayoutUnit PreferredWidthContext::minContentWidth(const TextToken& token,
                                                  LayoutUnit wordWidth)
{
    if (token.m_frameText->style()->wordWrap() != AnywhereWordWrapValue ||
        !token.m_frameText->shouldWrapLines() ||
        token.m_end - token.m_start < 2) {
        return wordWidth;
    }

    GraphemeBoundaries boundaries(
        StringView(token.m_frameText->text(), token.m_start, token.m_end));
    if (boundaries.count() < 2) {
        return wordWidth;
    }
    LayoutUnit widest;
    size_t start = token.m_start;
    for (size_t i = 0; i < boundaries.count(); ++i) {
        size_t end = boundaries.endAt(i);
        TextToken cluster(token.m_frameText, start, end, token.m_type,
                          token.m_isFirstLine);
        widest = std::max(widest, cluster.width());
        start = end;
    }
    // Keep what the whole word carries besides its glyphs (word spacing,
    // text-indent) so that the result never exceeds the unbroken width.
    return std::min(wordWidth, widest + (wordWidth - token.width()));
}

void PreferredWidthContext::handleTextToken(TextToken& token)
{
    if (m_isPendingWrapLine) {
        breakLine(true, false);
    }

    bool wraps = token.m_frameText->shouldWrapLines();
    m_isWordAtLast = token.m_type == WordType::General;
    if (token.m_type != WordType::General) {
        updateCurrentLineWidthByWordWidth();
        // White space that does not wrap goes on with the word.
        if (wraps || token.m_type == WordType::ForcedNewline) {
            m_wordGoesOn = false;
        }
    }

    if (token.m_type == WordType::CollapsibleWhiteSpace &&
        isWhiteSpaceAtLast()) {
        return;
    }

    LayoutUnit w = token.width() + wordSpacing(token);
    bool splitsAnywhere = false;
    if (token.m_type != WordType::CollapsibleWhiteSpace) {
        if (token.m_type == WordType::General) {
            w = widthAppliedByTextIndent(w);
            if (wraps && token.m_frameText->style()->wordWrap() ==
                             AnywhereWordWrapValue) {
                // overflow-wrap: anywhere puts a soft wrap opportunity between
                // grapheme clusters, so the word joins no neighbour.
                updatePreferredMinWidth(minContentWidth(token, w));
                splitsAnywhere = true;
            }
        }
        w += m_unprocessedStartingMBPWidth;
    }

    if (splitsAnywhere) {
        m_wordGoesOn = false;
        m_wordSoFar = 0;
        m_wordSpaces = 0;
    } else if (token.m_type == WordType::General) {
        // css-text-3 §5.1: an inline box boundary is no soft wrap
        // opportunity, and text that does not wrap has none within it. A word
        // ends where line layout ends it
        // (LineFormattingContext::handleTextToken).
        if (!m_wordGoesOn) {
            m_wordSoFar = 0;
            m_wordSpaces = 0;
        }
        m_wordGoesOn = true;
        extendWord(m_wordSpaces + w);
        m_wordSpaces = 0;
        m_wordGoesOn =
            !isSoftWrapOpportunityAfter(token.m_frameText, token.m_end, wraps);
    } else if (m_wordGoesOn) {
        m_wordSpaces += w;
    }

    setIsWhiteSpaceAtLast(token.m_type == WordType::CollapsibleWhiteSpace, w);
    updateCurrentLineWidth(token.m_frameText, w, token.m_type);
}

void PreferredWidthContext::updateUnprocessedStartingMBPWidth(Frame* f)
{
    m_unprocessedStartingMBPWidth += startingMBPWidth(f);
}

void PreferredWidthContext::updateCurrentLineWidth(Frame* f, LayoutUnit w,
                                                   WordType type)
{
    if (f->isFloating()) {
        if (canInsertFloatingBox(f)) {
            if (canAppendToCurrentLine(w)) {
                m_currentLineWidth += w;
            } else {
                breakLine(true, false);
                m_currentLineWidth = w;
            }
        } else {
            breakLine(false, false);
            m_hasFloat = HasNone;
            m_currentLineWidth = w;
        }
    } else if (type == WordType::ForcedNewline) {
        // In compute preferred width, even if trying break line here, it is
        // okay. Because we care only the longest width not the exact layout
        // result.
        breakLine(false, false);
    } else if (f->shouldWrapLines() && !f->isDirectDescendantOfTableCellBox()) {
        if ((!m_hasAppliedTextIndent || hasFloatingBoxAlreadyInLineBox()) &&
            f->isFrameText() && type == WordType::General) {
            m_wordWidth += w;
        } else if (canAppendToCurrentLine(w)) {
            m_currentLineWidth += w;
        } else {
            if (type == WordType::CollapsibleWhiteSpace) {
                m_currentLineWidth += w;
                m_isPendingWrapLine = true;
            } else {
                breakLine(true, false);
                if (type == WordType::General) {
                    m_currentLineWidth = w;
                }
            }
        }
    } else {
        m_currentLineWidth += w;
    }

    if (type == WordType::General && !f->isFloating()) {
        m_unprocessedStartingMBPWidth = 0;
    }
}

void PreferredWidthContext::handleFloatingBox(Frame* f, LayoutUnit w)
{
    updateCurrentLineWidth(f, w);

    if (f->usedFloating() == LeftFloatValue) {
        m_hasFloat |= HasLeft;
    } else {
        m_hasFloat |= HasRight;
    }
}

// A table in the collapsing border model is as wide as half of its outer
// collapsed borders, not its own (CSS2 §17.6.2).
static Optional<LayoutUnit> collapsedBorderWidth(LayoutContext& ctx, Frame* f,
                                                 FrameBox::BoxSide side)
{
    if (!f->isFrameTableBox()) {
        return Optional<LayoutUnit>();
    }
    Optional<LayoutBoxSurroundData> border =
        f->asFrameTableBox()->resolveCollapsedBorders(ctx);
    if (!border) {
        return Optional<LayoutUnit>();
    }
    return side == FrameBox::LeftSide ? border.value().left()
                                      : border.value().right();
}

LayoutUnit PreferredWidthContext::leftMBPWidth(Frame* f)
{
    LayoutUnit width;
    LayoutUnit unused;
    BorderData border = f->style()->border();
    Length borderLeftWidth = border.left().width();
    Length paddingLeft = f->style()->padding().left();
    Length marginLeft = f->style()->margin().left();

    Optional<LayoutUnit> collapsed =
        collapsedBorderWidth(layoutContext(), f, FrameBox::LeftSide);
    if (collapsed) {
        width += collapsed.value();
    } else if (borderLeftWidth.isDefinite(false)) {
        width += borderLeftWidth.specifiedValue(unused, f);
    }

    if (paddingLeft.isDefinite(false) && !f->isPaddingIgnored()) {
        width += paddingLeft.specifiedValue(unused, f);
    }

    if (marginLeft.isDefinite(false)) {
        width += marginLeft.specifiedValue(unused, f);
    }

    return width;
}

LayoutUnit PreferredWidthContext::rightMBPWidth(Frame* f)
{
    LayoutUnit width;
    LayoutUnit unused;
    BorderData border = f->style()->border();
    LengthData padding = f->style()->padding();
    LengthData margin = f->style()->margin();
    Length borderRightWidth = border.right().width();
    Length paddingRight = padding.right();
    Length marginRight = margin.right();

    Optional<LayoutUnit> collapsed =
        collapsedBorderWidth(layoutContext(), f, FrameBox::RightSide);
    if (collapsed) {
        width += collapsed.value();
    } else if (borderRightWidth.isDefinite(false)) {
        width += borderRightWidth.specifiedValue(unused, f);
    }

    if (paddingRight.isDefinite(false) && !f->isPaddingIgnored()) {
        width += paddingRight.specifiedValue(unused, f);
    }

    if (marginRight.isDefinite(false)) {
        width += marginRight.specifiedValue(unused, f);
    }

    return width;
}

LayoutUnit PreferredWidthContext::startingMBPWidth(Frame* f)
{
    LayoutUnit w;
    if (f->style()->direction() == LtrDirectionValue) {
        w = leftMBPWidth(f);
    } else {
        w = rightMBPWidth(f);
    }
    return w;
}

LayoutUnit PreferredWidthContext::endingMBPWidth(Frame* f)
{
    LayoutUnit w;
    if (f->style()->direction() == LtrDirectionValue) {
        w = rightMBPWidth(f);
    } else {
        w = leftMBPWidth(f);
    }
    return w;
}

LayoutUnit PreferredWidthContext::mbpWidth(Frame* f)
{
    return leftMBPWidth(f) + rightMBPWidth(f);
}

std::pair<LayoutUnit, LayoutUnit>
PreferredWidthContext::preferredWidthsWithNewContext(Frame* f)
{
    LayoutUnit mbpWidth = this->mbpWidth(f);
    Length width = f->style()->width();
    // css-sizing-3 §5.2: a box sized as min-content or max-content
    // contributes that size, which ignores the available space, as both its
    // min-content and max-content contribution.
    LayoutUnit remainingWidth = m_remainingWidth - mbpWidth;
    if (width.isMinContent() || width.isMaxContent() ||
        m_remainingWidth == intMaxForLayoutUnit) {
        remainingWidth = intMaxForLayoutUnit;
    }
    PreferredWidthContext newCtx(m_layoutContext, this, f, m_owner,
                                 remainingWidth);
    newCtx.computePreferredWidth();
    LayoutUnit preferredWidth = width.isMinContent()
                                    ? newCtx.preferredMinWidth()
                                    : newCtx.preferredWidth();
    LayoutUnit preferredMinWidth =
        width.isMaxContent() ? preferredWidth : newCtx.preferredMinWidth();

    auto& floatContext = nearestFloatContext();
    if (f->usedClear() & ClearValue::LeftClearValue) {
        floatContext.m_floatLeftWidth = 0;
    }
    if (f->usedClear() & ClearValue::RightClearValue) {
        floatContext.m_floatRightWidth = 0;
    }

    if (f->usedFloating() & FloatValue::LeftFloatValue) {
        floatContext.m_floatLeftWidth += (preferredWidth + mbpWidth);
    } else if (f->usedFloating() & FloatValue::RightFloatValue) {
        floatContext.m_floatRightWidth += (preferredWidth + mbpWidth);
    }

    return std::make_pair(preferredWidth + mbpWidth,
                          preferredMinWidth + mbpWidth);
}

void PreferredWidthContext::computePreferredWidthInline(Frame* parent)
{
    Frame* f = parent->firstChild();
    while (f) {
        if (f->isAbsolutePositioned()) {
            f = f->next();
            continue;
        }

        // Atomic inlines, floats and line breaks end a word, except a float
        // in text that does not wrap (LineFormattingContext::insertWordBefore).
        if (!f->isFrameText() && !f->isFrameInline() &&
            !(f->isFloating() && !parent->shouldWrapLines())) {
            m_wordGoesOn = false;
            m_isWordAtLast = false;
        }

        if (f->isFrameBlockBox()) {
            if (isPendingWrapLine()) {
                breakLine(true, false);
            }

            updateCurrentLineWidthByWordWidth();

            auto widths = preferredWidthsWithNewContext(f);
            LayoutUnit pMinWidth = widths.second;
            LayoutUnit pWidth = widths.first;

            if (f->isFloating()) {
                updatePreferredMinWidth(pMinWidth);
                handleFloatingBox(f, pWidth);
            } else {
                LayoutUnit oldTextIndent = m_textIndentWidth;
                pMinWidth = widthAppliedByTextIndent(pMinWidth);
                updatePreferredMinWidth(pMinWidth);
                m_textIndentWidth = oldTextIndent;
                pWidth = widthAppliedByTextIndent(pWidth);
                setIsWhiteSpaceAtLast(false, 0);
                updateCurrentLineWidth(f,
                                       pWidth + m_unprocessedStartingMBPWidth);
            }
        } else if (f->isFrameReplaced()) {
            f->computePreferredWidth(*this);
            LayoutUnit mbp = mbpWidth(f);
            updatePreferredMinWidth(preferredMinWidth() + mbp);
            updateCurrentLineWidth(f, mbp);
        } else {
            f->computePreferredWidth(*this);
        }

        f = f->next();
    }
}

bool FrameText::isSelfCollapsingBlock(LayoutContext& ctx)
{
    return text()->containsOnlyWhitespace();
}

void FrameText::computePreferredWidth(PreferredWidthContext& ctx)
{
    tokenizeText(ctx.layoutContext().starfish(), this, ctx);
}

void FrameInline::computePreferredWidth(PreferredWidthContext& ctx)
{
    ctx.updateUnprocessedStartingMBPWidth(this);

    ctx.computePreferredWidthInline(this);

    if (ctx.unprocessedStartingMBPWidth() > 0) {
        // An empty box joins the word it is in.
        ctx.extendWord(ctx.unprocessedStartingMBPWidth());
        ctx.updateCurrentLineWidth(this, ctx.unprocessedStartingMBPWidth());
    }

    ctx.setCurrentLineWidth(ctx.currentLineWidth() + ctx.endingMBPWidth(this));
    ctx.extendWord(ctx.endingMBPWidth(this));
}

void FrameReplaced::computePreferredWidth(PreferredWidthContext& ctx)
{
    if (ctx.isPendingWrapLine()) {
        ctx.breakLine(true, false);
    }

    ctx.updateCurrentLineWidthByWordWidth();

    Length width = style()->width();
    Length height = style()->height();
    BoxSizingValue boxSizing = style()->boxSizing();
    LayoutUnit intrinsicWidth, intrinsicHeight, w, h;
    FrameBox* cb = containingBlock(this);
    MBPRestorer restorer(this);
    computeBorderMarginPadding(ctx.layoutContext(), cb->contentWidth());
    LayoutUnit parentContentWidth, parentContentHeight;
    Length parentHeightLength;
    bool parentHasFixedHeight;
    bool hasAspectRatio;

    parentContentWidth = cb->contentWidth();
    parentHasFixedHeight = ctx.layoutContext().parentHasFixedHeight(this);

    if (parentHasFixedHeight) {
        parentContentHeight = ctx.layoutContext().parentFixedHeight(this);
        parentHeightLength = Length(Length::Fixed, parentContentHeight);
    } else {
        parentHeightLength = Length(Length::Auto);
    }

    computeIntrinsicSize(ctx.layoutContext(), intrinsicWidth, intrinsicHeight,
                         hasAspectRatio, parentContentWidth, parentHeightLength,
                         true);

    if (width.isDefinite(false)) {
        LayoutUnit unused;
        w = width.specifiedValue(unused, this);
        w = widthAfterApplyingMinMaxWidths(ctx.layoutContext(), w, unused,
                                           true);
    } else {
        LayoutSize size = contentSizeConsiderContainingBlockWidth(
            intrinsicWidth, intrinsicHeight, parentContentWidth,
            cb->isFlexItem());
        w = size.width();
        h = size.height();

        if (height.isDefinite(parentHasFixedHeight)) {
            h = height.specifiedValue(parentContentHeight, this);
            h = contentHeightAfterApplyingBoxSizing(h);

            if (hasAspectRatio) {
                w = h *
                    (intrinsicWidth.toDouble() / intrinsicHeight.toDouble());
            }
        }

        auto widthAndHeight = minMaxWidthAndHeightAppliedIfNeeds(
            ctx.layoutContext(), w, h, parentContentWidth, parentContentHeight,
            hasAspectRatio, parentHasFixedHeight, true);

        w = widthAndHeight.first;
    }

    if (isFloating()) {
        ctx.updatePreferredMinWidth(w);
        ctx.handleFloatingBox(this, w);
    } else {
        w = ctx.widthAppliedByTextIndent(w);
        // A percentage width, from CSS or the width attribute it overrides,
        // makes the min-content contribution compressible.
        if (width.isPercent() ||
            (width.isAuto() && hasPercentageWidthAttribute())) {
            LayoutUnit minWidth = (w == 0) ? 0 : 1;
            ctx.updatePreferredMinWidth(minWidth);
        } else {
            ctx.updatePreferredMinWidth(w);
        }
        ctx.setIsWhiteSpaceAtLast(false, 0);
        ctx.updateCurrentLineWidth(this, w + ctx.unprocessedStartingMBPWidth());
    }
}

void FrameLineBreak::computePreferredWidth(PreferredWidthContext& ctx)
{
    ctx.updateCurrentLineWidthByWordWidth();

    if (ctx.isPendingWrapLine()) {
        if (dontClear(ctx.hasFloat(), this)) {
            ctx.breakLine(true, true);
        }
    } else {
        ctx.breakLine(false, true);
    }
}

void FrameBlockBox::computePreferredWidth(PreferredWidthContext& ctx)
{
    if (!isNecessaryBlockBox()) {
        return;
    }

    FrameBox* cb = containingBlock(this);
    MBPRestorer restorer(this);
    computeBorderMarginPadding(ctx.layoutContext(), cb->contentWidth());
    Length width = style()->width();

    // css-sizing-4 5.1: with a preferred aspect ratio and a definite height
    // the min-content and max-content widths are the width the ratio gives.
    Optional<LayoutUnit> widthFromRatio;
    double ratio = 0;
    if (width.isIntrinsicOrAuto() &&
        !(this == ctx.owner() && ctx.ignoresOwnerAspectRatio())) {
        ratio = preferredAspectRatio();
        if (ratio) {
            Optional<LayoutUnit> height =
                definiteContentHeight(ctx.layoutContext(), cb);
            if (height) {
                widthFromRatio =
                    contentWidthFromAspectRatio(ratio, height.value());
            }
        }
    }

    if (widthFromRatio) {
        LayoutUnit w = widthAfterApplyingAspectRatioConstraints(
            ctx.layoutContext(), cb, ratio, widthFromRatio.value(),
            cb->contentWidth(), true);
        ctx.updatePreferredMinWidth(w);
        ctx.updatePreferredWidth(w);
    } else if (width.isDefinite(false) && this != ctx.owner()) {
        LayoutUnit unused;
        LayoutUnit w = width.specifiedValue(unused, this);
        w = contentWidthAfterApplyingBoxSizing(w);
        ctx.updatePreferredMinWidth(w);
        ctx.updatePreferredWidth(w);
    } else if (!hasInlineSizeContainment()) {
        if (hasBlockFlow()) {
            Frame* f = firstChild();
            LayoutUnit w;
            while (f) {
                auto widths =
                    ctx.preferredWidthsWithNewContext(f->asFrameBox());

                if (f->needToEstablishBlockFormattingContext()) {
                    if (f->isNormalFlow()) {
                        if (f->usedClear() & ClearValue::LeftClearValue) {
                            ctx.floatLeftWidth() = 0;
                        }
                        if (f->usedClear() & ClearValue::RightClearValue) {
                            ctx.floatRightWidth() = 0;
                        }

                        w = std::max(w, widths.first + ctx.floatLeftWidth() +
                                            ctx.floatRightWidth());
                    } else {
                        w = std::max(w, widths.first);
                    }
                } else {
                    if (!f->isAnonymous() && f->isNormalFlow()) {
                        ctx.floatLeftWidth() = 0;
                        ctx.floatRightWidth() = 0;
                    }
                    w = std::max(w, widths.first);
                }

                ctx.updatePreferredMinWidth(widths.second);
                f = f->next();
            }
            ctx.updatePreferredWidth(w);
        } else {
            bool isFirstLineCandidate =
                !isAnonymous() ||
                ctx.layoutContext().checkIfThisIsFirstLineCandidate(this);
            if (isFirstLineCandidate) {
                Length textIndent = style()->textIndent();
                // A percentage refers to this box's own inline size, which
                // these widths determine: it is cyclic and resolves against
                // zero here (css-text-3 §8.1, css-sizing-3 §5.2.1).
                LayoutUnit textIndentWidth =
                    textIndent.specifiedValue(LayoutUnit(), this);
                ctx.setTextIndentWidth(textIndentWidth);
            }
            ctx.computePreferredWidthInline(this);
            if (isFirstLineCandidate) {
                if (ctx.hasAppliedTextIndent()) {
                    ctx.layoutContext().registerFirstLineCandidate(this);
                }
            }
            ctx.finishLine(false);

            // if FrameBlockBox doesn't allow line-break with content is bigger
            // than FrameBlockBox
            // we should update minimum preferred width as preferred width
            if (style()->textWrapMode() ==
                TextWrapModeValue::NoWrapTextWrapModeValue) {
                ctx.updatePreferredMinWidth(ctx.preferredWidth());
            }
        }
    }

    // css-sizing-4 5.2: a definite min-height carries over to the intrinsic
    // widths through the preferred aspect ratio.
    if (ratio && !widthFromRatio) {
        LayoutUnit transferred = widthAfterApplyingAspectRatioConstraints(
            ctx.layoutContext(), cb, ratio, LayoutUnit(0), cb->contentWidth(),
            false);
        ctx.updatePreferredMinWidth(transferred);
        ctx.updatePreferredWidth(transferred);
    }

    if (this == ctx.owner() && ctx.measuresOwnerSize()) {
        return;
    }

    // CSS Sizing defines both intrinsic contributions with min/max constraints.
    LayoutUnit unused;
    ctx.setPreferredWidths(
        widthAfterApplyingMinMaxWidths(ctx.layoutContext(),
                                       ctx.preferredWidth(), unused, true),
        widthAfterApplyingMinMaxWidths(ctx.layoutContext(),
                                       ctx.preferredMinWidth(), unused, true));
}

void FrameFlexibleBox::computePreferredWidth(PreferredWidthContext& ctx)
{
    if (!isNecessaryBlockBox()) {
        return;
    }

    FrameBox* cb = containingBlock(this);
    MBPRestorer restorer(this);
    computeBorderMarginPadding(ctx.layoutContext(), cb->contentWidth());
    Length width = style()->width();

    // Measuring itself, a box sizes its content, as a block does.
    if (width.isDefinite(false) && this != ctx.owner()) {
        LayoutUnit unused;
        LayoutUnit w = width.specifiedValue(unused, this);
        w = contentWidthAfterApplyingBoxSizing(w);
        ctx.updatePreferredMinWidth(w);
        ctx.updatePreferredWidth(w);
    } else if (!hasInlineSizeContainment()) {
        FlexFormattingContext fCtx(ctx.layoutContext(), this,
                                   ctx.remainingWidth(), false);
        Frame* f = firstChild();
        // TODO: Implement following
        // https://www.w3.org/TR/css-flexbox-1/#intrinsic-sizes
        if (fCtx.isMainAxisInInlineAxis()) {
            float maxContentFlexGrowFraction = 0;
            float maxContentFlexShrinkFraction = 0;
            Frame* f = firstChild();
            while (f) {
                if (!f->isFlexItem()) {
                    f = f->next();
                    continue;
                }

                FrameBox* flexItem = f->asFrameBox();
                LayoutUnit mbpWidth = ctx.mbpWidth(f);
                LayoutUnit basisSize = fCtx.basisSize(flexItem);
                LayoutUnit outerBasisSize = basisSize + mbpWidth;
                LayoutUnit maxContentContributeSize =
                    ctx.preferredWidthsWithNewContext(f->asFrameBox()).first;
                Length width = flexItem->style()->width();
                LayoutUnit unused;
                if (width.isDefinite(false)) {
                    maxContentContributeSize = std::max(
                        maxContentContributeSize,
                        LayoutUnit(width.specifiedValue(unused, flexItem)));
                }
                if (flexItem->style()->flexGrow() != 0) {
                    maxContentContributeSize =
                        std::min(maxContentContributeSize, basisSize);
                }
                if (flexItem->style()->flexShrink() == 0) {
                    maxContentContributeSize =
                        std::max(maxContentContributeSize, basisSize);
                }
                maxContentContributeSize =
                    flexItem->widthAfterApplyingMinMaxWidths(
                        ctx.layoutContext(), maxContentContributeSize, unused,
                        true);
                LayoutUnit diff = maxContentContributeSize - outerBasisSize;
                if (diff > 0) {
                    if (f->style()->flexGrow() > 0) {
                        maxContentFlexGrowFraction =
                            std::max(maxContentFlexGrowFraction,
                                     std::floor(diff / f->style()->flexGrow()));
                    }
                } else if (diff < 0) {
                    if (f->style()->flexShrink() > 0 && basisSize > 0) {
                        maxContentFlexShrinkFraction = std::max(
                            maxContentFlexShrinkFraction,
                            std::floor(-diff /
                                       (f->style()->flexShrink() * basisSize)));
                    }
                }

                f = f->next();
            }

            f = firstChild();
            LayoutUnit w;
            LayoutUnit totalPreferredMinWidth;
            LayoutUnit maxPreferredMinWidth;
            // CSS Box Alignment gutters contribute like fixed-size margins
            // between adjacent items. Resolve cyclic percentages against zero.
            const Length& gap = style()->columnGap();
            LayoutUnit gapWidth =
                gap.isSpecified()
                    ? std::max(LayoutUnit(0),
                               LayoutUnit(gap.specifiedValue(0, this)))
                    : LayoutUnit(0);
            bool hasPreviousItem = false;
            while (f) {
                if (!f->isFlexItem()) {
                    f = f->next();
                    continue;
                }

                FrameBox* flexItem = f->asFrameBox();
                LayoutUnit basisSize = fCtx.basisSize(flexItem);
                LayoutUnit mbpWidth = flexItem->mbpWidth();
                LayoutUnit unused;
                LayoutUnit itemWidth = basisSize;
                if (maxContentFlexGrowFraction > maxContentFlexShrinkFraction) {
                    itemWidth =
                        f->style()->flexGrow() * maxContentFlexGrowFraction;
                } else if (maxContentFlexShrinkFraction >
                           maxContentFlexGrowFraction) {
                    itemWidth = f->style()->flexShrink() * basisSize *
                                -maxContentFlexShrinkFraction;
                }
                itemWidth = flexItem->widthAfterApplyingMinMaxWidths(
                    ctx.layoutContext(), itemWidth, unused, true);
                if (hasPreviousItem) {
                    w += gapWidth;
                    totalPreferredMinWidth += gapWidth;
                }
                hasPreviousItem = true;
                w += itemWidth;
                w += mbpWidth;

                auto preferredWidths =
                    ctx.preferredWidthsWithNewContext(f->asFrameBox());
                totalPreferredMinWidth += preferredWidths.second;
                if (maxPreferredMinWidth < preferredWidths.second) {
                    maxPreferredMinWidth = preferredWidths.second;
                }
                f = f->next();
            }

            if (w > ctx.remainingWidth()) {
                f = firstChild();

                LayoutUnit minWidth;
                if (maxPreferredMinWidth > ctx.remainingWidth()) {
                    minWidth = totalPreferredMinWidth;
                } else {
                    minWidth =
                        std::min(totalPreferredMinWidth, maxPreferredMinWidth);
                }

                FlexWrapValue flexWrap = style()->flexWrap();
                if (flexWrap == NoWrapFlexWrapValue) {
                    ctx.updatePreferredMinWidth(minWidth);
                    ctx.updatePreferredWidth(ctx.remainingWidth());
                } else {
                    if (maxPreferredMinWidth > ctx.remainingWidth()) {
                        ctx.updatePreferredMinWidth(maxPreferredMinWidth);
                        ctx.updatePreferredWidth(maxPreferredMinWidth);
                    } else {
                        ctx.updatePreferredMinWidth(ctx.remainingWidth());
                        ctx.updatePreferredWidth(ctx.remainingWidth());
                    }
                }
            } else {
                ctx.updatePreferredWidth(w);
                // css-flexbox-1 §9.9.1: a multi-line container's min-content
                // size is its largest item's min-content contribution.
                bool isMultiLine = style()->flexWrap() != NoWrapFlexWrapValue;
                ctx.updatePreferredMinWidth(isMultiLine
                                                ? maxPreferredMinWidth
                                                : totalPreferredMinWidth);
            }
        } else {
            Frame* f = firstChild();
            LayoutUnit w;
            while (f) {
                if (!f->isFlexItem()) {
                    f = f->next();
                    continue;
                }

                auto widths =
                    ctx.preferredWidthsWithNewContext(f->asFrameBox());
                w = std::max(w, widths.first);
                ctx.updatePreferredMinWidth(widths.second);
                f = f->next();
            }
            ctx.updatePreferredWidth(w);
        }
    }

    if (this == ctx.owner() && ctx.measuresOwnerSize()) {
        return;
    }

    LayoutUnit unused;
    ctx.setPreferredWidths(
        widthAfterApplyingMinMaxWidths(ctx.layoutContext(),
                                       ctx.preferredWidth(), unused, true),
        widthAfterApplyingMinMaxWidths(ctx.layoutContext(),
                                       ctx.preferredMinWidth(), unused, true));
}

void FrameGridBox::computePreferredWidth(PreferredWidthContext& ctx)
{
    LayoutUnit gridPreferredWidth = 0;
    LayoutUnit gridPreferredMinWidth = 0;

    Length width = style()->width();
    // Measuring itself, a box sizes its content, as a block does.
    if (width.isDefinite(false) && this != ctx.owner()) {
        LayoutUnit unused;
        gridPreferredWidth = width.specifiedValue(unused, this);
        gridPreferredWidth =
            contentWidthAfterApplyingBoxSizing(gridPreferredWidth);
        gridPreferredMinWidth = gridPreferredWidth;
        ctx.updatePreferredMinWidth(gridPreferredMinWidth);
        ctx.updatePreferredWidth(gridPreferredWidth);
    } else {
        LayoutUnit availableWidth = 0;
        if (!canStratchItem()) {
            availableWidth = ctx.remainingWidth();
        }

        // Computing the preferred width below runs a full grid track sizing
        // that lays out -- and then deliberately dirties -- this grid and all
        // of its items. Reuse the previous result while the grid is clean, so
        // measuring an ancestor doesn't re-dirty (and later re-lay) every
        // clean grid in its subtree on every pass.
        if (!needsLayout()) {
            FlexItemMeasureMemo* memo = flexItemMeasureMemo();
            FlexItemMeasureMemo::GridPreferredWidthEntry* entry =
                memo ? memo->findGridPreferredWidth(availableWidth) : nullptr;
            if (entry) {
                gridPreferredWidth = entry->m_value;
                gridPreferredMinWidth = gridPreferredWidth;
                ctx.updatePreferredWidth(gridPreferredWidth);
                ctx.updatePreferredMinWidth(gridPreferredMinWidth);
                return;
            }
        }

        GridFormattingContext gridFormattingContext(ctx.layoutContext(), this,
                                                    availableWidth);

        gridFormattingContext.computeColumnsAndRows(
            /*measuringPreferredWidth*/ true);
        gridPreferredWidth = gridFormattingContext.preferredWidth();
        gridPreferredMinWidth = gridPreferredWidth;
        ctx.updatePreferredWidth(gridPreferredWidth);
        ctx.updatePreferredMinWidth(gridPreferredMinWidth);

        ensureFlexItemMeasureMemo()->storeGridPreferredWidth(
            availableWidth, gridPreferredWidth);

        // FIXME
        // Implement own logic without calling layout like flex
        markNeedsLayout();

        Frame* f = firstChild();
        while (f) {
            if (!f->isGridItem()) {
                f = f->next();
                continue;
            }
            f->markNeedsLayout();
            f = f->next();
        }
    }
}

void FrameTableBox::computePreferredWidth(PreferredWidthContext& ctx)
{
    // The border and padding read below may not be laid out yet.
    MBPRestorer restorer(this);
    computeBorderMarginPadding(ctx.layoutContext(),
                               containingBlock(this)->contentWidth());
    LayoutUnit unused;
    LayoutUnit borderSpacing = usedHorizontalBorderSpacing();

    LayoutUnit tablePreferredWidth = 0;
    LayoutUnit tablePreferredMinWidth = 0;
    Length width = style()->width();
    // Measuring itself, a box sizes its content, as a block does.
    bool usesWidth = width.isDefinite(false) && this != ctx.owner();
    // Percentages are cyclic here and ignored, as for other boxes.
    Length minWidth = style()->minWidth();
    Length maxWidth = style()->maxWidth();
    bool hasMinWidth = minWidth.isDefinite(false) || minWidth.isIntrinsic();
    bool hasMaxWidth = maxWidth.isDefinite(false) || maxWidth.isIntrinsic();
    bool fixedMode = isInFixedMode();
    if (!usesWidth || hasMinWidth || hasMaxWidth) {
        // calCellWidth() would rewrite the laid-out columns, which a layout
        // skipped after this query would keep using.
        GCVector<ColSizeStruct*> columnWidths;
        collectColumnWidthInfo(ctx.layoutContext(), columnWidths, false);
        if (fixedMode) {
            collectColBoxes();
            collectCellsInTheFirstRow();
        }
        tablePreferredWidth += borderSpacing;
        tablePreferredMinWidth += borderSpacing;
        for (size_t i = 0; i < columnWidths.size(); i++) {
            tablePreferredWidth += columnWidths[i]->maxCellWidth;
            tablePreferredMinWidth += fixedMode ? fixedModeColumnWidth(i)
                                                : columnWidths[i]->minCellWidth;
            tablePreferredWidth += borderSpacing;
            tablePreferredMinWidth += borderSpacing;
        }
    }
    // The table's min-/max-content widths, without border and padding.
    LayoutUnit minContentWidth = tablePreferredMinWidth;
    LayoutUnit maxContentWidth = tablePreferredWidth;
    if (usesWidth) {
        tablePreferredWidth =
            borderBoxWidth(width, unused) - borderWidth() - paddingWidth();
        tablePreferredMinWidth = tablePreferredWidth;
    }
    // css-tables-3 §3.9.1: the table is at least as wide as its captions.
    LayoutUnit captionWidth = captionMinContentWidth(ctx.layoutContext());
    minContentWidth = std::max(minContentWidth, captionWidth);
    maxContentWidth = std::max(maxContentWidth, captionWidth);
    tablePreferredMinWidth = std::max(tablePreferredMinWidth, captionWidth);
    tablePreferredWidth = std::max(tablePreferredWidth, captionWidth);

    if ((hasMinWidth || hasMaxWidth) &&
        !(this == ctx.owner() && ctx.measuresOwnerSize())) {
        // The min-width and max-width clamp the contributions as they clamp
        // the width in calCellWidth().
        LayoutUnit bp = borderWidth() + paddingWidth();
        auto clamp = [&](LayoutUnit w, LayoutUnit availableWidth) {
            auto resolve = [&](Length l) {
                return resolveMinMaxWidth(l, unused, availableWidth,
                                          minContentWidth + bp,
                                          maxContentWidth + bp) -
                       bp;
            };
            if (hasMaxWidth) {
                w = std::min(w, resolve(maxWidth));
                if (!fixedMode) {
                    w = std::max(w, minContentWidth);
                }
            }
            if (hasMinWidth) {
                w = std::max(w, resolve(minWidth));
            }
            return w;
        };
        // css-sizing-3 §5.2: the max-content contribution fits into
        // unbounded space and the min-content one into none.
        tablePreferredWidth =
            clamp(tablePreferredWidth, LayoutUnit(intMaxForLayoutUnit));
        tablePreferredMinWidth = clamp(tablePreferredMinWidth, LayoutUnit());
    }

    LayoutUnit oldTextIndentWidth = ctx.textIndentWidth();
    tablePreferredMinWidth =
        ctx.widthAppliedByTextIndent(tablePreferredMinWidth);
    ctx.updatePreferredMinWidth(tablePreferredMinWidth);
    ctx.setTextIndentWidth(oldTextIndentWidth);
    tablePreferredWidth = ctx.widthAppliedByTextIndent(tablePreferredWidth);
    ctx.updatePreferredWidth(tablePreferredWidth);
}

void FrameBlockBox::paintChildrenWith(PaintingContext& ctx)
{
    if (hasBlockFlow()) {
        FrameBox::paintChildrenWith(ctx);
    } else {
        if (ctx.m_paintingStage == PaintingNormalFlowInline) {
            paintInlineContentBlock(ctx.m_canvas, ctx.m_memos);
        }
    }
}

void FrameBlockBox::paintInlineContentBlock(Canvas* canvas,
                                            PaintPassMemos* memos)
{
    PaintingInlineStage stage = PaintingInlineBox;

    LayoutRect clipRect;
    bool hasClipRect = canvas->clipBoundingRect(clipRect);
    if (hasClipRect) {
        // Guard against fixed-point/device rounding at the clip edges.
        clipRect = LayoutRect(clipRect.x() - 1, clipRect.y() - 1,
                              clipRect.width() + 2, clipRect.height() + 2);
    }

    LayoutUnit dx, dy;
    while (stage != PaintingInlineStageEnd) {
        for (size_t i = 0; i < m_lineBoxes.size(); i++) {
            LineBox& b = *m_lineBoxes[i];
            LayoutUnit ldx = b.frameRect().x();
            LayoutUnit ldy = b.frameRect().y();
            if (hasClipRect) {
                LayoutRect e = b.paintExtent(memos);
                e.setX(e.x() + ldx);
                e.setY(e.y() + ldy);
                if (!clipRect.intersects(e)) {
                    continue;
                }
            }
            dx += ldx;
            dy += ldy;
            b.paintInlineContent(canvas, stage, dx, dy, memos);
            dx -= ldx;
            dy -= ldy;
        }
        stage = (PaintingInlineStage)(stage + 1);
    }
}

void FrameBlockBox::paintContent(PaintingContext& ctx)
{
    if (canSkipPaintingStage(ctx)) {
        return;
    }

    ctx.m_canvas->save();

    if (shouldResetTextDecoration()) {
        ctx.m_canvas->resetTextDecorationData();
    } else {
        ctx.m_canvas->mergeTextDecorationData(style());
    }

    bool overflowApplied = shouldApplyOverflow();

    if (style()->visibility() == VisibilityValue::HiddenVisibilityValue) {
        ctx.m_canvas->setVisible(false);
    } else {
        ctx.m_canvas->setVisible(true);
    }

    STARFISH_ASSERT(!isPositioned());

    if (isFlexItem()) {
        if (ctx.m_paintingStage == PaintingNormalFlowInline) {
            paintBackgroundAndBorders(ctx.m_canvas);
        }
    } else if (isFloating()) {
        if (ctx.m_paintingStage == PaintingNonPositionedFloats) {
            paintBackgroundAndBorders(ctx.m_canvas);
        }
    } else {
        if (ctx.m_paintingStage == PaintingNormalFlowBlock) {
            paintBackgroundAndBorders(ctx.m_canvas);
        }
    }

    if (overflowApplied) {
        ctx.m_canvas->save();
        applyOverflowClip(ctx.m_canvas);
        ctx.m_canvas->translate(-scrollLeft(), -scrollTop());
    }

    if (isFlexItem()) {
        if (ctx.m_paintingStage == PaintingNormalFlowInline) {
            PaintingContext ctx2(ctx.m_canvas);
            while (ctx2.m_paintingStage != PaintingStageEnd) {
                paintChildrenWith(ctx2);
                ctx2.m_paintingStage =
                    (PaintingStage)(ctx2.m_paintingStage + 1);
            }
            paintOutline(ctx.m_canvas);
        }
    } else if (isFloating()) {
        if (ctx.m_paintingStage == PaintingNonPositionedFloats) {
            paintChildrenWith(ctx);
            paintOutline(ctx.m_canvas);
        } else {
            paintChildrenWith(ctx);
        }
    } else if (!hasBlockFlow()) {
        if (ctx.m_paintingStage == PaintingNormalFlowInline) {
            paintInlineContentBlock(ctx.m_canvas, ctx.m_memos);
            paintOutline(ctx.m_canvas);
        }
    } else {
        if (ctx.m_paintingStage == PaintingNormalFlowBlock) {
            paintChildrenWith(ctx);
            paintOutline(ctx.m_canvas);
        } else {
            paintChildrenWith(ctx);
        }
    }

    if (overflowApplied) {
        ctx.m_canvas->restore();
    }

    if (overflowApplied && ctx.m_paintingStage == PaintingNormalFlowInline) {
        if (node() && node()->isElement()) {
            Scrolling::paintScrollbars<Canvas*>(
                node()->asElement()->rareMembers()
                    ? node()->asElement()->rareMembers()->m_scrolling
                    : nullptr,
                ctx.m_canvas, this, appliedOverflowX(), appliedOverflowY());
        }
    }

    ctx.m_canvas->restore();
}

void* InlineTextBox::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(InlineTextBox));
    bool& typeInited = GCDescriptorCache<InlineTextBox>::inited;
    GC_descr& descr = GCDescriptorCache<InlineTextBox>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(InlineTextBox)] = { 0 };
        InlineTextBox::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(InlineTextBox));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

FrameText* InlineTextBox::origin()
{
    return node()->frame()->asFrameText();
}

void InlineTextBox::paintInlineContent(Canvas* canvas,
                                       PaintingInlineStage stage, LayoutUnit dx,
                                       LayoutUnit dy, PaintPassMemos* memos)
{
    if (stage == PaintingInlineStage::PaintingInlineBox) {
        LayoutRect vr = frameVisibleRect();
        vr.setX(vr.x() + dx);
        vr.setY(vr.y() + dy);
        if (canvas->canRejectPainting(vr)) {
            return;
        }

        ComputedStyle* s = InlineTextBox::style();
        if (s->visibility() == VisibilityValue::HiddenVisibilityValue) {
            return;
        } else {
            canvas->setVisible(true);
        }

        StringView txt = text();
        if (UNLIKELY(hasInlineTextBoxRareData() &&
                     inlineTextBoxRareData()->m_needsApplyTextOverflow)) {
            if (inlineTextBoxRareData()->m_isHidedByTextOverflow) {
                return;
            }
            StringBuilder builder;
            if (inlineTextBoxRareData()->m_isTextOverflowDirectionIsLTR) {
                builder.appendString(
                    inlineTextBoxRareData()->m_nonOverflowText);
                builder.appendString(inlineTextBoxRareData()->m_overflowText);
                txt = builder.finalize();
            } else {
                builder.appendString(inlineTextBoxRareData()->m_overflowText);
                builder.appendString(
                    inlineTextBoxRareData()->m_nonOverflowText);
                txt = builder.finalize();

                dx += s->font()->measureText(text()) -
                      s->font()->measureText(txt);
            }
        }

        canvas->setFont(s->font());
        if (canvas->isTextMaskPainting()) {
            canvas->setFillColor(Unit::Color(255, 255, 255, 255));
        } else {
            canvas->setFillColor(s->color());
        }

        bool hasShadow =
            !canvas->isTextMaskPainting() && s->textShadow() ? true : false;

        if (hasShadow) {
            canvas->save();
            // A negative letter-spacing can make the box narrower than zero.
            float width = std::max(0, contentWidth().ceil());
            float height = ceil((float)s->font()->metrics().m_fontHeight);
            canvas->translate(dx, dy);

            CanvasShadowDataList list =
                s->textShadow()->toCanvasShadowDataList(this);
            float dp = node()->window()->devicePixelRatio();
            for (auto shadow = list.rbegin(); shadow != list.rend(); shadow++) {
                float radiusOffset = 0.0f;
                if (shadow->radius()) {
                    radiusOffset = shadow->radius();
                    radiusOffset =
                        std::min(ShadowBlur::RADIUS_LIMIT, radiusOffset);
                    radiusOffset *= 2;
                }

                if (shadow->radius() <= 1) {
                    // Fast path: blur radius is negligible (<= 1px), so
                    // draw the shadow text directly on the canvas without
                    // allocating an offscreen image buffer.
                    canvas->save();
                    auto tdc = canvas->textDecorationData();
                    if (shadow->hasColor()) {
                        canvas->setFillColor(shadow->color());
                        tdc.setUnderLineColor(shadow->color());
                        tdc.setLineThroughColor(shadow->color());
                    } else {
                        canvas->setFillColor(s->color());
                    }
                    canvas->setTextDecorationData(tdc);
                    canvas->translate(shadow->offsetX(), shadow->offsetY());
                    canvas->drawText(0, 0, contentWidth(), txt);
                    canvas->restore();
                    continue;
                }

                auto imageWidth = width + ceil(radiusOffset);
                auto imageHeight = height + ceil(radiusOffset);
                // The page sizes this buffer; skip a shadow that cannot have
                // one rather than abort.
                auto shadowImage = BufferedNativeImageData::tryCreate(
                    ceil(imageWidth * dp), ceil(imageHeight * dp));
                if (!shadowImage) {
                    continue;
                }
                NativeImageData* nativeImage = shadowImage.value();
                Canvas* cv = Canvas::create(node()->webView(), nativeImage);
                cv->clearColor(Unit::Color(0, 0, 0, 0));
                cv->setFont(s->font());
                auto tdc = canvas->textDecorationData();
                if (shadow->hasColor()) {
                    cv->setFillColor(shadow->color());
                    tdc.setUnderLineColor(shadow->color());
                    tdc.setLineThroughColor(shadow->color());
                } else {
                    cv->setFillColor(s->color());
                }
                cv->setTextDecorationData(tdc);
                cv->translate(ceil(radiusOffset / 2), ceil(radiusOffset / 2));
                cv->drawText(0, 0, contentWidth(), txt);
                delete cv;

                ShadowBlur sb(nativeImage->data(), nativeImage->width(),
                              nativeImage->height(), nativeImage->stride());
                sb.process(shadow->radius() / 2 * dp);

                Unit::Rect rect(0, 0, imageWidth, imageHeight);
                float offset = ceil(radiusOffset / 2);
                canvas->translate(-offset + shadow->offsetX(),
                                  -offset + shadow->offsetY());
                canvas->drawImage(nativeImage, rect);
                canvas->translate(offset - shadow->offsetX(),
                                  offset - shadow->offsetY());

                delete nativeImage;
            }
            list.clear();

            canvas->restore();
        }
        canvas->drawText(dx, dy, contentWidth(), txt);
    }
}

void InlineNonReplacedBox::paintBackgroundAndBorders(Canvas* canvas)
{
    if (!isCollapsed()) {
        LayoutRect frameRectBack = m_frameRect;
        LayoutBoxSurroundData paddingBack, borderBack, marginBack;
        FrameBoxRareData fakeRareData(layoutParent());
        bool hasRareDataBefore = hasRareData();
        if (hasRareDataBefore) {
            paddingBack = frameBoxRareData()->m_padding;
            borderBack = frameBoxRareData()->m_border;
            marginBack = frameBoxRareData()->m_margin;
            if (rareData()) {
                frameBoxRareData()->m_padding = m_rareData->m_orgPadding;
                frameBoxRareData()->m_margin = m_rareData->m_orgMargin;
                frameBoxRareData()->m_border = m_rareData->m_orgBorder;
            } else {
                frameBoxRareData()->m_padding = LayoutBoxSurroundData();
                frameBoxRareData()->m_margin = LayoutBoxSurroundData();
                frameBoxRareData()->m_border = LayoutBoxSurroundData();
            }
        } else {
            m_layoutParent = (Frame*)&fakeRareData;
            if (rareData()) {
                fakeRareData.m_padding = m_rareData->m_orgPadding;
                fakeRareData.m_margin = m_rareData->m_orgMargin;
                fakeRareData.m_border = m_rareData->m_orgBorder;
            } else {
                fakeRareData.m_padding = LayoutBoxSurroundData();
                fakeRareData.m_margin = LayoutBoxSurroundData();
                fakeRareData.m_border = LayoutBoxSurroundData();
            }
        }

        FrameBox::paintBackgroundAndBorders(canvas);
        FrameBox::paintOutline(canvas);

        m_frameRect = frameRectBack;
        if (hasRareDataBefore) {
            frameBoxRareData()->m_padding = paddingBack;
            frameBoxRareData()->m_border = borderBack;
            frameBoxRareData()->m_margin = marginBack;
        } else {
            m_layoutParent = fakeRareData.m_layoutParent;
        }
    }
}

void InlineNonReplacedBox::paintStackingContextContent(Canvas* canvas,
                                                       PaintPassMemos* memos)
{
    PaintingInlineStage stage = PaintingInlineBox;

    while (stage != PaintingInlineStageEnd) {
        InlineBoxLayoutParentBox::paintInlineContent(canvas, stage, 0, 0,
                                                     memos);
        stage = (PaintingInlineStage)(stage + 1);
    }
}

void InlineNonReplacedBox::paintInlineContent(Canvas* canvas,
                                              PaintingInlineStage stage,
                                              LayoutUnit dx, LayoutUnit dy,
                                              PaintPassMemos* memos)
{
    if (needToEstablishStackingContext()) {
        return;
    }

    if (stage == PaintingInlineBox && !canvas->isTextMaskPainting()) {
        canvas->translate(dx, dy);
        paintBackgroundAndBorders(canvas);
        canvas->translate(-dx, -dy);
    }

    InlineBoxLayoutParentBox::paintInlineContent(canvas, stage, dx, dy, memos);
}

void InlineTextBox::computeVisibleRect(Frame::ComputeVisibleRectContext& ctx)
{
    FrameBox::computeVisibleRect(ctx);

    if (ctx.purpose != Frame::ComputeVisibleRectContext::Scrolling &&
        !style()->color().isTransparent()) {
        LayoutRect f = frameRect();
        float diff =
            FONT_WIDTH_DIFFERENCE_GLYPH_ADVANCE_AND_ACTUAL_WIDTH_OF_GLYPH(
                style()->font()->size());
        f.setWidth(f.width() + diff * 2);
        f.setX(f.x() - diff);

        auto ydiff = style()->font()->maxVerticalGlyphSize();
        f.setY(f.y() - ydiff.first);
        f.setHeight(f.height() + ydiff.first + ydiff.second);

        // The paddings are an allowance for glyphs reaching past their
        // advance box, not geometry, and are fractional for most font sizes.
        // A layer whose edge is set by text takes this rect as the origin of
        // its buffer, so a fractional edge would have the whole layer painted
        // between pixels and resampled again when composited. Round it out
        // to whole pixels; the allowance only gets more generous.
        ctx.uniteRectRoundedOut(f);
    }
}

void InlineNonReplacedBox::paintChildrenWith(PaintingContext& ctx)
{
    if (ctx.m_paintingStage == PaintingNormalFlowInline) {
        PaintingInlineStage stage = PaintingInlineBox;

        while (stage != PaintingInlineStageEnd) {
            paintInlineContent(ctx.m_canvas, stage, 0, 0, ctx.m_memos);
            stage = (PaintingInlineStage)(stage + 1);
        }
    }
}

Frame* InlineTextBox::hitTest(LayoutUnit x, LayoutUnit y, HitTestStage stage)
{
    if (stage == HitTestStage::HitTestNormalFlowInline) {
        if (style()->visibility() == VisibilityValue::HiddenVisibilityValue) {
            return nullptr;
        }
        return FrameBox::hitTest(x, y, stage);
    }
    return nullptr;
}

void InlineTextBox::markNeedsConsiderTextOverflow(String* overflowString,
                                                  bool isLtr,
                                                  LayoutUnit clippedWidth)
{
    ensureInlineTextBoxRareData();
    inlineTextBoxRareData()->m_needsApplyTextOverflow = true;
    inlineTextBoxRareData()->m_isTextOverflowDirectionIsLTR = isLtr;
    Font* fnt = style()->font();
    LayoutUnit overflowStringWidth = fnt->measureText(overflowString);
    StringView originalText = text();

    if (isLtr) {
        size_t end;
        for (end = originalText.length(); end != 0; end--) {
            if ((fnt->measureText(StringView(originalText.string(),
                                             originalText.start(),
                                             originalText.start() + end)) +
                 overflowStringWidth) <= (width() - clippedWidth)) {
                break;
            }
        }

        if (end == 0 && overflowStringWidth > (width() - clippedWidth)) {
            inlineTextBoxRareData()->m_isHidedByTextOverflow = true;
        } else {
            inlineTextBoxRareData()->m_overflowText = overflowString;
            inlineTextBoxRareData()->m_nonOverflowText = StringView(
                m_rareData->m_text.string(), m_rareData->m_text.start(),
                m_rareData->m_text.start() + end);
            inlineTextBoxRareData()->m_nonOverflowTextWidth =
                fnt->measureText(inlineTextBoxRareData()->m_nonOverflowText);
        }
    } else {
        size_t start;
        for (start = 0; start < originalText.length(); start++) {
            if ((fnt->measureText(StringView(originalText.string(),
                                             originalText.start() + start,
                                             originalText.end())) +
                 overflowStringWidth) <= (width() - clippedWidth)) {
                break;
            }
        }

        if (start == originalText.length() &&
            overflowStringWidth > (width() - clippedWidth)) {
            inlineTextBoxRareData()->m_isHidedByTextOverflow = true;
        } else {
            inlineTextBoxRareData()->m_overflowText = overflowString;
            inlineTextBoxRareData()->m_nonOverflowText = StringView(
                m_rareData->m_text.string(), m_rareData->m_text.start() + start,
                m_rareData->m_text.end());
            inlineTextBoxRareData()->m_nonOverflowTextWidth =
                fnt->measureText(inlineTextBoxRareData()->m_nonOverflowText);
        }
    }
}

Frame* InlineNonReplacedBox::hitTest(LayoutUnit x, LayoutUnit y,
                                     HitTestStage stage)
{
    if (needToEstablishStackingContext()) {
        return nullptr;
    }

    if (style()->visibility() == VisibilityValue::HiddenVisibilityValue) {
        return nullptr;
    }

    if (stage == HitTestStage::HitTestNormalFlowInline) {
        Frame* result = nullptr;
        HitTestStage s = HitTestStage::HitTestPositionedElements;

        while (s != HitTestStageEnd) {
            auto iter = boxes().rbegin();
            while (iter != boxes().rend()) {
                FrameBox* f = *iter;
                LayoutUnit cx = x - f->asFrameBox()->x();
                LayoutUnit cy = y - f->asFrameBox()->y();
                result = f->hitTest(cx, cy, s);
                if (result) {
                    return result;
                }
                iter++;
            }
            s = (HitTestStage)(s + 1);
        }
    }
    return nullptr;
}
#ifdef STARFISH_ENABLE_TEST
void InlineNonReplacedBox::dump(int depth)
{
    FrameBox::dump(depth);

    printf(" Origin %p", m_origin);

    puts("");
    auto iter = boxes().begin();
    while (iter != boxes().end()) {
        FrameBox* f = *iter;
        for (int k = 0; k < depth + 1; k++) {
            printf("  ");
        }
        f->dump(depth + 2);
        if (iter + 1 != boxes().end()) {
            puts("");
        }
        iter++;
    }
}
#endif
} // namespace Starfish
