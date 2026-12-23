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

} // namespace Starfish
