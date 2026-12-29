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

static FontWeightValue lighterWeight(FontWeightValue weight)
{
    return StyleUtil::lighterWeight(weight);
}

static FontWeightValue bolderWeight(FontWeightValue weight)
{
    return StyleUtil::bolderWeight(weight);
}

static const int strictFontSizeTable[8][8] = {
    { 9, 9, 9, 9, 11, 14, 18, 27 },    { 9, 9, 9, 10, 12, 15, 20, 30 },
    { 9, 9, 10, 11, 13, 17, 22, 33 },  { 9, 9, 10, 12, 14, 18, 24, 36 },
    { 9, 10, 12, 13, 16, 20, 26, 39 }, // fixed font default (13)
    { 9, 10, 12, 14, 17, 21, 28, 42 }, { 9, 10, 13, 15, 18, 23, 30, 45 },
    { 9, 10, 13, 16, 18, 24, 32, 48 } // proportional font default (16)
};

static const int fontSizeTableMax = 16;
static const int fontSizeTableMin = 9;

static Length parseAbsoluteFontSize(int col, float mediumSize)
{
    int row = 0;
    if (mediumSize >= fontSizeTableMin && mediumSize <= fontSizeTableMax) {
        row = mediumSize - fontSizeTableMin;
    }

    return Length(Length::Fixed, strictFontSizeTable[row][col]);
}

// Builds `calc(100% - offset)` for an offset measured from the right/bottom
// edge. Yields no value when the offset is neither a length, a percentage nor
// a calc (e.g. a still unresolved var()), so the caller keeps its default
// instead of reading the value union through the wrong member.
static Optional<Length> farSideOffsetToLength(const CSSStyleValuePair& offset)
{
    CSSStyleValuePair::ValueKind kind = offset.valueKind();
    CalcTerm* term1 = new CalcTerm();
    if (kind == CSSStyleValuePair::ValueKind::Length) {
        term1->appendValue(CalcValue(offset.cssLengthValue()));
    } else if (kind == CSSStyleValuePair::ValueKind::Percentage) {
        term1->appendValue(CalcValue(offset.percentageValue(), true));
    } else if (kind == CSSStyleValuePair::ValueKind::CalcValueKind) {
        term1->appendValue(CalcValue(offset.calcValue()));
    } else {
        return Optional<Length>();
    }
    term1->appendValue(true, CalcValue(-1.0f, false));

    CalcTerm* term2 = new CalcTerm();
    term2->appendValue(CalcValue(1.0f, true));

    CalcData* calcData = new CalcData();
    calcData->appendTerm(term1);
    calcData->appendTerm(term2);
    return Length(calcData);
}

// A content-based sizing keyword as a length; `available` is the initial
// value.
static Length sizingKeywordLength(WidthHeightKeywordValue keyword)
{
    switch (keyword) {
    case WidthHeightKeywordValue::MinContentValue:
        return Length(Length::Type::MinContent);
    case WidthHeightKeywordValue::MaxContentValue:
        return Length(Length::Type::MaxContent);
    case WidthHeightKeywordValue::FitContentValue:
        return Length(Length::Type::FitContent);
    default:
        return Length();
    }
}

static Optional<Length> resolvePosition(const CSSStyleValuePair& value,
                                        SideValue nearSide, SideValue farSide)
{
    switch (value.valueKind()) {
    case CSSStyleValuePair::Initial:
    case CSSStyleValuePair::Unset:
        return Length(Length::Percent, 0);
    case CSSStyleValuePair::SideValueKind: {
        SideValue side = value.sideValue();
        if (side == nearSide) {
            return Length(Length::Percent, 0);
        }
        if (side == farSide) {
            return Length(Length::Percent, 1);
        }
        if (side == SideValue::CenterSideValue) {
            return Length(Length::Percent, 0.5f);
        }
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }
    case CSSStyleValuePair::ValuePairKind: {
        const auto& side = value.pairValue()->first();
        const auto& offset = value.pairValue()->second();
        STARFISH_ASSERT(side.valueKind() == CSSStyleValuePair::SideValueKind);
        STARFISH_ASSERT(offset.valueKind() == CSSStyleValuePair::Length ||
                        offset.valueKind() == CSSStyleValuePair::Percentage ||
                        offset.valueKind() == CSSStyleValuePair::CalcValueKind);
        if (side.sideValue() == nearSide) {
            return LengthUtil::convertValueToLength(offset);
        }
        STARFISH_ASSERT(side.sideValue() == farSide);
        return farSideOffsetToLength(offset);
    }
    default: {
        return LengthUtil::convertValueToLength(value).valueOr(
            Length(Length::Percent, 0));
    }
    }
}

static void setLayerPosition(ComputedStyle* style,
                             const CSSStyleValuePair& value, uint32_t layer,
                             SideValue nearSide, SideValue farSide,
                             void (ComputedStyle::*setter)(Length, uint32_t))
{
    if (value.valueKind() == CSSStyleValuePair::ValueListKind) {
        auto* list = value.multiValue();
        for (uint32_t i = 0; i < list->size(); ++i) {
            setLayerPosition(style, (*list)[i], i, nearSide, farSide, setter);
        }
    } else {
        auto length = resolvePosition(value, nearSide, farSide);
        if (length.hasValue()) {
            (style->*setter)(length.getValue(), layer);
        }
    }
}

static Length insetLength(ComputedStyle* style, CSSStyleValuePair::KeyKind key)
{
    using Key = CSSStyleValuePair::KeyKind;
    switch (key) {
    case Key::Top:
        return style->top();
    case Key::Right:
        return style->right();
    case Key::Bottom:
        return style->bottom();
    case Key::Left:
        return style->left();
    default:
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }
}

bool StyleResolver::isAffectedByAll(CSSStyleValuePair::KeyKind key)
{
    using Key = CSSStyleValuePair::KeyKind;
    // The physical inset longhands are set last by 'all' (CSS Logical 1).
    return key != Key::Unknown && key != Key::All && key != Key::Direction &&
           key != Key::UnicodeBidi && key != Key::CustomProperty &&
           !CSSStyleValuePair::isLogicalInsetLonghand(key);
}

void StyleResolver::applyAllProperty(Element* element,
                                     CSSStyleValuePair::ValueKind valueKind,
                                     ResourceURL* origin, ComputedStyle*& style,
                                     ComputedStyle* parentStyle,
                                     bool isImportant)
{
    STARFISH_ASSERT(element);
    STARFISH_ASSERT(origin);
    STARFISH_ASSERT(parentStyle);
    for (size_t i = CSSStyleValuePair::KeyKind::Unknown + 1;
         i < CSSStyleValuePair::KeyKind::KeyKindSize; i++) {
        CSSStyleValuePair::KeyKind keyKind =
            static_cast<CSSStyleValuePair::KeyKind>(i);
        if (isAffectedByAll(keyKind)) {
            CSSStyleValuePair p;
            p.setKeyKind(keyKind);
            p.setValueKind(valueKind);
            p.setFlagImportant(isImportant);
            applyProperty(element, p, origin, style, parentStyle, isImportant);
        }
    }
}

static void applyTransitionProperty(Element* element, ComputedStyle* style,
                                    ComputedStyle* parentStyle,
                                    const CSSStyleValuePair& item, size_t layer)
{
    STARFISH_ASSERT(element != nullptr);
    STARFISH_ASSERT(style != nullptr);
    STARFISH_ASSERT(parentStyle != nullptr);

    switch (item.valueKind()) {
    case CSSStyleValuePair::Initial:
    case CSSStyleValuePair::Unset:
        style->setTransitionProperty(CSSStyleValuePair::KeyKind::All, layer);
        break;
    case CSSStyleValuePair::Inherit:
        parentStyle->markSomeNonInheritMemberExplicitlyInherited(
            item.keyKind());
        STARFISH_ASSERT(layer == 0);
        style->setTransitionProperty(parentStyle->transitionProperty());
        break;
    case CSSStyleValuePair::CSSPropertyNameValueKind:
        style->setTransitionProperty(item.cssPropertyNameValue(), layer);
        break;
    default:
        STARFISH_UNSUPPORTED("css property: transition with %d",
                             item.valueKind());
    }
}

static void applyTransitionDuration(Element* element, ComputedStyle* style,
                                    ComputedStyle* parentStyle,
                                    const CSSStyleValuePair& item, size_t layer)
{
    STARFISH_ASSERT(element != nullptr);
    STARFISH_ASSERT(style != nullptr);
    STARFISH_ASSERT(parentStyle != nullptr);

    switch (item.valueKind()) {
    case CSSStyleValuePair::Initial:
    case CSSStyleValuePair::Unset:
        style->setTransitionDuration(CSSTime(0), layer);
        break;
    case CSSStyleValuePair::Inherit:
        parentStyle->markSomeNonInheritMemberExplicitlyInherited(
            item.keyKind());
        STARFISH_ASSERT(layer == 0);
        style->setTransitionDuration(parentStyle->transitionDuration());
        break;
    case CSSStyleValuePair::Time:
        style->setTransitionDuration(item.timeValue(), layer);
        break;
    case CSSStyleValuePair::CalcValueKind: {
        CalcData* calcData = item.calcValue();
        CalcValueType type = calcData->calcValueType();
        if (type.isTime()) {
            style->setTransitionDuration(calcData->timeValue(), layer);
        } else {
            style->setTransitionDuration(CSSTime(0), layer);
        }
        break;
    }
    default:
        STARFISH_UNSUPPORTED("css property: transition-duration with %d",
                             item.valueKind());
    }
}

static void applyTransitionTimingFunction(Element* element,
                                          ComputedStyle* style,
                                          ComputedStyle* parentStyle,
                                          const CSSStyleValuePair& item,
                                          size_t layer)
{
    STARFISH_ASSERT(element != nullptr);
    STARFISH_ASSERT(style != nullptr);
    STARFISH_ASSERT(parentStyle != nullptr);

    switch (item.valueKind()) {
    case CSSStyleValuePair::Initial:
    case CSSStyleValuePair::Unset:
        style->setTransitionTimingFunction(TimingFunctionEaseValue, layer);
        break;
    case CSSStyleValuePair::Inherit:
        parentStyle->markSomeNonInheritMemberExplicitlyInherited(
            item.keyKind());
        STARFISH_ASSERT(layer == 0);
        style->setTransitionTimingFunction(
            parentStyle->transitionTimingFunction());
        break;
    case CSSStyleValuePair::TimingFunctionValueKind:
        style->setTransitionTimingFunction(item.timingFunctionValue(), layer);
        break;
    case CSSStyleValuePair::TimingFunctionPointerKind:
        style->setTransitionTimingFunction(item.timingFunctionPointerValue(),
                                           layer);
        break;
    default:
        STARFISH_UNSUPPORTED("css property: transition-timing-function with %d",
                             item.valueKind());
    }
}

static void applyTransitionDelay(Element* element, ComputedStyle* style,
                                 ComputedStyle* parentStyle,
                                 const CSSStyleValuePair& item, size_t layer)
{
    STARFISH_ASSERT(element != nullptr);
    STARFISH_ASSERT(style != nullptr);
    STARFISH_ASSERT(parentStyle != nullptr);

    switch (item.valueKind()) {
    case CSSStyleValuePair::Initial:
    case CSSStyleValuePair::Unset:
        style->setTransitionDelay(CSSTime(0), layer);
        break;
    case CSSStyleValuePair::Inherit:
        parentStyle->markSomeNonInheritMemberExplicitlyInherited(
            item.keyKind());
        STARFISH_ASSERT(layer == 0);
        style->setTransitionDelay(parentStyle->transitionDelay());
        break;
    case CSSStyleValuePair::Time:
        style->setTransitionDelay(item.timeValue(), layer);
        break;
    case CSSStyleValuePair::CalcValueKind: {
        CalcData* calcData = item.calcValue();
        CalcValueType type = calcData->calcValueType();
        if (type.isTime()) {
            style->setTransitionDelay(calcData->timeValue(), layer);
        } else {
            style->setTransitionDelay(CSSTime(0), layer);
        }
        break;
    }
    default:
        STARFISH_UNSUPPORTED("css property: transition-delay with %d",
                             item.valueKind());
    }
}

static void applyAnimationName(Element* element, ComputedStyle* style,
                               ComputedStyle* parentStyle,
                               const CSSStyleValuePair& item, size_t index)
{
    STARFISH_ASSERT(element != nullptr);
    STARFISH_ASSERT(style != nullptr);
    STARFISH_ASSERT(parentStyle != nullptr);

    switch (item.valueKind()) {
    case CSSStyleValuePair::Initial:
    case CSSStyleValuePair::Unset:
        style->setAnimationName(String::fromUTF8("none"), index);
        break;
    case CSSStyleValuePair::Inherit:
        parentStyle->markSomeNonInheritMemberExplicitlyInherited(
            item.keyKind());
        style->setAnimationName(parentStyle->animationName(), index);
        break;
    case CSSStyleValuePair::StringValueKind:
        style->setAnimationName(item.stringValue(), index);
        break;
    default:
        STARFISH_UNSUPPORTED("css property: animation-name with %d",
                             item.valueKind());
    }
}

static void applyAnimationDuration(Element* element, ComputedStyle* style,
                                   ComputedStyle* parentStyle,
                                   const CSSStyleValuePair& item, size_t index)
{
    STARFISH_ASSERT(element != nullptr);
    STARFISH_ASSERT(style != nullptr);
    STARFISH_ASSERT(parentStyle != nullptr);

    switch (item.valueKind()) {
    case CSSStyleValuePair::Initial:
    case CSSStyleValuePair::Unset:
        style->setAnimationDuration(CSSTime(0), index);
        break;
    case CSSStyleValuePair::Inherit:
        parentStyle->markSomeNonInheritMemberExplicitlyInherited(
            item.keyKind());
        style->setAnimationDuration(parentStyle->animationDuration(), index);
        break;
    case CSSStyleValuePair::Time:
        style->setAnimationDuration(item.timeValue(), index);
        break;
    case CSSStyleValuePair::CalcValueKind: {
        CalcData* calcData = item.calcValue();
        CalcValueType type = calcData->calcValueType();
        if (type.isTime() == true) {
            style->setAnimationDuration(calcData->timeValue(), index);
        } else {
            style->setAnimationDuration(CSSTime(0), index);
        }
        break;
    }
    default:
        STARFISH_UNSUPPORTED("css property: animation-duration with %d",
                             item.valueKind());
    }
}

static void applyAnimationDelay(Element* element, ComputedStyle* style,
                                ComputedStyle* parentStyle,
                                const CSSStyleValuePair& item, size_t index)
{
    STARFISH_ASSERT(element != nullptr);
    STARFISH_ASSERT(style != nullptr);
    STARFISH_ASSERT(parentStyle != nullptr);

    switch (item.valueKind()) {
    case CSSStyleValuePair::Initial:
    case CSSStyleValuePair::Unset:
        style->setAnimationDelay(CSSTime(0), index);
        break;
    case CSSStyleValuePair::Inherit:
        parentStyle->markSomeNonInheritMemberExplicitlyInherited(
            item.keyKind());
        style->setAnimationDelay(parentStyle->animationDelay(), index);
        break;
    case CSSStyleValuePair::Time:
        style->setAnimationDelay(item.timeValue(), index);
        break;
    case CSSStyleValuePair::CalcValueKind: {
        CalcData* calcData = item.calcValue();
        CalcValueType type = calcData->calcValueType();
        if (type.isTime() == true) {
            style->setAnimationDelay(calcData->timeValue(), index);
        } else {
            style->setAnimationDelay(CSSTime(0), index);
        }
        break;
    }
    default:
        STARFISH_UNSUPPORTED("css property: animation-delay with %d",
                             item.valueKind());
    }
}

static void applyAnimationTimingFunction(Element* element, ComputedStyle* style,
                                         ComputedStyle* parentStyle,
                                         const CSSStyleValuePair& item,
                                         size_t index)
{
    STARFISH_ASSERT(element != nullptr);
    STARFISH_ASSERT(style != nullptr);
    STARFISH_ASSERT(parentStyle != nullptr);

    switch (item.valueKind()) {
    case CSSStyleValuePair::Initial:
    case CSSStyleValuePair::Unset:
        style->setAnimationTimingFunction(TimingFunctionEaseValue, index);
        break;
    case CSSStyleValuePair::Inherit:
        parentStyle->markSomeNonInheritMemberExplicitlyInherited(
            item.keyKind());
        style->setAnimationTimingFunction(
            parentStyle->animationTimingFunction(), index);
        break;
    case CSSStyleValuePair::TimingFunctionValueKind:
        style->setAnimationTimingFunction(item.timingFunctionValue(), index);
        break;
    case CSSStyleValuePair::TimingFunctionPointerKind:
        style->setAnimationTimingFunction(item.timingFunctionPointerValue(),
                                          index);
        break;
    default:
        STARFISH_UNSUPPORTED("css property: animation-timing-function with %d",
                             item.valueKind());
    }
}

static void applyAnimationIterationCount(Element* element, ComputedStyle* style,
                                         ComputedStyle* parentStyle,
                                         const CSSStyleValuePair& item,
                                         size_t index)
{
    STARFISH_ASSERT(element != nullptr);
    STARFISH_ASSERT(style != nullptr);
    STARFISH_ASSERT(parentStyle != nullptr);

    switch (item.valueKind()) {
    case CSSStyleValuePair::Initial:
    case CSSStyleValuePair::Unset:
        style->setAnimationIterationCount(1.0, index);
        break;
    case CSSStyleValuePair::Inherit:
        parentStyle->markSomeNonInheritMemberExplicitlyInherited(
            item.keyKind());
        style->setAnimationIterationCount(
            parentStyle->animationIterationCount(), index);
        break;
    case CSSStyleValuePair::Number:
        style->setAnimationIterationCount(item.numberValue(), index);
        break;
    case CSSStyleValuePair::KeywordValueKind:
        // `infinite` is the only keyword of this property.
        style->setAnimationIterationCount(
            std::numeric_limits<float>::infinity(), index);
        break;
    default:
        STARFISH_UNSUPPORTED("css property: animation-iteration-count with %d",
                             item.valueKind());
    }
}

static void applyAnimationDirection(Element* element, ComputedStyle* style,
                                    ComputedStyle* parentStyle,
                                    const CSSStyleValuePair& item, size_t index)
{
    STARFISH_ASSERT(element != nullptr);
    STARFISH_ASSERT(style != nullptr);
    STARFISH_ASSERT(parentStyle != nullptr);

    switch (item.valueKind()) {
    case CSSStyleValuePair::Initial:
    case CSSStyleValuePair::Unset:
        style->setAnimationDirection(AnimationDirectionValue::Normal, index);
        break;
    case CSSStyleValuePair::Inherit:
        parentStyle->markSomeNonInheritMemberExplicitlyInherited(
            item.keyKind());
        style->setAnimationDirection(parentStyle->animationDirect(), index);
        break;
    case CSSStyleValuePair::AnimationDirectionValueKind:
        style->setAnimationDirection(item.animationDirectionValue(), index);
        break;
    default:
        STARFISH_UNSUPPORTED("css property: animation-direction with %d",
                             item.valueKind());
    }
}

static void applyAnimationPlayState(Element* element, ComputedStyle* style,
                                    ComputedStyle* parentStyle,
                                    const CSSStyleValuePair& item, size_t index)
{
    STARFISH_ASSERT(element != nullptr);
    STARFISH_ASSERT(style != nullptr);
    STARFISH_ASSERT(parentStyle != nullptr);

    switch (item.valueKind()) {
    case CSSStyleValuePair::Initial:
    case CSSStyleValuePair::Unset:
        style->setAnimationPlayState(AnimationPlayStateValue::Running, index);
        break;
    case CSSStyleValuePair::Inherit:
        parentStyle->markSomeNonInheritMemberExplicitlyInherited(
            item.keyKind());
        style->setAnimationPlayState(parentStyle->animationPlayState(), index);
        break;
    case CSSStyleValuePair::AnimationPlayStateValueKind:
        style->setAnimationPlayState(item.animationPlayStateValue(), index);
        break;
    default:
        STARFISH_UNSUPPORTED("css property: animation-play-state with %d",
                             item.valueKind());
    }
}

static void applyAnimationFillMode(Element* element, ComputedStyle* style,
                                   ComputedStyle* parentStyle,
                                   const CSSStyleValuePair& item, size_t index)
{
    STARFISH_ASSERT(element != nullptr);
    STARFISH_ASSERT(style != nullptr);
    STARFISH_ASSERT(parentStyle != nullptr);

    switch (item.valueKind()) {
    case CSSStyleValuePair::Initial:
    case CSSStyleValuePair::Unset:
        style->setAnimationFillMode(AnimationFillModeValue::None, index);
        break;
    case CSSStyleValuePair::Inherit:
        parentStyle->markSomeNonInheritMemberExplicitlyInherited(
            item.keyKind());
        style->setAnimationFillMode(parentStyle->animationFillMode(), index);
        break;
    case CSSStyleValuePair::AnimationFillModeValueKind:
        style->setAnimationFillMode(item.animationFillModeValue(), index);
        break;
    default:
        STARFISH_UNSUPPORTED("css property: animation-fill-mode with %d",
                             item.valueKind());
    }
}

