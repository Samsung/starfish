/*
 * Copyright (c) 2023-present Samsung Electronics Co., Ltd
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
#include "core/style/GridLength.h"

namespace Starfish {

GridLength::GridLength()
    : m_flexibleLength(0)
    , m_type(GridLengthType::kLength)
{
}

GridLength::GridLength(const Length& length)
    : m_length(length)
    , m_flexibleLength(0)
    , m_type(GridLengthType::kLength)
{
}

GridLength::GridLength(double flexibleLength)
    : m_flexibleLength(flexibleLength)
    , m_type(GridLengthType::kFlexibleLength)
{
}

bool GridLength::operator==(const GridLength& o) const
{
    if (m_type != o.m_type) {
        return false;
    }

    if (m_type == GridLengthType::kLength) {
        return m_length == o.length();
    } else if (m_type == GridLengthType::kFlexibleLength) {
        return m_flexibleLength == o.flexibleLength();
    }
    return false;
}

// CSSOM serializes a specified dimension as its number in shortest form and
// its unit; Length::toString() is a one-decimal dump ("10.0px").
// shortcut: absolute units other than px are stored converted to px and
// serialize as px; keep the specified unit when GridLength stores CSSLength.
String* GridLength::toString() const
{
    if (m_type == GridLengthType::kFlexibleLength) {
        return String::fromDouble(m_flexibleLength)
            ->concat(String::fromUTF8("fr"));
    }
    switch (m_length.type()) {
    case Length::Fixed:
        return String::fromFloat(m_length.fixed())
            ->concat(String::fromUTF8("px"));
    case Length::Percent:
        return String::fromFloat(m_length.percent() * 100)
            ->concat(String::fromUTF8("%"));
    case Length::MinContent:
        return String::fromUTF8("min-content");
    case Length::MaxContent:
        return String::fromUTF8("max-content");
    default:
        break;
    }
    if (m_length.isFontPercent() || m_length.isViewportPercent()) {
        // In Length::Type order, Ex through Vmax.
        static const char* const kUnits[] = { "ex", "em",  "rem",  "ch",  "vw",
                                              "vh", "dvh", "vmin", "vmax" };
        float number = m_length.isFontPercent() ? m_length.fontPercent()
                                                : m_length.viewportPercent();
        const char* unit = kUnits[m_length.type() - Length::Ex];
        return String::fromFloat(number)->concat(
            String::fromUTF8(unit, strlen(unit)));
    }
    // auto and calc().
    return m_length.toString();
}

void GridLength::checkComputed(Length curFontSize, Length rootFontSize,
                               Font* font, LayoutSize windowSize,
                               ComputedStyle* cs)
{
    if (m_type == GridLengthType::kLength) {
        m_length.changeToFixedIfNeeded(curFontSize, rootFontSize, font,
                                       windowSize.width(), windowSize.height(),
                                       cs);
    }
}

} // namespace Starfish
