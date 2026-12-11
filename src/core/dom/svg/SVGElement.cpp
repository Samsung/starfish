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

#include "StarfishConfig.h"
#include "Starfish.h"
#include "core/page/BrowsingContext.h"
#include "core/dom/Document.h"
#include "core/dom/parser/HTMLParserIdioms.h"
#include "core/dom/svg/SVGElement.h"
#include "core/dom/svg/SVGSVGElement.h"
#include "core/dom/svg/SVGUseElement.h"
#include "core/dom/svg/SVGAnimateElement.h"
#include "core/dom/Traverse.h"
#include "core/style/CSSParser.h"
#include "core/style/CSSStyleDeclaration.h"
#include "core/style/FilterFunctions.h"
#include "core/animation/AnimationTask.h"

namespace Starfish {

SVGAnimatedLength* SVGElement::createAnimatedLength(
    const QualifiedName& attribute, Optional<SVGLength::UnitType> unit,
    float defaultValue)
{
    auto* base =
        unit ? new SVGLength(this, attribute, unit.value(), defaultValue)
             : new SVGLength(this, attribute);
    auto* animated = new SVGLength(this, attribute, base);
    return new SVGAnimatedLength(document(), base, animated);
}

SVGElement::SVGElement(Document* document, const QualifiedName& qname)
    : Element(document, qname)
    , m_preserveAspectRatioAlign(
          NativeImageData::PreserveAspectRatioAlign::None)
    , m_preserveAspectRatioMeetOrSlice(
          NativeImageData::PreserveAspectRatioMeetOrSlice::Meet)
{
    STARFISH_ASSERT(namespaceURI().hasValue());
    STARFISH_ASSERT(name().hasSameNamespaceURI(SVG_NAMESPACE));
}

void* SVGElement::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(SVGElement));
    bool& typeInited = GCDescriptorCache<SVGElement>::inited;
    GC_descr& descr = GCDescriptorCache<SVGElement>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(SVGElement)] = { 0 };
        SVGElement::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(SVGElement));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

void SVGElement::computeAttributeChangeDamage(AtomicString name)
{
    StaticStrings* ss = starfish()->staticStrings();

    if (needsGeometryAttributes()) {
        if (ss->m_x == name) {
            setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
            setNeedsLayout();
        } else if (ss->m_y == name) {
            setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
            setNeedsLayout();
        } else if (ss->m_x1 == name) {
            setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
            setNeedsLayout();
        } else if (ss->m_y1 == name) {
            setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
            setNeedsLayout();
        } else if (ss->m_x2 == name) {
            setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
            setNeedsLayout();
        } else if (ss->m_y2 == name) {
            setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
            setNeedsLayout();
        }
    }

    if (needsSizingAttributes()) {
        if (ss->m_width == name) {
            setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
            setNeedsLayout();
        } else if (ss->m_height == name) {
            setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
            setNeedsLayout();
        }
    }

    if (needsFillAttributes()) {
        if (ss->m_fill == name) {
            setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
            setNeedsPainting();
        } else if (ss->m_fillOpacity == name) {
            setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
            setNeedsPainting();
        } else if (ss->m_fillRule == name) {
            setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
            setNeedsPainting();
        }
    }

    if (needsStrokeAttributes()) {
        if (ss->m_stroke == name) {
            setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
            setNeedsPainting();
        } else if (ss->m_strokeWidth == name) {
            setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
            setNeedsLayout();
            setNeedsPainting();
        } else if (ss->m_strokeLineCap == name) {
            setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
            setNeedsLayout();
            setNeedsPainting();
        } else if (ss->m_strokeLineJoin == name) {
            setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
            setNeedsLayout();
            setNeedsPainting();
        } else if (ss->m_strokeOpacity == name) {
            setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
            setNeedsPainting();
        } else if (ss->m_strokeDasharray == name) {
            setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
            setNeedsPainting();
        } else if (ss->m_strokeDashoffset == name) {
            setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
            setNeedsPainting();
        }
    }

    if (needsTransparentAttributes()) {
        if (ss->m_opacity == name) {
            setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
            setNeedsPainting();
        }
    }

    if (needsClipPathAttributes()) {
        if (ss->m_clipPath == name) {
            setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
            setNeedsPainting();
        }
    }

    if (isRenderableElement()) {
        if (ss->m_display == name) {
            setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
            setNeedsPainting();
        }
    }

    {
        if (ss->m_mask == name || ss->m_maskType == name) {
            setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
            setNeedsPainting();
        }
    }

    {
        if (ss->m_filter == name) {
            setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
            setNeedsPainting();
        }
    }

    if (needsTransformAttributes()) {
        if (ss->m_transform == name || ss->m_transformOrigin == name) {
            setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
            setNeedsLayout();
            Traverse::traverseIncludingShadowDOM(
                this, [](Node* nd) { nd->setNeedsPainting(); });
        }
    }

    // if this element decendent of mask or clip-path element
    if (isInDocumentScopeAndDocumentParticipateInRendering()) {
        auto p = parentElement();
        while (p) {
            if (p->isSVGSVGElement()) {
                break;
            }
            if (p->isSVGMaskElement() || p->isSVGClipPathElement()) {
                p->asSVGElement()->attributeOfPaintServerLikeUpdated(true);
            }
            p = p->parentElement();
        }
    }
}

