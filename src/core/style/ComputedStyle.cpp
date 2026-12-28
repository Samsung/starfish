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

#include <SkMatrix.h>
#include <algorithm>

#include "StarfishConfig.h"
#include "Starfish.h"

#include "core/animation/AnimationTask.h"
#include "core/animation/util/AnimationUtil.h"
#include "core/animation/CubicBezier.h"
#include "core/animation/Steps.h"
#include "core/dom/Node.h"
#include "core/dom/Document.h"
#include "core/dom/Element.h"
#include "core/dom/HTMLDialogElement.h"
#include "core/dom/HTMLHtmlElement.h"
#include "core/dom/PseudoElement.h"
#include "core/page/BrowsingContext.h"
#include "core/layout/Frame.h"
#include "core/layout/FrameBlockBox.h"
#include "core/layout/FrameTreeBuilder.h"
#include "core/page/Window.h"
#include "core/page/WebView.h"
#include "core/style/CalcData.h"
#include "core/style/CSSProperty.h"
#include "core/style/MediaQueryEvaluator.h"
#include "core/style/FilterFunctions.h"
#include "core/style/GradientData.h"
#include "core/style/WillChangeData.h"
#include "core/style/ComputedStyle.h"
#include "core/style/AncestorSelectorFilter.h"

#include "platform/loader/ResourceLoader.h"

