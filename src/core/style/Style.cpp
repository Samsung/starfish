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
#include "core/style/QueryContainers.h"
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

StyleResolver::StyleResolver(Document* document, ShadowRoot* ownerShadowRoot)
    : DocumentHoldable(document)
    , m_usesFirstLineRule(false)
    , m_needsRecalcRuleSet(true)
    , m_hasSimplePseudoClassHostSelector(false)
    , m_hasSlottedSelector(false)
    , m_hasSlottedRuleInDocument(false)
    , m_sharesRuleSet(false)
    , m_mediumFontSize(document->webView()->defaultFontSize())
    , m_ownerShadowRoot(ownerShadowRoot)
    , m_mediaQueryEvaluator(nullptr)
    , m_ruleSet(new RuleSet())
    , m_nextRuleSetOrder(0)
    , m_resolvedVarDeclarationCount(0)
    , m_resolvedVarDeclarationTextBytes(0)
{
}

Element* StyleResolver::ownerHost() const
{
    return m_ownerShadowRoot ? m_ownerShadowRoot->host() : nullptr;
}

// The resolver that styles this shadow tree's host and the host's light-DOM
// children -- where promoted `:host` / `::slotted()` rules must live. That is
// the document resolver only while the host sits in the document tree; a host
// inside another shadow tree is styled by that tree's resolver (see
// Node::styleResolver), and promoting to the document would leave its rules
// unreachable.
StyleResolver& StyleResolver::hostTreeResolver()
{
    STARFISH_ASSERT(isShadowResolver());
    return ownerHost()->styleResolver();
}

ComputedStyle* StyleResolver::resolveDocumentStyle(Document* document)
{
    STARFISH_ASSERT(document != nullptr);

    ComputedStyle* ret = new ComputedStyle(m_mediumFontSize);
    ret->m_display = DisplayValue::BlockDisplayValue;
    ret->m_inheritedStyles.m_color = document->webView()->baseForegroundColor();
    ret->m_inheritedStyles.m_fontFamilyDatas =
        document->webView()->initialFontFamilyDatas();
    ret->m_inheritedStyles.m_textAlign = TextAlignValue::StartTextAlignValue;
    ret->m_inheritedStyles.m_direction = DirectionValue::LtrDirectionValue;
    ret->m_inheritedStyles.m_whiteSpace =
        WhiteSpaceValue::NormalWhiteSpaceValue;
    ret->loadResources(document);
    return ret;
}

StyleResolveContext::StyleResolveContext(
    Node* node, Optional<GCVector<ComputedStyle*>*> computedStylePool)
    : m_styleResolver(&node->styleResolver())
    , m_ancestorSelectorFilter(new AncestorSelectorFilter())
    , m_computedStylePool(computedStylePool ? computedStylePool.value()
                                            : new GCVector<ComputedStyle*>())
    , m_unrenderedStyles(nullptr)
{
    VectorWithInlineStorage<16, Node*, std::allocator<Node*>> tree;

    auto n = node->parentNode();
    while (n) {
        tree.push_back(n);
        n = n->parentNode();
    }

    for (size_t i = tree.size(); i > 0; i--) {
        m_ancestorSelectorFilter->pushNode(tree[i - 1]);
    }
}

StyleResolveContext::StyleResolveContext(StyleResolver* sr,
                                         StyleResolveContext& origin)
    : m_styleResolver(sr)
    , m_ancestorSelectorFilter(new AncestorSelectorFilter())
    , m_computedStylePool(origin.m_computedStylePool)
    , m_unrenderedStyles(nullptr)
{
}

StyleResolveContext::~StyleResolveContext()
{
}

void StyleResolveContext::pushIntoComputedStylePool(ComputedStyle* b)
{
    STARFISH_ASSERT(b != nullptr);
    memset(b, 0, sizeof(ComputedStyle));
    m_computedStylePool->push_back(b);
}

void* StyleResolveContext::allocateComputedStyle()
{
    if (hasItemInComputedStylePool()) {
        return takeFromComputedStylePool();
    } else {
        return ComputedStyle::operator new(sizeof(ComputedStyle));
    }
}

ComputedStyle* StyleResolveContext::styleOf(Element* element) const
{
    if (!element->style() && m_unrenderedStyles) {
        for (const auto& pair : *m_unrenderedStyles) {
            if (pair.first == element) {
                return pair.second;
            }
        }
    }
    return element->style();
}

CSSStyleValuePair::KeyKind CSSStyleValuePair::physicalInsetKey(
    KeyKind key, DirectionValue direction)
{
    const bool rtl = direction == DirectionValue::RtlDirectionValue;
    switch (key) {
    case InsetBlockStart:
        return Top;
    case InsetBlockEnd:
        return Bottom;
    case InsetInlineStart:
        return rtl ? Right : Left;
    case InsetInlineEnd:
        return rtl ? Left : Right;
    default:
        return key;
    }
}

CSSStyleValuePair::KeyKind CSSStyleValuePair::physicalBorderKey(
    KeyKind key, DirectionValue direction)
{
    const bool rtl = direction == DirectionValue::RtlDirectionValue;
    switch (key) {
    case BorderBlockStartWidth:
        return BorderTopWidth;
    case BorderBlockStartStyle:
        return BorderTopStyle;
    case BorderBlockStartColor:
        return BorderTopColor;
    case BorderBlockEndWidth:
        return BorderBottomWidth;
    case BorderBlockEndStyle:
        return BorderBottomStyle;
    case BorderBlockEndColor:
        return BorderBottomColor;
    case BorderInlineStartWidth:
        return rtl ? BorderRightWidth : BorderLeftWidth;
    case BorderInlineStartStyle:
        return rtl ? BorderRightStyle : BorderLeftStyle;
    case BorderInlineStartColor:
        return rtl ? BorderRightColor : BorderLeftColor;
    case BorderInlineEndWidth:
        return rtl ? BorderLeftWidth : BorderRightWidth;
    case BorderInlineEndStyle:
        return rtl ? BorderLeftStyle : BorderRightStyle;
    case BorderInlineEndColor:
        return rtl ? BorderLeftColor : BorderRightColor;
    default:
        return key;
    }
}

ComputedStyle* StyleResolver::resolveStyle(StyleResolveContext& ctx,
                                           Element* element,
                                           ComputedStyle* parent,
                                           bool loadResources)
{
    STARFISH_ASSERT(element != nullptr);
    STARFISH_ASSERT(parent != nullptr);

    ComputedStyle* style =
        new (ctx.allocateComputedStyle()) ComputedStyle(parent);

    if (loadResources) {
        element->m_hasRelationalStyle = false;
    }
    matchAllRules(ctx, element, style, parent);
    style->setIsInQueryContainer(parent->isInQueryContainer() ||
                                 style->containerType() !=
                                     NormalContainerTypeValue);

    // UA fullscreen sizing. The fullscreen element must fill the viewport
    // regardless of author rules. Browsers do this via a top-layer + UA
    // !important :fullscreen rule. starfish's UA stylesheet forbids !important
    // (see Document.cpp), and a normal UA rule loses the cascade to author
    // rules, so force it imperatively here after author rules are matched.
    // Needed because pages that embed a fullscreen-capable iframe (e.g.
    // YouTube) size the <iframe> for its in-flow box (`position:absolute;
    // inset:0`) and have no :fullscreen rule for it -- without this override
    // the iframe would stay inside its small embed rectangle when its content
    // goes fullscreen. This is the single source of truth for :fullscreen
    // styling; there is intentionally no matching rule in the UA stylesheet.
    if (element == element->document()->fullscreenElement()) {
        style->setPosition(PositionValue::FixedPositionValue);
        style->setLeft(Length(Length::Fixed, 0));
        style->setTop(Length(Length::Fixed, 0));
        style->setWidth(Length(Length::Percent, 1.0));
        style->setHeight(Length(Length::Percent, 1.0));
        // Opaque black backdrop behind the fullscreen content.
        style->setBackgroundColor(Unit::Color(0, 0, 0, 255));
        // Emulate the top layer: paint above all normally-stacked content.
        style->setZIndex(2147483647);
    }

    if (loadResources) {
        style->loadResources(element, element->style());
    } else {
        // Its lengths and its children's still resolve against the size
        // loadFont would give.
        style->resolveFontSize(parent, element);
    }
    style->arrangeStyleValues(parent, element);
    return style;
}

// Find keyframes that are matched with name in rule set.
static StyleRuleKeyframes* findStyleRuleKeyframes(const StyleResolver& resolver,
                                                  String* animationName)
{
    STARFISH_ASSERT(animationName != nullptr);
    const auto& keyframes = resolver.ruleSet()->keyframes();
    for (size_t i = keyframes.size(); i > 0; i--) {
        StyleRuleKeyframes* rule = keyframes[i - 1].first;
        if (rule->keyframesName()->equals(animationName)) {
            return rule;
        }
    }
    return nullptr;
}

static AnimationKeyframe* findAnimationKeyframe(
    GCVector<AnimationKeyframe*>& keyframeList, double keyframeSelector)
{
    size_t size = keyframeList.size();
    for (size_t i = 0; i < size; i++) {
        if (keyframeList[i]->keyframeSelector() == keyframeSelector) {
            return keyframeList[i];
        }
    }

    AnimationKeyframe* keyframe = nullptr;
    if (size == 0) {
        keyframe = new AnimationKeyframe();
    } else {
        keyframe = new AnimationKeyframe(*keyframeList[size - 1], false);
    }
    keyframe->setKeyframeSelector(keyframeSelector);
    keyframeList.push_back(keyframe);

    return keyframe;
}

static bool isAnimationAffectingProperty(CSSStyleValuePair::KeyKind property)
{
    switch (property) {
    case CSSStyleValuePair::KeyKind::Animation:
    case CSSStyleValuePair::KeyKind::AnimationDelay:
    case CSSStyleValuePair::KeyKind::AnimationDirection:
    case CSSStyleValuePair::KeyKind::AnimationDuration:
    case CSSStyleValuePair::KeyKind::AnimationFillMode:
    case CSSStyleValuePair::KeyKind::AnimationIterationCount:
    case CSSStyleValuePair::KeyKind::AnimationName:
    case CSSStyleValuePair::KeyKind::AnimationPlayState:
    case CSSStyleValuePair::KeyKind::AnimationTimingFunction:
    case CSSStyleValuePair::KeyKind::Display:
    case CSSStyleValuePair::KeyKind::Transition:
    case CSSStyleValuePair::KeyKind::TransitionDelay:
    case CSSStyleValuePair::KeyKind::TransitionDuration:
    case CSSStyleValuePair::KeyKind::TransitionProperty:
    case CSSStyleValuePair::KeyKind::TransitionTimingFunction:
        return true;
    default:
        return false;
    }
}

static void setPropertyIfNeeds(
    GCVector<AnimationKeyframe*>& animationKeyframeList,
    const CSSStyleValuePair& property)
{
    // Register the cssValue to be animated in the current animationKeyframe. If
    // there is no cssValue corresponding to another item in
    // animationKeyframeList, fill it with the default value. That is, items in
    // animationKeyframeList have the same CSS property list.

    // keyframeList.back() is current frame in this context.
    auto lastAnimationKeyframe = animationKeyframeList.back();
    lastAnimationKeyframe->addProperty(property.keyKind(), property);

    for (auto keyframe : animationKeyframeList) {
        size_t idx = keyframe->keyKindIndex(property.keyKind());
        if (idx == SIZE_MAX) {
            // Syncs the property list of the items in the
            // animationKeyframeList.
            keyframe->addProperty(property.keyKind(), CSSStyleValuePair());
        }
    }
}