void SVGElement::didAttributeChanged(QualifiedName name, Optional<String*> old,
                                     String* value, bool attributeCreated,
                                     bool attributeRemoved)
{
    Element::didAttributeChanged(name, old, value, attributeCreated,
                                 attributeRemoved);

    if (!old || !old->equals(value)) {
        computeAttributeChangeDamage(name.localNameAtomic());
    }

    StaticStrings* ss = starfish()->staticStrings();

    if (name == ss->m_onload) {
        setAttributeEventListener(ss->m_load, value, this);
    } else if (name == ss->m_onerror) {
        setAttributeEventListener(ss->m_error, value, this);
    }

    // SVG 2 Linking allows either href or the legacy XLink href on <a>.
    if ((attributeCreated || attributeRemoved) &&
        name.equalsLocalName(ss->m_href) &&
        this->name().equalsLocalName(ss->m_aTagName) &&
        (name.equalsNamespace(ss->m_href) ||
         name.equalsNamespace(ss->m_xlinkHref))) {
        const auto& otherHref =
            name.equalsNamespace(ss->m_href) ? ss->m_xlinkHref : ss->m_href;
        setState(NodeStateLink,
                 attributeCreated ||
                     hasAttribute(AttributeName(
                         otherHref, AttributeName::MatchNS)) != SIZE_MAX);
    }

    if (isPaintServerLikeElement()) {
        if (ss->m_id == name) {
            if (isInDocumentScopeAndDocumentParticipateInRendering()) {
                if (!attributeRemoved) {
                    document()
                        ->notifyNeedsLayoutOrPaintingToSVGPaintClientElements(
                            Element::atomicId(), true);
                }
                if (!attributeCreated) {
                    document()
                        ->notifyNeedsLayoutOrPaintingToSVGPaintClientElements(
                            AtomicString::createAtomicString(starfish(),
                                                             old.value()),
                            true);
                }
            }
        }
    }

    if (needsPreserveAspectRatioValue()) {
        if (ss->m_preserveAspectRatio == name) {
            GCVector<StringView> result;
            StringUtils::tokenize(value, " ", 1, result);

            StringView align;
            StringView meetOrSlice;

            if (result.size() > 1) {
                align = result.at(0);
                meetOrSlice = result.at(1);
            } else if (result.size()) {
                align = result.at(0);
            }

#define SET_PARV(name)                                      \
    else if (align.equals(#name))                           \
    {                                                       \
        m_preserveAspectRatioAlign = NativeImageData::name; \
    }

            if (align.equals("none")) {
                m_preserveAspectRatioAlign = NativeImageData::None;
            }
            SET_PARV(xMinYMin)
            SET_PARV(xMidYMin)
            SET_PARV(xMaxYMin)
            SET_PARV(xMinYMid)
            SET_PARV(xMidYMid)
            SET_PARV(xMaxYMid)
            SET_PARV(xMinYMax)
            SET_PARV(xMidYMax)
            SET_PARV(xMaxYMax)
            else
            {
                STARFISH_UNSUPPORTED("Unsupported svg attribute align value %s",
                                     align.toUTF8NonGCString().data());
            }
#undef SET_PARV

            if (meetOrSlice.equals("meet") || meetOrSlice.isEmpty()) {
                m_preserveAspectRatioMeetOrSlice = NativeImageData::Meet;
            } else if (meetOrSlice.equals("slice")) {
                m_preserveAspectRatioMeetOrSlice = NativeImageData::Slice;
            }
        }
    }
}

void SVGElement::didNodeInserted(Node* parent, Node* newChild)
{
    Element::didNodeInserted(parent, newChild);
}

void SVGElement::didNodeRemoved(Node* parent, Node* oldChild)
{
    Element::didNodeRemoved(parent, oldChild);
    if (isInDocumentScopeAndDocumentParticipateInRendering()) {
        parent->setNeedsFrameTreeBuild();
        auto owner = ownerSVGElement();
        if (owner && owner->isSVGSVGElement()) {
            const auto& s = owner->asSVGSVGElement()->useElementsPair();
            for (auto e : s) {
                if (e.first->asNode() == parent ||
                    e.first->asNode() == oldChild ||
                    e.second->asNode() == parent ||
                    e.second->asNode() == oldChild) {
                    parent->setNeedsStyleRecalc();
                    break;
                }
            }
        }
    }
}

void SVGElement::didNodeRemovedFromDocumentTree()
{
    Element::didNodeRemovedFromDocumentTree();

    if (isPaintServerLikeElement()) {
        if (atomicId().string()->length()) {
            document()->notifyNeedsLayoutOrPaintingToSVGPaintClientElements(
                atomicId(), true);
        }
    }
    document()->removeSVGPaintClientElement(this);
}

String* SVGElement::xmlbase()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_xmlBase);
}