namespace Starfish {

#define _DAMAGED_KEYS(PropName, ...) (damagedKeys[PropName])

// args: property [, dependency_1 [, dependency_2]]
#define NEED_TRANSITION(...)       \
    (_DAMAGED_KEYS(__VA_ARGS__) && \
     (isPropertyAll || _checkCSSProperty(property, __VA_ARGS__)))

#define RETURN_NEED_TRANSITION(...)     \
    if (NEED_TRANSITION(__VA_ARGS__)) { \
        return true;                    \
    }

static inline bool _checkCSSProperty(CSSStyleValuePair::KeyKind kind,
                                     CSSStyleValuePair::KeyKind a)
{
    return kind == a;
}

static inline bool _checkCSSProperty(CSSStyleValuePair::KeyKind kind,
                                     CSSStyleValuePair::KeyKind a,
                                     CSSStyleValuePair::KeyKind b)
{
    return kind == a || kind == b;
}

static inline bool _checkCSSProperty(CSSStyleValuePair::KeyKind kind,
                                     CSSStyleValuePair::KeyKind a,
                                     CSSStyleValuePair::KeyKind b,
                                     CSSStyleValuePair::KeyKind c)
{
    return kind == a || kind == b || kind == c;
}

RareComputedStyleData::Iterator RareComputedStyleData::findEntry(KeyKind key)
{
    return std::find_if(m_styles.begin(), m_styles.end(),
                        [key](const RareComputedStyleValuePair& entry) {
                            return entry.m_keyKind == key;
                        });
}

RareComputedStyleData::RareComputedStyleValue&
RareComputedStyleData::appendValue(KeyKind key, RareComputedStyleValue value)
{
    m_styles.emplace_back(key, value);
    return m_styles.back().m_value;
}

RareComputedStyleData::RareComputedStyleValue&
RareComputedStyleData::ensureValue(KeyKind key, RareComputedStyleValue initial)
{
    auto it = findEntry(key);
    if (it != m_styles.end()) {
        return it->m_value;
    }
    return appendValue(key, initial);
}

void* RareComputedStyleData::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(RareComputedStyleData));
    bool& typeInited = GCDescriptorCache<RareComputedStyleData>::inited;
    GC_descr& descr = GCDescriptorCache<RareComputedStyleData>::descr;
    if (!typeInited) {
        GC_word obj_bitmap[GC_BITMAP_SIZE(RareComputedStyleData)] = { 0 };
        GC_set_bit(obj_bitmap, GC_WORD_OFFSET(RareComputedStyleData, m_styles));
        descr =
            GC_make_descriptor(obj_bitmap, GC_WORD_LEN(RareComputedStyleData));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

void* ComputedStyle::InheritedStylesRareData::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(ComputedStyle::InheritedStylesRareData));
    bool& typeInited =
        GCDescriptorCache<ComputedStyle::InheritedStylesRareData>::inited;
    GC_descr& descr =
        GCDescriptorCache<ComputedStyle::InheritedStylesRareData>::descr;
    if (!typeInited) {
        GC_word obj_bitmap[GC_BITMAP_SIZE(
            ComputedStyle::InheritedStylesRareData)] = { 0 };
        GC_set_bit(obj_bitmap,
                   GC_WORD_OFFSET(ComputedStyle::InheritedStylesRareData,
                                  m_textShadowDataList));
        GC_set_bit(obj_bitmap,
                   GC_WORD_OFFSET(ComputedStyle::InheritedStylesRareData,
                                  m_colorScheme));
        GC_set_bit(obj_bitmap,
                   GC_WORD_OFFSET(ComputedStyle::InheritedStylesRareData,
                                  m_extendedColor));
        GC_set_bit(obj_bitmap,
                   GC_WORD_OFFSET(ComputedStyle::InheritedStylesRareData,
                                  m_listStyleData.m_counterStyle));
        GC_set_bit(obj_bitmap,
                   GC_WORD_OFFSET(ComputedStyle::InheritedStylesRareData,
                                  m_listStyleData.m_image));
        GC_set_bit(obj_bitmap,
                   GC_WORD_OFFSET(ComputedStyle::InheritedStylesRareData,
                                  m_listStyleData.m_imageResource));
        GC_set_bit(
            obj_bitmap,
            GC_WORD_OFFSET(ComputedStyle::InheritedStylesRareData, m_fill));
        GC_set_bit(
            obj_bitmap,
            GC_WORD_OFFSET(ComputedStyle::InheritedStylesRareData, m_stroke));
        GC_set_bit(obj_bitmap,
                   GC_WORD_OFFSET(ComputedStyle::InheritedStylesRareData,
                                  m_letterSpacing));
        GC_set_bit(obj_bitmap,
                   GC_WORD_OFFSET(ComputedStyle::InheritedStylesRareData,
                                  m_textIndent));
        GC_set_bit(obj_bitmap,
                   GC_WORD_OFFSET(ComputedStyle::InheritedStylesRareData,
                                  m_wordSpacing));
        GC_set_bit(obj_bitmap,
                   GC_WORD_OFFSET(ComputedStyle::InheritedStylesRareData,
                                  m_horizontalBorderSpacing));
        GC_set_bit(obj_bitmap,
                   GC_WORD_OFFSET(ComputedStyle::InheritedStylesRareData,
                                  m_verticalBorderSpacing));
        GC_set_bit(obj_bitmap,
                   GC_WORD_OFFSET(ComputedStyle::InheritedStylesRareData,
                                  m_strokeWidth));
        GC_set_bit(obj_bitmap,
                   GC_WORD_OFFSET(ComputedStyle::InheritedStylesRareData,
                                  m_strokeDasharray));
        descr = GC_make_descriptor(
            obj_bitmap, GC_WORD_LEN(ComputedStyle::InheritedStylesRareData));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

void* ComputedStyle::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(ComputedStyle));
    bool& typeInited = GCDescriptorCache<ComputedStyle>::inited;
    GC_descr& descr = GCDescriptorCache<ComputedStyle>::descr;
    if (!typeInited) {
        GC_word obj_bitmap[GC_BITMAP_SIZE(ComputedStyle)] = { 0 };
        GC_set_bit(obj_bitmap,
                   GC_WORD_OFFSET(ComputedStyle, m_inheritedStyles.m_rareData));
        GC_set_bit(
            obj_bitmap,
            GC_WORD_OFFSET(ComputedStyle, m_inheritedStyles.m_fontFamilyDatas));
        GC_set_bit(obj_bitmap, GC_WORD_OFFSET(ComputedStyle,
                                              m_inheritedStyles.m_lineHeight));
        GC_set_bit(obj_bitmap, GC_WORD_OFFSET(ComputedStyle, m_font));
        GC_set_bit(
            obj_bitmap,
            GC_WORD_OFFSET(ComputedStyle, m_rareComputedStyleData.m_styles));
        descr = GC_make_descriptor(obj_bitmap, GC_WORD_LEN(ComputedStyle));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

bool ComputedStyle::hasFilter()
{
    if (!m_rareComputedStyleData.m_styles.size()) {
        return false;
    }

    return m_rareComputedStyleData.filter() != nullptr &&
           m_rareComputedStyleData.filter()->size();
}

bool ComputedStyle::hasAvailableFilter()
{
    return hasFilter() && m_rareComputedStyleData.filter()->hasEffect();
}

bool ComputedStyle::hasTransforms(Frame* frame)
{
    return transforms(frame) != nullptr ||
           (m_rareComputedStyleData.hasIndividualTransforms() &&
            frame->isTransformable());
}

bool ComputedStyle::hasComplexTransforms(Frame* frame)
{
    StyleTransformDataGroup* t = transforms(frame);
    if (t) {
        return t->hasComplexTransform();
    } else {
        return false;
    }
}

bool ComputedStyle::has3DTransforms(Frame* frame)
{
    StyleTransformDataGroup* t = transforms(frame);
    if (t) {
        return t->has3DTransform();
    } else {
        return false;
    }
}

StyleTransformDataGroup* ComputedStyle::transforms(NULLABLE Frame* frame)
{
    if (hasRareComputeStyleData() == false) {
        return nullptr;
    }

    // https://www.w3.org/TR/css-transforms-1/#transformable-element
    if (frame != nullptr && frame->isTransformable() == false) {
        return nullptr;
    }

    StyleTransformDataGroup* transforms = m_rareComputedStyleData.transforms();
    if (transforms) {
        return transforms;
    }

    return nullptr;
}

TimingFunction* ComputedStyle::knownTimingFunction(TimingFunctionValue v)
{
    switch (v) {
    case TimingFunctionValue::TimingFunctionEaseValue:
        return CubicBezier::createCubicBezier(CubicBezierEaseType::Ease);
    case TimingFunctionValue::TimingFunctionLinearValue:
        return CubicBezier::createCubicBezier(CubicBezierEaseType::Linear);
    case TimingFunctionValue::TimingFunctionEaseInValue:
        return CubicBezier::createCubicBezier(CubicBezierEaseType::Easein);
    case TimingFunctionValue::TimingFunctionEaseOutValue:
        return CubicBezier::createCubicBezier(CubicBezierEaseType::EaseOut);
    case TimingFunctionValue::TimingFunctionEaseInOutValue:
        return CubicBezier::createCubicBezier(CubicBezierEaseType::EaseInout);
    case TimingFunctionValue::TimingFunctionStepStartValue:
        return Steps::createSteps(1, Steps::StepPosition::START);
    case TimingFunctionValue::TimingFunctionStepEndValue:
        return Steps::createSteps(1, Steps::StepPosition::END);
    }
    STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
}

class BackgroundImageResourceClient : public ResourceClient {
public:
    BackgroundImageResourceClient(Resource* res, Node* node)
        : ResourceClient(res)
        , m_node(node)
    {
    }
    virtual void didLoadFinished()
    {
        m_node->setNeedsPainting();
        if (m_node->isHTMLHtmlElement() || m_node->isHTMLBodyElement()) {
            if (m_node->document()->rootElement()) {
                m_node->document()->rootElement()->setNeedsPainting();
            } else {
                m_node->document()->setNeedsPainting();
            }
        }

        // If there are any pseudo-elements derived from |m_node|, mark them
        // as needing painting.
        // This is because |m_node| from which the pseudo-element is
        // derived(not the pseudo-element itself) is registered as a consumer of
        // resource client.
        if (m_node->isElement() && m_node->asElement()->hasRareMembers()) {
            Element* element = m_node->asElement();
            if (element->rareMembers()->m_pseudoElementMap) {
                PseudoElementMap* pseudoElementMap =
                    element->rareMembers()->m_pseudoElementMap;
                for (int i = PseudoElementType::PseudoElementGeneralTypeStart;
                     i <= PseudoElementType::PseudoElementGeneralTypeEnd; i++) {
                    PseudoElementType type = static_cast<PseudoElementType>(i);
                    PseudoElement* pseudoElement =
                        pseudoElementMap->pseudoElement(type);
                    if (pseudoElement) {
                        pseudoElement->setNeedsPainting();
                    }
                }
            }
        }
    }

    Node* m_node;
};

void ComputedStyle::resolveFontSize(ComputedStyle* parent, Element* element)
{
    Length size = m_inheritedStyles.m_fontSize;
    if (size.isFixed()) {
        return;
    }
    // A percentage and em refer to the parent's size, and rem to the root
    // element's (css-fonts-4 font-size, css-values-4).
    Length parentSize = parent->fontSize();
    Length rootSize = Length(Length::Fixed,
                             element->document()->webView()->defaultFontSize());
    HTMLHtmlElement* root = element->document()->rootElement();
    if (root && root->style()) {
        rootSize = root->style()->fontSize();
    }
    Window* w = element->window();
    if (size.isPercent()) {
        size = Length(Length::Fixed, size.percentValue(parentSize.fixed()));
    } else if (size.isCalc()) {
        // Resolved whole, percentages included: the element has no style of
        // its own for a font-relative term to be evaluated against later.
        size = size.calcData()->computedLength(
            parentSize, rootSize, Optional<Font*>(), w->innerWidth(),
            w->innerHeight(), this, true, parentSize.fixed());
    } else {
        size.changeToFixedIfNeeded(parentSize, rootSize, Optional<Font*>(),
                                   w->innerWidth(), w->innerHeight(), this);
    }
    if (size.isFixed()) {
        m_inheritedStyles.m_fontSize =
            Length(Length::Fixed, std::max(0.f, size.fixed()));
    }
}

float ComputedStyle::usedSpacing(const Length& spacing, Node* consumer)
{
    if (spacing.isFixed()) {
        return spacing.fixed();
    }
    // css-text-4 #letter-spacing-property, #word-spacing-property:
    // percentages refer to the font size of the element they apply to, so
    // they are inherited as percentages and resolved by each user.
    return spacing.specifiedValue(LayoutUnit(fixedFontSize()), consumer);
}

void ComputedStyle::loadFont(Node* consumer, bool respectLetterSpacing)
{
    // font-size does not allow negative values (css-fonts-4): a calc()
    // that computes below zero is clamped to 0 when the size resolves.
    m_inheritedStyles.m_fontSize = Length(
        Length::Fixed,
        std::max(0.f,
                 m_inheritedStyles.m_fontSize.specifiedFontValue(consumer)));
    float fixedFontSize = this->fixedFontSize();

    char style = m_inheritedStyles.m_fontStyle;
    char fontWeight;

    switch (m_inheritedStyles.m_fontWeight) {
    case OneHundredFontWeightValue:
        fontWeight = 1;
        break;
    case TwoHundredsFontWeightValue:
        fontWeight = 2;
        break;
    case ThreeHundredsFontWeightValue:
        fontWeight = 3;
        break;
    case NormalFontWeightValue:
        fontWeight = 4;
        break;
    case FiveHundredsFontWeightValue:
        fontWeight = 5;
        break;
    case SixHundredsFontWeightValue:
        fontWeight = 6;
        break;
    case BoldFontWeightValue:
        fontWeight = 7;
        break;
    case EightHundredsFontWeightValue:
        fontWeight = 8;
        break;
    case NineHundredsFontWeightValue:
        fontWeight = 9;
        break;
    default:
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }

    FontSelector* fs = consumer->document()->fontSelector();
    Font* parentNodeFont = nullptr;
    if (consumer->parentNode() && consumer->parentNode()->style() &&
        consumer->parentNode()->style()->font()) {
        parentNodeFont = consumer->parentNode()->style()->font();
    }
    bool canUseParentFont = false;
    if (parentNodeFont) {
        ComputedStyle* parentStyle = consumer->parentNode()->style();
        if (parentStyle->fixedFontSize() == fixedFontSize &&
            parentStyle->fontStyle() == fontStyle() &&
            parentStyle->fontWeight() == this->fontWeight() &&
            parentStyle->letterSpacing() == letterSpacing()) {
            if (parentStyle->fontFamily()[0].m_length ==
                fontFamily()[0].m_length) {
                size_t len = fontFamily()[0].m_length;
                canUseParentFont = true;
                for (size_t i = 0; i < len; i++) {
                    auto a = parentStyle->fontFamily()[i + 1].m_familyName;
                    auto b = fontFamily()[i + 1].m_familyName;
                    if (a != b) {
                        canUseParentFont = false;
                        break;
                    }
                }
            }
        }
    }

    // A percentage needs only the font size resolved above, so it is
    // usable before the other relative units are computed.
    float fixedLetterSpacing = 0;
    if (respectLetterSpacing || letterSpacing().isFixed() ||
        letterSpacing().isPercent()) {
        fixedLetterSpacing = usedSpacing(letterSpacing(), consumer);
    }

#ifdef STARFISH_ENABLE_TEST
    WebView* wv = consumer->webView();
    if (getenv("PIXEL_TEST") && strlen(getenv("PIXEL_TEST"))) {
        String* str = String::fromUTF8("StarfishAhem");
        m_font = fs->loadFont(&str, 1, fixedFontSize, style, fontWeight,
                              fixedLetterSpacing);
    } else {
        bool regressionEnable =
            wv->startUpFlag() & StarfishStartUpFlag::enableRegressionTest;

        if (regressionEnable) {
            String** familyNameArray =
                (String**)(&m_inheritedStyles.m_fontFamilyDatas[1]);
            size_t familyNameArraySize =
                m_inheritedStyles.m_fontFamilyDatas[0].m_length;

            for (size_t i = 0; i < familyNameArraySize; i++) {
                if (familyNameArray[i]->contains("ahem", false) ||
                    familyNameArray[i]->contains("CanvasTest", false)) {
                    regressionEnable = false;
                }
            }
        }

        if (regressionEnable) {
            String* str = String::fromUTF8("SamsungOne");
            m_font = fs->loadFont(&str, 1, fixedFontSize, style, fontWeight,
                                  fixedLetterSpacing);
        } else {
            if (canUseParentFont) {
                m_font = parentNodeFont;
            } else {
                m_font = fs->loadFont(
                    (String**)&m_inheritedStyles.m_fontFamilyDatas[1],
                    m_inheritedStyles.m_fontFamilyDatas[0].m_length,
                    fixedFontSize, style, fontWeight, fixedLetterSpacing);
            }
        }
    }
#else
    if (canUseParentFont) {
        m_font = parentNodeFont;
    } else {
        m_font =
            fs->loadFont((String**)&m_inheritedStyles.m_fontFamilyDatas[1],
                         m_inheritedStyles.m_fontFamilyDatas[0].m_length,
                         fixedFontSize, style, fontWeight, fixedLetterSpacing);
    }
#endif
}

void ComputedStyle::loadBackgroundImage(
    Node* consumer,
    ComputedStyle* prevComputedStyleValueForReferenceLoadedResources)
{
    size_t bgIndex = 0;
    while (bgIndex < backgroundLayerSize()) {
        ImageValue* bImg = backgroundImage(bgIndex);

        if (bImg && bImg->type().isURL()) {
            ResourceURL* u = new ResourceURL(
                bImg->urlValue(), consumer->document()->baseURL()->baseURI());

            if (prevComputedStyleValueForReferenceLoadedResources &&
                prevComputedStyleValueForReferenceLoadedResources
                    ->background() &&
                prevComputedStyleValueForReferenceLoadedResources->background()
                    ->imageResource(bgIndex) &&
                *(prevComputedStyleValueForReferenceLoadedResources
                      ->background()
                      ->imageResource(bgIndex)
                      ->url()) == *u &&
                prevComputedStyleValueForReferenceLoadedResources->background()
                        ->imageResource(bgIndex)
                        ->devicePixelRatioAtFetch() ==
                    consumer->webView()->screenInfo().devicePixelRatio) {
                consumer->document()
                    ->resourceLoader()
                    .notifyImageResourceActiveState(
                        prevComputedStyleValueForReferenceLoadedResources
                            ->background()
                            ->imageResource(bgIndex));
                setBackgroundImageResource(
                    prevComputedStyleValueForReferenceLoadedResources
                        ->background()
                        ->imageResource(bgIndex),
                    bgIndex);
            } else {
                ImageResource* res =
                    consumer->document()->resourceLoader().fetchImage(u);
                setBackgroundImageResource(res, bgIndex);
                res->markThisResourceIsDoesNotAffectWindowOnLoad();
                res->addResourceClient(
                    new BackgroundImageResourceClient(res, consumer));

                RequestData* reqData = new RequestData();
                reqData->m_url = u;
                reqData->m_referrer =
                    new ReferrerURL(consumer->document()->documentURI());
                reqData->m_destination = RequestDestination::Image;
#ifdef STARFISH_ENABLE_TEST
                WebView* wv = consumer->webView();
                bool enableRegressionTest =
                    wv->startUpFlag() &
                    StarfishStartUpFlag::enableRegressionTest;
                reqData->m_syncLevel =
                    ((getenv("PIXEL_TEST") && strlen(getenv("PIXEL_TEST"))) ||
                     enableRegressionTest)
                        ? RequestSyncLevel::AlwaysSync
                        : RequestSyncLevel::SyncIfAlreadyLoaded;
#else
                reqData->m_syncLevel = RequestSyncLevel::SyncIfAlreadyLoaded;
#endif
                res->request(reqData, true);
            }
        } else if (bImg && bImg->type().isGradient()) {
            // Do nothing at this time
        }
        bgIndex++;
    }
}

void ComputedStyle::loadBorderImage(
    Node* consumer,
    ComputedStyle* prevComputedStyleValueForReferenceLoadedResources)
{
    BorderData border = this->border();
    if (!border.image().url()->equals(String::emptyString)) {
        ResourceURL* u = new ResourceURL(
            border.image().url(), consumer->document()->baseURL()->baseURI());

        bool loaded = false;

        if (prevComputedStyleValueForReferenceLoadedResources) {
            BorderData prevBorder =
                prevComputedStyleValueForReferenceLoadedResources->border();
            if (prevBorder.hasBorderImageData()) {
                ImageResource* res = prevBorder.image().imageResource();
                if (*res->url() == *u &&
                    res->devicePixelRatioAtFetch() ==
                        consumer->webView()->screenInfo().devicePixelRatio) {
                    consumer->document()
                        ->resourceLoader()
                        .notifyImageResourceActiveState(res);
                    setBorderImageResource(res);
                    loaded = true;
                }
            }
        }

        if (!loaded) {
            ImageResource* res =
                consumer->document()->resourceLoader().fetchImage(u);
            res->markThisResourceIsDoesNotAffectWindowOnLoad();
            res->addResourceClient(
                new BackgroundImageResourceClient(res, consumer));

            RequestData* reqData = new RequestData();
            reqData->m_url = u;
            reqData->m_referrer =
                new ReferrerURL(consumer->document()->documentURI());
            reqData->m_destination = RequestDestination::Image;
#ifdef STARFISH_ENABLE_TEST
            WebView* wv = consumer->webView();
            bool enableRegressionTest =
                wv->startUpFlag() & StarfishStartUpFlag::enableRegressionTest;

            reqData->m_syncLevel =
                ((getenv("PIXEL_TEST") && strlen(getenv("PIXEL_TEST"))) ||
                 enableRegressionTest)
                    ? RequestSyncLevel::AlwaysSync
                    : RequestSyncLevel::SyncIfAlreadyLoaded;
#else
            reqData->m_syncLevel = RequestSyncLevel::SyncIfAlreadyLoaded;
#endif
            res->request(reqData, true);
            setBorderImageResource(res);
        }
    }
}

void ComputedStyle::loadListStyleImage(
    Node* consumer,
    ComputedStyle* prevComputedStyleValueForReferenceLoadedResources)
{
    const ListStyleData& listStyle = listStyleData();
    if (listStyle.image()->length() > 0) {
        ResourceURL* u = new ResourceURL(
            listStyle.image(), consumer->document()->baseURL()->baseURI());
        bool loaded = false;
        if (prevComputedStyleValueForReferenceLoadedResources) {
            const ListStyleData& prevListStyle =
                prevComputedStyleValueForReferenceLoadedResources
                    ->listStyleData();
            ImageResource* prevRes = prevListStyle.imageResource();
            if (prevRes && *prevRes->url() == *u &&
                prevRes->devicePixelRatioAtFetch() ==
                    consumer->webView()->screenInfo().devicePixelRatio) {
                consumer->document()
                    ->resourceLoader()
                    .notifyImageResourceActiveState(prevRes);
                setListStyleImage(prevRes);
                loaded = true;
            }
        }
        if (!loaded) {
            ImageResource* res =
                consumer->document()->resourceLoader().fetchImage(u);
            res->markThisResourceIsDoesNotAffectWindowOnLoad();
            res->addResourceClient(
                new BackgroundImageResourceClient(res, consumer));

            RequestData* reqData = new RequestData();
            reqData->m_url = u;
            reqData->m_referrer =
                new ReferrerURL(consumer->document()->documentURI());
            reqData->m_destination = RequestDestination::Image;
#ifdef STARFISH_ENABLE_TEST
            WebView* wv = consumer->webView();
            bool enableRegressionTest =
                wv->startUpFlag() & StarfishStartUpFlag::enableRegressionTest;
            reqData->m_syncLevel =
                ((getenv("PIXEL_TEST") && strlen(getenv("PIXEL_TEST"))) ||
                 enableRegressionTest)
                    ? RequestSyncLevel::AlwaysSync
                    : RequestSyncLevel::SyncIfAlreadyLoaded;
#else
            reqData->m_syncLevel = RequestSyncLevel::SyncIfAlreadyLoaded;
#endif
            res->request(reqData, true);
            setListStyleImage(res);
        }
    }
}

void ComputedStyle::loadMaskImage(
    Node* consumer,
    ComputedStyle* prevComputedStyleValueForReferenceLoadedResources)
{
    for (uint32_t i = 0; i < maskLayerSize(); i++) {
        ImageValue* imageValue = maskImage(i);
        // A fragment-only URL names a <mask> in this document: no resource to
        // load. https://drafts.csswg.org/css-values-4/#local-urls
        if (imageValue && imageValue->type().isURL() &&
            !imageValue->urlValue()->startsWith("#")) {
            ResourceURL* resourceURL =
                new ResourceURL(imageValue->urlValue(),
                                consumer->document()->baseURL()->baseURI());
            ImageResource* imageResource = nullptr;
            if (prevComputedStyleValueForReferenceLoadedResources &&
                prevComputedStyleValueForReferenceLoadedResources->mask() &&
                prevComputedStyleValueForReferenceLoadedResources->mask()
                    ->imageResource(i) &&
                *(prevComputedStyleValueForReferenceLoadedResources->mask()
                      ->imageResource(i)
                      ->url()) == *resourceURL &&
                prevComputedStyleValueForReferenceLoadedResources->mask()
                        ->imageResource(i)
                        ->devicePixelRatioAtFetch() ==
                    consumer->webView()->screenInfo().devicePixelRatio) {
                imageResource =
                    prevComputedStyleValueForReferenceLoadedResources->mask()
                        ->imageResource(i);
                consumer->document()
                    ->resourceLoader()
                    .notifyImageResourceActiveState(imageResource);
                setMaskImageResource(imageResource, i);
            } else {
                imageResource =
                    consumer->document()->resourceLoader().fetchImage(
                        resourceURL);
                setMaskImageResource(imageResource, i);
                imageResource->markThisResourceIsDoesNotAffectWindowOnLoad();
                // Use BackgroundImageResourceClient instead of dedicated
                // resource client. That's enough for now, but consider
                // introducing a dedicated resource client if needed later.
                imageResource->addResourceClient(
                    new BackgroundImageResourceClient(imageResource, consumer));

                RequestData* requestData = new RequestData();
                requestData->m_url = resourceURL;
                requestData->m_referrer =
                    new ReferrerURL(consumer->document()->documentURI());
                requestData->m_destination = RequestDestination::Image;
                requestData->m_syncLevel =
                    RequestSyncLevel::SyncIfAlreadyLoaded;

                imageResource->request(requestData, true);
            }
        }
    }
}

void ComputedStyle::loadResources(
    Node* consumer,
    ComputedStyle* prevComputedStyleValueForReferenceLoadedResources)
{
    loadBackgroundImage(consumer,
                        prevComputedStyleValueForReferenceLoadedResources);
    loadBorderImage(consumer,
                    prevComputedStyleValueForReferenceLoadedResources);
    loadListStyleImage(consumer,
                       prevComputedStyleValueForReferenceLoadedResources);
    loadMaskImage(consumer, prevComputedStyleValueForReferenceLoadedResources);
    loadFont(consumer);
}

// css-display-3 Appendix B: on elements whose rendering is not defined by
// CSS's box model (replaced elements and form controls), `display: contents`
// behaves as `display: none`.
//
// Deliberately narrower than the appendix: `wbr`, `meter`, `progress`, `embed`
// and `frame(set)` have no element class here and render nothing anyway, so
// they fall through to ordinary unboxing; and every `<svg>` is treated as the
// outermost one (B.2 wants inner `svg`/`g`/`use`/`tspan` hoisted and the
// remaining SVG elements hidden, which the SVG frame builder does not model).
static bool unboxesAsNone(Node* current)
{
    if (current->isHTMLImageElement() || current->isHTMLIFrameElement() ||
        current->isHTMLBRElement() || current->isHTMLObjectElement() ||
        current->isHTMLInputElement() || current->isHTMLTextAreaElement() ||
        current->isHTMLSelectElement() || current->isSVGSVGElement()) {
        return true;
    }
#ifdef STARFISH_ENABLE_MULTIMEDIA
    if (current->isHTMLMediaElement()) {
        return true;
    }
#endif
#ifdef STARFISH_ENABLE_CANVAS
    if (current->isHTMLCanvasElement()) {
        return true;
    }
#endif
    return false;
}

static bool isInTopLayer(Node* current)
{
    if (current->isHTMLDialogElement() &&
        current->asHTMLDialogElement()->isInShowModal()) {
        return true;
    }
    return current->document()->fullscreenElement() == current;
}

void ComputedStyle::blockify(Node* current, bool force)
{
    if (m_display == DisplayValue::ContentsDisplayValue && current) {
        // css-display-3 #transformations: the root element's `contents`
        // computes to `block`, and so does a top layer element's (a modal
        // dialog, the fullscreen element -- css-position-4 #top-layer).
        // Elsewhere blockification leaves `contents` alone -- a boxless
        // element has nothing for float/position to act on. Its children
        // become the flex/grid items in its place; they are wrapped at the
        // frame level (FrameTreeBuilder) but their computed display is not
        // blockified here, unlike direct items.
        if (current->isHTMLHtmlElement() || isInTopLayer(current)) {
            m_display = DisplayValue::BlockDisplayValue;
        } else if (unboxesAsNone(current)) {
            m_display = DisplayValue::NoneDisplayValue;
        }
        return;
    }

    // 9.7 Relationships between 'display', 'position', and 'float'
    if (m_originalDisplay != DisplayValue::NoneDisplayValue) {
        bool isAbsolutePositioned =
            position() == PositionValue::AbsolutePositionValue ||
            position() == PositionValue::FixedPositionValue;

        if (isAbsolutePositioned) {
            m_float = FloatValue::NoneFloatValue;
        }

        // The root element is blockified, not its pseudo-elements, whose
        // styles are arranged against it.
        bool isRootElement = current && current->isHTMLHtmlElement() &&
                             m_pseudoId == PseudoElementType::PseudoElementNone;
        if (force || isAbsolutePositioned ||
            m_float != FloatValue::NoneFloatValue || isRootElement) {
            switch (m_display) {
            case DisplayValue::InlineTableDisplayValue:
                m_display = DisplayValue::TableDisplayValue;
                break;
            case DisplayValue::InlineBoxDisplayValue:
                m_display = DisplayValue::BoxDisplayValue;
                break;
            case DisplayValue::InlineFlexDisplayValue:
                m_display = DisplayValue::FlexDisplayValue;
                break;
            case DisplayValue::InlineGridDisplayValue:
                m_display = DisplayValue::GridDisplayValue;
                break;
            case DisplayValue::InlineListItemDisplayValue:
            case DisplayValue::InlineDisplayValue:
            case DisplayValue::TableRowGroupDisplayValue:
            case DisplayValue::TableColumnDisplayValue:
            case DisplayValue::TableColumnGroupDisplayValue:
            case DisplayValue::TableHeaderGroupDisplayValue:
            case DisplayValue::TableFooterGroupDisplayValue:
            case DisplayValue::TableRowDisplayValue:
            case DisplayValue::TableCellDisplayValue:
            case DisplayValue::TableCaptionDisplayValue:
            case DisplayValue::InlineBlockDisplayValue:
                m_display = DisplayValue::BlockDisplayValue;
                break;
            default:
                break;
            }
        }

        if (current &&
            (current->isHTMLInputElement() || current->isHTMLButtonElement())) {
            switch (m_display) {
            case DisplayValue::InlineDisplayValue:
            case DisplayValue::InlineTableDisplayValue:
            case DisplayValue::InlineListItemDisplayValue:
            case DisplayValue::TableRowGroupDisplayValue:
            case DisplayValue::TableColumnDisplayValue:
            case DisplayValue::TableColumnGroupDisplayValue:
            case DisplayValue::TableHeaderGroupDisplayValue:
            case DisplayValue::TableFooterGroupDisplayValue:
            case DisplayValue::TableRowDisplayValue:
            case DisplayValue::TableCellDisplayValue:
            case DisplayValue::TableCaptionDisplayValue:
                m_display = DisplayValue::InlineBlockDisplayValue;
                break;
            default:
                break;
            }
        }
    }
}

bool ComputedStyle::usedColorSchemeIsDark()
{
    if (!m_inheritedStyles.m_rareData ||
        !m_inheritedStyles.m_rareData->m_colorSchemeDark) {
        return false;
    }
    if (!m_inheritedStyles.m_rareData->m_colorSchemeLight) {
        return true;
    }
    return MediaQueryEvaluator::prefersColorSchemeOverride() == 2;
}

void ComputedStyle::resolvePendingColors(ComputedStyle* parentStyle)
{
    if (!m_hasPendingColors) {
        return;
    }
    PendingColorList* list = m_rareComputedStyleData.pendingColors().value();
    bool dark = usedColorSchemeIsDark();

    // `color` first: currentcolor inside it means the inherited color
    // (css-color-4 #currentcolor-color), and every other property's
    // currentcolor is the color that results.
    Optional<ExtendedColor*> parentExtended = parentStyle->extendedColor();
    ExtendedColor parentColor =
        parentExtended ? *parentExtended.value()
                       : ExtendedColor::fromSrgb8(parentStyle->color());
    for (size_t i = 0; i < list->size(); i++) {
        if ((*list)[i].m_key == CSSStyleValuePair::KeyKind::Color) {
            ExtendedColor computed =
                (*list)[i].m_color->resolveExtended(parentColor, dark);
            setColor(computed.toSrgb8());
            if (!computed.m_legacy) {
                setExtendedColor(new ExtendedColor(computed));
            }
        }
    }
    Optional<ExtendedColor*> ownExtended = extendedColor();
    ExtendedColor currentColor =
        ownExtended ? *ownExtended.value() : ExtendedColor::fromSrgb8(color());
    size_t kept = 0;
    for (size_t i = 0; i < list->size(); i++) {
        PendingColor& pending = (*list)[i];
        CSSStyleValuePair::KeyKind key = pending.m_key;
        ExtendedColor computed =
            pending.m_color->resolveExtended(currentColor, dark);
        Unit::Color c = computed.toSrgb8();
        switch (key) {
        case CSSStyleValuePair::KeyKind::Color:
            break;
        case CSSStyleValuePair::KeyKind::BackgroundColor:
            setBackgroundColor(c);
            break;
        case CSSStyleValuePair::KeyKind::BorderTopColor:
            setBorderTopColor(c);
            break;
        case CSSStyleValuePair::KeyKind::BorderRightColor:
            setBorderRightColor(c);
            break;
        case CSSStyleValuePair::KeyKind::BorderBottomColor:
            setBorderBottomColor(c);
            break;
        case CSSStyleValuePair::KeyKind::BorderLeftColor:
            setBorderLeftColor(c);
            break;
        case CSSStyleValuePair::KeyKind::BorderBlockStartColor:
            setBorderBlockStartColor(c);
            break;
        case CSSStyleValuePair::KeyKind::BorderBlockEndColor:
            setBorderBlockEndColor(c);
            break;
        case CSSStyleValuePair::KeyKind::BorderInlineStartColor:
            setBorderInlineStartColor(c);
            break;
        case CSSStyleValuePair::KeyKind::BorderInlineEndColor:
            setBorderInlineEndColor(c);
            break;
        case CSSStyleValuePair::KeyKind::OutlineColor:
            setOutlineColor(c);
            break;
        case CSSStyleValuePair::KeyKind::ColumnRuleColor:
            setColumnRuleColor(c);
            break;
        case CSSStyleValuePair::KeyKind::TextDecorationColor:
            setTextDecorationColor(c);
            break;
        case CSSStyleValuePair::KeyKind::CaretColor:
            setCaretColor(c);
            break;
        case CSSStyleValuePair::KeyKind::Fill:
            setFill(new StylePaintData(c));
            break;
        case CSSStyleValuePair::KeyKind::Stroke:
            setStroke(new StylePaintData(c));
            break;
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }

        // Keep what is still needed after resolution: the part a child
        // inheriting background-color must resolve against its own color
        // (light-dark() is decided here, only currentcolor stays unresolved,
        // css-color-4 #currentcolor-color), and a non-legacy computed value
        // for serialization (`color` keeps its own in the inherited data).
        UnresolvedColor* inheritable = nullptr;
        if (key == CSSStyleValuePair::KeyKind::BackgroundColor) {
            UnresolvedColor* folded = pending.m_color->foldLightDark(dark);
            if (!folded->isConstant()) {
                inheritable = folded;
            }
        }
        bool keepComputed =
            !computed.m_legacy && key != CSSStyleValuePair::KeyKind::Color;
        if (!inheritable && !keepComputed) {
            continue;
        }
        PendingColor& slot = (*list)[kept++];
        slot.m_key = key;
        slot.m_color = inheritable;
        slot.m_computed = keepComputed ? new ExtendedColor(computed) : nullptr;
    }
    if (kept) {
        list->resize(kept);
    } else {
        m_rareComputedStyleData.clearPendingColors();
        m_hasPendingColors = false;
    }
}

// HTML 15.5.6: a text field's size attribute gives the inline size of its
// intrinsic size, the size of its content box, which box-sizing does not
// change. Starfish carries that size as a `width` presentational hint, so
// under border-box the hinted width is widened by the horizontal padding and
// borders to keep the content box at the intrinsic size. Percentage or calc()
// padding resolves only against the containing block at layout time; a field
// with one keeps the hint as its border-box width.
void ComputedStyle::includePaddingAndBorderInFormControlWidth()
{
    if (m_boxSizing != BoxSizingValue::BorderBoxBoxSizingValue) {
        return;
    }
    Length* width = m_rareComputedStyleData.ensureWidth();
    if (!width->isFixed()) {
        return;
    }

    float extra = 0;
    if (LengthData* padding = m_rareComputedStyleData.padding()) {
        if (!padding->left().isFixed() || !padding->right().isFixed()) {
            return;
        }
        extra += padding->left().fixed() + padding->right().fixed();
    }
    if (BorderData* border = m_rareComputedStyleData.border()) {
        if (border->hasBorderStyle()) {
            Length left = border->left().width();
            Length right = border->right().width();
            if (!left.isFixed() || !right.isFixed()) {
                return;
            }
            extra += left.fixed() + right.fixed();
        }
    }
    *width = Length(Length::Fixed, width->fixed() + extra);
}

void ComputedStyle::arrangeStyleValues(ComputedStyle* parentStyle,
                                       Node* current)
{
    resolvePendingColors(parentStyle);

    m_originalDisplay = m_display;
    blockify(current, false);

    // https://www.w3.org/TR/css-overflow-3/#overflow-properties
    // visible computes to auto when the other axis scrolls (is neither
    // visible nor clip); visible paired with clip stays as it is.
    if (m_overflowX == OverflowValue::VisibleOverflow &&
        m_overflowY >= OverflowValue::HiddenOverflow) {
        m_overflowX = OverflowValue::AutoOverflow;
    } else if (m_overflowY == OverflowValue::VisibleOverflow &&
               m_overflowX >= OverflowValue::HiddenOverflow) {
        m_overflowY = OverflowValue::AutoOverflow;
    }

    if (fill() != InheritedStylesRareData().m_fill) {
        auto s = fill();
        s->updateCurrentColorToFixedColorIfNeeds(color());
        setFill(s);
    }

    if (stroke() != InheritedStylesRareData().m_stroke) {
        auto s = stroke();
        s->updateCurrentColorToFixedColorIfNeeds(color());
        setStroke(s);
    }

    // css-color-4 #currentcolor-color: the element's color, as for fill
    if (Optional<StylePaintData*> stop = m_rareComputedStyleData.stopColor()) {
        stop->updateCurrentColorToFixedColorIfNeeds(color());
    }

    StyleBackgroundData* background = this->background();
    if (background) {
    }

    // `auto` for align-self/justify-self resolves against the *box* parent:
    // a `display: contents` parent generates no box, so its children are
    // items of the nearest boxed ancestor and take that one's *-items
    // (css-align-3 #align-self-property, css-display-3 #unbox).
    ComputedStyle* itemsParentStyle = parentStyle;
    m_parentIsBoxless =
        parentStyle->display() == DisplayValue::ContentsDisplayValue;
    if (m_parentIsBoxless) {
        Node* boxParent = current->renderingBoxParentNode();
        if (boxParent && boxParent->style()) {
            itemsParentStyle = boxParent->style();
        }
    }

    if (!m_alignSelfSpecifiedByUser) {
        // https://www.w3.org/TR/css-flexbox-1/#propdef-align-self
        // initial value of  'align-self' is 'auto', 'auto' is computed to
        // parent's 'align-items' value; otherwise 'stretch'
        m_alignSelf = itemsParentStyle->m_alignItems;
    }

    if (!m_justifySelfSpecifiedByUser) {
        // https://www.w3.org/TR/css-align-3/#propdef-justify-self
        // initial value of 'justify-self' is 'auto', which computes to the
        // parent's 'justify-items' value
        m_justifySelf = itemsParentStyle->m_justifyItems;
    }

    Length curFontSize = fontSize();
    Length rootFontSize = Length(
        Length::Fixed, current->document()->webView()->defaultFontSize());
    HTMLHtmlElement* root = current->document()->rootElement();
    if (root && root->style()) {
        rootFontSize = root->style()->fontSize();
    }

    // Apply direction aware propreties.
    applyFlowRelativeBlockProperties();
    applyFlowRelativeInlineProperties();

    changeFontPercentToFixedIfNeeded(curFontSize, rootFontSize, font(),
                                     current);

    if (m_widthIsFormControlIntrinsicSize) {
        m_widthIsFormControlIntrinsicSize = false;
        includePaddingAndBorderInFormControlWidth();
    }

    // When <center><table>...</table></center>, table is placed in the middle
    // of the parent block, but the content of the table is not affected by
    // <center>. To do so, Blink seems resets the text-align.
    if (m_inheritedStyles.m_textAlign ==
        TextAlignValue::WebKitCenterTextAlignValue) {
        switch (display()) {
        case DisplayValue::TableRowGroupDisplayValue:
        case DisplayValue::TableHeaderGroupDisplayValue:
        case DisplayValue::TableFooterGroupDisplayValue:
        case DisplayValue::TableRowDisplayValue:
        case DisplayValue::TableColumnGroupDisplayValue:
        case DisplayValue::TableColumnDisplayValue:
        case DisplayValue::TableCellDisplayValue:
            setTextAlign(TextAlignValue::StartTextAlignValue);
            break;
        default:
            break;
        }
    }

    // HTML §15.3.8: th (-internal-center) is centered only when its parent's
    // computed text-align is the initial value; otherwise it inherits. The
    // parent is the one resolved with it, stored or not (display:none).
    if (m_inheritedStyles.m_textAlign ==
            TextAlignValue::InternalCenterTextAlignValue &&
        parentStyle->orignalTextAlign() !=
            TextAlignValue::StartTextAlignValue) {
        setTextAlign(parentStyle->orignalTextAlign());
    }
}

void ComputedStyle::changeFontPercentToFixedIfNeeded(Length curFontSize,
                                                     Length rootFontSize,
                                                     Font* font, Node* current)
{
    Window* w = current->window();
    LayoutSize windowSize(w->innerWidth(), w->innerHeight());

    // css-values-4: on properties that take no negative value, a calc()
    // that resolves negative clamps at computed-value time.
    auto clampNonNegativeLength = [](Length& length) {
        if ((length.isFixed() && length.fixed() < 0) ||
            (length.isPercent() && length.percent() < 0)) {
            length =
                Length(length.isFixed() ? Length::Fixed : Length::Percent, 0);
        }
    };

    // A percentage is already computed and loadFont resolves it, so a
    // style that only inherits one keeps sharing its parent's data.
    if (!letterSpacing().isFixed() && !letterSpacing().isPercent()) {
        auto v = letterSpacing();
        if (v.isCalc()) {
            // Inherited, so a calc() that keeps a percentage carries its
            // lengths in px (css-cascade-4 #inheriting).
            v = v.calcData()->computedLength(curFontSize, rootFontSize, font,
                                             windowSize.width(),
                                             windowSize.height(), this, true);
        } else {
            v.changeToFixedIfNeeded(curFontSize, rootFontSize, font,
                                    windowSize.width(), windowSize.height(),
                                    this);
        }
        setLetterSpacing(v);
        // loadFont may trigger a web-font fetch. Skip it when font is absent
        // (non-rendered element path with loadResources=false) to honor the
        // "no fetch" contract of resolveStyleOfNonRenderedElement.
        if (font) {
            loadFont(current, true);
        }
    }

    // An inherited calc() resolves its font-relative and viewport lengths
    // against this element; descendants inherit the result.
    auto computeInheritedLength = [&](Length v,
                                      Optional<float> percentBasis = nullptr) {
        if (v.isCalc()) {
            return v.calcData()->computedLength(
                curFontSize, rootFontSize, font, windowSize.width(),
                windowSize.height(), this, true, percentBasis);
        }
        v.changeToFixedIfNeeded(curFontSize, rootFontSize, font,
                                windowSize.width(), windowSize.height(), this);
        return v;
    };

    // A percentage line-height computes to a length against the element's
    // own font size, which descendants inherit (CSS2 §10.8.1).
    // shortcut: like em lengths, it keeps the cascaded font size under a
    // font-size keyframe animation (applied after this), upgrade when animated
    // font sizes must reflow font-relative lengths.
    if (lineHeight().isPercent() && !hasNormalLineHeight()) {
        setLineHeight(Length(Length::Fixed,
                             curFontSize.fixed() * lineHeight().percent()));
    }

    if (!lineHeight().isComputed()) {
        // A line-height calc() percentage refers to the element's own font
        // size (css-inline-3 #line-height), so it computes to a length.
        Optional<float> ownFontSize;
        if (curFontSize.isFixed()) {
            ownFontSize = curFontSize.fixed();
        }
        auto v = computeInheritedLength(lineHeight(), ownFontSize);
        clampNonNegativeLength(v);
        setLineHeight(v);
    }

    if (!textIndent().isComputed()) {
        setTextIndent(computeInheritedLength(textIndent()));
    }

    // css-text-4 #word-spacing-property: lengths compute to absolute
    // lengths, so descendants do not re-resolve an inherited em or calc()
    // against their own font size; a percentage is kept.
    if (!wordSpacing().isComputed()) {
        setWordSpacing(computeInheritedLength(wordSpacing()));
    }

    if (!textIndent().isComputed()) {
        auto v = textIndent();
        v.changeToFixedIfNeeded(curFontSize, rootFontSize, font,
                                windowSize.width(), windowSize.height(), this);
        setTextIndent(v);
    }

    if (!horizontalBorderSpacing().isComputed()) {
        auto v = horizontalBorderSpacing();
        v.changeToFixedIfNeeded(curFontSize, rootFontSize, font,
                                windowSize.width(), windowSize.height(), this);
        setHorizontalBorderSpacing(v);
    }

    if (!verticalBorderSpacing().isComputed()) {
        auto v = verticalBorderSpacing();
        v.changeToFixedIfNeeded(curFontSize, rootFontSize, font,
                                windowSize.width(), windowSize.height(), this);
        setVerticalBorderSpacing(v);
    }

    if (!strokeWidth().isComputed()) {
        setStrokeWidth(computeInheritedLength(strokeWidth()));
    }

    if (hasRareComputeStyleData()) {
        Optional<Length> width = m_rareComputedStyleData.width();
        if (width.hasValue()) {
            m_rareComputedStyleData.ensureWidth()->changeToFixedIfNeeded(
                curFontSize, rootFontSize, font, windowSize.width(),
                windowSize.height(), this);
            // css-sizing-3: sizes take no negative value.
            clampNonNegativeLength(*m_rareComputedStyleData.ensureWidth());
        }

        Optional<Length> height = m_rareComputedStyleData.height();
        if (height.hasValue()) {
            m_rareComputedStyleData.ensureHeight()->changeToFixedIfNeeded(
                curFontSize, rootFontSize, font, windowSize.width(),
                windowSize.height(), this);
            clampNonNegativeLength(*m_rareComputedStyleData.ensureHeight());
        }

        Optional<Length> minWidth = m_rareComputedStyleData.minWidth();
        if (minWidth.hasValue()) {
            m_rareComputedStyleData.ensureMinWidth()->changeToFixedIfNeeded(
                curFontSize, rootFontSize, font, windowSize.width(),
                windowSize.height(), this);

            // css-sizing-3: min-width takes no negative value.
            clampNonNegativeLength(*m_rareComputedStyleData.ensureMinWidth());
        }
        Optional<Length> maxWidth = m_rareComputedStyleData.maxWidth();
        if (maxWidth.hasValue()) {
            m_rareComputedStyleData.ensureMaxWidth()->changeToFixedIfNeeded(
                curFontSize, rootFontSize, font, windowSize.width(),
                windowSize.height(), this);
            clampNonNegativeLength(*m_rareComputedStyleData.ensureMaxWidth());
        }

        Optional<Length> minHeight = m_rareComputedStyleData.minHeight();
        if (minHeight.hasValue()) {
            m_rareComputedStyleData.ensureMinHeight()->changeToFixedIfNeeded(
                curFontSize, rootFontSize, font, windowSize.width(),
                windowSize.height(), this);

            // Same non-negative clamp as min-width.
            clampNonNegativeLength(*m_rareComputedStyleData.ensureMinHeight());
        }

        Optional<Length> maxHeight = m_rareComputedStyleData.maxHeight();
        if (maxHeight.hasValue()) {
            m_rareComputedStyleData.ensureMaxHeight()->changeToFixedIfNeeded(
                curFontSize, rootFontSize, font, windowSize.width(),
                windowSize.height(), this);
            clampNonNegativeLength(*m_rareComputedStyleData.ensureMaxHeight());
        }

        Optional<Length> verticalAlignLength =
            m_rareComputedStyleData.verticalAlignLength();
        if (verticalAlignLength.hasValue()) {
            m_rareComputedStyleData.ensureVerticalAlignLength()
                ->changeToFixedIfNeeded(curFontSize, rootFontSize, font,
                                        windowSize.width(), windowSize.height(),
                                        this);
        }

        // A calc() line width is an absolute length at computed-value time,
        // clamped to the property's range and snapped like any border width.
        // https://drafts.csswg.org/css-backgrounds/#border-width
        auto computeCalcLineWidth = [&](BorderValue& value) {
            Length width = value.width();
            if (width.isCalc()) {
                width = Length(
                    Length::Fixed,
                    std::max(width.specifiedValue(LayoutUnit(), current), 0.f));
                width.roundBorderWidth();
                value.setWidth(width);
            }
        };

        OutlineData* outline = m_rareComputedStyleData.outline();
        if (outline) {
            outline->checkComputed(curFontSize, rootFontSize, font, windowSize,
                                   this);
            computeCalcLineWidth(outline->border());
            // outline-width is non-negative like border-width.
            Length outlineWidth = outline->border().width();
            clampNonNegativeLength(outlineWidth);
            outline->border().setWidth(outlineWidth);
        }
        // column-rule-width is a <line-width> like outline-width.
        OutlineData* columnRule = m_rareComputedStyleData.columnRule();
        if (columnRule) {
            columnRule->checkComputed(curFontSize, rootFontSize, font,
                                      windowSize, this);
            computeCalcLineWidth(columnRule->border());
            Length ruleWidth = columnRule->border().width();
            clampNonNegativeLength(ruleWidth);
            columnRule->border().setWidth(ruleWidth);
        }
        // column-width is an absolute, non-negative length.
        Optional<Length> columnWidth = m_rareComputedStyleData.columnWidth();
        if (columnWidth.hasValue() && !columnWidth.value().isAuto()) {
            Length* width = m_rareComputedStyleData.ensureColumnWidth();
            width->changeToFixedIfNeeded(curFontSize, rootFontSize, font,
                                         windowSize.width(),
                                         windowSize.height(), this);
            if (width->isCalc()) {
                *width = Length(Length::Fixed,
                                width->specifiedValue(LayoutUnit(), current));
            }
            clampNonNegativeLength(*width);
        }

        BorderRadiusData* borderRadius = m_rareComputedStyleData.borderRadius();
        if (borderRadius) {
            borderRadius->m_topLeftHorizontal.changeToFixedIfNeeded(
                curFontSize, rootFontSize, font, windowSize.width(),
                windowSize.height(), this);
            borderRadius->m_topLeftVertical.changeToFixedIfNeeded(
                curFontSize, rootFontSize, font, windowSize.width(),
                windowSize.height(), this);
            borderRadius->m_topRightHorizontal.changeToFixedIfNeeded(
                curFontSize, rootFontSize, font, windowSize.width(),
                windowSize.height(), this);
            borderRadius->m_topRightVertical.changeToFixedIfNeeded(
                curFontSize, rootFontSize, font, windowSize.width(),
                windowSize.height(), this);
            borderRadius->m_bottomRightHorizontal.changeToFixedIfNeeded(
                curFontSize, rootFontSize, font, windowSize.width(),
                windowSize.height(), this);
            borderRadius->m_bottomRightVertical.changeToFixedIfNeeded(
                curFontSize, rootFontSize, font, windowSize.width(),
                windowSize.height(), this);
            borderRadius->m_bottomLeftHorizontal.changeToFixedIfNeeded(
                curFontSize, rootFontSize, font, windowSize.width(),
                windowSize.height(), this);
            borderRadius->m_bottomLeftVertical.changeToFixedIfNeeded(
                curFontSize, rootFontSize, font, windowSize.width(),
                windowSize.height(), this);
        }

        StyleTransformDataGroup* transforms =
            m_rareComputedStyleData.transforms();
        if (transforms) {
            size_t sz = transforms->size();
            for (size_t i = 0; i < sz; i++) {
                StyleTransformData& std = transforms->at(i);
                if (std.type() !=
                    StyleTransformData::OperationType::Translate) {
                    continue;
                }
                std.changeToFixedIfNeeded(curFontSize, rootFontSize, font,
                                          windowSize, this);
            }
        }

        if (Optional<IndividualTranslate*> translate =
                m_rareComputedStyleData.translate()) {
            translate->changeToFixedIfNeeded(curFontSize, rootFontSize, font,
                                             windowSize, this);
        }

        StyleTransformOrigin* origin =
            m_rareComputedStyleData.transformOrigin();
        if (origin && origin->originValue()) {
            origin->originValue()->getXAxis().changeToFixedIfNeeded(
                curFontSize, rootFontSize, font, windowSize.width(),
                windowSize.height(), this);
            origin->originValue()->getYAxis().changeToFixedIfNeeded(
                curFontSize, rootFontSize, font, windowSize.width(),
                windowSize.height(), this);
            origin->originValue()->getZAxis().changeToFixedIfNeeded(
                curFontSize, rootFontSize, font, windowSize.width(),
                windowSize.height(), this);
        }

        StyleBackgroundData* background = m_rareComputedStyleData.background();
        if (background) {
            background->checkComputed(curFontSize, rootFontSize, font,
                                      windowSize, this);
        }

        BorderData* border = m_rareComputedStyleData.border();
        if (border) {
            BorderData* b = border;
            b->checkComputed(curFontSize, rootFontSize, font, windowSize, this);
            computeCalcLineWidth(b->top());
            computeCalcLineWidth(b->right());
            computeCalcLineWidth(b->bottom());
            computeCalcLineWidth(b->left());
            // css-backgrounds: border-width takes no negative value; the
            // calc() fold above can surface one as a fixed length.
            Length widths[] = { b->top().width(), b->right().width(),
                                b->bottom().width(), b->left().width() };
            clampNonNegativeLength(widths[0]);
            clampNonNegativeLength(widths[1]);
            clampNonNegativeLength(widths[2]);
            clampNonNegativeLength(widths[3]);
            b->top().setWidth(widths[0]);
            b->right().setWidth(widths[1]);
            b->bottom().setWidth(widths[2]);
            b->left().setWidth(widths[3]);
            if (!b->top().hasBorderColor()) {
                b->top().setColor(color());
            }
            if (!b->bottom().hasBorderColor()) {
                b->bottom().setColor(color());
            }
            if (!b->left().hasBorderColor()) {
                b->left().setColor(color());
            }
            if (!b->right().hasBorderColor()) {
                b->right().setColor(color());
            }
        }

        LengthData* padding = m_rareComputedStyleData.padding();
        if (padding) {
            padding->checkComputed(curFontSize, rootFontSize, font, windowSize,
                                   this);
            // css-box: padding takes no negative value; the calc() fold in
            // changeToFixedIfNeeded can surface one as a fixed length.
            Length sides[] = { padding->top(), padding->right(),
                               padding->bottom(), padding->left() };
            for (auto& side : sides) {
                clampNonNegativeLength(side);
            }
            padding->setTop(sides[0]);
            padding->setRight(sides[1]);
            padding->setBottom(sides[2]);
            padding->setLeft(sides[3]);
        }

        LengthData* margin = m_rareComputedStyleData.margin();
        if (margin) {
            margin->checkComputed(curFontSize, rootFontSize, font, windowSize,
                                  this);
        }

        LengthData* offset = m_rareComputedStyleData.offset();
        if (offset) {
            offset->checkComputed(curFontSize, rootFontSize, font, windowSize,
                                  this);
        }

        Optional<FilterFunctions*> filter = m_rareComputedStyleData.filter();
        if (filter) {
            filter->checkComputed(curFontSize, rootFontSize, font, windowSize,
                                  this);
        }

        PositionedMaskData* mask = m_rareComputedStyleData.positionedMask();
        if (mask) {
            for (uint32_t i = 0; i < maskLayerSize(); i++) {
                ImageValue* imageValue = maskImage(i);
                if (imageValue && imageValue->type().isGradient()) {
                    imageValue->gradientValue()->checkComputed(
                        curFontSize, rootFontSize, font, windowSize, this);
                }
            }
        }

#define TO_FIXED(name, name2)                                           \
    Optional<Length> name = m_rareComputedStyleData.name();             \
    if (name.hasValue()) {                                              \
        m_rareComputedStyleData.ensure##name2()->changeToFixedIfNeeded( \
            curFontSize, rootFontSize, font, windowSize.width(),        \
            windowSize.height(), this);                                 \
    }

        TO_FIXED(x, X);
        TO_FIXED(y, Y);
        TO_FIXED(cx, CX);
        TO_FIXED(cy, CY);
        TO_FIXED(rx, RX);
        TO_FIXED(ry, RY);
        TO_FIXED(rowGap, RowGap);
        TO_FIXED(overflowClipMargin, OverflowClipMargin);
        TO_FIXED(columnGap, ColumnGap);

#undef TO_FIXED
    }

    // Shadow offsets, blur and spread are absolute lengths at computed-value
    // time (CSS Backgrounds 3 #the-box-shadow); percentages are not allowed.
    auto computeShadowLength = [&](Length value) {
        if (!value.isComputed()) {
            value.changeToFixedIfNeeded(curFontSize, rootFontSize, font,
                                        windowSize.width(), windowSize.height(),
                                        this);
            if (value.isCalc()) {
                value = Length(Length::Fixed,
                               value.specifiedValue(LayoutUnit(), current));
            }
        }
        return value;
    };
    // Math functions are range-clamped at computed-value time; a literal
    // negative blur is rejected at parse time, so only resolved lengths
    // need clamping. Viewport lengths stay unresolved here.
    // https://www.w3.org/TR/css-values-4/#calc-range
    auto computeShadowRadius = [&](Length value) {
        value = computeShadowLength(value);
        if (value.isFixed() && value.fixed() < 0) {
            value = Length(Length::Fixed, 0);
        }
        return value;
    };

    if (textShadow()) {
        for (auto& shadow :
             m_inheritedStyles.m_rareData->m_textShadowDataList) {
            shadow.setOffsetX(computeShadowLength(shadow.offsetX()));
            shadow.setOffsetY(computeShadowLength(shadow.offsetY()));
            shadow.setRadius(computeShadowRadius(shadow.radius()));
        }
    }

    if (boxShadow()) {
        for (auto& shadow : (*m_rareComputedStyleData.boxShadow())) {
            shadow.setOffsetX(computeShadowLength(shadow.offsetX()));
            shadow.setOffsetY(computeShadowLength(shadow.offsetY()));
            shadow.setRadius(computeShadowRadius(shadow.radius()));
            shadow.setSpreadDistance(
                computeShadowLength(shadow.spreadDistance()));
        }
    }

    RectData* rect = m_rareComputedStyleData.clip();
    if (rect) {
        if (!rect->top().isComputed()) {
            rect->top().changeToFixedIfNeeded(curFontSize, rootFontSize, font,
                                              windowSize.width(),
                                              windowSize.height(), this);
        }

        if (!rect->right().isComputed()) {
            rect->right().changeToFixedIfNeeded(curFontSize, rootFontSize, font,
                                                windowSize.width(),
                                                windowSize.height(), this);
        }

        if (!rect->bottom().isComputed()) {
            rect->bottom().changeToFixedIfNeeded(curFontSize, rootFontSize,
                                                 font, windowSize.width(),
                                                 windowSize.height(), this);
        }

        if (!rect->left().isComputed()) {
            rect->left().changeToFixedIfNeeded(curFontSize, rootFontSize, font,
                                               windowSize.width(),
                                               windowSize.height(), this);
        }
    }

    if (auto shape = clipPathShape()) {
        shape->resolveFontRelativeLengths(curFontSize, rootFontSize, font,
                                          windowSize.width(),
                                          windowSize.height(), this);
    }

    GCVector<GridTrackSize*>* columns =
        m_rareComputedStyleData.gridTemplateColumns();
    if (columns) {
        for (auto* column : *columns) {
            column->checkComputed(curFontSize, rootFontSize, font, windowSize,
                                  this);
        }
    }

    GCVector<GridTrackSize*>* rows = m_rareComputedStyleData.gridTemplateRows();
    if (rows) {
        for (auto* row : *rows) {
            row->checkComputed(curFontSize, rootFontSize, font, windowSize,
                               this);
        }
    }

    for (auto* sizes : { m_rareComputedStyleData.gridAutoColumns(),
                         m_rareComputedStyleData.gridAutoRows() }) {
        if (sizes) {
            for (auto* size : *sizes) {
                size->checkComputed(curFontSize, rootFontSize, font, windowSize,
                                    this);
            }
        }
    }
}