void computeWebAnimationKeyframes(const StyleResolver& resolver,
                                  Element* element, ComputedStyle* style,
                                  GCVector<StyleRuleBase*>& keyframes)
{
    STARFISH_ASSERT(element != nullptr);
    STARFISH_ASSERT(style != nullptr);
    STARFISH_ASSERT(style->animation() != nullptr);
    STARFISH_ASSERT(style->animation()->animationNameSize() > 0);

    StyleAnimationData* styleAnimationData = style->animation();
    size_t animationNameSize = styleAnimationData->animationNameSize();

    size_t index = animationNameSize - 1;
    String* name = styleAnimationData->animationName(index);
    if (name->isEmpty() || name->equalsIgnoreCase("none") == true) {
        return;
    }

    TimingFunction* timing = styleAnimationData->timingFunction(index);
    size_t styleKeyframeListSize = keyframes.size();

    GCVector<AnimationKeyframe*> keyframeList;

    for (size_t i = 0; i < styleKeyframeListSize; i++) {
        StyleRuleKeyframe* styleKeyframe = keyframes[i]->asStyleRuleKeyframe();
        GCAtomicVector<double> selectorList = styleKeyframe->selectorList();
        AnimationKeyframe* animationKeyframe =
            findAnimationKeyframe(keyframeList, selectorList[0]);
        TimingFunction* keyframeTiming = timing;

        const GCAtomicVector<CSSStyleValuePair>& cssValues =
            styleKeyframe->styleDeclaration()->cssValues();
        size_t cssValueSize = cssValues.size();
        for (size_t j = 0; j < cssValueSize; j++) {
            CSSStyleValuePair::KeyKind p = cssValues[j].keyKind();
            if (p == CSSStyleValuePair::KeyKind::AnimationTimingFunction) {
                CSSStyleValuePair::ValueKind valueKind =
                    cssValues[j].valueKind();
                if (valueKind == CSSStyleValuePair::ValueKind::Inherit &&
                    element != nullptr && element->parentElement() != nullptr &&
                    element->parentElement()->style() != nullptr &&
                    element->parentElement()->style()->animation() != nullptr) {
                    keyframeTiming = element->parentElement()
                                         ->style()
                                         ->animation()
                                         ->timingFunction(0);
                } else if (valueKind ==
                           CSSStyleValuePair::ValueKind::ValueListKind) {
                    CSSStyleValuePair& value = cssValues[j].multiValue()->at(0);
                    STARFISH_ASSERT(value.valueKind() ==
                                    CSSStyleValuePair::ValueKind::
                                        TimingFunctionPointerKind);
                    keyframeTiming = value.timingFunctionPointerValue();
                } else {
                    keyframeTiming = AnimationKeyframe::defaultTimingFunction();
                }
            } else if (isAnimationAffectingProperty(p) == false) {
                setPropertyIfNeeds(keyframeList, cssValues[j]);
            }
        }
        animationKeyframe->setTimingFunction(keyframeTiming);

        for (size_t k = 1; k < selectorList.size(); k++) {
            AnimationKeyframe* clone =
                new AnimationKeyframe(*animationKeyframe, true);
            clone->setKeyframeSelector(selectorList[k]);
            keyframeList.push_back(clone);
        }
    }

    std::stable_sort(keyframeList.begin(), keyframeList.end(),
                     [](AnimationKeyframe* a, AnimationKeyframe* b) {
                         STARFISH_ASSERT(a != nullptr);
                         STARFISH_ASSERT(b != nullptr);
                         return a->keyframeSelector() < b->keyframeSelector();
                     });

    // merge duplicate KEYFRAMEs if needs.
    size_t target_index = 0;
    for (size_t j = 1; j < keyframeList.size(); j++) {
        if (keyframeList[j]->keyframeSelector() !=
            keyframeList[target_index]->keyframeSelector()) {
            target_index++;
            keyframeList[target_index] = keyframeList[j];
        }
    }
    if (keyframeList.empty() == false) {
        keyframeList.resize(target_index + 1);
    }

    // add 0% and 100% KEYFRAMEs if absent.
    AnimationKeyframe* start = new AnimationKeyframe();
    start->setTimingFunction(timing);
    if (keyframeList.empty() == true) {
        keyframeList.push_back(start);
    } else if (keyframeList.front()->keyframeSelector() != 0.0) {
        for (auto keyKind : keyframeList.front()->keyKinds()) {
            start->addProperty(keyKind, CSSStyleValuePair());
        }
        keyframeList.insert(keyframeList.begin(), start);
    }
    if (keyframeList.back()->keyframeSelector() != 1.0) {
        AnimationKeyframe* end =
            new AnimationKeyframe(*keyframeList.back(), true);
        end->setKeyframeSelector(1.0);
        end->setTimingFunction(timing);
        keyframeList.push_back(end);
    }

    STARFISH_ASSERT(keyframeList.front()->keyframeSelector() == 0.0);
    STARFISH_ASSERT(keyframeList.back()->keyframeSelector() == 1.0);

    // apply duration into each KEYFRAME
    CSSTime duration = styleAnimationData->duration(index);
    if (duration.toTimeValue() > 0) {
        double preKeyframeName = 0.0;
        auto preKeyframe = keyframeList.front();
        for (auto curKeyframe : keyframeList) {
            if (curKeyframe->keyframeSelector() == 0) {
                continue;
            }
            if (curKeyframe->keyframeSelector() - preKeyframeName == 0) {
                preKeyframe->setDuration(CSSTime(0));
            } else {
                preKeyframe->setDuration(CSSTime(
                    duration.toTimeValue() *
                    (curKeyframe->keyframeSelector() - preKeyframeName)));
            }

            preKeyframeName = curKeyframe->keyframeSelector();
            preKeyframe = curKeyframe;
        }
    }

    styleAnimationData->animationKeyframes(index)
        .animationKeyframeList()
        .clear();
    styleAnimationData->animationKeyframes(index)
        .animationKeyframeList()
        .assign(keyframeList.begin(), keyframeList.end());
}

void computeCSSAnimationKeyframes(const StyleResolver& resolver,
                                  Element* element, ComputedStyle* style)
{
    STARFISH_ASSERT(element != nullptr);
    STARFISH_ASSERT(style != nullptr);

    StyleAnimationData* styleAnimationData = style->animation();
    if (styleAnimationData == nullptr) {
        return;
    }

    size_t animationNameSize = styleAnimationData->animationNameSize();
    for (size_t i = 0; i < animationNameSize; i++) {
        String* name = styleAnimationData->animationName(i);
        if (name->isEmpty() || name->equalsIgnoreCase("none") == true) {
            continue;
        }

        StyleRuleKeyframes* styleKeyframes =
            findStyleRuleKeyframes(resolver, name);
        if (styleKeyframes == nullptr) {
            continue;
        }

        // animation's timing function
        /// ex) animation: custom-animation 3s linear;
        /// tmingFunction linear is used for each keyframe if which hasn't own
        /// timing function.
        TimingFunction* timing = styleAnimationData->timingFunction(i);

        // Convert StyleRuleKeyframes to AnimationKeyframes.
        GCVector<AnimationKeyframe*> animationKeyframeList;
        for (StyleRuleKeyframe* styleRuleKeyframe :
             styleKeyframes->keyframeList()) {
            GCAtomicVector<double> selectorList =
                styleRuleKeyframe->selectorList();
            AnimationKeyframe* animationKeyframe =
                findAnimationKeyframe(animationKeyframeList, selectorList[0]);
            TimingFunction* keyframeTiming = timing;

            for (const CSSStyleValuePair& cssValue :
                 styleRuleKeyframe->styleDeclaration()->cssValues()) {
                CSSStyleValuePair::KeyKind p = cssValue.keyKind();
                if (cssValue.valueKind() ==
                    CSSStyleValuePair::ValueKind::VarFunctionValueKind) {
                    CSSStyleDeclaration* resolvedDeclaration =
                        const_cast<StyleResolver&>(resolver).resolveVarValue(
                            element, cssValue, cssValue.keyKind(),
                            cssValue.flagImportant());
                    for (const auto& resolvedCssValues :
                         resolvedDeclaration->cssValues()) {
                        if (cssValue.pendingInsetShorthand() ==
                                CSSStyleValuePair::Unknown ||
                            resolvedCssValues.keyKind() == cssValue.keyKind()) {
                            setPropertyIfNeeds(animationKeyframeList,
                                               resolvedCssValues);
                        }
                    }
                } else if (p == CSSStyleValuePair::KeyKind::
                                    AnimationTimingFunction) {
                    CSSStyleValuePair::ValueKind valueKind =
                        cssValue.valueKind();
                    if (valueKind == CSSStyleValuePair::ValueKind::Inherit &&
                        element != nullptr &&
                        element->parentElement() != nullptr &&
                        element->parentElement()->style() != nullptr &&
                        element->parentElement()->style()->animation() !=
                            nullptr) {
                        keyframeTiming = element->parentElement()
                                             ->style()
                                             ->animation()
                                             ->timingFunction(0);
                    } else if (valueKind ==
                               CSSStyleValuePair::ValueKind::ValueListKind) {
                        CSSStyleValuePair& value = cssValue.multiValue()->at(0);
                        STARFISH_ASSERT(value.valueKind() ==
                                        CSSStyleValuePair::ValueKind::
                                            TimingFunctionPointerKind);
                        keyframeTiming = value.timingFunctionPointerValue();
                    } else {
                        keyframeTiming =
                            AnimationKeyframe::defaultTimingFunction();
                    }
                } else if (isAnimationAffectingProperty(p) == false) {
                    // Set css value to current frame and sync property list for
                    // all items in animationKeyframeList.
                    setPropertyIfNeeds(animationKeyframeList, cssValue);
                }
            }

            animationKeyframe->setTimingFunction(keyframeTiming);

            // Custom properties are animatable as well (css-variables-1
            // #defining-variables).
            auto customValues =
                styleRuleKeyframe->styleDeclaration()->cssCustomValues();
            if (customValues) {
                for (const auto& custom : customValues.value()->values()) {
                    animationKeyframe->setCustomProperty(custom.name(),
                                                         custom.value());
                }
            }

            // Copy AnimationKeyframe to hanlde mulitple keyframe-selector.
            // The mulitple keyframe-selector is separated by commas.
            // For example, 10%, 20% { background-color: red; }
            for (size_t k = 1; k < selectorList.size(); k++) {
                AnimationKeyframe* clone =
                    new AnimationKeyframe(*animationKeyframe, true);
                clone->setKeyframeSelector(selectorList[k]);
                animationKeyframeList.push_back(clone);
            }
        }

        std::stable_sort(
            animationKeyframeList.begin(), animationKeyframeList.end(),
            [](AnimationKeyframe* a, AnimationKeyframe* b) {
                STARFISH_ASSERT(a != nullptr);
                STARFISH_ASSERT(b != nullptr);
                return a->keyframeSelector() < b->keyframeSelector();
            });

        // merge duplicate KEYFRAMEs if needs.
        size_t target_index = 0;
        for (size_t j = 1; j < animationKeyframeList.size(); j++) {
            if (animationKeyframeList[j]->keyframeSelector() !=
                animationKeyframeList[target_index]->keyframeSelector()) {
                target_index++;
                animationKeyframeList[target_index] = animationKeyframeList[j];
            }
        }
        if (animationKeyframeList.empty() == false) {
            animationKeyframeList.resize(target_index + 1);
        }

        // add 0% and 100% KEYFRAMEs if absent.
        if (animationKeyframeList.empty()) {
            // Every keyframe selector was dropped as invalid.
            AnimationKeyframe* emptyKeyframe = new AnimationKeyframe();
            emptyKeyframe->setTimingFunction(timing);
            animationKeyframeList.push_back(emptyKeyframe);
        }
        AnimationKeyframe* dummyAnimationKeyframe = new AnimationKeyframe();
        dummyAnimationKeyframe->setTimingFunction(timing);
        for (auto& keyKind : animationKeyframeList.front()->keyKinds()) {
            // TODO: Consider using CSSStyleValuePair directly, which has only
            // key types and no values.
            //
            // Synchronize the keyKinds that explicitly appeared in the
            // AnimationKeyframeList.
            dummyAnimationKeyframe->addProperty(keyKind, CSSStyleValuePair());
        }

        if (animationKeyframeList.front()->keyframeSelector() != 0.0) {
            AnimationKeyframe* from =
                new AnimationKeyframe(*dummyAnimationKeyframe, true);
            animationKeyframeList.insert(animationKeyframeList.begin(), from);
        }

        if (animationKeyframeList.back()->keyframeSelector() != 1.0) {
            AnimationKeyframe* to = dummyAnimationKeyframe;
            to->setKeyframeSelector(1.0);
            animationKeyframeList.push_back(to);
        }

        STARFISH_ASSERT(animationKeyframeList.front()->keyframeSelector() ==
                        0.0);
        STARFISH_ASSERT(animationKeyframeList.back()->keyframeSelector() ==
                        1.0);

        // apply duration into each KEYFRAME
        CSSTime duration = styleAnimationData->duration(i);
        if (duration.toTimeValue() > 0) {
            double preKeyframeName = 0.0;
            auto preKeyframe = animationKeyframeList.front();
            for (auto curKeyframe : animationKeyframeList) {
                if (curKeyframe->keyframeSelector() == 0) {
                    continue;
                }
                if (curKeyframe->keyframeSelector() - preKeyframeName == 0) {
                    preKeyframe->setDuration(CSSTime(0));
                } else {
                    preKeyframe->setDuration(CSSTime(
                        duration.toTimeValue() *
                        (curKeyframe->keyframeSelector() - preKeyframeName)));
                }

                preKeyframeName = curKeyframe->keyframeSelector();
                preKeyframe = curKeyframe;
            }
        }

        // Add animationKeyframeList to AnimationKeyframes of StyleAnimationData
        // in computed style
        //
        // TOOD: Register AnimationKeyframes created from StyleAnimationData,
        // which represents css animation properties, in StyleAnimationData.
        // Because StyleAnimationData represents the animation property of a
        // computed style, it is newly created each time the style is
        // calculated for computed, but the old and new computed style ​​may
        // have same animation property value. There will be very little change,
        // probably while the animation is in progress. In particular, style
        // calculations that occur while animation progress is in progress will
        // rarely change animation property values. Therefore, the animation
        // keyframe list should not be newly created unless animation properties
        // or keyframes rules are changed.
        styleAnimationData->animationKeyframes(i)
            .animationKeyframeList()
            .clear();
        styleAnimationData->animationKeyframes(i)
            .animationKeyframeList()
            .assign(animationKeyframeList.begin(), animationKeyframeList.end());
    }
}

