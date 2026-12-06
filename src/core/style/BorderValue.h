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

#ifndef __StarfishBorderValue__
#define __StarfishBorderValue__

#include "core/style/Style.h"

namespace Starfish {

class ComputedStyle;

class BorderValue {
public:
    BorderValue()
        : m_style(BorderStyleValue::NoneBorderStyleValue)
        , m_hasBorderColor(false)
        , m_width(Length(Length::Fixed, 3))
        , m_color(Unit::Color(0, 0, 0, 255))
    {
    }

    BorderStyleValue style() const
    {
        return m_style;
    }

    STARFISH_MAKE_STACK_ALLOCATED();

    Length width() const
    {
        return m_width;
    }

    Unit::Color color() const
    {
        return m_color;
    }

    void setStyle(BorderStyleValue style)
    {
        m_style = style;
    }

    void setWidth(Length length)
    {
        m_width = length;
    }

    void setColor(Unit::Color color)
    {
        m_color = color;
        m_hasBorderColor = true;
    }

    void clearColor()
    {
        m_hasBorderColor = false;
    }

    bool hasBorderColor() const
    {
        return m_hasBorderColor;
    }

    // css-backgrounds-3 #border-style: outside border conflict resolution
    // in tables, `hidden` is the same as `none`, so the border has no width.
    bool hasBorderStyle()
    {
        return style() != BorderStyleValue::NoneBorderStyleValue &&
               style() != BorderStyleValue::HiddenBorderStyleValue;
    }

    void checkComputed(Length curFontSize, Length rootFontSize, Font* font,
                       LayoutSize windowSize, ComputedStyle* cs)
    {
        m_width.changeToFixedIfNeeded(curFontSize, rootFontSize, font,
                                      windowSize.width(), windowSize.height(),
                                      cs);
        m_width.roundBorderWidth();
    }

    bool operator==(const BorderValue& o)
    {
        return this->m_style == o.m_style && this->m_width == o.m_width &&
               this->m_color == o.m_color &&
               this->m_hasBorderColor == o.m_hasBorderColor;
    }

    bool operator!=(const BorderValue& o)
    {
        return !operator==(o);
    }

protected:
    BorderStyleValue m_style : 4;
    bool m_hasBorderColor : 1;

    Length m_width;
    Unit::Color m_color;
};

} /* namespace Starfish */

#endif /* __StarfishBorderValue__ */
