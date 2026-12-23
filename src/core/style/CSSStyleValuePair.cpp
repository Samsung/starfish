/*
 * Copyright (c) 2016-present Samsung Electronics Co., Ltd
 * Copyright (C) 1999-2003 Lars Knoll (knoll@kde.org)
 *               1999 Waldo Bastian (bastian@kde.org)
 *               2001 Andreas Schlapbach (schlpbch@iam.unibe.ch)
 *               2001-2003 Dirk Mueller (mueller@kde.org)
 * Copyright (C) 2002, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
 * reserved.
 * Copyright (C) 2008 David Smith (catfish.man@gmail.com)
 * Copyright (C) 2010 Google Inc. All rights reserved.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Library General Public License for more details.
 *
 * You should have received a copy of the GNU Library General Public License
 * along with this library; see the file COPYING.LIB.  If not, write to
 * the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301, USA.
 */

#include <SkMatrix.h>
#include <bitset>

#include "StarfishConfig.h"

#include "core/style/Style.h"
#include "core/style/StyleUtil.h"

#include "Starfish.h"
#include "core/animation/AnimationTask.h"
#include "core/animation/AnimationExecutor.h"
#include "core/animation/CubicBezier.h"
#include "core/animation/Steps.h"
#include "core/dom/Document.h"
#include "core/dom/Element.h"
#include "core/style/FontFaceSet.h"
#include "core/dom/HTMLDocument.h"
#include "core/dom/HTMLElement.h"
#include "core/dom/HTMLHtmlElement.h"
#include "core/dom/HTMLIFrameElement.h"
#include "core/dom/HTMLLinkElement.h"
#include "core/dom/HTMLStyleElement.h"
#include "core/dom/HTMLInputElement.h"
#include "core/dom/HTMLOptionElement.h"
#include "core/dom/HTMLSlotElement.h"
#include "core/dom/Text.h"
#include "core/dom/Traverse.h"
#include "core/dom/ShadowRoot.h"
#include "core/dom/svg/SVGSVGElement.h"
#include "core/dom/svg/SVGUseElement.h"
#include "core/layout/Frame.h"
#include "core/layout/FrameTreeBuilder.h"
#include "core/layout/FrameBlockBox.h"
#include "core/layout/FrameText.h"
#include "core/layout/StackingContext.h"
#include "core/page/BrowsingContext.h"
#include "core/page/Window.h"
#include "core/page/WebView.h"
#include "core/style/AncestorSelectorFilter.h"
#include "core/style/CalcData.h"
#include "core/style/ClipPathShape.h"
#include "core/style/ComputedStyle.h"
#include "core/style/CSSCounterFunction.h"
#include "core/style/CSSGradientValue.h"
#include "core/style/CSSParser.h"
#include "core/style/CSSProperty.h"
#include "core/style/CSSStyleDeclaration.h"
#include "core/style/CSSStyleLookupTrie.h"
#include "core/style/CSSStyleSheet.h"
#include "core/style/FontFaceSrcData.h"
#include "core/style/FilterFunctions.h"
#include "core/style/FlexBasisData.h"
#include "core/style/MediaQueryEvaluator.h"
#include "core/style/MediaQueryResult.h"
#include "core/style/MediaValues.h"
#include "core/style/NamedColors.h"
#include "core/style/RectData.h"
#include "core/style/StrokeLineCap.h"
#include "core/style/StrokeLineJoin.h"
#include "core/style/Style.h"
#include "core/style/StyleRule.h"
#include "core/style/ShadowData.h"
#include "core/style/WillChangeData.h"
#include "core/style/CSSVariableSyntaxTreeBuilder.h"
#include "platform/loader/ResourceLoader.h"
#include "core/style/LengthUtil.h"