void ComputedStyle::markSomeNonInheritMemberExplicitlyInherited(
    CSSStyleValuePair::KeyKind key)
{
    m_explicitlyInheritedKeys |= explicitlyInheritedKeyBit(key);
}

uint64_t ComputedStyle::explicitlyInheritedKeyBit(
    CSSStyleValuePair::KeyKind key)
{
    switch (key) {
    // Not reported in damagedKeys by compareStyle() below (compared as
    // part of another property, or not compared at all).
    case CSSStyleValuePair::KeyKind::All:
    case CSSStyleValuePair::KeyKind::AnimationDelay:
    case CSSStyleValuePair::KeyKind::AnimationDirection:
    case CSSStyleValuePair::KeyKind::AnimationDuration:
    case CSSStyleValuePair::KeyKind::AnimationFillMode:
    case CSSStyleValuePair::KeyKind::AnimationIterationCount:
    case CSSStyleValuePair::KeyKind::AnimationPlayState:
    case CSSStyleValuePair::KeyKind::AnimationTimingFunction:
    case CSSStyleValuePair::KeyKind::Content:
    case CSSStyleValuePair::KeyKind::CounterIncrement:
    case CSSStyleValuePair::KeyKind::CounterReset:
    case CSSStyleValuePair::KeyKind::D:
    case CSSStyleValuePair::KeyKind::MaskPositionX:
    case CSSStyleValuePair::KeyKind::MaskPositionY:
    case CSSStyleValuePair::KeyKind::MaskRepeatX:
    case CSSStyleValuePair::KeyKind::MaskRepeatY:
    case CSSStyleValuePair::KeyKind::MaskSize:
    case CSSStyleValuePair::KeyKind::MaskType:
    case CSSStyleValuePair::KeyKind::ObjectFit:
    case CSSStyleValuePair::KeyKind::ObjectPosition:
    case CSSStyleValuePair::KeyKind::R:
    case CSSStyleValuePair::KeyKind::TransitionDelay:
    case CSSStyleValuePair::KeyKind::TransitionDuration:
    case CSSStyleValuePair::KeyKind::TransitionProperty:
    case CSSStyleValuePair::KeyKind::TransitionTimingFunction:
    case CSSStyleValuePair::KeyKind::WillChange:
    case CSSStyleValuePair::KeyKind::X1:
    case CSSStyleValuePair::KeyKind::X2:
    case CSSStyleValuePair::KeyKind::Y1:
    case CSSStyleValuePair::KeyKind::Y2:
        return 1ull << 63;
    default:
        return 1ull << (static_cast<unsigned>(key) % 63);
    }
}

