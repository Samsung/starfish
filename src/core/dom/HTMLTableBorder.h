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

#ifndef __StarfishHTMLTableBorder__
#define __StarfishHTMLTableBorder__

#include "core/style/Style.h"

namespace Starfish {
namespace TableBorder {
    using Key = CSSStyleValuePair::KeyKind;

    enum Side { Top, Right, Bottom, Left };
    struct Properties {
        Key width;
        Key style;
        Key color;
    };

    constexpr Properties sides[] = {
        { Key::BorderTopWidth, Key::BorderTopStyle, Key::BorderTopColor },
        { Key::BorderRightWidth, Key::BorderRightStyle, Key::BorderRightColor },
        { Key::BorderBottomWidth, Key::BorderBottomStyle,
          Key::BorderBottomColor },
        { Key::BorderLeftWidth, Key::BorderLeftStyle, Key::BorderLeftColor },
    };
} // namespace TableBorder
} // namespace Starfish
#endif
