/*
 * Copyright (c) 2018-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishRectData__
#define __StarfishRectData__

namespace Starfish {

class RectData : public gc {
public:
    RectData()
    {
    }

    RectData(Length top, Length right, Length bottom, Length left)
        : m_top(top)
        , m_right(right)
        , m_bottom(bottom)
        , m_left(left)
    {
    }

    Length& top()
    {
        return m_top;
    }

    Length& right()
    {
        return m_right;
    }

    Length& bottom()
    {
        return m_bottom;
    }

    Length& left()
    {
        return m_left;
    }

    String* toString()
    {
        StringBuilder builder;
        builder.appendString("rect(");
        builder.appendString(edgeToString(m_top));
        builder.appendString(", ");
        builder.appendString(edgeToString(m_right));
        builder.appendString(", ");
        builder.appendString(edgeToString(m_bottom));
        builder.appendString(", ");
        builder.appendString(edgeToString(m_left));
        builder.appendString(")");

        return builder.finalize();
    }

    // The edges are offsets from the top left corner of the border box,
    // and an auto edge is the matching edge of that box (CSS 2.1 section
    // 11.1.2). A rectangle whose end edge is before its start edge clips
    // everything.
    Unit::Rect toRect(float borderBoxWidth, float borderBoxHeight)
    {
        float left = m_left.isAuto() ? 0 : m_left.numberData();
        float top = m_top.isAuto() ? 0 : m_top.numberData();
        float right = m_right.isAuto() ? borderBoxWidth : m_right.numberData();
        float bottom =
            m_bottom.isAuto() ? borderBoxHeight : m_bottom.numberData();
        return Unit::Rect(left, top, std::max(0.f, right - left),
                          std::max(0.f, bottom - top));
    }

    bool isZero()
    {
        return m_top.isFixed() && m_right.isFixed() && m_bottom.isFixed() &&
               m_left.isFixed() && m_top.fixed() == 0 && m_right.fixed() == 0 &&
               m_bottom.fixed() == 0 && m_left.fixed() == 0;
    }

    static String* edgeToString(const Length& edge)
    {
        if (edge.isFixed()) {
            return String::fromFloat(edge.fixed())
                ->concat(String::fromUTF8("px"));
        }
        return edge.toString();
    }

    bool operator==(const RectData& src)
    {
        return m_top == src.m_top && m_right == src.m_right &&
               m_bottom == src.m_bottom && m_left == src.m_left;
    }

    bool operator!=(const RectData& src)
    {
        return !operator==(src);
    }

private:
    Length m_top;
    Length m_right;
    Length m_bottom;
    Length m_left;
};

} /* namespace Starfish */

#endif /* __StarfishRectData__ */