// Whether two shadow lists paint over the same area. Of their colors, only
// transparent matters: it paints nothing.
static bool shadowsCoverSameArea(ShadowDataList* a, ShadowDataList* b)
{
    size_t size = a ? a->size() : 0;
    if (size != (b ? b->size() : 0)) {
        return false;
    }
    for (size_t i = 0; i < size; i++) {
        const ShadowData& x = a->at(i);
        const ShadowData& y = b->at(i);
        if (x.offsetX() != y.offsetX() || x.offsetY() != y.offsetY() ||
            x.radius() != y.radius() ||
            x.spreadDistance() != y.spreadDistance() ||
            x.inset() != y.inset() ||
            (x.hasColor() && x.color().isTransparent()) !=
                (y.hasColor() && y.color().isTransparent())) {
            return false;
        }
    }
    return true;
}

// translate, rotate, and scale do the same damage as transform.
template <typename T>
static int compareIndividualTransform(Optional<T*> oldValue,
                                      Optional<T*> newValue, bool& isDamaged,
                                      bool isSVGDescendant)
{
    const bool hasBoth = oldValue && newValue;
    if (hasBoth ? *oldValue.value() == *newValue.value()
                : !oldValue && !newValue) {
        return ComputedStyleDamage::ComputedStyleDamageNone;
    }
    isDamaged = true;
    if (UNLIKELY(isSVGDescendant)) {
        return ComputedStyleDamage::ComputedStyleDamageSVGViewportContent |
               ComputedStyleDamage::ComputedStyleDamagePainting;
    }
    return hasBoth ? ComputedStyleDamage::
                         ComputedStyleDamageComputeStackingContextProperties
                   : ComputedStyleDamage::
                         ComputedStyleDamageEstablishesStackingContext;
}