void StyleResolver::apply(Element* element,
                          const GCAtomicVector<CSSStyleValuePair>& cssValues,
                          ResourceURL* origin, ComputedStyle* style,
                          ComputedStyle* parentStyle, bool isImportant,
                          CascadeDeclarations* declarations)
{
    STARFISH_ASSERT(element);
    STARFISH_ASSERT(origin);
    STARFISH_ASSERT(style);
    STARFISH_ASSERT(parentStyle);

    auto applyOrCollect = [&](const CSSStyleValuePair& value) {
        if (declarations) {
            declarations->emplace_back(value, origin);
        } else {
            applyProperty(element, value, origin, style, parentStyle,
                          isImportant);
        }
    };

    for (const auto& cssValue : cssValues) {
        if (isImportant != cssValue.flagImportant()) {
            continue;
        }

        if (cssValue.valueKind() ==
            CSSStyleValuePair::ValueKind::VarFunctionValueKind) {
            CSSStyleDeclaration* resolvedDeclaration =
                resolveVarValue(element, cssValue, cssValue.keyKind(),
                                cssValue.flagImportant());
            for (const auto& resolvedCssValues :
                 resolvedDeclaration->cssValues()) {
                if (cssValue.pendingInsetShorthand() ==
                        CSSStyleValuePair::Unknown ||
                    resolvedCssValues.keyKind() == cssValue.keyKind()) {
                    applyOrCollect(resolvedCssValues);
                }
            }
        } else {
            applyOrCollect(cssValue);
        }
    }
}