void computeTransition(Element* element, Optional<ComputedStyle*> fromStyle,
                       Optional<Frame*> oldFrame, ComputedStyle* toStyle,
                       ComputedStyleDamage& damage,
                       bool (&damagedKeys)[CSSStyleValuePair::KeyKindSize])
{
    AnimationExecutor* executor = element->document()->animationExecutor();
    AnimationExecutor::ExecutionContext context(
        executor, element, fromStyle, oldFrame, toStyle,
        element->document()->browsingContext()->styleResolveStartTick(), damage,
        damagedKeys);

    context.begin();

    // Check transition have to remove and fire events.
    executor->checkActiveTransitionsState(context);

    // Sampling a running animation changes its presented value. A tick alone
    // is not a new style change that starts a transition back to the base
    // value. Existing transitions still advance on this tick.
    // https://drafts.csswg.org/css-transitions-1/#starting
    if (!element->needsStyleRecalcForAnimation() &&
        !(fromStyle && fromStyle->isFirstStyle())) {
        executor->addNewActiveTransitionIfNeeds(context);
    }

    // Execute transition step.
    executor->executeActiveTransitionsStep(context);

    context.end();
}

void computeAnimation(StyleResolver& resolver, Element* element,
                      Optional<ComputedStyle*> fromStyle,
                      ComputedStyle* toStyle, ComputedStyleDamage& damage,
                      bool (&damagedKeys)[CSSStyleValuePair::KeyKindSize])
{
    StyleAnimationData* styleAnimationData = toStyle->animation();
    if (styleAnimationData != nullptr) {
        // Create AnimationKeyframes from keyframes style rule.
        computeCSSAnimationKeyframes(resolver, element, toStyle);
    }

    AnimationExecutor* executor = element->document()->animationExecutor();
    AnimationExecutor::ExecutionContext context(
        executor, element, fromStyle, nullptr, toStyle,
        element->document()->browsingContext()->styleResolveStartTick(), damage,
        damagedKeys);

    context.begin();

    // Check animation have to remove and fire events.
    executor->checkActiveAnimationsState(context);

    // Check new animation task.
    executor->addNewActiveAnimationsIfNeeds(context);

    // Execute transition step.
    executor->executeActiveAnimationsStep(context);

    context.end();
}

static ComputedStyleDamage DamageComputedStyleDamageForBeginAnimation(
    Element* element, ComputedStyle* style)
{
    // An element shown before but still waiting for its first frame had its
    // animations started by the pass before the extra one; one that was not
    // shown yet starts them there too.
    bool wasHidden = !element->style() || element->style()->display() ==
                                              DisplayValue::NoneDisplayValue;
    if (wasHidden ||
        (!element->frame() &&
         !element->document()->animationExecutor()->isRecascading())) {
        // `!element->style()` usually means that the first style resolve for
        // that element.
        // `!element->frame()` usually means that element that was not
        // displayed will be displayed again at this time.

        if (style->animation()) {
            // In these cases the css animation should be able to begin.
            element->clearDidPrepareAnimation();
            return ComputedStyleDamage::ComputedStyleDamageAnimation;
        }
    }
    return ComputedStyleDamage::ComputedStyleDamageNone;
}

// True for SVG elements FrameTreeBuilder::buildSVGFrameTree never creates a
// frame for (paint servers, their stops, filters and filter primitives,
// mpath, and animation elements under such a frameless parent). Style
// recalcs on a frameless element report ComputedStyleDamageRebuildFrame, but
// requesting a frame-tree rebuild for these loops forever: the rebuild leaves
// them frameless again, and with a SMIL animation re-dirtying their style
// every tick this turns into a whole-document rebuild + relayout per frame.
// Their visual invalidation is delivered to client elements through
// attributeOfPaintServerLikeUpdated instead.
static bool isSVGElementFrameTreeBuilderNeverFrames(Element* element)
{
    if (!element->isSVGElement()) {
        return false;
    }
    if (element->isSVGGradientElement() || element->isSVGStopElement() ||
        element->isSVGFilterElement() ||
        element->isSVGFilterPrimitiveStandardAttributes() ||
        element->isSVGMPathElement()) {
        return true;
    }
    if (element->asSVGElement()->isSVGAnimationElement()) {
        // Animation elements get a placeholder frame only when their parent
        // participates in the frame tree.
        Element* parent = element->renderingParentElement();
        return parent && parent->isSVGElement() && !parent->frame();
    }
    return false;
}

// True when |element| is the last rendering child of |parent|, |parent|'s
// frame is a plain block container (no table or flex/grid machinery), and no
// ancestor frame, up to the root, is a split inline (whose halves the builder
// would have to re-pair; the same test as the block-append fast path above).
static bool isLastRenderingChildOfBlock(Element* element, Element* parent)
{
    if (element->renderingParentElement() != parent || !parent->frame() ||
        !parent->frame()->isFrameBlockBox() ||
        parent->frame()->isFrameTableObjectBox() ||
        parent->frame()->isFrameFlexibleBox() ||
        parent->frame()->isFrameGridBox()) {
        return false;
    }
    for (Element* c = element; c; c = c->renderingParentElement()) {
        if (c->frame() && c->frame()->isBlockLevel() &&
            c->frame()->didSpiltFrameInline()) {
            return false;
        }
    }
    RenderingSiblingIterator iter(parent->firstRenderingChild());
    while (true) {
        Optional<Node*> child = iter.next();
        if (!child) {
            return false;
        }
        if (child.value() == element) {
            return !iter.next();
        }
    }
}

// A transform, transform-origin or opacity change on a stacking context
// owner moves the context without changing what is in it, and contexts above
// a buffered context leave it out of their rects. So a buffered owner marks
// nothing, and an unbuffered one marks rects only up to the first buffered
// context instead of up to the root. That keeps a transform transition on a
// layer from walking the layer's subtree, and the contexts above a layer
// from walking theirs, on every tick. Returns false when the damage needs the
// ordinary marking.
static bool markVisibleRectDirtyForMovedContext(Element* element,
                                                const bool* damagedKeys,
                                                ComputedStyle* oldStyle,
                                                ComputedStyle* newStyle)
{
    Frame* frame = element->frame();
    if (!frame || !frame->isFrameBox() || !oldStyle) {
        return false;
    }
    StackingContext* sc = frame->asFrameBox()->stackingContext();
    if (!sc) {
        return false;
    }
    bool moved = false;
    for (size_t i = 0; i < CSSStyleValuePair::KeyKindSize; i++) {
        if (!damagedKeys[i]) {
            continue;
        }
        if (i != CSSStyleValuePair::KeyKind::Transform &&
            i != CSSStyleValuePair::KeyKind::Translate &&
            i != CSSStyleValuePair::KeyKind::Rotate &&
            i != CSSStyleValuePair::KeyKind::Scale &&
            i != CSSStyleValuePair::KeyKind::TransformOrigin &&
            i != CSSStyleValuePair::KeyKind::Opacity) {
            return false;
        }
        moved = true;
    }
    if (!moved) {
        return false;
    }
    if (damagedKeys[CSSStyleValuePair::KeyKind::Opacity]) {
        // An unbuffered owner's opacity is painted, not composited, and the
        // repaint tracker learns of the change only from the owner's own
        // rect being marked. And a rect taken while the owner was invisible
        // (opacity 0) is empty, so crossing zero needs the recompute too.
        if (!sc->needsGraphicsBuffer() || oldStyle->opacity() == 0 ||
            newStyle->opacity() == 0) {
            return false;
        }
    }
    if (!sc->needsGraphicsBuffer()) {
        sc->markVisibleRectDirtyUpToGraphicsBuffer();
    }
    return true;
}

// A change only to what a box paints, ink overflow (outline, shadows,
// border-image) included, reaches the rects of the contexts up to the first
// buffered one: the contexts above it leave a buffered child out of theirs
// (see computeVisibleRect()).
static bool markVisibleRectDirtyForPaintedArea(Element* element,
                                               const bool* damagedKeys)
{
    for (size_t i = 0; i < CSSStyleValuePair::KeyKindSize; i++) {
        if (!damagedKeys[i]) {
            continue;
        }
        switch (i) {
        case CSSStyleValuePair::KeyKind::BackgroundAttachment:
        case CSSStyleValuePair::KeyKind::BackgroundClip:
        case CSSStyleValuePair::KeyKind::BackgroundColor:
        case CSSStyleValuePair::KeyKind::BackgroundImage:
        case CSSStyleValuePair::KeyKind::BackgroundOrigin:
        case CSSStyleValuePair::KeyKind::BackgroundPositionX:
        case CSSStyleValuePair::KeyKind::BackgroundPositionY:
        case CSSStyleValuePair::KeyKind::BackgroundRepeatX:
        case CSSStyleValuePair::KeyKind::BackgroundRepeatY:
        case CSSStyleValuePair::KeyKind::BackgroundSize:
        case CSSStyleValuePair::KeyKind::Color:
        case CSSStyleValuePair::KeyKind::Visibility:
        case CSSStyleValuePair::KeyKind::BoxShadow:
        case CSSStyleValuePair::KeyKind::TextShadow:
        case CSSStyleValuePair::KeyKind::OutlineColor:
        case CSSStyleValuePair::KeyKind::OutlineStyle:
        case CSSStyleValuePair::KeyKind::OutlineWidth:
        case CSSStyleValuePair::KeyKind::OutlineOffset:
        case CSSStyleValuePair::KeyKind::BorderImageSource:
        case CSSStyleValuePair::KeyKind::BorderImageSlice:
        case CSSStyleValuePair::KeyKind::BorderImageWidth:
        case CSSStyleValuePair::KeyKind::BorderImageOutset:
        case CSSStyleValuePair::KeyKind::BorderImageRepeat:
            break;
        default:
            return false;
        }
    }
    for (Frame* f = element->frame(); f; f = f->parent()) {
        if (!f->isFrameBox()) {
            continue;
        }
        if (StackingContext* sc = f->asFrameBox()->stackingContext()) {
            sc->markVisibleRectDirtyUpToGraphicsBuffer();
            return true;
        }
        if (f->needToEstablishStackingContext()) {
            // A rebuilt box awaiting its context: the full mark keeps the
            // old context's rect from being carried over.
            return false;
        }
    }
    return false;
}

// The first style of an element starts no transitions. In a query container,
// neither do those that replace it until the layout is done.
// https://drafts.csswg.org/css-transitions-2/#defining-before-change-style
static void updateIsFirstStyle(Element* element, ComputedStyle* style)
{
    ComputedStyle* oldStyle = element->style();
    if (!style->isInQueryContainer()) {
        return;
    }
    if (!oldStyle || oldStyle->display() == NoneDisplayValue) {
        style->setIsFirstStyle(true);
        element->document()->ensureQueryContainers()->didStyleFirstTime(
            element);
    } else if (oldStyle->isFirstStyle()) {
        style->setIsFirstStyle(true);
    }
}