namespace Starfish {

bool CSSTransformFunction::operator==(const CSSTransformFunction& src)
{
    return m_kind == src.m_kind && m_values->equals(src.m_values);
}

static bool removeCalcFuncNameIfNeeds(const CSSStyleValuePair& item,
                                      OptionalUTF8String& utf8String)
{
    if (item.varFunctionValue()->startsWith("calc(") &&
        item.varFunctionValue()->endsWith(")")) {
        utf8String.m_buffer = utf8String.m_buffer + 5;
        utf8String.m_bufferSize -= 4;
        return true;
    }

    return false;
}

void CSSTransformFunctions::toTransformDataGroup(Element* element,
                                                 ComputedStyle* style)
{
    STARFISH_ASSERT(style != nullptr);

    // Heap, not alloca: alloca in the loop below would grow the stack with
    // the number of transform functions, which page CSS controls.
    std::vector<float> dValues;
    for (unsigned c = 0; c < this->size(); c++) {
        CSSTransformFunction& f = this->at(c);
        size_t valueSize = f.values()->size();
        dValues.assign(valueSize, 0);
        ValueList convertedValueList(*f.values());

        size_t varIndex = SIZE_MAX;
        StyleResolver::VarCycleDetector varCycle;
        for (size_t i = 0; i < valueSize; i++) {
            CSSStyleValuePair item = convertedValueList.at(i);
            if (item.valueKind() == CSSStyleValuePair::ValueKind::Number) {
                dValues[i] = item.numberValue();
            } else if (item.valueKind() ==
                       CSSStyleValuePair::ValueKind::Angle) {
                dValues[i] = item.angleValue().toDegreeValue();
            } else if (item.valueKind() ==
                       CSSStyleValuePair::ValueKind::CalcValueKind) {
                CalcData* calcData = item.calcValue();
                CalcValueType type = calcData->calcValueType();
                if (type.isAngle()) {
                    dValues[i] = calcData->angleValue().toDegreeValue();
                } else if (type.isNumber()) {
                    dValues[i] = calcData->numberValue();
                }
            } else if (item.valueKind() ==
                       CSSStyleValuePair::ValueKind::VarFunctionValueKind) {
                // A var() cycle substitutes forever at the same position; give
                // up as invalid at computed-value time (css-variables-1
                // #cycles).
                if (i != varIndex) {
                    varIndex = i;
                    varCycle = StyleResolver::VarCycleDetector();
                }
                auto refValue =
                    element->styleResolver().resolveVarReferencedValue(element,
                                                                       item);
                if (varCycle.isCycle(refValue)) {
                    return;
                }
                ValueList* values = new ValueList(f.values()->separator());
                CSSStyleValuePair newPair;
                newPair.updateValueTransformFunction(refValue, f.kind(), false,
                                                     values);
                if (!values->size()) {
                    // resolved var value failed or resolved value is not valid
                    return;
                }

                if (values->size() == 1) {
                    convertedValueList[i] = values->at(0);
                } else {
                    valueSize = values->size();
                    dValues.assign(valueSize, 0);
                    convertedValueList.clear();
                    for (const auto& item : *values) {
                        convertedValueList.push_back(item);
                    }
                }
                i--;
                continue;
            }
        }

        switch (f.kind()) {
        case CSSTransformFunction::Kind::Matrix:
            // A var() can expand to fewer than the six numbers matrix()
            // takes; the value is then invalid at computed-value time.
            // https://drafts.csswg.org/css-variables/#invalid-at-computed-value-time
            if (valueSize < 6) {
                return;
            }
            style->setTransformMatrix(dValues[0], dValues[1], dValues[2],
                                      dValues[3], dValues[4], dValues[5]);

            if (dValues[0] != dValues[3] || dValues[1] != 0 ||
                dValues[2] != 0) {
                style->rareComputedStyleData()
                    ->ensureTransforms()
                    ->m_hasComplexTransform = true;
            }
            break;
        case CSSTransformFunction::Kind::Translate3D:
        case CSSTransformFunction::Kind::Translate: {
            Length a, b(Length::Fixed, 0);
            Optional<Length> nA = LengthUtil::convertValueToLength(
                convertedValueList[0].valueKind(),
                convertedValueList[0].value());
            if (nA.hasValue() == true) {
                a = nA.getValue();
            } else {
                break;
            }
            if (valueSize > 1) {
                Optional<Length> nB = LengthUtil::convertValueToLength(
                    convertedValueList[1].valueKind(),
                    convertedValueList[1].value());
                if (nB.hasValue()) {
                    b = nB.getValue();
                } else {
                    break;
                }
            }
            if (f.kind() == CSSTransformFunction::Kind::Translate3D) {
                style->rareComputedStyleData()
                    ->ensureTransforms()
                    ->m_has3DTransform = true;
                STARFISH_UNSUPPORTED("css function: translate3d");
            }
            style->setTransformTranslate(a, b);
            break;
        }
        case CSSTransformFunction::Kind::TranslateX: {
            Optional<Length> a = LengthUtil::convertValueToLength(
                convertedValueList[0].valueKind(),
                convertedValueList[0].value());
            if (a.hasValue() == true) {
                style->setTransformTranslate(a.getValue(),
                                             Length(Length::Fixed, 0));
            }
        } break;
        case CSSTransformFunction::Kind::TranslateY: {
            Optional<Length> a = LengthUtil::convertValueToLength(
                convertedValueList[0].valueKind(),
                convertedValueList[0].value());
            if (a.hasValue() == true) {
                style->setTransformTranslate(Length(Length::Fixed, 0),
                                             a.getValue());
            }
        } break;
        case CSSTransformFunction::Kind::TranslateZ: {
            style->rareComputedStyleData()
                ->ensureTransforms()
                ->m_has3DTransform = true;
            if (convertedValueList[0].valueKind() !=
                    CSSStyleValuePair::ValueKind::Length ||
                convertedValueList[0].lengthValue() !=
                    Length(Length::Fixed, 0)) {
                STARFISH_UNSUPPORTED("css function: translateZ");
            }
        } break;
        case CSSTransformFunction::Kind::Scale:
            if (valueSize == 1) {
                style->setTransformScale(dValues[0], dValues[0]);
            } else if (valueSize == 2) {
                style->setTransformScale(dValues[0], dValues[1]);
            } else {
                STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
            }
            break;
        case CSSTransformFunction::Kind::ScaleX:
            style->setTransformScale(dValues[0], 1);
            break;
        case CSSTransformFunction::Kind::ScaleY:
            style->setTransformScale(1, dValues[0]);
            break;
        case CSSTransformFunction::Kind::Rotate3D:
            if (dValues[0] == 0 && dValues[1] == 0) {
                // CSS Transforms normalizes the rotation axis. A negative Z
                // axis reverses the angle and a zero vector has no effect.
                style->setTransformRotate(
                    dValues[2] == 0
                        ? 0
                        : (dValues[2] < 0 ? -dValues[3] : dValues[3]));
            } else {
                style->rareComputedStyleData()
                    ->ensureTransforms()
                    ->m_has3DTransform = true;
            }
            style->rareComputedStyleData()
                ->ensureTransforms()
                ->m_hasComplexTransform = true;
            break;
        case CSSTransformFunction::Kind::RotateZ:
        case CSSTransformFunction::Kind::Rotate:
            if (valueSize > 1) {
                Length a, b(Length::Fixed, 0);
                Optional<Length> nA = LengthUtil::convertValueToLength(
                    convertedValueList[1].valueKind(),
                    convertedValueList[1].value());
                if (nA.hasValue() == true) {
                    a = nA.getValue();
                } else {
                    break;
                }
                if (valueSize > 2) {
                    Optional<Length> nB = LengthUtil::convertValueToLength(
                        convertedValueList[2].valueKind(),
                        convertedValueList[2].value());
                    if (nB.hasValue()) {
                        b = nB.getValue();
                    } else {
                        break;
                    }
                }

                style->setTransformRotate(dValues[0], a, b);
            } else {
                style->setTransformRotate(dValues[0]);
            }

            style->rareComputedStyleData()
                ->ensureTransforms()
                ->m_hasComplexTransform = true;
            break;
        case CSSTransformFunction::Kind::Skew:
        case CSSTransformFunction::Kind::SkewX:
            style->setTransformSkew(
                dValues[0], valueSize == 2 ? dValues[1] : 0,
                f.kind() == CSSTransformFunction::Kind::SkewX
                    ? StyleTransformData::SkewFunction::SkewX
                    : StyleTransformData::SkewFunction::Skew);
            style->rareComputedStyleData()
                ->ensureTransforms()
                ->m_hasComplexTransform = true;
            break;
        case CSSTransformFunction::Kind::SkewY:
            style->setTransformSkew(0, dValues[0],
                                    StyleTransformData::SkewFunction::SkewY);
            style->rareComputedStyleData()
                ->ensureTransforms()
                ->m_hasComplexTransform = true;
            break;
        default:
            style->rareComputedStyleData()
                ->ensureTransforms()
                ->m_hasComplexTransform = true;
            style->rareComputedStyleData()
                ->ensureTransforms()
                ->m_has3DTransform = true;
            STARFISH_UNSUPPORTED("Unsupported transform function: [%d]",
                                 static_cast<int>(f.kind()));
        }
    }
}

String* CSSTransformFunctions::toString()
{
    StringBuilder builder;
    for (unsigned i = 0; i < size(); i++) {
        CSSTransformFunction item = (*this)[i];
        builder.appendString(item.functionName());
        builder.appendString("(");
        ValueList* values = item.values();
        for (unsigned int j = 0; j < values->size(); j++) {
            const CSSStyleValuePair& subitem = (*values)[j];
            String* newstr = subitem.toString();
            builder.appendString(newstr);
            if (j != values->size() - 1) {
                builder.appendString(", ");
            } else {
                builder.appendString(")");
            }
        }
    }
    return builder.finalize();
}

// Indexed by BreakValue.
static const char* const breakValueNames[] = {
    "auto",  "avoid", "avoid-page",   "page",   "left",         "right",
    "recto", "verso", "avoid-column", "column", "avoid-region", "region",
};

bool CSSStyleValuePair::updateValueUnitBreak(const CSSTokenValue& token,
                                             bool isInside)
{
    for (unsigned i = 0; i < sizeof(breakValueNames) / sizeof(char*); i++) {
        if (token.equals(breakValueNames[i])) {
            BreakValue v = static_cast<BreakValue>(i);
            // break-inside: auto | avoid | avoid-page | avoid-column |
            // avoid-region
            if (isInside && v != AutoBreakValue && v != AvoidBreakValue &&
                v != AvoidPageBreakValue && v != AvoidColumnBreakValue &&
                v != AvoidRegionBreakValue) {
                return false;
            }
            setBreakValue(v);
            return true;
        }
    }
    return false;
}

String* CSSStyleValuePair::keyName() const
{
    switch (keyKind()) {
#define ADD_CASE_FOR_KEYNAME(Name, name, cssname) \
    case CSSStyleValuePair::KeyKind::Name:        \
        return String::createASCIIString(cssname);
        FOR_EACH_STYLE_ATTRIBUTE_TOTAL(ADD_CASE_FOR_KEYNAME)
#undef ADD_CASE_FOR_KEYNAME
    case CSSStyleValuePair::KeyKind::CustomProperty:
        // TODO
        return String::emptyString;
    default:
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }
}

String* CSSStyleValuePair::urlValue(ResourceURL* urlOfStyleSheet) const
{
    STARFISH_ASSERT(urlOfStyleSheet != nullptr);

    STARFISH_ASSERT(m_valueKind == UrlValueKind);
    return ResourceURL::mergeDocumentURIWithURIString(
        urlOfStyleSheet->baseURI(), m_value.m_stringValue);
}

bool CSSStyleValuePair::valueEquals(const CSSStyleValuePair& src) const
{
    if (m_valueKind != src.m_valueKind) {
        return false;
    }

    switch (m_valueKind) {
    case Initial:
    case Inherit:
    case Unset:
    case Revert:
    case Auto:
    case None:
    case Normal:
        return true;

    case Length:
        return m_value.m_length == src.m_value.m_length;
    case Percentage:
    case Number:
        return m_value.m_floatValue == src.m_value.m_floatValue;

    case Int32:
        return m_value.m_int32Value == src.m_value.m_int32Value;

    case Angle:
        return m_value.m_angle == src.m_value.m_angle;

    case Time:
        return m_value.m_time == src.m_value.m_time;

    case StringValueKind:
    case KeywordValueKind:
    case UrlValueKind:
    case PathFunctionValueKind:
    case Attr:
        return m_value.m_stringValue->equals(src.m_value.m_stringValue);

    case VarFunctionValueKind:
        return m_temporaryValueKind == src.m_temporaryValueKind &&
               m_value.m_stringValue->equals(src.m_value.m_stringValue);

    case AtomicStringValueKind:
    case CustomIdentValueKind:
        return m_value.m_atomicStringValue == src.m_value.m_atomicStringValue;

    case ColorValueKind:
        return m_value.m_color == src.m_value.m_color;

    case NamedColorValueKind:
        return m_value.m_namedColor == src.m_value.m_namedColor;

    case UnresolvedColorValueKind:
        return m_value.m_unresolvedColor->equals(src.m_value.m_unresolvedColor);

    case CSSPropertyNameValueKind:
        return m_value.m_cssPropertyNameValue ==
               src.m_value.m_cssPropertyNameValue;

    case FilterFunctionValueKind:
        return m_value.m_filterFunction->equals(src.m_value.m_filterFunction);

    case CalcValueKind:
        return m_value.m_calc->equals(src.m_value.m_calc);

    case FontFaceSrcDataValueKind:
        return m_value.m_fontFaceSrcData->equals(src.m_value.m_fontFaceSrcData);

    case DisplayValueKind:
        return m_value.m_display == src.m_value.m_display;

    case PositionValueKind:
        return m_value.m_position == src.m_value.m_position;

    case FloatValueKind:
        return m_value.m_float == src.m_value.m_float;

    case ClearValueKind:
        return m_value.m_clear == src.m_value.m_clear;

    case VerticalAlignValueKind:
        return m_value.m_verticalAlign == src.m_value.m_verticalAlign;

    case TextAlignValueKind:
        return m_value.m_textAlign == src.m_value.m_textAlign;

    case SideValueKind:
        return m_value.m_side == src.m_value.m_side;

    case DirectionValueKind:
        return m_value.m_direction == src.m_value.m_direction;

    case WhiteSpaceCollapseValueKind:
        return m_value.m_whiteSpaceCollapse == src.m_value.m_whiteSpaceCollapse;

    case TextWrapModeValueKind:
        return m_value.m_textWrapMode == src.m_value.m_textWrapMode;

    case TextWrapStyleValueKind:
        return m_value.m_textWrapStyle == src.m_value.m_textWrapStyle;

    case ValueListKind:
        return m_value.m_multiValue->equals(src.m_value.m_multiValue);

    case ValuePairKind:
        return m_value.m_pairValue->equals(src.m_value.m_pairValue);

    case BackgroundSizeValueKind:
        return m_value.m_backgroundSize == src.m_value.m_backgroundSize;

    case RepeatStyleValueKind:
        return m_value.m_repeatStyle == src.m_value.m_repeatStyle;

    case BackgroundAttachmentValueKind:
        return m_value.m_backgroundAttachment ==
               src.m_value.m_backgroundAttachment;

    case BoxValueKind:
        return m_value.m_box == src.m_value.m_box;

    case FontSizeValueKind:
        return m_value.m_fontSize == src.m_value.m_fontSize;

    case FontStyleValueKind:
        return m_value.m_fontStyle == src.m_value.m_fontStyle;

    case FontWeightValueKind:
        return m_value.m_fontWeight == src.m_value.m_fontWeight;

    case WordWrapValueKind:
        return m_value.m_wordWrap == src.m_value.m_wordWrap;

    case BorderStyleValueKind:
        return m_value.m_borderStyle == src.m_value.m_borderStyle;

    case BorderWidthValueKind:
        return m_value.m_borderWidth == src.m_value.m_borderWidth;

    case BorderImageRepeatValueKind:
        return m_value.m_borderImageRepeat == src.m_value.m_borderImageRepeat;

    case BorderCollapseValueKind:
        return m_value.m_borderCollapse == src.m_value.m_borderCollapse;

    case CaptionSideValueKind:
        return m_value.m_captionSide == src.m_value.m_captionSide;

    case TableLayoutValueKind:
        return m_value.m_tableLayout == src.m_value.m_tableLayout;

    case EmptyCellsValueKind:
        return m_value.m_emptyCells == src.m_value.m_emptyCells;

    case ScrollMarkerGroupValueKind:
        return m_value.m_scrollMarkerGroup == src.m_value.m_scrollMarkerGroup;

    case ContainerTypeValueKind:
        return m_value.m_containerType == src.m_value.m_containerType;

    case OverflowValueKind:
        return m_value.m_overflow == src.m_value.m_overflow;

    case TextDecorationLineValueKind:
        return m_value.m_textDecorationLine == src.m_value.m_textDecorationLine;

    case TextDecorationStyleValueKind:
        return m_value.m_textDecorationStyle ==
               src.m_value.m_textDecorationStyle;

    case TextUnderlinePositionValueKind:
        return m_value.m_textUnderlinePosition ==
               src.m_value.m_textUnderlinePosition;

    case ResizeValueKind:
        return m_value.m_resize == src.m_value.m_resize;

    case ContentVisibilityValueKind:
        return m_value.m_contentVisibility == src.m_value.m_contentVisibility;

    case VisibilityValueKind:
        return m_value.m_visibility == src.m_value.m_visibility;

    case UnicodeBidiValueKind:
        return m_value.m_unicodeBidi == src.m_value.m_unicodeBidi;

    case BoxSizingValueKind:
        return m_value.m_boxSizing == src.m_value.m_boxSizing;

    case BoxDecorationBreakValueKind:
        return m_value.m_boxDecorationBreakValue ==
               src.m_value.m_boxDecorationBreakValue;

    case ColumnSpanValueKind:
        return m_value.m_columnSpan == src.m_value.m_columnSpan;

    case ColumnFillValueKind:
        return m_value.m_columnFill == src.m_value.m_columnFill;

    case BreakValueKind:
        return m_value.m_break == src.m_value.m_break;

    case FlexDirectionValueKind:
        return m_value.m_flexDirection == src.m_value.m_flexDirection;

    case FlexWrapValueKind:
        return m_value.m_flexWrap == src.m_value.m_flexWrap;

    case JustifyContentValueKind:
        return m_value.m_justifyContent == src.m_value.m_justifyContent;

    case AlignItemValueKind:
        return m_value.m_alignItem == src.m_value.m_alignItem;

    case AlignContentValueKind:
        return m_value.m_alignContent == src.m_value.m_alignContent;

    case FlexBasisValueKind:
        return m_value.m_flexBasis == src.m_value.m_flexBasis;

    case TransformFunctions:
        return m_value.m_transforms->equals(src.m_value.m_transforms);

    case TimingFunctionValueKind:
        return m_value.m_timingFunctionValue ==
               src.m_value.m_timingFunctionValue;

    case TimingFunctionPointerKind:
        return *m_value.m_timingFunction == *src.m_value.m_timingFunction;

    case AnimationDirectionValueKind:
        return m_value.m_animationDirectionValue ==
               src.m_value.m_animationDirectionValue;

    case AnimationPlayStateValueKind:
        return m_value.m_animationPlayStateValue ==
               src.m_value.m_animationPlayStateValue;

    case AnimationFillModeValueKind:
        return m_value.m_animationFillModeValue ==
               src.m_value.m_animationFillModeValue;

    case QuoteValueKind:
        return m_value.m_quote == src.m_value.m_quote;

    case FillRuleValueKind:
        return m_value.m_fillRule == src.m_value.m_fillRule;

    case TextTransformValueKind:
        return m_value.m_textTransform == src.m_value.m_textTransform;

    case ObjectFitValueKind:
        return m_value.m_objectFit == src.m_value.m_objectFit;

    case AspectRatioValueKind:
    case AutoAspectRatioValueKind:
        return m_value.m_aspectRatio == src.m_value.m_aspectRatio;

    case ListStylePositionValueKind:
        return m_value.m_listStylePosition == src.m_value.m_listStylePosition;

    case CounterFunctionValueKind:
        return m_value.m_counterFunctionValue ==
               src.m_value.m_counterFunctionValue;

    case RectValueKind:
        return *m_value.m_rect == *src.m_value.m_rect;

    case ClipPathShapeValueKind:
        return m_value.m_clipPathShape->equals(src.m_value.m_clipPathShape);

    case UserSelectValueKind:
        return m_value.m_userSelect == src.m_value.m_userSelect;

    case GridTemplateUnits:
        return *m_value.m_gridTemplateUnits == *src.m_value.m_gridTemplateUnits;

    case ImageRenderingValueKind:
        return m_value.m_imageRendering == src.m_value.m_imageRendering;

    case TextOverflowValueKind:
        return *m_value.m_textOverflowData == *src.m_value.m_textOverflowData;

    case HyphensValueKind:
        return m_value.m_hyphens == src.m_value.m_hyphens;

    case LineBreakValueKind:
        return m_value.m_lineBreak == src.m_value.m_lineBreak;

    case TextAlignLastValueKind:
        return m_value.m_textAlignLast == src.m_value.m_textAlignLast;

    case TextJustifyValueKind:
        return m_value.m_textJustify == src.m_value.m_textJustify;

    case WordBreakValueKind:
        return m_value.m_wordBreak == src.m_value.m_wordBreak;

    case AppearanceValueKind:
        return m_value.m_appearance == src.m_value.m_appearance;

    case GradientValueKind:
        return m_value.m_gradientValue->equals(src.m_value.m_gradientValue);

    case WidthHeightKeywordValueKind:
        return m_value.m_widthHeightKeywordValue ==
               src.m_value.m_widthHeightKeywordValue;

    case PointerEventsValueKind:
        return m_value.m_pointerEventsValue == src.m_value.m_pointerEventsValue;

    case CursorValueKind:
        return m_value.m_cursorValue == src.m_value.m_cursorValue;

    case BlendModeValueKind:
        return m_value.m_blendMode == src.m_value.m_blendMode;

    case FontKerningValueKind:
        return m_value.m_fontKerning == src.m_value.m_fontKerning;

    case BoxOrientValueKind:
        return m_value.m_boxOrient == src.m_value.m_boxOrient;

    case CompositingOperatorValueKind:
        return m_value.m_compositingOperator ==
               src.m_value.m_compositingOperator;

    case StrokeLineCapValueKind:
        return m_value.m_strokeLineCap == src.m_value.m_strokeLineCap;

    case StrokeLineJoinValueKind:
        return m_value.m_strokeLineJoin == src.m_value.m_strokeLineJoin;

    case MaskTypeValueKind:
        return m_value.m_maskType == src.m_value.m_maskType;

    case GridTemplateAreasValueKind:
        return m_value.m_gridTemplateAreas->compare(
            src.m_value.m_gridTemplateAreas);

    default:
        STARFISH_ASSERT_NOT_REACHED();
        break;
    }

    return true;
}

bool CSSStyleValuePair::operator==(const CSSStyleValuePair& src) const
{
    if (m_flagImportant != src.m_flagImportant) {
        return false;
    }
    if (m_keyKind != src.m_keyKind) {
        return false;
    }

    return valueEquals(src);
}

void* CSSStyleValuePair::toPointerValueIfPossible() const
{
    void* ptr = nullptr;
    switch (m_valueKind) {
    case StringValueKind:
    case KeywordValueKind:
    case UrlValueKind:
    case PathFunctionValueKind:
    case Attr:
    case VarFunctionValueKind:
        ptr = m_value.m_stringValue;
        break;
    case TransformFunctions:
        ptr = m_value.m_transforms;
        break;
    case CalcValueKind:
        ptr = m_value.m_calc;
        break;
    case UnresolvedColorValueKind:
        ptr = m_value.m_unresolvedColor;
        break;
    case FontFaceSrcDataValueKind:
        ptr = m_value.m_fontFaceSrcData;
        break;
    case RectValueKind:
        ptr = m_value.m_rect;
        break;
    case ClipPathShapeValueKind:
        ptr = m_value.m_clipPathShape;
        break;
    case GridTemplateUnits:
        ptr = m_value.m_gridTemplateUnits;
        break;
    case GridTemplateAreasValueKind:
        ptr = m_value.m_gridTemplateAreas;
        break;
    case CounterFunctionValueKind:
        ptr = m_value.m_counterFunctionValue;
        break;
    case TextOverflowValueKind:
        ptr = m_value.m_textOverflowData;
        break;
    case GradientValueKind:
        ptr = m_value.m_gradientValue;
        break;
    case TimingFunctionPointerKind:
        ptr = m_value.m_timingFunction;
        break;
    case FilterFunctionValueKind:
        ptr = m_value.m_filterFunction;
        break;
    case ValuePairKind:
        ptr = m_value.m_pairValue;
        break;
    case ValueListKind:
        ptr = m_value.m_multiValue;
        break;
    case AnimateMotionValueKind:
        ptr = m_value.m_animateMotion;
        break;
    default:
        break;
    }

    return ptr;
}

void CSSStyleValuePair::setTranslateValue(const CSSStyleValuePair& x,
                                          const CSSStyleValuePair& y,
                                          const CSSStyleValuePair& z)
{
    auto isZeroLength = [](const CSSStyleValuePair& offset) {
        return offset.valueKind() == Length &&
               offset.cssLengthValue().value() == 0;
    };
    ValueList* list = new ValueList(Separator::SpaceSeparator);
    list->pushBack(x);
    if (!isZeroLength(y) || !isZeroLength(z)) {
        list->pushBack(y);
    }
    if (!isZeroLength(z)) {
        list->pushBack(z);
    }
    setValueList(list);
}

void CSSStyleValuePair::setRotateValue(float x, float y, float z,
                                       const CSSStyleValuePair& angle)
{
    ValueList* list = new ValueList(Separator::SpaceSeparator);
    // Only the direction of an axis matters, and the opposite one turns
    // the other way.
    const bool isNegative = x < 0 || y < 0 || z < 0;
    if ((x != 0) + (y != 0) + (z != 0) != 1 ||
        (isNegative && angle.valueKind() != Angle)) {
        list->emplace_back(Number, x);
        list->emplace_back(Number, y);
        list->emplace_back(Number, z);
        list->pushBack(angle);
    } else {
        if (!z) {
            list->emplace_back(KeywordValueKind,
                               x ? String::createASCIIString("x")
                                 : String::createASCIIString("y"));
        }
        if (isNegative) {
            const CSSAngle value = angle.angleValue();
            list->emplace_back(Angle, CSSAngle(value.kind(), -value.value()));
        } else {
            list->pushBack(angle);
        }
    }
    setValueList(list);
}

void CSSStyleValuePair::setScaleValue(const CSSStyleValuePair& x,
                                      const CSSStyleValuePair& y,
                                      const CSSStyleValuePair& z)
{
    const bool hasZ = z.valueKind() != Number || z.numberValue() != 1;
    ValueList* list = new ValueList(Separator::SpaceSeparator);
    list->pushBack(x);
    if (hasZ || !y.valueEquals(x)) {
        list->pushBack(y);
    }
    if (hasZ) {
        list->pushBack(z);
    }
    setValueList(list);
}

void CSSStyleValuePair::rootPointerValue(GCVector<void*>& rooter) const
{
    void* ptr = toPointerValueIfPossible();
    switch (m_valueKind) {
    case ValuePairKind:
        m_value.m_pairValue->first().rootPointerValue(rooter);
        m_value.m_pairValue->second().rootPointerValue(rooter);
        break;
    case ValueListKind:
        ptr = m_value.m_multiValue;
        for (size_t i = 0; i < m_value.m_multiValue->size(); i++) {
            m_value.m_multiValue->at(i).rootPointerValue(rooter);
        }
        break;
    default:
        break;
    }

    if (ptr) {
        rooter.push_back(ptr);
    }
}

void CSSStyleValuePair::unrootPointerValue(GCVector<void*>& rooter) const
{
    void* ptr = toPointerValueIfPossible();
    switch (m_valueKind) {
    case ValuePairKind:
        m_value.m_pairValue->first().unrootPointerValue(rooter);
        m_value.m_pairValue->second().unrootPointerValue(rooter);
        break;
    case ValueListKind:
        for (size_t i = 0; i < m_value.m_multiValue->size(); i++) {
            m_value.m_multiValue->at(i).unrootPointerValue(rooter);
        }
        break;
    default:
        break;
    }

    if (ptr) {
        // The same pointer can be rooted once per referencing value (e.g. a
        // four-sided shorthand stores one parsed value under four keys), so
        // unroot only a single entry to keep the remaining references alive.
        auto it = std::find(rooter.begin(), rooter.end(), ptr);
        if (it != rooter.end()) {
            rooter.erase(it);
        }
    }
}

String* CSSStyleValuePair::toString() const
{
    switch (valueKind()) {
    case CSSStyleValuePair::ValueKind::Attr:
        return attrValue();
    case CSSStyleValuePair::ValueKind::Initial:
        return String::initialString;
    case CSSStyleValuePair::ValueKind::Inherit:
        return String::inheritString;
    case CSSStyleValuePair::ValueKind::Unset:
        return String::unsetString;
    case CSSStyleValuePair::ValueKind::Revert:
        return String::createASCIIString("revert");
    case CSSStyleValuePair::ValueKind::Length:
        return cssLengthValue().toString();
    case CSSStyleValuePair::ValueKind::CalcValueKind:
        return calcValue()->toString();
    case CSSStyleValuePair::ValueKind::Percentage: {
        StringBuilder builder;
        builder.appendString(String::fromFloat(percentageValue() * 100.f));
        builder.appendChar('%');
        return builder.finalize();
    }
    case CSSStyleValuePair::ValueKind::Auto:
        return String::fromUTF8("auto");
    case CSSStyleValuePair::ValueKind::None:
        return String::fromUTF8("none");
    case CSSStyleValuePair::ValueKind::Number:
        return String::fromFloat(numberValue());
    case CSSStyleValuePair::ValueKind::Int32: {
#if defined(STARFISH_ANDROID)
        return String::fromInt(int32Value());
#else
        auto str = std::to_string(int32Value());
        return String::fromUTF8(str.data(), str.size());
#endif
    }
    case CSSStyleValuePair::ValueKind::Angle:
        return angleValue().toString();
    case CSSStyleValuePair::ValueKind::Normal:
        return String::fromUTF8("normal");
    case CSSStyleValuePair::ValueKind::StringValueKind: {
        StringBuilder builder;
        StyleUtil::appendCSSString(builder, stringValue());
        return builder.finalize();
    }
    case CSSStyleValuePair::ValueKind::AtomicStringValueKind:
        return atomicStringValue().string();
    case CSSStyleValuePair::ValueKind::CustomIdentValueKind:
        return CSSPropertyParser::serializeIdent(atomicStringValue().string());
    case CSSStyleValuePair::ValueKind::KeywordValueKind:
        return keywordValue();
    case CSSStyleValuePair::ValueKind::ColorValueKind:
        return colorValue().toString();
    case CSSStyleValuePair::ValueKind::NamedColorValueKind:
        return NamedColor::namedColorToString(namedColorValue());
    case CSSStyleValuePair::ValueKind::UnresolvedColorValueKind:
        return unresolvedColorValue()->toString();
    case CSSStyleValuePair::ValueKind::UrlValueKind: {
        StringBuilder builder;
        builder.appendString("url(");
        StyleUtil::appendCSSString(builder, urlStringValue());
        builder.appendChar(')');
        return builder.finalize();
    }
    case CSSStyleValuePair::ValueKind::DisplayValueKind:
        switch (displayValue()) {
        case DisplayValue::InlineDisplayValue:
            return String::fromUTF8("inline");
        case DisplayValue::BlockDisplayValue:
            return String::fromUTF8("block");
        case DisplayValue::InlineListItemDisplayValue:
            return String::fromUTF8("inline-list-item");
        case DisplayValue::ListItemDisplayValue:
            return String::fromUTF8("list-item");
        case DisplayValue::InlineBlockDisplayValue:
            return String::fromUTF8("inline-block");
        case DisplayValue::TableDisplayValue:
            return String::fromUTF8("table");
        case DisplayValue::InlineTableDisplayValue:
            return String::fromUTF8("inline-table");
        case DisplayValue::TableRowGroupDisplayValue:
            return String::fromUTF8("table-row-group");
        case DisplayValue::TableHeaderGroupDisplayValue:
            return String::fromUTF8("table-header-group");
        case DisplayValue::TableFooterGroupDisplayValue:
            return String::fromUTF8("table-footer-group");
        case DisplayValue::TableRowDisplayValue:
            return String::fromUTF8("table-row");
        case DisplayValue::TableColumnGroupDisplayValue:
            return String::fromUTF8("table-column-group");
        case DisplayValue::TableColumnDisplayValue:
            return String::fromUTF8("table-column");
        case DisplayValue::TableCellDisplayValue:
            return String::fromUTF8("table-cell");
        case DisplayValue::TableCaptionDisplayValue:
            return String::fromUTF8("table-caption");
        case DisplayValue::FlexDisplayValue:
            return String::fromUTF8("flex");
        case DisplayValue::InlineFlexDisplayValue:
            return String::fromUTF8("inline-flex");
        case DisplayValue::GridDisplayValue:
            return String::fromUTF8("grid");
        case DisplayValue::InlineGridDisplayValue:
            return String::fromUTF8("inline-grid");
        case DisplayValue::BoxDisplayValue:
            return String::fromUTF8("-webkit-box");
        case DisplayValue::InlineBoxDisplayValue:
            return String::fromUTF8("-webkit-inline-box");
        case DisplayValue::ContentsDisplayValue:
            return String::fromUTF8("contents");
        case DisplayValue::FlowRootDisplayValue:
            return String::fromUTF8("flow-root");
        case DisplayValue::NoneDisplayValue:
            return String::fromUTF8("none");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::PositionValueKind:
        switch (positionValue()) {
        case PositionValue::StaticPositionValue:
            return String::fromUTF8("static");
        case PositionValue::RelativePositionValue:
            return String::fromUTF8("relative");
        case PositionValue::AbsolutePositionValue:
            return String::fromUTF8("absolute");
        case PositionValue::FixedPositionValue:
            return String::fromUTF8("fixed");
        case PositionValue::StickyPositionValue:
            return String::fromUTF8("sticky");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::FloatValueKind:
        switch (floatValue()) {
        case FloatValue::LeftFloatValue:
            return String::fromUTF8("left");
        case FloatValue::RightFloatValue:
            return String::fromUTF8("right");
        case FloatValue::NoneFloatValue:
            return String::fromUTF8("none");
        case FloatValue::InlineStartFloatValue:
            return String::fromUTF8("inline-start");
        case FloatValue::InlineEndFloatValue:
            return String::fromUTF8("inline-end");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::ClearValueKind:
        switch (clearValue()) {
        case ClearValue::LeftClearValue:
            return String::fromUTF8("left");
        case ClearValue::RightClearValue:
            return String::fromUTF8("right");
        case ClearValue::BothClearValue:
            return String::fromUTF8("both");
        case ClearValue::NoneClearValue:
            return String::fromUTF8("none");
        case ClearValue::InlineStartClearValue:
            return String::fromUTF8("inline-start");
        case ClearValue::InlineEndClearValue:
            return String::fromUTF8("inline-end");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::VerticalAlignValueKind:
        switch (verticalAlignValue()) {
        case VerticalAlignValue::BaselineVAlignValue:
            return String::fromUTF8("baseline");
        case VerticalAlignValue::SubVAlignValue:
            return String::fromUTF8("sub");
        case VerticalAlignValue::SuperVAlignValue:
            return String::fromUTF8("super");
        case VerticalAlignValue::TopVAlignValue:
            return String::fromUTF8("top");
        case VerticalAlignValue::TextTopVAlignValue:
            return String::fromUTF8("text-top");
        case VerticalAlignValue::MiddleVAlignValue:
            return String::fromUTF8("middle");
        case VerticalAlignValue::BottomVAlignValue:
            return String::fromUTF8("bottom");
        case VerticalAlignValue::TextBottomVAlignValue:
            return String::fromUTF8("text-bottom");
        case VerticalAlignValue::NumericVAlignValue:
            // FIXME:mh.byun
            // FIXED: NumericVAlignValue cannot be here. (only used in
            // ComputedStyle)
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
            break;
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::TextAlignValueKind:
        switch (textAlignValue()) {
        case TextAlignValue::StartTextAlignValue:
            return String::fromUTF8("start");
        case TextAlignValue::EndTextAlignValue:
            return String::fromUTF8("end");
        case TextAlignValue::LeftTextAlignValue:
            return String::fromUTF8("left");
        case TextAlignValue::RightTextAlignValue:
            return String::fromUTF8("right");
        case TextAlignValue::CenterTextAlignValue:
            return String::fromUTF8("center");
        case TextAlignValue::WebKitCenterTextAlignValue:
            return String::fromUTF8("-webkit-center");
        case TextAlignValue::InternalCenterTextAlignValue:
            return String::fromUTF8("-internal-center");
        case TextAlignValue::JustifyTextAlignValue:
            return String::fromUTF8("justify");
        case TextAlignValue::JustifyAllTextAlignValue:
            return String::fromUTF8("justify-all");
        case TextAlignValue::MatchParentTextAlignValue:
            return String::fromUTF8("match-parent");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::TextAlignLastValueKind:
        switch (textAlignLastValue()) {
        case AutoTextAlignLastValue:
            return String::fromUTF8("auto");
        case StartTextAlignLastValue:
            return String::fromUTF8("start");
        case EndTextAlignLastValue:
            return String::fromUTF8("end");
        case LeftTextAlignLastValue:
            return String::fromUTF8("left");
        case RightTextAlignLastValue:
            return String::fromUTF8("right");
        case CenterTextAlignLastValue:
            return String::fromUTF8("center");
        case JustifyTextAlignLastValue:
            return String::fromUTF8("justify");
        case MatchParentTextAlignLastValue:
            return String::fromUTF8("match-parent");
        }
        break;
    case CSSStyleValuePair::ValueKind::TextJustifyValueKind:
        switch (textJustifyValue()) {
        case AutoTextJustifyValue:
            return String::fromUTF8("auto");
        case NoneTextJustifyValue:
            return String::fromUTF8("none");
        case InterWordTextJustifyValue:
            return String::fromUTF8("inter-word");
        case InterCharacterTextJustifyValue:
            return String::fromUTF8("inter-character");
        }
        break;
    case CSSStyleValuePair::ValueKind::TextTransformValueKind:
        switch (textTransformValue()) {
        case TextTransformValue::NoneTextTransformValue:
            return String::fromUTF8("none");
        case TextTransformValue::CapitalizeTextTransformValue:
            return String::fromUTF8("capitalize");
        case TextTransformValue::UppercaseTextTransformValue:
            return String::fromUTF8("uppercase");
        case TextTransformValue::LowercaseTextTransformValue:
            return String::fromUTF8("lowercase");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::SideValueKind:
        switch (sideValue()) {
        case SideValue::LeftSideValue:
            return String::fromUTF8("left");
        case SideValue::RightSideValue:
            return String::fromUTF8("right");
        case SideValue::CenterSideValue:
            return String::fromUTF8("center");
        case SideValue::TopSideValue:
            return String::fromUTF8("top");
        case SideValue::BottomSideValue:
            return String::fromUTF8("bottom");
        case SideValue::NoneSideValue:
            return String::emptyString;
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::DirectionValueKind:
        switch (directionValue()) {
        case LtrDirectionValue:
            return String::fromUTF8("ltr");
        case RtlDirectionValue:
            return String::fromUTF8("rtl");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::WhiteSpaceCollapseValueKind:
        switch (whiteSpaceCollapseValue()) {
        case CollapseWhiteSpaceCollapseValue:
            return String::fromUTF8("collapse");
        case PreserveWhiteSpaceCollapseValue:
            return String::fromUTF8("preserve");
        case PreserveBreaksWhiteSpaceCollapseValue:
            return String::fromUTF8("preserve-breaks");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::TextWrapModeValueKind:
        switch (textWrapModeValue()) {
        case WrapTextWrapModeValue:
            return String::fromUTF8("wrap");
        case NoWrapTextWrapModeValue:
            return String::fromUTF8("nowrap");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::TextWrapStyleValueKind:
        switch (textWrapStyleValue()) {
        case AutoTextWrapStyleValue:
            return String::fromUTF8("auto");
        case BalanceTextWrapStyleValue:
            return String::fromUTF8("balance");
        case StableTextWrapStyleValue:
            return String::fromUTF8("stable");
        case PrettyTextWrapStyleValue:
            return String::fromUTF8("pretty");
        case AvoidOrphansTextWrapStyleValue:
            return String::fromUTF8("avoid-orphans");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::PointerEventsValueKind:
        switch (pointerEventsValue()) {
        case PointerEventsAutoValue:
            return String::fromUTF8("auto");
        case PointerEventsNoneValue:
            return String::fromUTF8("none");
        case PointerEventsVisibleFillValue:
            return String::fromUTF8("visibleFill");
        case PointerEventsVisiblePaintedValue:
            return String::fromUTF8("visiblePainted");
        case PointerEventsVisibleStrokeValue:
            return String::fromUTF8("visibleStroke");
        case PointerEventsVisibleValue:
            return String::fromUTF8("visible");
        case PointerEventsPaintedValue:
            return String::fromUTF8("painted");
        case PointerEventsFillValue:
            return String::fromUTF8("fill");
        case PointerEventsStrokeValue:
            return String::fromUTF8("stroke");
        case PointerEventsAllValue:
            return String::fromUTF8("all");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::CursorValueKind:
        switch (cursorValue()) {
        case CursorAutoValue:
            return String::fromUTF8("auto");
        case CursorDefaultValue:
            return String::fromUTF8("default");
        case CursorPointerValue:
            return String::fromUTF8("pointer");
        case CursorNoneValue:
            return String::fromUTF8("none");
        case CursorOtherValue:
            // The concrete keyword is not retained (the engine draws no
            // cursor); serialize to the initial value.
            return String::fromUTF8("auto");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::BlendModeValueKind: {
        auto p = CanvasBlend::blendModeNames[static_cast<unsigned>(
            blendModeValue())];
        return String::fromUTF8(p, strlen(p));
    }
    case CSSStyleValuePair::ValueKind::AspectRatioValueKind:
    case CSSStyleValuePair::ValueKind::AutoAspectRatioValueKind: {
        // Serialized as both numbers even when the second was omitted.
        StringBuilder builder;
        if (valueKind() ==
            CSSStyleValuePair::ValueKind::AutoAspectRatioValueKind) {
            builder.appendString("auto ");
        }
        AspectRatioData ratio = aspectRatioValue();
        builder.appendString(String::fromFloat(ratio.m_width));
        builder.appendString(" / ");
        builder.appendString(String::fromFloat(ratio.m_height));
        return builder.finalize();
    }
    case CSSStyleValuePair::ValueKind::ObjectFitValueKind:
        switch (objectFitValue()) {
        case FillObjectFitValue:
            return String::fromUTF8("fill");
        case ContainObjectFitValue:
            return String::fromUTF8("contain");
        case CoverObjectFitValue:
            return String::fromUTF8("cover");
        case NoneObjectFitValue:
            return String::fromUTF8("none");
        case ScaledownObjectFitValue:
            return String::fromUTF8("scale-down");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::BackgroundSizeValueKind:
        switch (backgroundSizeValue()) {
        case CoverBackgroundSizeValue:
            return String::fromUTF8("cover");
        case ContainBackgroundSizeValue:
            return String::fromUTF8("contain");
        }
        break;
    case CSSStyleValuePair::ValueKind::RepeatStyleValueKind:
        switch (repeatStyleValue()) {
        case RepeatRepeatValue:
            return String::fromUTF8("repeat");
        case NoRepeatRepeatValue:
            return String::fromUTF8("no-repeat");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::BackgroundAttachmentValueKind:
        switch (backgroundAttachmentValue()) {
        case ScrollBackgroundAttachmentValue:
            return String::fromUTF8("scroll");
        case FixedBackgroundAttachmentValue:
            return String::fromUTF8("fixed");
        case LocalBackgroundAttachmentValue:
            return String::fromUTF8("local");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::BoxValueKind:
        switch (boxValue()) {
        case BorderBoxBoxValue:
            return String::fromUTF8("border-box");
        case PaddingBoxBoxValue:
            return String::fromUTF8("padding-box");
        case ContentBoxBoxValue:
            return String::fromUTF8("content-box");
        case TextBoxValue:
            return String::fromUTF8("text");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::FontSizeValueKind:
        switch (fontSizeValue()) {
        case FontSizeValue::XXSmallFontSizeValue:
            return String::fromUTF8("xx-small");
        case FontSizeValue::XSmallFontSizeValue:
            return String::fromUTF8("x-small");
        case FontSizeValue::SmallFontSizeValue:
            return String::fromUTF8("small");
        case FontSizeValue::MediumFontSizeValue:
            return String::fromUTF8("medium");
        case FontSizeValue::LargeFontSizeValue:
            return String::fromUTF8("large");
        case FontSizeValue::XLargeFontSizeValue:
            return String::fromUTF8("x-large");
        case FontSizeValue::XXLargeFontSizeValue:
            return String::fromUTF8("xx-large");
        case FontSizeValue::XXXLargeFontSizeValue:
            return String::fromUTF8("xxx-large");
        case FontSizeValue::LargerFontSizeValue:
            return String::fromUTF8("larger");
        case FontSizeValue::SmallerFontSizeValue:
            return String::fromUTF8("smaller");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::FontStyleValueKind:
        switch (fontStyleValue()) {
        case FontStyleValue::NormalFontStyleValue:
            return String::fromUTF8("normal");
        case FontStyleValue::ItalicFontStyleValue:
            return String::fromUTF8("italic");
        case FontStyleValue::ObliqueFontStyleValue:
            return String::fromUTF8("oblique");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::FontWeightValueKind:
        switch (fontWeightValue()) {
        case FontWeightValue::NormalFontWeightValue:
            return String::fromUTF8("normal");
        case FontWeightValue::BoldFontWeightValue:
            return String::fromUTF8("bold");
        case FontWeightValue::BolderFontWeightValue:
            return String::fromUTF8("bolder");
        case FontWeightValue::LighterFontWeightValue:
            return String::fromUTF8("lighter");
        case FontWeightValue::OneHundredFontWeightValue:
            return String::fromUTF8("100");
        case FontWeightValue::TwoHundredsFontWeightValue:
            return String::fromUTF8("200");
        case FontWeightValue::ThreeHundredsFontWeightValue:
            return String::fromUTF8("300");
        case FontWeightValue::FourHundredsFontWeightValue:
            return String::fromUTF8("400");
        case FontWeightValue::FiveHundredsFontWeightValue:
            return String::fromUTF8("500");
        case FontWeightValue::SixHundredsFontWeightValue:
            return String::fromUTF8("600");
        case FontWeightValue::SevenHundredsFontWeightValue:
            return String::fromUTF8("700");
        case FontWeightValue::EightHundredsFontWeightValue:
            return String::fromUTF8("800");
        case FontWeightValue::NineHundredsFontWeightValue:
            return String::fromUTF8("900");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::FontKerningValueKind:
        switch (fontKerningValue()) {
        case FontKerningValue::FontKerningAutoValue:
            return String::fromUTF8("auto");
        case FontKerningValue::FontKerningNormalValue:
            return String::fromUTF8("normal");
        case FontKerningValue::FontKerningNoneValue:
            return String::fromUTF8("none");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::WordWrapValueKind:
        switch (wordWrapValue()) {
        case WordWrapValue::NormalWordWrapValue:
            return String::fromUTF8("normal");
        case WordWrapValue::BreakWordWordWrapValue:
            return String::fromUTF8("break-word");
        case WordWrapValue::AnywhereWordWrapValue:
            return String::fromUTF8("anywhere");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::BorderStyleValueKind:
        switch (borderStyleValue()) {
        case BorderStyleValue::NoneBorderStyleValue:
            return String::fromUTF8("none");
        case BorderStyleValue::HiddenBorderStyleValue:
            return String::fromUTF8("hidden");
        case BorderStyleValue::SolidBorderStyleValue:
            return String::fromUTF8("solid");
        case BorderStyleValue::DashedBorderStyleValue:
            return String::fromUTF8("dashed");
        case BorderStyleValue::DottedBorderStyleValue:
            return String::fromUTF8("dotted");
        case BorderStyleValue::InsetBorderStyleValue:
            return String::fromUTF8("inset");
        case BorderStyleValue::OutsetBorderStyleValue:
            return String::fromUTF8("outset");
        case BorderStyleValue::DoubleBorderStyleValue:
            return String::fromUTF8("double");
        case BorderStyleValue::GrooveBorderStyleValue:
            return String::fromUTF8("groove");
        case BorderStyleValue::RidgeBorderStyleValue:
            return String::fromUTF8("ridge");
        case BorderStyleValue::AutoBorderStyleValue:
            return String::fromUTF8("auto");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::BorderWidthValueKind:
        switch (borderWidthValue()) {
        case BorderWidthValue::ThinBorderWidthValue:
            return String::fromUTF8("thin");
        case BorderWidthValue::MediumBorderWidthValue:
            return String::fromUTF8("medium");
        case BorderWidthValue::ThickBorderWidthValue:
            return String::fromUTF8("thick");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::BorderImageRepeatValueKind:
        switch (borderImageRepeatValue()) {
        case BorderImageRepeatValue::StretchValue:
            return String::fromUTF8("stretch");
        case BorderImageRepeatValue::RepeatValue:
            return String::fromUTF8("repeat");
        case BorderImageRepeatValue::RoundValue:
            return String::fromUTF8("round");
        case BorderImageRepeatValue::SpaceValue:
            return String::fromUTF8("space");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::OverflowValueKind:
        switch (overflowValue()) {
        case OverflowValue::VisibleOverflow:
            return String::fromUTF8("visible");
        case OverflowValue::ClipOverflow:
            return String::fromUTF8("clip");
        case OverflowValue::HiddenOverflow:
            return String::fromUTF8("hidden");
        case OverflowValue::AutoOverflow:
            return String::fromUTF8("auto");
        case OverflowValue::ScrollOverflow:
            return String::fromUTF8("scroll");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::TextDecorationLineValueKind:
        switch (textDecorationLineValue()) {
        case TextDecorationLineValue::NoneTextDecorationLineValue:
            return String::fromUTF8("none");
        case TextDecorationLineValue::UnderlineTextDecorationLineValue:
            return String::fromUTF8("underline");
        case TextDecorationLineValue::OverlineTextDecorationLineValue:
            return String::fromUTF8("overline");
        case TextDecorationLineValue::LineThroughTextDecorationLineValue:
            return String::fromUTF8("line-through");
        case TextDecorationLineValue::BlinkTextDecorationLineValue:
            return String::fromUTF8("blink");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::TextDecorationStyleValueKind:
        switch (textDecorationStyleValue()) {
        case TextDecorationStyleValue::SolidTextDecorationStyleValue:
            return String::fromUTF8("solid");
        case TextDecorationStyleValue::DoubleTextDecorationStyleValue:
            return String::fromUTF8("double");
        case TextDecorationStyleValue::DottedTextDecorationStyleValue:
            return String::fromUTF8("dotted");
        case TextDecorationStyleValue::DashedTextDecorationStyleValue:
            return String::fromUTF8("dashed");
        case TextDecorationStyleValue::WavyTextDecorationStyleValue:
            return String::fromUTF8("wavy");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::TextUnderlinePositionValueKind:
        switch (textUnderlinePositionValue()) {
        case TextUnderlinePositionValue::AutoTextUnderlinePositionValue:
            return String::fromUTF8("auto");
        case TextUnderlinePositionValue::UnderTextUnderlinePositionValue:
            return String::fromUTF8("under");
        case TextUnderlinePositionValue::LeftTextUnderlinePositionValue:
            return String::fromUTF8("left");
        case TextUnderlinePositionValue::RightTextUnderlinePositionValue:
            return String::fromUTF8("right");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::ContentVisibilityValueKind:
        switch (contentVisibilityValue()) {
        case ContentVisibilityValue::VisibleContentVisibilityValue:
            return String::fromUTF8("visible");
        case ContentVisibilityValue::AutoContentVisibilityValue:
            return String::fromUTF8("auto");
        case ContentVisibilityValue::HiddenContentVisibilityValue:
            return String::fromUTF8("hidden");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::ResizeValueKind:
        switch (resizeValue()) {
        case ResizeValue::NoneResizeValue:
            return String::fromUTF8("none");
        case ResizeValue::BothResizeValue:
            return String::fromUTF8("both");
        case ResizeValue::HorizontalResizeValue:
            return String::fromUTF8("horizontal");
        case ResizeValue::VerticalResizeValue:
            return String::fromUTF8("vertical");
        case ResizeValue::BlockResizeValue:
            return String::fromUTF8("block");
        case ResizeValue::InlineResizeValue:
            return String::fromUTF8("inline");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::VisibilityValueKind:
        switch (visibilityValue()) {
        case VisibilityValue::VisibleVisibilityValue:
            return String::fromUTF8("visible");
        case VisibilityValue::CollapseVisibilityValue:
            return String::fromUTF8("collapse");
        case VisibilityValue::HiddenVisibilityValue:
            return String::fromUTF8("hidden");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::ImageRenderingValueKind:
        switch (imageRenderingValue()) {
        case ImageRenderingValue::ImageRenderingAutoValue:
            return String::fromUTF8("auto");
        case ImageRenderingValue::ImageRenderingPixelatedValue:
            return String::fromUTF8("pixelated");
        case ImageRenderingValue::ImageRenderingCrispEdgesValue:
            return String::fromUTF8("crisp-edges");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::UnicodeBidiValueKind:
        switch (unicodeBidiValue()) {
        case NormalUnicodeBidiValue:
            return String::fromUTF8("normal");
        case EmbedUnicodeBidiValue:
            return String::fromUTF8("embed");
        case IsolateUnicodeBidiValue:
            return String::fromUTF8("isolate");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::TransformFunctions:
        return transformValue()->toString();
    case CSSStyleValuePair::ValueKind::ValueListKind: {
        ValueList* list = multiValue();
        return list->toString();
    }
    case CSSStyleValuePair::ValueKind::ValuePairKind: {
        return pairValue()->toString();
    }
    case CSSStyleValuePair::ValueKind::CSSPropertyNameValueKind:
        return CSSPropertyHelper::toGCString(cssPropertyNameValue());
    case CSSStyleValuePair::ValueKind::Time:
        return timeValue().toString();
    case CSSStyleValuePair::ValueKind::TimingFunctionValueKind:
        switch (timingFunctionValue()) {
        case TimingFunctionEaseValue:
            return String::fromUTF8("ease");
        case TimingFunctionLinearValue:
            return String::fromUTF8("linear");
        case TimingFunctionEaseInValue:
            return String::fromUTF8("ease-in");
        case TimingFunctionEaseOutValue:
            return String::fromUTF8("ease-out");
        case TimingFunctionEaseInOutValue:
            return String::fromUTF8("ease-in-out");
        case TimingFunctionStepStartValue:
            return String::fromUTF8("step-start");
        case TimingFunctionStepEndValue:
            return String::fromUTF8("step-end");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::AnimationDirectionValueKind:
        switch (animationDirectionValue()) {
        case AnimationDirectionValue::Normal:
            return String::fromUTF8("normal");
        case AnimationDirectionValue::Reverse:
            return String::fromUTF8("reverse");
        case AnimationDirectionValue::Alternate:
            return String::fromUTF8("alternate");
        case AnimationDirectionValue::AlternateReverse:
            return String::fromUTF8("alternate-reverse");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::AnimationPlayStateValueKind:
        switch (animationPlayStateValue()) {
        case AnimationPlayStateValue::Running:
            return String::fromUTF8("running");
        case AnimationPlayStateValue::Paused:
            return String::fromUTF8("paused");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::AnimationFillModeValueKind:
        switch (animationFillModeValue()) {
        case AnimationFillModeValue::None:
            return String::fromUTF8("none");
        case AnimationFillModeValue::Forwards:
            return String::fromUTF8("forwards");
        case AnimationFillModeValue::Backwards:
            return String::fromUTF8("backwards");
        case AnimationFillModeValue::Both:
            return String::fromUTF8("both");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::BoxSizingValueKind:
        switch (boxSizingValue()) {
        case ContentBoxBoxSizingValue:
            return String::fromUTF8("content-box");
        case BorderBoxBoxSizingValue:
            return String::fromUTF8("border-box");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::BoxOrientValueKind:
        switch (boxOrientValue()) {
        case BoxOrientValue::HorizontalBoxOrientValue:
            return String::fromUTF8("horizontal");
        case BoxOrientValue::VerticalBoxOrientValue:
            return String::fromUTF8("vertical");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
            break;
        }
        break;
    case CSSStyleValuePair::ValueKind::FlexDirectionValueKind:
        switch (flexDirectionValue()) {
        case RowFlexDirectionValue:
            return String::fromUTF8("row");
        case RowReverseFlexDirectionValue:
            return String::fromUTF8("row-reverse");
        case ColumnFlexDirectionValue:
            return String::fromUTF8("column");
        case ColumnReverseFlexDirectionValue:
            return String::fromUTF8("column-reverse");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::FlexWrapValueKind:
        switch (flexWrapValue()) {
        case NoWrapFlexWrapValue:
            return String::fromUTF8("nowrap");
        case WrapFlexWrapValue:
            return String::fromUTF8("wrap");
        case WrapReverseFlexWrapValue:
            return String::fromUTF8("wrap-reverse");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::JustifyContentValueKind:
        switch (justifyContentValue()) {
        case NormalJustifyContentValue:
            return String::fromUTF8("normal");
        case FlexStartJustifyContentValue:
            return String::fromUTF8("flex-start");
        case FlexEndJustifyContentValue:
            return String::fromUTF8("flex-end");
        case StartJustifyContentValue:
            return String::fromUTF8("start");
        case CenterJustifyContentValue:
            return String::fromUTF8("center");
        case EndJustifyContentValue:
            return String::fromUTF8("end");
        case SpaceBetweenJustifyContentValue:
            return String::fromUTF8("space-between");
        case SpaceAroundJustifyContentValue:
            return String::fromUTF8("space-around");
        case StretchJustifyContentValue:
            return String::fromUTF8("stretch");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::AlignItemValueKind:
        switch (alignItemValue()) {
        case FlexStartAlignItemValue:
            return String::fromUTF8("flex-start");
        case FlexEndAlignItemValue:
            return String::fromUTF8("flex-end");
        case StartAlignItemValue:
            return String::fromUTF8("start");
        case CenterAlignItemValue:
            return String::fromUTF8("center");
        case EndAlignItemValue:
            return String::fromUTF8("end");
        case BaselineAlignItemValue:
            return String::fromUTF8("baseline");
        case StretchAlignItemValue:
            return String::fromUTF8("stretch");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::AlignContentValueKind:
        switch (alignContentValue()) {
        case FlexStartAlignContentValue:
            return String::fromUTF8("flex-start");
        case FlexEndAlignContentValue:
            return String::fromUTF8("flex-end");
        case SpaceBetweenAlignContentValue:
            return String::fromUTF8("space-between");
        case SpaceAroundAlignContentValue:
            return String::fromUTF8("space-around");
        case StretchAlignContentValue:
            return String::fromUTF8("stretch");
        case CenterAlignContentValue:
            return String::fromUTF8("center");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::FlexBasisValueKind:
        switch (flexBasisValue()) {
        case AutoFlexBasisValue:
            return String::fromUTF8("auto");
        case ContentFlexBasisValue:
            return String::fromUTF8("content");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::TableLayoutValueKind:
        switch (tableLayoutValue()) {
        case TableLayoutValue::AutoTableLayoutValue:
            return String::fromUTF8("auto");
        case TableLayoutValue::FixedTableLayoutValue:
            return String::fromUTF8("fixed");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::FillRuleValueKind:
        switch (fillRuleValue()) {
        case FillRuleNonZero:
            return String::fromUTF8("nonzero");
        case FillRuleEvenOdd:
            return String::fromUTF8("evenodd");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::FontFaceSrcDataValueKind:
        return fontFaceSrcDataValue()->toString();
    case CSSStyleValuePair::ValueKind::ListStylePositionValueKind:
        switch (listStylePositionValue()) {
        case ListStylePositionOutside:
            return String::fromUTF8("outside");
        case ListStylePositionInside:
            return String::fromUTF8("inside");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::RectValueKind:
        if (m_valueKind == CSSStyleValuePair::ValueKind::RectValueKind) {
            return clip()->toString();
        }
        return String::fromUTF8("auto");
    case CSSStyleValuePair::ValueKind::ClipPathShapeValueKind:
        return clipPathShape()->toString();
    case CSSStyleValuePair::ValueKind::BorderCollapseValueKind:
        switch (borderCollapseValue()) {
        case SeparateBorderCollapseValue:
            return String::fromUTF8("separate");
        case CollapseBorderCollapseValue:
            return String::fromUTF8("collapse");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::CaptionSideValueKind:
        switch (captionSideValue()) {
        case TopCaptionSideValue:
            return String::fromUTF8("top");
        case BottomCaptionSideValue:
            return String::fromUTF8("bottom");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::EmptyCellsValueKind:
        switch (emptyCellsValue()) {
        case ShowEmptyCellsValue:
            return String::fromUTF8("show");
        case HideEmptyCellsValue:
            return String::fromUTF8("hide");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::ScrollMarkerGroupValueKind:
        switch (scrollMarkerGroupValue()) {
        case NoneScrollMarkerGroupValue:
            return String::fromUTF8("none");
        case BeforeScrollMarkerGroupValue:
            return String::fromUTF8("before");
        case AfterScrollMarkerGroupValue:
            return String::fromUTF8("after");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::ContainerTypeValueKind:
        switch (containerTypeValue()) {
        case NormalContainerTypeValue:
            return String::fromUTF8("normal");
        case SizeContainerTypeValue:
            return String::fromUTF8("size");
        case InlineSizeContainerTypeValue:
            return String::fromUTF8("inline-size");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::UserSelectValueKind:
        switch (userSelectValue()) {
        case NoneUserSelectValue:
            return String::fromUTF8("none");
        case TextUserSelectValue:
            return String::fromUTF8("text");
        case ContainUserSelectValue:
            return String::fromUTF8("contain");
        case AllUserSelectValue:
            return String::fromUTF8("all");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::HyphensValueKind:
        switch (hyphensValue()) {
        case NoneHyphensValue:
            return String::fromUTF8("none");
        case ManualHyphensValue:
            return String::fromUTF8("manual");
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::ValueKind::LineBreakValueKind:
        switch (lineBreakValue()) {
        case AutoLineBreakValue:
            return String::fromUTF8("auto");
        case LooseLineBreakValue:
            return String::fromUTF8("loose");
        case NormalLineBreakValue:
            return String::fromUTF8("normal");
        case StrictLineBreakValue:
            return String::fromUTF8("strict");
        case AnywhereLineBreakValue:
            return String::fromUTF8("anywhere");
        }
        break;
    case CSSStyleValuePair::ValueKind::WordBreakValueKind:
        switch (wordBreakValue()) {
        case NormalWordBreakValue:
            return String::fromUTF8("normal");
        case BreakAllWordBreakValue:
            return String::fromUTF8("break-all");
        case KeepAllWordBreakValue:
            return String::fromUTF8("keep-all");
        case BreakWordWordBreakValue:
            return String::fromUTF8("break-word");
        }
        break;
    case CSSStyleValuePair::ValueKind::AppearanceValueKind:
        switch (appearanceValue()) {
        case AutoAppearanceValue:
            return String::fromUTF8("auto");
        case NoneAppearanceValue:
            return String::fromUTF8("none");
        }
        break;
    case CSSStyleValuePair::ValueKind::GridTemplateUnits:
        return GridTrackSize::toStringWithGridLengths(gridTemplateUnits());
    case CSSStyleValuePair::ValueKind::GridTemplateAreasValueKind:
        return gridTemplateAreas()->toString();
    case CSSStyleValuePair::ValueKind::CounterFunctionValueKind:
        return counterFunctionValue()->toString();
    case CSSStyleValuePair::ValueKind::PendingInsetShorthand:
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    case CSSStyleValuePair::ValueKind::VarFunctionValueKind:
        return pendingInsetShorthand() == Unknown ? varFunctionValue()
                                                  : String::emptyString;
    case CSSStyleValuePair::ValueKind::TextOverflowValueKind: {
        auto value = textOverflowValue();
        if (value.hasClipValue()) {
            return String::fromUTF8("clip");
        } else if (value.hasEllipsisValue()) {
            return String::fromUTF8("ellipsis");
        } else if (value.hasStringValue()) {
            StringBuilder builder;
            builder.appendString("\"");
            builder.appendString(value.stringValue());
            builder.appendString("\"");
            return builder.finalize();
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    }
    case CSSStyleValuePair::ValueKind::GradientValueKind:
        return gradientValue()->toString();
    case CSSStyleValuePair::ValueKind::WidthHeightKeywordValueKind:
        switch (widthHeightKeywordValue()) {
        case AvailableValue:
            return String::fromUTF8("available");
        case MinContentValue:
            return String::fromUTF8("min-content");
        case MaxContentValue:
            return String::fromUTF8("max-content");
        case FitContentValue:
            return String::fromUTF8("fit-content");
        }
        break;
    case CSSStyleValuePair::ValueKind::QuoteValueKind:
        switch (quoteValue()) {
        case OpenQuoteValue:
            return String::fromUTF8("open-quote");
        case CloseQuoteValue:
            return String::fromUTF8("close-quote");
        case NoOpenQuoteValue:
            return String::fromUTF8("no-open-quote");
        case NoCloseQuoteValue:
            return String::fromUTF8("no-close-quote");
        }
        break;
    case CSSStyleValuePair::ValueKind::ColumnSpanValueKind:
        if (columnSpanValue() == AllColumnSpanValue) {
            return String::fromUTF8("all");
        }
        return String::fromUTF8("none");
    case CSSStyleValuePair::ValueKind::ColumnFillValueKind:
        switch (columnFillValue()) {
        case BalanceColumnFillValue:
            return String::fromUTF8("balance");
        case AutoColumnFillValue:
            return String::fromUTF8("auto");
        case BalanceAllColumnFillValue:
            return String::fromUTF8("balance-all");
        }
        break;
    case CSSStyleValuePair::ValueKind::BreakValueKind:
        return String::createASCIIString(breakValueNames[breakValue()],
                                         strlen(breakValueNames[breakValue()]));
    case CSSStyleValuePair::ValueKind::BoxDecorationBreakValueKind:
        switch (boxDecorationBreakValue()) {
        case CloneBoxDecorationBreakValue:
            return String::fromUTF8("clone");
        case SliceBoxDecorationBreakValue:
            return String::fromUTF8("slice");
        }
        break;

    case CSSStyleValuePair::ValueKind::PathFunctionValueKind: {
        StringBuilder builder;
        builder.appendString("path(\"");
        builder.appendString(pathFunctionValue());
        builder.appendString("\")");
        return builder.finalize();
    }
    case CSSStyleValuePair::ValueKind::FilterFunctionValueKind:
        STARFISH_ASSERT(filterFunctionValue());
        return filterFunctionValue()->toString();
    case CSSStyleValuePair::ValueKind::TimingFunctionPointerKind:
        STARFISH_ASSERT(timingFunctionPointerValue());
        return timingFunctionPointerValue()->toString();
    case CSSStyleValuePair::ValueKind::MaskTypeValueKind:
        switch (maskTypeValue()) {
        case MaskTypeValue::LuminanceMaskTypeValue:
            return String::fromUTF8("luminance");
        case MaskTypeValue::AlphaMaskTypeValue:
            return String::fromUTF8("alpha");
        }
        break;
    case CSSStyleValuePair::ValueKind::CompositingOperatorValueKind:
        switch (compositingOperatorValue()) {
        case CompositingOperatorValue::AddCompositingOperatorValue:
            return String::fromUTF8("add");
        case CompositingOperatorValue::SubtractCompositingOperatorValue:
            return String::fromUTF8("subtract");
        case CompositingOperatorValue::IntersectCompositingOperatorValue:
            return String::fromUTF8("intersect");
        case CompositingOperatorValue::ExcludeCompositingOperatorValue:
            return String::fromUTF8("exclude");
        }
        break;
    case CSSStyleValuePair::ValueKind::StrokeLineCapValueKind:
        return strokeLineCapToString(strokeLineCap());
    case CSSStyleValuePair::ValueKind::StrokeLineJoinValueKind:
        return strokeLineJoinToString(strokeLineJoin());
    case CSSStyleValuePair::ValueKind::AnimateMotionValueKind:
        break;
    }

    STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
}

void ValueList::pushBack(const CSSStyleValuePair& value)
{
    // The argument can refer to a slot invalidated when the vector grows.
    CSSStyleValuePair item(value);
    GCAtomicVector<CSSStyleValuePair>::pushBack(item);
    item.rootPointerValue(m_pointerRooter);
}

} // namespace Starfish