void SVGElement::setXmlbase(String* str)
{
    setAttribute(starfish()->staticStrings()->m_xmlBase, str);
}

Optional<SVGElement*> SVGElement::ownerSVGElement()
{
    // The nearest ancestor ‘svg’ element. Null if the given element is the
    // outermost svg element.

    if (isSVGSVGElement()) {
        return nullptr;
    }

    Element* e = this;
    while (e && !e->isSVGSVGElement()) {
        if (e->isShadowRoot()) {
            e = e->asShadowRoot()->host();
        } else if (e->parentNode() && e->parentNode()->isShadowRoot()) {
            e = e->parentNode()->asShadowRoot()->host();
        } else {
            e = e->parentElement();
        }
    }

    return (SVGElement*)e;
}

Optional<SVGElement*> SVGElement::viewportElement()
{
    // The element which established the current viewport. Often, the nearest
    // ancestor ‘svg’ element. Null if the given element is the outermost svg
    // element.
    return ownerSVGElement();
}

void SVGElement::appendPresentationLength(
    CSSStyleValuePairVectorHolder& values, const QualifiedName& name,
    CSSStyleValuePair::KeyKind key,
    Optional<const MutablePropertyValueList*> customs)
{
    auto animated = animatedAttributeAsStyleValue(name.localNameAtomic());
    if (animated) {
        animated.value().setKeyKind(key);
        values.push_back(animated.value());
        return;
    }
    String* value = getAttributeOrVarReferencedValue(name, customs);
    if (value->isEmpty()) {
        return;
    }
    CSSStyleValuePair pair;
    pair.setKeyKind(key);
    pair.setValueKind(CSSStyleValuePair::Length);
    auto text = value->toUTF8NonGCString();
    if (CSSPropertyParser::parseLength(text.data(),
                                       CSSPropertyParser::AllowPercent |
                                           CSSPropertyParser::AllowWithoutUnit |
                                           CSSPropertyParser::AllowNegative,
                                       &pair)) {
        values.push_back(pair);
    }
}