// damagedKeyMask, when given, receives the properties compareStyle() found
// changed, folded with ComputedStyle::explicitlyInheritedKeyBit().
static ComputedStyleDamage applyStyleToElement(
    Element* element, ComputedStyle* style, StyleResolveContext& ctx,
    bool inheritedStyleChanged = true, uint64_t* damagedKeyMask = nullptr)
{
    ComputedStyleDamage damage = ComputedStyleDamage::ComputedStyleDamageNone;
    if (inheritedStyleChanged) {
        element->clearNeedsStyleRecalcForAnimation();
    }

    if (style->display() == DisplayValue::NoneDisplayValue &&
        (!element->style() ||
         element->style()->display() == DisplayValue::NoneDisplayValue)) {
        element->setStyle(style, &ctx);
        element->clearNeedsStyleRecalcForAnimation();
        element->clearNeedsStyleRecalc();
        return damage;
    }

    bool damagedKeys[CSSStyleValuePair::KeyKindSize] = {
        false,
    };

    if (!element->style()) {
        damage = (ComputedStyleDamage)(ComputedStyleDamage::
                                           ComputedStyleDamageInherited |
                                       ComputedStyleDamage::
                                           ComputedStyleDamageRebuildFrame);
    } else {
        if (!element->frame()) {
            damage = (ComputedStyleDamage)(ComputedStyleDamage::
                                               ComputedStyleDamageRebuildFrame);
        }
        damage = (ComputedStyleDamage)(damage |
                                       compareStyle(
                                           element->style(), style, damagedKeys,
                                           element->isSVGDescendantElement()));

        if (damagedKeys[CSSStyleValuePair::KeyKind::Animation] ||
            damagedKeys[CSSStyleValuePair::KeyKind::AnimationName]) {
            element->clearDidPrepareAnimation();
        }
    }
    damage = (ComputedStyleDamage)(damage |
                                   DamageComputedStyleDamageForBeginAnimation(
                                       element, style));

    if (damagedKeyMask) {
        // Bit 63 stands for the properties compareStyle() cannot report.
        uint64_t mask = damage ? (1ull << 63) : 0;
        for (size_t i = 0; i < CSSStyleValuePair::KeyKindSize; i++) {
            if (damagedKeys[i]) {
                mask |= ComputedStyle::explicitlyInheritedKeyBit(
                    static_cast<CSSStyleValuePair::KeyKind>(i));
            }
        }
        *damagedKeyMask = mask;
    }

    updateIsFirstStyle(element, style);
    ComputedStyle* oldStyle = element->style();
    if (oldStyle) {
        style->takeExplicitlyInheritedKeysFrom(oldStyle);
    }
    Frame* oldFrame = element->frame();

    computeTransition(element, oldStyle, oldFrame, style, damage, damagedKeys);
    element->clearNeedsStyleRecalcForAnimation();
#if defined(STARFISH_ENABLE_ANIMATION)
    computeAnimation(*ctx.m_styleResolver, element, oldStyle, style, damage,
                     damagedKeys);
#endif

    ctx.m_styleResolver->clearCssCustomValues();
    element->markDidPrepareAnimation();

    {
// #define STARFISH_ENABLE_PRINT_STYLE_DAMAGE
#if defined(STARFISH_ENABLE_PRINT_STYLE_DAMAGE)
        if (damage && element->style()) {
            for (size_t i = 0; i < CSSStyleValuePair::KeyKindSize; i++) {
                if (damagedKeys[i]) {
                    switch (i) {
#define ADD_CSS_KEYKIND(Name, name, cssname)                                \
    case CSSStyleValuePair::KeyKind::Name:                                  \
        STARFISH_LOG_INFO("element %p, #%s, .%s %s damaged", element,       \
                          element->id()->toUTF8NonGCString().data(),        \
                          element->className()->toUTF8NonGCString().data(), \
                          #Name "");                                        \
        break;
                        FOR_EACH_STYLE_ATTRIBUTE_TOTAL(ADD_CSS_KEYKIND)
#undef ADD_CSS_KEYKIND
                    default:
                        STARFISH_UNIMPLEMENTED();
                    }
                }
            }
        }
#endif
    }

    if (damage & ComputedStyleDamage::ComputedStyleDamageRebuildFrame) {
        if (isSVGElementFrameTreeBuilderNeverFrames(element)) {
            // No frame will ever be built for this element, so a frame-tree
            // rebuild cannot deliver this style change. Repaint the paint
            // server's client elements instead (covers e.g. a CSS-driven
            // stop-color change, which previously reached the screen only as
            // a side effect of the full rebuild).
            Element* paintServer = element;
            while (paintServer && paintServer->isSVGElement()) {
                if (paintServer->asSVGElement()->isPaintServerLikeElement()) {
                    paintServer->asSVGElement()
                        ->attributeOfPaintServerLikeUpdated(false);
                    break;
                }
                paintServer = paintServer->renderingParentElement();
            }
        } else if (style->display() != DisplayValue::NoneDisplayValue &&
                   element->frame() == nullptr &&
                   !(element->style() &&
                     element->style()->display() ==
                         DisplayValue::ContentsDisplayValue) &&
                   element->renderingParentElement()) {
            // special path for Node::appendChild
            //
            // A frameless element is taken to be a freshly inserted one whose
            // subtree owns no frames yet, so the shortcuts below rebuild only
            // this element without detaching its container's children. An
            // element that was `display: contents` has no frame either, but
            // its children's frames are already in the container -- it must
            // take the normal path, which rebuilds from the container.

            Element* e = element->renderingParentElement();
            while (e) {
                if (e->style() &&
                    (e->style()->hasBlockLikeDisplay() || e->isSVGElement())) {
                    break;
                }
                e = e->renderingParentElement();
            }

            if (e && e->frame() && !e->frame()->isFrameDocument()) {
                e->window()->browsingContext()->setNeedsFrameTreeBuild();
                if (e->isSVGChildElement()) {
                    element->markNeedsFrameTreeBuild();
                    while (e) {
                        e->markChildNeedsFrameTreeBuild();
                        e = e->renderingParentElement();
                    }
                } else if (e->style()->seenPseudoElement(PseudoElementAfter) &&
                           e->rareMembers()->m_pseudoElementMap->pseudoElement(
                               PseudoElementAfter)) {
                    // ::after follows the last DOM child. Appending frames
                    // directly would place the new child after it.
                    FrameTreeBuilder::
                        needsFrameTreeBuildFromChildrenOfThisFrame(e->frame());
                } else {
                    bool needsToExecuteNormalPath = true;
                    // A `display: contents` element has no box for
                    // `position` to place, so the out-of-flow shortcuts below
                    // (which rebuild only from the first positioned sibling
                    // on) do not apply to it.
                    bool isElementAbsPositioned =
                        style->isAbsolutePositioned() &&
                        style->display() != DisplayValue::ContentsDisplayValue;
                    if (e->style()->display() ==
                            DisplayValue::BlockDisplayValue &&
                        style->display() == DisplayValue::BlockDisplayValue &&
                        element->renderingParentElement() == e && e->frame() &&
                        e->frame()->isFrameBlockBox() &&
                        e->frame()->asFrameBlockBox()->hasBlockFlow() &&
                        !e->nextSibling()) {
                        // no split inline
                        bool seenSplitedInlineFrame = false;
                        for (auto c = element; c;
                             c = c->renderingParentElement()) {
                            if (c->frame() && c->frame()->isBlockLevel() &&
                                c->frame()->didSpiltFrameInline()) {
                                seenSplitedInlineFrame = true;
                                break;
                            }
                        }

                        if (!seenSplitedInlineFrame) {
                            e->frame()->propagateMarkNeedsLayout();
                            element->markNeedsFrameTreeBuild();
                            while (e) {
                                e->markChildNeedsFrameTreeBuild();
                                e = e->renderingParentElement();
                            }

                            needsToExecuteNormalPath = false;
                        }
                    } else if (isElementAbsPositioned && e->frame() &&
                               e->frame()->style()->display() ==
                                   BlockDisplayValue &&
                               isLastRenderingChildOfBlock(element, e)) {
                        // The builder appends a frame to its container, which
                        // is where this box belongs when it is the last child:
                        // the trailing inline run's anonymous block, or a new
                        // one, or the container itself. Its siblings' frames
                        // are unaffected, so build just this element instead
                        // of rebuilding every sibling from the first
                        // out-of-flow one on.
                        e->frame()->propagateMarkNeedsLayout();
                        element->markAncestorStackingContextVisibleRectDirty();
                        element->markNeedsFrameTreeBuild();
                        for (Element* p = e; p;
                             p = p->renderingParentElement()) {
                            p->markChildNeedsFrameTreeBuild();
                        }
                        needsToExecuteNormalPath = false;
                    } else if (isElementAbsPositioned && e->frame() &&
                               e->frame()->style()->display() ==
                                   BlockDisplayValue) {
                        RenderingSiblingIterator iter(e->firstRenderingChild());
                        bool seenAbs = false;
                        while (true) {
                            Optional<Node*> child = iter.next();
                            if (!child) {
                                break;
                            }
                            if (!seenAbs && child->style() &&
                                child->style()->isAbsolutePositioned()) {
                                seenAbs = true;
                            }

                            if (seenAbs && child->frame()) {
                                FrameTreeBuilder::
                                    needsFrameTreeBuildFromChildrenOfThisFrame(
                                        child->frame());
                                auto parent = child->frame()->parent();
                                if (parent) {
                                    parent->removeChild(child->frame());
                                }
                                child->markNeedsFrameTreeBuild();
                                child->setFrame(nullptr);
                            }
                        }

                        element->markAncestorStackingContextVisibleRectDirty();
                        element->markNeedsFrameTreeBuild();
                        // Mark from the element's own rendering parent, not
                        // from `e`: the builder only descends into a node
                        // whose child bit is set, and boxless ancestors
                        // between the two (a slot, a display:contents
                        // wrapper) would otherwise stop it short.
                        element->renderingParentElement()
                            ->propagateMarkChildNeedsFrameTreeBuild();
                        needsToExecuteNormalPath = false;
                    }

                    if (needsToExecuteNormalPath) {
                        FrameTreeBuilder::
                            needsFrameTreeBuildFromChildrenOfThisFrame(
                                e->frame());
                    }
                }
            }
        } else {
            element->setNeedsFrameTreeBuild();
        }
    }

    if (damage & ComputedStyleDamage::ComputedStyleDamageLayout) {
        element->setNeedsLayout(style);
    } else if (damage &
               ComputedStyleDamage::ComputedStyleDamageSVGViewportContent) {
        element->setNeedsSVGViewportContentLayout();
    }

    if (damage &
        ComputedStyleDamage::ComputedStyleDamageEstablishesStackingContext) {
        element->markAncestorStackingContextVisibleRectDirty();
        element->webView()->setNeedsEstablishesStackingContext();
    }

    if (damage & ComputedStyleDamage::
                     ComputedStyleDamageComputeStackingContextProperties) {
        if (!markVisibleRectDirtyForMovedContext(element, damagedKeys, oldStyle,
                                                 style) &&
            !markVisibleRectDirtyForPaintedArea(element, damagedKeys)) {
            element->markAncestorStackingContextVisibleRectDirty();
        }
        element->webView()->setNeedsComputeStackingContextProperties();
    }

    if (damage &
        (ComputedStyleDamage::ComputedStyleDamageEstablishesStackingContext |
         ComputedStyleDamage::
             ComputedStyleDamageComputeStackingContextProperties)) {
        // A transform (or transform-origin) change moves this box's content
        // without any layout, so the scroll-rect walk's cached content
        // extents above it (FrameBlockBox::computeVisibleRect) are stale.
        if (Frame* f = element->frame()) {
            f->invalidateAncestorsScrollExtentOfContent();
        }
    }

    if (damage & ComputedStyleDamage::ComputedStyleDamagePainting) {
        element->setNeedsPainting();
    }

    if (damage & ComputedStyleDamage::ComputedStyleDamageComposite) {
        element->setNeedsComposite();
    }

    // A context owner's screen extent is derived from its style (transform
    // and its origin, outline, shadows, filter, border-image); the contexts
    // below it position through that transform too.
    if (oldFrame && oldFrame->isFrameBox() &&
        oldFrame->asFrameBox()->stackingContext()) {
        oldFrame->asFrameBox()->stackingContext()->markScreenExtentDirty();
    }
    element->setStyle(style, &ctx);
    element->clearNeedsStyleRecalc();

    return damage;
}

static ComputedStyleDamage resolveElementStyle(StyleResolveContext& ctx,
                                               Element* element,
                                               ComputedStyle* parentStyle,
                                               bool inheritedStyleChanged,
                                               uint64_t& damagedKeyMask)
{
    StyleResolver* resolver = ctx.m_styleResolver;
    ComputedStyleDamage damage = ComputedStyleDamage::ComputedStyleDamageNone;
    damagedKeyMask = 0;

    if (element->needsStyleRecalc() || inheritedStyleChanged) {
        ComputedStyle* style =
            resolver->resolveStyle(ctx, element, parentStyle);
        damage = applyStyleToElement(element, style, ctx, inheritedStyleChanged,
                                     &damagedKeyMask);
    }

    return damage;
}

// The children of `parent` are styled against the box parent, so when
// `parent` gains or loses its box they are re-resolved. A `display:
// contents` child shares that box parent with its own children, so the
// marking follows such children down; a boxed child ends it.
static void markChildrenNeedsStyleRecalcForBoxChange(Node* parent)
{
    parent->markChildNeedsStyleRecalc();

    RenderingSiblingIterator iter(parent->firstRenderingChild());
    while (true) {
        Optional<Node*> child = iter.next();
        if (!child) {
            break;
        }
        child->markNeedsStyleRecalc();
        if (child->isElement() && child->style() &&
            child->style()->display() == DisplayValue::ContentsDisplayValue) {
            markChildrenNeedsStyleRecalcForBoxChange(child.value());
        }
    }
}

static void clearStyle(StyleResolveContext& ctx, Element* element)
{
    STARFISH_ASSERT(element != nullptr);

    element->clearDidPrepareAnimation();

    RenderingSiblingIterator iter(element->firstRenderingChild());
    while (true) {
        Optional<Node*> child = iter.next();
        if (!child) {
            break;
        }

        if (child->isElement() == true) {
            child->clearNeedsStyleRecalc();
            if (child->style() != nullptr) {
                ctx.pushIntoComputedStylePool(child->style());
                child->setStyle(nullptr);
                clearStyle(ctx, child->asElement());
            }
        } else {
            child->setStyle(nullptr);
        }
    }
}

static void markStyleDirtyOfSVGUseElement(SVGSVGElement* svgElement)
{
    for (auto e : svgElement->useElementsPair()) {
        if (e.second->needsStyleRecalc() || e.second->childNeedsStyleRecalc()) {
            e.first->markChildNeedsStyleRecalc();
        }
    }
}

static void resolveSVGUseElementStyle(SVGSVGElement* svgElement)
{
    for (auto e : svgElement->useElementsPair()) {
        if (e.first->childNeedsStyleRecalc()) {
            ShadowRoot* sr = e.first->internalShadowRoot().value();
            StyleResolveContext ctx(e.second);
            ComputedStyle* style = e.second->styleResolver().resolveStyle(
                ctx, e.second, e.first->style());
            sr->setStyle(
                new ComputedStyle(style)); // just set style here for inherit
            if (Element* cloned = sr->firstElementChild()) {
                applyStyleToElement(cloned, style, ctx);
            }
            if (style->display() != NoneDisplayValue) {
                RenderingSiblingIterator iter(sr->firstRenderingChild());
                while (true) {
                    Optional<Node*> child = iter.next();
                    if (!child) {
                        break;
                    }

                    if (child->isElement()) {
                        e.second->styleResolver().resolveChildrenStyle(
                            ctx, child->asElement(), style, true);
                    }
                }
            }
            e.first->clearChildNeedsStyleRecalc();
        }
    }
}

void StyleResolver::resolveChildrenStyle(StyleResolveContext& parentContext,
                                         Node* parentElement,
                                         ComputedStyle* parentElementStyle,
                                         bool inheritedStyleChanged)
{
    ComputedStyle* childTextNodeStyle = nullptr;
    STARFISH_ASSERT(parentElementStyle->display() != NoneDisplayValue);
    ComputedStyleDamage childTextNodeComputedStyleDamage =
        ComputedStyleDamage::ComputedStyleDamageNone;

    StyleResolveContext* ctx;
    void* slottedElementResolveContextSpace = nullptr;

    bool isSVGSVGElement = parentElement->isSVGSVGElement();
    if (UNLIKELY(isSVGSVGElement)) {
        parentElement->asSVGSVGElement()->connectUseElements();
        markStyleDirtyOfSVGUseElement(parentElement->asSVGSVGElement());
    }

    // if parentElement is host
    bool isParentElementShadowRootHost =
        parentElement->isElement() &&
        parentElement->asElement()->isShadowRootHost();
    if (UNLIKELY(isParentElementShadowRootHost)) {
        parentElement->asElement()->internalShadowRoot()->setStyle(
            parentElementStyle);
        if (parentElement->isSVGUseElement()) {
            // svg use element style will be resolved after
            return;
        } else {
            ctx = new (alloca(sizeof(StyleResolveContext)))
                StyleResolveContext(&parentElement->asElement()
                                         ->internalShadowRoot()
                                         .value()
                                         ->styleResolver(),
                                    parentContext);
        }
    } else {
        ctx = &parentContext;
        ctx->m_ancestorSelectorFilter->pushNode(parentElement);
    }

    RenderingSiblingIterator iter(parentElement->firstRenderingChild());
    while (true) {
        Optional<Node*> child = iter.next();
        if (!child) {
            break;
        }

        if (child->isElement()) {
            ComputedStyle* oldStyle = child->style();
            StyleResolveContext* originalContext = ctx;
            if (UNLIKELY(child->isSlotted())) {
                if (slottedElementResolveContextSpace == nullptr) {
                    slottedElementResolveContextSpace =
                        alloca(sizeof(StyleResolveContext));
                }
                ctx = new (slottedElementResolveContextSpace)
                    StyleResolveContext(child.value(),
                                        ctx->m_computedStylePool);
            }

            uint64_t damagedKeyMask;
            auto damage = resolveElementStyle(
                *ctx, child->asElement(), parentElementStyle,
                inheritedStyleChanged, damagedKeyMask);

            // A grandchild that resolved `inherit` for a non-inherited
            // property against the old style must see the new value; only
            // the properties that changed matter (a universal
            // `box-sizing: inherit` must not re-resolve every child on
            // every transform tick).
            if (damage != ComputedStyleDamage::ComputedStyleDamageNone &&
                oldStyle &&
                oldStyle->someNonInheritMemberExplicitlyInherited(
                    damagedKeyMask)) {
                child->markChildNeedsStyleRecalc();

                RenderingSiblingIterator iter(child->firstRenderingChild());
                while (true) {
                    Optional<Node*> grandChild = iter.next();
                    if (!grandChild) {
                        break;
                    }
                    if (grandChild->isElement()) {
                        grandChild->markNeedsStyleRecalc();
                    }
                }
            }

            if (damage & ComputedStyleDamage::ComputedStyleDamageBoxChange) {
                markChildrenNeedsStyleRecalcForBoxChange(child.value());
            }

            child->m_gotInheritedStyleDirty =
                damage &
                (ComputedStyleDamage::ComputedStyleDamageInherited |
                 ComputedStyleDamage::ComputedStyleDamageCustomProperty);

            if (child->style()->display() == DisplayValue::NoneDisplayValue) {
                child->m_gotInheritedStyleDirty = false;
                child->clearNeedsStyleRecalc();
            } else if (inheritedStyleChanged ||
                       child->m_gotInheritedStyleDirty || !oldStyle ||
                       oldStyle->display() == NoneDisplayValue) {
                child->setChildNeedsStyleRecalc();
                child->m_gotInheritedStyleDirty = true;
            }

            if (child->style()->display() == NoneDisplayValue) {
                child->clearChildNeedsStyleRecalc();
                clearStyle(*ctx, child->asElement());
            }

            if (oldStyle && oldStyle != child->style()) {
                ctx->pushIntoComputedStylePool(oldStyle);
            }

            if (UNLIKELY(child->isSlotted())) {
                ctx->~StyleResolveContext();
            }

            ctx = originalContext;
        } else {
            if (inheritedStyleChanged || child->needsStyleRecalc()) {
                if (childTextNodeStyle == nullptr) {
                    childTextNodeStyle = new (ctx->allocateComputedStyle())
                        ComputedStyle(parentElementStyle);
                    childTextNodeStyle->loadResources(parentElement);
                    childTextNodeStyle->arrangeStyleValues(parentElementStyle,
                                                           child.value());

                    ComputedStyle* oldStyle = child->style();
                    if (oldStyle) {
                        bool damagedKeys
                            [CSSStyleValuePair::KeyKindSize]; // don't
                                                              // care
                        childTextNodeComputedStyleDamage = compareStyle(
                            childTextNodeStyle, oldStyle, damagedKeys,
                            child->isElement() &&
                                child->asElement()->isSVGDescendantElement());
                    }
                }

                TextTransformValue oldTextTransform =
                    child->style() ? child->style()->textTransform()
                                   : NoneTextTransformValue;
                child->setStyle(childTextNodeStyle);
                child->clearNeedsStyleRecalc();
                child->clearChildNeedsStyleRecalc();

                if (childTextNodeComputedStyleDamage &
                    ComputedStyleDamagePainting) {
                    child->setNeedsPainting();
                }

                // The text frame keeps the transformed text; a text-transform
                // change on a kept frame must recompute it from the data.
                if (child->frame() && child->frame()->isFrameText() &&
                    childTextNodeStyle->textTransform() != oldTextTransform) {
                    FrameText* frameText = child->frame()->asFrameText();
                    if (childTextNodeStyle->textTransform() ==
                        NoneTextTransformValue) {
                        frameText->setText(child->asCharacterData()->data());
                    } else {
                        frameText->transformText(
                            child->asCharacterData()->data());
                    }
                    child->setNeedsLayout();
                }

                if (!child->frame()) {
                    // A `display: contents` parent renders (its text goes into
                    // the nearest boxed ancestor) but owns no frame itself.
                    if (parentElement->isElement() &&
                        (parentElement->frame() ||
                         parentElementStyle->display() ==
                             DisplayValue::ContentsDisplayValue)) {
                        // Walk the flat tree: a slot's parent chain leaves
                        // the shadow tree at its host, where a DOM walk would
                        // stop at the shadow root.
                        Element* e = parentElement->asElement();
                        while (e) {
                            if (e->style()->hasBlockLikeDisplay()) {
                                break;
                            }
                            e = e->renderingParentElement();
                        }
                        if (e && e->frame() && !e->frame()->isFrameDocument()) {
                            window()
                                ->browsingContext()
                                ->setNeedsFrameTreeBuild();
                            FrameTreeBuilder::
                                needsFrameTreeBuildFromChildrenOfThisFrame(
                                    e->frame());
                        }
                    }
                }
            }
        }
        STARFISH_ASSERT(!child->needsStyleRecalc());
    }

    iter = RenderingSiblingIterator(parentElement->firstRenderingChild());
    while (true) {
        Optional<Node*> child = iter.next();
        if (!child) {
            break;
        }

        if (child->isElement() && child->childNeedsStyleRecalc()) {
            resolveChildrenStyle(*ctx, child->asElement(), child->style(),
                                 inheritedStyleChanged ||
                                     child->m_gotInheritedStyleDirty);
        }
    }

    parentElement->clearChildNeedsStyleRecalc();

    if (UNLIKELY(isSVGSVGElement)) {
        resolveSVGUseElementStyle(parentElement->asSVGSVGElement());
    }

    if (UNLIKELY(isParentElementShadowRootHost)) {
        ctx->~StyleResolveContext();
    } else {
        ctx->m_ancestorSelectorFilter->popNode();
    }
}

void StyleResolver::resolveDOMStyle(Document* document, bool force)
{
    INSTALL_RECORDABLE_PROFILE_TIMER(ProfileKind::kStyle, "Resolve DOMStyle");
    RelationalCache cache;
    auto previousCache = m_relationalCache;
    m_relationalCache = &cache;
    StyleResolveContext ctx(document);
    resolveChildrenStyle(ctx, document, document->style(), force);
    m_relationalCache = previousCache;
}

bool StyleResolver::tryAddSheet(Node* node, CSSStyleSheet* sheet)
{
    STARFISH_ASSERT(node != nullptr);
    STARFISH_ASSERT(sheet != nullptr);

    if (node->isHTMLElement()) {
        HTMLElement* htmlElement = node->asHTMLElement();
        CSSStyleSheet* nSheet = nullptr;
        if (htmlElement->isHTMLStyleElement()) {
            nSheet = htmlElement->asHTMLStyleElement()->generatedSheet();
        } else if (htmlElement->isHTMLLinkElement()) {
            nSheet = htmlElement->asHTMLLinkElement()->generatedSheet();
        }

        if (nSheet) {
            auto iter = std::find(m_sheets.begin(), m_sheets.end(), nSheet);
            if (iter != m_sheets.end()) {
                m_sheets.insert(iter, sheet);
                return true;
            }
        }
    }
    return false;
}

bool StyleResolver::traverseAndTryAddSheet(Node* parent, CSSStyleSheet* sheet,
                                           bool& originFound)
{
    STARFISH_ASSERT(parent != nullptr);
    STARFISH_ASSERT(sheet != nullptr);

    RenderingSiblingIterator iter(parent->firstRenderingChild());
    while (true) {
        Optional<Node*> child = iter.next();
        if (!child) {
            break;
        }
        if (!originFound && child.value() == sheet->origin()) {
            originFound = true;
        } else if (originFound) {
            if (tryAddSheet(child.value(), sheet)) {
                return true;
            }
        } else {
            if (traverseAndTryAddSheet(child.value(), sheet, originFound)) {
                return true;
            }
        }
    }

    return false;
}

static void markRenderingSubtreeNeedsStyleRecalc(Node* node)
{
    RenderingSiblingIterator iter(node->firstRenderingChild());
    while (true) {
        Optional<Node*> child = iter.next();
        if (!child) {
            break;
        }
        if (child->isElement()) {
            child->setNeedsStyleRecalc();
        }
        markRenderingSubtreeNeedsStyleRecalc(child.value());
    }
}

static bool sheetHasCrossScopeRule(CSSStyleSheet* sheet)
{
    auto& rules = sheet->styleRules();
    for (size_t i = 0; i < rules.size(); i++) {
        if (rules[i].first->shadowScopeRuleTarget() !=
            StyleRule::ShadowScopeRuleTarget::Local) {
            return true;
        }
    }
    return false;
}

void StyleResolver::invalidateShadowScopeForSheetChange()
{
    STARFISH_ASSERT(isShadowResolver());

    Element* host = ownerHost();

    // During ShadowRoot construction the host does not yet point back at this
    // shadow root -- Element::attachShadow() installs it only after the
    // constructor returns -- so firstRenderingChild() below would walk the
    // host's light DOM instead, a tree this resolver's sheets cannot style.
    // Nothing renders from this shadow root yet either, so there is nothing to
    // invalidate; bail out instead of dirtying the host's light-DOM subtree
    // for no reason.
    Optional<ShadowRoot*> installedShadowRoot = host->internalShadowRoot();
    if (!installedShadowRoot ||
        installedShadowRoot.value() != m_ownerShadowRoot.value()) {
        return;
    }

    // Nothing in the DOM mutation that changed this sheet reaches the elements
    // its rules can style, so mark them explicitly -- the same reasoning as
    // AdoptedStyleSheets' syncAdoptedSheetsToCascade(). The host's rendering
    // subtree is the flat tree, which covers all three targets in one walk: the
    // host itself (`:host`), the shadow content, and the light-DOM children
    // distributed into its slots (`::slotted()`). A `:host` rule can change the
    // host's display, hence its box type, so its frame tree is rebuilt too.
    host->setNeedsStyleRecalc();
    host->setNeedsFrameTreeBuild();
    markRenderingSubtreeNeedsStyleRecalc(host);
}

void StyleResolver::addSheet(CSSStyleSheet* sheet)
{
    bool originFound = false;
    size_t oldSize = m_sheets.size();
    if (!traverseAndTryAddSheet(m_document, sheet, originFound)) {
        m_sheets.push_back(sheet);
    }

    bool addedAtLast =
        oldSize + 1 == m_sheets.size() && m_sheets.back() == sheet;
    if (addedAtLast && !m_needsRecalcRuleSet) {
        LongTaskFinder t("StyleResolver::addSheet at last", 1);
        if (m_sharesRuleSet) {
            m_ruleSet = new RuleSet(*m_ruleSet);
            m_sharesRuleSet = false;
        }
        // Promoting this one sheet's `:host`/`::slotted` rules appends to the
        // host-tree resolver's promoted lists, which is already the right
        // result -- no rebuild of that resolver needed on this path.
        bool addedCrossScopeRule = addToRuleSet(sheet);
        recalcWebFonts();
        // A sheet with no `:host`/`::slotted` rule cannot change anything
        // outside this resolver's own tree -- when the sheet's media query
        // matches, shadow tree content is already invalidated independently
        // by CSSStyleSheet::willAddToDocument()'s per-element rule matching,
        // and when it doesn't match, the sheet's rules don't apply anywhere
        // to invalidate -- so skip the host/light-DOM flat-tree walk below.
        if (isShadowResolver() && addedCrossScopeRule) {
            invalidateShadowScopeForSheetChange();
        }
    } else {
        m_needsRecalcRuleSet = true;
        // The pending rebuild re-promotes every rule of this resolver, so the
        // host-tree resolver has to drop the previous promotions first or they
        // are duplicated. See setAdoptedSheets() for the promotion rationale.
        //
        // No cross-scope-rule gate here (unlike the fast path
        // above): this path is taken before addToRuleSet() runs for this
        // sheet, so its styleRules() may still be empty -- reading that as
        // "no promotable rule" would wrongly skip invalidating a `:host`
        // sheet's host and slotted light DOM.
        if (isShadowResolver()) {
            hostTreeResolver().setNeedsRecalcRuleSet();
            invalidateShadowScopeForSheetChange();
        }
        document()->browsingContext()->setNeedsStyleSheetsRecalc();
    }
}

void StyleResolver::removeSheet(CSSStyleSheet* sheet)
{
    m_needsRecalcRuleSet = true;
    // A removed shadow sheet's `:host`/`::slotted` rules live in the host-tree
    // resolver, which only drops them when it rebuilds -- otherwise they keep
    // styling the host and its slotted children after the sheet is gone. See
    // setAdoptedSheets() for the promotion rationale.
    //
    // The sheetHasCrossScopeRule() gate applies here too, unlike
    // addSheet()'s else path: every caller (HTMLStyleElement,
    // HTMLLinkElement, SVGStyleElement, StyleRuleImport) invokes
    // willRemovedFromDocument() -- which reads the same still-populated
    // sheet->styleRules() -- immediately before removeSheet(), so the sheet's
    // rules are never stale here the way they can be on addSheet()'s else
    // path.
    if (isShadowResolver()) {
        hostTreeResolver().setNeedsRecalcRuleSet();
        if (sheetHasCrossScopeRule(sheet)) {
            invalidateShadowScopeForSheetChange();
        }
    }
    document()->browsingContext()->setNeedsStyleSheetsRecalc();

    auto iter = std::find(m_sheets.begin(), m_sheets.end(), sheet);
    STARFISH_ASSERT(iter != m_sheets.end());
    m_sheets.erase(iter);
}

void StyleResolver::setAdoptedSheets(const GCVector<CSSStyleSheet*>& sheets)
{
    m_adoptedSheets.clear();
    for (size_t i = 0; i < sheets.size(); i++) {
        // A `delete arr[i]` hole is stored as null in the backing list; skip
        // it.
        if (sheets[i] != nullptr) {
            m_adoptedSheets.push_back(sheets[i]);
        }
    }
    m_needsRecalcRuleSet = true;
    // A `:host` rule from a shadow resolver is promoted into the host-tree
    // resolver's rule set, so changing a shadow root's adopted sheets must also
    // rebuild that resolver; otherwise a previously promoted `:host` rule
    // lingers after the adopted sheet is replaced or removed. Its rebuild
    // re-marks every shadow resolver (removeAllRules), and the recalc order
    // (document, then shadow roots in tree order, so an outer tree before the
    // trees nested in it) re-promotes the current rules.
    if (isShadowResolver()) {
        hostTreeResolver().setNeedsRecalcRuleSet();
    }
    document()->browsingContext()->setNeedsStyleSheetsRecalc();
}

void StyleResolver::removeAllRules()
{
    if (m_sharesRuleSet) {
        m_ruleSet = new RuleSet();
        m_sharesRuleSet = false;
    } else {
        m_ruleSet->clear();
    }
    m_rootLayer = nullptr;
    m_ruleSetAttrFilter.clear();
    m_lastAttrFilterArguments = nullptr;
    m_hostScopedRules.clear();
    m_slottedScopedRules.clear();

    if (m_hasSimplePseudoClassHostSelector || m_hasSlottedSelector) {
        // The promoted rules just dropped came from the shadow trees nested
        // anywhere under this resolver's own tree (see hostTreeResolver()), so
        // those resolvers must re-promote. Trees elsewhere in the document
        // promote into other resolvers and are left alone.
        Node* treeRoot = isShadowResolver()
                             ? static_cast<Node*>(m_ownerShadowRoot.value())
                             : static_cast<Node*>(document());
        Traverse::traverseIncludingShadowDOM(treeRoot, [treeRoot](Node* node) {
            if (node->isShadowRoot() && node != treeRoot) {
                node->asShadowRoot()->styleResolver().setNeedsRecalcRuleSet();
            }
        });
    }
    m_hasSimplePseudoClassHostSelector = false;
    m_hasSlottedSelector = false;
    // m_hasSlottedRuleInDocument deliberately stays raised: the shadow
    // resolvers holding the promoted rules are re-marked above only when this
    // resolver had promoted rules itself, so a tree that promoted into a
    // nested resolver would otherwise be left with rules no one consults.

    resetNextRuleSetOrder();
}

size_t StyleResolver::nextRuleSetOrder()
{
    return m_nextRuleSetOrder++;
}

void StyleResolver::resetNextRuleSetOrder()
{
    m_nextRuleSetOrder = 0;
}

class WebFontLoadChecker : public ResourceClient {
public:
    WebFontLoadChecker(Resource* res, String* wf)
        : ResourceClient(res)
        , m_familyName(wf)
    {
    }
    virtual void didLoadFailed()
    {
        ResourceClient::didLoadFailed();
        if (!isInUse()) {
            return;
        }
        resource()
            ->loader()
            ->document()
            ->browsingContext()
            ->setWholeDocumentNeedsStyleRecalc();
        clearFontCaches();
        resource()->loader()->document()->setNeedsFrameTreeBuildWithoutSelf();
        STARFISH_LOG_INFO("WebFont %s is failed to load..",
                          m_familyName->toUTF8NonGCString().data());
        notifyFontFaceSet(true);
    }

    virtual void didLoadFinished()
    {
        ResourceClient::didLoadFinished();
        if (!isInUse()) {
            return;
        }
        resource()
            ->loader()
            ->document()
            ->browsingContext()
            ->setWholeDocumentNeedsStyleRecalc();
        clearFontCaches();
        // we needs to rebuild frame tree due to considering pseudo-elements
        resource()->loader()->document()->setNeedsFrameTreeBuildWithoutSelf();
        STARFISH_LOG_INFO("WebFont %s is downloaded",
                          m_familyName->toUTF8NonGCString().data());
        resource()->loader()->document()->updateCanvasWebFontState();
        notifyFontFaceSet(false);
    }

    virtual void didLoadCanceled()
    {
        ResourceClient::didLoadCanceled();
        if (isInUse()) {
            notifyFontFaceSet(false);
        }
    }

    // A script face outside document.fonts changes nothing the document
    // renders or reports.
    bool isInUse()
    {
        auto* document = resource()->loader()->document();
        const auto& tracked = document->loadedWebFontList();
        if (std::find(tracked.begin(), tracked.end(), resource()) !=
            tracked.end()) {
            return true;
        }
        for (auto& font : document->webFontList()) {
            if (!font.fromLocal() && font.fontResource() == resource()) {
                return true;
            }
        }
        return false;
    }

    // A url() download is shared by every face naming it, whatever the
    // family, so each of those families can have cached a fallback.
    void clearFontCaches()
    {
        auto* document = resource()->loader()->document();
        auto* selector = document->fontSelector();
        selector->clearCache(m_familyName);
        for (auto& font : document->webFontList()) {
            if (!font.fromLocal() && font.fontResource() == resource()) {
                selector->clearCache(font.familyName());
            }
        }
    }

    void notifyFontFaceSet(bool failed)
    {
        if (auto fonts = resource()->loader()->document()->fontsIfCreated()) {
            fonts.value()->didChangeFontLoadingState(failed);
        }
    }

    String* m_familyName;
};

// Holds the rules of the user agent sheet alone. Every shadow tree starts with
// that sheet, and most, like the one of a <select>'s arrow, never get another,
// so those share this rule set instead of building the same one each.
StyleResolver& StyleResolver::userAgentResolver()
{
    STARFISH_ASSERT(!isShadowResolver());
    if (!m_userAgentResolver) {
        m_userAgentResolver = new StyleResolver(document());
        m_userAgentResolver->addToRuleSet(m_sheets[0]);
    }
    return *m_userAgentResolver.value();
}

void StyleResolver::recalcRuleSetIfNeeds()
{
    if (m_needsRecalcRuleSet) {
        m_needsRecalcRuleSet = false;

        Optional<CascadeLayer*> oldRootLayer = m_rootLayer;
        removeAllRules();

        m_viewportDependentMediaQueryResults.clear();
        m_deviceDependentMediaQueryResults.clear();
        GCVector<std::pair<CSSStyleDeclaration*, ResourceURL*>> oldWebFonts;
        oldWebFonts.swap(m_webFonts);

        size_t sheets = m_sheets.size();
        // ShadowRoot() adds the user agent sheet, and it is never removed.
        if (isShadowResolver() && sheets == 1 && m_adoptedSheets.empty()) {
            StyleResolver& ua = document()->styleResolver().userAgentResolver();
            m_ruleSet = ua.m_ruleSet;
            m_ruleSetAttrFilter = ua.m_ruleSetAttrFilter;
            m_nextRuleSetOrder = ua.m_nextRuleSetOrder;
            m_sharesRuleSet = true;
            sheets = 0;
        }

        // We can use non gc vector
        // because CSSStyleSheets has string reference to each
        // CSSStyleDeclaration
        for (size_t i = 0; i < sheets; i++) {
            CSSStyleSheet* sheet = m_sheets[i];
            addToRuleSet(sheet);
        }

        // Adopted style sheets cascade after the tree's own <style>/<link>
        // sheets. The :host promotion inside addToRuleSet still applies, so a
        // `:host` rule from an adopted sheet reaches the host's cascade.
        size_t adopted = m_adoptedSheets.size();
        for (size_t i = 0; i < adopted; i++) {
            addToRuleSet(m_adoptedSheets[i]);
        }

        if (oldRootLayer && m_rootLayer &&
            !CascadeLayer::haveSameOrder(oldRootLayer.value(),
                                         m_rootLayer.value())) {
            // Rules of sheets that did not change can win or lose now.
            document()->browsingContext()->setWholeDocumentNeedsStyleRecalc();
        }

        recalcWebFonts();
        dropWebFontsOfRemovedRules(oldWebFonts);
    }
}

static void extractValuesforSelector(const CSSSelector* selector,
                                     AtomicString& id, AtomicString& className,
                                     AtomicString& tagName)
{
    STARFISH_ASSERT(selector != nullptr);

    switch (selector->type()) {
    case CSSSelector::Id:
        id = selector->selectorText();
        break;
    case CSSSelector::Class:
        className = selector->selectorText();
        break;
    case CSSSelector::Tag:
        tagName = selector->selectorText();
        break;
    case CSSSelector::NamespacedTag: {
        // Bucket by local name same as a plain Tag, unless the local name
        // itself is the wildcard (`svg|*`) -- that has no concrete tag name
        // to key a bucket by, so leave tagName unset and let it fall through
        // to the universal-rules bucket (checked by the ancestor filter path
        // above; still safe, just not tag-bucket-optimized).
        const QualifiedName& name =
            selector->asCSSNamespacedTagSelector()->qualifiedName();
        if (!name.localName()->equals("*")) {
            tagName = selector->selectorText();
        }
        break;
    }
    default:
        break;
    }
}

Optional<WebFont> StyleResolver::resolveWebFont(CSSStyleDeclaration* decl,
                                                ResourceURL* baseURL,
                                                bool track)
{
#if defined(PORT_FONT_BACKEND_FREETYPE)
    if (!decl->hasCSSValuePair(CSSStyleValuePair::KeyKind::FontFamily) ||
        decl->getCSSValuePair(CSSStyleValuePair::KeyKind::FontFamily)
                .valueKind() !=
            CSSStyleValuePair::ValueKind::KeywordValueKind ||
        !decl->hasCSSValuePair(CSSStyleValuePair::KeyKind::Src)) {
        return NullOption;
    }
    String* fontFamily =
        decl->getCSSValuePair(CSSStyleValuePair::KeyKind::FontFamily)
            .keywordValue();
    FontFaceSrcData* src =
        decl->getCSSValuePair(CSSStyleValuePair::KeyKind::Src)
            .fontFaceSrcDataValue();
    UnicodeRangeList* unicodeRanges = nullptr;
    if (decl->hasCSSValuePair(CSSStyleValuePair::KeyKind::UnicodeRange)) {
        auto rangeText =
            decl->getCSSValuePair(CSSStyleValuePair::KeyKind::UnicodeRange)
                .keywordValue()
                ->toUTF8NonGCString();
        unicodeRanges =
            UnicodeRangeList::parse(rangeText.data(), rangeText.length());
    }
    bool isFontWeightSpecified =
        decl->hasCSSValuePair(CSSStyleValuePair::KeyKind::FontWeight);
    bool isFontStyleSpecified =
        decl->hasCSSValuePair(CSSStyleValuePair::KeyKind::FontStyle);
    FontStyleValue style = FontStyleValue::NormalFontStyleValue;
    char weight = FontWeightValue::NormalFontWeightValue;
    if (isFontWeightSpecified) {
        auto w = decl->getCSSValuePair(CSSStyleValuePair::KeyKind::FontWeight);
        if (w.valueKind() !=
            CSSStyleValuePair::ValueKind::FontWeightValueKind) {
            isFontWeightSpecified = false;
        } else {
            weight = w.fontWeightValue();
        }
    }

    switch (weight) {
    case OneHundredFontWeightValue:
        weight = 1;
        break;
    case TwoHundredsFontWeightValue:
        weight = 2;
        break;
    case ThreeHundredsFontWeightValue:
        weight = 3;
        break;
    case FourHundredsFontWeightValue:
    case NormalFontWeightValue:
        weight = 4;
        break;
    case FiveHundredsFontWeightValue:
        weight = 5;
        break;
    case SixHundredsFontWeightValue:
        weight = 6;
        break;
    case SevenHundredsFontWeightValue:
    case BoldFontWeightValue:
        weight = 7;
        break;
    case EightHundredsFontWeightValue:
        weight = 8;
        break;
    case NineHundredsFontWeightValue:
        weight = 9;
        break;
    default:
        break;
    }

    if (isFontStyleSpecified) {
        auto w = decl->getCSSValuePair(CSSStyleValuePair::KeyKind::FontStyle);
        if (w.valueKind() != CSSStyleValuePair::ValueKind::FontStyleValueKind) {
            isFontStyleSpecified = false;
        } else {
            style = w.fontStyleValue();
        }
    }

    if (src->data().empty()) {
        return NullOption;
    }
    ResourceURL* base =
        baseURL && baseURL->isValid() ? baseURL : document()->documentURI();
    ResourceURL* resolved = base;
    FontFaceSrcData* list = src;
    if (src->data().size() == 1) {
        const auto& source = src->data().front();
        if (std::get<1>(source) == FontFaceSrcData::Local) {
            return WebFont(isFontStyleSpecified, isFontWeightSpecified,
                           fontFamily, style, weight, std::get<0>(source),
                           unicodeRanges);
        }
        if (std::get<2>(source) != FontFaceSrcData::Unknown) {
            resolved = new ResourceURL(std::get<0>(source), base->urlString());
            list = nullptr;
        }
    }

    for (auto* cached : document()->m_loadedWebFontList) {
        if (cached->matchesSource(resolved, list, fontFamily, style, weight)) {
            return WebFont(isFontStyleSpecified, isFontWeightSpecified,
                           fontFamily, style, weight, cached, unicodeRanges);
        }
    }
    auto& loader = document()->resourceLoader();
    auto* res = list ? FontResource::createSourceList(base, &loader, list,
                                                      fontFamily, style, weight)
                     : loader.fetchFont(resolved);
    res->addResourceClient(new WebFontLoadChecker(res, fontFamily));
    if (!track) {
        return WebFont(isFontStyleSpecified, isFontWeightSpecified, fontFamily,
                       style, weight, res, unicodeRanges);
    }
    document()->m_loadedWebFontList.push_back(res);
    if (auto fonts = document()->fontsIfCreated()) {
        fonts.value()->didChangeFontLoadingState();
    }
    return WebFont(isFontStyleSpecified, isFontWeightSpecified, fontFamily,
                   style, weight, res, unicodeRanges);
#else
    return NullOption;
#endif
}

void StyleResolver::recalcWebFonts()
{
    bool hadStaleSelection = false;
    for (const auto& rule : m_webFonts) {
        auto resolvedFont = resolveWebFont(rule.first, rule.second);
        if (!resolvedFont) {
            continue;
        }
        auto& webFont = resolvedFont.value();
        auto& fonts = document()->m_webFontList;
        if (std::find(fonts.begin(), fonts.end(), webFont) == fonts.end()) {
            fonts.push_back(webFont);
            // Font matching has to see the new face
            // (https://drafts.csswg.org/css-fonts-4/#font-matching-algorithm),
            // but text styled before this rule arrived, e.g. from a late
            // <link> sheet, cached its family's selection without it.
            hadStaleSelection |=
                document()->fontSelector()->clearCache(webFont.familyName());
        }
        if (!webFont.fromLocal() && webView()->needsDownloadWebFontsEarly()) {
            webFont.fontResource()->requestIfNeeded();
        }
    }
    if (hadStaleSelection) {
        document()->browsingContext()->setWholeDocumentNeedsStyleRecalc();
        document()->setNeedsFrameTreeBuildWithoutSelf();
        document()->updateCanvasWebFontState();
    }
}

void StyleResolver::dropWebFontsOfRemovedRules(
    const GCVector<std::pair<CSSStyleDeclaration*, ResourceURL*>>& oldWebFonts)
{
    auto& fonts = document()->m_webFontList;
    bool hadStaleSelection = false;
    for (const auto& rule : oldWebFonts) {
        if (std::find(m_webFonts.begin(), m_webFonts.end(), rule) !=
            m_webFonts.end()) {
            continue;
        }
        // The removed rule's download is tracked, so this finds it again
        // rather than starting a new one.
        auto removed = resolveWebFont(rule.first, rule.second);
        if (!removed) {
            continue;
        }
        auto it = std::find(fonts.begin(), fonts.end(), removed.value());
        // A removed rule's face leaves font matching
        // (https://drafts.csswg.org/css-font-loading/#font-face-css-connection)
        // unless another rule or an added face still provides it.
        if (it == fonts.end() || isWebFontInUse(removed.value())) {
            continue;
        }
        fonts.erase(it);
        hadStaleSelection |= document()->fontSelector()->clearCache(
            removed.value().familyName());
    }
    if (hadStaleSelection) {
        document()->browsingContext()->setWholeDocumentNeedsStyleRecalc();
        document()->setNeedsFrameTreeBuildWithoutSelf();
        document()->updateCanvasWebFontState();
    }
}

bool StyleResolver::isWebFontInUse(WebFont& font)
{
    if (auto set = document()->fontsIfCreated()) {
        if (set.value()->hasAddedFont(font)) {
            return true;
        }
    }
    // Every tree's resolver adds its faces to the one document list.
    bool inUse = document()->styleResolver().hasWebFontRule(font);
    Traverse::traverseIncludingShadowDOM(document(), [&](Node* node) {
        if (!inUse && node->isShadowRoot()) {
            inUse = node->asShadowRoot()->styleResolver().hasWebFontRule(font);
        }
    });
    return inUse;
}

bool StyleResolver::hasWebFontRule(WebFont& font)
{
    for (const auto& rule : m_webFonts) {
        auto face = resolveWebFont(rule.first, rule.second);
        if (face && face.value() == font) {
            return true;
        }
    }
    return false;
}

bool StyleResolver::addToRuleSet(CSSStyleSheet* sheet)
{
    sheet->parseSheetIfneeds();

    const MediaQueryEvaluator& evaluator = mediaQueryEvaluator();
    if (sheet->mediaQuerySet() &&
        !sheet->matchesMediaQueries(evaluator, sheet->mediaQuerySet(),
                                    &m_viewportDependentMediaQueryResults,
                                    &m_deviceDependentMediaQueryResults)) {
        return false;
    }

    if (!m_rootLayer) {
        m_rootLayer = new CascadeLayer();
    }
    sheet->clearStyleRules();
    sheet->clearKeyframesRules();
    sheet->collectRulesOfSheet(
        sheet, m_webFonts,
        new StyleRuleContext(sheet->url(), m_rootLayer.value()), *this,
        &m_viewportDependentMediaQueryResults,
        &m_deviceDependentMediaQueryResults);
    m_rootLayer->updateOrder();

    bool addedCrossScopeRule = false;
    bool isInShadowScope = isShadowResolver();
    size_t rules = sheet->styleRules().size();
    for (size_t j = 0; j < rules; j++) {
        StyleRule* rule = sheet->styleRules()[j].first;
        switch (rule->shadowScopeRuleTarget()) {
        case StyleRule::ShadowScopeRuleTarget::Local:
            addToRuleSet(sheet->styleRules()[j]);
            break;
        case StyleRule::ShadowScopeRuleTarget::Host:
            if (UNLIKELY(isInShadowScope)) {
                hostTreeResolver().addHostScopedRule(sheet->styleRules()[j],
                                                     ownerHost());
                hostTreeResolver().m_hasSimplePseudoClassHostSelector = true;
                addedCrossScopeRule = true;
            }
            // https://drafts.csswg.org/css-shadow-1/#host-selector
            // Outside a shadow tree, :host and :host() match nothing.
            break;
        case StyleRule::ShadowScopeRuleTarget::Slotted:
            if (UNLIKELY(isInShadowScope)) {
                hostTreeResolver().addSlottedScopedRule(sheet->styleRules()[j],
                                                        ownerHost());
                hostTreeResolver().m_hasSlottedSelector = true;
                document()->styleResolver().m_hasSlottedRuleInDocument = true;
                addedCrossScopeRule = true;
            }
            // A ::slotted() rule outside a shadow tree has no originating
            // slot and cannot match anything, so do not add it as a local
            // rule.
            break;
        }
    }

    for (const auto& rule : sheet->keyframes()) {
        m_ruleSet->keyframes().push_back(rule);
    }

    // shortcut: an @property in a shadow tree does not register, although
    // registrations are document-wide; collect those into the document's
    // resolver once a page needs them.
    if (!isInShadowScope) {
        for (const auto& rule : sheet->propertyRules()) {
            m_ruleSet->propertyRules().push_back(rule);
        }
    }

    for (const auto& rule : sheet->counterStyleRules()) {
        m_ruleSet->counterStyleRules().push_back(rule);
        m_ruleSet->counterStyles().push_back(nullptr);
    }

    if (m_rootLayer->hasSublayers()) {
        m_ruleSet->sortNameRulesByLayer();
    }

    return addedCrossScopeRule;
}

// Registers attribute selectors found inside a functional pseudo-class's
// arguments (e.g. :is([attr]), :not([attr]), :host([attr])) in the attr
// filter, so that attribute mutations correctly trigger a restyle. Nested
// functional pseudos (e.g. :is(:not([attr])), or the :is() a CSS Nesting
// parent list becomes inside another) are walked too.
void StyleResolver::registerAttrFilterFromSelectorArguments(
    CSSPseudoSelector* pseudoSelector)
{
    // :has() watches attributes at the nodes it inspected. Registering them
    // here would also restyle unrelated sibling and descendant subtrees.
    if (pseudoSelector->pseudoType() == CSSSelector::PseudoHas ||
        pseudoSelector == m_lastAttrFilterArguments) {
        return;
    }
    GCVector<CSSSelectorList*>& args = pseudoSelector->selectorArguments();
    for (size_t i = 0; i < args.size(); i++) {
        CSSSelectorList* branch = args[i];
        for (size_t j = 0; j < branch->size(); j++) {
            CSSSelector* inner = branch->at(j).m_selector;
            if (inner->isAttributeSelector()) {
                if (!mayHaveAttrSelectorWithName(inner->asCSSAttributeSelector()
                                                     ->attribute()
                                                     .localNameAtomic())) {
                    m_ruleSetAttrFilter.push_back(
                        inner->asCSSAttributeSelector()
                            ->attribute()
                            .localNameAtomic());
                }
            } else if (inner->isPseudoSelector() && inner->asCSSPseudoSelector()
                                                        ->selectorArguments()
                                                        .size()) {
                registerAttrFilterFromSelectorArguments(
                    inner->asCSSPseudoSelector());
            }
        }
    }
    m_lastAttrFilterArguments = pseudoSelector;
}

void StyleResolver::addHostScopedRule(CollectedStyleRule rule, Element* host)
{
    rule.first->initFlagsRelatedWithSelectorList();

    // Register any attribute selectors inside :host() in the attr filter so
    // that attribute mutations on the host element correctly trigger a restyle.
    // This mirrors the same loop in addToRuleSet(pair).
    auto selectorList = rule.first->selectorList();
    size_t size = selectorList.size();
    for (size_t i = 0; i < size; i++) {
        CSSSelector* selector = selectorList[i].m_selector;
        if (selector->isAttributeSelector()) {
            if (!mayHaveAttrSelectorWithName(selector->asCSSAttributeSelector()
                                                 ->attribute()
                                                 .localNameAtomic())) {
                m_ruleSetAttrFilter.push_back(selector->asCSSAttributeSelector()
                                                  ->attribute()
                                                  .localNameAtomic());
            }
        }
        if (UNLIKELY(
                selector->type() == CSSSelector::Type::PseudoClass &&
                selector->asCSSPseudoSelector()->selectorArguments().size())) {
            registerAttrFilterFromSelectorArguments(
                selector->asCSSPseudoSelector());
        }
    }

    size_t order = nextRuleSetOrder();
    rule.first->setOrder(order);
    m_hostScopedRules.push_back(
        HostScopedRule{ rule.first, rule.second, host });
}

void StyleResolver::addSlottedScopedRule(CollectedStyleRule rule, Element* host)
{
    rule.first->initFlagsRelatedWithSelectorList();

    // Register any attribute selectors inside the rule (including inside
    // ::slotted()'s argument) in the attr filter so that attribute mutations
    // on a slotted element correctly trigger a restyle. Mirrors
    // addHostScopedRule, generalized to also cover the PseudoElement
    // (::slotted) case since its argument can itself carry attribute
    // selectors (e.g. ::slotted([disabled])).
    auto selectorList = rule.first->selectorList();
    size_t size = selectorList.size();
    for (size_t i = 0; i < size; i++) {
        CSSSelector* selector = selectorList[i].m_selector;
        if (selector->isAttributeSelector()) {
            if (!mayHaveAttrSelectorWithName(selector->asCSSAttributeSelector()
                                                 ->attribute()
                                                 .localNameAtomic())) {
                m_ruleSetAttrFilter.push_back(selector->asCSSAttributeSelector()
                                                  ->attribute()
                                                  .localNameAtomic());
            }
        }
        if (UNLIKELY(
                selector->isPseudoSelector() &&
                selector->asCSSPseudoSelector()->selectorArguments().size())) {
            registerAttrFilterFromSelectorArguments(
                selector->asCSSPseudoSelector());
        }
    }

    size_t order = nextRuleSetOrder();
    rule.first->setOrder(order);
    m_slottedScopedRules.push_back(
        SlottedScopedRule{ rule.first, rule.second, host });
}

void StyleResolver::addToRuleSet(CollectedStyleRule rule)
{
    rule.first->initFlagsRelatedWithSelectorList();
    auto selectorList = rule.first->selectorList();

    AtomicString id;
    AtomicString className;
    AtomicString tagName;

    size_t size = selectorList.size();

    auto relation = selectorList[0].m_relation;
    extractValuesforSelector(selectorList[0].m_selector, id, className,
                             tagName);

    for (size_t i = 0; i < size && relation == CSSSelectorListItem::SubSelector;
         i++) {
        relation = selectorList[i].m_relation;
        extractValuesforSelector(selectorList[i].m_selector, id, className,
                                 tagName);
    }

    for (size_t i = 0; i < size; i++) {
        CSSSelector* selector = selectorList[i].m_selector;
        if (selector->isAttributeSelector()) {
            if (!mayHaveAttrSelectorWithName(selector->asCSSAttributeSelector()
                                                 ->attribute()
                                                 .localNameAtomic())) {
                m_ruleSetAttrFilter.push_back(selector->asCSSAttributeSelector()
                                                  ->attribute()
                                                  .localNameAtomic());
            }
        }
        if (UNLIKELY(
                selector->type() == CSSSelector::Type::PseudoClass &&
                selector->asCSSPseudoSelector()->selectorArguments().size())) {
            // For functional pseudo-class selectors such as :not(), :is(),
            // :where(), :host() the argument can itself contain attribute
            // selectors (e.g. :is([attr])).
            registerAttrFilterFromSelectorArguments(
                selector->asCSSPseudoSelector());
        }
    }

    size_t order = nextRuleSetOrder();
    rule.first->setOrder(order);

    if (!id.isEmptyAtomicString()) {
        m_ruleSet->idRules().insert(std::make_pair(id, rule));
        return;
    }
    if (!className.isEmptyAtomicString()) {
        m_ruleSet->classRules().insert(std::make_pair(className, rule));
        return;
    }
    if (!tagName.isEmptyAtomicString()) {
        m_ruleSet->tagRules().insert(std::make_pair(tagName, rule));
        // Bucket uppercase type selectors under both original and lowercased
        // spellings so matchAllRules() can look up elementName directly
        // without lowercasing every element on the hot path.
        CSSSelector* subject = selectorList[0].m_selector;
        AtomicString original;
        if (subject->isCaseInsensitiveTagSelector()) {
            original =
                subject->asCSSCaseInsensitiveTagSelector()->originalText();
        } else if (subject->type() == CSSSelector::Type::NamespacedTag) {
            original = subject->asCSSNamespacedTagSelector()
                           ->qualifiedName()
                           .localNameAtomic();
        }
        if (!original.isEmptyAtomicString() && original != tagName) {
            m_ruleSet->tagRules().insert(std::make_pair(original, rule));
        }
        return;
    }
    m_ruleSet->universalRules().push_back(rule);
}

Optional<StyleRuleProperty*> StyleResolver::registeredProperty(
    const AtomicString& name) const
{
    const auto& rules = document()->styleResolver().ruleSet()->propertyRules();
    for (size_t i = rules.size(); i > 0; i--) {
        if (rules[i - 1].first->name() == name) {
            return rules[i - 1].first;
        }
    }
    return NullOption;
}

const CounterStyle* StyleResolver::counterStyle(String* name)
{
    if (name->startsWith("symbols(")) {
        // shortcut: a symbols() style is rebuilt on every lookup; cache it if
        // symbols() shows up in hot paths.
        return CSSParser(document()).parseSymbolsFunction(name).value();
    }
    Optional<const CounterStyle*> predefined =
        CounterStyle::predefined(name, document());
    if (predefined) {
        name = predefined->name();
    }
    if (Optional<const CounterStyle*> style = authorCounterStyle(name)) {
        return style.value();
    }
    // Rules of the document tree also reach into shadow trees.
    if (isShadowResolver()) {
        if (Optional<const CounterStyle*> style =
                document()->styleResolver().authorCounterStyle(name)) {
            return style.value();
        }
    }
    return predefined ? predefined.value()
                      : CounterStyle::getDecimalCounter(document()->starfish());
}

// The last @counter-style rule with |name| wins the cascade.
Optional<const CounterStyle*> StyleResolver::authorCounterStyle(String* name)
{
    const auto& rules = m_ruleSet->counterStyleRules();
    for (size_t i = rules.size(); i-- > 0;) {
        if (!rules[i].first->name()->equals(name)) {
            continue;
        }
        if (!m_ruleSet->counterStyles()[i]) {
            StyleRuleCounterStyle* rule = rules[i].first;
            const CounterStyle* extended =
                CounterStyle::getDecimalCounter(document()->starfish());
            Optional<String*> extendsName = rule->extendsName();
            if (extendsName && !extendsLoopsBack(rule)) {
                extended = counterStyle(extendsName.value());
            }
            CounterStyle* style = rule->createCounterStyle(extended);
            // Stored before resolving the fallback, which may lead back here.
            m_ruleSet->counterStyles()[i] = style;
            if (Optional<String*> fallbackName = rule->fallbackName()) {
                style->setFallback(counterStyle(fallbackName.value()));
            }
        }
        return m_ruleSet->counterStyles()[i];
    }
    return NullOption;
}

// css-counter-styles-3: styles whose "extends" chain forms a cycle extend
// decimal instead.
bool StyleResolver::extendsLoopsBack(StyleRuleCounterStyle* start)
{
    const auto& rules = m_ruleSet->counterStyleRules();
    StyleRuleCounterStyle* rule = start;
    for (size_t step = 0; step < rules.size(); step++) {
        Optional<String*> extendsName = rule->extendsName();
        if (!extendsName) {
            return false;
        }
        Optional<StyleRuleCounterStyle*> next;
        for (size_t i = rules.size(); i-- > 0 && !next;) {
            if (rules[i].first->name()->equals(extendsName.value())) {
                next = rules[i].first;
            }
        }
        if (!next) {
            return false;
        }
        if (next.value() == start) {
            return true;
        }
        rule = next.value();
    }
    return false;
}

const MediaQueryEvaluator& StyleResolver::mediaQueryEvaluator()
{
    if (m_mediaQueryEvaluator == nullptr) {
        m_mediaQueryEvaluator = new MediaQueryEvaluator(
            String::fromUTF8("screen"), new MediaValues(document()->frame()));
    }
    return *m_mediaQueryEvaluator;
}

bool StyleResolver::mediaQueryAffectedByViewportChange()
{
    auto evaluator = mediaQueryEvaluator();
    auto results = viewportDependentMediaQueryResults();
    for (size_t i = 0; i < results.size(); i++) {
        if (evaluator.eval(results[i]->expression()) != results[i]->result()) {
            return true;
        }
    }
    return false;
}

bool StyleResolver::mediaQueryAffectedByDeviceChange()
{
    auto evaluator = mediaQueryEvaluator();
    auto results = deviceDependentMediaQueryResults();
    for (size_t i = 0; i < results.size(); i++) {
        if (evaluator.eval(results[i]->expression()) != results[i]->result()) {
            return true;
        }
    }
    return false;
}

#ifdef STARFISH_ENABLE_TEST
void dump(Node* node, unsigned depth)
{
    STARFISH_ASSERT(node != nullptr);

    if (node->isElement()) {
        for (unsigned i = 0; i < depth; i++) {
            printf("  ");
        }

        node->asElement()->dumpStyle();
        printf("\n");
    }

    Node* child = node->firstChild();
    while (child) {
        if (child->isElement()) {
            dump(child, depth + 1);
            if (child->isHTMLIFrameElement() &&
                child->asHTMLIFrameElement()->browsingContext()) {
                dump(child->asHTMLIFrameElement()
                         ->browsingContext()
                         ->document()
                         ->asNode(),
                     depth + 1);
            }
        }
        child = child->nextSibling();
    }
}

void StyleResolver::dumpDOMStyle(Document* document)
{
    STARFISH_ASSERT(document != nullptr);

    dump(document->asNode(), 0);
    printf("\n");
}
#endif
} // namespace Starfish
