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
#include "CSSStyleLookupTrie.h"

namespace Starfish {

CSSStyleValuePair::KeyKind CSSStyleLookupTrie::lookupCSSStyle(const char* data,
                                                              unsigned length)
{
    STARFISH_ASSERT(data);
    switch (length) {
    case 1:
        if (memcmp(data, "x", 1) == 0) {
            return CSSStyleValuePair::KeyKind::X;
        } else if (memcmp(data, "y", 1) == 0) {
            return CSSStyleValuePair::KeyKind::Y;
        } else if (memcmp(data, "d", 1) == 0) {
            return CSSStyleValuePair::KeyKind::D;
        } else if (memcmp(data, "r", 1) == 0) {
            return CSSStyleValuePair::KeyKind::R;
        }
        break;
    case 2:
        if (memcmp(data, "cx", 2) == 0) {
            return CSSStyleValuePair::KeyKind::CX;
        } else if (memcmp(data, "cy", 2) == 0) {
            return CSSStyleValuePair::KeyKind::CY;
        } else if (memcmp(data, "rx", 2) == 0) {
            return CSSStyleValuePair::KeyKind::RX;
        } else if (memcmp(data, "ry", 2) == 0) {
            return CSSStyleValuePair::KeyKind::RY;
        } else if (memcmp(data, "x1", 2) == 0) {
            return CSSStyleValuePair::KeyKind::X1;
        } else if (memcmp(data, "y1", 2) == 0) {
            return CSSStyleValuePair::KeyKind::Y1;
        } else if (memcmp(data, "x2", 2) == 0) {
            return CSSStyleValuePair::KeyKind::X2;
        } else if (memcmp(data, "y2", 2) == 0) {
            return CSSStyleValuePair::KeyKind::Y2;
        }
        break;
    case 3:
        // all
        // top
        // src
        // gap
        if (memcmp(data, "all", 3) == 0) {
            return CSSStyleValuePair::KeyKind::All;
        }
        if (memcmp(data, "top", 3) == 0) {
            return CSSStyleValuePair::KeyKind::Top;
        }
        if (memcmp(data, "src", 3) == 0) {
            return CSSStyleValuePair::KeyKind::Src;
        }
        if (memcmp(data, "gap", 3) == 0) {
            return CSSStyleValuePair::KeyKind::Gap;
        }
        break;
    case 4:
        // font
        // flex
        // left
        // fill
        // clip
        switch (data[0]) {
        case 'f':
            if (memcmp(data, "font", 4) == 0) {
                return CSSStyleValuePair::KeyKind::Font;
            }
            if (memcmp(data, "flex", 4) == 0) {
                return CSSStyleValuePair::KeyKind::Flex;
            }
            if (memcmp(data, "fill", 4) == 0) {
                return CSSStyleValuePair::KeyKind::Fill;
            }
            break;
        case 'l':
            if (memcmp(data, "left", 4) == 0) {
                return CSSStyleValuePair::KeyKind::Left;
            }
            break;
        case 'c':
            if (memcmp(data, "clip", 4) == 0) {
                return CSSStyleValuePair::KeyKind::Clip;
            }
            break;
        case 'm':
            if (memcmp(data, "mask", 4) == 0) {
                return CSSStyleValuePair::KeyKind::Mask;
            }
            break;
        }
        break;
    case 5:
        // color
        // clear
        // float
        // inset
        // width
        // right
        // order
        // scale
        switch (data[0]) {
        case 'c':
            if (memcmp(data, "color", 5) == 0) {
                return CSSStyleValuePair::KeyKind::Color;
            }
            if (memcmp(data, "clear", 5) == 0) {
                return CSSStyleValuePair::KeyKind::Clear;
            }
            break;
        case 'i':
            if (memcmp(data, "inset", 5) == 0) {
                return CSSStyleValuePair::KeyKind::Inset;
            }
            break;
        case 'f':
            if (memcmp(data, "float", 5) == 0) {
                return CSSStyleValuePair::KeyKind::Float;
            }
            break;
        case 'w':
            if (memcmp(data, "width", 5) == 0) {
                return CSSStyleValuePair::KeyKind::Width;
            }
            break;
        case 'r':
            if (memcmp(data, "right", 5) == 0) {
                return CSSStyleValuePair::KeyKind::Right;
            }
            break;
        case 'o':
            if (memcmp(data, "order", 5) == 0) {
                return CSSStyleValuePair::KeyKind::Order;
            }
            break;
        case 's':
            if (memcmp(data, "scale", 5) == 0) {
                return CSSStyleValuePair::KeyKind::Scale;
            }
            break;
        }
        break;
    case 6:
        // bottom
        // border
        // height
        // margin
        // stroke
        // cursor
        // resize
        // rotate
        switch (data[0]) {
        case 'b':
            switch (data[1]) {
            case 'o':
                if (memcmp(data, "bottom", 6) == 0) {
                    return CSSStyleValuePair::KeyKind::Bottom;
                }
                if (memcmp(data, "border", 6) == 0) {
                    return CSSStyleValuePair::KeyKind::Border;
                }
                break;
            }
            break;
        case 'c':
            if (memcmp(data, "cursor", 6) == 0) {
                return CSSStyleValuePair::KeyKind::Cursor;
            }
            break;
        case 'f':
            if (memcmp(data, "filter", 6) == 0) {
                return CSSStyleValuePair::KeyKind::Filter;
            }
            break;
        case 'h':
            if (memcmp(data, "height", 6) == 0) {
                return CSSStyleValuePair::KeyKind::Height;
            }
            break;
        case 'm':
            if (memcmp(data, "margin", 6) == 0) {
                return CSSStyleValuePair::KeyKind::Margin;
            }
            break;
        case 'r':
            if (memcmp(data, "resize", 6) == 0) {
                return CSSStyleValuePair::KeyKind::Resize;
            }
            if (memcmp(data, "rotate", 6) == 0) {
                return CSSStyleValuePair::KeyKind::Rotate;
            }
            break;
        case 's':
            if (memcmp(data, "stroke", 6) == 0) {
                return CSSStyleValuePair::KeyKind::Stroke;
            }
            break;
        }
        break;
    case 7:
        // content
        // display
        // padding
        // z-index
        // opacity
        // outline
        // hyphens
        // row-gap
        switch (data[0]) {
        case 'c':
            if (memcmp(data, "content", 7) == 0) {
                return CSSStyleValuePair::KeyKind::Content;
            }
            if (memcmp(data, "columns", 7) == 0) {
                return CSSStyleValuePair::KeyKind::Columns;
            }
            break;
        case 'd':
            if (memcmp(data, "display", 7) == 0) {
                return CSSStyleValuePair::KeyKind::Display;
            }
            break;
        case 'h':
            if (memcmp(data, "hyphens", 7) == 0) {
                return CSSStyleValuePair::KeyKind::Hyphens;
            }
            break;
        case 'p':
            if (memcmp(data, "padding", 7) == 0) {
                return CSSStyleValuePair::KeyKind::Padding;
            }
            break;
        case 'r':
            if (memcmp(data, "row-gap", 7) == 0) {
                return CSSStyleValuePair::KeyKind::RowGap;
            }
            break;
        case 'z':
            if (memcmp(data, "z-index", 7) == 0) {
                return CSSStyleValuePair::KeyKind::ZIndex;
            }
            break;
        case 'o':
            if (memcmp(data, "opacity", 7) == 0) {
                return CSSStyleValuePair::KeyKind::Opacity;
            }
            if (memcmp(data, "outline", 7) == 0) {
                return CSSStyleValuePair::KeyKind::Outline;
            }
            break;
        }
        break;
    case 8:
        // position
        // overflow
        // grid-gap
        // grid-row
        switch (data[0]) {
        case 'p':
            if (memcmp(data, "position", 8) == 0) {
                return CSSStyleValuePair::KeyKind::Position;
            }
            break;
        case 'o':
            if (memcmp(data, "overflow", 8) == 0) {
                return CSSStyleValuePair::KeyKind::Overflow;
            }
            break;
        case 'g':
            if (memcmp(data, "grid-gap", 8) == 0) {
                return CSSStyleValuePair::KeyKind::Gap;
            }
            if (memcmp(data, "grid-row", 8) == 0) {
                return CSSStyleValuePair::KeyKind::GridRow;
            }
            break;
        }
        break;
    case 9:
        // animation
        // font-size
        // flex-wrap
        // flex-flow
        // flex-grow
        // transform
        // direction
        // max-Width
        // nin-width
        // fill-rule
        // word-wrap
        // mask-size
        // grid-area
        switch (data[0]) {
        case 'a':
#if defined(STARFISH_ENABLE_ANIMATION)
            if (memcmp(data, "animation", 9) == 0) {
                return CSSStyleValuePair::KeyKind::Animation;
            }
#endif
            break;
        case 'c':
            if (memcmp(data, "clip-path", 9) == 0) {
                return CSSStyleValuePair::KeyKind::ClipPath;
            }
            if (memcmp(data, "container", 9) == 0) {
                return CSSStyleValuePair::KeyKind::Container;
            }
            break;
        case 'f':
            if (memcmp(data, "font-size", 9) == 0) {
                return CSSStyleValuePair::KeyKind::FontSize;
            }
            if (memcmp(data, "flex-wrap", 9) == 0) {
                return CSSStyleValuePair::KeyKind::FlexWrap;
            }
            if (memcmp(data, "flex-flow", 9) == 0) {
                return CSSStyleValuePair::KeyKind::FlexFlow;
            }
            if (memcmp(data, "flex-grow", 9) == 0) {
                return CSSStyleValuePair::KeyKind::FlexGrow;
            }
            if (memcmp(data, "fill-rule", 9) == 0) {
                return CSSStyleValuePair::KeyKind::FillRule;
            }
            break;
        case 't':
            if (memcmp(data, "transform", 9) == 0) {
                return CSSStyleValuePair::KeyKind::Transform;
            }
            if (memcmp(data, "translate", 9) == 0) {
                return CSSStyleValuePair::KeyKind::Translate;
            }
            if (memcmp(data, "text-wrap", 9) == 0) {
                return CSSStyleValuePair::KeyKind::TextWrap;
            }
            break;
        case 'd':
            if (memcmp(data, "direction", 9) == 0) {
                return CSSStyleValuePair::KeyKind::Direction;
            }
            break;
        case 'm':
            if (memcmp(data, "max-width", 9) == 0) {
                return CSSStyleValuePair::KeyKind::MaxWidth;
            }
            if (memcmp(data, "min-width", 9) == 0) {
                return CSSStyleValuePair::KeyKind::MinWidth;
            }
            if (memcmp(data, "mask-size", 9) == 0) {
                return CSSStyleValuePair::KeyKind::MaskSize;
            }
            if (memcmp(data, "mask-clip", 9) == 0) {
                return CSSStyleValuePair::KeyKind::MaskClip;
            }
            if (memcmp(data, "mask-type", 9) == 0) {
                return CSSStyleValuePair::KeyKind::MaskType;
            }
            break;
        case 'w':
            if (memcmp(data, "word-wrap", 9) == 0) {
                return CSSStyleValuePair::KeyKind::OverflowWrap;
            }
            break;
        case 'g':
            if (memcmp(data, "grid-area", 9) == 0) {
                return CSSStyleValuePair::KeyKind::GridArea;
            }
            break;
        }
        break;
    case 10:
        // background
        // border-top
        // box-shadow
        // box-sizing
        // font-style
        // flex-basis
        // list-style
        // text-align
        // transition
        // margin-top
        // mask-image
        // max-height
        // min-height
        // object-fit
        // overflow-x
        // overflow-y
        // stop-color
        // visibility
        // align-self
        // line-break
        // word-break
        // appearance
        // column-gap
        switch (data[0]) {
        case 'a':
            if (memcmp(data, "align-self", 10) == 0) {
                return CSSStyleValuePair::KeyKind::AlignSelf;
            }
            if (memcmp(data, "appearance", 10) == 0) {
                return CSSStyleValuePair::KeyKind::Appearance;
            }
            break;
        case 'b':
            if (memcmp(data, "background", 10) == 0) {
                return CSSStyleValuePair::KeyKind::Background;
            }
            if (memcmp(data, "block-size", 10) == 0) {
                return CSSStyleValuePair::KeyKind::BlockSize;
            }
            if (memcmp(data, "border-top", 10) == 0) {
                return CSSStyleValuePair::KeyKind::BorderTop;
            }
            if (memcmp(data, "box-shadow", 10) == 0) {
                return CSSStyleValuePair::KeyKind::BoxShadow;
            }
            if (memcmp(data, "box-sizing", 10) == 0) {
                return CSSStyleValuePair::KeyKind::BoxSizing;
            }
            break;
        case 'c':
            if (memcmp(data, "column-gap", 10) == 0) {
                return CSSStyleValuePair::KeyKind::ColumnGap;
            }
            break;
        case 'f':
            if (memcmp(data, "font-style", 10) == 0) {
                return CSSStyleValuePair::KeyKind::FontStyle;
            }
            if (memcmp(data, "flex-basis", 10) == 0) {
                return CSSStyleValuePair::KeyKind::FlexBasis;
            }
            break;
        case 'l':
            if (memcmp(data, "list-style", 10) == 0) {
                return CSSStyleValuePair::KeyKind::ListStyle;
            }
            if (memcmp(data, "line-break", 10) == 0) {
                return CSSStyleValuePair::KeyKind::LineBreak;
            }
            break;
        case 't':
            if (memcmp(data, "text-align", 10) == 0) {
                return CSSStyleValuePair::KeyKind::TextAlign;
            }
            if (memcmp(data, "transition", 10) == 0) {
                return CSSStyleValuePair::KeyKind::Transition;
            }
            break;
        case 'm':
            if (memcmp(data, "margin-top", 10) == 0) {
                return CSSStyleValuePair::KeyKind::MarginTop;
            }
            if (memcmp(data, "mask-image", 10) == 0) {
                return CSSStyleValuePair::KeyKind::MaskImage;
            }
            if (memcmp(data, "max-height", 10) == 0) {
                return CSSStyleValuePair::KeyKind::MaxHeight;
            }
            if (memcmp(data, "min-height", 10) == 0) {
                return CSSStyleValuePair::KeyKind::MinHeight;
            }
            break;
        case 'o':
            if (memcmp(data, "object-fit", 10) == 0) {
                return CSSStyleValuePair::KeyKind::ObjectFit;
            }
            if (memcmp(data, "overflow-x", 10) == 0) {
                return CSSStyleValuePair::KeyKind::OverflowX;
            }
            if (memcmp(data, "overflow-y", 10) == 0) {
                return CSSStyleValuePair::KeyKind::OverflowY;
            }
            break;
        case 's':
            if (memcmp(data, "stop-color", 10) == 0) {
                return CSSStyleValuePair::KeyKind::StopColor;
            }
            break;
        case 'v':
            if (memcmp(data, "visibility", 10) == 0) {
                return CSSStyleValuePair::KeyKind::Visibility;
            }
            break;
        case 'w':
            if (memcmp(data, "word-break", 10) == 0) {
                return CSSStyleValuePair::KeyKind::WordBreak;
            }
            break;
        }
        break;
    case 11:
        // border-left
        // font-weight
        // font-family
        // flex-shrink
        // line-height
        // white-space
        // padding-top
        // margin-left
        // text-indent
        // text-shadow
        // empty-cells
        // align-items
        // user-select
        // caret-color
        // will-change
        // grid-column
        // mask-repeat
        switch (data[0]) {
        case 'a':
            if (memcmp(data, "align-items", 11) == 0) {
                return CSSStyleValuePair::KeyKind::AlignItems;
            }
            break;
        case 'b':
            if (memcmp(data, "border-left", 11) == 0) {
                return CSSStyleValuePair::KeyKind::BorderLeft;
            }
            if (memcmp(data, "break-after", 11) == 0) {
                return CSSStyleValuePair::KeyKind::BreakAfter;
            }
            break;
        case 'c':
            if (memcmp(data, "caret-color", 11) == 0) {
                return CSSStyleValuePair::KeyKind::CaretColor;
            }
            if (memcmp(data, "column-span", 11) == 0) {
                return CSSStyleValuePair::KeyKind::ColumnSpan;
            }
            if (memcmp(data, "column-fill", 11) == 0) {
                return CSSStyleValuePair::KeyKind::ColumnFill;
            }
            if (memcmp(data, "column-rule", 11) == 0) {
                return CSSStyleValuePair::KeyKind::ColumnRule;
            }
            break;
        case 'e':
            if (memcmp(data, "empty-cells", 11) == 0) {
                return CSSStyleValuePair::KeyKind::EmptyCells;
            }
            break;
        case 'f':
            if (memcmp(data, "font-weight", 11) == 0) {
                return CSSStyleValuePair::KeyKind::FontWeight;
            }
            if (memcmp(data, "font-family", 11) == 0) {
                return CSSStyleValuePair::KeyKind::FontFamily;
            }
            if (memcmp(data, "flex-shrink", 11) == 0) {
                return CSSStyleValuePair::KeyKind::FlexShrink;
            }
            break;
        case 'i':
            if (memcmp(data, "inset-block", 11) == 0) {
                return CSSStyleValuePair::KeyKind::InsetBlock;
            }
            if (memcmp(data, "inline-size", 11) == 0) {
                return CSSStyleValuePair::KeyKind::InlineSize;
            }
            break;
        case 'l':
            if (memcmp(data, "line-height", 11) == 0) {
                return CSSStyleValuePair::KeyKind::LineHeight;
            }
            break;
        case 'm':
            if (memcmp(data, "margin-left", 11) == 0) {
                return CSSStyleValuePair::KeyKind::MarginLeft;
            }
            if (memcmp(data, "mask-repeat", 11) == 0) {
                return CSSStyleValuePair::KeyKind::MaskRepeat;
            }
            break;
        case 'p':
            if (memcmp(data, "padding-top", 11) == 0) {
                return CSSStyleValuePair::KeyKind::PaddingTop;
            }
            break;
        case 't':
            if (memcmp(data, "text-indent", 11) == 0) {
                return CSSStyleValuePair::KeyKind::TextIndent;
            }
            if (memcmp(data, "text-shadow", 11) == 0) {
                return CSSStyleValuePair::KeyKind::TextShadow;
            }
            break;
        case 'u':
            if (memcmp(data, "user-select", 11) == 0) {
                return CSSStyleValuePair::KeyKind::UserSelect;
            }
            break;
        case 'w':
            if (memcmp(data, "will-change", 11) == 0) {
                return CSSStyleValuePair::KeyKind::WillChange;
            }
            if (memcmp(data, "white-space", 11) == 0) {
                return CSSStyleValuePair::KeyKind::WhiteSpace;
            }
            break;
        case 'g':
            if (memcmp(data, "grid-column", 11) == 0) {
                return CSSStyleValuePair::KeyKind::GridColumn;
            }
            break;
        }
        break;
    case 12:
        // border-image
        // border-style
        // border-width
        // border-color
        // border-right
        // padding-left
        // margin-right
        // unicode-bidi
        // caption-side
        // fill-opacity
        // stroke-width
        // stop-opacity
        // word-spacing
        // font-kerning
        // grid-row-end
        // grid-row-gap
        // justify-self
        // aspect-ratio
        switch (data[0]) {
        case 'i':
            if (memcmp(data, "inset-inline", 12) == 0) {
                return CSSStyleValuePair::KeyKind::InsetInline;
            }
            break;
        case 'a':
            if (memcmp(data, "aspect-ratio", 12) == 0) {
                return CSSStyleValuePair::KeyKind::AspectRatio;
            }
            break;
        case 'b':
            if (memcmp(data, "border-block", 12) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBlock;
            }
            if (memcmp(data, "border-image", 12) == 0) {
                return CSSStyleValuePair::KeyKind::BorderImage;
            }
            if (memcmp(data, "border-style", 12) == 0) {
                return CSSStyleValuePair::KeyKind::BorderStyle;
            }
            if (memcmp(data, "border-width", 12) == 0) {
                return CSSStyleValuePair::KeyKind::BorderWidth;
            }
            if (memcmp(data, "border-color", 12) == 0) {
                return CSSStyleValuePair::KeyKind::BorderColor;
            }
            if (memcmp(data, "border-right", 12) == 0) {
                return CSSStyleValuePair::KeyKind::BorderRight;
            }
            if (memcmp(data, "break-before", 12) == 0) {
                return CSSStyleValuePair::KeyKind::BreakBefore;
            }
            if (memcmp(data, "break-inside", 12) == 0) {
                return CSSStyleValuePair::KeyKind::BreakInside;
            }
            break;
        case 'c':
            if (memcmp(data, "caption-side", 12) == 0) {
                return CSSStyleValuePair::KeyKind::CaptionSide;
            }
            if (memcmp(data, "color-scheme", 12) == 0) {
                return CSSStyleValuePair::KeyKind::ColorScheme;
            }
            if (memcmp(data, "column-count", 12) == 0) {
                return CSSStyleValuePair::KeyKind::ColumnCount;
            }
            if (memcmp(data, "column-width", 12) == 0) {
                return CSSStyleValuePair::KeyKind::ColumnWidth;
            }
            break;
        case 'p':
            if (memcmp(data, "padding-left", 12) == 0) {
                return CSSStyleValuePair::KeyKind::PaddingLeft;
            }
            break;
        case 'm':
            if (memcmp(data, "margin-right", 12) == 0) {
                return CSSStyleValuePair::KeyKind::MarginRight;
            }
            if (memcmp(data, "margin-block", 12) == 0) {
                return CSSStyleValuePair::KeyKind::MarginBlock;
            }
            break;
        case 't':
            if (memcmp(data, "table-layout", 12) == 0) {
                return CSSStyleValuePair::KeyKind::TableLayout;
            }
            if (memcmp(data, "text-justify", 12) == 0) {
                return CSSStyleValuePair::KeyKind::TextJustify;
            }
            break;
        case 'u':
            if (memcmp(data, "unicode-bidi", 12) == 0) {
                return CSSStyleValuePair::KeyKind::UnicodeBidi;
            }
            break;
        case 'f':
            if (memcmp(data, "fill-opacity", 12) == 0) {
                return CSSStyleValuePair::KeyKind::FillOpacity;
            }
            if (memcmp(data, "font-kerning", 12) == 0) {
                return CSSStyleValuePair::KeyKind::FontKerning;
            }
            break;
        case 's':
            if (memcmp(data, "stroke-width", 12) == 0) {
                return CSSStyleValuePair::KeyKind::StrokeWidth;
            }
            if (memcmp(data, "stop-opacity", 12) == 0) {
                return CSSStyleValuePair::KeyKind::StopOpacity;
            }
            break;
        case 'w':
            if (memcmp(data, "word-spacing", 12) == 0) {
                return CSSStyleValuePair::KeyKind::WordSpacing;
            }
            break;
        case 'g':
            if (memcmp(data, "grid-row-end", 12) == 0) {
                return CSSStyleValuePair::KeyKind::GridRowEnd;
            }
            if (memcmp(data, "grid-row-gap", 12) == 0) {
                return CSSStyleValuePair::KeyKind::RowGap;
            }
            break;
        case 'j':
            if (memcmp(data, "justify-self", 12) == 0) {
                return CSSStyleValuePair::KeyKind::JustifySelf;
            }
            break;
        case '-':
#if defined(STARFISH_ENABLE_CSS_WEBKIT_FLEX_PREFIX)
            if (memcmp(data, "-webkit-flex", 12) == 0) {
                return CSSStyleValuePair::KeyKind::Flex;
            }
#endif
            if (memcmp(data, "-webkit-mask", 12) == 0) {
                return CSSStyleValuePair::KeyKind::Mask;
            }
            break;
        }
        break;
    case 13:
        // border-radius
        // padding-right
        // padding-block
        // margin-bottom
        // margin-inline
        // border-bottom
        // align-content
        // counter-reset
        // outline-width
        // outline-style
        // outline-color
        // overflow-wrap
        // text-overflow
        // mask-position
        // grid-template
        // justify-items
        switch (data[0]) {
        case 'g':
            if (memcmp(data, "grid-template", 13) == 0) {
                return CSSStyleValuePair::KeyKind::GridTemplate;
            }
            break;
        case 'p':
            if (memcmp(data, "padding-right", 13) == 0) {
                return CSSStyleValuePair::KeyKind::PaddingRight;
            }
            if (memcmp(data, "padding-block", 13) == 0) {
                return CSSStyleValuePair::KeyKind::PaddingBlock;
            }
            break;
        case 'm':
            if (memcmp(data, "margin-bottom", 13) == 0) {
                return CSSStyleValuePair::KeyKind::MarginBottom;
            }
            if (memcmp(data, "margin-inline", 13) == 0) {
                return CSSStyleValuePair::KeyKind::MarginInline;
            }
            if (memcmp(data, "mask-position", 13) == 0) {
                return CSSStyleValuePair::KeyKind::MaskPosition;
            }
            break;
        case 'b':
            if (memcmp(data, "border-inline", 13) == 0) {
                return CSSStyleValuePair::KeyKind::BorderInline;
            }
            if (memcmp(data, "border-bottom", 13) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBottom;
            }
            if (memcmp(data, "border-radius", 13) == 0) {
                return CSSStyleValuePair::KeyKind::BorderRadius;
            }
            break;
        case 'a':
            if (memcmp(data, "align-content", 13) == 0) {
                return CSSStyleValuePair::KeyKind::AlignContent;
            }
            break;
        case 'j':
            if (memcmp(data, "justify-items", 13) == 0) {
                return CSSStyleValuePair::KeyKind::JustifyItems;
            }
            break;
        case 'c':
            if (memcmp(data, "counter-reset", 13) == 0) {
                return CSSStyleValuePair::KeyKind::CounterReset;
            }
            break;
        case 't':
            if (memcmp(data, "text-overflow", 13) == 0) {
                return CSSStyleValuePair::KeyKind::TextOverflow;
            }
            break;
        case 'o':
            if (memcmp(data, "outline-width", 13) == 0) {
                return CSSStyleValuePair::KeyKind::OutlineWidth;
            }
            if (memcmp(data, "outline-style", 13) == 0) {
                return CSSStyleValuePair::KeyKind::OutlineStyle;
            }
            if (memcmp(data, "outline-color", 13) == 0) {
                return CSSStyleValuePair::KeyKind::OutlineColor;
            }
            if (memcmp(data, "overflow-wrap", 13) == 0) {
                return CSSStyleValuePair::KeyKind::OverflowWrap;
            }
            break;
#if defined(STARFISH_ENABLE_CSS_WEBKIT_FLEX_PREFIX)
        case '-':
            if (memcmp(data, "-webkit-order", 13) == 0) {
                return CSSStyleValuePair::KeyKind::Order;
            }
            break;
#endif
        }
        break;
    case 14:
        // vertical-align
        // padding-bottom
        // border-spacing
        // flex-direction
        // outline-offset
        // text-transform
        // letter-spacing
        // grid-row-start
        // animation-name
        // padding-inline
        // stroke-linecap
        // stroke-opacity
        // mix-blend-mode
        // container-type
        // container-name
        switch (data[0]) {
        case 'c':
            if (memcmp(data, "container-type", 14) == 0) {
                return CSSStyleValuePair::KeyKind::ContainerType;
            }
            if (memcmp(data, "container-name", 14) == 0) {
                return CSSStyleValuePair::KeyKind::ContainerName;
            }
            break;
        case 'a':
#if defined(STARFISH_ENABLE_ANIMATION)
            if (memcmp(data, "animation-name", 14) == 0) {
                return CSSStyleValuePair::KeyKind::AnimationName;
            }
            break;
#endif
        case 'b':
            if (memcmp(data, "border-spacing", 14) == 0) {
                return CSSStyleValuePair::KeyKind::BorderSpacing;
            }
            break;
        case 'f':
            if (memcmp(data, "flex-direction", 14) == 0) {
                return CSSStyleValuePair::KeyKind::FlexDirection;
            }
            break;
        case 'v':
            if (memcmp(data, "vertical-align", 14) == 0) {
                return CSSStyleValuePair::KeyKind::VerticalAlign;
            }
            break;
        case 'p':
            if (memcmp(data, "padding-bottom", 14) == 0) {
                return CSSStyleValuePair::KeyKind::PaddingBottom;
            }
            if (memcmp(data, "padding-inline", 14) == 0) {
                return CSSStyleValuePair::KeyKind::PaddingInline;
            }
            if (memcmp(data, "pointer-events", 14) == 0) {
                return CSSStyleValuePair::KeyKind::PointerEvents;
            }
            break;
        case 'o':
            if (memcmp(data, "outline-offset", 14) == 0) {
                return CSSStyleValuePair::KeyKind::OutlineOffset;
            }
            break;
        case 't':
            if (memcmp(data, "text-transform", 14) == 0) {
                return CSSStyleValuePair::KeyKind::TextTransform;
            }
            if (memcmp(data, "text-wrap-mode", 14) == 0) {
                return CSSStyleValuePair::KeyKind::TextWrapMode;
            }
            break;
        case 'l':
            if (memcmp(data, "letter-spacing", 14) == 0) {
                return CSSStyleValuePair::KeyKind::LetterSpacing;
            }
            break;
        case 'g':
            if (memcmp(data, "grid-row-start", 14) == 0) {
                return CSSStyleValuePair::KeyKind::GridRowStart;
            }
            if (memcmp(data, "grid-auto-flow", 14) == 0) {
                return CSSStyleValuePair::KeyKind::GridAutoFlow;
            }
            if (memcmp(data, "grid-auto-rows", 14) == 0) {
                return CSSStyleValuePair::KeyKind::GridAutoRows;
            }
            break;
        case 's':
            if (memcmp(data, "stroke-linecap", 14) == 0) {
                return CSSStyleValuePair::KeyKind::StrokeLineCap;
            }
            if (memcmp(data, "stroke-opacity", 14) == 0) {
                return CSSStyleValuePair::KeyKind::StrokeOpacity;
            }
            break;
        case 'm':
            if (memcmp(data, "max-block-size", 14) == 0) {
                return CSSStyleValuePair::KeyKind::MaxBlockSize;
            }
            if (memcmp(data, "min-block-size", 14) == 0) {
                return CSSStyleValuePair::KeyKind::MinBlockSize;
            }
            if (memcmp(data, "mix-blend-mode", 14) == 0) {
                return CSSStyleValuePair::KeyKind::MixBlendMode;
            }
            if (memcmp(data, "mask-composite", 14) == 0) {
                return CSSStyleValuePair::KeyKind::MaskComposite;
            }
            break;
        }
        break;
    case 15:
        // text-decoration
        // background-size
        // border-collapse
        // justify-content
        // background-clip
        // object-position
        // list-style-type
        // grid-column-end
        // grid-column-gap
        // animation-delay
        // stroke-linejoin
        switch (data[0]) {
        case 'a':
#if defined(STARFISH_ENABLE_ANIMATION)
            if (memcmp(data, "animation-delay", 15) == 0) {
                return CSSStyleValuePair::KeyKind::AnimationDelay;
            }
#endif
            break;
        case 'j':
            if (memcmp(data, "justify-content", 15) == 0) {
                return CSSStyleValuePair::KeyKind::JustifyContent;
            }
            break;
        case 't':
            if (memcmp(data, "text-decoration", 15) == 0) {
                return CSSStyleValuePair::KeyKind::TextDecoration;
            }
            if (memcmp(data, "text-wrap-style", 15) == 0) {
                return CSSStyleValuePair::KeyKind::TextWrapStyle;
            }
            if (memcmp(data, "text-align-last", 15) == 0) {
                return CSSStyleValuePair::KeyKind::TextAlignLast;
            }
            break;
        case 'b':
            if (memcmp(data, "background-size", 15) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundSize;
            }
            if (memcmp(data, "background-clip", 15) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundClip;
            }
            if (memcmp(data, "border-collapse", 15) == 0) {
                return CSSStyleValuePair::KeyKind::BorderCollapse;
            }
            break;
        case 'l':
            if (memcmp(data, "list-style-type", 15) == 0) {
                return CSSStyleValuePair::KeyKind::ListStyleType;
            }
            break;
        case 'o':
            if (memcmp(data, "object-position", 15) == 0) {
                return CSSStyleValuePair::KeyKind::ObjectPosition;
            }
            break;
        case 'i':
            if (memcmp(data, "inset-block-end", 15) == 0) {
                return CSSStyleValuePair::KeyKind::InsetBlockEnd;
            }
            if (memcmp(data, "image-rendering", 15) == 0) {
                return CSSStyleValuePair::KeyKind::ImageRendering;
            }
            break;
        case 'g':
            if (memcmp(data, "grid-column-end", 15) == 0) {
                return CSSStyleValuePair::KeyKind::GridColumnEnd;
            }
            if (memcmp(data, "grid-column-gap", 15) == 0) {
                // grid-column-gap is legacy gap property.
                // This is replaced by column-gap.
                return CSSStyleValuePair::KeyKind::ColumnGap;
            }
            break;
        case 's':
            if (memcmp(data, "stroke-linejoin", 15) == 0) {
                return CSSStyleValuePair::KeyKind::StrokeLineJoin;
            }
            break;
        case 'm':
            if (memcmp(data, "max-inline-size", 15) == 0) {
                return CSSStyleValuePair::KeyKind::MaxInlineSize;
            }
            if (memcmp(data, "min-inline-size", 15) == 0) {
                return CSSStyleValuePair::KeyKind::MinInlineSize;
            }
            break;
        }
        break;
    case 16:
        // transform-origin
        // background-color
        // background-image
        // border-top-color
        // border-top-style
        // border-top-width
        // list-style-image
        // transition-delay
        switch (data[0]) {
        case 'i':
            if (memcmp(data, "inset-inline-end", 16) == 0) {
                return CSSStyleValuePair::KeyKind::InsetInlineEnd;
            }
            break;
        case 't':
            if (memcmp(data, "transform-origin", 16) == 0) {
                return CSSStyleValuePair::KeyKind::TransformOrigin;
            }
            if (memcmp(data, "transition-delay", 16) == 0) {
                return CSSStyleValuePair::KeyKind::TransitionDelay;
            }
            break;

        case 'b':
            if (memcmp(data, "background-color", 16) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundColor;
            }
            if (memcmp(data, "background-image", 16) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundImage;
            }
            if (memcmp(data, "border-top-color", 16) == 0) {
                return CSSStyleValuePair::KeyKind::BorderTopColor;
            }
            if (memcmp(data, "border-top-style", 16) == 0) {
                return CSSStyleValuePair::KeyKind::BorderTopStyle;
            }
            if (memcmp(data, "border-top-width", 16) == 0) {
                return CSSStyleValuePair::KeyKind::BorderTopWidth;
            }
            if (memcmp(data, "border-block-end", 16) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBlockEnd;
            }
            break;
        case 'l':
            if (memcmp(data, "list-style-image", 16) == 0) {
                return CSSStyleValuePair::KeyKind::ListStyleImage;
            }
            break;
        case 'm':
            if (memcmp(data, "margin-block-end", 16) == 0) {
                return CSSStyleValuePair::KeyKind::MarginBlockEnd;
            }
            break;
        case 'p':
            if (memcmp(data, "page-break-after", 16) == 0) {
                return CSSStyleValuePair::KeyKind::PageBreakAfter;
            }
            break;
        }
        break;
    case 's':
        if (memcmp(data, "stroke-dasharray", 16) == 0) {
            return CSSStyleValuePair::KeyKind::StrokeDasharray;
        }
        break;
    case 17:
        // border-left-color
        // border-left-style
        // border-left-width
        // background-repeat
        // background-origin
        // counter-increment
        // grid-column-start
        // padding-block-end
        // stroke-miterlimit
        switch (data[0]) {
        case 'i':
            if (memcmp(data, "inset-block-start", 17) == 0) {
                return CSSStyleValuePair::KeyKind::InsetBlockStart;
            }
            break;
        case 'b':
            if (memcmp(data, "border-left-color", 17) == 0) {
                return CSSStyleValuePair::KeyKind::BorderLeftColor;
            }
            if (memcmp(data, "border-left-style", 17) == 0) {
                return CSSStyleValuePair::KeyKind::BorderLeftStyle;
            }
            if (memcmp(data, "border-left-width", 17) == 0) {
                return CSSStyleValuePair::KeyKind::BorderLeftWidth;
            }
            if (memcmp(data, "border-inline-end", 17) == 0) {
                return CSSStyleValuePair::KeyKind::BorderInlineEnd;
            }
            if (memcmp(data, "background-repeat", 17) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundRepeat;
            }
            if (memcmp(data, "background-origin", 17) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundOrigin;
            }
            break;
        case 'c':
            if (memcmp(data, "counter-increment", 17) == 0) {
                return CSSStyleValuePair::KeyKind::CounterIncrement;
            }
            if (memcmp(data, "column-rule-color", 17) == 0) {
                return CSSStyleValuePair::KeyKind::ColumnRuleColor;
            }
            if (memcmp(data, "column-rule-style", 17) == 0) {
                return CSSStyleValuePair::KeyKind::ColumnRuleStyle;
            }
            if (memcmp(data, "column-rule-width", 17) == 0) {
                return CSSStyleValuePair::KeyKind::ColumnRuleWidth;
            }
            break;
        case 'g':
            if (memcmp(data, "grid-column-start", 17) == 0) {
                return CSSStyleValuePair::KeyKind::GridColumnStart;
            }
            if (memcmp(data, "grid-auto-columns", 17) == 0) {
                return CSSStyleValuePair::KeyKind::GridAutoColumns;
            }
            break;
        case 'm':
            if (memcmp(data, "margin-inline-end", 17) == 0) {
                return CSSStyleValuePair::KeyKind::MarginInlineEnd;
            }
            break;
        case 'p':
            if (memcmp(data, "padding-block-end", 17) == 0) {
                return CSSStyleValuePair::KeyKind::PaddingBlockEnd;
            }
            if (memcmp(data, "page-break-before", 17) == 0) {
                return CSSStyleValuePair::KeyKind::PageBreakBefore;
            }
            if (memcmp(data, "page-break-inside", 17) == 0) {
                return CSSStyleValuePair::KeyKind::PageBreakInside;
            }
            break;
        case 's':
            if (memcmp(data, "stroke-miterlimit", 17) == 0) {
                return CSSStyleValuePair::KeyKind::StrokeMiterLimit;
            }
            if (memcmp(data, "stroke-dashoffset", 17) == 0) {
                return CSSStyleValuePair::KeyKind::StrokeDashoffset;
            }
            break;
        case '-':
            if (memcmp(data, "-webkit-mask-size", 17) == 0) {
                return CSSStyleValuePair::KeyKind::MaskSize;
            }
            if (memcmp(data, "-webkit-mask-clip", 17) == 0) {
                return CSSStyleValuePair::KeyKind::MaskClip;
            }
#if defined(STARFISH_ENABLE_CSS_WEBKIT_FLEX_PREFIX)
            if (memcmp(data, "-webkit-flex-flow", 17) == 0) {
                return CSSStyleValuePair::KeyKind::FlexFlow;
            }
            if (memcmp(data, "-webkit-flex-grow", 17) == 0) {
                return CSSStyleValuePair::KeyKind::FlexGrow;
            }
            if (memcmp(data, "-webkit-flex-wrap", 17) == 0) {
                return CSSStyleValuePair::KeyKind::FlexWrap;
            }
#endif
#if defined(STARFISH_ENABLE_CSS_WEBKIT_TRANSFORM_PREFIX)
            if (memcmp(data, "-webkit-transform", 17) == 0) {
                return CSSStyleValuePair::KeyKind::Transform;
            }
#endif
            break;
        }
        break;
    case 18:
        // border-image-slice
        // border-image-width
        // border-right-style
        // border-right-width
        // border-right-color
        // border-block-start
        // grid-template-rows
        // animation-duration
        // padding-inline-end
        // margin-block-start
        switch (data[0]) {
        case 'i':
            if (memcmp(data, "inset-inline-start", 18) == 0) {
                return CSSStyleValuePair::KeyKind::InsetInlineStart;
            }
            break;
        case 'c':
            if (memcmp(data, "content-visibility", 18) == 0) {
                return CSSStyleValuePair::KeyKind::ContentVisibility;
            }
            break;
        case 'a':
#if defined(STARFISH_ENABLE_ANIMATION)
            if (memcmp(data, "animation-duration", 18) == 0) {
                return CSSStyleValuePair::KeyKind::AnimationDuration;
            }
            break;
#endif
        case 'b':
            if (memcmp(data, "border-block-color", 18) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBlockColor;
            }
            if (memcmp(data, "border-block-style", 18) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBlockStyle;
            }
            if (memcmp(data, "border-block-width", 18) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBlockWidth;
            }
            if (memcmp(data, "border-image-slice", 18) == 0) {
                return CSSStyleValuePair::KeyKind::BorderImageSlice;
            }
            if (memcmp(data, "border-image-width", 18) == 0) {
                return CSSStyleValuePair::KeyKind::BorderImageWidth;
            }
            if (memcmp(data, "border-right-style", 18) == 0) {
                return CSSStyleValuePair::KeyKind::BorderRightStyle;
            }
            if (memcmp(data, "border-right-width", 18) == 0) {
                return CSSStyleValuePair::KeyKind::BorderRightWidth;
            }
            if (memcmp(data, "border-right-color", 18) == 0) {
                return CSSStyleValuePair::KeyKind::BorderRightColor;
            }
            if (memcmp(data, "border-block-start", 18) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBlockStart;
            }
            break;
        case 'g':
            if (memcmp(data, "grid-template-rows", 18) == 0) {
                return CSSStyleValuePair::KeyKind::GridTemplateRows;
            }
            break;
        case 'm':
            if (memcmp(data, "margin-block-start", 18) == 0) {
                return CSSStyleValuePair::KeyKind::MarginBlockStart;
            }
            break;
        case 'p':
            if (memcmp(data, "padding-inline-end", 18) == 0) {
                return CSSStyleValuePair::KeyKind::PaddingInlineEnd;
            }
            break;
        case '-':
            if (memcmp(data, "-webkit-mask-image", 18) == 0) {
                return CSSStyleValuePair::KeyKind::MaskImage;
            }
#if defined(STARFISH_ENABLE_CSS_WEBKIT_FLEX_PREFIX)
            if (memcmp(data, "-webkit-flex-basis", 18) == 0) {
                return CSSStyleValuePair::KeyKind::FlexBasis;
            }
            if (memcmp(data, "-webkit-align-self", 18) == 0) {
                return CSSStyleValuePair::KeyKind::AlignSelf;
            }
#endif
#if defined(STARFISH_ENABLE_CSS_WEBKIT_TRANSITION_PREFIX)
            if (memcmp(data, "-webkit-transition", 18) == 0) {
                return CSSStyleValuePair::KeyKind::Transition;
            }
#endif
#if defined(STARFISH_ENABLE_CSS_WEBKIT_BOX_PREFIX)
            if (memcmp(data, "-webkit-box-orient", 18) == 0) {
                return CSSStyleValuePair::KeyKind::BoxOrient;
            }
#endif
#if defined(STARFISH_ENABLE_CSS_WEBKIT_LINE_PREFIX)
            if (memcmp(data, "-webkit-line-clamp", 18) == 0) {
                return CSSStyleValuePair::KeyKind::LineClamp;
            }
#endif
            break;
        }
        break;
    case 19:
        // animation-direction
        // background-repeat-x
        // background-repeat-y
        // border-image-outset
        // border-image-repeat
        // border-image-source
        // border-bottom-style
        // border-bottom-width
        // border-bottom-color
        // background-position
        // list-style-position
        // grid-template-areas
        // margin-inline-start
        // padding-block-start
        // scroll-marker-group
        switch (data[0]) {
        case 'a':
#if defined(STARFISH_ENABLE_ANIMATION)
            if (memcmp(data, "animation-direction", 19) == 0) {
                return CSSStyleValuePair::KeyKind::AnimationDirection;
            }
            if (memcmp(data, "animation-fill-mode", 19) == 0) {
                return CSSStyleValuePair::KeyKind::AnimationFillMode;
            }
#endif
            break;
        case 's':
            if (memcmp(data, "scroll-marker-group", 19) == 0) {
                return CSSStyleValuePair::KeyKind::ScrollMarkerGroup;
            }
            break;
        case 'b':
            if (memcmp(data, "border-inline-color", 19) == 0) {
                return CSSStyleValuePair::KeyKind::BorderInlineColor;
            }
            if (memcmp(data, "border-inline-style", 19) == 0) {
                return CSSStyleValuePair::KeyKind::BorderInlineStyle;
            }
            if (memcmp(data, "border-inline-width", 19) == 0) {
                return CSSStyleValuePair::KeyKind::BorderInlineWidth;
            }
            if (memcmp(data, "background-repeat-x", 19) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundRepeatX;
            }
            if (memcmp(data, "background-repeat-y", 19) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundRepeatY;
            }
            if (memcmp(data, "background-position", 19) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundPosition;
            }
            if (memcmp(data, "border-image-outset", 19) == 0) {
                return CSSStyleValuePair::KeyKind::BorderImageOutset;
            }
            if (memcmp(data, "border-image-repeat", 19) == 0) {
                return CSSStyleValuePair::KeyKind::BorderImageRepeat;
            }
            if (memcmp(data, "border-image-source", 19) == 0) {
                return CSSStyleValuePair::KeyKind::BorderImageSource;
            }
            if (memcmp(data, "border-bottom-style", 19) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBottomStyle;
            }
            if (memcmp(data, "border-bottom-width", 19) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBottomWidth;
            }
            if (memcmp(data, "border-bottom-color", 19) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBottomColor;
            }
            if (memcmp(data, "border-inline-start", 19) == 0) {
                return CSSStyleValuePair::KeyKind::BorderInlineStart;
            }
            break;
        case 'l':
            if (memcmp(data, "list-style-position", 19) == 0) {
                return CSSStyleValuePair::KeyKind::ListStylePosition;
            }
            break;
        case 'm':
            if (memcmp(data, "margin-inline-start", 19) == 0) {
                return CSSStyleValuePair::KeyKind::MarginInlineStart;
            }
            break;
        case 'p':
            if (memcmp(data, "padding-block-start", 19) == 0) {
                return CSSStyleValuePair::KeyKind::PaddingBlockStart;
            }
            break;
        case 't':
            if (memcmp(data, "transition-property", 19) == 0) {
                return CSSStyleValuePair::KeyKind::TransitionProperty;
            }
            if (memcmp(data, "transition-duration", 19) == 0) {
                return CSSStyleValuePair::KeyKind::TransitionDuration;
            }
            break;
        case 'g':
            if (memcmp(data, "grid-template-areas", 19) == 0) {
                return CSSStyleValuePair::KeyKind::GridTemplateAreas;
            }
            break;
        case '-':
            if (memcmp(data, "-webkit-mask-repeat", 19) == 0) {
                return CSSStyleValuePair::KeyKind::MaskRepeat;
            }
#if defined(STARFISH_ENABLE_CSS_WEBKIT_FLEX_PREFIX)
            if (memcmp(data, "-webkit-flex-shrink", 19) == 0) {
                return CSSStyleValuePair::KeyKind::FlexShrink;
            }
            if (memcmp(data, "-webkit-align-items", 19) == 0) {
                return CSSStyleValuePair::KeyKind::AlignItems;
            }
#endif
            break;
        }
        break;

    case 20:
        // animation-play-state
        // box-decoration-break
        // padding-inline-start
        // text-decoration-line
        switch (data[0]) {
        case 'a':
#if defined(STARFISH_ENABLE_ANIMATION)
            if (memcmp(data, "animation-play-state", 20) == 0) {
                return CSSStyleValuePair::KeyKind::AnimationPlayState;
            }
#endif
            break;
        case 'b':
            if (memcmp(data, "box-decoration-break", 20) == 0) {
                return CSSStyleValuePair::KeyKind::BoxDecorationBreak;
            }
            break;
        case 'p':
            if (memcmp(data, "padding-inline-start", 20) == 0) {
                return CSSStyleValuePair::KeyKind::PaddingInlineStart;
            }
            break;
        case 'o':
            if (memcmp(data, "overflow-clip-margin", 20) == 0) {
                return CSSStyleValuePair::KeyKind::OverflowClipMargin;
            }
            break;
        case 't':
            if (memcmp(data, "text-decoration-line", 20) == 0) {
                return CSSStyleValuePair::KeyKind::TextDecorationLine;
            }
            break;
        case 'w':
            if (memcmp(data, "white-space-collapse", 20) == 0) {
                return CSSStyleValuePair::KeyKind::WhiteSpaceCollapse;
            }
            break;
        }
        break;
    case 21:
        // background-position-x
        // background-position-y
        // background-attachment
        // grid-template-columns
        // text-decoration-color
        // text-decoration-style
        switch (data[0]) {
        case 'b':
            if (memcmp(data, "background-position-x", 21) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundPositionX;
            }
            if (memcmp(data, "background-position-y", 21) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundPositionY;
            }
            if (memcmp(data, "background-attachment", 21) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundAttachment;
            }
            break;
        case 'g':
            if (memcmp(data, "grid-template-columns", 21) == 0) {
                return CSSStyleValuePair::KeyKind::GridTemplateColumns;
            }
            break;
        case 't':
            if (memcmp(data, "text-decoration-color", 21) == 0) {
                return CSSStyleValuePair::KeyKind::TextDecorationColor;
            }
            if (memcmp(data, "text-decoration-style", 21) == 0) {
                return CSSStyleValuePair::KeyKind::TextDecorationStyle;
            }
            break;
        case '-':
            if (memcmp(data, "-webkit-mask-position", 21) == 0) {
                return CSSStyleValuePair::KeyKind::MaskPosition;
            }
#if defined(STARFISH_ENABLE_CSS_WEBKIT_FLEX_PREFIX)
            if (memcmp(data, "-webkit-align-content", 21) == 0) {
                return CSSStyleValuePair::KeyKind::AlignContent;
            }
#endif
            break;
        }
        break;
    case 22:
        // border-top-left-radius
        // border-block-end-color
        // border-block-end-style
        // border-block-end-width
        switch (data[0]) {
        case 'b':
            if (memcmp(data, "border-top-left-radius", 22) == 0) {
                return CSSStyleValuePair::KeyKind::BorderTopLeftRadius;
            }
            if (memcmp(data, "border-block-end-color", 22) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBlockEndColor;
            }
            if (memcmp(data, "border-block-end-style", 22) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBlockEndStyle;
            }
            if (memcmp(data, "border-block-end-width", 22) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBlockEndWidth;
            }
            break;
#if defined(STARFISH_ENABLE_CSS_WEBKIT_FLEX_PREFIX)
        case '-':
            if (memcmp(data, "-webkit-flex-direction", 22) == 0) {
                return CSSStyleValuePair::KeyKind::FlexDirection;
            }
            break;
#endif
        }
        break;
    case 23:
        // border-top-right-radius
        // text-underline-position
        // -webkit-background-clip
        // -webkit-text-fill-color
        switch (data[0]) {
        case '-':
            if (memcmp(data, "-webkit-background-clip", 23) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundClip;
            }
            if (memcmp(data, "-webkit-text-fill-color", 23) == 0) {
                return CSSStyleValuePair::KeyKind::Color;
            }
#if defined(STARFISH_ENABLE_CSS_WEBKIT_FLEX_PREFIX)
            if (memcmp(data, "-webkit-justify-content", 23) == 0) {
                return CSSStyleValuePair::KeyKind::JustifyContent;
            }
#endif
            break;
        case 'b':
            if (memcmp(data, "border-top-right-radius", 23) == 0) {
                return CSSStyleValuePair::KeyKind::BorderTopRightRadius;
            }
            if (memcmp(data, "border-inline-end-color", 23) == 0) {
                return CSSStyleValuePair::KeyKind::BorderInlineEndColor;
            }
            if (memcmp(data, "border-inline-end-style", 23) == 0) {
                return CSSStyleValuePair::KeyKind::BorderInlineEndStyle;
            }
            if (memcmp(data, "border-inline-end-width", 23) == 0) {
                return CSSStyleValuePair::KeyKind::BorderInlineEndWidth;
            }
            break;
        case 't':
            if (memcmp(data, "text-underline-position", 23) == 0) {
                return CSSStyleValuePair::KeyKind::TextUnderlinePosition;
            }
            break;
        }
        break;
    case 24:
        // border-block-start-color
        // border-block-start-width
        // -webkit-transform-origin
        switch (data[0]) {
        case 'b':
            if (memcmp(data, "border-block-start-color", 24) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBlockStartColor;
            }
            if (memcmp(data, "border-block-start-style", 24) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBlockStartStyle;
            }
            if (memcmp(data, "border-block-start-width", 24) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBlockStartWidth;
            }
            break;
#if defined(STARFISH_ENABLE_CSS_WEBKIT_TRANSFORM_PREFIX)
        case '-':
            if (memcmp(data, "-webkit-transform-origin", 24) == 0) {
                return CSSStyleValuePair::KeyKind::TransformOrigin;
            }
            break;
#endif
        }
        break;
    case 25:
        // border-bottom-left-radius
        // animation-iteration-count
        // animation-timing-function
        switch (data[0]) {
        case 'a':
#if defined(STARFISH_ENABLE_ANIMATION)
            if (memcmp(data, "animation-iteration-count", 25) == 0) {
                return CSSStyleValuePair::KeyKind::AnimationIterationCount;
            }
            if (memcmp(data, "animation-timing-function", 25) == 0) {
                return CSSStyleValuePair::KeyKind::AnimationTimingFunction;
            }
#endif
            break;
        case 'b':
            if (memcmp(data, "border-bottom-left-radius", 25) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBottomLeftRadius;
            }
            if (memcmp(data, "border-inline-start-color", 25) == 0) {
                return CSSStyleValuePair::KeyKind::BorderInlineStartColor;
            }
            if (memcmp(data, "border-inline-start-width", 25) == 0) {
                return CSSStyleValuePair::KeyKind::BorderInlineStartWidth;
            }
            if (memcmp(data, "border-inline-start-style", 25) == 0) {
                return CSSStyleValuePair::KeyKind::BorderInlineStartStyle;
            }
            break;
        }
        break;
    case 26:
        // border-bottom-right-radius
        // transition-timing-function
        switch (data[0]) {
        case 'b':
            if (memcmp(data, "border-bottom-right-radius", 26) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBottomRightRadius;
            }
            break;
        case 't':
            if (memcmp(data, "transition-timing-function", 26) == 0) {
                return CSSStyleValuePair::KeyKind::TransitionTimingFunction;
            }
            break;
        }
        break;
    }

    // https://www.w3.org/TR/css-variables-1/#defining-variables
    // The name "--" alone is reserved, so it does not name a custom property.
    if (length > 2 && data[0] == '-' && data[1] == '-') {
        return CSSStyleValuePair::KeyKind::CustomProperty;
    }

    return CSSStyleValuePair::KeyKind::Unknown;
}

CSSStyleValuePair::KeyKind CSSStyleLookupTrie::lookupCSSStyleCamelCase(
    const char* data, unsigned length)
{
    switch (length) {
    case 1:
        if (memcmp(data, "x", 1) == 0) {
            return CSSStyleValuePair::KeyKind::X;
        } else if (memcmp(data, "y", 1) == 0) {
            return CSSStyleValuePair::KeyKind::Y;
        } else if (memcmp(data, "d", 1) == 0) {
            return CSSStyleValuePair::KeyKind::D;
        } else if (memcmp(data, "r", 1) == 0) {
            return CSSStyleValuePair::KeyKind::R;
        }
        break;
    case 2:
        if (memcmp(data, "cx", 2) == 0) {
            return CSSStyleValuePair::KeyKind::CX;
        } else if (memcmp(data, "cy", 2) == 0) {
            return CSSStyleValuePair::KeyKind::CY;
        } else if (memcmp(data, "rx", 2) == 0) {
            return CSSStyleValuePair::KeyKind::RX;
        } else if (memcmp(data, "ry", 2) == 0) {
            return CSSStyleValuePair::KeyKind::RY;
        } else if (memcmp(data, "x1", 2) == 0) {
            return CSSStyleValuePair::KeyKind::X1;
        } else if (memcmp(data, "y1", 2) == 0) {
            return CSSStyleValuePair::KeyKind::Y1;
        } else if (memcmp(data, "x2", 2) == 0) {
            return CSSStyleValuePair::KeyKind::X2;
        } else if (memcmp(data, "y2", 2) == 0) {
            return CSSStyleValuePair::KeyKind::Y2;
        }
        break;
    case 3:
        if (memcmp(data, "all", 3) == 0) {
            return CSSStyleValuePair::KeyKind::All;
        }
        if (memcmp(data, "top", 3) == 0) {
            return CSSStyleValuePair::KeyKind::Top;
        }
        if (memcmp(data, "src", 3) == 0) {
            return CSSStyleValuePair::KeyKind::Src;
        }
        if (memcmp(data, "gap", 3) == 0) {
            return CSSStyleValuePair::KeyKind::Gap;
        }
        break;
    case 4:
        switch (data[0]) {
        case 'c':
            if (memcmp(data, "clip", 4) == 0) {
                return CSSStyleValuePair::KeyKind::Clip;
            }
            break;
        case 'f':
            if (memcmp(data, "font", 4) == 0) {
                return CSSStyleValuePair::KeyKind::Font;
            }
            if (memcmp(data, "flex", 4) == 0) {
                return CSSStyleValuePair::KeyKind::Flex;
            }
            if (memcmp(data, "fill", 4) == 0) {
                return CSSStyleValuePair::KeyKind::Fill;
            }
            break;
        case 'l':
            if (memcmp(data, "left", 4) == 0) {
                return CSSStyleValuePair::KeyKind::Left;
            }
            break;
        case 'm':
            if (memcmp(data, "mask", 4) == 0) {
                return CSSStyleValuePair::KeyKind::Mask;
            }
            break;
        }
        break;
    case 5:
        switch (data[0]) {
        case 'c':
            if (memcmp(data, "color", 5) == 0) {
                return CSSStyleValuePair::KeyKind::Color;
            }
            if (memcmp(data, "clear", 5) == 0) {
                return CSSStyleValuePair::KeyKind::Clear;
            }
            break;
        case 'f':
            if (memcmp(data, "float", 5) == 0) {
                return CSSStyleValuePair::KeyKind::Float;
            }
            break;
        case 'w':
            if (memcmp(data, "width", 5) == 0) {
                return CSSStyleValuePair::KeyKind::Width;
            }
            break;
        case 'r':
            if (memcmp(data, "right", 5) == 0) {
                return CSSStyleValuePair::KeyKind::Right;
            }
            break;
        case 'o':
            if (memcmp(data, "order", 5) == 0) {
                return CSSStyleValuePair::KeyKind::Order;
            }
            break;
        case 's':
            if (memcmp(data, "scale", 5) == 0) {
                return CSSStyleValuePair::KeyKind::Scale;
            }
            break;
        }
        break;
    case 6:
        switch (data[0]) {
        case 'b':
            switch (data[1]) {
            case 'o':
                if (memcmp(data, "bottom", 6) == 0) {
                    return CSSStyleValuePair::KeyKind::Bottom;
                }
                if (memcmp(data, "border", 6) == 0) {
                    return CSSStyleValuePair::KeyKind::Border;
                }
                break;
            }
            break;
        case 'f':
            if (memcmp(data, "filter", 6) == 0) {
                return CSSStyleValuePair::KeyKind::Filter;
            }
            break;
        case 'h':
            if (memcmp(data, "height", 6) == 0) {
                return CSSStyleValuePair::KeyKind::Height;
            }
            break;
        case 'm':
            if (memcmp(data, "margin", 6) == 0) {
                return CSSStyleValuePair::KeyKind::Margin;
            }
            break;
        case 'r':
            if (memcmp(data, "resize", 6) == 0) {
                return CSSStyleValuePair::KeyKind::Resize;
            }
            if (memcmp(data, "rotate", 6) == 0) {
                return CSSStyleValuePair::KeyKind::Rotate;
            }
            if (memcmp(data, "rowGap", 6) == 0) {
                return CSSStyleValuePair::KeyKind::RowGap;
            }
            break;
        case 's':
            if (memcmp(data, "stroke", 6) == 0) {
                return CSSStyleValuePair::KeyKind::Stroke;
            }
            break;
        case 'z':
            if (memcmp(data, "zIndex", 6) == 0) {
                return CSSStyleValuePair::KeyKind::ZIndex;
            }
            break;
        }
        break;
    case 7:
        switch (data[0]) {
        case 'c':
            if (memcmp(data, "content", 7) == 0) {
                return CSSStyleValuePair::KeyKind::Content;
            }
            if (memcmp(data, "columns", 7) == 0) {
                return CSSStyleValuePair::KeyKind::Columns;
            }
            break;
        case 'd':
            if (memcmp(data, "display", 7) == 0) {
                return CSSStyleValuePair::KeyKind::Display;
            }
            break;
        case 'h':
            if (memcmp(data, "hyphens", 7) == 0) {
                return CSSStyleValuePair::KeyKind::Hyphens;
            }
            break;
        case 'p':
            if (memcmp(data, "padding", 7) == 0) {
                return CSSStyleValuePair::KeyKind::Padding;
            }
            break;
        case 'o':
            if (memcmp(data, "opacity", 7) == 0) {
                return CSSStyleValuePair::KeyKind::Opacity;
            }
            if (memcmp(data, "outline", 7) == 0) {
                return CSSStyleValuePair::KeyKind::Outline;
            }
            break;
        case 'g':
            if (memcmp(data, "gridGap", 7) == 0) {
                return CSSStyleValuePair::KeyKind::Gap;
            }
            if (memcmp(data, "gridRow", 7) == 0) {
                return CSSStyleValuePair::KeyKind::GridRow;
            }
            break;
        }
        break;
    case 8:
        switch (data[0]) {
        case 'c':
            if (memcmp(data, "cssFloat", 8) == 0) {
                return CSSStyleValuePair::KeyKind::Float;
            }
            if (memcmp(data, "clipPath", 8) == 0) {
                return CSSStyleValuePair::KeyKind::ClipPath;
            }
            break;
        case 'f':
            if (memcmp(data, "fontSize", 8) == 0) {
                return CSSStyleValuePair::KeyKind::FontSize;
            }
            if (memcmp(data, "flexWrap", 8) == 0) {
                return CSSStyleValuePair::KeyKind::FlexWrap;
            }
            if (memcmp(data, "flexFlow", 8) == 0) {
                return CSSStyleValuePair::KeyKind::FlexFlow;
            }
            if (memcmp(data, "flexGrow", 8) == 0) {
                return CSSStyleValuePair::KeyKind::FlexGrow;
            }
            if (memcmp(data, "fillRule", 8) == 0) {
                return CSSStyleValuePair::KeyKind::FillRule;
            }
            break;
        case 'm':
            if (memcmp(data, "maxWidth", 8) == 0) {
                return CSSStyleValuePair::KeyKind::MaxWidth;
            }
            if (memcmp(data, "minWidth", 8) == 0) {
                return CSSStyleValuePair::KeyKind::MinWidth;
            }
            if (memcmp(data, "maskSize", 8) == 0) {
                return CSSStyleValuePair::KeyKind::MaskSize;
            }
            if (memcmp(data, "maskClip", 8) == 0) {
                return CSSStyleValuePair::KeyKind::MaskClip;
            }
            if (memcmp(data, "maskType", 8) == 0) {
                return CSSStyleValuePair::KeyKind::MaskType;
            }
            break;
        case 'p':
            if (memcmp(data, "position", 8) == 0) {
                return CSSStyleValuePair::KeyKind::Position;
            }
            break;
        case 'o':
            if (memcmp(data, "overflow", 8) == 0) {
                return CSSStyleValuePair::KeyKind::Overflow;
            }
            break;
        case 'w':
            if (memcmp(data, "wordWrap", 8) == 0) {
                return CSSStyleValuePair::KeyKind::OverflowWrap;
            }
            break;
        case 't':
            if (memcmp(data, "textWrap", 8) == 0) {
                return CSSStyleValuePair::KeyKind::TextWrap;
            }
            break;
        case 'g':
            if (memcmp(data, "gridArea", 8) == 0) {
                return CSSStyleValuePair::KeyKind::GridArea;
            }
            break;
        }
        break;
    case 9:
        switch (data[0]) {
        case 'a':
#if defined(STARFISH_ENABLE_ANIMATION)
            if (memcmp(data, "animation", 9) == 0) {
                return CSSStyleValuePair::KeyKind::Animation;
            }
#endif
            if (memcmp(data, "alignSelf", 9) == 0) {
                return CSSStyleValuePair::KeyKind::AlignSelf;
            }
            break;
        case 'b':
            if (memcmp(data, "blockSize", 9) == 0) {
                return CSSStyleValuePair::KeyKind::BlockSize;
            }
            if (memcmp(data, "borderTop", 9) == 0) {
                return CSSStyleValuePair::KeyKind::BorderTop;
            }
            if (memcmp(data, "boxSizing", 9) == 0) {
                return CSSStyleValuePair::KeyKind::BoxSizing;
            }
            if (memcmp(data, "boxShadow", 9) == 0) {
                return CSSStyleValuePair::KeyKind::BoxShadow;
            }
            break;
        case 'c':
            if (memcmp(data, "columnGap", 9) == 0) {
                return CSSStyleValuePair::KeyKind::ColumnGap;
            }
            if (memcmp(data, "container", 9) == 0) {
                return CSSStyleValuePair::KeyKind::Container;
            }
            break;
        case 't':
            if (memcmp(data, "transform", 9) == 0) {
                return CSSStyleValuePair::KeyKind::Transform;
            }
            if (memcmp(data, "translate", 9) == 0) {
                return CSSStyleValuePair::KeyKind::Translate;
            }
            if (memcmp(data, "textAlign", 9) == 0) {
                return CSSStyleValuePair::KeyKind::TextAlign;
            }
            break;
        case 'd':
            if (memcmp(data, "direction", 9) == 0) {
                return CSSStyleValuePair::KeyKind::Direction;
            }
            break;
        case 'f':
            if (memcmp(data, "fontStyle", 9) == 0) {
                return CSSStyleValuePair::KeyKind::FontStyle;
            }
            if (memcmp(data, "flexBasis", 9) == 0) {
                return CSSStyleValuePair::KeyKind::FlexBasis;
            }
            break;
        case 'l':
            if (memcmp(data, "listStyle", 9) == 0) {
                return CSSStyleValuePair::KeyKind::ListStyle;
            }
            if (memcmp(data, "lineBreak", 9) == 0) {
                return CSSStyleValuePair::KeyKind::LineBreak;
            }
            break;
        case 'm':
            if (memcmp(data, "marginTop", 9) == 0) {
                return CSSStyleValuePair::KeyKind::MarginTop;
            }
            if (memcmp(data, "maskImage", 9) == 0) {
                return CSSStyleValuePair::KeyKind::MaskImage;
            }
            if (memcmp(data, "maxHeight", 9) == 0) {
                return CSSStyleValuePair::KeyKind::MaxHeight;
            }
            if (memcmp(data, "minHeight", 9) == 0) {
                return CSSStyleValuePair::KeyKind::MinHeight;
            }
            break;
        case 'o':
            if (memcmp(data, "objectFit", 9) == 0) {
                return CSSStyleValuePair::KeyKind::ObjectFit;
            }
            if (memcmp(data, "overflowX", 9) == 0) {
                return CSSStyleValuePair::KeyKind::OverflowX;
            }
            if (memcmp(data, "overflowY", 9) == 0) {
                return CSSStyleValuePair::KeyKind::OverflowY;
            }
            break;
        case 's':
            if (memcmp(data, "stopColor", 9) == 0) {
                return CSSStyleValuePair::KeyKind::StopColor;
            }
            break;
        case 'w':
            if (memcmp(data, "wordBreak", 9) == 0) {
                return CSSStyleValuePair::KeyKind::WordBreak;
            }
            break;
        }
        break;
    case 10:
        switch (data[0]) {
        case 'a':
            if (memcmp(data, "alignItems", 10) == 0) {
                return CSSStyleValuePair::KeyKind::AlignItems;
            }
            if (memcmp(data, "appearance", 10) == 0) {
                return CSSStyleValuePair::KeyKind::Appearance;
            }
            break;
        case 'b':
            if (memcmp(data, "background", 10) == 0) {
                return CSSStyleValuePair::KeyKind::Background;
            }
            if (memcmp(data, "borderLeft", 10) == 0) {
                return CSSStyleValuePair::KeyKind::BorderLeft;
            }
            if (memcmp(data, "breakAfter", 10) == 0) {
                return CSSStyleValuePair::KeyKind::BreakAfter;
            }
            break;
        case 'i':
            if (memcmp(data, "insetBlock", 10) == 0) {
                return CSSStyleValuePair::KeyKind::InsetBlock;
            }
            if (memcmp(data, "inlineSize", 10) == 0) {
                return CSSStyleValuePair::KeyKind::InlineSize;
            }
            break;
        case 'c':
            if (memcmp(data, "caretColor", 10) == 0) {
                return CSSStyleValuePair::KeyKind::CaretColor;
            }
            if (memcmp(data, "columnSpan", 10) == 0) {
                return CSSStyleValuePair::KeyKind::ColumnSpan;
            }
            if (memcmp(data, "columnFill", 10) == 0) {
                return CSSStyleValuePair::KeyKind::ColumnFill;
            }
            if (memcmp(data, "columnRule", 10) == 0) {
                return CSSStyleValuePair::KeyKind::ColumnRule;
            }
            break;
        case 'e':
            if (memcmp(data, "emptyCells", 10) == 0) {
                return CSSStyleValuePair::KeyKind::EmptyCells;
            }
            break;
        case 'f':
            if (memcmp(data, "fontWeight", 10) == 0) {
                return CSSStyleValuePair::KeyKind::FontWeight;
            }
            if (memcmp(data, "fontFamily", 10) == 0) {
                return CSSStyleValuePair::KeyKind::FontFamily;
            }
            if (memcmp(data, "flexShrink", 10) == 0) {
                return CSSStyleValuePair::KeyKind::FlexShrink;
            }
            break;
        case 'g':
            if (memcmp(data, "gridRowEnd", 10) == 0) {
                return CSSStyleValuePair::KeyKind::GridRowEnd;
            }
            if (memcmp(data, "gridRowGap", 10) == 0) {
                return CSSStyleValuePair::KeyKind::RowGap;
            }
            if (memcmp(data, "gridColumn", 10) == 0) {
                return CSSStyleValuePair::KeyKind::GridColumn;
            }
            break;
        case 'l':
            if (memcmp(data, "lineHeight", 10) == 0) {
                return CSSStyleValuePair::KeyKind::LineHeight;
            }
            break;
        case 'm':
            if (memcmp(data, "marginLeft", 10) == 0) {
                return CSSStyleValuePair::KeyKind::MarginLeft;
            }
            if (memcmp(data, "maskRepeat", 10) == 0) {
                return CSSStyleValuePair::KeyKind::MaskRepeat;
            }
            break;
        case 'p':
            if (memcmp(data, "paddingTop", 10) == 0) {
                return CSSStyleValuePair::KeyKind::PaddingTop;
            }
            break;
        case 't':
            if (memcmp(data, "transition", 10) == 0) {
                return CSSStyleValuePair::KeyKind::Transition;
            }
            if (memcmp(data, "textIndent", 10) == 0) {
                return CSSStyleValuePair::KeyKind::TextIndent;
            }
            if (memcmp(data, "textShadow", 10) == 0) {
                return CSSStyleValuePair::KeyKind::TextShadow;
            }
            break;
        case 'u':
            if (memcmp(data, "userSelect", 10) == 0) {
                return CSSStyleValuePair::KeyKind::UserSelect;
            }
            break;
        case 'v':
            if (memcmp(data, "visibility", 10) == 0) {
                return CSSStyleValuePair::KeyKind::Visibility;
            }
            break;
        case 'w':
            if (memcmp(data, "willChange", 10) == 0) {
                return CSSStyleValuePair::KeyKind::WillChange;
            }
            if (memcmp(data, "whiteSpace", 10) == 0) {
                return CSSStyleValuePair::KeyKind::WhiteSpace;
            }
            if (memcmp(data, "webkitMask", 10) == 0) {
                return CSSStyleValuePair::KeyKind::Mask;
            }
#if defined(STARFISH_ENABLE_CSS_WEBKIT_FLEX_PREFIX)
            if (memcmp(data, "webkitFlex", 10) == 0) {
                return CSSStyleValuePair::KeyKind::Flex;
            }
#endif
            break;
        }
        break;
    case 11:
        switch (data[0]) {
        case 'i':
            if (memcmp(data, "insetInline", 11) == 0) {
                return CSSStyleValuePair::KeyKind::InsetInline;
            }
            break;
        case 'a':
            if (memcmp(data, "aspectRatio", 11) == 0) {
                return CSSStyleValuePair::KeyKind::AspectRatio;
            }
            break;
        case 'b':
            if (memcmp(data, "borderBlock", 11) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBlock;
            }
            if (memcmp(data, "borderImage", 11) == 0) {
                return CSSStyleValuePair::KeyKind::BorderImage;
            }
            if (memcmp(data, "borderStyle", 11) == 0) {
                return CSSStyleValuePair::KeyKind::BorderStyle;
            }
            if (memcmp(data, "borderWidth", 11) == 0) {
                return CSSStyleValuePair::KeyKind::BorderWidth;
            }
            if (memcmp(data, "borderColor", 11) == 0) {
                return CSSStyleValuePair::KeyKind::BorderColor;
            }
            if (memcmp(data, "borderRight", 11) == 0) {
                return CSSStyleValuePair::KeyKind::BorderRight;
            }
            if (memcmp(data, "breakBefore", 11) == 0) {
                return CSSStyleValuePair::KeyKind::BreakBefore;
            }
            if (memcmp(data, "breakInside", 11) == 0) {
                return CSSStyleValuePair::KeyKind::BreakInside;
            }
            break;
        case 'c':
            if (memcmp(data, "captionSide", 11) == 0) {
                return CSSStyleValuePair::KeyKind::CaptionSide;
            }
            if (memcmp(data, "colorScheme", 11) == 0) {
                return CSSStyleValuePair::KeyKind::ColorScheme;
            }
            if (memcmp(data, "columnCount", 11) == 0) {
                return CSSStyleValuePair::KeyKind::ColumnCount;
            }
            if (memcmp(data, "columnWidth", 11) == 0) {
                return CSSStyleValuePair::KeyKind::ColumnWidth;
            }
            break;
        case 'p':
            if (memcmp(data, "paddingLeft", 11) == 0) {
                return CSSStyleValuePair::KeyKind::PaddingLeft;
            }
            break;
        case 'm':
            if (memcmp(data, "marginRight", 11) == 0) {
                return CSSStyleValuePair::KeyKind::MarginRight;
            }
            if (memcmp(data, "marginBlock", 11) == 0) {
                return CSSStyleValuePair::KeyKind::MarginBlock;
            }
            break;
        case 't':
            if (memcmp(data, "tableLayout", 11) == 0) {
                return CSSStyleValuePair::KeyKind::TableLayout;
            }
            if (memcmp(data, "textJustify", 11) == 0) {
                return CSSStyleValuePair::KeyKind::TextJustify;
            }
            break;
        case 'u':
            if (memcmp(data, "unicodeBidi", 11) == 0) {
                return CSSStyleValuePair::KeyKind::UnicodeBidi;
            }
            break;
        case 'f':
            if (memcmp(data, "fillOpacity", 11) == 0) {
                return CSSStyleValuePair::KeyKind::FillOpacity;
            }
            if (memcmp(data, "fontKerning", 11) == 0) {
                return CSSStyleValuePair::KeyKind::FontKerning;
            }
            break;
        case 's':
            if (memcmp(data, "strokeWidth", 11) == 0) {
                return CSSStyleValuePair::KeyKind::StrokeWidth;
            }
            if (memcmp(data, "stopOpacity", 11) == 0) {
                return CSSStyleValuePair::KeyKind::StopOpacity;
            }
            break;
        case 'w':
            if (memcmp(data, "wordSpacing", 11) == 0) {
                return CSSStyleValuePair::KeyKind::WordSpacing;
            }
            break;
        case 'j':
            if (memcmp(data, "justifySelf", 11) == 0) {
                return CSSStyleValuePair::KeyKind::JustifySelf;
            }
            break;
#if defined(STARFISH_ENABLE_CSS_WEBKIT_FLEX_PREFIX)
        case '-':
            if (memcmp(data, "webkitOrder", 11) == 0) {
                return CSSStyleValuePair::KeyKind::Order;
            }
            break;
#endif
        }
        break;
    case 12:
        switch (data[0]) {
        case 'j':
            if (memcmp(data, "justifyItems", 12) == 0) {
                return CSSStyleValuePair::KeyKind::JustifyItems;
            }
            break;
        case 'a':
            if (memcmp(data, "alignContent", 12) == 0) {
                return CSSStyleValuePair::KeyKind::AlignContent;
            }
            break;
        case 'p':
            if (memcmp(data, "paddingRight", 12) == 0) {
                return CSSStyleValuePair::KeyKind::PaddingRight;
            }
            break;
        case 'm':
            if (memcmp(data, "marginBottom", 12) == 0) {
                return CSSStyleValuePair::KeyKind::MarginBottom;
            }
            if (memcmp(data, "marginInline", 12) == 0) {
                return CSSStyleValuePair::KeyKind::MarginInline;
            }
            if (memcmp(data, "maskPosition", 12) == 0) {
                return CSSStyleValuePair::KeyKind::MaskPosition;
            }
            if (memcmp(data, "maxBlockSize", 12) == 0) {
                return CSSStyleValuePair::KeyKind::MaxBlockSize;
            }
            if (memcmp(data, "minBlockSize", 12) == 0) {
                return CSSStyleValuePair::KeyKind::MinBlockSize;
            }
            if (memcmp(data, "mixBlendMode", 12) == 0) {
                return CSSStyleValuePair::KeyKind::MixBlendMode;
            }
            break;
        case 'b':
            if (memcmp(data, "borderInline", 12) == 0) {
                return CSSStyleValuePair::KeyKind::BorderInline;
            }
            if (memcmp(data, "borderBottom", 12) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBottom;
            }
            if (memcmp(data, "borderRadius", 12) == 0) {
                return CSSStyleValuePair::KeyKind::BorderRadius;
            }
            break;
        case 'c':
            if (memcmp(data, "counterReset", 12) == 0) {
                return CSSStyleValuePair::KeyKind::CounterReset;
            }
            break;
        case 'o':
            if (memcmp(data, "outlineColor", 12) == 0) {
                return CSSStyleValuePair::KeyKind::OutlineColor;
            }
            if (memcmp(data, "outlineWidth", 12) == 0) {
                return CSSStyleValuePair::KeyKind::OutlineWidth;
            }
            if (memcmp(data, "outlineStyle", 12) == 0) {
                return CSSStyleValuePair::KeyKind::OutlineStyle;
            }
            if (memcmp(data, "overflowWrap", 12) == 0) {
                return CSSStyleValuePair::KeyKind::OverflowWrap;
            }
            break;
        case 't':
            if (memcmp(data, "textOverflow", 12) == 0) {
                return CSSStyleValuePair::KeyKind::TextOverflow;
            }
            if (memcmp(data, "textWrapMode", 12) == 0) {
                return CSSStyleValuePair::KeyKind::TextWrapMode;
            }
            break;
        case 'g':
            if (memcmp(data, "gridRowStart", 12) == 0) {
                return CSSStyleValuePair::KeyKind::GridRowStart;
            }
            if (memcmp(data, "gridTemplate", 12) == 0) {
                return CSSStyleValuePair::KeyKind::GridTemplate;
            }
            if (memcmp(data, "gridAutoFlow", 12) == 0) {
                return CSSStyleValuePair::KeyKind::GridAutoFlow;
            }
            if (memcmp(data, "gridAutoRows", 12) == 0) {
                return CSSStyleValuePair::KeyKind::GridAutoRows;
            }
            break;
        }
        break;
    case 13:
        switch (data[0]) {
        case 'i':
            if (memcmp(data, "insetBlockEnd", 13) == 0) {
                return CSSStyleValuePair::KeyKind::InsetBlockEnd;
            }
            break;
        case 'c':
            if (memcmp(data, "containerType", 13) == 0) {
                return CSSStyleValuePair::KeyKind::ContainerType;
            }
            if (memcmp(data, "containerName", 13) == 0) {
                return CSSStyleValuePair::KeyKind::ContainerName;
            }
            break;
        case 'a':
#if defined(STARFISH_ENABLE_ANIMATION)
            if (memcmp(data, "animationName", 13) == 0) {
                return CSSStyleValuePair::KeyKind::AnimationName;
            }
#endif
            break;
        case 'b':
            if (memcmp(data, "borderSpacing", 13) == 0) {
                return CSSStyleValuePair::KeyKind::BorderSpacing;
            }
            break;
        case 'f':
            if (memcmp(data, "flexDirection", 13) == 0) {
                return CSSStyleValuePair::KeyKind::FlexDirection;
            }
            break;
        case 'v':
            if (memcmp(data, "verticalAlign", 13) == 0) {
                return CSSStyleValuePair::KeyKind::VerticalAlign;
            }
            break;
        case 'p':
            if (memcmp(data, "paddingBottom", 13) == 0) {
                return CSSStyleValuePair::KeyKind::PaddingBottom;
            }
            if (memcmp(data, "pointerEvents", 13) == 0) {
                return CSSStyleValuePair::KeyKind::PointerEvents;
            }
            break;
        case 'o':
            if (memcmp(data, "outlineOffset", 13) == 0) {
                return CSSStyleValuePair::KeyKind::OutlineOffset;
            }
            break;
        case 't':
            if (memcmp(data, "textTransform", 13) == 0) {
                return CSSStyleValuePair::KeyKind::TextTransform;
            }
            if (memcmp(data, "textWrapStyle", 13) == 0) {
                return CSSStyleValuePair::KeyKind::TextWrapStyle;
            }
            if (memcmp(data, "textAlignLast", 13) == 0) {
                return CSSStyleValuePair::KeyKind::TextAlignLast;
            }
            break;
        case 'l':
            if (memcmp(data, "listStyleType", 13) == 0) {
                return CSSStyleValuePair::KeyKind::ListStyleType;
            }
            if (memcmp(data, "letterSpacing", 13) == 0) {
                return CSSStyleValuePair::KeyKind::LetterSpacing;
            }
            break;
        case 'g':
            if (memcmp(data, "gridColumnEnd", 13) == 0) {
                return CSSStyleValuePair::KeyKind::GridColumnEnd;
            }
            if (memcmp(data, "gridColumnGap", 13) == 0) {
                return CSSStyleValuePair::KeyKind::ColumnGap;
            }
            break;
        case 's':
            if (memcmp(data, "strokeLinecap", 13) == 0) {
                return CSSStyleValuePair::KeyKind::StrokeLineCap;
            }
            if (memcmp(data, "strokeOpacity", 13) == 0) {
                return CSSStyleValuePair::KeyKind::StrokeOpacity;
            }
            break;
        case 'm':
            if (memcmp(data, "maskComposite", 13) == 0) {
                return CSSStyleValuePair::KeyKind::MaskComposite;
            }
            if (memcmp(data, "maxInlineSize", 13) == 0) {
                return CSSStyleValuePair::KeyKind::MaxInlineSize;
            }
            if (memcmp(data, "minInlineSize", 13) == 0) {
                return CSSStyleValuePair::KeyKind::MinInlineSize;
            }
            break;
        }
        break;
    case 14:
        switch (data[0]) {
        case 'a':
#if defined(STARFISH_ENABLE_ANIMATION)
            if (memcmp(data, "animationDelay", 14) == 0) {
                return CSSStyleValuePair::KeyKind::AnimationDelay;
            }
#endif
            break;
        case 'j':
            if (memcmp(data, "justifyContent", 14) == 0) {
                return CSSStyleValuePair::KeyKind::JustifyContent;
            }
            break;
        case 'l':
            if (memcmp(data, "listStyleImage", 14) == 0) {
                return CSSStyleValuePair::KeyKind::ListStyleImage;
            }
            break;
        case 'm':
            if (memcmp(data, "marginBlockEnd", 14) == 0) {
                return CSSStyleValuePair::KeyKind::MarginBlockEnd;
            }
            break;
        case 't':
            if (memcmp(data, "textDecoration", 14) == 0) {
                return CSSStyleValuePair::KeyKind::TextDecoration;
            }
            break;
        case 'b':
            if (memcmp(data, "backgroundSize", 14) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundSize;
            }
            if (memcmp(data, "backgroundClip", 14) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundClip;
            }
            if (memcmp(data, "borderTopColor", 14) == 0) {
                return CSSStyleValuePair::KeyKind::BorderTopColor;
            }
            if (memcmp(data, "borderTopStyle", 14) == 0) {
                return CSSStyleValuePair::KeyKind::BorderTopStyle;
            }
            if (memcmp(data, "borderTopWidth", 14) == 0) {
                return CSSStyleValuePair::KeyKind::BorderTopWidth;
            }
            if (memcmp(data, "borderCollapse", 14) == 0) {
                return CSSStyleValuePair::KeyKind::BorderCollapse;
            }
            if (memcmp(data, "borderBlockEnd", 14) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBlockEnd;
            }
            break;
        case 'o':
            if (memcmp(data, "objectPosition", 14) == 0) {
                return CSSStyleValuePair::KeyKind::ObjectPosition;
            }
            break;
        case 'i':
            if (memcmp(data, "insetInlineEnd", 14) == 0) {
                return CSSStyleValuePair::KeyKind::InsetInlineEnd;
            }
            if (memcmp(data, "imageRendering", 14) == 0) {
                return CSSStyleValuePair::KeyKind::ImageRendering;
            }
            break;
        case 's':
            if (memcmp(data, "strokeLinejoin", 14) == 0) {
                return CSSStyleValuePair::KeyKind::StrokeLineJoin;
            }
            break;
#if defined(STARFISH_ENABLE_CSS_WEBKIT_FLEX_PREFIX)
        case 'w':
            if (memcmp(data, "webkitMaskSize", 14) == 0) {
                return CSSStyleValuePair::KeyKind::MaskSize;
            }
            if (memcmp(data, "webkitMaskClip", 14) == 0) {
                return CSSStyleValuePair::KeyKind::MaskClip;
            }
            if (memcmp(data, "webkitFlexFlow", 14) == 0) {
                return CSSStyleValuePair::KeyKind::FlexFlow;
            }
            if (memcmp(data, "webkitFlexGrow", 14) == 0) {
                return CSSStyleValuePair::KeyKind::FlexGrow;
            }
            if (memcmp(data, "webkitFlexWrap", 14) == 0) {
                return CSSStyleValuePair::KeyKind::FlexWrap;
            }
            break;
#endif
        case 'p':
            if (memcmp(data, "pageBreakAfter", 14) == 0) {
                return CSSStyleValuePair::KeyKind::PageBreakAfter;
            }
            break;
        }
        break;
    case 15:
        switch (data[0]) {
        case 'i':
            if (memcmp(data, "insetBlockStart", 15) == 0) {
                return CSSStyleValuePair::KeyKind::InsetBlockStart;
            }
            break;
        case 't':
            if (memcmp(data, "transformOrigin", 15) == 0) {
                return CSSStyleValuePair::KeyKind::TransformOrigin;
            }
            if (memcmp(data, "transitionDelay", 15) == 0) {
                return CSSStyleValuePair::KeyKind::TransitionDelay;
            }
            break;
        case 'b':
            if (memcmp(data, "backgroundColor", 15) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundColor;
            }
            if (memcmp(data, "backgroundImage", 15) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundImage;
            }
            if (memcmp(data, "borderLeftColor", 15) == 0) {
                return CSSStyleValuePair::KeyKind::BorderLeftColor;
            }
            if (memcmp(data, "borderLeftStyle", 15) == 0) {
                return CSSStyleValuePair::KeyKind::BorderLeftStyle;
            }
            if (memcmp(data, "borderLeftWidth", 15) == 0) {
                return CSSStyleValuePair::KeyKind::BorderLeftWidth;
            }
            if (memcmp(data, "borderInlineEnd", 15) == 0) {
                return CSSStyleValuePair::KeyKind::BorderInlineEnd;
            }
            break;
        case 'g':
            if (memcmp(data, "gridColumnStart", 15) == 0) {
                return CSSStyleValuePair::KeyKind::GridColumnStart;
            }
            if (memcmp(data, "gridAutoColumns", 15) == 0) {
                return CSSStyleValuePair::KeyKind::GridAutoColumns;
            }
            break;
        case 'm':
            if (memcmp(data, "marginInlineEnd", 15) == 0) {
                return CSSStyleValuePair::KeyKind::MarginInlineEnd;
            }
            break;
        case 'p':
            if (memcmp(data, "paddingBlockEnd", 15) == 0) {
                return CSSStyleValuePair::KeyKind::PaddingBlockEnd;
            }
            if (memcmp(data, "pageBreakBefore", 15) == 0) {
                return CSSStyleValuePair::KeyKind::PageBreakBefore;
            }
            if (memcmp(data, "pageBreakInside", 15) == 0) {
                return CSSStyleValuePair::KeyKind::PageBreakInside;
            }
            break;
        case 's':
            if (memcmp(data, "strokeDasharray", 15) == 0) {
                return CSSStyleValuePair::KeyKind::StrokeDasharray;
            }
            break;
        case 'w':
            if (memcmp(data, "webkitMaskImage", 15) == 0) {
                return CSSStyleValuePair::KeyKind::MaskImage;
            }
#if defined(STARFISH_ENABLE_CSS_WEBKIT_BOX_PREFIX)
            if (memcmp(data, "webkitBoxOrient", 15) == 0) {
                return CSSStyleValuePair::KeyKind::BoxOrient;
            }
#endif
#if defined(STARFISH_ENABLE_CSS_WEBKIT_FLEX_PREFIX)
            if (memcmp(data, "webkitFlexBasis", 15) == 0) {
                return CSSStyleValuePair::KeyKind::FlexBasis;
            }
            if (memcmp(data, "webkitAlignSelf", 15) == 0) {
                return CSSStyleValuePair::KeyKind::AlignSelf;
            }
#endif
#if defined(STARFISH_ENABLE_CSS_WEBKIT_TRANSFORM_PREFIX)
            if (memcmp(data, "webkitTransform", 15) == 0) {
                return CSSStyleValuePair::KeyKind::Transform;
            }
#endif
            break;
        case 'c':
            if (memcmp(data, "columnRuleColor", 15) == 0) {
                return CSSStyleValuePair::KeyKind::ColumnRuleColor;
            }
            if (memcmp(data, "columnRuleStyle", 15) == 0) {
                return CSSStyleValuePair::KeyKind::ColumnRuleStyle;
            }
            if (memcmp(data, "columnRuleWidth", 15) == 0) {
                return CSSStyleValuePair::KeyKind::ColumnRuleWidth;
            }
            break;
        }
        break;
    case 16:
        switch (data[0]) {
        case 'i':
            if (memcmp(data, "insetInlineStart", 16) == 0) {
                return CSSStyleValuePair::KeyKind::InsetInlineStart;
            }
            break;
        case 'b':
            if (memcmp(data, "borderBlockColor", 16) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBlockColor;
            }
            if (memcmp(data, "borderBlockStyle", 16) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBlockStyle;
            }
            if (memcmp(data, "borderBlockWidth", 16) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBlockWidth;
            }
            if (memcmp(data, "backgroundRepeat", 16) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundRepeat;
            }
            if (memcmp(data, "backgroundOrigin", 16) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundOrigin;
            }
            if (memcmp(data, "borderImageSlice", 16) == 0) {
                return CSSStyleValuePair::KeyKind::BorderImageSlice;
            }
            if (memcmp(data, "borderImageWidth", 16) == 0) {
                return CSSStyleValuePair::KeyKind::BorderImageWidth;
            }
            if (memcmp(data, "borderRightStyle", 16) == 0) {
                return CSSStyleValuePair::KeyKind::BorderRightStyle;
            }
            if (memcmp(data, "borderRightWidth", 16) == 0) {
                return CSSStyleValuePair::KeyKind::BorderRightWidth;
            }
            if (memcmp(data, "borderRightColor", 16) == 0) {
                return CSSStyleValuePair::KeyKind::BorderRightColor;
            }
            if (memcmp(data, "borderBlockStart", 16) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBlockStart;
            }
            break;
        case 'c':
            if (memcmp(data, "counterIncrement", 16) == 0) {
                return CSSStyleValuePair::KeyKind::CounterIncrement;
            }
            break;
        case 'g':
            if (memcmp(data, "gridTemplateRows", 16) == 0) {
                return CSSStyleValuePair::KeyKind::GridTemplateRows;
            }
            break;
        case 'm':
            if (memcmp(data, "marginBlockStart", 16) == 0) {
                return CSSStyleValuePair::KeyKind::MarginBlockStart;
            }
            break;
        case 's':
            if (memcmp(data, "strokeMiterlimit", 16) == 0) {
                return CSSStyleValuePair::KeyKind::StrokeMiterLimit;
            }
            if (memcmp(data, "strokeDashoffset", 16) == 0) {
                return CSSStyleValuePair::KeyKind::StrokeDashoffset;
            }
            break;

        case 'w':
            if (memcmp(data, "webkitMaskRepeat", 16) == 0) {
                return CSSStyleValuePair::KeyKind::MaskRepeat;
            }
#if defined(STARFISH_ENABLE_CSS_WEBKIT_FLEX_PREFIX)
            if (memcmp(data, "webkitFlexShrink", 16) == 0) {
                return CSSStyleValuePair::KeyKind::FlexShrink;
            }
            if (memcmp(data, "webkitAlignItems", 16) == 0) {
                return CSSStyleValuePair::KeyKind::AlignItems;
            }
#endif
#if defined(STARFISH_ENABLE_CSS_WEBKIT_TRANSITION_PREFIX)
            if (memcmp(data, "webkitTransition", 16) == 0) {
                return CSSStyleValuePair::KeyKind::Transition;
            }
#endif
            break;
        }
        break;
    case 17:
        switch (data[0]) {
        case 'c':
            if (memcmp(data, "contentVisibility", 17) == 0) {
                return CSSStyleValuePair::KeyKind::ContentVisibility;
            }
            break;
        case 'a':
#if defined(STARFISH_ENABLE_ANIMATION)
            if (memcmp(data, "animationDuration", 17) == 0) {
                return CSSStyleValuePair::KeyKind::AnimationDuration;
            }
            if (memcmp(data, "animationFillMode", 17) == 0) {
                return CSSStyleValuePair::KeyKind::AnimationFillMode;
            }
#endif
            break;
        case 'b':
            if (memcmp(data, "borderInlineColor", 17) == 0) {
                return CSSStyleValuePair::KeyKind::BorderInlineColor;
            }
            if (memcmp(data, "borderInlineStyle", 17) == 0) {
                return CSSStyleValuePair::KeyKind::BorderInlineStyle;
            }
            if (memcmp(data, "borderInlineWidth", 17) == 0) {
                return CSSStyleValuePair::KeyKind::BorderInlineWidth;
            }
            if (memcmp(data, "backgroundRepeatX", 17) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundRepeatX;
            }
            if (memcmp(data, "backgroundRepeatY", 17) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundRepeatY;
            }
            if (memcmp(data, "borderImageOutset", 17) == 0) {
                return CSSStyleValuePair::KeyKind::BorderImageOutset;
            }
            if (memcmp(data, "borderImageRepeat", 17) == 0) {
                return CSSStyleValuePair::KeyKind::BorderImageRepeat;
            }
            if (memcmp(data, "borderImageSource", 17) == 0) {
                return CSSStyleValuePair::KeyKind::BorderImageSource;
            }
            if (memcmp(data, "borderBottomStyle", 17) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBottomStyle;
            }
            if (memcmp(data, "borderBottomWidth", 17) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBottomWidth;
            }
            if (memcmp(data, "borderBottomColor", 17) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBottomColor;
            }
            if (memcmp(data, "borderInlineStart", 17) == 0) {
                return CSSStyleValuePair::KeyKind::BorderInlineStart;
            }
            break;
        case 'm':
            if (memcmp(data, "marginInlineStart", 17) == 0) {
                return CSSStyleValuePair::KeyKind::MarginInlineStart;
            }
            break;
        case 'p':
            if (memcmp(data, "paddingBlockStart", 17) == 0) {
                return CSSStyleValuePair::KeyKind::PaddingBlockStart;
            }
            break;
        case 'l':
            if (memcmp(data, "listStylePosition", 17) == 0) {
                return CSSStyleValuePair::KeyKind::ListStylePosition;
            }
            break;
        case 'g':
            if (memcmp(data, "gridTemplateAreas", 17) == 0) {
                return CSSStyleValuePair::KeyKind::GridTemplateAreas;
            }
            break;
        case 's':
            if (memcmp(data, "scrollMarkerGroup", 17) == 0) {
                return CSSStyleValuePair::KeyKind::ScrollMarkerGroup;
            }
            break;
        }
        break;
    case 18:
        switch (data[0]) {
        case 'a':
#if defined(STARFISH_ENABLE_ANIMATION)
            if (memcmp(data, "animationDirection", 18) == 0) {
                return CSSStyleValuePair::KeyKind::AnimationDirection;
            }
            if (memcmp(data, "animationPlayState", 18) == 0) {
                return CSSStyleValuePair::KeyKind::AnimationPlayState;
            }
#endif
            break;
        case 'b':
            if (memcmp(data, "backgroundPosition", 18) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundPosition;
            }
            if (memcmp(data, "boxDecorationBreak", 18) == 0) {
                return CSSStyleValuePair::KeyKind::BoxDecorationBreak;
            }
            break;
        case 'o':
            if (memcmp(data, "overflowClipMargin", 18) == 0) {
                return CSSStyleValuePair::KeyKind::OverflowClipMargin;
            }
            break;
        case 't':
            if (memcmp(data, "transitionProperty", 18) == 0) {
                return CSSStyleValuePair::KeyKind::TransitionProperty;
            }
            if (memcmp(data, "transitionDuration", 18) == 0) {
                return CSSStyleValuePair::KeyKind::TransitionDuration;
            }
            if (memcmp(data, "textDecorationLine", 18) == 0) {
                return CSSStyleValuePair::KeyKind::TextDecorationLine;
            }
            break;
        case 'w':
            if (memcmp(data, "whiteSpaceCollapse", 18) == 0) {
                return CSSStyleValuePair::KeyKind::WhiteSpaceCollapse;
            }
#if defined(STARFISH_ENABLE_CSS_WEBKIT_FLEX_PREFIX)
            if (memcmp(data, "webkitMaskPosition", 18) == 0) {
                return CSSStyleValuePair::KeyKind::MaskPosition;
            }
            if (memcmp(data, "webkitAlignContent", 18) == 0) {
                return CSSStyleValuePair::KeyKind::AlignContent;
            }
#endif
            break;
        }
        break;
    case 19:
        switch (data[0]) {
        case 'w':
            if (memcmp(data, "webkitTextFillColor", 19) == 0) {
                return CSSStyleValuePair::KeyKind::Color;
            }
#if defined(STARFISH_ENABLE_CSS_WEBKIT_FLEX_PREFIX)
            if (memcmp(data, "webkitFlexDirection", 19) == 0) {
                return CSSStyleValuePair::KeyKind::FlexDirection;
            }
#endif
            break;
        case 'b':
            if (memcmp(data, "backgroundPositionX", 19) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundPositionX;
            }
            if (memcmp(data, "backgroundPositionY", 19) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundPositionY;
            }
            if (memcmp(data, "borderTopLeftRadius", 19) == 0) {
                return CSSStyleValuePair::KeyKind::BorderTopLeftRadius;
            }
            if (memcmp(data, "borderBlockEndColor", 19) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBlockEndColor;
            }
            if (memcmp(data, "borderBlockEndStyle", 19) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBlockEndStyle;
            }
            if (memcmp(data, "borderBlockEndWidth", 19) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBlockEndWidth;
            }
            break;
        case 't':
            if (memcmp(data, "textDecorationColor", 19) == 0) {
                return CSSStyleValuePair::KeyKind::TextDecorationColor;
            }
            if (memcmp(data, "textDecorationStyle", 19) == 0) {
                return CSSStyleValuePair::KeyKind::TextDecorationStyle;
            }
            break;
        case 'g':
            if (memcmp(data, "gridTemplateColumns", 19) == 0) {
                return CSSStyleValuePair::KeyKind::GridTemplateColumns;
            }
            break;
        }
        break;
    case 20:
        switch (data[0]) {
        case 'w':
            if (memcmp(data, "webkitBackgroundClip", 20) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundClip;
            }
            break;
        case 'b':
            if (memcmp(data, "borderTopRightRadius", 20) == 0) {
                return CSSStyleValuePair::KeyKind::BorderTopRightRadius;
            }
            if (memcmp(data, "backgroundAttachment", 20) == 0) {
                return CSSStyleValuePair::KeyKind::BackgroundAttachment;
            }
            if (memcmp(data, "borderInlineEndColor", 20) == 0) {
                return CSSStyleValuePair::KeyKind::BorderInlineEndColor;
            }
            if (memcmp(data, "borderInlineEndStyle", 20) == 0) {
                return CSSStyleValuePair::KeyKind::BorderInlineEndStyle;
            }
            if (memcmp(data, "borderInlineEndWidth", 20) == 0) {
                return CSSStyleValuePair::KeyKind::BorderInlineEndWidth;
            }
            break;
#if defined(STARFISH_ENABLE_CSS_WEBKIT_FLEX_PREFIX)
        case '-':
            if (memcmp(data, "webkitJustifyContent", 20) == 0) {
                return CSSStyleValuePair::KeyKind::JustifyContent;
            }
            break;
#endif
        }
        break;
    case 21:
        switch (data[0]) {
        case 'b':
            if (memcmp(data, "borderBlockStartColor", 21) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBlockStartColor;
            }
            if (memcmp(data, "borderBlockStartStyle", 21) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBlockStartStyle;
            }
            if (memcmp(data, "borderBlockStartWidth", 21) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBlockStartWidth;
            }
            break;
        case 't':
            if (memcmp(data, "textUnderlinePosition", 21) == 0) {
                return CSSStyleValuePair::KeyKind::TextUnderlinePosition;
            }
            break;
#if defined(STARFISH_ENABLE_CSS_WEBKIT_TRANSFORM_PREFIX)
        case 'w':
            if (memcmp(data, "webkitTransformOrigin", 21) == 0) {
                return CSSStyleValuePair::KeyKind::TransformOrigin;
            }
            break;
#endif
        }
        break;
    case 22:
        switch (data[0]) {
        case 'b':
            if (memcmp(data, "borderBottomLeftRadius", 22) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBottomLeftRadius;
            }
            if (memcmp(data, "borderInlineStartColor", 22) == 0) {
                return CSSStyleValuePair::KeyKind::BorderInlineStartColor;
            }
            if (memcmp(data, "borderInlineStartWidth", 22) == 0) {
                return CSSStyleValuePair::KeyKind::BorderInlineStartWidth;
            }
            if (memcmp(data, "borderInlineStartStyle", 22) == 0) {
                return CSSStyleValuePair::KeyKind::BorderInlineStartStyle;
            }
            break;
        }
        break;
    case 23:
        switch (data[0]) {
        case 'a':
#if defined(STARFISH_ENABLE_ANIMATION)
            if (memcmp(data, "animationIterationCount", 23) == 0) {
                return CSSStyleValuePair::KeyKind::AnimationIterationCount;
            }
            if (memcmp(data, "animationTimingFunction", 23) == 0) {
                return CSSStyleValuePair::KeyKind::AnimationTimingFunction;
            }
#endif
            break;
        case 'b':
            if (memcmp(data, "borderBottomRightRadius", 23) == 0) {
                return CSSStyleValuePair::KeyKind::BorderBottomRightRadius;
            }
            break;
        }
        break;
    case 24:
        switch (data[0]) {
        case 't':
            if (memcmp(data, "transitionTimingFunction", 24) == 0) {
                return CSSStyleValuePair::KeyKind::TransitionTimingFunction;
            }
            break;
        }
        break;
    }

    return CSSStyleValuePair::KeyKind::Unknown;
}

UnitType CSSStyleLookupTrie::lookupUnitType(const char* data, unsigned length)
{
    switch (length) {
    case 1:
        switch (data[0]) {
        case 'q':
        case 'Q':
            return UnitType::QuarterMillimeters;
        case 's':
            if (memcmp(data, "s", 1) == 0) {
                return UnitType::Seconds;
            }
        }
        break;
    case 2:
        switch (data[0]) {
        case 'c':
            if (memcmp(data, "ch", 2) == 0) {
                return UnitType::Chs;
            }
            if (memcmp(data, "cm", 2) == 0) {
                return UnitType::Centimeters;
            }
            break;
        case 'e':
            if (memcmp(data, "em", 2) == 0) {
                return UnitType::Ems;
            }
            if (memcmp(data, "ex", 2) == 0) {
                return UnitType::Exs;
            }
            break;
        case 'f':
            if (memcmp(data, "fr", 2) == 0) {
                return UnitType::Fraction;
            }
            break;
        case 'h':
            if (memcmp(data, "hz", 2) == 0) {
                return UnitType::Hertz;
            }
            break;
        case 'i':
            if (memcmp(data, "in", 2) == 0) {
                return UnitType::Inches;
            }
            break;
        case 'm':
            if (memcmp(data, "mm", 2) == 0) {
                return UnitType::Millimeters;
            }
            if (memcmp(data, "ms", 2) == 0) {
                return UnitType::Milliseconds;
            }
            break;
        case 'p':
            if (memcmp(data, "pc", 2) == 0) {
                return UnitType::Picas;
            }
            if (memcmp(data, "pt", 2) == 0) {
                return UnitType::Points;
            }
            if (memcmp(data, "px", 2) == 0) {
                return UnitType::Pixels;
            }
            break;
        case 'v':
            if (memcmp(data, "vh", 2) == 0) {
                return UnitType::ViewportHeight;
            }
            if (memcmp(data, "vw", 2) == 0) {
                return UnitType::ViewportWidth;
            }
            break;
        }
        break;
    case 3:
        switch (data[0]) {
        case 'd':
            if (memcmp(data, "deg", 3) == 0) {
                return UnitType::Degrees;
            }
            if (memcmp(data, "dpi", 3) == 0) {
                return UnitType::DotsPerInch;
            }
            if (memcmp(data, "dvh", 3) == 0) {
                return UnitType::DynamicViewportHeight;
            }
            break;
        case 'k':
            if (memcmp(data, "khz", 3) == 0) {
                return UnitType::Kilohertz;
            }
            break;
        case 'r':
            if (memcmp(data, "rad", 3) == 0) {
                return UnitType::Radians;
            }
            if (memcmp(data, "rem", 3) == 0) {
                return UnitType::Rems;
            }
            break;
        }
        break;
    case 4:
        switch (data[0]) {
        case 'd':
            if (memcmp(data, "dpcm", 4) == 0) {
                return UnitType::DotsPerCentimeter;
            }
            if (memcmp(data, "dppx", 4) == 0) {
                return UnitType::DotsPerPixel;
            }
            break;
        case 'g':
            if (memcmp(data, "grad", 4) == 0) {
                return UnitType::Gradians;
            }
            break;
        case 't':
            if (memcmp(data, "turn", 4) == 0) {
                return UnitType::Turns;
            }
            break;
        case 'v':
            if (memcmp(data, "vmax", 4) == 0) {
                return UnitType::ViewportMax;
            }
            if (memcmp(data, "vmin", 4) == 0) {
                return UnitType::ViewportMin;
            }
            break;
        }
        break;
    }
    return UnitType::UnknownType;
}
} // namespace Starfish