void SVGElement::styleForPresentationAttribute(
    CSSStyleValuePairVectorHolder& cssValues, MatchedStyleRules<>& matchedRules,
    Optional<const MutablePropertyValueList*> cssCustomValues)
{
    Element::styleForPresentationAttribute(cssValues, matchedRules,
                                           cssCustomValues);

    // execute ActiveSVG AnimationTasks
    if (m_animatedAttributes) {
        for (auto e : *m_animatedAttributes) {
            auto task = std::get<3>(e);
            if (!task->isInDelayedTime()) {
                auto tick =
                    document()->browsingContext()->styleResolveStartTick();
                ComputedStyle dummy(document()->style());
                task->step(tick, &dummy);
                if (task->didReachedToEnd()) {
                    if (!std::isinf(task->iterationCount()) &&
                        task->iterationStart() <= 1 &&
                        task->fillMode() == AnimationFillModeValue::Forwards) {
                        task->setForwardsFillModeState(tick);
                    }
                }
                double f = task->fraction(tick);
                task->execute(task->computeProgress(f));
            }
        }
    }

    CSSStyleValuePair pair;

    if (needsGeometryAttributes()) {
        STARFISH_SVG_PRESENTATION_ATTRIBUTE_LENGTH(x, X, cssCustomValues);
        STARFISH_SVG_PRESENTATION_ATTRIBUTE_LENGTH(y, Y, cssCustomValues);
        STARFISH_SVG_PRESENTATION_ATTRIBUTE_LENGTH(x1, X1, cssCustomValues);
        STARFISH_SVG_PRESENTATION_ATTRIBUTE_LENGTH(y1, Y1, cssCustomValues);
        STARFISH_SVG_PRESENTATION_ATTRIBUTE_LENGTH(x2, X2, cssCustomValues);
        STARFISH_SVG_PRESENTATION_ATTRIBUTE_LENGTH(y2, Y2, cssCustomValues);
        STARFISH_SVG_PRESENTATION_ATTRIBUTE_LENGTH(width, Width,
                                                   cssCustomValues);
        STARFISH_SVG_PRESENTATION_ATTRIBUTE_LENGTH(height, Height,
                                                   cssCustomValues);
    }

    auto appendProperty = [&](const QualifiedName& name,
                              CSSStyleValuePair::KeyKind key) NEVER_INLINE {
        auto animated = animatedAttributeAsStyleValue(name.localNameAtomic());
        if (animated) {
            animated.value().setKeyKind(key);
            cssValues.push_back(animated.value());
            return;
        }
        String* value = getAttributeOrVarReferencedValue(name.localNameAtomic(),
                                                         cssCustomValues);
        if (value->isEmpty()) {
            return;
        }
        pair.setKeyKind(key);
        auto text = value->toUTF8NonGCString();
        CSSTokenVector tokens;
        CSSStyleDeclaration::tokenizeCSSValue(tokens, text.data(),
                                              text.length());
        if (pair.updateValueForAttributeBasic(document(), key, tokens)) {
            cssValues.push_back(pair);
        }
    };
#define UPDATE_SVG_PRESENTATION_ATTRIBUTE(name, key) \
    appendProperty(staticStrings()->m_##name, CSSStyleValuePair::key)

    if (needsFillAttributes()) {
        UPDATE_SVG_PRESENTATION_ATTRIBUTE(fill, Fill);
        UPDATE_SVG_PRESENTATION_ATTRIBUTE(fillRule, FillRule);
        UPDATE_SVG_PRESENTATION_ATTRIBUTE(fillOpacity, FillOpacity);
    }

    if (needsStrokeAttributes()) {
        UPDATE_SVG_PRESENTATION_ATTRIBUTE(stroke, Stroke);
        UPDATE_SVG_PRESENTATION_ATTRIBUTE(strokeWidth, StrokeWidth);
        UPDATE_SVG_PRESENTATION_ATTRIBUTE(strokeOpacity, StrokeOpacity);
        UPDATE_SVG_PRESENTATION_ATTRIBUTE(strokeLineCap, StrokeLineCap);
        UPDATE_SVG_PRESENTATION_ATTRIBUTE(strokeLineJoin, StrokeLineJoin);
        UPDATE_SVG_PRESENTATION_ATTRIBUTE(strokeMiterLimit, StrokeMiterLimit);
        UPDATE_SVG_PRESENTATION_ATTRIBUTE(strokeDasharray, StrokeDasharray);
        UPDATE_SVG_PRESENTATION_ATTRIBUTE(strokeDashoffset, StrokeDashoffset);
    }

    if (needsTransparentAttributes()) {
        UPDATE_SVG_PRESENTATION_ATTRIBUTE(opacity, Opacity);
    }

    if (needsTransformAttributes()) {
        String* transform = getAttributeOrVarReferencedValue(
            starfish()->staticStrings()->m_transform, cssCustomValues);
        if (transform->length()) {
            pair.setKeyKind(CSSStyleValuePair::Transform);

            auto str = transform->toUTF8NonGCString();
            CSSTokenVector tokens;
            CSSStyleDeclaration::tokenizeCSSValue(tokens, str.data(),
                                                  str.length());
            if (pair.updateValueTransform(tokens, true)) {
                cssValues.push_back(pair);
            }
        }
        UPDATE_SVG_PRESENTATION_ATTRIBUTE(transformOrigin, TransformOrigin);
    }

    if (needsClipPathAttributes()) {
        UPDATE_SVG_PRESENTATION_ATTRIBUTE(clipPath, ClipPath);
    }

    if (isRenderableElement()) {
        // The display property only applies to renderable elements.
        UPDATE_SVG_PRESENTATION_ATTRIBUTE(display, Display);
    }

    // https://www.w3.org/TR/SVG11/masking.html#MaskProperty
    {
        // Value:  <funciri> | none | inherit
        // <FuncIRI> : Functional notation for an IRI: "url(" <IRI> ")".
        String* maskStr = getAttributeOrVarReferencedValue(
            starfish()->staticStrings()->m_mask, cssCustomValues);
        if (!maskStr->isEmpty()) {
            pair.setKeyKind(CSSStyleValuePair::MaskImage);

            auto str = maskStr->toUTF8NonGCString();
            CSSTokenVector tokens;
            CSSStyleDeclaration::tokenizeCSSValue(tokens, str.data(),
                                                  str.length());
            if (pair.updateValueMaskImage(tokens, false)) {
                STARFISH_ASSERT(pair.valueKind() ==
                                CSSStyleValuePair::ValueKind::ValueListKind);
                STARFISH_ASSERT(pair.multiValue()->size() == 1);

                if (pair.multiValue()->at(0).valueKind() ==
                    CSSStyleValuePair::ValueKind::UrlValueKind) {
                    cssValues.push_back(pair);
                }
            }
        }
        UPDATE_SVG_PRESENTATION_ATTRIBUTE(maskType, MaskType);
    }

    UPDATE_SVG_PRESENTATION_ATTRIBUTE(filter, Filter);
#undef UPDATE_SVG_PRESENTATION_ATTRIBUTE
}

int SVGElement::tabIndex()
{
    auto attribute = getAttribute(starfish()->staticStrings()->m_tabindex);
    int value;
    if (attribute && parseHTMLInteger(attribute.value(), value)) {
        return value;
    }
    return localName() == starfish()->staticStrings()->m_aTagName.localName()
               ? 0
               : -1;
}

static Optional<Element*> getElementByURLAndRegisterUsageToDocument(
    SVGElement* e, String* str)
{
    // In case that SVG element is loaded as an image resource through
    // MockHTMLIFrameElement. At this case, we can find baseURI at its
    // referrerURL.
    ResourceURL url(str, e->document()->baseURL()->isDataURL()
                             ? e->document()->referrer()
                             : e->document()->baseURI());
    auto id = url.lookupFragmentId();
    if (id.length()) {
        auto as = AtomicString::createAtomicString(e->starfish(), id);
        e->document()->registerSVGPaintClientElements(as, e);
        return e->document()->getElementById(as);
    }
    return nullptr;
}

Optional<SVGClipPathElement*> SVGElement::clipPathElement()
{
    String* str = style()->clipPath();
    if (!needsClipPathAttributes() || !str->length()) {
        return nullptr;
    }

    auto e = getElementByURLAndRegisterUsageToDocument(this, str);
    if (e && e->isSVGClipPathElement()) {
        return e->asSVGClipPathElement();
    }

    return nullptr;
}

Optional<SVGMaskElement*> SVGElement::maskElement()
{
    if (!hasMask()) {
        return nullptr;
    }

    ImageValue* image = style()->maskImage(0);
    if (image->type() == ImageValueType::ValueType::URL) {
        auto e =
            getElementByURLAndRegisterUsageToDocument(this, image->urlValue());
        if (e && e->isSVGMaskElement()) {
            return e->asSVGMaskElement();
        }
    }

    return nullptr;
}

Optional<SVGFilterElement*> SVGElement::filterElement()
{
    auto f = style()->filter();
    if (f && f->size() == 1 &&
        f->at(0)->type() == FilterFunctionType::SVGUrlFilterFunctionType) {
        String* filterStr =
            reinterpret_cast<SVGUrlFilterFunction*>(f->at(0))->url();
        if (filterStr->isEmpty()) {
            return nullptr;
        }

        auto e = getElementByURLAndRegisterUsageToDocument(this, filterStr);
        if (e && e->isSVGFilterElement()) {
            return e->asSVGFilterElement();
        }
    }
    return nullptr;
}

SVGElement* SVGElement::getSVGElementById(const AtomicString& id)
{
    Node* descendant = Traverse::findDescendant(this, [id](Node* node) {
        if (UNLIKELY(!node->isSVGElement())) {
            return false;
        }

        if (node->asElement()->atomicId() == id) {
            return true;
        }
        return false;
    });

    if (!descendant) {
        return nullptr;
    }

    return descendant->asSVGElement();
}

Optional<SVGElement*> SVGElement::findHrefTarget(String* href)
{
    Optional<ResourceURL*> targetElementURL;
    // In case that SVG element is loaded as an image resource through
    // MockHTMLIFrameElement. At this case, we can find baseURI at its
    // referrerURL.
    if (document()->baseURL()->isDataURL()) {
        targetElementURL = new ResourceURL(href, document()->referrer());
    } else {
        if (href->startsWith("#")) {
            targetElementURL = document()->baseURL()->setHash(href);
        } else {
            targetElementURL = new ResourceURL(href, document()->baseURI());
        }
    }

    if (targetElementURL) {
        String* id = targetElementURL->getFragmentIdValue();
        if (!id->isEmpty()) {
            Element* element = document()->getElementById(id);
            if (element && element->isSVGElement()) {
                return element->asSVGElement();
            }
        }
    }
    return nullptr;
}

void SVGElement::attributeOfPaintServerLikeUpdated(bool alsoNeedsLayout)
{
    STARFISH_ASSERT(isPaintServerLikeElement());
    if (isInDocumentScopeAndDocumentParticipateInRendering()) {
        document()->notifyNeedsLayoutOrPaintingToSVGPaintClientElements(
            Element::atomicId(), alsoNeedsLayout);
    }
}

Optional<CSSStyleValuePair> SVGElement::animatedAttributeAsStyleValue(
    AtomicString s) const
{
    auto aniVal = animatedLengthAttribute(s);
    if (!aniVal) {
        return NullOption;
    }

    CSSStyleValuePair pair;
    if (aniVal.value().isFixed()) {
        pair.setNumberValue(aniVal.value().numberData());
        return pair;
    } else if (aniVal.value().isPercent()) {
        pair.setPercentageValue(aniVal.value().percent());
        return pair;
    }

    auto u8 = aniVal.value().toString()->toUTF8NonGCString();
    if (CSSPropertyParser::parseLength(u8.data(),
                                       CSSPropertyParser::AllowPercent |
                                           CSSPropertyParser::AllowWithoutUnit |
                                           CSSPropertyParser::AllowNegative,
                                       &pair)) {
        return pair;
    }
    return NullOption;
}

} // namespace Starfish