ComputedStyleDamage compareStyle(ComputedStyle* oldStyle,
                                 ComputedStyle* newStyle, bool* damagedKeys,
                                 bool isSVGDescendant)
{
    STARFISH_ASSERT(oldStyle != nullptr);
    STARFISH_ASSERT(newStyle != nullptr);
    STARFISH_ASSERT(damagedKeys != nullptr);

    ComputedStyleDamage damage = ComputedStyleDamage::ComputedStyleDamageNone;
    if (newStyle->m_inheritedStyles.m_color !=
        oldStyle->m_inheritedStyles.m_color) {
        damagedKeys[CSSStyleValuePair::KeyKind::Color] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    if (newStyle->m_inheritedStyles.m_direction !=
        oldStyle->m_inheritedStyles.m_direction) {
        damagedKeys[CSSStyleValuePair::KeyKind::Direction] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageRebuildFrame | damage);
    }

    if (newStyle->m_inheritedStyles.m_whiteSpace !=
        oldStyle->m_inheritedStyles.m_whiteSpace) {
        if (newStyle->whiteSpaceCollapse() != oldStyle->whiteSpaceCollapse()) {
            damagedKeys[CSSStyleValuePair::KeyKind::WhiteSpaceCollapse] = true;
        }
        if (newStyle->textWrapMode() != oldStyle->textWrapMode()) {
            damagedKeys[CSSStyleValuePair::KeyKind::TextWrapMode] = true;
        }
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    // text-wrap-style has no layout effect yet (see TextWrapStyleValue), so
    // only descendants' computed values need refreshing.
    if (newStyle->m_inheritedStyles.m_textWrapStyle !=
        oldStyle->m_inheritedStyles.m_textWrapStyle) {
        damagedKeys[CSSStyleValuePair::KeyKind::TextWrapStyle] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited | damage);
    }

    if (newStyle->fontSize() != oldStyle->fontSize()) {
        damagedKeys[CSSStyleValuePair::KeyKind::FontSize] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->m_inheritedStyles.m_fontStyle !=
        oldStyle->m_inheritedStyles.m_fontStyle) {
        damagedKeys[CSSStyleValuePair::KeyKind::FontStyle] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->m_inheritedStyles.m_fontFamilyDatas[0].m_length !=
        oldStyle->m_inheritedStyles.m_fontFamilyDatas[0].m_length) {
        damagedKeys[CSSStyleValuePair::KeyKind::FontFamily] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    } else {
        size_t len = newStyle->m_inheritedStyles.m_fontFamilyDatas[0].m_length;
        for (size_t i = 0; i < len; i++) {
            if (newStyle->m_inheritedStyles.m_fontFamilyDatas[i + 1]
                    .m_familyName !=
                oldStyle->m_inheritedStyles.m_fontFamilyDatas[i + 1]
                    .m_familyName) {
                damagedKeys[CSSStyleValuePair::KeyKind::FontFamily] = true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamageInherited |
                    ComputedStyleDamage::ComputedStyleDamageLayout | damage);
                break;
            }
        }
    }

    if (newStyle->m_inheritedStyles.m_fontWeight !=
        oldStyle->m_inheritedStyles.m_fontWeight) {
        damagedKeys[CSSStyleValuePair::KeyKind::FontWeight] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->fontKerning() != oldStyle->fontKerning()) {
        damagedKeys[CSSStyleValuePair::KeyKind::FontKerning] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->m_inheritedStyles.m_wordWrap !=
        oldStyle->m_inheritedStyles.m_wordWrap) {
        damagedKeys[CSSStyleValuePair::KeyKind::OverflowWrap] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->letterSpacing() != oldStyle->letterSpacing()) {
        damagedKeys[CSSStyleValuePair::KeyKind::LetterSpacing] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->lineHeight() != oldStyle->lineHeight()) {
        damagedKeys[CSSStyleValuePair::KeyKind::LineHeight] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->imageRendering() != oldStyle->imageRendering()) {
        damagedKeys[CSSStyleValuePair::KeyKind::ImageRendering] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    if (newStyle->textIndent() != oldStyle->textIndent()) {
        damagedKeys[CSSStyleValuePair::KeyKind::TextIndent] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->textTransform() != oldStyle->textTransform()) {
        damagedKeys[CSSStyleValuePair::KeyKind::TextTransform] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->textOverflow() != oldStyle->textOverflow()) {
        damagedKeys[CSSStyleValuePair::KeyKind::TextOverflow] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    if (newStyle->m_inheritedStyles.m_textAlign !=
        oldStyle->m_inheritedStyles.m_textAlign) {
        damagedKeys[CSSStyleValuePair::KeyKind::TextAlign] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->m_inheritedStyles.m_visibility !=
        oldStyle->m_inheritedStyles.m_visibility) {
        damagedKeys[CSSStyleValuePair::KeyKind::Visibility] = true;
        // The stacking-context rects leave hidden boxes out.
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::
                ComputedStyleDamageComputeStackingContextProperties |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);

        if (newStyle->m_inheritedStyles.m_visibility ==
                VisibilityValue::CollapseVisibilityValue ||
            oldStyle->m_inheritedStyles.m_visibility ==
                VisibilityValue::CollapseVisibilityValue) {
            damage = static_cast<ComputedStyleDamage>(
                ComputedStyleDamage::ComputedStyleDamageLayout | damage);
        }
    }

    if (newStyle->m_inheritedStyles.m_borderCollapse !=
        oldStyle->m_inheritedStyles.m_borderCollapse) {
        damagedKeys[CSSStyleValuePair::KeyKind::BorderCollapse] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->horizontalBorderSpacing() !=
        oldStyle->horizontalBorderSpacing()) {
        damagedKeys[CSSStyleValuePair::KeyKind::BorderSpacing] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->verticalBorderSpacing() !=
        oldStyle->verticalBorderSpacing()) {
        damagedKeys[CSSStyleValuePair::KeyKind::BorderSpacing] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->m_inheritedStyles.m_captionSide !=
        oldStyle->m_inheritedStyles.m_captionSide) {
        damagedKeys[CSSStyleValuePair::KeyKind::CaptionSide] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->m_inheritedStyles.m_emptyCells !=
        oldStyle->m_inheritedStyles.m_emptyCells) {
        damagedKeys[CSSStyleValuePair::KeyKind::EmptyCells] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    if (*newStyle->fill() != *oldStyle->fill()) {
        damagedKeys[CSSStyleValuePair::KeyKind::Fill] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    if (newStyle->fillRule() != oldStyle->fillRule()) {
        damagedKeys[CSSStyleValuePair::KeyKind::FillRule] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    if (newStyle->fillOpacity() != oldStyle->fillOpacity()) {
        damagedKeys[CSSStyleValuePair::KeyKind::FillOpacity] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    if (*newStyle->stroke() != *oldStyle->stroke()) {
        damagedKeys[CSSStyleValuePair::KeyKind::Stroke] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    if (newStyle->strokeOpacity() != oldStyle->strokeOpacity()) {
        damagedKeys[CSSStyleValuePair::KeyKind::StrokeOpacity] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    if (newStyle->strokeWidth() != oldStyle->strokeWidth()) {
        damagedKeys[CSSStyleValuePair::KeyKind::StrokeWidth] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    if (newStyle->strokeLineCap() != oldStyle->strokeLineCap()) {
        damagedKeys[CSSStyleValuePair::KeyKind::StrokeLineCap] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    if (newStyle->strokeLineJoin() != oldStyle->strokeLineJoin()) {
        damagedKeys[CSSStyleValuePair::KeyKind::StrokeLineJoin] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    if (newStyle->strokeMiterLimit() != oldStyle->strokeMiterLimit()) {
        damagedKeys[CSSStyleValuePair::KeyKind::StrokeMiterLimit] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    const GCAtomicVector<double>& newDasharray = newStyle->strokeDasharray();
    const GCAtomicVector<double>& oldDasharray = oldStyle->strokeDasharray();
    if (newDasharray.size() != oldDasharray.size() ||
        !std::equal(newDasharray.begin(), newDasharray.end(),
                    oldDasharray.begin())) {
        damagedKeys[CSSStyleValuePair::KeyKind::StrokeDasharray] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    if (newStyle->strokeDashoffset() != oldStyle->strokeDashoffset()) {
        damagedKeys[CSSStyleValuePair::KeyKind::StrokeDashoffset] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    if (*newStyle->stopColor() != *oldStyle->stopColor()) {
        damagedKeys[CSSStyleValuePair::KeyKind::StopColor] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    if (newStyle->stopOpacity() != oldStyle->stopOpacity()) {
        damagedKeys[CSSStyleValuePair::KeyKind::StopOpacity] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    if (newStyle->m_originalDisplay != oldStyle->m_originalDisplay) {
        damagedKeys[CSSStyleValuePair::KeyKind::Display] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageRebuildFrame | damage);
    }

    // Children of a `display: contents` element are styled against the box
    // parent (m_parentIsBoxless, `auto` align-self/justify-self), so gaining
    // or losing the box changes their computed style even though nothing
    // inherited did. Compare the computed display, not the specified one:
    // a top layer element blockifies `contents` while it is in the top
    // layer, so its box can come and go with the check above seeing no
    // change.
    if ((newStyle->m_display == DisplayValue::ContentsDisplayValue) !=
        (oldStyle->m_display == DisplayValue::ContentsDisplayValue)) {
        damagedKeys[CSSStyleValuePair::KeyKind::Display] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageBoxChange |
            ComputedStyleDamage::ComputedStyleDamageRebuildFrame | damage);
    }

    if (newStyle->m_position != oldStyle->m_position) {
        damagedKeys[CSSStyleValuePair::KeyKind::Position] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageRebuildFrame | damage);
    }

    if (newStyle->m_float != oldStyle->m_float) {
        damagedKeys[CSSStyleValuePair::KeyKind::Float] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageRebuildFrame | damage);
    }

    if (newStyle->m_clear != oldStyle->m_clear) {
        damagedKeys[CSSStyleValuePair::KeyKind::Clear] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->width() != oldStyle->width()) {
        damagedKeys[CSSStyleValuePair::KeyKind::Width] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->minWidth() != oldStyle->minWidth()) {
        damagedKeys[CSSStyleValuePair::KeyKind::MinWidth] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->maxWidth() != oldStyle->maxWidth()) {
        damagedKeys[CSSStyleValuePair::KeyKind::MaxWidth] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->height() != oldStyle->height()) {
        damagedKeys[CSSStyleValuePair::KeyKind::Height] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->minHeight() != oldStyle->minHeight()) {
        damagedKeys[CSSStyleValuePair::KeyKind::MinHeight] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->maxHeight() != oldStyle->maxHeight()) {
        damagedKeys[CSSStyleValuePair::KeyKind::MaxHeight] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->columnGap() != oldStyle->columnGap()) {
        damagedKeys[CSSStyleValuePair::KeyKind::ColumnGap] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    // Becoming or ceasing to be a multi-column container changes whether the
    // box establishes a formatting context (see Frame::computeStyleFlags).
    if (newStyle->columnCount() != oldStyle->columnCount() ||
        newStyle->columnWidth() != oldStyle->columnWidth() ||
        newStyle->columnSpan() != oldStyle->columnSpan()) {
        damagedKeys[CSSStyleValuePair::KeyKind::ColumnCount] = true;
        damagedKeys[CSSStyleValuePair::KeyKind::ColumnWidth] = true;
        damagedKeys[CSSStyleValuePair::KeyKind::ColumnSpan] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageRebuildFrame | damage);
    }

    if (newStyle->columnFill() != oldStyle->columnFill() ||
        newStyle->breakBefore() != oldStyle->breakBefore() ||
        newStyle->breakAfter() != oldStyle->breakAfter() ||
        newStyle->breakInside() != oldStyle->breakInside()) {
        damagedKeys[CSSStyleValuePair::KeyKind::ColumnFill] = true;
        damagedKeys[CSSStyleValuePair::KeyKind::BreakBefore] = true;
        damagedKeys[CSSStyleValuePair::KeyKind::BreakAfter] = true;
        damagedKeys[CSSStyleValuePair::KeyKind::BreakInside] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->columnRule() != oldStyle->columnRule() ||
        newStyle->columnRuleColor() != oldStyle->columnRuleColor()) {
        damagedKeys[CSSStyleValuePair::KeyKind::ColumnRuleColor] = true;
        damagedKeys[CSSStyleValuePair::KeyKind::ColumnRuleStyle] = true;
        damagedKeys[CSSStyleValuePair::KeyKind::ColumnRuleWidth] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    {
        auto oldMargin = oldStyle->rareComputedStyleData()->margin();
        auto newMargin = newStyle->rareComputedStyleData()->margin();

        if (oldMargin || newMargin) {
            if (LengthData::damaged(
                    oldMargin ? *oldMargin : LengthData(),
                    newMargin ? *newMargin : LengthData(),
                    damagedKeys[CSSStyleValuePair::KeyKind::MarginTop],
                    damagedKeys[CSSStyleValuePair::KeyKind::MarginRight],
                    damagedKeys[CSSStyleValuePair::KeyKind::MarginBottom],
                    damagedKeys[CSSStyleValuePair::KeyKind::MarginLeft])) {
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamageLayout | damage);
            }
        }
    }

    {
        auto oldPadding = oldStyle->rareComputedStyleData()->padding();
        auto newPadding = newStyle->rareComputedStyleData()->padding();

        if (oldPadding || newPadding) {
            if (LengthData::damaged(
                    oldPadding ? *oldPadding : LengthData(),
                    newPadding ? *newPadding : LengthData(),
                    damagedKeys[CSSStyleValuePair::KeyKind::PaddingTop],
                    damagedKeys[CSSStyleValuePair::KeyKind::PaddingRight],
                    damagedKeys[CSSStyleValuePair::KeyKind::PaddingBottom],
                    damagedKeys[CSSStyleValuePair::KeyKind::PaddingLeft])) {
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamageLayout | damage);
            }
        }
    }

    {
        FlowRelativeBorderBlockData* oldBorderBlockStart =
            oldStyle->rareComputedStyleData()->borderBlockStart();
        FlowRelativeBorderBlockData* newBorderBlockStart =
            newStyle->rareComputedStyleData()->borderBlockStart();
        if (oldBorderBlockStart || newBorderBlockStart) {
            const std::array<bool, 3> damages = FlowRelativeBorderData::damaged(
                oldBorderBlockStart, newBorderBlockStart);

            if (damages[static_cast<size_t>(BorderValueKind::kColor)]) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderBlockStartColor] =
                    true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            }
            if (damages[static_cast<size_t>(BorderValueKind::kWidth)]) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderBlockStartWidth] =
                    true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamageLayout | damage);
            }
            if (damages[static_cast<size_t>(BorderValueKind::kStyle)]) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderBlockStartStyle] =
                    true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            }
        }
    }

    {
        FlowRelativeBorderBlockData* oldBorderBlockEnd =
            oldStyle->rareComputedStyleData()->borderBlockEnd();
        FlowRelativeBorderBlockData* newBorderBlockEnd =
            newStyle->rareComputedStyleData()->borderBlockEnd();
        if (oldBorderBlockEnd || newBorderBlockEnd) {
            const std::array<bool, 3> damages = FlowRelativeBorderData::damaged(
                oldBorderBlockEnd, newBorderBlockEnd);

            if (damages[static_cast<size_t>(BorderValueKind::kColor)]) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderBlockEndColor] =
                    true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            }
            if (damages[static_cast<size_t>(BorderValueKind::kWidth)]) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderBlockEndWidth] =
                    true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamageLayout | damage);
            }
            if (damages[static_cast<size_t>(BorderValueKind::kStyle)]) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderBlockEndStyle] =
                    true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            }
        }
    }

    {
        FlowRelativeBorderInlineData* oldBorderInlineStart =
            oldStyle->rareComputedStyleData()->borderInlineStart();
        FlowRelativeBorderInlineData* newBorderInlineStart =
            newStyle->rareComputedStyleData()->borderInlineStart();
        if (oldBorderInlineStart || newBorderInlineStart) {
            const std::array<bool, 3> damages = FlowRelativeBorderData::damaged(
                oldBorderInlineStart, newBorderInlineStart);

            if (damages[static_cast<size_t>(BorderValueKind::kColor)]) {
                damagedKeys
                    [CSSStyleValuePair::KeyKind::BorderInlineStartColor] = true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            }
            if (damages[static_cast<size_t>(BorderValueKind::kWidth)]) {
                damagedKeys
                    [CSSStyleValuePair::KeyKind::BorderInlineStartWidth] = true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamageLayout | damage);
            }
            if (damages[static_cast<size_t>(BorderValueKind::kStyle)]) {
                damagedKeys
                    [CSSStyleValuePair::KeyKind::BorderInlineStartStyle] = true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            }
        }
    }

    {
        FlowRelativeBorderInlineData* oldBorderInlineEnd =
            oldStyle->rareComputedStyleData()->borderInlineEnd();
        FlowRelativeBorderInlineData* newBorderInlineEnd =
            newStyle->rareComputedStyleData()->borderInlineEnd();
        if (oldBorderInlineEnd || newBorderInlineEnd) {
            const std::array<bool, 3> damages = FlowRelativeBorderData::damaged(
                oldBorderInlineEnd, newBorderInlineEnd);

            if (damages[static_cast<size_t>(BorderValueKind::kColor)]) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderInlineEndColor] =
                    true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            }
            if (damages[static_cast<size_t>(BorderValueKind::kStyle)]) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderInlineEndStyle] =
                    true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            }
            if (damages[static_cast<size_t>(BorderValueKind::kWidth)]) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderInlineEndWidth] =
                    true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamageLayout | damage);
            }
        }
    }

    if (newStyle->paddingBlockStart() != oldStyle->paddingBlockStart()) {
        damagedKeys[CSSStyleValuePair::KeyKind::PaddingBlockStart] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->paddingBlockEnd() != oldStyle->paddingBlockEnd()) {
        damagedKeys[CSSStyleValuePair::KeyKind::PaddingBlockEnd] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->paddingInlineEnd() != oldStyle->paddingInlineEnd()) {
        damagedKeys[CSSStyleValuePair::KeyKind::PaddingInlineEnd] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->paddingInlineStart() != oldStyle->paddingInlineStart()) {
        damagedKeys[CSSStyleValuePair::KeyKind::PaddingInlineStart] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->marginBlockStart() != oldStyle->marginBlockStart()) {
        damagedKeys[CSSStyleValuePair::KeyKind::MarginBlockStart] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->marginBlockEnd() != oldStyle->marginBlockEnd()) {
        damagedKeys[CSSStyleValuePair::KeyKind::MarginBlockEnd] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->marginInlineEnd() != oldStyle->marginInlineEnd()) {
        damagedKeys[CSSStyleValuePair::KeyKind::MarginInlineEnd] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->marginInlineStart() != oldStyle->marginInlineStart()) {
        damagedKeys[CSSStyleValuePair::KeyKind::MarginInlineStart] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    {
        auto oldOffset = oldStyle->rareComputedStyleData()->offset();
        auto newOffset = newStyle->rareComputedStyleData()->offset();

        if (oldOffset || newOffset) {
            if (LengthData::damaged(
                    oldOffset ? *oldOffset : LengthData(Length()),
                    newOffset ? *newOffset : LengthData(Length()),
                    damagedKeys[CSSStyleValuePair::KeyKind::Top],
                    damagedKeys[CSSStyleValuePair::KeyKind::Right],
                    damagedKeys[CSSStyleValuePair::KeyKind::Bottom],
                    damagedKeys[CSSStyleValuePair::KeyKind::Left])) {
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamageLayout | damage);
            }
        }
    }

    {
        auto oldBorderData = oldStyle->rareComputedStyleData()->border();
        auto newBorderData = newStyle->rareComputedStyleData()->border();

        if (oldBorderData || newBorderData) {
            BorderData oldBorder =
                oldBorderData ? *oldBorderData
                              : BorderData(BorderData::InitiallyZeroValue);
            BorderData newBorder =
                newBorderData ? *newBorderData
                              : BorderData(BorderData::InitiallyZeroValue);

            BorderValue& oldBorderTop = oldBorder.top();
            BorderValue& oldBorderRight = oldBorder.right();
            BorderValue& oldBorderBottom = oldBorder.bottom();
            BorderValue& oldBorderLeft = oldBorder.left();
            BorderValue& newBorderTop = newBorder.top();
            BorderValue& newBorderRight = newBorder.right();
            BorderValue& newBorderBottom = newBorder.bottom();
            BorderValue& newBorderLeft = newBorder.left();
            bool borderDamage = false;
            if (oldBorderTop.hasBorderColor() !=
                    newBorderTop.hasBorderColor() ||
                oldBorderTop.color() != newBorderTop.color()) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderTopColor] = true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            }
            if (oldBorderTop.width() != newBorderTop.width()) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderTopWidth] = true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamageLayout | damage);
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            }
            if (oldBorderTop.style() != newBorderTop.style()) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderTopStyle] = true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamageLayout | damage);
            }
            if (oldBorderRight.hasBorderColor() !=
                    newBorderRight.hasBorderColor() ||
                oldBorderRight.color() != newBorderRight.color()) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderRightColor] =
                    true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            }
            if (oldBorderRight.width() != newBorderRight.width()) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderRightWidth] =
                    true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamageLayout | damage);
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            }
            if (oldBorderRight.style() != newBorderRight.style()) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderRightStyle] =
                    true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamageLayout | damage);
            }
            if (oldBorderBottom.hasBorderColor() !=
                    newBorderBottom.hasBorderColor() ||
                oldBorderBottom.color() != newBorderBottom.color()) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderBottomColor] =
                    true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            }
            if (oldBorderBottom.width() != newBorderBottom.width()) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderBottomWidth] =
                    true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamageLayout | damage);
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            }
            if (oldBorderBottom.style() != newBorderBottom.style()) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderBottomStyle] =
                    true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamageLayout | damage);
            }
            if (oldBorderLeft.hasBorderColor() !=
                    newBorderLeft.hasBorderColor() ||
                oldBorderLeft.color() != newBorderLeft.color()) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderLeftColor] = true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            }
            if (oldBorderLeft.width() != newBorderLeft.width()) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderLeftWidth] = true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamageLayout | damage);
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            }
            if (oldBorderLeft.style() != newBorderLeft.style()) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderLeftStyle] = true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamageLayout | damage);
            }

            if (newBorder.image().url() != oldBorder.image().url()) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderImageSource] =
                    true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::
                        ComputedStyleDamageComputeStackingContextProperties |
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            }
            if (newBorder.image().slices() != oldBorder.image().slices() ||
                newBorder.image().sliceFill() !=
                    oldBorder.image().sliceFill()) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderImageSlice] =
                    true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            }
            if (newBorder.image().widths() != oldBorder.image().widths()) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderImageWidth] =
                    true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            }
            if (newBorder.image().outsets() != oldBorder.image().outsets()) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderImageOutset] =
                    true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::
                        ComputedStyleDamageComputeStackingContextProperties |
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            }
            if (newBorder.image().repeatX() != oldBorder.image().repeatX() ||
                newBorder.image().repeatY() != oldBorder.image().repeatY()) {
                damagedKeys[CSSStyleValuePair::KeyKind::BorderImageRepeat] =
                    true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            }
        }
    }

    if (newStyle->m_unicodeBidi != oldStyle->m_unicodeBidi) {
        damagedKeys[CSSStyleValuePair::KeyKind::UnicodeBidi] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->m_verticalAlign != oldStyle->m_verticalAlign) {
        damagedKeys[CSSStyleValuePair::KeyKind::VerticalAlign] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->verticalAlignLength() != oldStyle->verticalAlignLength()) {
        damagedKeys[CSSStyleValuePair::KeyKind::VerticalAlign] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->m_overflowX != oldStyle->m_overflowX &&
        newStyle->m_overflowY != oldStyle->m_overflowY) {
        damagedKeys[CSSStyleValuePair::KeyKind::OverflowX] = true;
        damagedKeys[CSSStyleValuePair::KeyKind::OverflowY] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    } else if (newStyle->m_overflowX != oldStyle->m_overflowX) {
        if (oldStyle->m_overflowX == OverflowValue::AutoOverflow &&
            newStyle->m_overflowX == OverflowValue::VisibleOverflow &&
            oldStyle->m_overflowY >= OverflowValue::HiddenOverflow) {
        } else {
            damagedKeys[CSSStyleValuePair::KeyKind::OverflowX] = true;
            damage = static_cast<ComputedStyleDamage>(
                ComputedStyleDamage::ComputedStyleDamageLayout | damage);
        }
    } else if (newStyle->m_overflowY != oldStyle->m_overflowY) {
        if (oldStyle->m_overflowY == OverflowValue::AutoOverflow &&
            newStyle->m_overflowY == OverflowValue::VisibleOverflow &&
            oldStyle->m_overflowX >= OverflowValue::HiddenOverflow) {
        } else {
            damagedKeys[CSSStyleValuePair::KeyKind::OverflowY] = true;
            damage = static_cast<ComputedStyleDamage>(
                ComputedStyleDamage::ComputedStyleDamageLayout | damage);
        }
    }

    if (newStyle->m_tableLayout != oldStyle->m_tableLayout) {
        damagedKeys[CSSStyleValuePair::KeyKind::TableLayout] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    // NOTE.
    // text-decoration is not inherited.
    // but it influence its child boxes, within it's inline formatting context
    // and is further propagated to any in-flow block-level boxes that split the
    // inline (see section 9.2.1.1).
    // https://www.w3.org/TR/CSS2/text.html#propdef-text-decoration
    // `currentcolor` on both sides is not a change of this property: the
    // lines follow `color`, whose own change repaints them.
    if (newStyle->hasTextDecorationColor() !=
            oldStyle->hasTextDecorationColor() ||
        (newStyle->hasTextDecorationColor() &&
         newStyle->textDecorationColor() != oldStyle->textDecorationColor())) {
        damagedKeys[CSSStyleValuePair::KeyKind::TextDecorationColor] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    ValueList* oldTextDecorationLine = oldStyle->textDecorationLine();
    ValueList* newTextDecorationLine = newStyle->textDecorationLine();
    if (oldTextDecorationLine && oldTextDecorationLine->size() == 0) {
        oldTextDecorationLine = nullptr;
    }
    if (newTextDecorationLine && newTextDecorationLine->size() == 0) {
        newTextDecorationLine = nullptr;
    }

    if (oldTextDecorationLine == nullptr && newTextDecorationLine == nullptr) {
    } else if ((oldTextDecorationLine != nullptr &&
                newTextDecorationLine == nullptr) ||
               (oldTextDecorationLine == nullptr &&
                newTextDecorationLine != nullptr)) {
        damagedKeys[CSSStyleValuePair::KeyKind::TextDecorationLine] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    } else if (!oldTextDecorationLine->equalsTextDecorationLine(
                   newTextDecorationLine)) {
        damagedKeys[CSSStyleValuePair::KeyKind::TextDecorationLine] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    if (newStyle->textDecorationStyle() != oldStyle->textDecorationStyle()) {
        damagedKeys[CSSStyleValuePair::KeyKind::TextDecorationStyle] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    if (newStyle->textUnderlinePosition() !=
        oldStyle->textUnderlinePosition()) {
        damagedKeys[CSSStyleValuePair::KeyKind::TextUnderlinePosition] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    if (newStyle->contentVisibility() != oldStyle->contentVisibility()) {
        damagedKeys[CSSStyleValuePair::KeyKind::ContentVisibility] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageRebuildFrame | damage);
    }

    if (newStyle->resize() != oldStyle->resize()) {
        damagedKeys[CSSStyleValuePair::KeyKind::Resize] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->scrollMarkerGroup() != oldStyle->scrollMarkerGroup()) {
        damagedKeys[CSSStyleValuePair::KeyKind::ScrollMarkerGroup] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageRebuildFrame | damage);
    }

    float newOpacity = newStyle->opacity();
    float oldOpacity = oldStyle->opacity();

    if (newOpacity != oldOpacity) {
        damagedKeys[CSSStyleValuePair::KeyKind::Opacity] = true;
        if (UNLIKELY(isSVGDescendant)) {
            damage = static_cast<ComputedStyleDamage>(
                ComputedStyleDamage::ComputedStyleDamageLayout |
                ComputedStyleDamage::ComputedStyleDamagePainting | damage);
        } else {
            if ((newOpacity == 0 && oldOpacity != 0) ||
                (newOpacity != 0 && oldOpacity == 0)) {
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            }
            if (newOpacity < 1 && oldOpacity < 1) {
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::
                        ComputedStyleDamageComputeStackingContextProperties |
                    damage);
            } else {
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::
                        ComputedStyleDamageEstablishesStackingContext |
                    damage);
            }
        }
    }

    if (newStyle->zIndex() != oldStyle->zIndex()) {
        damagedKeys[CSSStyleValuePair::KeyKind::ZIndex] = true;
        if (UNLIKELY(isSVGDescendant)) {
            damage = static_cast<ComputedStyleDamage>(
                ComputedStyleDamage::ComputedStyleDamageLayout |
                ComputedStyleDamage::ComputedStyleDamagePainting | damage);
        } else {
            damage = static_cast<ComputedStyleDamage>(
                ComputedStyleDamage::
                    ComputedStyleDamageEstablishesStackingContext |
                damage);
            damage = static_cast<ComputedStyleDamage>(
                ComputedStyleDamage::ComputedStyleDamagePainting | damage);
        }
    }

    {
        auto oldBackground = oldStyle->rareComputedStyleData()->background();
        auto newBackground = newStyle->rareComputedStyleData()->background();

        if (oldBackground || newBackground) {
            auto oldColor =
                oldBackground ? oldBackground->color() : Unit::Color();
            auto newColor =
                newBackground ? newBackground->color() : Unit::Color();

            if (oldColor != newColor) {
                damagedKeys[CSSStyleValuePair::KeyKind::BackgroundColor] = true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            }

            if (StyleBackgroundData::damaged(
                    oldBackground, newBackground,
                    damagedKeys
                        [CSSStyleValuePair::KeyKind::BackgroundAttachment],
                    damagedKeys[CSSStyleValuePair::KeyKind::BackgroundClip],
                    damagedKeys[CSSStyleValuePair::KeyKind::BackgroundImage],
                    damagedKeys[CSSStyleValuePair::KeyKind::BackgroundOrigin],
                    damagedKeys[CSSStyleValuePair::KeyKind::BackgroundSize],
                    damagedKeys[CSSStyleValuePair::KeyKind::BackgroundRepeatX],
                    damagedKeys[CSSStyleValuePair::KeyKind::BackgroundRepeatY],
                    damagedKeys
                        [CSSStyleValuePair::KeyKind::BackgroundPositionX],
                    damagedKeys
                        [CSSStyleValuePair::KeyKind::BackgroundPositionY])) {
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            }

            // The stacking-context rects also leave out a box that paints
            // nothing itself (FrameBox::tryUniteVisibleRect()), so they change
            // when a box gains or loses its background.
            if (oldColor.isTransparent() != newColor.isTransparent() ||
                (oldBackground && oldBackground->hasDrawableImage()) !=
                    (newBackground && newBackground->hasDrawableImage())) {
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::
                        ComputedStyleDamageComputeStackingContextProperties |
                    damage);
            }
        }
    }

    // TODO
    if (/*compare transform-3d is not same*/ false) {
        // damage = static_cast<ComputedStyleDamage>(
        //     ComputedStyleDamage::ComputedStyleDamageComputeStackingContextProperties
        //     | damage);
    }

    // TODO
    if (/*compare transform-3d perspective is not same*/ false) {
        // damage = static_cast<ComputedStyleDamage>(
        //     ComputedStyleDamage::ComputedStyleDamageComputeStackingContextProperties
        //     | damage);
    }

    StyleTransformDataGroup* oldTransforms =
        oldStyle->hasRareComputeStyleData()
            ? oldStyle->rareComputedStyleData()->transforms()
            : nullptr;
    StyleTransformDataGroup* newTransforms =
        newStyle->hasRareComputeStyleData()
            ? newStyle->rareComputedStyleData()->transforms()
            : nullptr;
    bool oldComplex = oldTransforms ? (oldTransforms->hasComplexTransform() ||
                                       oldTransforms->has3DTransform())
                                    : false;
    bool newComplex = newTransforms ? (newTransforms->hasComplexTransform() ||
                                       newTransforms->has3DTransform())
                                    : false;
    if (oldTransforms && oldTransforms->size() == 0) {
        oldTransforms = nullptr;
    }
    if (newTransforms && newTransforms->size() == 0) {
        newTransforms = nullptr;
    }
    if (oldComplex != newComplex) {
        damagedKeys[CSSStyleValuePair::KeyKind::Transform] = true;
        if (UNLIKELY(isSVGDescendant)) {
            damage = static_cast<ComputedStyleDamage>(
                ComputedStyleDamage::ComputedStyleDamageSVGViewportContent |
                ComputedStyleDamage::ComputedStyleDamagePainting | damage);
        } else {
            damage = static_cast<ComputedStyleDamage>(
                ComputedStyleDamage::
                    ComputedStyleDamageComputeStackingContextProperties |
                damage);
        }
    }

    if (newTransforms == nullptr && oldTransforms == nullptr) {
    } else if (newTransforms == nullptr || oldTransforms == nullptr) {
        damagedKeys[CSSStyleValuePair::KeyKind::Transform] = true;
        if (UNLIKELY(isSVGDescendant)) {
            damage = static_cast<ComputedStyleDamage>(
                ComputedStyleDamage::ComputedStyleDamageSVGViewportContent |
                ComputedStyleDamage::ComputedStyleDamagePainting | damage);
        } else {
            damage = static_cast<ComputedStyleDamage>(
                ComputedStyleDamage::
                    ComputedStyleDamageEstablishesStackingContext |
                damage);
        }
    } else {
        if (*newTransforms != *oldTransforms) {
            damagedKeys[CSSStyleValuePair::KeyKind::Transform] = true;
            if (UNLIKELY(isSVGDescendant)) {
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamageSVGViewportContent |
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            } else {
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::
                        ComputedStyleDamageComputeStackingContextProperties |
                    damage);
            }
        }
    }

    damage = static_cast<ComputedStyleDamage>(
        compareIndividualTransform(
            oldStyle->translate(), newStyle->translate(),
            damagedKeys[CSSStyleValuePair::KeyKind::Translate],
            isSVGDescendant) |
        compareIndividualTransform(
            oldStyle->rotate(), newStyle->rotate(),
            damagedKeys[CSSStyleValuePair::KeyKind::Rotate], isSVGDescendant) |
        compareIndividualTransform(
            oldStyle->scale(), newStyle->scale(),
            damagedKeys[CSSStyleValuePair::KeyKind::Scale], isSVGDescendant) |
        damage);

    StyleTransformOrigin* oldTransformOrigin =
        oldStyle->hasRareComputeStyleData()
            ? oldStyle->rareComputedStyleData()->transformOrigin()
            : nullptr;
    StyleTransformOrigin* newTransformOrigin =
        newStyle->hasRareComputeStyleData()
            ? newStyle->rareComputedStyleData()->transformOrigin()
            : nullptr;

    if (newTransformOrigin == nullptr && oldTransformOrigin == nullptr) {
    } else if (newTransformOrigin == nullptr || oldTransformOrigin == nullptr) {
        damagedKeys[CSSStyleValuePair::KeyKind::TransformOrigin] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::
                ComputedStyleDamageComputeStackingContextProperties |
            damage);
    } else {
        if (*newTransformOrigin != *oldTransformOrigin) {
            damagedKeys[CSSStyleValuePair::KeyKind::TransformOrigin] = true;
            damage = static_cast<ComputedStyleDamage>(
                ComputedStyleDamage::
                    ComputedStyleDamageComputeStackingContextProperties |
                damage);
        }
    }

    // TODO: The comparison for animation is wrong.
    StyleAnimationData* oldAnimation =
        oldStyle->hasRareComputeStyleData() ? oldStyle->animation() : nullptr;
    StyleAnimationData* newAnimation =
        newStyle->hasRareComputeStyleData() ? newStyle->animation() : nullptr;

    if (!oldAnimation && !newAnimation) {
    } else if (!oldAnimation || !newAnimation) {
        damagedKeys[CSSStyleValuePair::KeyKind::Animation] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageAnimation | damage);
    }

    String* oldAnimationName = oldStyle->hasRareComputeStyleData()
                                   ? oldStyle->animationName()
                                   : String::emptyString;
    String* newAnimationName = newStyle->hasRareComputeStyleData()
                                   ? newStyle->animationName()
                                   : String::emptyString;
    if (!oldAnimationName->equals(newAnimationName)) {
        damagedKeys[CSSStyleValuePair::KeyKind::AnimationName] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageAnimation | damage);
    }

    if (newStyle->m_boxSizing != oldStyle->m_boxSizing) {
        damagedKeys[CSSStyleValuePair::KeyKind::BoxSizing] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->m_boxOrient != oldStyle->m_boxOrient) {
        damagedKeys[CSSStyleValuePair::KeyKind::BoxOrient] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->m_flexDirection != oldStyle->m_flexDirection) {
        damagedKeys[CSSStyleValuePair::KeyKind::FlexDirection] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->m_flexWrap != oldStyle->m_flexWrap) {
        damagedKeys[CSSStyleValuePair::KeyKind::FlexWrap] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->order() != oldStyle->order()) {
        damagedKeys[CSSStyleValuePair::KeyKind::Order] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->m_justifyContent != oldStyle->m_justifyContent) {
        damagedKeys[CSSStyleValuePair::KeyKind::JustifyContent] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->m_alignItems != oldStyle->m_alignItems) {
        damagedKeys[CSSStyleValuePair::KeyKind::AlignItems] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->m_alignSelf != oldStyle->m_alignSelf) {
        damagedKeys[CSSStyleValuePair::KeyKind::AlignSelf] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->m_alignContent != oldStyle->m_alignContent) {
        damagedKeys[CSSStyleValuePair::KeyKind::AlignContent] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->m_justifyItems != oldStyle->m_justifyItems) {
        damagedKeys[CSSStyleValuePair::KeyKind::JustifyItems] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->m_justifySelf != oldStyle->m_justifySelf) {
        damagedKeys[CSSStyleValuePair::KeyKind::JustifySelf] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->hasAspectRatio() != oldStyle->hasAspectRatio() ||
        newStyle->aspectRatioWithAuto() != oldStyle->aspectRatioWithAuto() ||
        (newStyle->hasAspectRatio() &&
         newStyle->aspectRatio() != oldStyle->aspectRatio())) {
        damagedKeys[CSSStyleValuePair::KeyKind::AspectRatio] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->flexGrow() != oldStyle->flexGrow()) {
        damagedKeys[CSSStyleValuePair::KeyKind::FlexGrow] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->flexShrink() != oldStyle->flexShrink()) {
        damagedKeys[CSSStyleValuePair::KeyKind::FlexShrink] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->flexBasis() != oldStyle->flexBasis()) {
        damagedKeys[CSSStyleValuePair::KeyKind::FlexBasis] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    CounterBaseList* newCReset = newStyle->counterReset();
    CounterBaseList* oldCReset = oldStyle->counterReset();
    if (newCReset != oldCReset &&
        (!newCReset || !oldCReset || *newCReset != *oldCReset)) {
        damagedKeys[CSSStyleValuePair::CounterReset] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageRebuildFrame | damage);
    }

    CounterBaseList* newCInc = newStyle->counterIncrement();
    CounterBaseList* oldCInc = oldStyle->counterIncrement();
    if (newCInc != oldCInc && (!newCInc || !oldCInc || *newCInc != *oldCInc)) {
        damagedKeys[CSSStyleValuePair::CounterIncrement] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageRebuildFrame | damage);
    }

    // As above: an outline that follows `color` on both sides is unchanged.
    if (newStyle->hasOutlineColor() != oldStyle->hasOutlineColor() ||
        (newStyle->hasOutlineColor() &&
         newStyle->outlineColor() != oldStyle->outlineColor())) {
        damagedKeys[CSSStyleValuePair::KeyKind::OutlineColor] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    // Outlines, shadows and border-image outsets are ink overflow, which the
    // stacking-context rects hold (FrameBox::frameVisibleRect): a change in
    // their extent has those recomputed.
    if (newStyle->outlineStyle() != oldStyle->outlineStyle()) {
        damagedKeys[CSSStyleValuePair::KeyKind::OutlineStyle] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::
                ComputedStyleDamageComputeStackingContextProperties |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    if (newStyle->outlineWidth() != oldStyle->outlineWidth()) {
        damagedKeys[CSSStyleValuePair::KeyKind::OutlineWidth] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::
                ComputedStyleDamageComputeStackingContextProperties |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    if (newStyle->outlineOffset() != oldStyle->outlineOffset()) {
        damagedKeys[CSSStyleValuePair::KeyKind::OutlineOffset] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::
                ComputedStyleDamageComputeStackingContextProperties |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    if (newStyle->borderRadius() != oldStyle->borderRadius()) {
        // TODO seprate this
        damagedKeys[CSSStyleValuePair::KeyKind::BorderTopLeftRadius] = true;
        damagedKeys[CSSStyleValuePair::KeyKind::BorderTopRightRadius] = true;
        damagedKeys[CSSStyleValuePair::KeyKind::BorderBottomLeftRadius] = true;
        damagedKeys[CSSStyleValuePair::KeyKind::BorderBottomRightRadius] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    ShadowDataList* oldShadow = oldStyle->textShadow();
    ShadowDataList* newShadow = newStyle->textShadow();
    if (!shadowsCoverSameArea(oldShadow, newShadow)) {
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::
                ComputedStyleDamageComputeStackingContextProperties |
            damage);
    }

    if (oldShadow == nullptr && newShadow == nullptr) {
    } else if ((oldShadow != nullptr && newShadow == nullptr) ||
               (oldShadow == nullptr && newShadow != nullptr)) {
        damagedKeys[CSSStyleValuePair::KeyKind::TextShadow] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    } else if (*oldShadow != *newShadow) {
        damagedKeys[CSSStyleValuePair::KeyKind::TextShadow] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    oldShadow = oldStyle->boxShadow();
    newShadow = newStyle->boxShadow();

    if (oldShadow == nullptr && newShadow == nullptr) {
    } else if ((oldShadow != nullptr && newShadow == nullptr) ||
               (oldShadow == nullptr && newShadow != nullptr)) {
        damagedKeys[CSSStyleValuePair::KeyKind::BoxShadow] = true;
        // changing box-shadow can adjust visible rect of StackingContext
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::
                ComputedStyleDamageComputeStackingContextProperties |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);

    } else if (*oldShadow != *newShadow) {
        damagedKeys[CSSStyleValuePair::KeyKind::BoxShadow] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
        if (!shadowsCoverSameArea(oldShadow, newShadow)) {
            damage = static_cast<ComputedStyleDamage>(
                ComputedStyleDamage::
                    ComputedStyleDamageComputeStackingContextProperties |
                damage);
        }
    }

    if (newStyle->listStyleData() != oldStyle->listStyleData()) {
        damagedKeys[CSSStyleValuePair::KeyKind::ListStyleType] = true;
        damagedKeys[CSSStyleValuePair::KeyKind::ListStyleImage] = true;
        damagedKeys[CSSStyleValuePair::KeyKind::ListStylePosition] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageRebuildFrame | damage);
    }

    auto oldClip = oldStyle->clip();
    auto newClip = newStyle->clip();
    if (oldClip == nullptr && newClip == nullptr) {
    } else if (oldClip == nullptr || newClip == nullptr) {
        damagedKeys[CSSStyleValuePair::KeyKind::Clip] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    } else if (*newStyle->clip() != *oldStyle->clip()) {
        damagedKeys[CSSStyleValuePair::KeyKind::Clip] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    if (newStyle->userSelect() != oldStyle->userSelect()) {
        damagedKeys[CSSStyleValuePair::KeyKind::UserSelect] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    GCVector<GridTrackSize*>* newGridTemplateColumns =
        newStyle->gridTemplateColumns();
    GCVector<GridTrackSize*>* oldGridTemplateColumns =
        oldStyle->gridTemplateColumns();
    if (newGridTemplateColumns != oldGridTemplateColumns) {
        if ((!newGridTemplateColumns || !oldGridTemplateColumns) ||
            !GridTrackSize::equals(*newGridTemplateColumns,
                                   *oldGridTemplateColumns)) {
            damagedKeys[CSSStyleValuePair::KeyKind::GridTemplateColumns] = true;
            damage = static_cast<ComputedStyleDamage>(
                ComputedStyleDamage::ComputedStyleDamageLayout | damage);
        }
    }

    GCVector<GridTrackSize*>* newGridTemplateRows =
        newStyle->gridTemplateRows();
    GCVector<GridTrackSize*>* oldGridTemplateRows =
        oldStyle->gridTemplateRows();
    if (newGridTemplateRows != oldGridTemplateRows) {
        if ((!newGridTemplateRows || !oldGridTemplateRows) ||
            !GridTrackSize::equals(*newGridTemplateRows,
                                   *oldGridTemplateRows)) {
            damagedKeys[CSSStyleValuePair::KeyKind::GridTemplateRows] = true;
            damage = static_cast<ComputedStyleDamage>(
                ComputedStyleDamage::ComputedStyleDamageLayout | damage);
        }
    }

    auto sameTrackSizes = [](GCVector<GridTrackSize*>* a,
                             GCVector<GridTrackSize*>* b) {
        return a == b || (a && b && GridTrackSize::equals(*a, *b));
    };
    if (!sameTrackSizes(newStyle->gridAutoColumns(),
                        oldStyle->gridAutoColumns())) {
        damagedKeys[CSSStyleValuePair::KeyKind::GridAutoColumns] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }
    if (!sameTrackSizes(newStyle->gridAutoRows(), oldStyle->gridAutoRows())) {
        damagedKeys[CSSStyleValuePair::KeyKind::GridAutoRows] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }
    if (!newStyle->gridAutoFlow()
             .valueOr(String::emptyString)
             ->equals(oldStyle->gridAutoFlow().valueOr(String::emptyString))) {
        damagedKeys[CSSStyleValuePair::KeyKind::GridAutoFlow] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->caretColor() != oldStyle->caretColor()) {
        damagedKeys[CSSStyleValuePair::KeyKind::CaretColor] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    if (newStyle->hyphens() != oldStyle->hyphens()) {
        damagedKeys[CSSStyleValuePair::KeyKind::Hyphens] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->lineBreak() != oldStyle->lineBreak()) {
        damagedKeys[CSSStyleValuePair::KeyKind::LineBreak] = true;
        // Inherited, so descendants are restyled too.
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->textAlignLast() != oldStyle->textAlignLast()) {
        damagedKeys[CSSStyleValuePair::KeyKind::TextAlignLast] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->textJustify() != oldStyle->textJustify()) {
        damagedKeys[CSSStyleValuePair::KeyKind::TextJustify] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->wordBreak() != oldStyle->wordBreak()) {
        damagedKeys[CSSStyleValuePair::KeyKind::WordBreak] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    if (newStyle->overflowClipMargin() != oldStyle->overflowClipMargin() ||
        newStyle->overflowClipMarginBox() !=
            oldStyle->overflowClipMarginBox()) {
        damagedKeys[CSSStyleValuePair::KeyKind::OverflowClipMargin] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    // The container a query selects for a descendant can change with either
    // property, so the descendants are resolved again.
    if (newStyle->containerType() != oldStyle->containerType()) {
        damagedKeys[CSSStyleValuePair::KeyKind::ContainerType] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited |
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    Optional<ContainerNameList*> newNames = newStyle->containerNames();
    Optional<ContainerNameList*> oldNames = oldStyle->containerNames();
    if (newNames.hasValue() != oldNames.hasValue() ||
        (newNames && !(*newNames.value() == *oldNames.value()))) {
        damagedKeys[CSSStyleValuePair::KeyKind::ContainerName] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited | damage);
    }

    if (newStyle->rowGap() != oldStyle->rowGap()) {
        damagedKeys[CSSStyleValuePair::KeyKind::RowGap] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout | damage);
    }

    NamedGridAreaDataMap* newGridTemplateAreas = newStyle->gridTemplateAreas();
    NamedGridAreaDataMap* oldGridTemplateAreas = oldStyle->gridTemplateAreas();
    if (newGridTemplateAreas != oldGridTemplateAreas) {
        if ((!newGridTemplateAreas || !oldGridTemplateAreas) ||
            !oldGridTemplateAreas->compare(newGridTemplateAreas)) {
            damagedKeys[CSSStyleValuePair::KeyKind::GridTemplateAreas] = true;
            damage = static_cast<ComputedStyleDamage>(
                ComputedStyleDamage::ComputedStyleDamageLayout | damage);
        }
    }

    if (newStyle->boxDecorationBreak() != oldStyle->boxDecorationBreak()) {
        damagedKeys[CSSStyleValuePair::KeyKind::BoxDecorationBreak] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageRebuildFrame | damage);
    }

    if (newStyle->appearance() != oldStyle->appearance()) {
        damagedKeys[CSSStyleValuePair::KeyKind::Appearance] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }

    Optional<FilterFunctions*> newFilter = newStyle->filter();
    Optional<FilterFunctions*> oldFilter = oldStyle->filter();
    if (newFilter != oldFilter) {
        if ((!newFilter || !oldFilter) ||
            !oldFilter->compare(newFilter.value())) {
            damagedKeys[CSSStyleValuePair::KeyKind::Filter] = true;
            if (UNLIKELY(isSVGDescendant)) {
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamageLayout |
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            } else {
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamagePainting |
                    ComputedStyleDamage::
                        ComputedStyleDamageComputeStackingContextProperties |
                    damage);
                if (newStyle->hasFilter() != oldStyle->hasFilter() ||
                    newStyle->hasAvailableFilter() !=
                        oldStyle->hasAvailableFilter()) {
                    damage = static_cast<ComputedStyleDamage>(
                        ComputedStyleDamage::
                            ComputedStyleDamageEstablishesStackingContext |
                        damage);
                }
            }
        }
    }

    {
        auto oldCustomProperty = oldStyle->customProperty();
        auto newCustomProperty = newStyle->customProperty();
        if (oldCustomProperty.hasValue() != newCustomProperty.hasValue()) {
            damage = static_cast<ComputedStyleDamage>(
                ComputedStyleDamage::ComputedStyleDamageCustomProperty |
                damage);
        } else if (newCustomProperty) {
            const auto& oldCustomPropertyValues =
                oldStyle->customProperty()->values();
            const auto& newCustomPropertyValues =
                newStyle->customProperty()->values();
            if (oldCustomPropertyValues.size() !=
                newCustomPropertyValues.size()) {
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamageCustomProperty |
                    damage);
            } else {
                for (size_t i = 0; i < newCustomPropertyValues.size(); i++) {
                    if (newCustomPropertyValues[i] !=
                        oldCustomPropertyValues[i]) {
                        damage = static_cast<ComputedStyleDamage>(
                            ComputedStyleDamage::
                                ComputedStyleDamageCustomProperty |
                            damage);
                        break;
                    }
                }
            }
        }
    }

    {
        auto oldPositionedMask =
            oldStyle->rareComputedStyleData()->positionedMask();
        auto newPositionedMask =
            newStyle->rareComputedStyleData()->positionedMask();

        if (oldPositionedMask || newPositionedMask) {
            if (PositionedMaskData::damaged(oldPositionedMask,
                                            newPositionedMask, damagedKeys)) {
                if (UNLIKELY(isSVGDescendant)) {
                    damage = static_cast<ComputedStyleDamage>(
                        ComputedStyleDamage::ComputedStyleDamageLayout |
                        ComputedStyleDamage::ComputedStyleDamagePainting |
                        damage);
                } else {
                    // Whether a box establishes a stacking context follows
                    // the presence of mask layers (see
                    // Frame::computeStackingContextFlags), not where the
                    // mask sits: one that only moves, resizes or repeats
                    // differently leaves the context tree as it stands and
                    // only paints differently, so it does not have to be
                    // torn down and rebuilt.
                    if (oldStyle->maskLayerSize() !=
                        newStyle->maskLayerSize()) {
                        damage = static_cast<ComputedStyleDamage>(
                            ComputedStyleDamage::
                                ComputedStyleDamageEstablishesStackingContext |
                            damage);
                    } else {
                        damage = static_cast<ComputedStyleDamage>(
                            ComputedStyleDamage::
                                ComputedStyleDamageComputeStackingContextProperties |
                            damage);
                    }
                    damage = static_cast<ComputedStyleDamage>(
                        ComputedStyleDamage::ComputedStyleDamageComposite |
                        damage);
                }
            }
        }
    }

    {
        auto oldShape = oldStyle->clipPathShape();
        auto newShape = newStyle->clipPathShape();
        if (oldShape || newShape) {
            if (!oldShape || !newShape) {
                // A clip-path shape establishes a stacking context.
                damagedKeys[CSSStyleValuePair::KeyKind::ClipPath] = true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::
                        ComputedStyleDamageEstablishesStackingContext |
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            } else if (!oldShape->equals(newShape.value())) {
                damagedKeys[CSSStyleValuePair::KeyKind::ClipPath] = true;
                damage = static_cast<ComputedStyleDamage>(
                    ComputedStyleDamage::ComputedStyleDamagePainting | damage);
            }
        }
    }

    if (UNLIKELY(isSVGDescendant)) {
        auto oldClipPath = oldStyle->clipPath();
        auto newClipPath = newStyle->clipPath();

        if (!oldClipPath->equals(newClipPath)) {
            damagedKeys[CSSStyleValuePair::KeyKind::ClipPath] = true;
            damage = static_cast<ComputedStyleDamage>(
                ComputedStyleDamage::ComputedStyleDamageLayout |
                ComputedStyleDamage::ComputedStyleDamagePainting | damage);
        }

        if (newStyle->mixBlendMode() != oldStyle->mixBlendMode()) {
            damagedKeys[CSSStyleValuePair::KeyKind::MixBlendMode] = true;
            damage = static_cast<ComputedStyleDamage>(
                ComputedStyleDamage::ComputedStyleDamagePainting | damage);
        }
    } else {
        if (newStyle->mixBlendMode() != oldStyle->mixBlendMode()) {
            damagedKeys[CSSStyleValuePair::KeyKind::MixBlendMode] = true;
            damage = static_cast<ComputedStyleDamage>(
                ComputedStyleDamage::
                    ComputedStyleDamageEstablishesStackingContext |
                ComputedStyleDamage::ComputedStyleDamagePainting | damage);
        }
    }

    if (newStyle->x() != oldStyle->x()) {
        damagedKeys[CSSStyleValuePair::KeyKind::X] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }
    if (newStyle->y() != oldStyle->y()) {
        damagedKeys[CSSStyleValuePair::KeyKind::Y] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }
    if (newStyle->cx() != oldStyle->cx()) {
        damagedKeys[CSSStyleValuePair::KeyKind::CX] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }
    if (newStyle->cy() != oldStyle->cy()) {
        damagedKeys[CSSStyleValuePair::KeyKind::CY] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }
    if (newStyle->pointerEvents() != oldStyle->pointerEvents()) {
        damagedKeys[CSSStyleValuePair::KeyKind::PointerEvents] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited | damage);
    }
    if (newStyle->cursor() != oldStyle->cursor()) {
        damagedKeys[CSSStyleValuePair::KeyKind::Cursor] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited | damage);
    }
    if (!newStyle->colorSchemeEquals(oldStyle)) {
        damagedKeys[CSSStyleValuePair::KeyKind::ColorScheme] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageInherited | damage);
    }
    if (newStyle->rx() != oldStyle->rx()) {
        damagedKeys[CSSStyleValuePair::KeyKind::RX] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }
    if (newStyle->ry() != oldStyle->ry()) {
        damagedKeys[CSSStyleValuePair::KeyKind::RY] = true;
        damage = static_cast<ComputedStyleDamage>(
            ComputedStyleDamage::ComputedStyleDamageLayout |
            ComputedStyleDamage::ComputedStyleDamagePainting | damage);
    }
    return damage;
}

