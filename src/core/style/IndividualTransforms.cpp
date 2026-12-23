/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd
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
#include "core/style/IndividualTransforms.h"

#include "core/style/Style.h"
#include "core/style/CalcData.h"
#include "core/style/LengthUtil.h"

namespace Starfish {

static float interpolateNumber(float from, float to, float progress)
{
    return from + (to - from) * progress;
}

static Length interpolateLength(const Length& from, const Length& to,
                                float progress)
{
    if (from.isFixed() && to.isFixed()) {
        return Length(Length::Fixed,
                      interpolateNumber(from.fixed(), to.fixed(), progress));
    }
    // Beside a percentage, a zero length needs no calc().
    if ((from.isPercent() || from.isZero()) &&
        (to.isPercent() || to.isZero())) {
        return Length(Length::Percent,
                      interpolateNumber(from.isZero() ? 0 : from.percent(),
                                        to.isZero() ? 0 : to.percent(),
                                        progress));
    }
    CalcData* sum = new CalcData();
    auto add = [sum](const Length& length, float factor) {
        CalcTerm* term = new CalcTerm();
        if (length.isCalc()) {
            term->appendValue(CalcValue(length.calcData()));
            term->appendValue(true, CalcValue(factor, false));
        } else if (length.isPercent()) {
            term->appendValue(CalcValue(length.percent() * factor, true));
        } else {
            term->appendValue(
                CalcValue(CSSLength(CSSLength::PX, length.fixed() * factor)));
        }
        sum->appendTerm(term);
    };
    add(from, 1 - progress);
    add(to, progress);
    return Length(sum);
}

Optional<IndividualTranslate*> IndividualTranslate::create(
    const CSSStyleValuePair& value)
{
    if (value.valueKind() != CSSStyleValuePair::ValueKind::ValueListKind) {
        return nullptr;
    }
    ValueList* list = value.multiValue();
    Length offsets[3];
    for (size_t i = 0; i < 3; i++) {
        offsets[i] = i < list->size()
                         ? LengthUtil::convertValueToLength(list->at(i)).value()
                         : Length(Length::Fixed, 0);
    }
    return new IndividualTranslate(offsets[0], offsets[1], offsets[2]);
}

Optional<IndividualTranslate*> IndividualTranslate::interpolate(
    Optional<IndividualTranslate*> from, Optional<IndividualTranslate*> to,
    float progress)
{
    if (!from && !to) {
        return nullptr;
    }
    const Length zero(Length::Fixed, 0);
    const IndividualTranslate identity(zero, zero, zero);
    const IndividualTranslate& a = from ? *from.value() : identity;
    const IndividualTranslate& b = to ? *to.value() : identity;
    return new IndividualTranslate(interpolateLength(a.m_x, b.m_x, progress),
                                   interpolateLength(a.m_y, b.m_y, progress),
                                   interpolateLength(a.m_z, b.m_z, progress));
}

Optional<IndividualRotate*> IndividualRotate::create(
    const CSSStyleValuePair& value)
{
    if (value.valueKind() != CSSStyleValuePair::ValueKind::ValueListKind) {
        return nullptr;
    }
    ValueList* list = value.multiValue();
    float axis[3] = { 0, 0, 1 };
    if (list->size() == 2) {
        axis[0] = list->at(0).keywordValue()->equals("x");
        axis[1] = !axis[0];
        axis[2] = 0;
    } else if (list->size() == 4) {
        for (size_t i = 0; i < 3; i++) {
            axis[i] = list->at(i).numberValue();
        }
    }
    const CSSStyleValuePair& last = list->at(list->size() - 1);
    const CSSAngle angle =
        last.valueKind() == CSSStyleValuePair::ValueKind::CalcValueKind
            ? last.calcValue()->angleValue()
            : last.angleValue();
    return new IndividualRotate(axis[0], axis[1], axis[2],
                                angle.toDegreeValue());
}

IndividualRotate IndividualRotate::withUnitAxis() const
{
    const float length = std::sqrt(m_x * m_x + m_y * m_y + m_z * m_z);
    if (!length) {
        return *this;
    }
    return IndividualRotate(m_x / length, m_y / length, m_z / length, m_angle);
}

// https://drafts.csswg.org/css-transforms-2/#interpolation-of-transform-functions
Optional<IndividualRotate*> IndividualRotate::interpolate(
    Optional<IndividualRotate*> from, Optional<IndividualRotate*> to,
    float progress)
{
    if (!from && !to) {
        return nullptr;
    }
    // A turn by zero takes the axis of the other end.
    const IndividualRotate identity(0, 0, 1, 0);
    const bool fromTurns = from && from->m_angle;
    const bool toTurns = to && to->m_angle;
    const IndividualRotate a =
        (fromTurns ? *from.value() : identity).withUnitAxis();
    const IndividualRotate b =
        (toTurns ? *to.value() : identity).withUnitAxis();
    if (fromTurns && toTurns &&
        !(a.m_x == b.m_x && a.m_y == b.m_y && a.m_z == b.m_z)) {
        // shortcut: between two axes only the turn around z is animated, as
        // no other has an effect; interpolate quaternions once one has.
        return new IndividualRotate(
            0, 0, 1,
            interpolateNumber(a.angleAroundZ(), b.angleAroundZ(), progress));
    }
    const IndividualRotate& axis = toTurns ? b : a;
    return new IndividualRotate(
        axis.m_x, axis.m_y, axis.m_z,
        interpolateNumber(a.m_angle, b.m_angle, progress));
}

static float scaleFactor(const CSSStyleValuePair& value)
{
    if (value.valueKind() == CSSStyleValuePair::ValueKind::Number) {
        return value.numberValue();
    }
    CalcData* calc = value.calcValue();
    if (calc->calcValueType().isNumber()) {
        return calc->numberValue();
    }
    const Length zero(Length::Fixed, 0);
    const float percentBasis = 1;
    return calc
        ->computedLength(zero, zero, nullptr, LayoutUnit(0), LayoutUnit(0),
                         nullptr, false, percentBasis)
        .fixed();
}

Optional<IndividualScale*> IndividualScale::create(
    const CSSStyleValuePair& value)
{
    if (value.valueKind() != CSSStyleValuePair::ValueKind::ValueListKind) {
        return nullptr;
    }
    ValueList* list = value.multiValue();
    const float x = scaleFactor(list->at(0));
    const float y = list->size() > 1 ? scaleFactor(list->at(1)) : x;
    const float z = list->size() > 2 ? scaleFactor(list->at(2)) : 1;
    return new IndividualScale(x, y, z);
}

Optional<IndividualScale*> IndividualScale::interpolate(
    Optional<IndividualScale*> from, Optional<IndividualScale*> to,
    float progress)
{
    if (!from && !to) {
        return nullptr;
    }
    const IndividualScale identity(1, 1, 1);
    const IndividualScale& a = from ? *from.value() : identity;
    const IndividualScale& b = to ? *to.value() : identity;
    return new IndividualScale(interpolateNumber(a.m_x, b.m_x, progress),
                               interpolateNumber(a.m_y, b.m_y, progress),
                               interpolateNumber(a.m_z, b.m_z, progress));
}

} // namespace Starfish