void StyleResolver::applyProperty(Element* element,
                                  const CSSStyleValuePair& newCssValue,
                                  ResourceURL* origin, ComputedStyle* style,
                                  ComputedStyle* parentStyle, bool isImportant,
                                  Optional<DirectionValue> insetDirection)
{
    STARFISH_ASSERT(element);
    STARFISH_ASSERT(origin);
    STARFISH_ASSERT(style);
    STARFISH_ASSERT(parentStyle);

    // Author-origin revert is resolved before application. In the UA origin
    // there is no earlier origin to roll back to (CSS Cascade 5).
    if (newCssValue.valueKind() == CSSStyleValuePair::Revert) {
        auto unset = newCssValue;
        unset.setValueKind(CSSStyleValuePair::Unset);
        applyProperty(element, unset, origin, style, parentStyle, isImportant,
                      insetDirection);
        return;
    }

    // A declaration that wins the cascade for a color property supersedes a
    // light-dark() that an earlier one deferred for the same property.
    style->clearPendingColor(newCssValue.keyKind());

#define MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED()                \
    if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) { \
        parentStyle->markSomeNonInheritMemberExplicitlyInherited(           \
            newCssValue.keyKind());                                         \
    }

    auto key = newCssValue.keyKind();
    if (CSSStyleValuePair::isLogicalInsetLonghand(key)) {
        key = CSSStyleValuePair::physicalInsetKey(
            key, insetDirection ? insetDirection.value() : style->direction());
    }
    switch (key) {
    case CSSStyleValuePair::KeyKind::Display:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->m_display = parentStyle->m_display;
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->m_display = DisplayValue::InlineDisplayValue;
        } else {
            STARFISH_ASSERT(CSSStyleValuePair::ValueKind::DisplayValueKind ==
                            newCssValue.valueKind());
            style->m_display = newCssValue.displayValue();
        }
        break;
    case CSSStyleValuePair::KeyKind::Position:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->m_position = parentStyle->m_position;
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->m_position = PositionValue::StaticPositionValue;
        } else {
            STARFISH_ASSERT(CSSStyleValuePair::ValueKind::PositionValueKind ==
                            newCssValue.valueKind());
            style->m_position = newCssValue.positionValue();
        }
        break;
    case CSSStyleValuePair::KeyKind::All:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit) ||
            (newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();

            applyAllProperty(element, newCssValue.valueKind(), origin, style,
                             parentStyle, isImportant);
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::Float:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->m_float = parentStyle->m_float;
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->m_float = FloatValue::NoneFloatValue;
        } else {
            STARFISH_ASSERT(CSSStyleValuePair::ValueKind::FloatValueKind ==
                            newCssValue.valueKind());
            style->m_float = newCssValue.floatValue();
        }
        break;
    case CSSStyleValuePair::KeyKind::Clear:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->m_clear = parentStyle->m_clear;
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->m_clear = ClearValue::NoneClearValue;
        } else {
            STARFISH_ASSERT(CSSStyleValuePair::ValueKind::ClearValueKind ==
                            newCssValue.valueKind());
            style->m_clear = newCssValue.clearValue();
        }
        break;
    case CSSStyleValuePair::KeyKind::InlineSize:
    case CSSStyleValuePair::KeyKind::Width:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setWidth(parentStyle->width());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setWidth(Length());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::WidthHeightKeywordValueKind) {
            switch (newCssValue.widthHeightKeywordValue()) {
            case WidthHeightKeywordValue::MinContentValue:
                style->setWidth(Length(Length::Type::MinContent));
                break;
            case WidthHeightKeywordValue::MaxContentValue:
                style->setWidth(Length(Length::Type::MaxContent));
                break;
            case WidthHeightKeywordValue::FitContentValue:
                style->setWidth(Length(Length::Type::FitContent));
                break;
            default:
                break;
            }
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setWidth(length.getValue());
            } else {
                style->setWidth(Length());
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::MaxInlineSize:
    case CSSStyleValuePair::KeyKind::MaxWidth:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setMaxWidth(parentStyle->maxWidth());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setMaxWidth(Length());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::None) {
            style->setMaxWidth(Length());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::WidthHeightKeywordValueKind) {
            switch (newCssValue.widthHeightKeywordValue()) {
            case WidthHeightKeywordValue::MinContentValue:
                style->setMaxWidth(Length(Length::Type::MinContent));
                break;
            case WidthHeightKeywordValue::MaxContentValue:
                style->setMaxWidth(Length(Length::Type::MaxContent));
                break;
            case WidthHeightKeywordValue::FitContentValue:
                style->setMaxWidth(Length(Length::Type::FitContent));
                break;
            default:
                break;
            }
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setMaxWidth(length.getValue());
            } else {
                style->setMaxWidth(Length());
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::MinInlineSize:
    case CSSStyleValuePair::KeyKind::MinWidth:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setMinWidth(parentStyle->minWidth());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setMinWidth(Length());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::WidthHeightKeywordValueKind) {
            switch (newCssValue.widthHeightKeywordValue()) {
            case WidthHeightKeywordValue::MinContentValue:
                style->setMinWidth(Length(Length::Type::MinContent));
                break;
            case WidthHeightKeywordValue::MaxContentValue:
                style->setMinWidth(Length(Length::Type::MaxContent));
                break;
            case WidthHeightKeywordValue::FitContentValue:
                style->setMinWidth(Length(Length::Type::FitContent));
                break;
            default:
                break;
            }

        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setMinWidth(length.getValue());
            } else {
                style->setMinWidth(Length());
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::BlockSize:
    case CSSStyleValuePair::KeyKind::Height:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setHeight(parentStyle->height());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setHeight(Length());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::WidthHeightKeywordValueKind) {
            // css-sizing-3 §3.2: in the block axis the content-based
            // keywords are equivalent to the automatic size.
            if (newCssValue.widthHeightKeywordValue() !=
                WidthHeightKeywordValue::AvailableValue) {
                style->setHeight(Length());
            }
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setHeight(length.getValue());
            } else {
                style->setHeight(Length());
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::MaxBlockSize:
    case CSSStyleValuePair::KeyKind::MaxHeight:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setMaxHeight(parentStyle->maxHeight());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setMaxHeight(Length());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::None) {
            style->setMaxHeight(Length());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::WidthHeightKeywordValueKind) {
            style->setMaxHeight(
                sizingKeywordLength(newCssValue.widthHeightKeywordValue()));
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setMaxHeight(length.getValue());
            } else {
                style->setMaxHeight(Length());
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::MinBlockSize:
    case CSSStyleValuePair::KeyKind::MinHeight:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setMinHeight(parentStyle->minHeight());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setMinHeight(Length());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::WidthHeightKeywordValueKind) {
            style->setMinHeight(
                sizingKeywordLength(newCssValue.widthHeightKeywordValue()));
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setMinHeight(length.getValue());
            } else {
                style->setMinHeight(Length());
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::Color:
        style->m_gotInheritedColor = false;
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->inheritColorFrom(parentStyle);
            style->m_gotInheritedColor = true;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Initial) {
            style->setColor(Unit::Color(0, 0, 0, 255));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::ColorValueKind) {
            style->setColor(newCssValue.colorValue());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::UnresolvedColorValueKind) {
            style->setPendingColor(CSSStyleValuePair::KeyKind::Color,
                                   newCssValue.unresolvedColorValue());
        } else {
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::NamedColorValueKind);
            if (newCssValue.namedColorValue() ==
                NamedColor::NamedColorValue::currentColor) {
                style->inheritColorFrom(parentStyle);
            } else {
                style->setColor(NamedColor::namedColorToColor(
                    newCssValue.namedColorValue()));
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::FontSize:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setFontSize(parentStyle->fontSize());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Initial) {
            style->setFontSize(
                parseAbsoluteFontSize(3, this->m_mediumFontSize));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::FontSizeValueKind) {
            if (newCssValue.fontSizeValue() ==
                FontSizeValue::XXSmallFontSizeValue) {
                style->setFontSize(
                    parseAbsoluteFontSize(0, this->m_mediumFontSize));
            } else if (newCssValue.fontSizeValue() ==
                       FontSizeValue::XSmallFontSizeValue) {
                style->setFontSize(
                    parseAbsoluteFontSize(1, this->m_mediumFontSize));
            } else if (newCssValue.fontSizeValue() ==
                       FontSizeValue::SmallFontSizeValue) {
                style->setFontSize(
                    parseAbsoluteFontSize(2, this->m_mediumFontSize));
            } else if (newCssValue.fontSizeValue() ==
                       FontSizeValue::MediumFontSizeValue) {
                style->setFontSize(
                    parseAbsoluteFontSize(3, this->m_mediumFontSize));
            } else if (newCssValue.fontSizeValue() ==
                       FontSizeValue::LargeFontSizeValue) {
                style->setFontSize(
                    parseAbsoluteFontSize(4, this->m_mediumFontSize));
            } else if (newCssValue.fontSizeValue() ==
                       FontSizeValue::XLargeFontSizeValue) {
                style->setFontSize(
                    parseAbsoluteFontSize(5, this->m_mediumFontSize));
            } else if (newCssValue.fontSizeValue() ==
                       FontSizeValue::XXLargeFontSizeValue) {
                style->setFontSize(
                    parseAbsoluteFontSize(6, this->m_mediumFontSize));
            } else if (newCssValue.fontSizeValue() ==
                       FontSizeValue::XXXLargeFontSizeValue) {
                style->setFontSize(Length(
                    Length::Fixed,
                    parseAbsoluteFontSize(6, this->m_mediumFontSize).fixed() *
                        1.5f));
            } else if (newCssValue.fontSizeValue() ==
                       FontSizeValue::LargerFontSizeValue) {
                style->setFontSize(parentStyle->fontSize() * 1.2f);
            } else if (newCssValue.fontSizeValue() ==
                       FontSizeValue::SmallerFontSizeValue) {
                style->setFontSize(parentStyle->fontSize() / 1.2f);
            }
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                Length l = length.getValue();
                if (l.isViewportPercent()) {
                    style->m_seenViewPortUnitInStyle = true;
                }
                style->setFontSize(l);
            } else {
                style->setFontSize(
                    parseAbsoluteFontSize(3, this->m_mediumFontSize));
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::FontStyle:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->m_inheritedStyles.m_fontStyle =
                parentStyle->m_inheritedStyles.m_fontStyle;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Initial) {
            style->m_inheritedStyles.m_fontStyle =
                FontStyleValue::NormalFontStyleValue;
        } else {
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::FontStyleValueKind);
            style->m_inheritedStyles.m_fontStyle = newCssValue.fontStyleValue();
        }
        break;
    case CSSStyleValuePair::KeyKind::FontFamily:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->m_inheritedStyles.m_fontFamilyDatas =
                parentStyle->m_inheritedStyles.m_fontFamilyDatas;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Initial) {
            style->m_inheritedStyles.m_fontFamilyDatas =
                element->document()->webView()->initialFontFamilyDatas();
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::KeywordValueKind) {
            FontFamilyData* data =
                (FontFamilyData*)GC_MALLOC_ATOMIC(sizeof(FontFamilyData) * 2);
            data[0].m_length = 1;
            data[1].m_familyName = AtomicString::createAtomicString(
                element->starfish(), newCssValue.keywordValue());
            style->m_inheritedStyles.m_fontFamilyDatas = data;
        } else {
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::ValueListKind);
            ValueList* val = newCssValue.multiValue();
            FontFamilyData* data = (FontFamilyData*)GC_MALLOC_ATOMIC(
                sizeof(FontFamilyData) * (val->size() + 1));
            data[0].m_length = val->size();
            for (size_t i = 0; i < val->size(); i++) {
                data[i + 1].m_familyName = AtomicString::createAtomicString(
                    element->starfish(), val->at(i).keywordValue());
            }
            style->m_inheritedStyles.m_fontFamilyDatas = data;
        }
        break;
    case CSSStyleValuePair::KeyKind::FontKerning:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setFontKerning(parentStyle->fontKerning());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Initial) {
            style->setFontKerning(FontKerningValue::FontKerningAutoValue);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::FontKerningValueKind) {
            if (newCssValue.fontKerningValue() ==
                FontKerningValue::FontKerningAutoValue) {
                style->setFontKerning(FontKerningValue::FontKerningAutoValue);
            } else if (newCssValue.fontKerningValue() ==
                       FontKerningValue::FontKerningNormalValue) {
                style->setFontKerning(FontKerningValue::FontKerningNormalValue);
            } else {
                style->setFontKerning(FontKerningValue::FontKerningNoneValue);
            }
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::FontWeight:
        // <normal> | bold | bolder | lighter | 100 | 200 | 300 | 400 | 500
        // | 600 | 700 | 800 | 900 | inherit // initial -> normal
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->m_inheritedStyles.m_fontWeight =
                parentStyle->m_inheritedStyles.m_fontWeight;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Initial) {
            style->m_inheritedStyles.m_fontWeight =
                FontWeightValue::NormalFontWeightValue;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::FontWeightValueKind) {
            if (newCssValue.fontWeightValue() ==
                FontWeightValue::FourHundredsFontWeightValue) {
                style->m_inheritedStyles.m_fontWeight =
                    FontWeightValue::NormalFontWeightValue;
            } else if (newCssValue.fontWeightValue() ==
                       FontWeightValue::SevenHundredsFontWeightValue) {
                style->m_inheritedStyles.m_fontWeight =
                    FontWeightValue::BoldFontWeightValue;
            } else if (newCssValue.fontWeightValue() ==
                       FontWeightValue::BolderFontWeightValue) {
                style->m_inheritedStyles.m_fontWeight =
                    bolderWeight(parentStyle->m_inheritedStyles.m_fontWeight);
            } else if (newCssValue.fontWeightValue() ==
                       FontWeightValue::LighterFontWeightValue) {
                style->m_inheritedStyles.m_fontWeight =
                    lighterWeight(parentStyle->m_inheritedStyles.m_fontWeight);
            } else {
                style->m_inheritedStyles.m_fontWeight =
                    newCssValue.fontWeightValue();
            }
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::OverflowWrap:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->m_inheritedStyles.m_wordWrap =
                parentStyle->m_inheritedStyles.m_wordWrap;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Initial) {
            style->m_inheritedStyles.m_wordWrap =
                WordWrapValue::NormalWordWrapValue;
        } else {
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::WordWrapValueKind);
            style->m_inheritedStyles.m_wordWrap = newCssValue.wordWrapValue();
        }
        break;
    case CSSStyleValuePair::KeyKind::VerticalAlign:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setVerticalAlign(parentStyle->verticalAlign());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            if (style->isNumericVerticalAlign())
                style->setVerticalAlignLength(
                    parentStyle->verticalAlignLength());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setVerticalAlign(VerticalAlignValue::BaselineVAlignValue);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::VerticalAlignValueKind) {
            STARFISH_ASSERT(newCssValue.verticalAlignValue() !=
                            VerticalAlignValue::NumericVAlignValue);
            style->setVerticalAlign(newCssValue.verticalAlignValue());
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setVerticalAlignLength(length.getValue());
            } else {
                style->setVerticalAlign(
                    VerticalAlignValue::BaselineVAlignValue);
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::ImageRendering:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setImageRendering(parentStyle->imageRendering());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Initial) {
            style->setImageRendering(
                ImageRenderingValue::ImageRenderingAutoValue);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::ImageRenderingValueKind) {
            if (newCssValue.imageRenderingValue() ==
                ImageRenderingValue::ImageRenderingAutoValue) {
                style->setImageRendering(
                    ImageRenderingValue::ImageRenderingAutoValue);
            } else if (newCssValue.imageRenderingValue() ==
                       ImageRenderingValue::ImageRenderingCrispEdgesValue) {
                style->setImageRendering(
                    ImageRenderingValue::ImageRenderingCrispEdgesValue);
            } else {
                style->setImageRendering(
                    ImageRenderingValue::ImageRenderingPixelatedValue);
            }
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::TableLayout:
        // auto | fixed | initial | inherit
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
            style->m_tableLayout = parentStyle->m_tableLayout;
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            break;
        case CSSStyleValuePair::ValueKind::Initial:
        case CSSStyleValuePair::ValueKind::Unset:
            style->setTableLayout(TableLayoutValue::AutoTableLayoutValue);
            break;
        default:
            STARFISH_ASSERT(
                CSSStyleValuePair::ValueKind::TableLayoutValueKind ==
                newCssValue.valueKind());
            style->setTableLayout(newCssValue.tableLayoutValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::TextAlign:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            // The parent's computed value, -webkit-center included.
            style->setTextAlign(parentStyle->orignalTextAlign());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Initial) {
            style->setTextAlign(TextAlignValue::StartTextAlignValue);
        } else if (newCssValue.textAlignValue() ==
                       TextAlignValue::MatchParentTextAlignValue &&
                   element == element->document()->documentElement()) {
            // css-text-3: computes to start on the root element.
            style->setTextAlign(TextAlignValue::StartTextAlignValue);
        } else if (newCssValue.textAlignValue() ==
                   TextAlignValue::MatchParentTextAlignValue) {
            // css-text-3: the parent's computed value, except that start and
            // end are taken relative to the parent's direction.
            TextAlignValue value = parentStyle->orignalTextAlign();
            bool ltr = parentStyle->direction() == LtrDirectionValue;
            if (value == TextAlignValue::StartTextAlignValue) {
                value = ltr ? TextAlignValue::LeftTextAlignValue
                            : TextAlignValue::RightTextAlignValue;
            } else if (value == TextAlignValue::EndTextAlignValue) {
                value = ltr ? TextAlignValue::RightTextAlignValue
                            : TextAlignValue::LeftTextAlignValue;
            }
            style->setTextAlign(value);
        } else {
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::TextAlignValueKind);
            style->setTextAlign(newCssValue.textAlignValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::TextAlignLast:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
        case CSSStyleValuePair::ValueKind::Unset:
            style->setTextAlignLast(parentStyle->textAlignLast());
            break;
        case CSSStyleValuePair::ValueKind::Initial:
            style->setTextAlignLast(TextAlignLastValue::AutoTextAlignLastValue);
            break;
        default:
            STARFISH_ASSERT(
                newCssValue.valueKind() ==
                CSSStyleValuePair::ValueKind::TextAlignLastValueKind);
            style->setTextAlignLast(newCssValue.textAlignLastValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::TextJustify:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
        case CSSStyleValuePair::ValueKind::Unset:
            style->setTextJustify(parentStyle->textJustify());
            break;
        case CSSStyleValuePair::ValueKind::Initial:
            style->setTextJustify(TextJustifyValue::AutoTextJustifyValue);
            break;
        default:
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::TextJustifyValueKind);
            style->setTextJustify(newCssValue.textJustifyValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::TextIndent:
        // length | percentage | inherit
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setTextIndent(parentStyle->textIndent());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Initial) {
            style->setTextIndent(Length(Length::Fixed, 0));
        } else {
            Optional<Length> len = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (len.hasValue()) {
                style->setTextIndent(len.getValue());
            } else {
                style->setTextIndent(Length(Length::Fixed, 0));
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::TextOverflow:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit)) {
            style->setTextOverflow(parentStyle->textOverflow());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setTextOverflow(TextOverflowData());
        } else {
            style->setTextOverflow(newCssValue.textOverflowValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::TextDecorationLine:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setTextDecorationLine(parentStyle->textDecorationLine());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            CSSStyleValuePair p;
            p.setValueKind(CSSStyleValuePair::TextDecorationLineValueKind);
            p.setValue(NoneTextDecorationLineValue);
            style->ensureTextDecorationLine()->push_back(p);
        } else {
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::ValueListKind);
            style->setTextDecorationLine(newCssValue.multiValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::TextDecorationColor:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
            // An inherited `currentcolor` stays `currentcolor`, so it
            // follows this element's color, not the parent's.
            if (parentStyle->hasTextDecorationColor()) {
                style->setTextDecorationColor(
                    parentStyle->textDecorationColor());
            } else {
                style->clearTextDecorationColor();
            }
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            break;
        case CSSStyleValuePair::ValueKind::Initial:
        case CSSStyleValuePair::ValueKind::Unset:
            style->clearTextDecorationColor();
            break;
        case CSSStyleValuePair::ValueKind::ColorValueKind:
            style->setTextDecorationColor(newCssValue.colorValue());
            break;
        case CSSStyleValuePair::ValueKind::UnresolvedColorValueKind:
            style->setPendingColor(
                CSSStyleValuePair::KeyKind::TextDecorationColor,
                newCssValue.unresolvedColorValue());
            break;
        default:
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::NamedColorValueKind);
            if (newCssValue.namedColorValue() ==
                NamedColor::NamedColorValue::currentColor) {
                style->clearTextDecorationColor();
            } else {
                style->setTextDecorationColor(NamedColor::namedColorToColor(
                    newCssValue.namedColorValue()));
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::TextDecorationStyle:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
            style->setTextDecorationStyle(parentStyle->textDecorationStyle());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            break;
        case CSSStyleValuePair::ValueKind::Initial:
        case CSSStyleValuePair::ValueKind::Unset:
            style->setTextDecorationStyle(
                TextDecorationStyleValue::SolidTextDecorationStyleValue);
            break;
        default:
            STARFISH_ASSERT(
                newCssValue.valueKind() ==
                CSSStyleValuePair::ValueKind::TextDecorationStyleValueKind);
            style->setTextDecorationStyle(
                newCssValue.textDecorationStyleValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::TextUnderlinePosition:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
        case CSSStyleValuePair::ValueKind::Unset:
            style->setTextUnderlinePosition(
                parentStyle->textUnderlinePosition());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            break;
        case CSSStyleValuePair::ValueKind::Initial:
            style->setTextUnderlinePosition(
                TextUnderlinePositionValue::AutoTextUnderlinePositionValue);
            break;
        default:
            STARFISH_ASSERT(
                newCssValue.valueKind() ==
                CSSStyleValuePair::ValueKind::TextUnderlinePositionValueKind);
            style->setTextUnderlinePosition(
                newCssValue.textUnderlinePositionValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::ContentVisibility:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
            style->setContentVisibility(parentStyle->contentVisibility());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            break;
        case CSSStyleValuePair::ValueKind::Initial:
        case CSSStyleValuePair::ValueKind::Unset:
            style->setContentVisibility(
                ContentVisibilityValue::VisibleContentVisibilityValue);
            break;
        default:
            STARFISH_ASSERT(
                newCssValue.valueKind() ==
                CSSStyleValuePair::ValueKind::ContentVisibilityValueKind);
            style->setContentVisibility(newCssValue.contentVisibilityValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::Resize:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
            style->setResize(parentStyle->resize());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            break;
        case CSSStyleValuePair::ValueKind::Initial:
        case CSSStyleValuePair::ValueKind::Unset:
            style->setResize(ResizeValue::NoneResizeValue);
            break;
        default:
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::ResizeValueKind);
            style->setResize(newCssValue.resizeValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::ScrollMarkerGroup:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
            // scroll-marker-group is not inherited, so inherit resolves to
            // the initial value.
            style->setScrollMarkerGroup(
                ScrollMarkerGroupValue::NoneScrollMarkerGroupValue);
            break;
        case CSSStyleValuePair::ValueKind::Initial:
        case CSSStyleValuePair::ValueKind::Unset:
            style->setScrollMarkerGroup(
                ScrollMarkerGroupValue::NoneScrollMarkerGroupValue);
            break;
        default:
            STARFISH_ASSERT(
                newCssValue.valueKind() ==
                CSSStyleValuePair::ValueKind::ScrollMarkerGroupValueKind);
            style->setScrollMarkerGroup(newCssValue.scrollMarkerGroupValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::TextShadow: {
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            if (parentStyle->textShadow()) {
                style->setTextShadow(*parentStyle->textShadow());
            } else {
                style->setTextShadow(ShadowDataList());
            }
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::None)) {
            style->setTextShadow(ShadowDataList());
        } else {
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::ValueListKind);
            ValueList* shadows = newCssValue.multiValue();
            style->setTextShadow(ShadowDataList());

            for (size_t i = 0; i < shadows->size(); i++) {
                STARFISH_ASSERT((*shadows)[i].valueKind() ==
                                CSSStyleValuePair::ValueKind::ValueListKind);

                ValueList* shadow = (*shadows)[i].multiValue();
                ShadowData sd;
                for (size_t j = 0; j < shadow->size(); j++) {
                    switch ((*shadow)[j].valueKind()) {
                    case CSSStyleValuePair::ValueKind::ValueListKind: {
                        sd.setLengths((*shadow)[j].multiValue());
                    } break;
                    case CSSStyleValuePair::ValueKind::NamedColorValueKind: {
                        // A shadow without a color takes the element's
                        // color where it is used, which is what
                        // currentcolor asks for (css-color-4 #currentcolor)
                        NamedColor::NamedColorValue named =
                            (*shadow)[j].namedColorValue();
                        if (named != NamedColor::currentColor) {
                            sd.setColor(NamedColor::namedColorToColor(named));
                        }
                    } break;
                    case CSSStyleValuePair::ValueKind::ColorValueKind: {
                        Unit::Color color = (*shadow)[j].colorValue();
                        sd.setColor(color);
                    } break;
                    case CSSStyleValuePair::ValueKind::KeywordValueKind: {
                        sd.setInset();
                    } break;
                    default:
                        STARFISH_ASSERT_NOT_REACHED();
                        break;
                    }
                }
                style->addTextShadow(sd);
            }
        }
    } break;
    case CSSStyleValuePair::KeyKind::BoxShadow: {
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setBoxShadow(ShadowDataList());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            if (parentStyle->boxShadow()) {
                style->setBoxShadow(*parentStyle->boxShadow());
            } else {
                style->setBoxShadow(ShadowDataList());
            }
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::ValueListKind) {
            ValueList* shadows = newCssValue.multiValue();
            style->setBoxShadow(ShadowDataList());

            for (size_t i = 0; i < shadows->size(); i++) {
                STARFISH_ASSERT((*shadows)[i].valueKind() ==
                                CSSStyleValuePair::ValueKind::ValueListKind);

                ValueList* shadow = (*shadows)[i].multiValue();
                ShadowData sd;
                for (size_t j = 0; j < shadow->size(); j++) {
                    switch ((*shadow)[j].valueKind()) {
                    case CSSStyleValuePair::ValueKind::ValueListKind: {
                        sd.setLengths((*shadow)[j].multiValue());
                    } break;
                    case CSSStyleValuePair::ValueKind::NamedColorValueKind: {
                        // A shadow without a color takes the element's
                        // color where it is used, which is what
                        // currentcolor asks for (css-color-4 #currentcolor)
                        NamedColor::NamedColorValue named =
                            (*shadow)[j].namedColorValue();
                        if (named != NamedColor::currentColor) {
                            sd.setColor(NamedColor::namedColorToColor(named));
                        }
                    } break;
                    case CSSStyleValuePair::ValueKind::ColorValueKind: {
                        Unit::Color color = (*shadow)[j].colorValue();
                        sd.setColor(color);
                    } break;
                    case CSSStyleValuePair::ValueKind::KeywordValueKind: {
                        sd.setInset();
                    } break;
                    default:
                        STARFISH_ASSERT_NOT_REACHED();
                        break;
                    }
                }
                style->addBoxShadow(sd);
            }
        } else {
            style->setBoxShadow(ShadowDataList());
        }
    } break;
    case CSSStyleValuePair::KeyKind::PointerEvents:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setPointerEvents(parentStyle->pointerEvents());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Initial) {
            style->setPointerEvents(PointerEventsAutoValue);
        } else {
            style->setPointerEvents(newCssValue.pointerEventsValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::Cursor:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setCursor(parentStyle->cursor());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Initial) {
            style->setCursor(CursorAutoValue);
        } else {
            style->setCursor(newCssValue.cursorValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::ColorScheme:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setColorScheme(parentStyle->colorScheme());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Initial) {
            style->setColorScheme(Optional<String*>());
        } else {
            style->setColorScheme(newCssValue.keywordValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::MixBlendMode:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setMixBlendMode(parentStyle->mixBlendMode());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Initial) {
            style->setMixBlendMode(BlendMode::Normal);
        } else {
            style->setMixBlendMode(newCssValue.blendModeValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::Direction:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->m_inheritedStyles.m_direction =
                parentStyle->m_inheritedStyles.m_direction;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Initial) {
            style->m_inheritedStyles.m_direction =
                DirectionValue::LtrDirectionValue;
        } else {
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::DirectionValueKind);
            style->m_inheritedStyles.m_direction = newCssValue.directionValue();
        }
        break;
    case CSSStyleValuePair::KeyKind::WhiteSpaceCollapse:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setWhiteSpaceCollapse(parentStyle->whiteSpaceCollapse());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Initial) {
            style->setWhiteSpaceCollapse(
                WhiteSpaceCollapseValue::CollapseWhiteSpaceCollapseValue);
        } else {
            STARFISH_ASSERT(
                newCssValue.valueKind() ==
                CSSStyleValuePair::ValueKind::WhiteSpaceCollapseValueKind);
            style->setWhiteSpaceCollapse(newCssValue.whiteSpaceCollapseValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::TextWrapMode:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setTextWrapMode(parentStyle->textWrapMode());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Initial) {
            style->setTextWrapMode(TextWrapModeValue::WrapTextWrapModeValue);
        } else {
            STARFISH_ASSERT(
                newCssValue.valueKind() ==
                CSSStyleValuePair::ValueKind::TextWrapModeValueKind);
            style->setTextWrapMode(newCssValue.textWrapModeValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::TextWrapStyle:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setTextWrapStyle(parentStyle->textWrapStyle());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Initial) {
            style->setTextWrapStyle(TextWrapStyleValue::AutoTextWrapStyleValue);
        } else {
            STARFISH_ASSERT(
                newCssValue.valueKind() ==
                CSSStyleValuePair::ValueKind::TextWrapStyleValueKind);
            style->setTextWrapStyle(newCssValue.textWrapStyleValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::WordSpacing:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setWordSpacing(parentStyle->wordSpacing());
        } else if (newCssValue.valueKind() ==
                       CSSStyleValuePair::ValueKind::Initial ||
                   newCssValue.valueKind() ==
                       CSSStyleValuePair::ValueKind::Normal) {
            style->setWordSpacing(Length(Length::Fixed, 0));
        } else if (newCssValue.valueKind() ==
                       CSSStyleValuePair::ValueKind::Length ||
                   newCssValue.valueKind() ==
                       CSSStyleValuePair::ValueKind::Percentage ||
                   newCssValue.valueKind() ==
                       CSSStyleValuePair::ValueKind::CalcValueKind) {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setWordSpacing(length.getValue());
            } else {
                style->setWordSpacing(Length(Length::Fixed, 0));
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::LetterSpacing:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setLetterSpacing(parentStyle->letterSpacing());
        } else if (newCssValue.valueKind() ==
                       CSSStyleValuePair::ValueKind::Initial ||
                   newCssValue.valueKind() ==
                       CSSStyleValuePair::ValueKind::Normal) {
            style->setLetterSpacing(Length(Length::Fixed, 0));
        } else if (newCssValue.valueKind() ==
                       CSSStyleValuePair::ValueKind::Length ||
                   newCssValue.valueKind() ==
                       CSSStyleValuePair::ValueKind::Percentage ||
                   newCssValue.valueKind() ==
                       CSSStyleValuePair::ValueKind::CalcValueKind) {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setLetterSpacing(length.getValue());
            } else {
                style->setLetterSpacing(Length(Length::Fixed, 0));
            }
        }
        break;

    case CSSStyleValuePair::KeyKind::BackgroundColor:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            // an inherited `currentcolor` (or a function of it) resolves
            // against this element's own color (css-color-4 #currentcolor)
            Optional<UnresolvedColor*> unresolved = parentStyle->pendingColor(
                CSSStyleValuePair::KeyKind::BackgroundColor);
            if (unresolved) {
                style->setPendingColor(
                    CSSStyleValuePair::KeyKind::BackgroundColor,
                    unresolved.value());
            } else {
                style->setBackgroundColor(parentStyle->backgroundColor());
            }
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setBackgroundColor(Unit::Color(0, 0, 0, 0));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::ColorValueKind) {
            style->setBackgroundColor(newCssValue.colorValue());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::UnresolvedColorValueKind) {
            style->setPendingColor(CSSStyleValuePair::KeyKind::BackgroundColor,
                                   newCssValue.unresolvedColorValue());
        } else {
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::NamedColorValueKind);
            if (newCssValue.namedColorValue() ==
                NamedColor::NamedColorValue::currentColor) {
                // currentColor : represents the calculated value of the
                // element's color property
                // --> change to valid value when arrangeStyleValues()
                style->setBackgroundColorToCurrentColor();
            } else {
                style->setBackgroundColor(NamedColor::namedColorToColor(
                    newCssValue.namedColorValue()));
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::BackgroundImage:
        style->resetBackgroundImages();
        // NOTE Do nothing for Initial, Unset, None
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            uint32_t size = parentStyle->backgroundLayerSize();
            for (uint32_t i = 0; i < size; i++) {
                style->setBackgroundImage(parentStyle->backgroundImage(i), i);
            }
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::ValueListKind) {
            ValueList* list = newCssValue.multiValue();
            for (unsigned int i = 0; i < list->size(); i++) {
                const CSSStyleValuePair& item = (*list)[i];
                auto vKind = item.valueKind();
                if (vKind == CSSStyleValuePair::ValueKind::UrlValueKind) {
                    style->setBackgroundImage(
                        new ImageValue(item.urlValue(origin)), i);
                } else if (vKind ==
                           CSSStyleValuePair::ValueKind::GradientValueKind) {
                    style->setBackgroundImage(
                        new ImageValue(
                            item.gradientValue()->convertToGradientData()),
                        i);
                } else {
                    STARFISH_RELEASE_ASSERT(
                        vKind == CSSStyleValuePair::ValueKind::Initial ||
                        vKind == CSSStyleValuePair::ValueKind::None);
                    // CSS Backgrounds 3 counts each none as an image layer.
                    if (list->size() > 1) {
                        style->setBackgroundImage(nullptr, i);
                    }
                }
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::BackgroundPositionX:
        style->resetBackgroundPositionXs();
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            if (auto* background = parentStyle->background()) {
                for (uint32_t i = 0; i < background->positionXCount(); ++i) {
                    style->setBackgroundPositionX(background->positionX(i), i);
                }
            }
        } else {
            setLayerPosition(style, newCssValue, 0, SideValue::LeftSideValue,
                             SideValue::RightSideValue,
                             &ComputedStyle::setBackgroundPositionX);
        }
        break;
    case CSSStyleValuePair::KeyKind::BackgroundPositionY:
        style->resetBackgroundPositionYs();
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            if (auto* background = parentStyle->background()) {
                for (uint32_t i = 0; i < background->positionYCount(); ++i) {
                    style->setBackgroundPositionY(background->positionY(i), i);
                }
            }
        } else {
            setLayerPosition(style, newCssValue, 0, SideValue::TopSideValue,
                             SideValue::BottomSideValue,
                             &ComputedStyle::setBackgroundPositionY);
        }
        break;
    case CSSStyleValuePair::KeyKind::BackgroundSize:
        style->resetBackgroundSizes();
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            uint32_t size = parentStyle->backgroundLayerSize();
            for (uint32_t i = 0; i < size; i++) {
                if (parentStyle->backgroundSizeIsLength(i)) {
                    style->setBackgroundSize(
                        parentStyle->backgroundSizeLengthValue(i), i);
                } else {
                    style->setBackgroundSize(
                        parentStyle->backgroundSizeTypeValue(i), i);
                }
            }
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setBackgroundSize(LengthSize(), 0);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::ValueListKind) {
            ValueList* layers = newCssValue.multiValue();
            for (unsigned int l = 0; l < layers->size(); l++) {
                const CSSStyleValuePair& layer = (*layers)[l];
                if (layer.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) {
                    style->setBackgroundSize(LengthSize(), l);
                } else if (layer.valueKind() == CSSStyleValuePair::ValueKind::
                                                    BackgroundSizeValueKind) {
                    style->setBackgroundSize(layer.backgroundSizeValue(), l);
                } else if (layer.valueKind() ==
                           CSSStyleValuePair::ValueKind::Auto) {
                    style->setBackgroundSize(LengthSize(), l);
                } else if (layer.valueKind() ==
                           CSSStyleValuePair::ValueListKind) {
                    ValueList* list = layer.multiValue();
                    LengthSize result;
                    if (list->size() >= 1) {
                        Optional<Length> width =
                            LengthUtil::convertValueToLength(
                                (*list)[0].valueKind(), (*list)[0].value());
                        if (width.hasValue()) {
                            result.m_width = width.getValue();
                        }
                    }
                    if (list->size() >= 2) {
                        Optional<Length> height =
                            LengthUtil::convertValueToLength(
                                (*list)[1].valueKind(), (*list)[1].value());
                        if (height.hasValue()) {
                            result.m_height = height.getValue();
                        }
                    }
                    style->setBackgroundSize(result, l);
                } else {
                    STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
                }
            }
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::BackgroundRepeatX:
        style->resetBackgroundRepeatXs();
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            uint32_t size = parentStyle->backgroundLayerSize();
            for (uint32_t i = 0; i < size; i++) {
                style->setBackgroundRepeatX(parentStyle->backgroundRepeatX(i),
                                            i);
            }
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setBackgroundRepeatX(RepeatStyleValue::RepeatRepeatValue, 0);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::RepeatStyleValueKind) {
            style->setBackgroundRepeatX(newCssValue.repeatStyleValue(), 0);
        } else {
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::ValueListKind);
            ValueList* list = newCssValue.multiValue();
            for (unsigned int i = 0; i < list->size(); i++) {
                const CSSStyleValuePair& item = (*list)[i];
                if (item.valueKind() == CSSStyleValuePair::ValueKind::Initial) {
                    style->setBackgroundRepeatX(
                        RepeatStyleValue::RepeatRepeatValue, i);
                } else if (item.valueKind() ==
                           CSSStyleValuePair::ValueKind::RepeatStyleValueKind) {
                    style->setBackgroundRepeatX(item.repeatStyleValue(), i);
                }
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::BackgroundRepeatY:
        style->resetBackgroundRepeatYs();
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            uint32_t size = parentStyle->backgroundLayerSize();
            for (uint32_t i = 0; i < size; i++) {
                style->setBackgroundRepeatY(parentStyle->backgroundRepeatY(i),
                                            i);
            }
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setBackgroundRepeatY(RepeatStyleValue::RepeatRepeatValue, 0);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::RepeatStyleValueKind) {
            style->setBackgroundRepeatY(newCssValue.repeatStyleValue(), 0);
        } else {
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::ValueListKind);
            ValueList* list = newCssValue.multiValue();
            for (unsigned int i = 0; i < list->size(); i++) {
                const CSSStyleValuePair& item = (*list)[i];
                if (item.valueKind() == CSSStyleValuePair::ValueKind::Initial) {
                    style->setBackgroundRepeatY(
                        RepeatStyleValue::RepeatRepeatValue, i);
                } else if (item.valueKind() ==
                           CSSStyleValuePair::ValueKind::RepeatStyleValueKind) {
                    style->setBackgroundRepeatY(item.repeatStyleValue(), i);
                }
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::BackgroundAttachment:
        style->resetBackgroundAttachments();
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Initial:
        case CSSStyleValuePair::ValueKind::Unset:
            style->setBackgroundAttachment(
                BackgroundAttachmentValue::ScrollBackgroundAttachmentValue, 0);
            break;
        case CSSStyleValuePair::ValueKind::Inherit: {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            uint32_t size = parentStyle->backgroundLayerSize();
            for (uint32_t i = 0; i < size; i++) {
                style->setBackgroundAttachment(
                    parentStyle->backgroundAttachment(i), i);
            }
        } break;
        case CSSStyleValuePair::ValueKind::ValueListKind: {
            ValueList* list = newCssValue.multiValue();
            for (unsigned int i = 0; i < list->size(); i++) {
                const CSSStyleValuePair& item = (*list)[i];
                if (item.valueKind() == CSSStyleValuePair::ValueKind::Initial) {
                    style->setBackgroundAttachment(
                        BackgroundAttachmentValue::
                            ScrollBackgroundAttachmentValue,
                        i);
                } else {
                    STARFISH_ASSERT(item.valueKind() ==
                                    CSSStyleValuePair::ValueKind::
                                        BackgroundAttachmentValueKind);
                    style->setBackgroundAttachment(
                        item.backgroundAttachmentValue(), i);
                }
            }
            break;
        }
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::BackgroundClip:
        style->resetBackgroundClips();
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Initial:
        case CSSStyleValuePair::ValueKind::Unset:
            style->setBackgroundClip(BoxValue::BorderBoxBoxValue, 0);
            break;
        case CSSStyleValuePair::ValueKind::Inherit: {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            uint32_t size = parentStyle->backgroundLayerSize();
            for (uint32_t i = 0; i < size; i++) {
                style->setBackgroundClip(parentStyle->backgroundClip(i), i);
            }
        } break;
        case CSSStyleValuePair::ValueKind::ValueListKind: {
            ValueList* list = newCssValue.multiValue();
            for (unsigned int i = 0; i < list->size(); i++) {
                const CSSStyleValuePair& item = (*list)[i];
                if (item.valueKind() == CSSStyleValuePair::ValueKind::Initial) {
                    style->setBackgroundClip(BoxValue::BorderBoxBoxValue, i);
                } else {
                    STARFISH_ASSERT(item.valueKind() ==
                                    CSSStyleValuePair::ValueKind::BoxValueKind);
                    style->setBackgroundClip(item.boxValue(), i);
                }
            }
            break;
        }
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::BackgroundOrigin:
        style->resetBackgroundOrigins();
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Initial:
        case CSSStyleValuePair::ValueKind::Unset:
            style->setBackgroundOrigin(BoxValue::PaddingBoxBoxValue, 0);
            break;
        case CSSStyleValuePair::ValueKind::Inherit: {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            uint32_t size = parentStyle->backgroundLayerSize();
            for (uint32_t i = 0; i < size; i++) {
                style->setBackgroundOrigin(parentStyle->backgroundOrigin(i), i);
            }
        } break;
        case CSSStyleValuePair::ValueKind::ValueListKind: {
            ValueList* list = newCssValue.multiValue();
            for (unsigned int i = 0; i < list->size(); i++) {
                const CSSStyleValuePair& item = (*list)[i];
                if (item.valueKind() == CSSStyleValuePair::ValueKind::Initial) {
                    style->setBackgroundOrigin(BoxValue::PaddingBoxBoxValue, i);
                } else {
                    STARFISH_ASSERT(item.valueKind() ==
                                    CSSStyleValuePair::ValueKind::BoxValueKind);
                    style->setBackgroundOrigin(item.boxValue(), i);
                }
            }
            break;
        }
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::ColumnGap: {
        CSSStyleValuePair::ValueKind valueKind = newCssValue.valueKind();
        if (valueKind == CSSStyleValuePair::ValueKind::Inherit) {
            style->setColumnGap(parentStyle->columnGap());
        } else if (valueKind == CSSStyleValuePair::ValueKind::Initial ||
                   valueKind == CSSStyleValuePair::ValueKind::Normal) {
            // `normal` stays distinct from 0: it is 1em in a multi-column
            // container and 0 elsewhere (css-align-3 #column-row-gap).
            style->setColumnGap(Length());
        } else if (valueKind == CSSStyleValuePair::ValueKind::Length ||
                   valueKind == CSSStyleValuePair::ValueKind::Percentage ||
                   valueKind == CSSStyleValuePair::ValueKind::CalcValueKind) {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setColumnGap(length.getValue());
            } else {
                style->setColumnGap(Length(Length::Fixed, 0));
            }
        }
    } break;
    case CSSStyleValuePair::KeyKind::OverflowClipMargin: {
        CSSStyleValuePair::ValueKind valueKind = newCssValue.valueKind();
        BoxValue box = PaddingBoxBoxValue;
        Length margin(Length::Fixed, 0);
        if (valueKind == CSSStyleValuePair::ValueKind::Inherit) {
            box = parentStyle->overflowClipMarginBox();
            margin = parentStyle->overflowClipMargin();
        } else if (valueKind == CSSStyleValuePair::ValueKind::BoxValueKind) {
            box = newCssValue.boxValue();
        } else if (valueKind == CSSStyleValuePair::ValueKind::ValueListKind) {
            // The parser keeps the list as [box, length].
            ValueList* list = newCssValue.multiValue();
            box = list->at(0).boxValue();
            margin = list->at(1).lengthValue();
        } else if (valueKind == CSSStyleValuePair::ValueKind::Length ||
                   valueKind == CSSStyleValuePair::ValueKind::CalcValueKind) {
            margin = newCssValue.lengthValue();
        }
        style->setOverflowClipMargin(box, margin);
    } break;
    case CSSStyleValuePair::KeyKind::RowGap: {
        CSSStyleValuePair::ValueKind valueKind = newCssValue.valueKind();
        if (valueKind == CSSStyleValuePair::ValueKind::Inherit) {
            style->setRowGap(parentStyle->rowGap());
        } else if (valueKind == CSSStyleValuePair::ValueKind::Initial ||
                   valueKind == CSSStyleValuePair::ValueKind::Normal) {
            // An auto length stands for `normal`.
            style->setRowGap(Length());
        } else if (valueKind == CSSStyleValuePair::ValueKind::Length ||
                   valueKind == CSSStyleValuePair::ValueKind::Percentage ||
                   valueKind == CSSStyleValuePair::ValueKind::CalcValueKind) {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setRowGap(length.getValue());
            } else {
                style->setRowGap(Length(Length::Fixed, 0));
            }
        }
    } break;
    case CSSStyleValuePair::KeyKind::MaskImage:
        // NOTE Do nothing for Initial, Unset, None, Inherit
        style->resetMaskImage();
        if (newCssValue.valueKind() ==
            CSSStyleValuePair::ValueKind::ValueListKind) {
            ValueList* list = newCssValue.multiValue();
            for (unsigned int i = 0; i < list->size(); i++) {
                const CSSStyleValuePair& item = (*list)[i];
                auto vKind = item.valueKind();
                ImageValue* imageValue = nullptr;
                if (vKind == CSSStyleValuePair::ValueKind::UrlValueKind) {
                    // A fragment-only URL refers to the current document, not
                    // to one relative to the style sheet.
                    // https://drafts.csswg.org/css-values-4/#local-urls
                    String* url = item.urlStringValue();
                    // Standalone SVGs render through a data-URL image
                    // document. Keep its existing mask resolution until that
                    // path supports mask content units and clip updates.
                    if (!url->startsWith("#") || element->document()
                                                     ->browsingContext()
                                                     ->isInSVGImage()) {
                        url = item.urlValue(origin);
                    }
                    imageValue = new ImageValue(url);
                    style->setMaskImage(imageValue, i);
                } else if (vKind ==
                           CSSStyleValuePair::ValueKind::GradientValueKind) {
                    imageValue = new ImageValue(
                        item.gradientValue()->convertToGradientData());
                    style->setMaskImage(imageValue, i);
                } else {
                    STARFISH_UNSUPPORTED("css property: mask-image with %d",
                                         item.valueKind());
                }
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::MaskSize:
        style->resetMaskSizes();
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            uint32_t size = parentStyle->maskLayerSize();
            for (uint32_t i = 0; i < size; i++) {
                if (parentStyle->maskSizeIsLength(i)) {
                    style->setMaskSize(parentStyle->maskSizeLengthValue(i), i);
                } else {
                    style->setMaskSize(parentStyle->maskSizeTypeValue(i), i);
                }
            }
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setMaskSize(LengthSize(), 0);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::ValueListKind) {
            ValueList* layers = newCssValue.multiValue();
            for (unsigned int l = 0; l < layers->size(); l++) {
                const CSSStyleValuePair& layer = (*layers)[l];
                if (layer.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) {
                    style->setMaskSize(LengthSize(), l);
                } else if (layer.valueKind() == CSSStyleValuePair::ValueKind::
                                                    BackgroundSizeValueKind) {
                    style->setMaskSize(layer.backgroundSizeValue(), l);
                } else if (layer.valueKind() ==
                           CSSStyleValuePair::ValueKind::Auto) {
                    style->setMaskSize(LengthSize(), l);
                } else if (layer.valueKind() ==
                           CSSStyleValuePair::ValueListKind) {
                    ValueList* list = layer.multiValue();
                    LengthSize result;
                    if (list->size() >= 1) {
                        Optional<Length> width =
                            LengthUtil::convertValueToLength(
                                (*list)[0].valueKind(), (*list)[0].value());
                        if (width.hasValue()) {
                            result.m_width = width.getValue();
                        }
                    }
                    if (list->size() >= 2) {
                        Optional<Length> height =
                            LengthUtil::convertValueToLength(
                                (*list)[1].valueKind(), (*list)[1].value());
                        if (height.hasValue()) {
                            result.m_height = height.getValue();
                        }
                    }
                    style->setMaskSize(result, l);
                } else {
                    STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
                }
            }
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::MaskPositionX:
        style->resetMaskPositionXs();
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            uint32_t size = parentStyle->maskLayerSize();
            for (uint32_t i = 0; i < size; i++) {
                style->setMaskPositionX(parentStyle->maskPositionX(i), i);
            }
        } else {
            setLayerPosition(style, newCssValue, 0, SideValue::LeftSideValue,
                             SideValue::RightSideValue,
                             &ComputedStyle::setMaskPositionX);
        }
        break;
    case CSSStyleValuePair::KeyKind::MaskPositionY:
        style->resetMaskPositionYs();
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            uint32_t size = parentStyle->maskLayerSize();
            for (uint32_t i = 0; i < size; i++) {
                style->setMaskPositionY(parentStyle->maskPositionY(i), i);
            }
        } else {
            setLayerPosition(style, newCssValue, 0, SideValue::TopSideValue,
                             SideValue::BottomSideValue,
                             &ComputedStyle::setMaskPositionY);
        }
        break;
    case CSSStyleValuePair::KeyKind::MaskRepeatX:
        style->resetMaskRepeatXs();
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            uint32_t size = parentStyle->maskLayerSize();
            for (uint32_t i = 0; i < size; i++) {
                style->setMaskRepeatX(parentStyle->maskRepeatX(i), i);
            }
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setMaskRepeatX(RepeatStyleValue::RepeatRepeatValue, 0);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::RepeatStyleValueKind) {
            style->setMaskRepeatX(newCssValue.repeatStyleValue(), 0);
        } else {
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::ValueListKind);
            ValueList* list = newCssValue.multiValue();
            for (unsigned int i = 0; i < list->size(); i++) {
                const CSSStyleValuePair& item = (*list)[i];
                if (item.valueKind() == CSSStyleValuePair::ValueKind::Initial) {
                    style->setMaskRepeatX(RepeatStyleValue::RepeatRepeatValue,
                                          i);
                } else if (item.valueKind() ==
                           CSSStyleValuePair::ValueKind::RepeatStyleValueKind) {
                    style->setMaskRepeatX(item.repeatStyleValue(), i);
                }
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::MaskRepeatY:
        style->resetMaskRepeatYs();
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            uint32_t size = parentStyle->maskLayerSize();
            for (uint32_t i = 0; i < size; i++) {
                style->setMaskRepeatY(parentStyle->maskRepeatY(i), i);
            }
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setMaskRepeatY(RepeatStyleValue::RepeatRepeatValue, 0);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::RepeatStyleValueKind) {
            style->setMaskRepeatY(newCssValue.repeatStyleValue(), 0);
        } else {
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::ValueListKind);
            ValueList* list = newCssValue.multiValue();
            for (unsigned int i = 0; i < list->size(); i++) {
                const CSSStyleValuePair& item = (*list)[i];
                if (item.valueKind() == CSSStyleValuePair::ValueKind::Initial) {
                    style->setMaskRepeatY(RepeatStyleValue::RepeatRepeatValue,
                                          i);
                } else if (item.valueKind() ==
                           CSSStyleValuePair::ValueKind::RepeatStyleValueKind) {
                    style->setMaskRepeatY(item.repeatStyleValue(), i);
                }
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::MaskClip:
        style->resetMaskClips();
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            uint32_t size = parentStyle->maskLayerSize();
            for (uint32_t i = 0; i < size; i++) {
                style->setMaskClip(parentStyle->maskClip(i), i);
            }
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::ValueListKind) {
            ValueList* list = newCssValue.multiValue();
            for (unsigned int i = 0; i < list->size(); i++) {
                const CSSStyleValuePair& item = (*list)[i];
                if (item.valueKind() ==
                    CSSStyleValuePair::ValueKind::BoxValueKind) {
                    style->setMaskClip(item.boxValue(), i);
                } else {
                    style->setMaskClip(BoxValue::BorderBoxBoxValue, i);
                }
            }
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::BoxValueKind) {
            style->setMaskClip(newCssValue.boxValue(), 0);
        }
        break;
    case CSSStyleValuePair::KeyKind::MaskComposite:
        style->resetMaskComposites();
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            uint32_t size = parentStyle->maskLayerSize();
            for (uint32_t i = 0; i < size; i++) {
                style->setMaskComposite(parentStyle->maskComposite(i), i);
            }
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::ValueListKind) {
            ValueList* list = newCssValue.multiValue();
            for (unsigned int i = 0; i < list->size(); i++) {
                const CSSStyleValuePair& item = (*list)[i];
                if (item.valueKind() == CSSStyleValuePair::ValueKind::
                                            CompositingOperatorValueKind) {
                    style->setMaskComposite(item.compositingOperatorValue(), i);
                } else {
                    style->setMaskComposite(AddCompositingOperatorValue, i);
                }
            }
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::CompositingOperatorValueKind) {
            style->setMaskComposite(newCssValue.compositingOperatorValue(), 0);
        }
        break;
    case CSSStyleValuePair::KeyKind::MaskType:
        style->resetMaskTypes();
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setMaskType(parentStyle->maskType());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setMaskType(MaskTypeValue::LuminanceMaskTypeValue);
        } else {
            style->setMaskType(newCssValue.maskTypeValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::StrokeOpacity:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setStrokeOpacity(parentStyle->strokeOpacity());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setStrokeOpacity(1);
        } else {
            // A number calc() from the opacity parser it shares.
            float beforeClip =
                newCssValue.valueKind() ==
                        CSSStyleValuePair::ValueKind::CalcValueKind
                    ? newCssValue.calcValue()->numberValue()
                    : newCssValue.numberValue();
            style->setStrokeOpacity(
                beforeClip < 0 ? 0 : (beforeClip > 1.0 ? 1.0 : beforeClip));
        }
        break;
    case CSSStyleValuePair::KeyKind::StrokeLineCap:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setStrokeLineCap(parentStyle->strokeLineCap());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setStrokeLineCap(StrokeLineCap::Butt);
        } else {
            style->setStrokeLineCap(newCssValue.strokeLineCap());
        }
        break;
    case CSSStyleValuePair::KeyKind::StrokeLineJoin:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setStrokeLineJoin(parentStyle->strokeLineJoin());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setStrokeLineJoin(StrokeLineJoin::Miter);
        } else {
            style->setStrokeLineJoin(newCssValue.strokeLineJoin());
        }
        break;
    case CSSStyleValuePair::KeyKind::StrokeMiterLimit:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setStrokeMiterLimit(parentStyle->strokeMiterLimit());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setStrokeMiterLimit(4);
        } else {
            style->setStrokeMiterLimit(newCssValue.numberValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::StrokeDasharray:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setStrokeDashArray(parentStyle->strokeDasharray());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
        } else {
            ValueList* list = newCssValue.multiValue();
            GCAtomicVector<double> array;
            for (unsigned int i = 0; i < list->size(); i++) {
                if ((*list)[i].valueKind() == CSSStyleValuePair::Number) {
                    array.push_back((*list)[i].numberValue());
                }
            }
            style->setStrokeDashArray(array);
        }
        break;
    case CSSStyleValuePair::KeyKind::StrokeDashoffset:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setStrokeDashoffset(parentStyle->strokeDashoffset());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setStrokeDashoffset(0);
        } else {
            style->setStrokeDashoffset(newCssValue.numberValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::TransitionProperty:
        style->resetTransitionProperties();
        if (newCssValue.valueKind() != CSSStyleValuePair::ValueListKind) {
            applyTransitionProperty(element, style, parentStyle, newCssValue,
                                    0);
        } else {
            ValueList* list = newCssValue.multiValue();
            for (unsigned int i = 0; i < list->size(); i++) {
                applyTransitionProperty(element, style, parentStyle, (*list)[i],
                                        i);
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::TransitionDuration:
        style->resetTransitionDurations();
        if (newCssValue.valueKind() != CSSStyleValuePair::ValueListKind) {
            applyTransitionDuration(element, style, parentStyle, newCssValue,
                                    0);
        } else {
            ValueList* list = newCssValue.multiValue();
            for (unsigned int i = 0; i < list->size(); i++) {
                applyTransitionDuration(element, style, parentStyle, (*list)[i],
                                        i);
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::TransitionTimingFunction:
        style->resetTransitionTimingFunctions();
        if (newCssValue.valueKind() != CSSStyleValuePair::ValueListKind) {
            applyTransitionTimingFunction(element, style, parentStyle,
                                          newCssValue, 0);
        } else {
            ValueList* list = newCssValue.multiValue();
            for (unsigned int i = 0; i < list->size(); i++) {
                applyTransitionTimingFunction(element, style, parentStyle,
                                              (*list)[i], i);
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::TransitionDelay:
        style->resetTransitionDelays();
        if (newCssValue.valueKind() != CSSStyleValuePair::ValueListKind) {
            applyTransitionDelay(element, style, parentStyle, newCssValue, 0);
        } else {
            ValueList* list = newCssValue.multiValue();
            for (unsigned int i = 0; i < list->size(); i++) {
                applyTransitionDelay(element, style, parentStyle, (*list)[i],
                                     i);
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::AnimationName:
        style->resetAnimationNames();
        if (newCssValue.valueKind() != CSSStyleValuePair::ValueListKind) {
            applyAnimationName(element, style, parentStyle, newCssValue, 0);
        } else {
            ValueList* list = newCssValue.multiValue();
            STARFISH_ASSERT(list != nullptr);
            for (unsigned int i = 0; i < list->size(); i++) {
                applyAnimationName(element, style, parentStyle, (*list)[i], i);
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::AnimationDuration:
        style->resetAnimationDurations();
        if (newCssValue.valueKind() != CSSStyleValuePair::ValueListKind) {
            applyAnimationDuration(element, style, parentStyle, newCssValue, 0);
        } else {
            ValueList* list = newCssValue.multiValue();
            STARFISH_ASSERT(list != nullptr);
            for (unsigned int i = 0; i < list->size(); i++) {
                applyAnimationDuration(element, style, parentStyle, (*list)[i],
                                       i);
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::AnimationTimingFunction:
        style->resetAnimationTimingFunctions();
        if (newCssValue.valueKind() != CSSStyleValuePair::ValueListKind) {
            applyAnimationTimingFunction(element, style, parentStyle,
                                         newCssValue, 0);
        } else {
            ValueList* list = newCssValue.multiValue();
            STARFISH_ASSERT(list != nullptr);
            for (unsigned int i = 0; i < list->size(); i++) {
                applyAnimationTimingFunction(element, style, parentStyle,
                                             (*list)[i], i);
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::AnimationDelay:
        style->resetAnimationDelays();
        if (newCssValue.valueKind() != CSSStyleValuePair::ValueListKind) {
            applyAnimationDelay(element, style, parentStyle, newCssValue, 0);
        } else {
            ValueList* list = newCssValue.multiValue();
            STARFISH_ASSERT(list != nullptr);
            for (unsigned int i = 0; i < list->size(); i++) {
                applyAnimationDelay(element, style, parentStyle, (*list)[i], i);
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::AnimationIterationCount:
        style->resetAnimationIterationCount();
        if (newCssValue.valueKind() != CSSStyleValuePair::ValueListKind) {
            applyAnimationIterationCount(element, style, parentStyle,
                                         newCssValue, 0);
        } else {
            ValueList* list = newCssValue.multiValue();
            STARFISH_ASSERT(list != nullptr);
            for (unsigned int i = 0; i < list->size(); i++) {
                applyAnimationIterationCount(element, style, parentStyle,
                                             (*list)[i], i);
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::AnimationDirection:
        style->resetAnimationDirection();
        if (newCssValue.valueKind() != CSSStyleValuePair::ValueListKind) {
            applyAnimationDirection(element, style, parentStyle, newCssValue,
                                    0);
        } else {
            ValueList* list = newCssValue.multiValue();
            STARFISH_ASSERT(list != nullptr);
            for (unsigned int i = 0; i < list->size(); i++) {
                applyAnimationDirection(element, style, parentStyle, (*list)[i],
                                        i);
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::AnimationPlayState:
        style->resetAnimationPlayState();
        if (newCssValue.valueKind() != CSSStyleValuePair::ValueListKind) {
            applyAnimationPlayState(element, style, parentStyle, newCssValue,
                                    0);
        } else {
            ValueList* list = newCssValue.multiValue();
            STARFISH_ASSERT(list != nullptr);
            for (unsigned int i = 0; i < list->size(); i++) {
                applyAnimationPlayState(element, style, parentStyle, (*list)[i],
                                        i);
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::AnimationFillMode:
        style->resetAnimationFillMode();
        if (newCssValue.valueKind() != CSSStyleValuePair::ValueListKind) {
            applyAnimationFillMode(element, style, parentStyle, newCssValue, 0);
        } else {
            ValueList* list = newCssValue.multiValue();
            STARFISH_ASSERT(list != nullptr);
            for (unsigned int i = 0; i < list->size(); i++) {
                applyAnimationFillMode(element, style, parentStyle, (*list)[i],
                                       i);
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::BorderImageSlice:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setBorderImageSlices(
                BorderImageLengthBox(Length(Length::Percent, 1.0)));
            style->setBorderImageSliceFill(false);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setBorderImageSlices(parentStyle->border().image().slices());
            style->setBorderImageSliceFill(
                parentStyle->border().image().sliceFill());
        } else {
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::ValueListKind);
            BorderImageLength t, r, b, l;
            ValueList* values = newCssValue.multiValue();
            unsigned int size = values->size();
            if ((*values)[size - 1].valueKind() ==
                CSSStyleValuePair::ValueKind::KeywordValueKind) {
                style->setBorderImageSliceFill(true);
                size--;
            }

            if ((*values)[0].valueKind() ==
                CSSStyleValuePair::ValueKind::Number) {
                t.setValue((*values)[0].numberValue());
            } else {
                Optional<Length> nTop = LengthUtil::convertValueToLength(
                    (*values)[0].valueKind(), (*values)[0].value());
                if (nTop.hasValue()) {
                    t = nTop.getValue();
                }
            }
            if (size > 1) {
                if ((*values)[1].valueKind() ==
                    CSSStyleValuePair::ValueKind::Number) {
                    r.setValue((*values)[1].numberValue());
                } else {
                    Optional<Length> nRight = LengthUtil::convertValueToLength(
                        (*values)[1].valueKind(), (*values)[1].value());
                    if (nRight.hasValue()) {
                        r = nRight.getValue();
                    }
                }
            } else {
                r = t;
            }
            if (size > 2) {
                if ((*values)[2].valueKind() ==
                    CSSStyleValuePair::ValueKind::Number) {
                    b.setValue((*values)[2].numberValue());
                } else {
                    Optional<Length> nBottom = LengthUtil::convertValueToLength(
                        (*values)[2].valueKind(), (*values)[2].value());
                    if (nBottom.hasValue()) {
                        b = nBottom.getValue();
                    }
                }
            } else {
                b = t;
            }
            if (size > 3) {
                if ((*values)[3].valueKind() ==
                    CSSStyleValuePair::ValueKind::Number) {
                    l.setValue((*values)[3].numberValue());
                } else {
                    Optional<Length> nLeft = LengthUtil::convertValueToLength(
                        (*values)[3].valueKind(), (*values)[3].value());
                    if (nLeft.hasValue()) {
                        l = nLeft.getValue();
                    }
                }
            } else {
                l = r;
            }
            style->setBorderImageSlices(BorderImageLengthBox(l, r, t, b));
        }
        break;
    case CSSStyleValuePair::KeyKind::BorderImageSource:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            BorderData pBorder = parentStyle->border();
            style->setBorderImageSource(pBorder.image().url());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setBorderImageSource(String::emptyString);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::None) {
            style->setBorderImageSource(String::emptyString);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::GradientValueKind) {
            style->setBorderImageSource(newCssValue.gradientValue());
        } else {
            STARFISH_ASSERT(CSSStyleValuePair::ValueKind::UrlValueKind ==
                            newCssValue.valueKind());
            style->setBorderImageSource(newCssValue.urlValue(origin));
        }
        break;
    case CSSStyleValuePair::KeyKind::BorderImageRepeat:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            BorderImageData borderImage = parentStyle->border().image();
            style->setBorderImageRepeatX(borderImage.repeatX());
            style->setBorderImageRepeatY(borderImage.repeatY());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setBorderImageRepeatX(BorderImageRepeatValue::StretchValue);
            style->setBorderImageRepeatY(BorderImageRepeatValue::StretchValue);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::ValueListKind) {
            ValueList* list = newCssValue.multiValue();
            if (list->size() == 1) {
                style->setBorderImageRepeatX(
                    (*list)[0].borderImageRepeatValue());
                style->setBorderImageRepeatY(
                    (*list)[0].borderImageRepeatValue());
            } else if (list->size() == 2) {
                style->setBorderImageRepeatX(
                    (*list)[0].borderImageRepeatValue());
                style->setBorderImageRepeatY(
                    (*list)[1].borderImageRepeatValue());
            }
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::BorderImageOutset:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setBorderImageOutsets(
                parentStyle->border().image().outsets());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setBorderImageOutsets(
                BorderImageLengthBox(Length(Length::Fixed, 0)));
        } else {
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::ValueListKind);
            BorderImageLength t, r, b, l;
            ValueList* values = newCssValue.multiValue();
            unsigned int size = values->size();

            if ((*values)[0].valueKind() ==
                CSSStyleValuePair::ValueKind::Number) {
                t.setValue((*values)[0].numberValue());
            } else {
                t = (*values)[0].toLengthValue();
            }
            if (size > 1) {
                if ((*values)[1].valueKind() ==
                    CSSStyleValuePair::ValueKind::Number) {
                    r.setValue((*values)[1].numberValue());
                } else {
                    r = (*values)[1].toLengthValue();
                }
            } else {
                r = t;
            }
            if (size > 2) {
                if ((*values)[2].valueKind() ==
                    CSSStyleValuePair::ValueKind::Number) {
                    b.setValue((*values)[2].numberValue());
                } else {
                    b = (*values)[2].toLengthValue();
                }
            } else {
                b = t;
            }
            if (size > 3) {
                if ((*values)[3].valueKind() ==
                    CSSStyleValuePair::ValueKind::Number) {
                    l.setValue((*values)[3].numberValue());
                } else {
                    l = (*values)[3].toLengthValue();
                }
            } else {
                l = r;
            }
            style->setBorderImageOutsets(BorderImageLengthBox(l, r, t, b));
        }

        break;
    case CSSStyleValuePair::KeyKind::BorderImageWidth:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setBorderImageWidths(parentStyle->border().image().widths());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setBorderImageWidths(BorderImageLengthBox(1.0));
        } else {
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::ValueListKind);
            BorderImageLength t, r, b, l;
            ValueList* values = newCssValue.multiValue();
            unsigned int size = values->size();

            if ((*values)[0].valueKind() ==
                CSSStyleValuePair::ValueKind::Number) {
                t.setValue((*values)[0].numberValue());
            } else {
                Optional<Length> nTop = LengthUtil::convertValueToLength(
                    (*values)[0].valueKind(), (*values)[0].value());
                if (nTop.hasValue()) {
                    t = nTop.getValue();
                }
            }
            if (size > 1) {
                if ((*values)[1].valueKind() ==
                    CSSStyleValuePair::ValueKind::Number) {
                    r.setValue((*values)[1].numberValue());
                } else {
                    Optional<Length> nRight = LengthUtil::convertValueToLength(
                        (*values)[1].valueKind(), (*values)[1].value());
                    if (nRight.hasValue()) {
                        r = nRight.getValue();
                    }
                }
            } else {
                r = t;
            }
            if (size > 2) {
                if ((*values)[2].valueKind() ==
                    CSSStyleValuePair::ValueKind::Number) {
                    b.setValue((*values)[2].numberValue());
                } else {
                    Optional<Length> nBottom = LengthUtil::convertValueToLength(
                        (*values)[2].valueKind(), (*values)[2].value());
                    if (nBottom.hasValue()) {
                        b = nBottom.getValue();
                    }
                }
            } else {
                b = t;
            }
            if (size > 3) {
                if ((*values)[3].valueKind() ==
                    CSSStyleValuePair::ValueKind::Number) {
                    l.setValue((*values)[3].numberValue());
                } else {
                    Optional<Length> nLeft = LengthUtil::convertValueToLength(
                        (*values)[3].valueKind(), (*values)[3].value());
                    if (nLeft.hasValue()) {
                        l = nLeft.getValue();
                    }
                }
            } else {
                l = r;
            }
            style->setBorderImageWidths(BorderImageLengthBox(l, r, t, b));
        }

        break;
    case CSSStyleValuePair::KeyKind::BorderCollapse:
        // separate | collapse | initial | inherit

        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
        case CSSStyleValuePair::ValueKind::Unset:
            style->m_inheritedStyles.m_borderCollapse =
                parentStyle->m_inheritedStyles.m_borderCollapse;
            break;
        case CSSStyleValuePair::ValueKind::Initial:
            style->m_inheritedStyles.m_borderCollapse =
                BorderCollapseValue::SeparateBorderCollapseValue;
            break;
        default:
            STARFISH_ASSERT(
                CSSStyleValuePair::ValueKind::BorderCollapseValueKind ==
                newCssValue.valueKind());
            style->m_inheritedStyles.m_borderCollapse =
                newCssValue.borderCollapseValue();
        }
        break;
    case CSSStyleValuePair::KeyKind::BorderSpacing:
        // Length | initial | inherit

        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
        case CSSStyleValuePair::ValueKind::Unset:
            style->setHorizontalBorderSpacing(
                parentStyle->horizontalBorderSpacing());
            style->setVerticalBorderSpacing(
                parentStyle->verticalBorderSpacing());
            break;
        case CSSStyleValuePair::ValueKind::Initial:
            style->setHorizontalBorderSpacing(Length(Length::Fixed, 0));
            style->setVerticalBorderSpacing(Length(Length::Fixed, 0));
            break;
        case CSSStyleValuePair::ValueKind::Length:
        case CSSStyleValuePair::ValueKind::CalcValueKind: {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setHorizontalBorderSpacing(length.getValue());
                style->setVerticalBorderSpacing(length.getValue());
            } else {
                style->setHorizontalBorderSpacing(Length(Length::Fixed, 0));
                style->setVerticalBorderSpacing(Length(Length::Fixed, 0));
            }
            break;
        }
        default:
            STARFISH_ASSERT(CSSStyleValuePair::ValueKind::ValueListKind ==
                            newCssValue.valueKind());
            ValueList* list = newCssValue.multiValue();
            Optional<Length> hbLength = LengthUtil::convertValueToLength(
                (*list)[0].valueKind(), (*list)[0].value());
            Optional<Length> vbLength = LengthUtil::convertValueToLength(
                (*list)[1].valueKind(), (*list)[1].value());
            if (hbLength.hasValue()) {
                style->setHorizontalBorderSpacing(hbLength.getValue());
            } else {
                style->setHorizontalBorderSpacing(Length(Length::Fixed, 0));
            }

            if (vbLength.hasValue()) {
                style->setVerticalBorderSpacing(vbLength.getValue());
            } else {
                style->setVerticalBorderSpacing(Length(Length::Fixed, 0));
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::CaptionSide:
        // top | bottom | initial | inherit
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
        case CSSStyleValuePair::ValueKind::Unset:
            style->m_inheritedStyles.m_captionSide =
                parentStyle->m_inheritedStyles.m_captionSide;
            break;
        case CSSStyleValuePair::ValueKind::Initial:
            style->m_inheritedStyles.m_captionSide =
                CaptionSideValue::TopCaptionSideValue;
            break;
        default:
            STARFISH_ASSERT(
                CSSStyleValuePair::ValueKind::CaptionSideValueKind ==
                newCssValue.valueKind());
            style->m_inheritedStyles.m_captionSide =
                newCssValue.captionSideValue();
        }
        break;
    case CSSStyleValuePair::KeyKind::EmptyCells:
        // show | hide | initial | inherit
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
        case CSSStyleValuePair::ValueKind::Unset:
            style->m_inheritedStyles.m_emptyCells =
                parentStyle->m_inheritedStyles.m_emptyCells;
            break;
        case CSSStyleValuePair::ValueKind::Initial:
            style->m_inheritedStyles.m_emptyCells =
                EmptyCellsValue::ShowEmptyCellsValue;
            break;
        default:
            STARFISH_ASSERT(CSSStyleValuePair::ValueKind::EmptyCellsValueKind ==
                            newCssValue.valueKind());
            style->m_inheritedStyles.m_emptyCells =
                newCssValue.emptyCellsValue();
        }
        break;
    case CSSStyleValuePair::KeyKind::LineHeight:
        // <normal> | number | length | percentage | inherit
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setLineHeight(parentStyle->lineHeight());
        } else if (newCssValue.valueKind() ==
                       CSSStyleValuePair::ValueKind::Initial ||
                   newCssValue.valueKind() ==
                       CSSStyleValuePair::ValueKind::Normal) {
            // The compute value should be 'normal'.
            // https://developer.mozilla.org/ko/docs/Web/CSS/line-height.
            style->setLineHeight(Length(Length::Percent, -100));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Number) {
            // The computed value should be same as the specified value.
            style->setLineHeight(
                Length(Length::InheritableNumber, newCssValue.numberValue()));
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                auto value = length.getValue();
                if (value.isCalc() &&
                    value.calcData()->calcValueType().m_type ==
                        CalcValueType::ValueKind::kNumber) {
                    // The computed value should be same as the specified
                    // value.
                    style->setLineHeight(
                        Length(Length::InheritableNumber,
                               value.calcData()->numberValue()));
                } else {
                    style->setLineHeight(length.getValue());
                }
            } else {
                style->setLineHeight(Length(Length::Percent, -100));
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::LineClamp:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::None) {
            style->setLineClamp(0);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Number) {
            style->setLineClamp(newCssValue.numberValue());
        }
        break;
    case CSSStyleValuePair::InsetBlockStart:
    case CSSStyleValuePair::InsetBlockEnd:
    case CSSStyleValuePair::InsetInlineStart:
    case CSSStyleValuePair::InsetInlineEnd:
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
#define ADD_RESOLVE_STYLE_POS(POS, pos)                                  \
    case CSSStyleValuePair::KeyKind::POS:                                \
        if (newCssValue.valueKind() ==                                   \
            CSSStyleValuePair::ValueKind::Inherit) {                     \
            auto parentKey = CSSStyleValuePair::physicalInsetKey(        \
                newCssValue.keyKind(), parentStyle->direction());        \
            style->set##POS(insetLength(parentStyle, parentKey));        \
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(    \
                parentKey);                                              \
        } else if (newCssValue.valueKind() ==                            \
                       CSSStyleValuePair::ValueKind::Initial ||          \
                   newCssValue.valueKind() ==                            \
                       CSSStyleValuePair::ValueKind::Unset ||            \
                   newCssValue.valueKind() ==                            \
                       CSSStyleValuePair::ValueKind::Auto) {             \
            style->set##POS(Length());                                   \
        } else if (newCssValue.valueKind() ==                            \
                   CSSStyleValuePair::ValueKind::Length) {               \
            style->set##POS(newCssValue.cssLengthValue().toLength());    \
        } else if (newCssValue.valueKind() ==                            \
                   CSSStyleValuePair::ValueKind::Percentage) {           \
            style->set##POS(                                             \
                Length(Length::Percent, newCssValue.percentageValue())); \
        } else if (newCssValue.valueKind() ==                            \
                   CSSStyleValuePair::ValueKind::CalcValueKind) {        \
            Optional<Length> length = LengthUtil::convertValueToLength(  \
                newCssValue.valueKind(), newCssValue.value());           \
            if (length.hasValue()) {                                     \
                style->set##POS(length.getValue());                      \
            } else {                                                     \
                style->set##POS(Length());                               \
            }                                                            \
        } else {                                                         \
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();                \
        }                                                                \
        break;
        ADD_RESOLVE_STYLE_POS(Top, top)
        ADD_RESOLVE_STYLE_POS(Right, right)
        ADD_RESOLVE_STYLE_POS(Bottom, bottom)
        ADD_RESOLVE_STYLE_POS(Left, left)
#undef ADD_RESOLVE_STYLE_POS
#define ADD_RESOLVE_STYLE_BORDER_STYLE(POS, pos)                          \
    case CSSStyleValuePair::KeyKind::Border##POS##Style:                  \
        if (element->isHTMLTableElement() &&                              \
            style->pseudoType() != PseudoElementNone) {                   \
            break;                                                        \
        } else if (newCssValue.valueKind() ==                             \
                   CSSStyleValuePair::ValueKind::Inherit) {               \
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(     \
                newCssValue.keyKind());                                   \
            BorderData pBorder = parentStyle->border();                   \
            style->setBorder##POS##Style(pBorder.pos().style());          \
        } else if ((newCssValue.valueKind() ==                            \
                    CSSStyleValuePair::ValueKind::Initial) ||             \
                   (newCssValue.valueKind() ==                            \
                    CSSStyleValuePair::ValueKind::Unset)) {               \
            style->setBorder##POS##Style(                                 \
                BorderStyleValue::NoneBorderStyleValue);                  \
        } else if (newCssValue.valueKind() ==                             \
                   CSSStyleValuePair::ValueKind::BorderStyleValueKind) {  \
            style->setBorder##POS##Style(newCssValue.borderStyleValue()); \
        } else {                                                          \
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();                 \
        }                                                                 \
        break;
        ADD_RESOLVE_STYLE_BORDER_STYLE(Top, top)
        ADD_RESOLVE_STYLE_BORDER_STYLE(Right, right)
        ADD_RESOLVE_STYLE_BORDER_STYLE(Bottom, bottom)
        ADD_RESOLVE_STYLE_BORDER_STYLE(Left, left)
#undef ADD_RESOLVE_STYLE_BORDER_STYLE
    case CSSStyleValuePair::KeyKind::BorderBlockStartStyle:
        if (element->isHTMLTableElement() &&
            style->pseudoType() != PseudoElementNone) {
            break;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            style->setBorderBlockStartStyle(
                parentStyle->borderBlockStart().borderValue().style());
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(
                newCssValue.keyKind());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setBorderBlockStartStyle(
                BorderStyleValue::NoneBorderStyleValue);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::BorderStyleValueKind) {
            style->setBorderBlockStartStyle(newCssValue.borderStyleValue());
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::BorderBlockEndStyle:
        if (element->isHTMLTableElement() &&
            style->pseudoType() != PseudoElementNone) {
            break;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            style->setBorderBlockEndStyle(
                parentStyle->borderBlockEnd().borderValue().style());
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(
                newCssValue.keyKind());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setBorderBlockEndStyle(
                BorderStyleValue::NoneBorderStyleValue);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::BorderStyleValueKind) {
            style->setBorderBlockEndStyle(newCssValue.borderStyleValue());
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::BorderInlineStartStyle:
        if (element->isHTMLTableElement() &&
            style->pseudoType() != PseudoElementNone) {
            break;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            style->setBorderInlineStartStyle(
                parentStyle->borderInlineStart().borderValue().style());
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(
                newCssValue.keyKind());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setBorderInlineStartStyle(
                BorderStyleValue::NoneBorderStyleValue);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::BorderStyleValueKind) {
            style->setBorderInlineStartStyle(newCssValue.borderStyleValue());
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::BorderInlineEndStyle:
        if (element->isHTMLTableElement() &&
            style->pseudoType() != PseudoElementNone) {
            break;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            style->setBorderInlineEndStyle(
                parentStyle->borderInlineEnd().borderValue().style());
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(
                newCssValue.keyKind());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setBorderInlineEndStyle(
                BorderStyleValue::NoneBorderStyleValue);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::BorderStyleValueKind) {
            style->setBorderInlineEndStyle(newCssValue.borderStyleValue());
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
#define ADD_RESOLVE_STYLE_BORDER_WIDTH(POS, pos)                             \
    case CSSStyleValuePair::KeyKind::Border##POS##Width:                     \
        if (newCssValue.valueKind() ==                                       \
            CSSStyleValuePair::ValueKind::Inherit) {                         \
            BorderData pBorder = parentStyle->border();                      \
            style->setBorder##POS##Width(pBorder.pos().width());             \
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(        \
                newCssValue.keyKind());                                      \
        } else if ((newCssValue.valueKind() ==                               \
                    CSSStyleValuePair::ValueKind::Initial) ||                \
                   (newCssValue.valueKind() ==                               \
                    CSSStyleValuePair::ValueKind::Unset)) {                  \
            style->setBorder##POS##Width(Length(Length::Fixed, 3));          \
        } else if (newCssValue.valueKind() ==                                \
                   CSSStyleValuePair::ValueKind::Length) {                   \
            style->setBorder##POS##Width(                                    \
                newCssValue.cssLengthValue().toLength());                    \
        } else if (newCssValue.valueKind() ==                                \
                   CSSStyleValuePair::ValueKind::CalcValueKind) {            \
            Optional<Length> length =                                        \
                LengthUtil::convertValueToLength(newCssValue);               \
            style->setBorder##POS##Width(length ? length.value()             \
                                                : Length(Length::Fixed, 0)); \
        } else if (newCssValue.valueKind() ==                                \
                   CSSStyleValuePair::ValueKind::BorderWidthValueKind) {     \
            if (newCssValue.borderWidthValue() ==                            \
                BorderWidthValue::ThinBorderWidthValue) {                    \
                style->setBorder##POS##Width(Length(Length::Fixed, 1));      \
            } else if (newCssValue.borderWidthValue() ==                     \
                       BorderWidthValue::MediumBorderWidthValue) {           \
                style->setBorder##POS##Width(Length(Length::Fixed, 3));      \
            } else if (newCssValue.borderWidthValue() ==                     \
                       BorderWidthValue::ThickBorderWidthValue) {            \
                style->setBorder##POS##Width(Length(Length::Fixed, 5));      \
            }                                                                \
        } else {                                                             \
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();                    \
        }                                                                    \
        break;
        ADD_RESOLVE_STYLE_BORDER_WIDTH(Top, top)
        ADD_RESOLVE_STYLE_BORDER_WIDTH(Right, right)
        ADD_RESOLVE_STYLE_BORDER_WIDTH(Bottom, bottom)
        ADD_RESOLVE_STYLE_BORDER_WIDTH(Left, left)
#undef ADD_RESOLVE_STYLE_BORDER_WIDTH
    case CSSStyleValuePair::KeyKind::BorderBlockStartWidth:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setBorderBlockStartWidth(
                parentStyle->borderBlockStart().borderValue().width());
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(
                newCssValue.keyKind());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setBorderBlockStartWidth(Length(Length::Fixed, 3));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Length) {
            style->setBorderBlockStartWidth(
                newCssValue.cssLengthValue().toLength());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::CalcValueKind) {
            Optional<Length> length =
                LengthUtil::convertValueToLength(newCssValue);
            style->setBorderBlockStartWidth(length ? length.value()
                                                   : Length(Length::Fixed, 0));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::BorderWidthValueKind) {
            if (newCssValue.borderWidthValue() ==
                BorderWidthValue::ThinBorderWidthValue) {
                style->setBorderBlockStartWidth(Length(Length::Fixed, 1));
            } else if (newCssValue.borderWidthValue() ==
                       BorderWidthValue::MediumBorderWidthValue) {
                style->setBorderBlockStartWidth(Length(Length::Fixed, 3));
            } else if (newCssValue.borderWidthValue() ==
                       BorderWidthValue::ThickBorderWidthValue) {
                style->setBorderBlockStartWidth(Length(Length::Fixed, 5));
            }
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::BorderBlockEndWidth:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setBorderBlockEndWidth(
                parentStyle->borderBlockStart().borderValue().width());
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(
                newCssValue.keyKind());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setBorderBlockEndWidth(Length(Length::Fixed, 3));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Length) {
            style->setBorderBlockEndWidth(
                newCssValue.cssLengthValue().toLength());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::CalcValueKind) {
            Optional<Length> length =
                LengthUtil::convertValueToLength(newCssValue);
            style->setBorderBlockEndWidth(length ? length.value()
                                                 : Length(Length::Fixed, 0));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::BorderWidthValueKind) {
            if (newCssValue.borderWidthValue() ==
                BorderWidthValue::ThinBorderWidthValue) {
                style->setBorderBlockEndWidth(Length(Length::Fixed, 1));
            } else if (newCssValue.borderWidthValue() ==
                       BorderWidthValue::MediumBorderWidthValue) {
                style->setBorderBlockEndWidth(Length(Length::Fixed, 3));
            } else if (newCssValue.borderWidthValue() ==
                       BorderWidthValue::ThickBorderWidthValue) {
                style->setBorderBlockEndWidth(Length(Length::Fixed, 5));
            }
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::BorderInlineStartWidth:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setBorderInlineStartWidth(
                parentStyle->borderInlineStart().borderValue().width());
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(
                newCssValue.keyKind());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setBorderInlineStartWidth(Length(Length::Fixed, 3));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Length) {
            style->setBorderInlineStartWidth(
                newCssValue.cssLengthValue().toLength());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::CalcValueKind) {
            Optional<Length> length =
                LengthUtil::convertValueToLength(newCssValue);
            style->setBorderInlineStartWidth(length ? length.value()
                                                    : Length(Length::Fixed, 0));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::BorderWidthValueKind) {
            if (newCssValue.borderWidthValue() ==
                BorderWidthValue::ThinBorderWidthValue) {
                style->setBorderInlineStartWidth(Length(Length::Fixed, 1));
            } else if (newCssValue.borderWidthValue() ==
                       BorderWidthValue::MediumBorderWidthValue) {
                style->setBorderInlineStartWidth(Length(Length::Fixed, 3));
            } else if (newCssValue.borderWidthValue() ==
                       BorderWidthValue::ThickBorderWidthValue) {
                style->setBorderInlineStartWidth(Length(Length::Fixed, 5));
            }
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::BorderInlineEndWidth:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setBorderInlineEndWidth(
                parentStyle->borderInlineEnd().borderValue().width());
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(
                newCssValue.keyKind());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setBorderInlineEndWidth(Length(Length::Fixed, 3));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Length) {
            style->setBorderInlineEndWidth(
                newCssValue.cssLengthValue().toLength());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::CalcValueKind) {
            Optional<Length> length =
                LengthUtil::convertValueToLength(newCssValue);
            style->setBorderInlineEndWidth(length ? length.value()
                                                  : Length(Length::Fixed, 0));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::BorderWidthValueKind) {
            if (newCssValue.borderWidthValue() ==
                BorderWidthValue::ThinBorderWidthValue) {
                style->setBorderInlineEndWidth(Length(Length::Fixed, 1));
            } else if (newCssValue.borderWidthValue() ==
                       BorderWidthValue::MediumBorderWidthValue) {
                style->setBorderInlineEndWidth(Length(Length::Fixed, 3));
            } else if (newCssValue.borderWidthValue() ==
                       BorderWidthValue::ThickBorderWidthValue) {
                style->setBorderInlineEndWidth(Length(Length::Fixed, 5));
            }
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
#define ADD_RESOLVE_STYLE_BORDER_COLOR(POS, pos)                             \
    case CSSStyleValuePair::KeyKind::Border##POS##Color:                     \
        if (newCssValue.valueKind() ==                                       \
            CSSStyleValuePair::ValueKind::Inherit) {                         \
            BorderData pBorder = parentStyle->border();                      \
            style->setBorder##POS##Color(pBorder.pos().color());             \
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(        \
                newCssValue.keyKind());                                      \
        } else if ((newCssValue.valueKind() ==                               \
                    CSSStyleValuePair::ValueKind::Initial) ||                \
                   (newCssValue.valueKind() ==                               \
                    CSSStyleValuePair::ValueKind::Unset)) {                  \
            style->clearBorder##POS##Color();                                \
        } else if (newCssValue.valueKind() ==                                \
                   CSSStyleValuePair::ValueKind::ColorValueKind) {           \
            style->setBorder##POS##Color(newCssValue.colorValue());          \
        } else if (newCssValue.valueKind() ==                                \
                   CSSStyleValuePair::ValueKind::UnresolvedColorValueKind) { \
            style->setPendingColor(                                          \
                CSSStyleValuePair::KeyKind::Border##POS##Color,              \
                newCssValue.unresolvedColorValue());                         \
        } else {                                                             \
            STARFISH_ASSERT(                                                 \
                newCssValue.valueKind() ==                                   \
                CSSStyleValuePair::ValueKind::NamedColorValueKind);          \
            if (newCssValue.namedColorValue() ==                             \
                NamedColor::NamedColorValue::currentColor) {                 \
                style->clearBorder##POS##Color();                            \
            } else {                                                         \
                style->setBorder##POS##Color(NamedColor::namedColorToColor(  \
                    newCssValue.namedColorValue()));                         \
            }                                                                \
        }                                                                    \
        break;
        ADD_RESOLVE_STYLE_BORDER_COLOR(Top, top)
        ADD_RESOLVE_STYLE_BORDER_COLOR(Right, right)
        ADD_RESOLVE_STYLE_BORDER_COLOR(Bottom, bottom)
        ADD_RESOLVE_STYLE_BORDER_COLOR(Left, left)
#undef ADD_RESOLVE_STYLE_BORDER_COLOR
    case CSSStyleValuePair::KeyKind::BorderBlockStartColor: {
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setBorderBlockStartColor(
                parentStyle->borderBlockStart().borderValue().color());
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(
                newCssValue.keyKind());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->clearBorderBlockStartColor();
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::ColorValueKind) {
            style->setBorderBlockStartColor(newCssValue.colorValue());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::UnresolvedColorValueKind) {
            style->setPendingColor(
                CSSStyleValuePair::KeyKind::BorderBlockStartColor,
                newCssValue.unresolvedColorValue());
        } else {
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::NamedColorValueKind);
            if (newCssValue.namedColorValue() ==
                NamedColor::NamedColorValue::currentColor) {
                style->clearBorderBlockStartColor();
            } else {
                style->setBorderBlockStartColor(NamedColor::namedColorToColor(
                    newCssValue.namedColorValue()));
            }
        }
    } break;
    case CSSStyleValuePair::KeyKind::BorderBlockEndColor: {
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setBorderBlockEndColor(
                parentStyle->borderBlockEnd().borderValue().color());
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(
                newCssValue.keyKind());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->clearBorderBlockEndColor();
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::ColorValueKind) {
            style->setBorderBlockEndColor(newCssValue.colorValue());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::UnresolvedColorValueKind) {
            style->setPendingColor(
                CSSStyleValuePair::KeyKind::BorderBlockEndColor,
                newCssValue.unresolvedColorValue());
        } else {
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::NamedColorValueKind);
            if (newCssValue.namedColorValue() ==
                NamedColor::NamedColorValue::currentColor) {
                style->clearBorderBlockEndColor();
            } else {
                style->setBorderBlockEndColor(NamedColor::namedColorToColor(
                    newCssValue.namedColorValue()));
            }
        }
    } break;
    case CSSStyleValuePair::KeyKind::BorderInlineStartColor: {
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setBorderInlineStartColor(
                parentStyle->borderInlineStart().borderValue().color());
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(
                newCssValue.keyKind());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->clearBorderInlineStartColor();
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::ColorValueKind) {
            style->setBorderInlineStartColor(newCssValue.colorValue());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::UnresolvedColorValueKind) {
            style->setPendingColor(
                CSSStyleValuePair::KeyKind::BorderInlineStartColor,
                newCssValue.unresolvedColorValue());
        } else {
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::NamedColorValueKind);
            if (newCssValue.namedColorValue() ==
                NamedColor::NamedColorValue::currentColor) {
                style->clearBorderInlineStartColor();
            } else {
                style->setBorderInlineStartColor(NamedColor::namedColorToColor(
                    newCssValue.namedColorValue()));
            }
        }
    } break;
    case CSSStyleValuePair::KeyKind::BorderInlineEndColor: {
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setBorderInlineEndColor(
                parentStyle->borderInlineEnd().borderValue().color());
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(
                newCssValue.keyKind());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->clearBorderInlineEndColor();
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::ColorValueKind) {
            style->setBorderInlineEndColor(newCssValue.colorValue());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::UnresolvedColorValueKind) {
            style->setPendingColor(
                CSSStyleValuePair::KeyKind::BorderInlineEndColor,
                newCssValue.unresolvedColorValue());
        } else {
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::NamedColorValueKind);
            if (newCssValue.namedColorValue() ==
                NamedColor::NamedColorValue::currentColor) {
                style->clearBorderInlineEndColor();
            } else {
                style->setBorderInlineEndColor(NamedColor::namedColorToColor(
                    newCssValue.namedColorValue()));
            }
        }
    } break;
    case CSSStyleValuePair::KeyKind::BorderBlockStart: {
        // Generally, shorthand properties are divided into longhand
        // properties and registered in cssvalues. so, there is no need to
        // directly handle it. But not in this case.
        // to handle special case for color of border-block-start, marks that it
        // is derived from a shorthand. But it still don't need to apply this
        // value directly to computed style.
        style->setBorderBlockStartFromShorthand(true);
    } break;
    case CSSStyleValuePair::KeyKind::BorderBlockEnd: {
        style->setBorderBlockEndFromShorthand(true);
    } break;
    case CSSStyleValuePair::KeyKind::BorderInlineStart: {
        style->setBorderInlineStartFromShorthand(true);
    } break;
    case CSSStyleValuePair::KeyKind::BorderInlineEnd: {
        style->setBorderInlineEndFromShorthand(true);
    } break;
#define ADD_RESOLVE_STYLE_MARGIN(POS, pos)                              \
    case CSSStyleValuePair::KeyKind::Margin##POS:                       \
        if (newCssValue.valueKind() ==                                  \
            CSSStyleValuePair::ValueKind::Inherit) {                    \
            LengthData pMargin = parentStyle->margin();                 \
            style->setMargin##POS(pMargin.pos());                       \
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(   \
                newCssValue.keyKind());                                 \
        } else if ((newCssValue.valueKind() ==                          \
                    CSSStyleValuePair::ValueKind::Initial) ||           \
                   (newCssValue.valueKind() ==                          \
                    CSSStyleValuePair::ValueKind::Unset)) {             \
            style->setMargin##POS(Length(Length::Fixed, 0));            \
        } else {                                                        \
            Optional<Length> length = LengthUtil::convertValueToLength( \
                newCssValue.valueKind(), newCssValue.value());          \
            if (length.hasValue()) {                                    \
                style->setMargin##POS(length.getValue());               \
            } else {                                                    \
                style->setMargin##POS(Length(Length::Fixed, 0));        \
            }                                                           \
        }                                                               \
        break;
        ADD_RESOLVE_STYLE_MARGIN(Top, top)
        ADD_RESOLVE_STYLE_MARGIN(Right, right)
        ADD_RESOLVE_STYLE_MARGIN(Bottom, bottom)
        ADD_RESOLVE_STYLE_MARGIN(Left, left)
#undef ADD_RESOLVE_STYLE_MARGIN
    case CSSStyleValuePair::KeyKind::MarginBlockStart:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setMarginBlockStart(parentStyle->marginBlockStart());
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(
                newCssValue.keyKind());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setMarginBlockStart(Length(Length::Fixed, 0));
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setMarginBlockStart(length.getValue());
            } else {
                style->setMarginBlockStart(Length(Length::Fixed, 0));
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::MarginBlockEnd:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setMarginBlockEnd(parentStyle->marginBlockEnd());
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(
                newCssValue.keyKind());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setMarginBlockEnd(Length(Length::Fixed, 0));
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setMarginBlockEnd(length.getValue());
            } else {
                style->setMarginBlockEnd(Length(Length::Fixed, 0));
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::MarginInlineEnd:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setMarginInlineEnd(parentStyle->marginInlineEnd());
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(
                newCssValue.keyKind());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setMarginInlineEnd(Length(Length::Fixed, 0));
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setMarginInlineEnd(length.getValue());
            } else {
                style->setMarginInlineEnd(Length(Length::Fixed, 0));
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::MarginInlineStart:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setMarginInlineStart(parentStyle->marginInlineStart());
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(
                newCssValue.keyKind());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setMarginInlineStart(Length(Length::Fixed, 0));
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setMarginInlineStart(length.getValue());
            } else {
                style->setMarginInlineStart(Length(Length::Fixed, 0));
            }
        }
        break;
#define ADD_RESOLVE_STYLE_PADDING(POS, pos)                             \
    case CSSStyleValuePair::KeyKind::Padding##POS:                      \
        if (newCssValue.valueKind() ==                                  \
            CSSStyleValuePair::ValueKind::Inherit) {                    \
            LengthData pPadding = parentStyle->padding();               \
            style->setPadding##POS(pPadding.pos());                     \
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(   \
                newCssValue.keyKind());                                 \
        } else if ((newCssValue.valueKind() ==                          \
                    CSSStyleValuePair::ValueKind::Initial) ||           \
                   (newCssValue.valueKind() ==                          \
                    CSSStyleValuePair::ValueKind::Unset)) {             \
            style->setPadding##POS(Length(Length::Fixed, 0));           \
        } else {                                                        \
            Optional<Length> length = LengthUtil::convertValueToLength( \
                newCssValue.valueKind(), newCssValue.value());          \
            if (length.hasValue()) {                                    \
                style->setPadding##POS(length.getValue());              \
            } else {                                                    \
                style->setPadding##POS(Length(Length::Fixed, 0));       \
            }                                                           \
        }                                                               \
        break;
        ADD_RESOLVE_STYLE_PADDING(Top, top)
        ADD_RESOLVE_STYLE_PADDING(Right, right)
        ADD_RESOLVE_STYLE_PADDING(Bottom, bottom)
        ADD_RESOLVE_STYLE_PADDING(Left, left)
#undef ADD_RESOLVE_STYLE_PADDING
    case CSSStyleValuePair::KeyKind::PaddingBlockStart:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setPaddingBlockStart(parentStyle->paddingBlockStart());
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(
                newCssValue.keyKind());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setPaddingBlockStart(Length(Length::Fixed, 0));
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setPaddingBlockStart(length.getValue());
            } else {
                style->setPaddingBlockStart(Length(Length::Fixed, 0));
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::PaddingBlockEnd:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setPaddingBlockEnd(parentStyle->paddingBlockEnd());
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(
                newCssValue.keyKind());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setPaddingBlockEnd(Length(Length::Fixed, 0));
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setPaddingBlockEnd(length.getValue());
            } else {
                style->setPaddingBlockEnd(Length(Length::Fixed, 0));
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::PaddingInlineEnd:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setPaddingInlineEnd(parentStyle->paddingInlineEnd());
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(
                newCssValue.keyKind());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setPaddingInlineEnd(Length(Length::Fixed, 0));
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setPaddingInlineEnd(length.getValue());
            } else {
                style->setPaddingInlineEnd(Length(Length::Fixed, 0));
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::PaddingInlineStart:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setPaddingInlineStart(parentStyle->paddingInlineStart());
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(
                newCssValue.keyKind());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setPaddingInlineStart(Length(Length::Fixed, 0));
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setPaddingInlineStart(length.getValue());
            } else {
                style->setPaddingInlineStart(Length(Length::Fixed, 0));
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::Opacity:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setOpacity(parentStyle->opacity());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setOpacity(1.0);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Number) {
            float beforeClip = newCssValue.numberValue();
            style->setOpacity(
                beforeClip < 0 ? 0 : (beforeClip > 1.0 ? 1.0 : beforeClip));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::CalcValueKind) {
            // A number-typed calc() (e.g. min(.1, .2)) resolves to a plain
            // number at computed-value time and clamps to [0, 1].
            float number = newCssValue.calcValue()->numberValue();
            style->setOpacity(number < 0 ? 0 : (number > 1.0 ? 1.0 : number));
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::OverflowX:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->m_overflowX = parentStyle->overflowX();
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->m_overflowX = OverflowValue::VisibleOverflow;
        } else {
            style->m_overflowX = newCssValue.overflowValue();
        }
        break;
    case CSSStyleValuePair::KeyKind::OverflowY:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->m_overflowY = parentStyle->overflowY();
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->m_overflowY = OverflowValue::VisibleOverflow;
        } else {
            style->m_overflowY = newCssValue.overflowValue();
        }
        break;
    case CSSStyleValuePair::KeyKind::Visibility:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->m_inheritedStyles.m_visibility = parentStyle->visibility();
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Initial) {
            style->m_inheritedStyles.m_visibility =
                VisibilityValue::VisibleVisibilityValue;
        } else {
            style->m_inheritedStyles.m_visibility =
                newCssValue.visibilityValue();
        }
        break;
    case CSSStyleValuePair::KeyKind::ZIndex:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setZIndex(parentStyle->zIndex());
            style->m_zIndexSpecifiedByUser = false;
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else if (newCssValue.valueKind() ==
                       CSSStyleValuePair::ValueKind::Initial ||
                   newCssValue.valueKind() ==
                       CSSStyleValuePair::ValueKind::Unset ||
                   newCssValue.valueKind() ==
                       CSSStyleValuePair::ValueKind::Auto) {
            style->setZIndex(0);
            style->m_zIndexSpecifiedByUser = false;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::CalcValueKind) {
            // css-values-4 #calc-range: a calculation used as an <integer>
            // rounds to the nearest integer, halves toward positive
            // infinity, once the whole expression is evaluated.
            double rounded =
                std::floor(newCssValue.calcValue()->numberValue() + 0.5);
            rounded = std::max(
                static_cast<double>(std::numeric_limits<int32_t>::min()),
                std::min(
                    static_cast<double>(std::numeric_limits<int32_t>::max()),
                    rounded));
            style->setZIndex(static_cast<int32_t>(rounded));
            style->m_zIndexSpecifiedByUser = true;
        } else {
            style->setZIndex(newCssValue.int32Value());
            style->m_zIndexSpecifiedByUser = true;
        }
        break;
    case CSSStyleValuePair::KeyKind::Transform:
        style->clearTransform();
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            if (parentStyle->transforms()) {
                style->setTransform(parentStyle->transforms());
            }
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else if (newCssValue.valueKind() ==
                       CSSStyleValuePair::ValueKind::Initial ||
                   newCssValue.valueKind() ==
                       CSSStyleValuePair::ValueKind::Unset ||
                   newCssValue.valueKind() ==
                       CSSStyleValuePair::ValueKind::None) {
        } else {
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::TransformFunctions);
            CSSTransformFunctions* funcs = newCssValue.transformValue();
            funcs->toTransformDataGroup(element, style);
        }
        break;
    case CSSStyleValuePair::KeyKind::Translate:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setTranslate(parentStyle->translate());
        } else {
            style->setTranslate(IndividualTranslate::create(newCssValue));
        }
        break;
    case CSSStyleValuePair::KeyKind::Rotate:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setRotate(parentStyle->rotate());
        } else {
            style->setRotate(IndividualRotate::create(newCssValue));
        }
        break;
    case CSSStyleValuePair::KeyKind::Scale:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setScale(parentStyle->scale());
        } else {
            style->setScale(IndividualScale::create(newCssValue));
        }
        break;
    case CSSStyleValuePair::KeyKind::TransformOrigin:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->setTransformOrigin(parentStyle->transformOrigin());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setTransformOriginValue(Length(Length::Percent, 0.5f),
                                           Length(Length::Percent, 0.5f),
                                           Length(Length::Fixed, 0.f));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::ValueListKind) {
            ValueList* list = newCssValue.multiValue();
            Length xAxis, yAxis, zAxis;

            xAxis = Length(Length::Percent, 0.5f);
            yAxis = Length(Length::Percent, 0.5f);
            zAxis = Length(Length::Fixed, 0.f);

            for (unsigned int i = 0; i < std::min(list->size(), (size_t)2);
                 i++) {
                const CSSStyleValuePair& item = (*list)[i];
                if (item.valueKind() ==
                    CSSStyleValuePair::ValueKind::SideValueKind) {
                    if (item.sideValue() == SideValue::LeftSideValue) {
                        xAxis = Length(Length::Percent, 0.0f);
                    } else if (item.sideValue() == SideValue::RightSideValue) {
                        xAxis = Length(Length::Percent, 1.0f);
                    } else if (item.sideValue() == SideValue::CenterSideValue) {
                    } else if (item.sideValue() == SideValue::TopSideValue) {
                        yAxis = Length(Length::Percent, 0.0f);
                    } else if (item.sideValue() == SideValue::BottomSideValue) {
                        yAxis = Length(Length::Percent, 1.0f);
                    }
                } else {
                    if (i == 0) {
                        Optional<Length> nXAxis =
                            LengthUtil::convertValueToLength(item.valueKind(),
                                                             item.value());
                        if (nXAxis.hasValue()) {
                            xAxis = nXAxis.getValue();
                        }
                    } else {
                        Optional<Length> nYAxis =
                            LengthUtil::convertValueToLength(item.valueKind(),
                                                             item.value());
                        if (nYAxis.hasValue()) {
                            yAxis = nYAxis.getValue();
                        }
                    }
                }
            }

            if (list->size() == 3) {
                Optional<Length> nZAxis = LengthUtil::convertValueToLength(
                    (*list)[2].valueKind(), (*list)[2].value());
                if (nZAxis.hasValue()) {
                    zAxis = nZAxis.getValue();
                }
            }

            style->setTransformOriginValue(xAxis, yAxis, zAxis);
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }

        break;
    case CSSStyleValuePair::KeyKind::UnicodeBidi:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->m_unicodeBidi = parentStyle->m_unicodeBidi;
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->m_unicodeBidi = UnicodeBidiValue::NormalUnicodeBidiValue;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::UnicodeBidiValueKind) {
            style->setUnicodeBidi(newCssValue.unicodeBidiValue());
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::BoxSizing:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            style->m_boxSizing = parentStyle->m_boxSizing;
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->m_boxSizing = BoxSizingValue::ContentBoxBoxSizingValue;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::BoxSizingValueKind) {
            style->setBoxSizing(newCssValue.boxSizingValue());
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::BoxOrient:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->m_boxOrient = BoxOrientValue::HorizontalBoxOrientValue;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->m_boxOrient = parentStyle->m_boxOrient;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::BoxOrientValueKind) {
            style->setBoxOrient(newCssValue.boxOrientValue());
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::Content:
        // Initial value is normal and it computes to 'none' for the
        // :before and :after pseudo-elements.
        style->clearContent();
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Initial ||
            newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit ||
            newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else {
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::ValueListKind);
            ValueList* list = newCssValue.multiValue();
            for (unsigned int i = 0; i < list->size(); i++) {
                const CSSStyleValuePair& item = (*list)[i];
                if (item.valueKind() == CSSStyleValuePair::ValueKind::None ||
                    item.valueKind() == CSSStyleValuePair::ValueKind::Normal) {
                    return;
                } else if (item.valueKind() ==
                           CSSStyleValuePair::ValueKind::UrlValueKind) {
                    style->setContentImage(item.urlValue(origin));
                } else if (item.valueKind() ==
                           CSSStyleValuePair::ValueKind::StringValueKind) {
                    style->setContentText(item.stringValue());
                } else if (item.valueKind() ==
                           CSSStyleValuePair::ValueKind::Attr) {
                    Optional<String*> attrValue = element->getAttribute(
                        element->document()->createAttributeName(
                            item.attrValue()));
                    if (attrValue.hasValue()) {
                        style->setContentText(attrValue.getValue());
                    }
                    style->m_styleDamageSource =
                        (StyleDamageSource)(style->m_styleDamageSource |
                                            StyleDamageFromAttribute);

                    m_ruleSetAttrFilter.push_back(
                        element->document()
                            ->createAttributeName(item.attrValue())
                            .localNameAtomic());
                } else if (item.valueKind() == CSSStyleValuePair::ValueKind::
                                                   CounterFunctionValueKind) {
                    CSSCounterFunction* v = item.counterFunctionValue();
                    Optional<String*> sp = v->separator();
                    Optional<AtomicString> counterName = v->style();
                    const CounterStyle* counter =
                        counterName ? element->styleResolver().counterStyle(
                                          counterName.getValue().string())
                                    : CounterStyle::getDecimalCounter(
                                          element->starfish());
                    if (sp.hasValue()) {
                        style->setContentCounters(v->name(), sp.getValue(),
                                                  counter);
                    } else {
                        style->setContentCounter(v->name(), counter);
                    }
                } else if (item.valueKind() ==
                           CSSStyleValuePair::ValueKind::QuoteValueKind) {
                    style->setContentQuote(item.quoteValue());
                } else {
                    STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
                }
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::FlexDirection:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->m_flexDirection = FlexDirectionValue::RowFlexDirectionValue;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->m_flexDirection = parentStyle->m_flexDirection;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::FlexDirectionValueKind) {
            style->setFlexDirection(newCssValue.flexDirectionValue());
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::FlexWrap:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->m_flexWrap = FlexWrapValue::NoWrapFlexWrapValue;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->m_flexWrap = parentStyle->m_flexWrap;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::FlexWrapValueKind) {
            style->setFlexWrap(newCssValue.flexWrapValue());
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::Order:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setOrder(0);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setOrder(parentStyle->order());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Int32) {
            style->setOrder(newCssValue.int32Value());
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::JustifyContent:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->m_justifyContent =
                JustifyContentValue::NormalJustifyContentValue;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->m_justifyContent = parentStyle->m_justifyContent;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::JustifyContentValueKind) {
            style->setJustifyContent(newCssValue.justifyContentValue());
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::AlignItems:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->m_alignItems = AlignItemValue::StretchAlignItemValue;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->m_alignItems = parentStyle->m_alignItems;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::AlignItemValueKind) {
            style->setAlignItems(newCssValue.alignItemValue());
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::AlignSelf:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Initial ||
            newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset ||
            newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Auto) {
            style->m_alignSelfSpecifiedByUser = false;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->m_alignSelfSpecifiedByUser = false;
            style->m_alignSelf = parentStyle->m_alignSelf;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::AlignItemValueKind) {
            style->m_alignSelfSpecifiedByUser = true;
            style->setAlignSelf(newCssValue.alignItemValue());
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::JustifyItems:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->m_justifyItems = AlignItemValue::StretchAlignItemValue;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->m_justifyItems = parentStyle->m_justifyItems;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::AlignItemValueKind) {
            style->setJustifyItems(newCssValue.alignItemValue());
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::JustifySelf:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Initial ||
            newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset ||
            newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Auto) {
            style->m_justifySelfSpecifiedByUser = false;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->m_justifySelfSpecifiedByUser = false;
            style->m_justifySelf = parentStyle->m_justifySelf;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::AlignItemValueKind) {
            style->m_justifySelfSpecifiedByUser = true;
            style->setJustifySelf(newCssValue.alignItemValue());
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::AlignContent:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->m_alignContent = AlignContentValue::StretchAlignContentValue;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->m_alignContent = parentStyle->m_alignContent;
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::AlignContentValueKind) {
            style->setAlignContent(newCssValue.alignContentValue());
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::FlexGrow:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setFlexGrow(0);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setFlexGrow(parentStyle->flexGrow());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Number) {
            style->setFlexGrow(newCssValue.numberValue());
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::FlexShrink:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setFlexShrink(1);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setFlexShrink(parentStyle->flexShrink());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Number) {
            style->setFlexShrink(newCssValue.numberValue());
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::FlexBasis:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Initial ||
            newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset ||
            newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Auto) {
            style->setFlexBasis(FlexBasisData());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setFlexBasis(parentStyle->flexBasis());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::FlexBasisValueKind) {
            style->setFlexBasis(FlexBasisData(newCssValue.flexBasisValue() ==
                                                      ContentFlexBasisValue
                                                  ? FlexBasisData::Content
                                                  : FlexBasisData::Width));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Length) {
            Length length = newCssValue.cssLengthValue().toLength();
            if (length.isAuto()) {
                style->setFlexBasis(FlexBasisData(FlexBasisData::Width));
            } else {
                style->setFlexBasis(
                    FlexBasisData(FlexBasisData::Width, length));
            }
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Percentage) {
            Length length =
                Length(Length::Percent, newCssValue.percentageValue());
            style->setFlexBasis(FlexBasisData(FlexBasisData::Width, length));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::CalcValueKind) {
            Optional<Length> maybeLength = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (maybeLength) {
                style->setFlexBasis(
                    FlexBasisData(FlexBasisData::Width, maybeLength.value()));
            } else {
                style->setFlexBasis(FlexBasisData(FlexBasisData::Width,
                                                  Length(Length::Fixed, 0)));
            }
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::Fill:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Initial) {
            style->setFill(new StylePaintData());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Inherit) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setFill(parentStyle->fill());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::None) {
            style->setFill(new StylePaintData(Unit::Color(0, 0, 0, 0)));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::ColorValueKind) {
            style->setFill(new StylePaintData(newCssValue.colorValue()));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::UnresolvedColorValueKind) {
            style->setPendingColor(CSSStyleValuePair::KeyKind::Fill,
                                   newCssValue.unresolvedColorValue());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::NamedColorValueKind) {
            if (newCssValue.namedColorValue() == NamedColor::currentColor) {
                style->setFill(new StylePaintData(NamedColor::currentColor));
            } else {
                style->setFill(new StylePaintData(NamedColor::namedColorToColor(
                    newCssValue.namedColorValue())));
            }
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::UrlValueKind) {
            String* urlString = newCssValue.urlStringValue();
            if (urlString->startsWith("#")) {
                AtomicString as = AtomicString::createAtomicString(
                    element->starfish(),
                    urlString->substring(1, urlString->length() - 1));
                style->setFill(new StylePaintData(urlString, as));
            } else {
                style->setFill(new StylePaintData(urlString, nullptr));
            }
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::FillRule:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Initial) {
            style->setFillRule(FillRuleValue::FillRuleNonZero);
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Inherit) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setFillRule(parentStyle->fillRule());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::FillRuleValueKind) {
            style->setFillRule(newCssValue.fillRuleValue());
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::FillOpacity:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Initial) {
            style->setFillOpacity(1);
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Inherit) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setFillOpacity(parentStyle->fillOpacity());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Number) {
            style->setFillOpacity(newCssValue.numberValue());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::CalcValueKind) {
            // The opacity parser it shares takes a number calc(), which
            // clamps to [0, 1] like opacity.
            float number = newCssValue.calcValue()->numberValue();
            style->setFillOpacity(number < 0 ? 0
                                             : (number > 1.0 ? 1.0 : number));
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::StopColor:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
        case CSSStyleValuePair::ValueKind::Unset:
        case CSSStyleValuePair::ValueKind::Initial:
        case CSSStyleValuePair::ValueKind::None:
            style->setStopColor(new StylePaintData(Unit::Color(0, 0, 0, 0xff)));
            break;
        case CSSStyleValuePair::ValueKind::ColorValueKind:
            style->setStopColor(new StylePaintData(newCssValue.colorValue()));
            break;
        case CSSStyleValuePair::ValueKind::NamedColorValueKind:
            if (newCssValue.namedColorValue() == NamedColor::currentColor) {
                style->setStopColor(
                    new StylePaintData(NamedColor::currentColor));
            } else {
                style->setStopColor(
                    new StylePaintData(NamedColor::namedColorToColor(
                        newCssValue.namedColorValue())));
            }
            break;
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::StopOpacity: {
        CSSStyleValuePair::ValueKind valueKind = newCssValue.valueKind();
        if ((valueKind == CSSStyleValuePair::ValueKind::Inherit) ||
            (valueKind == CSSStyleValuePair::ValueKind::Unset) ||
            (valueKind == CSSStyleValuePair::ValueKind::Initial)) {
            style->setStopOpacity(1.0);
        } else if (valueKind == CSSStyleValuePair::ValueKind::Number) {
            float rawValue = newCssValue.numberValue();
            style->setStopOpacity(
                rawValue < 0 ? 0 : (rawValue > 1.0 ? 1.0 : rawValue));
        } else if (valueKind == CSSStyleValuePair::ValueKind::Percentage) {
            float rawValue = newCssValue.percentageValue();
            style->setStopOpacity(
                rawValue < 0 ? 0 : (rawValue > 1.0 ? 1.0 : rawValue));
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
    } break;
    case CSSStyleValuePair::KeyKind::Stroke:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Initial) {
            style->setStroke(new StylePaintData());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Inherit) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setStroke(parentStyle->stroke());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::None) {
            style->setStroke(new StylePaintData(Unit::Color(0, 0, 0, 0)));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::ColorValueKind) {
            style->setStroke(new StylePaintData(newCssValue.colorValue()));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::UnresolvedColorValueKind) {
            style->setPendingColor(CSSStyleValuePair::KeyKind::Stroke,
                                   newCssValue.unresolvedColorValue());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::NamedColorValueKind) {
            if (newCssValue.namedColorValue() == NamedColor::currentColor) {
                style->setStroke(new StylePaintData(NamedColor::currentColor));
            } else {
                style->setStroke(
                    new StylePaintData(NamedColor::namedColorToColor(
                        newCssValue.namedColorValue())));
            }
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::UrlValueKind) {
            String* urlString = newCssValue.urlStringValue();
            if (urlString->startsWith("#")) {
                AtomicString as = AtomicString::createAtomicString(
                    element->starfish(),
                    urlString->substring(1, urlString->length() - 1));
                style->setStroke(new StylePaintData(urlString, as));
            } else {
                style->setStroke(new StylePaintData(urlString, nullptr));
            }
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::StrokeWidth:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Initial) {
            style->setStrokeWidth(Length(Length::Fixed, 1));
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Inherit) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setStrokeWidth(parentStyle->strokeWidth());
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setStrokeWidth(length.getValue());
            } else {
                style->setStrokeWidth(Length());
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::X:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setX(Length(Length::Fixed, 0));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            style->setX(parentStyle->x());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setX(length.getValue());
            } else {
                style->setX(Length());
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::Y:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setY(Length(Length::Fixed, 0));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            style->setY(parentStyle->y());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setY(length.getValue());
            } else {
                style->setY(Length());
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::X1:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setX1(Length(Length::Fixed, 0));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            style->setX1(parentStyle->x1());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setX1(length.getValue());
            } else {
                style->setX1(Length());
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::Y1:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setY1(Length(Length::Fixed, 0));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            style->setY1(parentStyle->y1());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setY1(length.getValue());
            } else {
                style->setY1(Length());
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::X2:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setX2(Length(Length::Fixed, 0));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            style->setX2(parentStyle->x2());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setX2(length.getValue());
            } else {
                style->setX2(Length());
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::Y2:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setY2(Length(Length::Fixed, 0));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            style->setY2(parentStyle->y2());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setY2(length.getValue());
            } else {
                style->setY2(Length());
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::R:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setR(Length(Length::Fixed, 0));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            style->setR(parentStyle->r());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setR(length.getValue());
            } else {
                style->setR(Length());
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::D:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setD(String::emptyString);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            style->setD(parentStyle->d());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else {
            style->setD(newCssValue.pathFunctionValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::CX:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setCX(Length(Length::Fixed, 0));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            style->setCX(parentStyle->cx());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setCX(length.getValue());
            } else {
                style->setCX(Length());
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::CY:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setCY(Length(Length::Fixed, 0));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            style->setCY(parentStyle->cy());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setCY(length.getValue());
            } else {
                style->setCY(Length());
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::RX:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setRX(Length(Length::Fixed, 0));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            style->setRX(parentStyle->rx());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setRX(length.getValue());
            } else {
                style->setRX(Length());
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::RY:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setRY(Length(Length::Fixed, 0));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            style->setRY(parentStyle->ry());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else {
            Optional<Length> length = LengthUtil::convertValueToLength(
                newCssValue.valueKind(), newCssValue.value());
            if (length.hasValue()) {
                style->setRY(length.getValue());
            } else {
                style->setRY(Length());
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::ObjectFit:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setObjectFit(ObjectFitValue::FillObjectFitValue);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            style->setObjectFit(parentStyle->objectFit());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::ObjectFitValueKind) {
            style->setObjectFit(newCssValue.objectFitValue());
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::AspectRatio:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Auto)) {
            style->clearAspectRatio();
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            if (parentStyle->hasAspectRatio()) {
                style->setAspectRatio(parentStyle->aspectRatio(),
                                      parentStyle->aspectRatioWithAuto());
            } else {
                style->clearAspectRatio();
            }
        } else if (newCssValue.valueKind() ==
                       CSSStyleValuePair::ValueKind::AspectRatioValueKind ||
                   newCssValue.valueKind() ==
                       CSSStyleValuePair::ValueKind::AutoAspectRatioValueKind) {
            style->setAspectRatio(
                newCssValue.aspectRatioValue(),
                newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::AutoAspectRatioValueKind);
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::ObjectPosition:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Inherit) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setObjectPosition(parentStyle->objectPositionX(),
                                     parentStyle->objectPositionY());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Initial) {
            style->setObjectPosition(Length(Length::Percent, 0.5f),
                                     Length(Length::Percent, 0.5f));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::ValueListKind) {
            ValueList* list = newCssValue.multiValue();
            Length x, y;

            x = Length(Length::Percent, 0.5f);
            y = Length(Length::Percent, 0.5f);

            for (unsigned int i = 0; i < std::min(list->size(), (size_t)2);
                 i++) {
                const CSSStyleValuePair& item = (*list)[i];
                if (item.valueKind() ==
                    CSSStyleValuePair::ValueKind::SideValueKind) {
                    if (item.sideValue() == SideValue::LeftSideValue) {
                        x = Length(Length::Percent, 0.0f);
                    } else if (item.sideValue() == SideValue::RightSideValue) {
                        x = Length(Length::Percent, 1.0f);
                    } else if (item.sideValue() == SideValue::CenterSideValue) {
                    } else if (item.sideValue() == SideValue::TopSideValue) {
                        y = Length(Length::Percent, 0.0f);
                    } else if (item.sideValue() == SideValue::BottomSideValue) {
                        y = Length(Length::Percent, 1.0f);
                    }
                } else if (item.valueKind() ==
                           CSSStyleValuePair::ValueKind::ValuePairKind) {
                    const CSSStyleValuePair& first = item.pairValue()->first();
                    const CSSStyleValuePair& second =
                        item.pairValue()->second();
                    if (first.valueKind() ==
                        CSSStyleValuePair::ValueKind::SideValueKind) {
                        if (i == 0) {
                            if (first.sideValue() == SideValue::LeftSideValue) {
                                Optional<Length> nX =
                                    LengthUtil::convertValueToLength(
                                        second.valueKind(), second.value());
                                if (nX.hasValue()) {
                                    x = nX.getValue();
                                }
                            } else if (first.sideValue() ==
                                       SideValue::RightSideValue) {
                                Optional<Length> nX =
                                    farSideOffsetToLength(second);
                                if (nX.hasValue()) {
                                    x = nX.getValue();
                                }
                            }
                        } else {
                            if (first.sideValue() == SideValue::TopSideValue) {
                                Optional<Length> nY =
                                    LengthUtil::convertValueToLength(
                                        second.valueKind(), second.value());
                                if (nY.hasValue()) {
                                    y = nY.getValue();
                                }
                            } else if (first.sideValue() ==
                                       SideValue::BottomSideValue) {
                                Optional<Length> nY =
                                    farSideOffsetToLength(second);
                                if (nY.hasValue()) {
                                    y = nY.getValue();
                                }
                            }
                        }
                    }
                } else {
                    if (i == 0) {
                        Optional<Length> nX = LengthUtil::convertValueToLength(
                            item.valueKind(), item.value());
                        if (nX.hasValue()) {
                            x = nX.getValue();
                        }
                    } else {
                        Optional<Length> nY = LengthUtil::convertValueToLength(
                            item.valueKind(), item.value());
                        if (nY.hasValue()) {
                            y = nY.getValue();
                        }
                    }
                }
            }

            style->setObjectPosition(x, y);
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::OutlineWidth:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setOutlineWidth(Length(Length::Fixed, 2));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setOutlineWidth(parentStyle->outlineWidth());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Length) {
            style->setOutlineWidth(newCssValue.lengthValue());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::CalcValueKind) {
            Optional<Length> length =
                LengthUtil::convertValueToLength(newCssValue);
            style->setOutlineWidth(length ? length.value()
                                          : Length(Length::Fixed, 0));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::BorderWidthValueKind) {
            if (newCssValue.borderWidthValue() ==
                BorderWidthValue::ThinBorderWidthValue) {
                style->setOutlineWidth(Length(Length::Fixed, 1));
            } else if (newCssValue.borderWidthValue() ==
                       BorderWidthValue::MediumBorderWidthValue) {
                style->setOutlineWidth(Length(Length::Fixed, 3));
            } else if (newCssValue.borderWidthValue() ==
                       BorderWidthValue::ThickBorderWidthValue) {
                style->setOutlineWidth(Length(Length::Fixed, 5));
            }
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::OutlineColor:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            if (style->hasRareComputeStyleData()) {
                OutlineData* outline =
                    style->rareComputedStyleData()->outline();
                if (outline) {
                    outline->border().clearColor();
                }
            }
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            // An inherited `currentcolor` follows this element's color.
            if (parentStyle->hasOutlineColor()) {
                style->setOutlineColor(parentStyle->outlineColor());
            } else if (style->hasOutlineColor()) {
                style->rareComputedStyleData()
                    ->outline()
                    ->border()
                    .clearColor();
            }
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::ColorValueKind) {
            style->setOutlineColor(newCssValue.colorValue());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::UnresolvedColorValueKind) {
            style->setPendingColor(CSSStyleValuePair::KeyKind::OutlineColor,
                                   newCssValue.unresolvedColorValue());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::NamedColorValueKind) {
            if (newCssValue.namedColorValue() == NamedColor::currentColor) {
                if (style->hasRareComputeStyleData()) {
                    OutlineData* outline =
                        style->rareComputedStyleData()->outline();
                    if (outline) {
                        outline->border().clearColor();
                    }
                }
            } else {
                style->setOutlineColor(NamedColor::namedColorToColor(
                    newCssValue.namedColorValue()));
            }
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::OutlineStyle:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setOutlineStyle(parentStyle->outlineStyle());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Unset)) {
            style->setOutlineStyle(BorderStyleValue::NoneBorderStyleValue);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::BorderStyleValueKind) {
            style->setOutlineStyle(newCssValue.borderStyleValue());
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::OutlineOffset:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setOutlineOffset(Length(Length::Fixed, 0));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setOutlineOffset(parentStyle->outlineOffset());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Length) {
            style->setOutlineOffset(newCssValue.lengthValue());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::CalcValueKind) {
            Optional<Length> length =
                LengthUtil::convertValueToLength(newCssValue);
            style->setOutlineOffset(length ? length.value()
                                           : Length(Length::Fixed, 0));
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;
    case CSSStyleValuePair::KeyKind::TextTransform:
        if ((newCssValue.valueKind() ==
             CSSStyleValuePair::ValueKind::Initial) ||
            (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset)) {
            style->setTextTransform(NoneTextTransformValue);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            style->setTextTransform(parentStyle->textTransform());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::TextTransformValueKind) {
            style->setTextTransform(newCssValue.textTransformValue());
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        break;

#define BORDER_RADIUS_APPLY(AB, ab, AA, BB)                                   \
    case CSSStyleValuePair::KeyKind::Border##AB##Radius:                      \
        if ((newCssValue.valueKind() ==                                       \
             CSSStyleValuePair::ValueKind::Initial) ||                        \
            (newCssValue.valueKind() ==                                       \
             CSSStyleValuePair::ValueKind::Unset)) {                          \
            style->setBorder##AB##Radius(Length(Length::Fixed, 0),            \
                                         Length(Length::Fixed, 0));           \
        } else if (newCssValue.valueKind() ==                                 \
                   CSSStyleValuePair::ValueKind::Inherit) {                   \
            parentStyle->markSomeNonInheritMemberExplicitlyInherited(         \
                newCssValue.keyKind());                                       \
            const auto& p = parentStyle->borderRadius();                      \
            style->setBorder##AB##Radius(p.m_##ab##AA, p.m_##ab##BB);         \
        } else if (newCssValue.valueKind() ==                                 \
                   CSSStyleValuePair::ValueKind::ValueListKind) {             \
            const auto& vl = newCssValue.multiValue();                        \
            STARFISH_ASSERT(vl->size() == 1 || vl->size() == 2);              \
            Length v1;                                                        \
            Length v2;                                                        \
            const auto& v = vl->at(0);                                        \
            if (v.valueKind() == CSSStyleValuePair::ValueKind::Initial) {     \
                v1 = v2 = Length(Length::Fixed, 0);                           \
            } else if (v.valueKind() ==                                       \
                       CSSStyleValuePair::ValueKind::Inherit) {               \
                v1 = parentStyle->borderRadius().m_##ab##AA;                  \
                v2 = parentStyle->borderRadius().m_##ab##BB;                  \
            } else {                                                          \
                v1 = v2 = v.toLengthValue();                                  \
            }                                                                 \
            if (vl->size() == 2) {                                            \
                const auto& v = vl->at(1);                                    \
                if (v.valueKind() == CSSStyleValuePair::ValueKind::Initial) { \
                    v2 = Length(Length::Fixed, 0);                            \
                } else if (v.valueKind() ==                                   \
                           CSSStyleValuePair::ValueKind::Inherit) {           \
                    v2 = parentStyle->borderRadius().m_##ab##BB;              \
                } else {                                                      \
                    v2 = v.toLengthValue();                                   \
                }                                                             \
            }                                                                 \
            style->setBorder##AB##Radius(v1, v2);                             \
        } else {                                                              \
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();                     \
        }                                                                     \
        break;
        BORDER_RADIUS_APPLY(TopLeft, topLeft, Horizontal, Vertical)
        BORDER_RADIUS_APPLY(TopRight, topRight, Horizontal, Vertical)
        BORDER_RADIUS_APPLY(BottomRight, bottomRight, Horizontal, Vertical)
        BORDER_RADIUS_APPLY(BottomLeft, bottomLeft, Horizontal, Vertical)
    case CSSStyleValuePair::KeyKind::Clip:
        if (newCssValue.valueKind() ==
            CSSStyleValuePair::ValueKind::RectValueKind) {
            style->setClip(newCssValue.clip());
        } else if (newCssValue.valueKind() ==
                       CSSStyleValuePair::ValueKind::Initial ||
                   newCssValue.valueKind() ==
                       CSSStyleValuePair::ValueKind::Unset) {
            style->setClip(nullptr);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            style->setClip(parentStyle->clip());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Auto) {
            style->setClip(nullptr);
        }
        break;
    case CSSStyleValuePair::KeyKind::ClipPath:
        // A shape and a url() are mutually exclusive; the inherit/initial
        // branches below only reset the url, so drop any shape up front.
        style->setClipPathShape(nullptr);
        if (newCssValue.valueKind() ==
            CSSStyleValuePair::ValueKind::UrlValueKind) {
            style->setClipPath(newCssValue.urlStringValue());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::ClipPathShapeValueKind) {
            // The specified value is shared between elements; the computed
            // copy gets its own lengths resolved.
            style->setClipPath(String::emptyString);
            style->setClipPathShape(newCssValue.clipPathShape()->clone());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::None) {
            style->setClipPath(String::emptyString);
        } else if (newCssValue.valueKind() ==
                       CSSStyleValuePair::ValueKind::Initial ||
                   newCssValue.valueKind() ==
                       CSSStyleValuePair::ValueKind::Unset) {
            style->setClipPath(String::emptyString);
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            style->setClipPath(parentStyle->clipPath());
            if (auto shape = parentStyle->clipPathShape()) {
                style->setClipPathShape(shape->clone());
            }
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Auto) {
            style->setClipPath(String::emptyString);
        }
        break;
    case CSSStyleValuePair::KeyKind::ListStyleType:
        if (newCssValue.valueKind() == CSSStyleValuePair::Inherit ||
            newCssValue.valueKind() == CSSStyleValuePair::Unset) {
            style->setListStyleType(
                parentStyle->listStyleData().typeData(element->starfish()));
        } else if (newCssValue.valueKind() == CSSStyleValuePair::None) {
            style->setListStyleType(
                CounterStyle::getNoneCounter(element->starfish()));
        } else if (newCssValue.valueKind() == CSSStyleValuePair::Initial) {
            style->setListStyleType(
                CounterStyle::getDiscCounter(element->starfish()));
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::AtomicStringValueKind) {
            const AtomicString& counterName = newCssValue.atomicStringValue();
            style->setListStyleType(
                element->styleResolver().counterStyle(counterName.string()));
        } else {
            style->setListStyleType(newCssValue.stringValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::ListStyleImage:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit ||
            newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset) {
            style->setListStyleImage(parentStyle->listStyleData().image());
        } else if ((newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::Initial) ||
                   (newCssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::None)) {
            style->setListStyleImage(String::emptyString);
        } else {
            style->setListStyleImage(newCssValue.urlValue(origin));
        }
        break;
    case CSSStyleValuePair::KeyKind::ListStylePosition:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit ||
            newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Unset) {
            style->setListStylePosition(parentStyle->listStylePosition());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Initial) {
            style->setListStylePosition(
                ListStylePositionValue::ListStylePositionOutside);
        } else {
            style->setListStylePosition(newCssValue.listStylePositionValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::UserSelect:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
            style->setUserSelect(parentStyle->userSelect());
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            break;
        case CSSStyleValuePair::ValueKind::Initial:
        case CSSStyleValuePair::ValueKind::Unset:
        case CSSStyleValuePair::ValueKind::Auto:
            style->setUserSelect(UserSelectValue::NoneUserSelectValue);
            break;
        default:
            STARFISH_ASSERT(CSSStyleValuePair::ValueKind::UserSelectValueKind ==
                            newCssValue.valueKind());
            style->setUserSelect(newCssValue.userSelectValue());
            break;
        }
        break;
    case CSSStyleValuePair::KeyKind::Hyphens:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
        case CSSStyleValuePair::ValueKind::Unset:
            style->setHyphens(parentStyle->hyphens());
            break;
        case CSSStyleValuePair::ValueKind::Initial:
        case CSSStyleValuePair::ValueKind::Auto:
            style->setHyphens(HyphensValue::NoneHyphensValue);
            break;
        default:
            STARFISH_ASSERT(CSSStyleValuePair::ValueKind::HyphensValueKind ==
                            newCssValue.valueKind());
            style->setHyphens(newCssValue.hyphensValue());
            break;
        }
        break;
    case CSSStyleValuePair::KeyKind::LineBreak:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
        case CSSStyleValuePair::ValueKind::Unset:
            style->setLineBreak(parentStyle->lineBreak());
            break;
        case CSSStyleValuePair::ValueKind::Initial:
            style->setLineBreak(LineBreakValue::AutoLineBreakValue);
            break;
        default:
            STARFISH_ASSERT(CSSStyleValuePair::ValueKind::LineBreakValueKind ==
                            newCssValue.valueKind());
            style->setLineBreak(newCssValue.lineBreakValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::WordBreak:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
        case CSSStyleValuePair::ValueKind::Unset:
            style->setWordBreak(parentStyle->wordBreak());
            break;
        case CSSStyleValuePair::ValueKind::Initial:
            style->setWordBreak(WordBreakValue::NormalWordBreakValue);
            break;
        default:
            STARFISH_ASSERT(CSSStyleValuePair::ValueKind::WordBreakValueKind ==
                            newCssValue.valueKind());
            style->setWordBreak(newCssValue.wordBreakValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::Appearance:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
        case CSSStyleValuePair::ValueKind::Unset:
            style->setAppearance(parentStyle->appearance());
            break;
        case CSSStyleValuePair::ValueKind::Initial:
            style->setAppearance(AppearanceValue::AutoAppearanceValue);
            break;
        default:
            STARFISH_ASSERT(CSSStyleValuePair::ValueKind::AppearanceValueKind ==
                            newCssValue.valueKind());
            style->setAppearance(newCssValue.appearanceValue());
        }
        break;
    case CSSStyleValuePair::KeyKind::GridTemplateColumns:
        if (newCssValue.valueKind() ==
            CSSStyleValuePair::ValueKind::GridTemplateUnits) {
            style->setGridTemplateColumns(newCssValue.gridTemplateUnits());
        }
        break;
    case CSSStyleValuePair::KeyKind::GridTemplateRows:
        if (newCssValue.valueKind() ==
            CSSStyleValuePair::ValueKind::GridTemplateUnits) {
            style->setGridTemplateRows(newCssValue.gridTemplateUnits());
        }
        break;
    case CSSStyleValuePair::KeyKind::GridAutoColumns:
        if (newCssValue.valueKind() ==
            CSSStyleValuePair::ValueKind::GridTemplateUnits) {
            style->setGridAutoColumns(newCssValue.gridTemplateUnits());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            if (auto* sizes = parentStyle->gridAutoColumns()) {
                style->setGridAutoColumns(sizes);
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::GridAutoRows:
        if (newCssValue.valueKind() ==
            CSSStyleValuePair::ValueKind::GridTemplateUnits) {
            style->setGridAutoRows(newCssValue.gridTemplateUnits());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            if (auto* sizes = parentStyle->gridAutoRows()) {
                style->setGridAutoRows(sizes);
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::GridAutoFlow:
        if (newCssValue.valueKind() ==
            CSSStyleValuePair::ValueKind::KeywordValueKind) {
            style->setGridAutoFlow(newCssValue.keywordValue());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setGridAutoFlow(parentStyle->gridAutoFlow().valueOrNull());
        }
        break;
    case CSSStyleValuePair::KeyKind::CaretColor:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
        case CSSStyleValuePair::ValueKind::Unset:
            style->setCaretColor(parentStyle->caretColor());
            break;
        case CSSStyleValuePair::ValueKind::Initial:
            style->setCaretColor(Unit::Color(0, 0, 0, 255));
            break;
        case CSSStyleValuePair::ValueKind::ColorValueKind:
            style->setCaretColor(newCssValue.colorValue());
            break;
        case CSSStyleValuePair::ValueKind::UnresolvedColorValueKind:
            style->setPendingColor(CSSStyleValuePair::KeyKind::CaretColor,
                                   newCssValue.unresolvedColorValue());
            break;
        default:
            STARFISH_ASSERT(newCssValue.valueKind() ==
                            CSSStyleValuePair::ValueKind::NamedColorValueKind);
            if (newCssValue.namedColorValue() ==
                NamedColor::NamedColorValue::currentColor) {
                style->ensureInheritedRareData()->m_caretColor =
                    parentStyle->ensureInheritedRareData()->m_caretColor;
            } else {
                style->setCaretColor(NamedColor::namedColorToColor(
                    newCssValue.namedColorValue()));
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::CounterReset:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
        case CSSStyleValuePair::ValueKind::Unset:
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setCounterReset(parentStyle->counterReset());
            break;
        case CSSStyleValuePair::ValueKind::Initial:
        case CSSStyleValuePair::ValueKind::None:
            style->setCounterReset(nullptr);
            break;
        default:
            ValueList* list = newCssValue.multiValue();
            size_t size = list->size();
            STARFISH_ASSERT(size % 2 == 0);
            for (size_t i = 0; i < size; i += 2) {
                style->setCounterResetItem(list->at(i).atomicStringValue(),
                                           list->at(i + 1).int32Value());
            }
            break;
        }
        break;
    case CSSStyleValuePair::KeyKind::CounterIncrement:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
        case CSSStyleValuePair::ValueKind::Unset:
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setCounterIncrement(parentStyle->counterIncrement());
            break;
        case CSSStyleValuePair::ValueKind::Initial:
        case CSSStyleValuePair::ValueKind::None:
            style->setCounterIncrement(nullptr);
            break;
        default:
            ValueList* list = newCssValue.multiValue();
            size_t size = list->size();
            STARFISH_ASSERT(size % 2 == 0);
            for (size_t i = 0; i < size; i += 2) {
                style->setCounterIncrementItem(list->at(i).atomicStringValue(),
                                               list->at(i + 1).int32Value());
            }
            break;
        }
        break;
    case CSSStyleValuePair::KeyKind::GridColumnStart:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::StringValueKind:
            style->setGridColumnStart(newCssValue.stringValue());
            break;
        default:
            break;
        }
        break;
    case CSSStyleValuePair::KeyKind::GridColumnEnd:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::StringValueKind:
            style->setGridColumnEnd(newCssValue.stringValue());
            break;
        default:
            break;
        }
        break;
    case CSSStyleValuePair::KeyKind::GridRowStart:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::StringValueKind:
            style->setGridRowStart(newCssValue.stringValue());
            break;
        default:
            break;
        }
        break;
    case CSSStyleValuePair::KeyKind::GridRowEnd:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::StringValueKind:
            style->setGridRowEnd(newCssValue.stringValue());
            break;
        default:
            break;
        }
        break;
    case CSSStyleValuePair::KeyKind::GridTemplateAreas:
        style->resetGridTemplateAreas();
        if (newCssValue.valueKind() ==
            CSSStyleValuePair::ValueKind::GridTemplateAreasValueKind) {
            style->setGridTemplateAreas(newCssValue.gridTemplateAreas());
        }
        break;
    case CSSStyleValuePair::KeyKind::GridArea:
        if (newCssValue.valueKind() ==
            CSSStyleValuePair::ValueKind::ValueListKind) {
            auto list = newCssValue.multiValue();
            if (list) {
                style->setGridRowStart(list->at(0).stringValue());
                style->setGridColumnStart(list->at(1).stringValue());
                style->setGridRowEnd(list->at(2).stringValue());
                style->setGridColumnEnd(list->at(3).stringValue());
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::GridRow:
        if (newCssValue.valueKind() ==
            CSSStyleValuePair::ValueKind::ValueListKind) {
            auto list = newCssValue.multiValue();
            if (list) {
                style->setGridRowStart(list->at(0).stringValue());
                style->setGridRowEnd(list->at(1).stringValue());
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::GridColumn:
        if (newCssValue.valueKind() ==
            CSSStyleValuePair::ValueKind::ValueListKind) {
            auto list = newCssValue.multiValue();
            if (list) {
                style->setGridColumnStart(list->at(0).stringValue());
                style->setGridColumnEnd(list->at(1).stringValue());
            }
        }
        break;
    case CSSStyleValuePair::KeyKind::ContainerType:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setContainerType(parentStyle->containerType());
            break;
        case CSSStyleValuePair::ValueKind::Initial:
        case CSSStyleValuePair::ValueKind::Unset:
            style->setContainerType(NormalContainerTypeValue);
            break;
        default:
            style->setContainerType(newCssValue.containerTypeValue());
            break;
        }
        break;
    case CSSStyleValuePair::KeyKind::ContainerName:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setContainerNames(parentStyle->containerNames());
            break;
        case CSSStyleValuePair::ValueKind::Initial:
        case CSSStyleValuePair::ValueKind::Unset:
        case CSSStyleValuePair::ValueKind::None:
            style->setContainerNames(nullptr);
            break;
        default: {
            ValueList* list = newCssValue.multiValue();
            ContainerNameList* names = new ContainerNameList();
            for (size_t i = 0; i < list->size(); i++) {
                names->push_back(list->at(i).atomicStringValue());
            }
            style->setContainerNames(names);
            break;
        }
        }
        break;
    case CSSStyleValuePair::KeyKind::WillChange:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
        case CSSStyleValuePair::ValueKind::Unset:
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setWillChange(parentStyle->willChange());
            break;
        case CSSStyleValuePair::ValueKind::Initial:
        case CSSStyleValuePair::ValueKind::Auto:
            style->setWillChange(nullptr);
            break;
        default:
            ValueList* list = newCssValue.multiValue();
            size_t size = list->size();
            auto willChangeData = new WillChangeData();
            for (size_t i = 0; i < size; i++) {
                const AtomicString& item = list->at(i).atomicStringValue();
                if (item.string()->equals("contents")) {
                    willChangeData->setContents();
                    continue;
                }
                if (item.string()->equals("scroll-position")) {
                    willChangeData->setScrollPosition();
                    continue;
                }

                if (item.string()->equals("transform") ||
                    item.string()->equals("translate") ||
                    item.string()->equals("rotate") ||
                    item.string()->equals("scale")) {
                    willChangeData->setTransform();
                }

                if (item.string()->equals("opacity")) {
                    willChangeData->setOpacity();
                }

                willChangeData->push_back(item);
            }
            style->setWillChange(willChangeData);
            break;
        }
        break;
    case CSSStyleValuePair::KeyKind::ColumnCount:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setColumnCount(parentStyle->columnCount());
            break;
        case CSSStyleValuePair::ValueKind::CalcValueKind: {
            // css-values-4 #calc-range: rounded to the nearest integer and
            // clamped to the property's range [1, inf].
            double rounded =
                std::floor(newCssValue.calcValue()->numberValue() + 0.5);
            rounded =
                std::max(1.0, std::min(static_cast<double>(
                                           std::numeric_limits<int32_t>::max()),
                                       rounded));
            style->setColumnCount(static_cast<int32_t>(rounded));
        } break;
        case CSSStyleValuePair::ValueKind::Int32:
            style->setColumnCount(newCssValue.int32Value());
            break;
        default:
            style->setColumnCount(0);
            break;
        }
        break;
    case CSSStyleValuePair::KeyKind::ColumnWidth:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setColumnWidth(parentStyle->columnWidth());
            break;
        case CSSStyleValuePair::ValueKind::Length:
            style->setColumnWidth(newCssValue.lengthValue());
            break;
        case CSSStyleValuePair::ValueKind::CalcValueKind: {
            Optional<Length> length =
                LengthUtil::convertValueToLength(newCssValue);
            style->setColumnWidth(length ? length.value()
                                         : Length(Length::Fixed, 0));
        } break;
        default:
            style->setColumnWidth(Length());
            break;
        }
        break;
    case CSSStyleValuePair::KeyKind::ColumnRuleWidth:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setColumnRuleWidth(parentStyle->columnRule().width());
            break;
        case CSSStyleValuePair::ValueKind::Length:
            style->setColumnRuleWidth(newCssValue.lengthValue());
            break;
        case CSSStyleValuePair::ValueKind::CalcValueKind: {
            Optional<Length> length =
                LengthUtil::convertValueToLength(newCssValue);
            style->setColumnRuleWidth(length ? length.value()
                                             : Length(Length::Fixed, 0));
        } break;
        case CSSStyleValuePair::ValueKind::BorderWidthValueKind:
            switch (newCssValue.borderWidthValue()) {
            case BorderWidthValue::ThinBorderWidthValue:
                style->setColumnRuleWidth(Length(Length::Fixed, 1));
                break;
            case BorderWidthValue::ThickBorderWidthValue:
                style->setColumnRuleWidth(Length(Length::Fixed, 5));
                break;
            default:
                style->setColumnRuleWidth(Length(Length::Fixed, 3));
                break;
            }
            break;
        default:
            style->setColumnRuleWidth(Length(Length::Fixed, 3));
            break;
        }
        break;
    case CSSStyleValuePair::KeyKind::ColumnRuleStyle:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setColumnRuleStyle(parentStyle->columnRule().style());
            break;
        case CSSStyleValuePair::ValueKind::BorderStyleValueKind:
            style->setColumnRuleStyle(newCssValue.borderStyleValue());
            break;
        default:
            style->setColumnRuleStyle(BorderStyleValue::NoneBorderStyleValue);
            break;
        }
        break;
    case CSSStyleValuePair::KeyKind::ColumnRuleColor:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setColumnRuleColor(parentStyle->columnRuleColor());
            break;
        case CSSStyleValuePair::ValueKind::ColorValueKind:
            style->setColumnRuleColor(newCssValue.colorValue());
            break;
        case CSSStyleValuePair::ValueKind::UnresolvedColorValueKind:
            style->setPendingColor(CSSStyleValuePair::KeyKind::ColumnRuleColor,
                                   newCssValue.unresolvedColorValue());
            break;
        case CSSStyleValuePair::ValueKind::NamedColorValueKind:
            if (newCssValue.namedColorValue() != NamedColor::currentColor) {
                style->setColumnRuleColor(NamedColor::namedColorToColor(
                    newCssValue.namedColorValue()));
                break;
            }
            style->clearColumnRuleColor();
            break;
        default:
            style->clearColumnRuleColor();
            break;
        }
        break;
    case CSSStyleValuePair::KeyKind::ColumnSpan:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setColumnSpan(parentStyle->columnSpan());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::ColumnSpanValueKind) {
            style->setColumnSpan(newCssValue.columnSpanValue());
        } else {
            style->setColumnSpan(NoneColumnSpanValue);
        }
        break;
    case CSSStyleValuePair::KeyKind::ColumnFill:
        if (newCssValue.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setColumnFill(parentStyle->columnFill());
        } else if (newCssValue.valueKind() ==
                   CSSStyleValuePair::ValueKind::ColumnFillValueKind) {
            style->setColumnFill(newCssValue.columnFillValue());
        } else {
            style->setColumnFill(BalanceColumnFillValue);
        }
        break;
