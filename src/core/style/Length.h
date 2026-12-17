/*
 * Copyright (c) 2015-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishLength__
#define __StarfishLength__

#include "core/layout/LayoutUtil.h"
#include "core/style/Unit.h"

namespace Starfish {

class String;
class Font;
class CalcData;
class Node;
class Frame;
class Element;
class ComputedStyle;

class Length {
public:
    enum Type {
        Auto,
        Percent,
        Fixed,

        // After finishing resolveStyle, ex~Vmax values should be changed to
        // Fixed
        Ex,
        Em,
        Rem,
        Ch,
        Vw,
        Vh,
        Dvh,
        Vmin,
        Vmax,

        // This is for line-height
        // (font-related value but does not change to Fixed since inheritance
        // issue)
        InheritableNumber,
        Calc,
        FitContent,
        MinContent,
        MaxContent
    };

    STARFISH_MAKE_STACK_ALLOCATED();

    Length(Type type = Auto, float data = 0.f)
        : m_data(data)
        , m_type(type)
    {
        STARFISH_ASSERT(!isCalc());
    }

    Length(CalcData* data)
        : m_data(data)
        , m_type(Calc)
    {
    }

    // this function returns not exact value with `Calc` type
    bool hasZeroValueAnyway(bool treatAutoAsZero = true)
    {
        switch (m_type) {
        case Auto:
            return treatAutoAsZero;
        case Calc:
            return false;
        default:
            return m_data.m_numberData == 0;
        }
    }

    void changeToFixedIfNeeded(Length curFontSize, Length rootFontSize,
                               Optional<Font*> font, LayoutUnit viewportWidth,
                               LayoutUnit viewportHeight,
                               Optional<ComputedStyle*> cs);

    void roundBorderWidth()
    {
        if (!isFixed()) {
            return;
        }
        // Snap as a border width: values between zero and one pixel round up
        // to one pixel, larger ones round down to whole pixels.
        // https://drafts.csswg.org/css-values-4/#snap-a-length-as-a-border-width
        // The small epsilon only absorbs float error (e.g. 2.9999998 is 3),
        // so 4.99px still snaps to 4px.
        if (m_data.m_numberData > 0.0 && m_data.m_numberData < 1.0) {
            m_data.m_numberData = 1.0;
        } else {
            if (m_data.m_numberData < 0) {
                m_data.m_numberData -= 0.001;
            } else {
                m_data.m_numberData += 0.001;
            }
            if (m_data.m_numberData >
                    static_cast<float>(std::numeric_limits<unsigned>::max()) ||
                m_data.m_numberData <
                    static_cast<float>(std::numeric_limits<unsigned>::min())) {
                m_data.m_numberData = 0;
            } else {
                m_data.m_numberData =
                    static_cast<unsigned>(m_data.m_numberData);
            }
        }
    }

    bool isSpecified() const
    {
        return isFixed() || isPercent() || isViewportPercent() ||
               isFontPercent() || isCalc();
    }

    bool isDefinite(bool canApplyPercentage) const
    {
        if (isSpecified()) {
            if (isFixed() || isViewportPercent() || isFontPercent() ||
                isCalcAndLengthOfType()) {
                return true;
            } else {
                return canApplyPercentage;
            }
        }

        return false;
    }

    bool isAuto() const
    {
        return m_type == Auto;
    }

    bool isFixed() const
    {
        return m_type == Fixed;
    }

    bool isPercent() const
    {
        return m_type == Percent;
    }

    bool isViewportPercent() const
    {
        return Vw <= m_type && m_type <= Vmax;
    }

    bool isFontPercent() const
    {
        return Ex <= m_type && m_type <= Ch;
    }

    bool isInheritableNumber() const
    {
        return m_type == InheritableNumber;
    }

    bool isCalc() const
    {
        return m_type == Calc;
    }

    bool isCalcAndLengthOfType() const;

    bool isFitContent() const
    {
        return m_type == FitContent;
    }

    bool isMinContent() const
    {
        return m_type == MinContent;
    }

    bool isMaxContent() const
    {
        return m_type == MaxContent;
    }

    bool isIntrinsic() const
    {
        return isFitContent() || isMinContent() || isMaxContent();
    }

    bool isIntrinsicOrAuto() const
    {
        return isAuto() || isIntrinsic();
    }

    bool isComputed() const
    {
        return isFixed() || isPercent() || isViewportPercent() || isAuto();
    }

    bool hasPercent() const;
    bool hasViewportPercent() const;

    Type type() const
    {
        return m_type;
    }

    float fontPercent() const
    {
        STARFISH_ASSERT(isFontPercent());
        return m_data.m_numberData;
    }

    float viewportPercent() const
    {
        STARFISH_ASSERT(isViewportPercent());
        return m_data.m_numberData;
    }

    float percent() const
    {
        STARFISH_ASSERT(isPercent());
        // 0~1
        return m_data.m_numberData;
    }

    float fixed() const
    {
        if (!isFixed()) {
            STARFISH_ASSERT_NOT_REACHED();
        }
        STARFISH_ASSERT(isFixed());
        return m_data.m_numberData;
    }

    float inheritableNumber() const
    {
        STARFISH_ASSERT(isInheritableNumber());
        return m_data.m_numberData;
    }

    float numberData() const
    {
        STARFISH_ASSERT(!isAuto() && !isCalc());
        return m_data.m_numberData;
    }

    CalcData* calcData() const
    {
        STARFISH_ASSERT(m_type == Calc);
        return m_data.m_calcData;
    }

    float specifiedValue(const LayoutUnit& parentLength, Frame* f) const;
    ALWAYS_INLINE float specifiedValue(const LayoutUnit& parentLength,
                                       Node* n) const
    {
        STARFISH_ASSERT(n);
        STARFISH_ASSERT(isSpecified());
        if (isFixed()) {
            return fixed();
        }
        return specifiedValueSlowCase(parentLength, n);
    }
    float specifiedFontValue(Node* n);
    float specifiedFontValue(Element* e);

    float percentValue(const LayoutUnit& parentLength) const
    {
        STARFISH_ASSERT(isPercent());
        return parentLength * percent();
    }

    float viewportPercentValue(LayoutUnit viewportWidth,
                               LayoutUnit viewportHeight) const
    {
        if (m_type == Vw) {
            return viewportWidth * viewportPercent() / 100;
        } else if (m_type == Vh || m_type == Dvh) {
            // With no retractable browser UI, the dynamic viewport is the
            // same size as the layout viewport (CSS Values 4).
            return viewportHeight * viewportPercent() / 100;
        } else if (m_type == Vmin) {
            return std::min(viewportWidth, viewportHeight) * viewportPercent() /
                   100;
        } else {
            STARFISH_ASSERT(m_type == Vmax);
            return std::max(viewportWidth, viewportHeight) * viewportPercent() /
                   100;
        }
    }

    float fontPercentValue(LayoutUnit curFontSize, LayoutUnit rootFontSize,
                           Optional<Font*> font) const;
    float fontPercentValue(Node* n, bool isFontSize) const;

    bool isZero() const
    {
        return isSpecified() && !m_data.m_numberData;
    }

    bool isPositiveOrZero() const
    {
        STARFISH_ASSERT(isSpecified());
        return m_data.m_numberData >= 0;
    }

    ALWAYS_INLINE bool operator==(const Length& src) const
    {
        if (m_type != src.m_type) {
            return false;
        }

        if (UNLIKELY(isCalc())) {
            return compareWithSlowCase(src);
        } else {
            return m_data.m_numberData == src.m_data.m_numberData;
        }
    }

    ALWAYS_INLINE bool operator!=(const Length& src) const
    {
        return !operator==(src);
    }

    String* toString() const;
    String* dumpString() const;

protected:
    bool compareWithSlowCase(const Length& src) const;
    float specifiedValueSlowCase(const LayoutUnit& parentLength, Node* n) const;

    union ValueData {
        float m_numberData;
        CalcData* m_calcData;

        ValueData(float data)
            : m_numberData(data)
        {
        }

        ValueData(CalcData* data)
            : m_calcData(data)
        {
        }
    };
    ValueData m_data;
    Type m_type;
};

Length operator*(const Length& a, const float b);
Length operator*(const float a, const Length& b);
Length operator/(const Length& a, const float b);
Length operator/(const float a, const Length& b);

class LengthSize : public gc {
public:
    LengthSize()
    {
    }

    LengthSize(Length width)
        : m_width(width)
    {
    }

    LengthSize(Length width, Length height)
        : m_width(width)
        , m_height(height)
    {
    }

    LengthSize(const Unit::Size& size)
        : m_width(Length::Fixed, size.width())
        , m_height(Length::Fixed, size.height())
    {
    }

    Length width()
    {
        return m_width;
    }

    Length height()
    {
        return m_height;
    }

    const Length& width() const
    {
        return m_width;
    }

    const Length& height() const
    {
        return m_height;
    }

    bool operator==(const LengthSize& o) const
    {
        return this->m_width == o.m_width && this->m_height == o.m_height;
    }

    bool operator!=(const LengthSize& o) const
    {
        return !operator==(o);
    }

    void* operator new(size_t size)
    {
        STARFISH_ASSERT(size == sizeof(LengthSize));
        bool& typeInited = GCDescriptorCache<LengthSize>::inited;
        GC_descr& descr = GCDescriptorCache<LengthSize>::descr;
        if (!typeInited) {
            GC_word obj_bitmap[GC_BITMAP_SIZE(LengthSize)] = { 0 };
            GC_set_bit(obj_bitmap, GC_WORD_OFFSET(LengthSize, m_width));
            GC_set_bit(obj_bitmap, GC_WORD_OFFSET(LengthSize, m_height));
            descr = GC_make_descriptor(obj_bitmap, GC_WORD_LEN(LengthSize));
            typeInited = true;
        }
        return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
    }
    void* operator new[](size_t size) = delete;

    void checkComputed(Length curFontSize, Length rootFontSize, Font* font,
                       LayoutSize windowSize, ComputedStyle* cs);

    Length m_width;
    Length m_height;
};

class LengthPosition : public gc {
public:
    LengthPosition()
    {
    }

    LengthPosition(Length x)
        : m_x(x)
    {
    }

    LengthPosition(Length x, Length y)
        : m_x(x)
        , m_y(y)
    {
    }

    Length x()
    {
        return m_x;
    }

    Length y()
    {
        return m_y;
    }

    bool operator==(const LengthPosition& o) const
    {
        return this->m_x == o.m_x && this->m_y == o.m_y;
    }

    bool operator!=(const LengthPosition& o) const
    {
        return !operator==(o);
    }

    void* operator new(size_t size)
    {
        STARFISH_ASSERT(size == sizeof(LengthPosition));
        bool& typeInited = GCDescriptorCache<LengthPosition>::inited;
        GC_descr& descr = GCDescriptorCache<LengthPosition>::descr;
        if (!typeInited) {
            GC_word obj_bitmap[GC_BITMAP_SIZE(LengthPosition)] = { 0 };
            GC_set_bit(obj_bitmap, GC_WORD_OFFSET(LengthPosition, m_x));
            GC_set_bit(obj_bitmap, GC_WORD_OFFSET(LengthPosition, m_y));
            descr = GC_make_descriptor(obj_bitmap, GC_WORD_LEN(LengthPosition));
            typeInited = true;
        }
        return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
    }
    void* operator new[](size_t size) = delete;

    void checkComputed(Length curFontSize, Length rootFontSize, Font* font,
                       LayoutSize windowSize, ComputedStyle* cs);

    Length m_x;
    Length m_y;
};

class LengthBox {
public:
    STARFISH_MAKE_STACK_ALLOCATED();

    LengthBox()
    {
    }

    LengthBox(float v)
        : m_left(Length(Length::Fixed, v))
        , m_right(Length(Length::Fixed, v))
        , m_top(Length(Length::Fixed, v))
        , m_bottom(Length(Length::Fixed, v))
    {
    }

    LengthBox(const Length& t, const Length& r, const Length& b,
              const Length& l)
        : m_left(l)
        , m_right(r)
        , m_top(t)
        , m_bottom(b)
    {
    }

    LengthBox(float t, float r, float b, float l)
        : m_left(Length(Length::Fixed, l))
        , m_right(Length(Length::Fixed, r))
        , m_top(Length(Length::Fixed, t))
        , m_bottom(Length(Length::Fixed, b))
    {
    }

    bool operator==(const LengthBox& o)
    {
        return this->m_left == o.m_left && this->m_right == o.m_right &&
               this->m_top == o.m_top && this->m_bottom == o.m_bottom;
    }

    bool operator!=(const LengthBox& o)
    {
        return !operator==(o);
    }

    void checkComputed(Length fontSize, Length rootFontSize, Font* font,
                       LayoutSize windowSize, ComputedStyle* cs);

    const Length& left() const
    {
        return m_left;
    }
    const Length& right() const
    {
        return m_right;
    }
    const Length& top() const
    {
        return m_top;
    }
    const Length& bottom() const
    {
        return m_bottom;
    }

    Length m_left;
    Length m_right;
    Length m_top;
    Length m_bottom;
};
} // namespace Starfish

#endif