SkMatrix ComputedStyle::transformToMatrix(StyleTransformDataGroup* transforms,
                                          LayoutUnit containerWidth,
                                          LayoutUnit containerHeight, Frame* f)
{
    STARFISH_ASSERT(transforms != nullptr);
    STARFISH_ASSERT(f != nullptr);
    STARFISH_ASSERT(f->isTransformable() == true);

    SkMatrix matrix;
    matrix.reset();

    for (size_t i = 0; i < transforms->size(); i++) {
        StyleTransformData t = transforms->at(i);
        if (t.type() == StyleTransformData::Matrix) {
            MatrixTransform* m = t.matrix();
            // [ a c e ]
            // [ b d f ]
            // [ x x x ]
            matrix.set(0, m->a());
            matrix.set(1, m->c());
            matrix.set(2, m->e());
            matrix.set(3, m->b());
            matrix.set(4, m->d());
            matrix.set(5, m->f());
        } else if (t.type() == StyleTransformData::Scale) {
            ScaleTransform* m = t.scale();
            matrix.preScale(m->x(), m->y());
        } else if (t.type() == StyleTransformData::Rotate) {
            RotateTransform* m = t.rotate();
            matrix.preRotate(m->angle(),
                             m->cx().specifiedValue(containerWidth, f),
                             m->cy().specifiedValue(containerWidth, f));
        } else if (t.type() == StyleTransformData::Skew) {
            SkewTransform* m = t.skew();
            matrix.preSkew(tan(UnitHelper::convertFromDegToRad(m->angleX())),
                           tan(UnitHelper::convertFromDegToRad(m->angleY())));
        } else if (t.type() == StyleTransformData::Translate) {
            TranslateTransform* m = t.translate();
            matrix.preTranslate(m->tx().specifiedValue(containerWidth, f),
                                m->ty().specifiedValue(containerHeight, f));
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
    }
    // printf("[%8.4f %8.4f %8.4f][%8.4f %8.4f %8.4f][%8.4f %8.4f %8.4f]\n",
    //         matrix.get(0), matrix.get(1), matrix.get(2), matrix.get(3),
    //         matrix.get(4), matrix.get(5),
    //              matrix.get(6), matrix.get(7), matrix.get(8));
    return matrix;
}

SkMatrix ComputedStyle::transformsToMatrix(LayoutUnit containerWidth,
                                           LayoutUnit containerHeight, Frame* f,
                                           bool isTransformable)
{
    STARFISH_ASSERT(f != nullptr);

    if (hasRareComputeStyleData() == false) {
        return SkMatrix::I();
    }

    if (isTransformable == false) {
        return SkMatrix::I();
    }

    // The order is that of css-transforms-2 #ctm.
    SkMatrix matrix = SkMatrix::I();
    if (Optional<IndividualTranslate*> translate =
            m_rareComputedStyleData.translate()) {
        matrix.preTranslate(translate->x().specifiedValue(containerWidth, f),
                            translate->y().specifiedValue(containerHeight, f));
    }
    if (Optional<IndividualRotate*> rotate = m_rareComputedStyleData.rotate()) {
        matrix.preRotate(rotate->angleAroundZ());
    }
    if (Optional<IndividualScale*> scale = m_rareComputedStyleData.scale()) {
        matrix.preScale(scale->x(), scale->y());
    }
    if (StyleTransformDataGroup* transforms =
            m_rareComputedStyleData.transforms()) {
        matrix.preConcat(
            transformToMatrix(transforms, containerWidth, containerHeight, f));
    }
    return matrix;
}

ComputedStyle* ComputedStyle::cachedPseudoStyle(PseudoElementType pseudoType)
{
    GCVector<ComputedStyle*>* styles = cachedPseudoStyles();
    if (!styles) {
        return nullptr;
    }

    auto it = std::find_if(styles->begin(), styles->end(),
                           [&pseudoType](ComputedStyle* pseudoStyle) {
                               return pseudoStyle->pseudoType() == pseudoType;
                           });

    if (it != styles->end()) {
        return *it;
    } else {
        return nullptr;
    }
}

ComputedStyle* ComputedStyle::addCachedPseudoStyle(ComputedStyle* pseudoStyle)
{
    if (!pseudoStyle) {
        return nullptr;
    }

    STARFISH_ASSERT(pseudoStyle->pseudoType() >
                    PseudoElementType::PseudoElementNone);

    m_rareComputedStyleData.ensureCachedPsuedoStyles()->push_back(pseudoStyle);
    return pseudoStyle;
}

void ComputedStyle::removeCachedPseudoStyle(PseudoElementType pid)
{
    GCVector<ComputedStyle*>* styles = cachedPseudoStyles();
    if (!styles) {
        return;
    }

    styles->erase(std::remove_if(styles->begin(), styles->end(),
                                 [&pid](ComputedStyle* pseudoStyle) {
                                     return pseudoStyle->pseudoType() == pid;
                                 }),
                  styles->end());
}

ComputedStyle* ComputedStyle::pseudoStyle(Element* containerElement,
                                          PseudoElementType pseudoType,
                                          ComputedStyle* stickyInheritFrom,
                                          ComputedStyle* oldPseudoStyleIfHas,
                                          Optional<StyleResolveContext*> ctx)
{
    if (!seenPseudoElement(pseudoType)) {
        return nullptr;
    }

    ComputedStyle* cs = cachedPseudoStyle(pseudoType);
    if (!cs) {
        cs = ComputedStyle::pseudoStyleForElementInternal(
            containerElement, pseudoType,
            stickyInheritFrom ? stickyInheritFrom : this, oldPseudoStyleIfHas,
            ctx);
        if (!cs) {
            clearSeenPseudoElement(pseudoType);
            return nullptr;
        }
        addCachedPseudoStyle(cs);

        m_styleDamageSource = (StyleResolver::StyleDamageSource)(
            m_styleDamageSource | cs->m_styleDamageSource);
    }
    return cs;
}

ComputedStyle* ComputedStyle::pseudoStyleForElementInternal(
    Node* parent, PseudoElementType pseudoId, ComputedStyle* parentStyle,
    ComputedStyle* oldPseudoStyleIfHas, Optional<StyleResolveContext*> ctx)
{
    STARFISH_ASSERT(pseudoId != PseudoElementType::PseudoElementNone);
    STARFISH_ASSERT(parentStyle);

    ComputedStyle* style;
    if (ctx) {
        style = new (ctx->allocateComputedStyle()) ComputedStyle(parentStyle);
    } else {
        style = new ComputedStyle(parentStyle);
    }

    StyleResolveContext* resolveContext;

    if (ctx) {
        resolveContext = ctx.value();
    } else {
        resolveContext = new (alloca(sizeof(StyleResolveContext)))
            StyleResolveContext(parent);
    }

    parent->styleResolver().matchAllRules(*resolveContext, parent->asElement(),
                                          style, parentStyle, pseudoId);
    if (style->pseudoType() != pseudoId) {
        // The rules that select it are in @container rules that do not apply.
        if (!ctx) {
            resolveContext->~StyleResolveContext();
        }
        return nullptr;
    }
    Length fontSize = style->fontSize();
    fontSize.changeToFixedIfNeeded(
        parentStyle->fontSize(),
        parent->document()->rootElement()->style()->fontSize(),
        parentStyle->font(), parent->window()->innerWidth(),
        parent->window()->innerHeight(), style);
    style->setFontSize(fontSize);

    // TODO: Set the proper style according to the type of pseudo-elements
    if (pseudoId == PseudoElementType::PseudoElementFirstLetter) {
        style->setDisplay(DisplayValue::InlineDisplayValue);
        style->setPosition(PositionValue::StaticPositionValue);
    }
    style->loadResources(parent, oldPseudoStyleIfHas);
    style->arrangeStyleValues(parentStyle, parent);

    if (!ctx) {
        resolveContext->~StyleResolveContext();
    }

    return style;
}

bool ComputedStyle::isFourSideBorderStyleValueSolid()
{
    if (!hasRareComputeStyleData()) {
        return false;
    }

    BorderData* border = m_rareComputedStyleData.border();
    if (border) {
        BorderData* b = border;
        return (b->top().style() == BorderStyleValue::SolidBorderStyleValue) &&
               (b->bottom().style() ==
                BorderStyleValue::SolidBorderStyleValue) &&
               (b->left().style() == BorderStyleValue::SolidBorderStyleValue) &&
               (b->right().style() == BorderStyleValue::SolidBorderStyleValue);
    }

    return false;
}

void ComputedStyle::applyFlowRelativeBlockProperties()
{
    // TODO: If 'writing-mode' is supported, the padding/margin value must be
    // updated using this property.

    // margin-block
    FlowRelativeLengthBlockData marginStart = marginBlockStart();
    FlowRelativeLengthBlockData marginEnd = marginBlockEnd();
    if (marginStart.legnth().hasValue() &&
        !marginStart.isCorrespondingTopSet()) {
        setMarginTop(marginStart.legnth().getValue());
    }
    if (marginEnd.legnth().hasValue() &&
        !marginEnd.isCorrespondingBottomSet()) {
        setMarginBottom(marginEnd.legnth().getValue());
    }

    // border-block
    // border-block-start
    FlowRelativeBorderBlockData borderStart = borderBlockStart();
    if (borderStart.hasColor() && !borderStart.isCorrespondingTopSpecifiedLater(
                                      BorderValueKind::kColor)) {
        setBorderTopColor(borderStart.borderValue().color());
    } else if (!borderStart.hasColor() &&
               !borderStart.isCorrespondingTopSpecifiedLater(
                   BorderValueKind::kColor) &&
               borderStart.isFromShorthand()) {
        // If there is no color in the result interpreted from the long hand.
        // Inherits color.
        setBorderTopColor(color());
    }

    if (borderStart.hasStlye() && !borderStart.isCorrespondingTopSpecifiedLater(
                                      BorderValueKind::kStyle)) {
        setBorderTopStyle(borderStart.borderValue().style());
    }

    if (border().top().hasBorderStyle()) {
        if (borderStart.hasWidth() &&
            !borderStart.isCorrespondingTopSpecifiedLater(
                BorderValueKind::kWidth)) {
            setBorderTopWidth(borderStart.borderValue().width());
        }
    }

    // border-block-end
    FlowRelativeBorderBlockData borderEnd = borderBlockEnd();
    if (borderEnd.hasColor() && !borderEnd.isCorrespondingBottomSpecifiedLater(
                                    BorderValueKind::kColor)) {
        setBorderBottomColor(borderEnd.borderValue().color());
    } else if (!borderEnd.hasColor() &&
               !borderEnd.isCorrespondingBottomSpecifiedLater(
                   BorderValueKind::kColor) &&
               borderEnd.isFromShorthand()) {
        // If there is no color in the result interpreted from the long hand.
        // Inherits color.
        setBorderBottomColor(color());
    }

    if (borderEnd.hasStlye() && !borderEnd.isCorrespondingBottomSpecifiedLater(
                                    BorderValueKind::kStyle)) {
        setBorderBottomStyle(borderEnd.borderValue().style());
    }

    if (border().bottom().hasBorderStyle()) {
        if (borderEnd.hasWidth() &&
            !borderEnd.isCorrespondingBottomSpecifiedLater(
                BorderValueKind::kWidth)) {
            setBorderBottomWidth(borderEnd.borderValue().width());
        }
    }

    FlowRelativeLengthBlockData paddingStart = paddingBlockStart();
    FlowRelativeLengthBlockData paddingEnd = paddingBlockEnd();
    if (paddingStart.legnth().hasValue() &&
        !paddingStart.isCorrespondingTopSet()) {
        setPaddingTop(paddingStart.legnth().getValue());
    }
    if (paddingEnd.legnth().hasValue() &&
        !paddingEnd.isCorrespondingBottomSet()) {
        setPaddingBottom(paddingEnd.legnth().getValue());
    }
}

void ComputedStyle::applyFlowRelativeInlineProperties()
{
    // TODO: If 'writing-mode' is supported, the padding/margin value must be
    // updated using this property as well as 'direction' property.

    FlowRelativeLengthInlineData margineEnd = marginInlineEnd();
    FlowRelativeLengthInlineData margineStart = marginInlineStart();
    FlowRelativeLengthInlineData paddingEnd = paddingInlineEnd();
    FlowRelativeLengthInlineData paddingStart = paddingInlineStart();
    FlowRelativeBorderInlineData borderStart = borderInlineStart();
    FlowRelativeBorderInlineData borderEnd = borderInlineEnd();

    if (direction() == DirectionValue::LtrDirectionValue) {
        // margin-inline
        if (margineStart.legnth().hasValue() &&
            !margineStart.isCorrespondingLeftSet()) {
            setMarginLeft(margineStart.legnth().getValue());
        }
        if (margineEnd.legnth().hasValue() &&
            !margineEnd.isCorrespondingRightSet()) {
            setMarginRight(margineEnd.legnth().getValue());
        }

        // padding-inline
        if (paddingStart.legnth().hasValue() &&
            !paddingStart.isCorrespondingLeftSet()) {
            setPaddingLeft(paddingStart.legnth().getValue());
        }
        if (paddingEnd.legnth().hasValue() &&
            !paddingEnd.isCorrespondingRightSet()) {
            setPaddingRight(paddingEnd.legnth().getValue());
        }

        // border-inline
        // border-inline-start
        if (borderStart.hasColor() &&
            !borderStart.isCorrespondingLeftSpecifiedLater(
                BorderValueKind::kColor)) {
            setBorderLeftColor(borderStart.borderValue().color());
        } else if (!borderStart.hasColor() &&
                   !borderStart.isCorrespondingLeftSpecifiedLater(
                       BorderValueKind::kColor) &&
                   borderStart.isFromShorthand()) {
            // If there is no color in the result interpreted from the long
            // hand. Inherits color.
            setBorderLeftColor(color());
        }

        if (borderStart.hasStlye() &&
            !borderStart.isCorrespondingLeftSpecifiedLater(
                BorderValueKind::kStyle)) {
            setBorderLeftStyle(borderStart.borderValue().style());
        }

        if (border().left().hasBorderStyle()) {
            if (borderStart.hasWidth() &&
                !borderStart.isCorrespondingLeftSpecifiedLater(
                    BorderValueKind::kWidth)) {
                setBorderLeftWidth(borderStart.borderValue().width());
            }
        }

        // border-inline-end
        if (borderEnd.hasColor() &&
            !borderEnd.isCorrespondingRightSpecifiedLater(
                BorderValueKind::kColor)) {
            setBorderRightColor(borderEnd.borderValue().color());
        } else if (!borderEnd.hasColor() &&
                   !borderEnd.isCorrespondingRightSpecifiedLater(
                       BorderValueKind::kColor) &&
                   borderEnd.isFromShorthand()) {
            // If there is no color in the result interpreted from the long
            // hand. Inherits color.
            setBorderRightColor(color());
        }

        if (borderEnd.hasStlye() &&
            !borderEnd.isCorrespondingRightSpecifiedLater(
                BorderValueKind::kStyle)) {
            setBorderRightStyle(borderEnd.borderValue().style());
        }

        if (border().right().hasBorderStyle()) {
            if (borderEnd.hasWidth() &&
                !borderEnd.isCorrespondingRightSpecifiedLater(
                    BorderValueKind::kWidth)) {
                setBorderRightWidth(borderEnd.borderValue().width());
            }
        }
    } else {
        // margin-inline
        if (margineStart.legnth().hasValue() &&
            !margineStart.isCorrespondingRightSet()) {
            setMarginRight(margineStart.legnth().getValue());
        }
        if (margineEnd.legnth().hasValue() &&
            !margineEnd.isCorrespondingLeftSet()) {
            setMarginLeft(margineEnd.legnth().getValue());
        }

        // padding-inline
        if (paddingStart.legnth().hasValue() &&
            !paddingStart.isCorrespondingRightSet()) {
            setPaddingRight(paddingStart.legnth().getValue());
        }

        if (paddingEnd.legnth().hasValue() &&
            !paddingEnd.isCorrespondingLeftSet()) {
            setPaddingLeft(paddingEnd.legnth().getValue());
        }

        // border-inline
        // border-inline-start
        if (borderStart.hasColor() &&
            !borderStart.isCorrespondingRightSpecifiedLater(
                BorderValueKind::kColor)) {
            setBorderRightColor(borderStart.borderValue().color());
        } else if (!borderStart.hasColor() &&
                   !borderStart.isCorrespondingRightSpecifiedLater(
                       BorderValueKind::kColor) &&
                   borderStart.isFromShorthand()) {
            // If there is no color in the result interpreted from the long
            // hand. Inherits color.
            setBorderRightColor(color());
        }

        if (borderStart.hasStlye() &&
            !borderStart.isCorrespondingRightSpecifiedLater(
                BorderValueKind::kStyle)) {
            setBorderRightStyle(borderStart.borderValue().style());
        }

        if (border().right().hasBorderStyle()) {
            if (borderStart.hasWidth() &&
                !borderStart.isCorrespondingRightSpecifiedLater(
                    BorderValueKind::kWidth)) {
                setBorderRightWidth(borderStart.borderValue().width());
            }
        }

        // border-inline-end
        if (borderEnd.hasColor() &&
            !borderEnd.isCorrespondingLeftSpecifiedLater(
                BorderValueKind::kColor)) {
            setBorderLeftColor(borderEnd.borderValue().color());
        } else if (!borderEnd.hasColor() &&
                   !borderEnd.isCorrespondingLeftSpecifiedLater(
                       BorderValueKind::kColor) &&
                   borderEnd.isFromShorthand()) {
            // If there is no color in the result interpreted from the long
            // hand. Inherits color.
            setBorderLeftColor(color());
        }

        if (borderEnd.hasStlye() &&
            !borderEnd.isCorrespondingLeftSpecifiedLater(
                BorderValueKind::kStyle)) {
            setBorderLeftStyle(borderEnd.borderValue().style());
        }

        if (border().left().hasBorderStyle()) {
            if (borderEnd.hasWidth() &&
                !borderEnd.isCorrespondingLeftSpecifiedLater(
                    BorderValueKind::kWidth)) {
                setBorderLeftWidth(borderEnd.borderValue().width());
            }
        }
    }
}

#undef _DAMAGED_KEYS
#undef NEED_TRANSITION
#undef RETURN_NEED_TRANSITION
} // namespace Starfish