#define APPLY_BREAK(Name, name)                                    \
    case CSSStyleValuePair::KeyKind::Name:                         \
        if (newCssValue.valueKind() ==                             \
            CSSStyleValuePair::ValueKind::Inherit) {               \
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();  \
            style->set##Name(parentStyle->name());                 \
        } else if (newCssValue.valueKind() ==                      \
                   CSSStyleValuePair::ValueKind::BreakValueKind) { \
            style->set##Name(newCssValue.breakValue());            \
        } else {                                                   \
            style->set##Name(AutoBreakValue);                      \
        }                                                          \
        break;
        APPLY_BREAK(BreakBefore, breakBefore)
        APPLY_BREAK(BreakAfter, breakAfter)
        APPLY_BREAK(BreakInside, breakInside)
#undef APPLY_BREAK
    case CSSStyleValuePair::KeyKind::BoxDecorationBreak:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
        case CSSStyleValuePair::ValueKind::Unset:
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setBoxDecorationBreak(parentStyle->boxDecorationBreak());
            break;
        case CSSStyleValuePair::ValueKind::Initial:
            style->setBoxDecorationBreak(SliceBoxDecorationBreakValue);
            break;
        default:
            style->setBoxDecorationBreak(newCssValue.boxDecorationBreakValue());
            break;
        }
        break;
    case CSSStyleValuePair::KeyKind::Filter:
        switch (newCssValue.valueKind()) {
        case CSSStyleValuePair::ValueKind::Inherit:
            MARK_SOME_NONE_INHERIT_MEMBER_EXPLICITLY_INHERITED();
            style->setFilter(parentStyle->filter()
                                 ? parentStyle->filter()->forInheritance()
                                 : nullptr);
            break;
        case CSSStyleValuePair::ValueKind::Initial:
        case CSSStyleValuePair::ValueKind::None:
        case CSSStyleValuePair::ValueKind::Unset:
            style->setFilter(nullptr);
            break;
        case CSSStyleValuePair::ValueKind::ValueListKind:
            style->setFilter(FilterFunctions::create(newCssValue));
            break;
        default:
            break;
        }
        break;
    case CSSStyleValuePair::KeyKind::Unknown:
        break;
    default:
        break;
    }
}

} // namespace Starfish
