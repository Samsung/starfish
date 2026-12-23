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

#ifndef __StarfishCSSProperty__
#define __StarfishCSSProperty__

#include <vector>
#include <utility>

namespace Starfish {
class CSSPropertyHelper {
public:
    static bool isAnimatableProperty(CSSStyleValuePair::KeyKind property);
    // transform, translate, rotate, or scale.
    static bool isTransformProperty(CSSStyleValuePair::KeyKind property);
    static bool isAnimatableShorthandProperty(
        CSSStyleValuePair::KeyKind property);
    static bool isAnimatableLonghandProperty(
        CSSStyleValuePair::KeyKind property);

    // Returns std::pair<shorthands, longhands> that constitutes the given
    // shorthand property.
    static std::pair<std::vector<CSSStyleValuePair::KeyKind>,
                     std::vector<CSSStyleValuePair::KeyKind>>
    decomposeIntoConstituentAnimatableProperties(
        CSSStyleValuePair::KeyKind property);

    static const char* toString(CSSStyleValuePair::KeyKind property);
    static String* toGCString(CSSStyleValuePair::KeyKind property);
    static const char* toCamelCaseString(CSSStyleValuePair::KeyKind property);
    static String* toCamelCaseGCString(CSSStyleValuePair::KeyKind property);
};
} // namespace Starfish

#endif
