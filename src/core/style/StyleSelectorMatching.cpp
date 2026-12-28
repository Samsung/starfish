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
#include <climits>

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
#include "core/dom/PseudoElement.h"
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
#include "core/dom/HTMLDialogElement.h"

namespace Starfish {

unsigned CSSSelector::specificityForOneSelector() const
{
    unsigned specificity = 0;

    switch (m_type) {
    case Tag:
    case PseudoElement:
        return specificity + 0x000001;
    case NamespacedTag:
        // A namespaced *universal* selector (local name "*", e.g. `svg|*`)
        // contributes nothing, same as plain Universal below; a namespaced
        // *type* selector (`svg|rect`) counts as one type selector, same as
        // plain Tag above.
        if (asCSSNamespacedTagSelector()->qualifiedName().localName()->equals(
                "*")) {
            return 0;
        }
        return specificity + 0x000001;
    case Id:
        return specificity + 0x010000;
    case Class:
    case PseudoClass: {
        if (UNLIKELY(m_pseudotype == CSSSelector::PseudoType::PseudoHost)) {
            return 0;
        }
        return specificity + 0x000100;
    }
    case CSSSelector::AttributeExact:   // Example: E[foo="bar"]
    case CSSSelector::AttributeSet:     // Example: E[foo]
    case CSSSelector::AttributeHyphen:  // Example: E[foo|="bar"]
    case CSSSelector::AttributeList:    // Example: E[foo~="bar"]
    case CSSSelector::AttributeContain: // css3: E[foo*="bar"]
    case CSSSelector::AttributeBegin:   // css3: E[foo^="bar"]
    case CSSSelector::AttributeEnd:     // css3: E[foo$="bar"]
        return specificity + 0x000100;
    default:
        break;
    }

    return 0;
}

static void appendIdent(StringBuilder& text, String* name)
{
    text.appendString(CSSPropertyParser::serializeIdent(name));
}

// The parser keeps a wildcard as the name "*".
static void appendTypeName(StringBuilder& text, String* name)
{
    if (name->equals("*")) {
        text.appendChar('*');
    } else {
        appendIdent(text, name);
    }
}

// https://drafts.csswg.org/cssom-1/#serializing-selectors
String* CSSSelectorList::selectorText(CSSSelectorList* list, unsigned idx,
                                      String* rightSide)
{
    STARFISH_ASSERT(list != nullptr);
    STARFISH_ASSERT(rightSide != nullptr);

    StringBuilder str;
    CSSSelector* cs = list->at(idx).m_selector;
    STARFISH_ASSERT(cs != nullptr);

    if (cs->type() == CSSSelector::UnKnown) {
        str.appendString(cs->selectorText().string());
    } else if (cs->type() == CSSSelector::Tag ||
               cs->type() == CSSSelector::Universal) {
        appendTypeName(str, cs->selectorText().string());
    } else if (cs->type() == CSSSelector::NamespacedTag) {
        const QualifiedName& name =
            cs->asCSSNamespacedTagSelector()->qualifiedName();
        // Only an explicit prefix (svg|, *|, |) round-trips into the
        // serialization -- one implicitly applied from an in-scope default
        // namespace has no source-level prefix token to reproduce.
        if (name.hasPrefix()) {
            appendTypeName(str, name.prefix().getValue().string());
            str.appendChar('|');
        }
        appendTypeName(str, name.localName());
    }

    while (true) {
        if (cs->type() == CSSSelector::Id) {
            str.appendChar('#');
            appendIdent(str, cs->selectorText().string());
        } else if (cs->type() == CSSSelector::Class) {
            str.appendChar('.');
            appendIdent(str, cs->selectorText().string());
        } else if (cs->type() == CSSSelector::PseudoClass) {
            str.appendChar(':');
            str.appendString(cs->selectorText().string());

            CSSPseudoSelector* pcs = cs->asCSSPseudoSelector();

            switch (pcs->pseudoType()) {
            case CSSSelector::PseudoNthChild:
            case CSSSelector::PseudoNthLastChild:
            case CSSSelector::PseudoNthOfType:
            case CSSSelector::PseudoNthLastOfType: {
                // CSS Syntax §6.2 omits the coefficient 1 and a zero offset.
                int a = pcs->nthAValue();
                int b = pcs->nthBValue();
                if (a) {
                    if (a == -1) {
                        str.appendChar('-');
                    } else if (a != 1) {
                        str.appendString(String::fromInt(a));
                    }
                    str.appendChar('n');
                }
                if (b || !a) {
                    if (a && b > 0) {
                        str.appendChar('+');
                    }
                    str.appendString(String::fromInt(b));
                }

                GCVector<CSSSelectorList*>& args = pcs->selectorArguments();
                for (size_t i = 0; i < args.size(); i++) {
                    if (i) {
                        str.appendString(", ");
                    } else {
                        str.appendString(" of ");
                    }
                    str.appendString(args[i]->selectorText());
                }
                str.appendChar(')');
                break;
            }
            case CSSSelector::PseudoDir:
            case CSSSelector::PseudoLang:
                appendIdent(str, pcs->argument());
                str.appendChar(')');
                break;
            case CSSSelector::PseudoHas:
            case CSSSelector::PseudoNot:
            case CSSSelector::PseudoIs:
            case CSSSelector::PseudoWhere: {
                GCVector<CSSSelectorList*>& args = pcs->selectorArguments();
                for (size_t i = 0; i < args.size(); i++) {
                    if (i > 0) {
                        str.appendString(", ");
                    }
                    if (pcs->pseudoType() == CSSSelector::PseudoHas) {
                        switch (args[i]->back().m_relation) {
                        case CSSSelectorListItem::Child:
                            str.appendString("> ");
                            break;
                        case CSSSelectorListItem::AdjacentSibling:
                            str.appendString("+ ");
                            break;
                        case CSSSelectorListItem::GeneralSibling:
                            str.appendString("~ ");
                            break;
                        default:
                            break;
                        }
                    }
                    str.appendString(args[i]->selectorText());
                }
                str.appendChar(')');
                break;
            }
            case CSSSelector::PseudoHostFunction:
                STARFISH_ASSERT(pcs->selectorArguments().size() == 1);
                str.appendString(pcs->selectorArguments()[0]->selectorText());
                str.appendChar(')');
                break;
            default:
                break;
            }
        } else if (cs->type() == CSSSelector::PseudoElement) {
            str.appendString("::");
            str.appendString(cs->selectorText().string());
            CSSPseudoSelector* pcs = cs->asCSSPseudoSelector();
            if (pcs->pseudoType() == CSSSelector::PseudoSlotted) {
                STARFISH_ASSERT(pcs->selectorArguments().size() == 1);
                str.appendString(pcs->selectorArguments()[0]->selectorText());
                str.appendChar(')');
            }
        } else if (cs->isAttributeSelector()) {
            CSSAttributeSelector* acs = cs->asCSSAttributeSelector();
            str.appendChar('[');
            appendIdent(str, acs->attribute().localName());
            switch (cs->type()) {
            case CSSSelector::AttributeExact:
                str.appendChar('=');
                break;
            case CSSSelector::AttributeSet:
                // set has no operator or value, just the attrName
                str.appendChar(']');
                break;
            case CSSSelector::AttributeList:
                str.appendString("~=");
                break;
            case CSSSelector::AttributeHyphen:
                str.appendString("|=");
                break;
            case CSSSelector::AttributeBegin:
                str.appendString("^=");
                break;
            case CSSSelector::AttributeEnd:
                str.appendString("$=");
                break;
            case CSSSelector::AttributeContain:
                str.appendString("*=");
                break;
            default:
                break;
            }
            if (acs->type() != CSSSelector::AttributeSet) {
                StyleUtil::appendCSSString(str, acs->value());

                if (acs->attributeMatch() == CSSSelector::CaseInsensitive) {
                    str.appendString(" i");
                }
                str.appendChar(']');
            }
        }

        if (list->at(idx).m_relation != CSSSelectorListItem::SubSelector ||
            list->size() == (idx + 1)) {
            break;
        }
        cs = list->at(++idx).m_selector;
    }

    if (list->size() > (idx + 1)) {
        StringBuilder desc;
        switch (list->at(idx).m_relation) {
        case CSSSelectorListItem::Descendant:
            desc.appendString(" ");
            break;
        case CSSSelectorListItem::Child:
            desc.appendString(" > ");
            break;
        case CSSSelectorListItem::AdjacentSibling:
            desc.appendString(" + ");
            break;
        case CSSSelectorListItem::GeneralSibling:
            desc.appendString(" ~ ");
            break;
        case CSSSelectorListItem::SubSelector:
            STARFISH_ASSERT_NOT_REACHED();
            break;
        default:
            str.appendString(rightSide);
            return str.finalize();
        }

        desc.appendString(str.finalize());
        desc.appendString(rightSide);
        return selectorText(list, ++idx, desc.finalize());
    }

    str.appendString(rightSide);
    return str.finalize();
}

String* CSSSelectorList::selectorText()
{
    return selectorText(this, 0, String::emptyString);
}

bool CSSSelector::isSimple(CSSSelectorList* selectorList)
{
    STARFISH_ASSERT(selectorList != nullptr);

    if ((isPseudoSelector() &&
         asCSSPseudoSelector()->selectorArguments().size()) ||
        type() == CSSSelector::PseudoElement) {
        return false;
    }

    if (selectorList->size() == 1) {
        return true;
    }

    return false;
}

bool CSSSelector::isPseudoClassHostFamilySelector()
{
    return m_type == CSSSelector::Type::PseudoClass &&
           (m_pseudotype == CSSSelector::PseudoType::PseudoHost ||
            m_pseudotype == CSSSelector::PseudoType::PseudoHostFunction);
}

bool CSSSelector::isSlottedSelector()
{
    return m_type == CSSSelector::Type::PseudoElement &&
           m_pseudotype == CSSSelector::PseudoType::PseudoSlotted;
}

bool CSSPseudoSelector::matchNth(int count)
{
    if (!nthAValue()) {
        return count == nthBValue();
    }
    if (nthAValue() > 0) {
        if (count < nthBValue()) {
            return false;
        }
        return (count - nthBValue()) % nthAValue() == 0;
    }
    if (count > nthBValue()) {
        return false;
    }
    return (nthBValue() - count) % (-nthAValue()) == 0;
}

CSSSelector::PseudoType CSSPseudoSelector::parsePseudoType(
    Starfish* starfish, AtomicString pseudoName, bool hasArguments)
{
    STARFISH_ASSERT(starfish != nullptr);

    if (pseudoName.isEmptyAtomicString() ||
        !pseudoName.string()->containsOnlyASCIIChars()) {
        return CSSSelector::PseudoNone;
    }
    // WebKit-prefixed alias for :fullscreen. Pages commonly list it alongside
    // :fullscreen (e.g. `el:fullscreen, el:-webkit-full-screen`); without this
    // the unknown pseudo would invalidate the whole selector list and drop the
    // rule.
    if (pseudoName.string()->equalsIgnoreCase("-webkit-full-screen")) {
        return CSSSelector::PseudoType::PseudoFullScreen;
    }
    StaticStrings* sstrs = starfish->staticStrings();
    if (false) {
    }
#define SET_PSEUDO_TYPE(name, nameLower, ...)              \
    else if (pseudoName == sstrs->m_##nameLower##Selector) \
    {                                                      \
        return CSSSelector::PseudoType::Pseudo##name;      \
    }
    STARFISH_ENUM_PSEUDO_SELECTORS(SET_PSEUDO_TYPE)
#undef SET_PSEUDO_TYPE
    else
    {
        return CSSSelector::PseudoNone;
    }
}

void CSSPseudoSelector::updatePseudoType(Starfish* starfish, AtomicString name,
                                         bool hasArguments)
{
    STARFISH_ASSERT(starfish != nullptr);
    m_selectorText = name;
    m_pseudotype = parsePseudoType(starfish, name, hasArguments);

    switch (pseudoType()) {
    case PseudoAfter:
    case PseudoBefore:
    case PseudoFirstLetter:
    case PseudoFirstLine:
        // The spec says some pseudos allow both single and double colons like
        // :before for backwards compatability. Single colon becomes
        // PseudoClass,
        // but should be PseudoElement like double colon.
        if (type() == PseudoClass) {
            m_type = PseudoElement;
        }
        break;
    case PseudoBackdrop:
    case PseudoCue:
    case PseudoGrammarError:
    case PseudoMarker:
    case PseudoPlaceholder:
    case PseudoScrollMarker:
    case PseudoScrollMarkerGroup:
    /*
        case PseudoResizer:
        case PseudoScrollbar:
        case PseudoScrollbarCorner:
        case PseudoScrollbarButton:
        case PseudoScrollbarThumb:
        case PseudoScrollbarTrack:
        case PseudoScrollbarTrackPiece:
    */
    case PseudoSelection:
    case PseudoSpellingError:
    case PseudoSlotted:
        /*
            case PseudoWebKitCustomElement:
            case PseudoContent:
            case PseudoShadow:
        */
        if (type() != PseudoElement) {
            m_pseudotype = PseudoNone;
        }
        break;
    /*
        case PseudoFirstPage:
        case PseudoLeftPage:
        case PseudoRightPage:
            if (type() != PagePseudoClass) {
                setPseudoType(PseudoUnknown);
            }
            break;
    */
    case PseudoActive:
    case PseudoAnyLink:
    /*
        case PseudoAny:
        case PseudoAutofill:
    */
    case PseudoBlank:
    case PseudoChecked:
    // case PseudoCornerPresent:
    case PseudoCurrent:
    /*
        case PseudoDecrement:
    */
    case PseudoDefault:
    case PseudoDefined:
    case PseudoDir:
    case PseudoDisabled:
    /*
        case PseudoDoubleButton:
        case PseudoDrag:
    */
    case PseudoDrop:
    case PseudoEmpty:
    case PseudoEnabled:
    // case PseudoEnd:
    case PseudoFirstChild:
    case PseudoFirstOfType:
    case PseudoFocus:
    case PseudoFocusWithin:
    case PseudoFocusVisible:
    // case PseudoFullPageMedia:
    case PseudoFullScreen:
    // case PseudoFullScreenAncestor:
    case PseudoFuture:

    // case PseudoFutureCue:
    // case PseudoHorizontal:
    case PseudoHost:
    case PseudoHostFunction:
    // case PseudoHostContext:
    case PseudoHover:
    case PseudoInRange:
    /*
        case PseudoIncrement:
    */
    case PseudoIndeterminate:
    case PseudoInvalid:
    case PseudoHas:
    case PseudoIs:
    case PseudoLang:
    case PseudoLastChild:
    case PseudoLastOfType:
    case PseudoLink:
    case PseudoLocalLink:
    case PseudoModal:
    /*
        case PseudoListBox:
        case PseudoNoButton:
    */
    case PseudoNot:
    case PseudoNesting:
    case PseudoNthChild:
    case PseudoNthLastChild:
    case PseudoNthLastOfType:
    case PseudoNthOfType:
    case PseudoOnlyChild:
    case PseudoOnlyOfType:
    case PseudoOptional:
    case PseudoOutOfRange:
    case PseudoPast:
    // case PseudoPastCue:
    case PseudoPaused:
    case PseudoPlaceholderShown:
    case PseudoPlaying:
    case PseudoReadOnly:
    case PseudoReadWrite:
    case PseudoRequired:
    case PseudoRoot:
    case PseudoScope:
    /*
        case PseudoSingleButton:
        case PseudoSpatialNavigationFocus:
        case PseudoStart:
    */
    case PseudoTarget:
    case PseudoTargetCurrent:
    // CSS Overflow 5: :target-current marks the ::scroll-marker whose
    // target is the currently active slide. The engine does not generate
    // marker boxes yet, so nothing can match it; accepting it here keeps
    // `::scroll-marker:target-current` rules from invalidating their
    // selector.
    case PseudoTargetWithin:
    case PseudoNone:
    // case PseudoUnresolved:
    case PseudoUserInvalid:
    case PseudoValid:
    // case PseudoVertical:
    case PseudoVisited:
    case PseudoWhere:
        // case PseudoWindowInactive:
        if (type() != PseudoClass) {
            m_pseudotype = PseudoNone;
        }
        break;
    case PseudoTotalCount:
        break;
    }
}

static bool attributeValueMatches(
    String* attrValue, CSSSelector::Type type, String* selectorValue,
    CSSSelector::AttributeMatchType caseSensitivity)
{
    STARFISH_ASSERT(attrValue != nullptr);
    STARFISH_ASSERT(selectorValue != nullptr);

    // For AttributeSet and AttributeExact attribute selectors, the attribute
    // value can be empty string.
    if (type != CSSSelector::AttributeSet &&
        type != CSSSelector::AttributeExact &&
        attrValue->equals(String::emptyString)) {
        return false;
    }

    switch (type) {
    case CSSSelector::AttributeSet: // Example: E[foo]
        return true;
    case CSSSelector::AttributeExact: // Example: E[foo="bar"]
        if (caseSensitivity) {
            return selectorValue->equals(attrValue);
        }
        return selectorValue->equalsIgnoreCase(attrValue);
    case CSSSelector::AttributeList: // Example: E[foo~="bar"]
    {
        if (selectorValue->equals(String::emptyString) ||
            selectorValue->containsWhitespace()) {
            return false;
        }

        unsigned startSearchAt = 0;
        while (true) {
            size_t foundPos =
                attrValue->find(selectorValue, startSearchAt, caseSensitivity);
            if (foundPos == SIZE_MAX) {
                return false;
            }
            if (!foundPos ||
                String::isASCIISpace(attrValue->charAt(foundPos - 1))) {
                unsigned endStr = foundPos + selectorValue->length();
                if (endStr == attrValue->length() ||
                    String::isASCIISpace(attrValue->charAt(endStr))) {
                    break; // We found a match.
                }
            }

            // No match. Keep looking.
            startSearchAt = foundPos + 1;
        }
        return true;
    }
    case CSSSelector::AttributeHyphen: // Example: E[foo|="bar"]
        if (attrValue->length() < selectorValue->length()) {
            return false;
        }
        if (!attrValue->startsWith(selectorValue, caseSensitivity)) {
            return false;
        }
        // It they start the same, check for exact match or following '-':
        if (attrValue->length() != selectorValue->length() &&
            attrValue->charAt(selectorValue->length()) != '-') {
            return false;
        }
        return true;
    case CSSSelector::AttributeContain: // css3: E[foo*="bar"]
        if (selectorValue->equals(String::emptyString)) {
            return false;
        }
        return attrValue->contains(selectorValue, caseSensitivity);
    case CSSSelector::AttributeBegin: // css3: E[foo^="bar"]
        if (selectorValue->equals(String::emptyString)) {
            return false;
        }
        return attrValue->startsWith(selectorValue, caseSensitivity);
    case CSSSelector::AttributeEnd: // css3: E[foo$="bar"]
        if (selectorValue->equals(String::emptyString)) {
            return false;
        }
        return attrValue->endsWith(selectorValue, caseSensitivity);
    default:
        break;
    }

    STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    return false;
}

bool StyleResolver::anyAttributeMatches(Element* element,
                                        CSSSelector::Type type,
                                        CSSAttributeSelector* selector,
                                        MatchResult& result)
{
    STARFISH_ASSERT(element != nullptr);
    STARFISH_ASSERT(selector != nullptr);

    const QualifiedName& selectorAttr = selector->attribute();
    STARFISH_ASSERT(!(selectorAttr.localName()->equals("*")));

    String* selectorValue = selector->value();

    Optional<String*> refAttr = element->getAttribute(selectorAttr);
    if (!refAttr.hasValue()) {
        return false;
    }

    CSSSelector::AttributeMatchType caseSensitivity =
        selector->attributeMatch();
    if (attributeValueMatches(refAttr.getValue(), type, selectorValue,
                              caseSensitivity)) {
        return true;
    }

    if (caseSensitivity == CSSSelector::CaseInsensitive) {
        if (!selectorAttr.namespaceURI().hasValue() &&
            selectorAttr.namespaceURI().getValue().string()->equals("*")) {
            return false;
        }
    }

    // Legacy dictates that values of some attributes should be compared in
    // a case-insensitive manner regardless of whether the case insensitive
    // flag is set or not.
    bool legacyCaseInsensitive =
        !HTMLDocument::isCaseSensitiveAttribute(m_document, selectorAttr);

    // If case-insensitive, re-check, and count if result differs.
    // See http://code.google.com/p/chromium/issues/detail?id=327060
    if (legacyCaseInsensitive &&
        attributeValueMatches(refAttr.getValue(), type, selectorValue,
                              CSSSelector::CaseInsensitive)) {
        return true;
    }
    if (!selectorAttr.namespaceURI().hasValue() &&
        selectorAttr.namespaceURI().getValue().string()->equals("*")) {
        return false;
    }

    return false;
}

// Selects the query container of a condition among the element and its flat
// tree ancestors.
// https://drafts.csswg.org/css-conditional-5/#container-rule
static bool matchesContainerCondition(const StyleResolveContext& ctx,
                                      Element* element,
                                      const ContainerCondition& condition)
{
    bool hasName = !condition.name.isEmptyAtomicString();
    for (Element* e = element; e; e = e->renderingParentElement()) {
        ComputedStyle* style = ctx.styleOf(e);
        if (!style) {
            continue;
        }
        if (condition.query && !style->isInQueryContainer()) {
            return false;
        }
        if (hasName && !style->hasContainerName(condition.name)) {
            continue;
        }
        if (!condition.query) {
            return true;
        }
        if (condition.query->canQuery(style->containerType())) {
            Optional<QueryContainers*> containers =
                element->document()->queryContainers();
            return containers &&
                   containers->evaluate(e, condition.query.value()) ==
                       QueryResult::True;
        }
    }
    return false;
}

static bool matchesContainerRules(const StyleResolveContext& ctx,
                                  Element* element,
                                  const ContainerRuleChain* chain)
{
    for (; chain; chain = chain->outer.valueOrNull()) {
        const auto& conditions = chain->rule->conditions();
        if (!std::any_of(conditions.begin(), conditions.end(),
                         [&](const ContainerCondition& condition) {
                             return matchesContainerCondition(ctx, element,
                                                              condition);
                         })) {
            return false;
        }
    }
    return true;
}

// Routes an already-matched rule to the style currently being resolved. A rule
// whose subject is a pseudo-element contributes only while that same
// pseudo-element is resolved; otherwise it just records that the pseudo-element
// was seen, which is what makes a ::before/::after box get generated at all.
// A rule without a pseudo-element contributes only to the originating element.
// The promoted :host/::slotted() paths call this too, so that a rule targeting
// the originating element (`::slotted(x) { ... }`) cannot leak into
// `x::before`.
void StyleResolver::addMatchedRuleForPseudoElement(
    const StyleResolveContext& ctx, Element* element,
    const MatchedStyleRule& matchedRule, PseudoElementType rulePseudoType,
    PseudoElementType pseudoElementType, ComputedStyle* ret,
    MatchedStyleRules<>& matchedRules)
{
    Optional<ContainerRuleChain*> containerRules =
        matchedRule.context->containerRules();
    if (UNLIKELY(containerRules.hasValue())) {
        ret->setDependsOnContainerQuery(true);
        // A pseudo-element can query the element it belongs to, except for
        // the scroll marker group of a scroll container. What that element
        // answers is known only once it has its style; the pseudo-element is
        // taken as seen until then.
        bool canQueryElement = rulePseudoType != PseudoElementNone &&
                               rulePseudoType != PseudoElementScrollMarkerGroup;
        if (rulePseudoType == pseudoElementType &&
            !matchesContainerRules(
                ctx,
                canQueryElement ? element : element->renderingParentElement(),
                containerRules.value())) {
            return;
        }
    }

    if (rulePseudoType == PseudoElementType::PseudoElementNone) {
        if (pseudoElementType == PseudoElementType::PseudoElementNone) {
            matchedRules.push_back(matchedRule);
        }
        return;
    }

    if (rulePseudoType == pseudoElementType) {
        ret->setPseudoType(pseudoElementType);
        matchedRules.push_back(matchedRule);
        return;
    }

    if (rulePseudoType == PseudoElementType::PseudoElementFirstLine) {
        ret->m_seenPseudoElementFirstLine = true;
    } else if (rulePseudoType == PseudoElementType::PseudoElementFirstLetter) {
        ret->m_seenPseudoElementFirstLetter = true;
    } else if (rulePseudoType == PseudoElementType::PseudoElementBefore) {
        ret->m_seenPseudoElementBefore |=
            matchedRule.rule->styleDeclaration()->hasCSSValuePair(
                CSSStyleValuePair::KeyKind::Content);
    } else if (rulePseudoType == PseudoElementType::PseudoElementAfter) {
        ret->m_seenPseudoElementAfter |=
            matchedRule.rule->styleDeclaration()->hasCSSValuePair(
                CSSStyleValuePair::KeyKind::Content);
    } else if (rulePseudoType ==
               PseudoElementType::PseudoElementScrollMarkerGroup) {
        // The marker group and the markers are UA-generated, so unlike
        // ::before/::after no content declaration is required to mark them
        // seen.
        ret->m_seenPseudoElementScrollMarkerGroup = true;
    } else if (rulePseudoType == PseudoElementType::PseudoElementScrollMarker) {
        ret->m_seenPseudoElementScrollMarker = true;
    }
}

void StyleResolver::collectMatchingRulesFromAuthorSheet(
    StyleResolveContext& ctx,
    const GCVector<CollectedStyleRule>::iterator& begin,
    const GCVector<CollectedStyleRule>::iterator& end, CSSSelector::Type type,
    Element* element, AtomicString elementName, AtomicString elementId,
    const GCAtomicTightVector<AtomicString>& elementClasses,
    MatchedStyleRules<>& authorRules, ComputedStyle* ret,
    PseudoElementType pseudoElementType)
{
    STARFISH_ASSERT(element != nullptr);
    STARFISH_ASSERT(ret != nullptr);

    bool canUseAncestorSelectorFilter =
        ctx.m_ancestorSelectorFilter->canUseAncestorSelectorFilter(element);

    for (auto it = begin; it != end; ++it) {
        StyleRule* rule = it->first;
        StyleRuleContext* context = it->second;

        if (pseudoElementType == PseudoElementType::PseudoElementNone) {
            if ((type == CSSSelector::Type::Id && rule->isSimpleIDSelector()) ||
                (type == CSSSelector::Type::Class &&
                 rule->isSimpleClassSelector())) {
                addMatchedRuleForPseudoElement(
                    ctx, element, { rule, context, 0 }, PseudoElementNone,
                    pseudoElementType, ret, authorRules);
                continue;
            }
            if (type == CSSSelector::Type::Tag && rule->isSimpleTagSelector()) {
                if (rule->selectorList()[0].m_selector->matchesLocalName(
                        element, elementName)) {
                    addMatchedRuleForPseudoElement(
                        ctx, element, { rule, context, 0 }, PseudoElementNone,
                        pseudoElementType, ret, authorRules);
                }
                continue;
            }
        }

        // A failed outer compound can start matching after a mutation. Trace
        // the selector even on misses so those DOM edges can wake the subject.
        bool trackHas = rule->hasRelationalSelector();
        if (!trackHas && canUseAncestorSelectorFilter &&
            ctx.m_ancestorSelectorFilter->canIgnoreSelector(rule, element)) {
            const CSSSelectorList& selectorList = rule->selectorList();

            for (size_t i = 1; i < selectorList.size(); i++) {
                if (selectorList[i].m_selector->type() == CSSSelector::Class) {
                    ret->setStyleDamageSource(
                        StyleResolver::StyleDamageSource::StyleDamageFromClass);
                } else if (selectorList[i].m_selector->type() ==
                           CSSSelector::Id) {
                    ret->setStyleDamageSource(
                        StyleResolver::StyleDamageSource::StyleDamageFromID);
                }
            }
            continue;
        }

        const CSSSelectorList& selectorList = rule->selectorList();

        MatchResult result(nullptr, trackHas ? element : nullptr);
        if (matchSelector(element, elementName, elementId, elementClasses,
                          selectorList, 0, result) == Match::SelectorMatches) {
            addMatchedRuleForPseudoElement(ctx, element, { rule, context, 0 },
                                           result.pseudoType, pseudoElementType,
                                           ret, authorRules);
        }

        if (result.seenCombinator) {
            ret->setStyleDamageSource(result.styleDamageFrom);
        } else {
            ret->setStyleDamageSource((StyleResolver::StyleDamageSource)(
                result.styleDamageFrom &
                ~StyleResolver::StyleDamageSource::StyleDamageFromDOMTree));
        }
        ret->setStyleDamageSourceNodeStateMap(
            result.styleDamageSourceNodeStateMap);
        ret->setStyleDamageSourceNodeStateDOMTreeMap(
            result.styleDamageSourceNodeStateDOMTreeMap);
    }
}

static bool comparingRules(const MatchedStyleRule& r1,
                           const MatchedStyleRule& r2)
{
    const auto& a = r1.rule;
    const auto& b = r2.rule;

    bool aUA = a->isUARule();
    bool aUB = b->isUARule();

    if (aUA && aUB) {
    } else if (aUA) {
        return true;
    } else if (aUB) {
        return false;
    }

    // https://drafts.csswg.org/css-cascade-5/#cascade-context
    // The outer tree wins for normal declarations.
    if (r1.treeOrder != r2.treeOrder) {
        return r1.treeOrder > r2.treeOrder;
    }

    // https://drafts.csswg.org/css-cascade-5/#cascade-layering
    // The later layer wins for normal declarations.
    unsigned layerOrderA = r1.context->layer()->order();
    unsigned layerOrderB = r2.context->layer()->order();
    if (layerOrderA != layerOrderB) {
        return layerOrderA < layerOrderB;
    }

    unsigned int specificityA = a->selectorList().specificity();
    unsigned int specificityB = b->selectorList().specificity();
    if (specificityA == specificityB) {
        return a->order() < b->order();
    }
    return specificityA < specificityB;
}

template <typename Iter, typename Func>
void sortVector(Iter begin, Iter end, Func matchingRule)
{
    std::stable_sort(begin, end, matchingRule);
}

static CSSStyleValuePair::KeyKind physicalCascadeKey(
    CSSStyleValuePair::KeyKind key, DirectionValue direction)
{
    using Key = CSSStyleValuePair::KeyKind;
    // With horizontal writing mode, each logical property shares its
    // cascade with the physical property it maps to.
    bool rtl = direction == DirectionValue::RtlDirectionValue;
    switch (key) {
    case Key::InlineSize:
        return Key::Width;
    case Key::BlockSize:
        return Key::Height;
    case Key::MinInlineSize:
        return Key::MinWidth;
    case Key::MinBlockSize:
        return Key::MinHeight;
    case Key::MaxInlineSize:
        return Key::MaxWidth;
    case Key::MaxBlockSize:
        return Key::MaxHeight;
#define MAP_SIDES(Prefix, Suffix)                                            \
    case Key::Prefix##BlockStart##Suffix:                                    \
        return Key::Prefix##Top##Suffix;                                     \
    case Key::Prefix##BlockEnd##Suffix:                                      \
        return Key::Prefix##Bottom##Suffix;                                  \
    case Key::Prefix##InlineStart##Suffix:                                   \
        return rtl ? Key::Prefix##Right##Suffix : Key::Prefix##Left##Suffix; \
    case Key::Prefix##InlineEnd##Suffix:                                     \
        return rtl ? Key::Prefix##Left##Suffix : Key::Prefix##Right##Suffix;
        MAP_SIDES(Margin, )
        MAP_SIDES(Padding, )
        MAP_SIDES(Border, Color)
        MAP_SIDES(Border, Style)
        MAP_SIDES(Border, Width)
#undef MAP_SIDES
    default:
        return CSSStyleValuePair::physicalInsetKey(key, direction);
    }
}

void StyleResolver::matchAllRules(StyleResolveContext& ctx, Element* element,
                                  ComputedStyle* ret, ComputedStyle* parent,
                                  PseudoElementType pseudoElementType)
{
    STARFISH_ASSERT(element != nullptr);
    STARFISH_ASSERT(ret != nullptr);
    STARFISH_ASSERT(parent != nullptr);

    AtomicString elementName = element->name().localNameAtomic();
    AtomicString elementId = element->atomicId();
    const GCAtomicTightVector<AtomicString>& elementClasses =
        element->classNames();

    MatchedStyleRules<> matchedRules;

    if (element->hasId()) {
        auto& rules = m_ruleSet->idRules();
        auto iter = rules.find(elementId);
        if (iter != rules.end()) {
            collectMatchingRulesFromAuthorSheet(
                ctx, iter.value().begin(), iter.value().end(),
                CSSSelector::Type::Id, element, elementName, elementId,
                elementClasses, matchedRules, ret, pseudoElementType);
        }
    }

    if (element->hasClass()) {
        auto& rules = m_ruleSet->classRules();
        size_t classLen = elementClasses.size();
        for (unsigned k = 0; k < classLen; k++) {
            auto iter = rules.find(elementClasses[k]);
            if (iter != rules.end()) {
                collectMatchingRulesFromAuthorSheet(
                    ctx, iter.value().begin(), iter.value().end(),
                    CSSSelector::Type::Class, element, elementName, elementId,
                    elementClasses, matchedRules, ret, pseudoElementType);
            }
        }
    }

    {
        // Every type rule is bucketed under its ASCII-lowercased name, which
        // is the whole candidate set for a case-insensitive match; any other
        // element matches only the spelling it carries (see addToRuleSet()).
        AtomicString tagKey = elementName;
        if (element->isHTMLElement() && !element->document()->typeIsXML()) {
            String* lower = elementName.string()->toASCIILower();
            if (lower != elementName.string()) {
                tagKey = AtomicString::createAtomicString(starfish(), lower);
            }
        }
        auto& rules = m_ruleSet->tagRules();
        auto iter = rules.find(tagKey);
        if (iter != rules.end()) {
            collectMatchingRulesFromAuthorSheet(
                ctx, iter.value().begin(), iter.value().end(),
                CSSSelector::Type::Tag, element, elementName, elementId,
                elementClasses, matchedRules, ret, pseudoElementType);
        }
    }

    {
        auto& rules = m_ruleSet->universalRules();
        collectMatchingRulesFromAuthorSheet(
            ctx, rules.begin(), rules.end(), CSSSelector::Type::UnKnown,
            element, elementName, elementId, elementClasses, matchedRules, ret,
            pseudoElementType);
    }

    // Match :host / :host() rules that were promoted from shadow resolvers.
    // Each entry carries the origin host element; only the matching host is
    // considered so that rules from different shadow trees do not cross-apply.
    if (UNLIKELY(m_hasSimplePseudoClassHostSelector) &&
        element->isShadowRootHost()) {
        for (size_t i = 0; i < m_hostScopedRules.size(); i++) {
            const HostScopedRule& hsr = m_hostScopedRules[i];
            if (hsr.host != element) {
                continue;
            }
            bool trackHas = hsr.rule->hasRelationalSelector();
            MatchResult hsrResult(element, trackHas ? element : nullptr);
            if (matchSelector(element, elementName, elementId, elementClasses,
                              hsr.rule->selectorList(), 0,
                              hsrResult) == Match::SelectorMatches) {
                // The shadow tree of the element is the innermost one.
                addMatchedRuleForPseudoElement(
                    ctx, element, { hsr.rule, hsr.context, UINT_MAX },
                    hsrResult.pseudoType, pseudoElementType, ret, matchedRules);
            }
            // Propagate damage-source flags so that attribute/state changes
            // that affect :host() conditions correctly invalidate the cache,
            // mirroring the same propagation done in
            // collectMatchingRulesFromAuthorSheet.
            if (hsrResult.seenCombinator) {
                ret->setStyleDamageSource(hsrResult.styleDamageFrom);
            } else {
                ret->setStyleDamageSource(
                    (StyleDamageSource)(hsrResult.styleDamageFrom &
                                        ~StyleDamageFromDOMTree));
            }
            ret->setStyleDamageSourceNodeStateMap(
                hsrResult.styleDamageSourceNodeStateMap);
            ret->setStyleDamageSourceNodeStateDOMTreeMap(
                hsrResult.styleDamageSourceNodeStateDOMTreeMap);
        }
    }

    // Match ::slotted() rules promoted from shadow resolvers -- the mirror
    // image of the :host block above. `element` here is a slotted node
    // styled by this resolver (see Node::styleResolver); the rules that may
    // apply are found by walking its slot chain.
    // ::slotted() represents the elements assigned *after flattening* to a
    // slot (css-shadow-1 #slotted-pseudo). A shadow tree's <slot> is thus
    // never one of them, but when that <slot> is itself assigned to a slot of
    // a nested shadow tree, the nodes it carries are flattened slottables of
    // the nested slot too, so the nested tree's ::slotted() rules reach them
    // as well. Each tree's rules live in the resolver of its host
    // (hostTreeResolver()), which is not necessarily this one.
    if (UNLIKELY(document()->styleResolver().m_hasSlottedRuleInDocument) &&
        element->isSlotted() && !element->isFlattenedAwaySlot()) {
        Optional<HTMLSlotElement*> slot = element->assignedSlotInternal();
        unsigned treeOrder = 0;
        while (slot) {
            treeOrder++;
            Element* slotHost = slot.value()->parentShadowRoot()->host();
            StyleResolver& treeResolver = slotHost->styleResolver();
            if (treeResolver.m_hasSlottedSelector) {
                for (size_t i = 0; i < treeResolver.m_slottedScopedRules.size();
                     i++) {
                    const SlottedScopedRule& ssr =
                        treeResolver.m_slottedScopedRules[i];
                    if (ssr.host != slotHost) {
                        continue;
                    }
                    bool trackHas = ssr.rule->hasRelationalSelector();
                    if (trackHas) {
                        element->m_hasRelationalStyle = true;
                        Node::recordHasStyleDependency(slot.value(), element);
                    }
                    MatchResult ssrResult(slotHost,
                                          trackHas ? element : nullptr);
                    if (matchSelector(element, elementName, elementId,
                                      elementClasses, ssr.rule->selectorList(),
                                      0, ssrResult) == Match::SelectorMatches) {
                        addMatchedRuleForPseudoElement(
                            ctx, element, { ssr.rule, ssr.context, treeOrder },
                            ssrResult.pseudoType, pseudoElementType, ret,
                            matchedRules);
                    }
                    // Propagate damage-source flags so that
                    // attribute/class/state changes affecting ::slotted()'s
                    // argument or an ancestor combinator correctly invalidate
                    // the cache, mirroring the :host block above.
                    if (ssrResult.seenCombinator) {
                        ret->setStyleDamageSource(ssrResult.styleDamageFrom);
                    } else {
                        ret->setStyleDamageSource(
                            (StyleDamageSource)(ssrResult.styleDamageFrom &
                                                ~StyleDamageFromDOMTree));
                    }
                    ret->setStyleDamageSourceNodeStateMap(
                        ssrResult.styleDamageSourceNodeStateMap);
                    ret->setStyleDamageSourceNodeStateDOMTreeMap(
                        ssrResult.styleDamageSourceNodeStateDOMTreeMap);
                }
            }
            if (slot.value()->isSlotted()) {
                slot = slot.value()->assignedSlotInternal();
            } else {
                slot = NullOption;
            }
        }
    }

    auto begin = &matchedRules[0];
    auto end = matchedRules.data() + matchedRules.size();

    sortVector(begin, end, comparingRules);

    // Gather all css custom properties
    {
        // Custom properties inherit. An element picks up its ancestors' values
        // when a var() is resolved, by walking up from its rendering parent
        // (CSSVariableSyntaxTreeBuilder::generateStyle). A pseudo-element is
        // resolved against its originating element, so that walk skips the
        // originating element's own values; seed them here so the pseudo's own
        // declarations below override them in cascade order.
        if (pseudoElementType != PseudoElementNone) {
            auto inherited = parent->customProperty();
            if (inherited) {
                const auto& properties = inherited.value()->values();
                auto list =
                    ret->rareComputedStyleData()->ensureCustomProperty();
                for (size_t i = 0; i < properties.size(); ++i) {
                    Optional<StyleRuleProperty*> registration =
                        registeredProperty(properties[i].name());
                    if (registration && !registration.value()->inherits()) {
                        continue;
                    }
                    list->setProperty(properties[i].name(),
                                      properties[i].value());
                }
            }
        }
        auto iter = &matchedRules[0];
        while (iter != end) {
            const auto& propertiesList =
                iter->rule->styleDeclaration()->cssCustomValues();
            if (propertiesList) {
                const auto& properties = propertiesList->values();
                auto list =
                    ret->rareComputedStyleData()->ensureCustomProperty();
                for (size_t i = 0; i < properties.size(); ++i) {
                    list->setProperty(properties[i].name(),
                                      properties[i].value());
                }
            }
            iter++;
        }

        if (pseudoElementType == PseudoElementNone &&
            element->inlineStyleWithoutCreation()) {
            auto propertiesList =
                element->inlineStyleWithoutCreation()->cssCustomValues();
            if (propertiesList) {
                const auto& properties = propertiesList->values();
                auto list =
                    ret->rareComputedStyleData()->ensureCustomProperty();
                for (size_t i = 0; i < properties.size(); ++i) {
                    list->setProperty(properties[i].name(),
                                      properties[i].value());
                }
            }
        }

#if defined(STARFISH_ENABLE_ANIMATION)
        // Animated values come after the declared ones in the cascade and
        // feed var() like them (css-cascade-5 #cascade-origin-animation).
        Element* animationTarget = nullptr;
        if (pseudoElementType == PseudoElementNone) {
            animationTarget = element;
        } else if ((pseudoElementType == PseudoElementBefore ||
                    pseudoElementType == PseudoElementAfter) &&
                   element->hasRareMembers() &&
                   element->rareMembers()->m_pseudoElementMap) {
            animationTarget =
                element->rareMembers()->m_pseudoElementMap->pseudoElement(
                    pseudoElementType);
        }
        if (animationTarget && animationTarget->style() &&
            animationTarget->style()->animation()) {
            element->document()
                ->animationExecutor()
                ->applyCustomPropertyAnimations(animationTarget,
                                                element->document()
                                                    ->browsingContext()
                                                    ->styleResolveStartTick(),
                                                ret);
        }
#endif
    }

    // Make the resolver's var() lookup list exactly this style's own custom
    // properties. A style with none must clear it: the list otherwise stays
    // whatever the previously resolved style set (a ::after resolved right
    // after its originating element leaves that element's list behind, and
    // no caller clears it), and this element's var() references would then
    // resolve against another element's values -- a focus ring drawn by
    // `box-shadow: var(--glow)` reappeared on the item that had just lost it.
    m_cssCustomValues = ret->customProperty();

    size_t authorSheetBeginIndex = 0;

    // Apply ua-rules
    // We disallow ua !important rules due to performance now
    {
        auto iter = begin;
        while (iter != end) {
            if (iter->rule->isUARule()) {
                authorSheetBeginIndex = std::distance(begin, iter) + 1;
            } else {
                break;
            }
            apply(element, iter->rule->styleDeclaration()->m_cssValues,
                  iter->context->url(), ret, parent, false);
            iter++;
        }
    }

    CSSStyleValuePairVectorHolder presentationValues;
    element->styleForPresentationAttribute(presentationValues, matchedRules,
                                           cssCustomValues());

    // Presentation attribute processing can modify matchedRules.
    auto authorBegin = matchedRules.data() + authorSheetBeginIndex;
    end = matchedRules.data() + matchedRules.size();
    auto inlineStyle = pseudoElementType == PseudoElementNone
                           ? element->inlineStyleWithoutCreation()
                           : nullptr;

    auto needsCascadeCollection = [](const CSSStyleDeclaration* declaration) {
        return declaration->mayRevertInCascade() ||
               declaration->hasLogicalInset();
    };
    bool collectCascade = inlineStyle && needsCascadeCollection(inlineStyle);
    for (auto iter = authorBegin; !collectCascade && iter != end; ++iter) {
        collectCascade = needsCascadeCollection(iter->rule->styleDeclaration());
    }

    CascadeDeclarations declarations;
    auto* collect = collectCascade ? &declarations : nullptr;
    apply(element, presentationValues.mutableData(),
          element->document()->documentURI(), ret, parent, false, collect);
    if (element->isHTMLInputElement() &&
        element->asHTMLInputElement()->isSizableType()) {
        ret->markWidthAsFormControlIntrinsicSize();
    }
    auto applyRules = [&](MatchedStyleRule* first, MatchedStyleRule* last,
                          bool important) {
        for (auto iter = first; iter != last; ++iter) {
            STARFISH_ASSERT(!iter->rule->isUARule());
            apply(element, iter->rule->styleDeclaration()->m_cssValues,
                  iter->context->url(), ret, parent, important, collect);
        }
    };
    auto applyInlineStyle = [&](bool important) {
        apply(element, inlineStyle->m_cssValues, element->document()->baseURL(),
              ret, parent, important, collect);
    };
    applyRules(authorBegin, end, false);
    if (inlineStyle) {
        applyInlineStyle(false);
    }

    // https://drafts.csswg.org/css-cascade-5/#cascade-sort
    // For important declarations, the inner tree and then the earlier layer
    // win. The style attribute wins over all layers of the element's tree.
    bool inlineStyleApplied = !inlineStyle;
    for (auto last = end; last != authorBegin;) {
        auto first = last - 1;
        while (first != authorBegin &&
               (first - 1)->treeOrder == first->treeOrder &&
               (first - 1)->context->layer() == first->context->layer()) {
            first--;
        }
        if (!inlineStyleApplied && first->treeOrder) {
            applyInlineStyle(true);
            inlineStyleApplied = true;
        }
        applyRules(first, last, true);
        last = first;
    }
    if (!inlineStyleApplied) {
        applyInlineStyle(true);
    }

    if (!collectCascade) {
        return;
    }

    using Key = CSSStyleValuePair::KeyKind;
    using Value = CSSStyleValuePair::ValueKind;
    auto direction = ret->direction();
    for (auto iter = declarations.rbegin(); iter != declarations.rend();
         ++iter) {
        const auto& value = iter->first;
        if (value.keyKind() != Key::Direction) {
            continue;
        }
        switch (value.valueKind()) {
        case Value::DirectionValueKind:
            direction = value.directionValue();
            break;
        case Value::Initial:
            direction = DirectionValue::LtrDirectionValue;
            break;
        case Value::Inherit:
        case Value::Unset:
            direction = parent->direction();
            break;
        default:
            break;
        }
        break;
    }

    // https://www.w3.org/TR/css-cascade-5/#revert
    // A winning author revert excludes that origin's normal and important
    // declarations, as well as its presentation hints.
    // The UA result (or inherited/initial value) is already on ret.
    std::bitset<Key::KeyKindSize> seen;
    std::bitset<Key::KeyKindSize> reverted;
    bool seenAll = false;
    for (auto iter = declarations.rbegin(); iter != declarations.rend();
         ++iter) {
        const auto& value = iter->first;
        auto key = physicalCascadeKey(value.keyKind(), direction);
        if (key == Key::All) {
            if (!seenAll && value.valueKind() == Value::Revert) {
                for (size_t index = 0; index < Key::KeyKindSize; ++index) {
                    if (!seen[index] &&
                        isAffectedByAll(static_cast<Key>(index))) {
                        reverted.set(index);
                    }
                }
            }
            seenAll = true;
        } else if (!seen[key] && !(seenAll && isAffectedByAll(key))) {
            seen.set(key);
            if (value.valueKind() == Value::Revert) {
                reverted.set(key);
            }
        }
    }

    for (const auto& entry : declarations) {
        const auto& value = entry.first;
        auto key = physicalCascadeKey(value.keyKind(), direction);
        if (value.valueKind() == Value::Revert || reverted[key]) {
            continue;
        }
        if (key == Key::All && reverted.any()) {
            auto longhand = value;
            for (size_t index = 0; index < Key::KeyKindSize; ++index) {
                auto longhandKey = static_cast<Key>(index);
                if (isAffectedByAll(longhandKey) &&
                    !reverted[physicalCascadeKey(longhandKey, direction)]) {
                    longhand.setKeyKind(longhandKey);
                    applyProperty(element, longhand, entry.second, ret, parent,
                                  value.flagImportant());
                }
            }
        } else {
            applyProperty(element, value, entry.second, ret, parent,
                          value.flagImportant(), direction);
        }
    }
}

StyleResolver::Match StyleResolver::matchSelector(
    Element* element, AtomicString elementName, AtomicString elementId,
    const GCAtomicTightVector<AtomicString>& elementClasses,
    const CSSSelectorList& selectorList, unsigned idx, MatchResult& result,
    bool isQueryingSelector)
{
    STARFISH_ASSERT(element != nullptr);
    STARFISH_ASSERT(idx < selectorList.size());

    CSSSelector* selector = selectorList[idx].m_selector;
    if (!checkOne(element, elementName, elementId, elementClasses, selector,
                  result, isQueryingSelector)) {
        return Match::SelectorFailsLocally;
    }

    auto relation = selectorList[idx].m_relation;
    if (selectorList[idx].m_relation == CSSSelectorListItem::None) {
        return Match::SelectorMatches;
    }

    Match match;
    if (relation == CSSSelectorListItem::RelationType::SubSelector) {
        match = matchSelector(element, elementName, elementId, elementClasses,
                              selectorList, ++idx, result, isQueryingSelector);
    } else {
        result.seenCombinator = true;
        match = matchForRelation(element, elementName, elementId,
                                 elementClasses, selectorList, relation, ++idx,
                                 result, isQueryingSelector);
    }
    return match;
}

StyleResolver::Match StyleResolver::matchForRelation(
    Element* element, AtomicString elementName, AtomicString elementId,
    const GCAtomicTightVector<AtomicString>& elementClasses,
    const CSSSelectorList& selectorList,
    CSSSelectorListItem::RelationType relation, unsigned idx,
    MatchResult& result, bool isQueryingSelector)
{
    STARFISH_ASSERT(element != nullptr);
    STARFISH_ASSERT(idx < selectorList.size());

    CSSSelector* selector = selectorList[idx].m_selector;
    STARFISH_ASSERT(selector != nullptr);
    if (result.hasSubject) {
        result.hasSubject->m_hasRelationalStyle = true;
    }

    std::function<Element*(Element*)> nextParentElement =
        [](Element* element) -> Element* { return element->parentElement(); };
    // Set by the ::slotted() walker below once its first hop has been
    // classified; must outlive the lambda, which runs after this if-chain.
    bool classified = false;
    if (UNLIKELY(selector->isPseudoClassHostFamilySelector())) {
        nextParentElement = [](Element* element) -> Element* {
            if (element->isShadowRootHost()) {
                return nullptr;
            }
            return element->renderingParentElement();
        };
    } else if (UNLIKELY(selectorList[0].m_selector->isSlottedSelector())) {
        // ::slotted()'s preceding combinators (e.g. ".mydiv ::slotted(*)",
        // ".mydiv > ::slotted(*)") relate to the <slot> the pseudo-element
        // originates from, inside the rule's own shadow tree -- not to the
        // subject's own light-DOM ancestors. The subject lives outside that
        // tree (result.scope is the tree's host), so the hop off it stands in
        // for the slot: it lands on the parent of the slot the subject is
        // assigned to *in that tree*. When the subject reached the tree
        // through a chain of re-slotted <slot>s, the walk follows the chain
        // until it finds the slot whose tree is the rule's. Once inside the
        // tree, hops are plain parentElement() walks that stay in the tree --
        // an in-tree ancestor that is itself slotted into a nested tree must
        // not cross into it. Only the first hop needs the (tree-walking)
        // classification: parentElement() stops at the shadow root, so once
        // inside the tree every later hop is in-tree too.
        // Without a scope (a sheet-change invalidation probe rather than a
        // promoted rule) the hop off a slotted subject lands on its directly
        // assigned slot's parent, the same tree the rule would be scoped to
        // in the single-slot case.
        nextParentElement = [&result,
                             &classified](Element* element) -> Element* {
            if (classified) {
                return element->parentElement();
            }
            classified = true;
            bool inTree =
                result.scope
                    ? element->isInShadowRoot() &&
                          element->parentShadowRoot()->host() ==
                              result.scope.value()
                    : !element->isSlotted() || element->isFlattenedAwaySlot();
            if (inTree) {
                return element->parentElement();
            }
            if (!element->isSlotted()) {
                return nullptr;
            }
            Optional<HTMLSlotElement*> slot = element->assignedSlotInternal();
            while (slot && result.scope &&
                   slot.value()->parentShadowRoot()->host() !=
                       result.scope.value()) {
                if (!slot.value()->isSlotted()) {
                    return nullptr;
                }
                slot = slot.value()->assignedSlotInternal();
            }
            return slot ? slot.value()->parentElement() : nullptr;
        };
    }

    switch (relation) {
    case CSSSelectorListItem::RelationType::Descendant: {
        Element* child = element;
        Element* parent = nextParentElement(element);
        while (parent) {
            if (result.hasSubject) {
                Node::recordHasStyleDependency(parent, child);
            }
            AtomicString elementName = parent->name().localNameAtomic();
            AtomicString elementId = parent->atomicId();
            const GCAtomicTightVector<AtomicString>& elementClasses =
                parent->classNames();
            if (matchSelector(parent, elementName, elementId, elementClasses,
                              selectorList, idx, result,
                              isQueryingSelector) == Match::SelectorMatches) {
                return Match::SelectorMatches;
            }
            child = parent;
            parent = nextParentElement(parent);
        }

        return Match::SelectorFailsCompletely;
    }
    case CSSSelectorListItem::RelationType::Child: {
        Element* parent = nextParentElement(element);
        if (parent) {
            if (result.hasSubject) {
                Node::recordHasStyleDependency(parent, element);
            }
            AtomicString elementName = parent->name().localNameAtomic();
            AtomicString elementId = parent->atomicId();
            const GCAtomicTightVector<AtomicString>& elementClasses =
                parent->classNames();
            if (matchSelector(parent, elementName, elementId, elementClasses,
                              selectorList, idx, result,
                              isQueryingSelector) == Match::SelectorMatches) {
                return Match::SelectorMatches;
            }
            return Match::SelectorFailsCompletely;
        } else {
            return Match::SelectorFailsCompletely;
        }
    }
    case CSSSelectorListItem::RelationType::AdjacentSibling: {
        result.styleDamageFrom = (StyleDamageSource)(result.styleDamageFrom |
                                                     StyleDamageFromDOMTree);
        Node* parent = element->parentNode();
        if (result.hasSubject && parent) {
            Node::recordHasStyleDependency(parent, element);
        }
        Element* previousSibling = element->previousElementSibling();
        if (previousSibling) {
            if (result.hasSubject) {
                previousSibling->m_affectsHasStyleOfAncestor = true;
            }
            AtomicString elementName =
                previousSibling->name().localNameAtomic();
            AtomicString elementId = previousSibling->atomicId();
            const GCAtomicTightVector<AtomicString>& elementClasses =
                previousSibling->classNames();
            if (matchSelector(previousSibling, elementName, elementId,
                              elementClasses, selectorList, idx, result,
                              isQueryingSelector) == Match::SelectorMatches) {
                return Match::SelectorMatches;
            } else {
                return Match::SelectorFailsCompletely;
            }
        } else {
            return Match::SelectorFailsCompletely;
        }
    }
    case CSSSelectorListItem::RelationType::GeneralSibling: {
        result.styleDamageFrom = (StyleDamageSource)(result.styleDamageFrom |
                                                     StyleDamageFromDOMTree);
        Node* parent = element->parentNode();
        if (result.hasSubject && parent) {
            Node::recordHasStyleDependency(parent, element);
        }
        Element* previousSibling = element->previousElementSibling();
        while (previousSibling) {
            if (result.hasSubject) {
                previousSibling->m_affectsHasStyleOfAncestor = true;
            }
            AtomicString elementName =
                previousSibling->name().localNameAtomic();
            AtomicString elementId = previousSibling->atomicId();
            const GCAtomicTightVector<AtomicString>& elementClasses =
                previousSibling->classNames();
            if (matchSelector(previousSibling, elementName, elementId,
                              elementClasses, selectorList, idx, result,
                              isQueryingSelector) == Match::SelectorMatches) {
                return Match::SelectorMatches;
            }
            previousSibling = previousSibling->previousElementSibling();
        }
        return Match::SelectorFailsCompletely;
    }
    default:
        return Match::SelectorFailsCompletely;
    }
}

bool CSSSelector::matchesLocalName(Element* element,
                                   const AtomicString& localName) const
{
    if (!element->isHTMLElement() || element->document()->typeIsXML()) {
        if (m_type == NamespacedTag) {
            return localName == asCSSNamespacedTagSelector()
                                    ->qualifiedName()
                                    .localNameAtomic();
        }
        if (m_tagCaseInsensitive) {
            return localName ==
                   asCSSCaseInsensitiveTagSelector()->originalText();
        }
        return localName == m_selectorText;
    }
    // m_selectorText is the ASCII-lowercased name.
    return localName == m_selectorText ||
           localName.string()->equalsIgnoreASCIICase(m_selectorText.string());
}

bool StyleResolver::checkOne(
    Element* element, AtomicString elementName, AtomicString elementId,
    const GCAtomicTightVector<AtomicString>& elementClasses,
    CSSSelector* selector, MatchResult& result, bool isQueryingSelector)
{
    STARFISH_ASSERT(element != nullptr);
    STARFISH_ASSERT(selector != nullptr);

    auto selectorType = selector->type();
    if (selectorType == CSSSelector::Type::Class) {
        result.styleDamageFrom =
            (StyleDamageSource)(result.styleDamageFrom | StyleDamageFromClass);
        auto txt = selector->selectorText();
        size_t len = elementClasses.size();
        for (unsigned i = 0; i < len; i++) {
            if (txt == elementClasses[i]) {
                return true;
            }
        }
        return false;
    } else if (selectorType == CSSSelector::Type::Tag) {
        return selector->matchesLocalName(element, elementName);
    } else if (selectorType == CSSSelector::Type::NamespacedTag) {
        const QualifiedName& want =
            selector->asCSSNamespacedTagSelector()->qualifiedName();
        if (!want.localName()->equals("*") &&
            !selector->matchesLocalName(element, elementName)) {
            return false;
        }
        AtomicString wantNsURI = want.namespaceURI().getValue();
        if (wantNsURI.string()->equals("*")) {
            return true; // any-namespace wildcard; local name already checked
        }
        if (wantNsURI.isEmptyAtomicString()) {
            // "no namespace" (|name, or an in-scope @namespace "";) must
            // match an element with no namespace at all -- but QualifiedName
            // represents "no namespace" as a true null namespaceURI
            // (namespaceURI().hasValue() == false), not an empty string, so
            // hasSameNamespaceURI()'s null-vs-empty distinction would
            // otherwise never match this case (an empty-string Optional
            // never equals a valueless one).
            return !element->name().namespaceURI().hasValue();
        }
        return element->name().hasSameNamespaceURI(want.namespaceURI());
    } else if (selectorType == CSSSelector::Type::Id) {
        STARFISH_ASSERT(!selector->selectorText().isEmptyAtomicString());
        result.styleDamageFrom =
            (StyleDamageSource)(result.styleDamageFrom | StyleDamageFromID);
        return elementId == selector->selectorText();
    } else {
        switch (selectorType) {
        case CSSSelector::Type::Universal:
            return true;
        case CSSSelector::AttributeExact:   // Example: E[foo="bar"]
        case CSSSelector::AttributeSet:     // Example: E[foo]
        case CSSSelector::AttributeHyphen:  // Example: E[foo|="bar"]
        case CSSSelector::AttributeList:    // Example: E[foo~="bar"]
        case CSSSelector::AttributeContain: // css3: E[foo*="bar"]
        case CSSSelector::AttributeBegin:   // css3: E[foo^="bar"]
        case CSSSelector::AttributeEnd:     // css3: E[foo$="bar"]
            result.styleDamageFrom =
                (StyleDamageSource)(result.styleDamageFrom |
                                    StyleDamageFromAttribute);
            return anyAttributeMatches(element, selector->type(),
                                       selector->asCSSAttributeSelector(),
                                       result);
        case CSSSelector::Type::PseudoClass:
            return checkPseudoClass(element, selector->asCSSPseudoSelector(),
                                    result, isQueryingSelector);
        case CSSSelector::Type::PseudoElement:
            // while the use of pseudo-elements in selectors of querySelector is
            // permitted, they will not match any elements in the document, and
            // thus
            // would not result in any elements being returned.
            return isQueryingSelector
                       ? false
                       : checkPseudoElement(
                             element, selector->asCSSPseudoSelector(), result);
        default:
            return false;
        }
    }
}

static bool isFirstChild(Element* element)
{
    STARFISH_ASSERT(element != nullptr);

    return element->parentElement() ? !element->previousElementSibling()
                                    : false;
}

static bool isLastChild(Element* element)
{
    STARFISH_ASSERT(element != nullptr);

    return element->parentElement() ? !element->nextElementSibling() : false;
}

static bool isFirstOfType(Element* element)
{
    STARFISH_ASSERT(element != nullptr);

    Node* sibling = element->previousSibling();
    while (sibling) {
        if (sibling->isElement() &&
            sibling->asElement()->name().localName()->equalsIgnoreCase(
                element->name().localName())) {
            return false;
        }
        sibling = sibling->previousSibling();
    }

    return true;
}

static bool isLastOfType(Element* element)
{
    STARFISH_ASSERT(element != nullptr);

    Node* sibling = element->nextSibling();
    while (sibling) {
        if (sibling->isElement() &&
            sibling->asElement()->name().localName()->equalsIgnoreCase(
                element->name().localName())) {
            return false;
        }
        sibling = sibling->nextSibling();
    }

    return true;
}

static bool isEmpty(Element* element)
{
    STARFISH_ASSERT(element != nullptr);

    Node* child = element->firstChild();
    while (child) {
        if (child->isElement()) {
            return false;
        } else if (child->isText()) {
            STARFISH_ASSERT(child->asText()->textContent().hasValue());
            if (child->textContent().getValue()->length() > 0) {
                return false;
            }
        }

        child = child->nextSibling();
    }

    return true;
}

static unsigned nthChildIndex(Element* element)
{
    STARFISH_ASSERT(element != nullptr);

    unsigned index = 1;

    Node* sibling = element->previousSibling();
    while (sibling) {
        if (sibling->isElement()) {
            ++index;
        }
        sibling = sibling->previousSibling();
    }

    return index;
}

static unsigned nthOfTypeIndex(Element* element)
{
    STARFISH_ASSERT(element != nullptr);

    unsigned index = 1;
    String* tag = element->tagName();

    Node* sibling = element->previousSibling();
    while (sibling) {
        if (sibling->isElement() &&
            sibling->asElement()->tagName()->equals(tag)) {
            ++index;
        }
        sibling = sibling->previousSibling();
    }

    return index;
}

static unsigned nthLastChildIndex(Element* element)
{
    STARFISH_ASSERT(element != nullptr);

    unsigned index = 1;

    Node* sibling = element->nextSibling();
    while (sibling) {
        if (sibling->isElement()) {
            ++index;
        }
        sibling = sibling->nextSibling();
    }

    return index;
}

static unsigned nthLastOfTypeIndex(Element* element)
{
    STARFISH_ASSERT(element != nullptr);

    int index = 1;
    String* tag = element->tagName();

    Node* sibling = element->nextSibling();
    while (sibling) {
        if (sibling->isElement() &&
            sibling->asElement()->tagName()->equals(tag)) {
            ++index;
        }
        sibling = sibling->nextSibling();
    }

    return index;
}

// A relative selector starts at its anchor. Walk one compound at a time,
// using DOM edges (Selectors 4 §3.4), keeping the outer :scope unchanged.
bool StyleResolver::matchesRelativeSelector(Node* anchor,
                                            const CSSSelectorList& branch,
                                            unsigned end, MatchResult& result,
                                            bool isQueryingSelector)
{
    unsigned start = end;
    while (start &&
           branch[start - 1].m_relation == CSSSelectorListItem::SubSelector) {
        --start;
    }
    auto relation = branch[end].m_relation;
    bool siblings = relation == CSSSelectorListItem::AdjacentSibling ||
                    relation == CSSSelectorListItem::GeneralSibling;
    // Insertion can change an empty sibling search as well.
    if (result.hasSubject && siblings && anchor->parentNode()) {
        Node::recordHasStyleDependency(anchor->parentNode(), anchor);
    }
    Optional<Element*> candidate =
        siblings ? anchor->nextElementSibling() : anchor->firstElementChild();
    while (candidate) {
        auto* element = candidate.value();
        if (result.hasSubject) {
            element->m_affectsHasStyleOfAncestor = true;
        }
        unsigned i = start;
        for (; i <= end; ++i) {
            if (!checkOne(element, element->name().localNameAtomic(),
                          element->atomicId(), element->classNames(),
                          branch[i].m_selector, result, isQueryingSelector)) {
                break;
            }
        }
        if (i > end) {
            if (!start || matchesRelativeSelector(element, branch, start - 1,
                                                  result, isQueryingSelector)) {
                return true;
            }
            // With consecutive descendant or general-sibling combinators,
            // the next search already covered every possible later witness.
            if (branch[start - 1].m_relation == relation) {
                if (relation == CSSSelectorListItem::Descendant) {
                    candidate =
                        Traverse::nextSkippingChildrenElement(element, anchor);
                    continue;
                }
                if (relation == CSSSelectorListItem::GeneralSibling) {
                    break;
                }
            }
        }
        if (relation == CSSSelectorListItem::AdjacentSibling) {
            break;
        }
        candidate = relation == CSSSelectorListItem::Descendant
                        ? Traverse::nextElement(element, anchor)
                        : element->nextElementSibling();
    }
    return false;
}

bool StyleResolver::matchesHas(Element* anchor, CSSPseudoSelector* selector,
                               MatchResult& result, bool isQueryingSelector)
{
    Node* root = anchor;
    if (!isQueryingSelector && anchor->isShadowRootHost() &&
        ((result.scope && result.scope.value() == anchor) ||
         (isShadowResolver() && ownerHost() == anchor))) {
        root = anchor->internalShadowRoot().value();
    }
    if (result.hasSubject && root != anchor) {
        Node::recordHasStyleDependency(root, anchor);
    }
    auto& resolver = anchor->document()->styleResolver();
    Optional<RelationalCache*> cache;
    if (result.hasSubject && result.seenCombinator) {
        cache = resolver.m_relationalCache;
    }
    if (cache) {
        auto it = cache->find(selector);
        if (it != cache->end() && it->second.anchor == anchor &&
            it->second.scope == result.scope) {
            return it->second.matched;
        }
    }

    bool matched = false;
    for (auto* branch : selector->selectorArguments()) {
        MatchResult sub(result.scope, result.hasSubject);
        if (matchesRelativeSelector(root, *branch, branch->size() - 1, sub,
                                    isQueryingSelector)) {
            matched = true;
            break;
        }
    }
    if (cache) {
        (*cache.value())[selector] = { anchor, result.scope, matched };
    }
    return matched;
}

// Records that the match depends on an element state bit, so a change of
// that bit restyles the element (or, past a combinator, its relatives).
static bool matchesElementState(Element* element,
                                StyleResolver::MatchResult& result,
                                Node::NodeState state)
{
    if (result.seenCombinator) {
        result.styleDamageFrom = (StyleResolver::StyleDamageSource)(
            result.styleDamageFrom |
            StyleResolver::StyleDamageFromElementStateDOMTree);
        result.styleDamageSourceNodeStateDOMTreeMap =
            result.styleDamageSourceNodeStateDOMTreeMap | state;
    } else {
        result.styleDamageFrom = (StyleResolver::StyleDamageSource)(
            result.styleDamageFrom |
            StyleResolver::StyleDamageFromElementState);
        result.styleDamageSourceNodeStateMap =
            result.styleDamageSourceNodeStateMap | state;
    }
    return element->state() & state;
}

bool StyleResolver::matchesAnySelector(Element* element,
                                       GCVector<CSSSelectorList*>& lists,
                                       MatchResult& result,
                                       bool isQueryingSelector)
{
    AtomicString elementName = element->name().localNameAtomic();
    AtomicString elementId = element->atomicId();
    const GCAtomicTightVector<AtomicString>& elementClasses =
        element->classNames();
    bool matches = false;
    for (size_t i = 0; i < lists.size() && !matches; i++) {
        MatchResult sub(result.scope);
        matches = matchSelector(element, elementName, elementId, elementClasses,
                                *lists[i], 0, sub,
                                isQueryingSelector) == Match::SelectorMatches;
        // The verdict also depends on siblings, so their state changes
        // must reach this element too.
        result.styleDamageFrom =
            (StyleDamageSource)(result.styleDamageFrom | sub.styleDamageFrom);
        if (sub.styleDamageFrom & StyleDamageFromElementState) {
            result.styleDamageFrom =
                (StyleDamageSource)(result.styleDamageFrom |
                                    StyleDamageFromElementStateDOMTree);
        }
        result.styleDamageSourceNodeStateMap |=
            sub.styleDamageSourceNodeStateMap;
        result.styleDamageSourceNodeStateDOMTreeMap |=
            sub.styleDamageSourceNodeStateMap |
            sub.styleDamageSourceNodeStateDOMTreeMap;
    }
    return matches;
}

// https://drafts.csswg.org/selectors-4/#the-nth-child-pseudo: An+B counts
// only the siblings that match S.
// shortcut: a change to an earlier sibling restyles the later ones, but
// not the reverse, so :nth-last-child(... of S) can go stale until the
// element restyles for another reason; needs previous-sibling invalidation.
bool StyleResolver::matchesNthChildOf(Element* element,
                                      CSSPseudoSelector* selector,
                                      MatchResult& result,
                                      bool isQueryingSelector)
{
    result.styleDamageFrom =
        (StyleDamageSource)(result.styleDamageFrom | StyleDamageFromDOMTree);
    result.seenCombinator = true;
    GCVector<CSSSelectorList*>& args = selector->selectorArguments();
    if (!element->parentElement() ||
        !matchesAnySelector(element, args, result, isQueryingSelector)) {
        return false;
    }

    bool fromEnd =
        selector->pseudoType() == CSSSelector::PseudoType::PseudoNthLastChild;
    unsigned index = 1;
    for (Node* sibling = fromEnd ? element->nextSibling()
                                 : element->previousSibling();
         sibling; sibling = fromEnd ? sibling->nextSibling()
                                    : sibling->previousSibling()) {
        if (sibling->isElement() &&
            matchesAnySelector(sibling->asElement(), args, result,
                               isQueryingSelector)) {
            ++index;
        }
    }
    return selector->matchNth(index);
}

bool StyleResolver::checkPseudoClass(Element* element,
                                     CSSPseudoSelector* selector,
                                     MatchResult& result,
                                     bool isQueryingSelector)
{
    STARFISH_ASSERT(element != nullptr);
    STARFISH_ASSERT(selector != nullptr);

    if (result.hasSubject) {
        result.hasSubject->m_hasRelationalStyle = true;
        switch (selector->pseudoType()) {
        case CSSSelector::PseudoFirstChild:
        case CSSSelector::PseudoLastChild:
        case CSSSelector::PseudoFirstOfType:
        case CSSSelector::PseudoLastOfType:
        case CSSSelector::PseudoOnlyChild:
        case CSSSelector::PseudoOnlyOfType:
        case CSSSelector::PseudoNthChild:
        case CSSSelector::PseudoNthOfType:
        case CSSSelector::PseudoNthLastChild:
        case CSSSelector::PseudoNthLastOfType:
            if (element->parentNode()) {
                Node::recordHasStyleDependency(element->parentNode(), element);
            }
            break;
        case CSSSelector::PseudoLang:
        case CSSSelector::PseudoDir:
        case CSSSelector::PseudoEnabled:
        case CSSSelector::PseudoDisabled:
            // These pseudo-classes read inherited state outside the anchor.
            for (Node* child = element; Node* parent = child->hasStyleParent();
                 child = parent) {
                Node::recordHasStyleDependency(parent, child);
            }
            break;
        default:
            break;
        }
    }
    switch (selector->pseudoType()) {
    case CSSSelector::PseudoType::PseudoFocusVisible:
        return matchesElementState(element, result,
                                   Node::NodeStateFocusVisible);
    case CSSSelector::PseudoType::PseudoFocusWithin:
        return matchesElementState(element, result, Node::NodeStateFocusWithin);
    case CSSSelector::PseudoType::PseudoModal:
        // https://drafts.csswg.org/selectors-4/#modal-state: a dialog opened
        // with showModal() or the fullscreen element. Both changes restyle
        // the element (the open attribute, or the fullscreen recalc).
        result.styleDamageFrom = (StyleDamageSource)(result.styleDamageFrom |
                                                     StyleDamageFromAttribute);
        return (element->isHTMLDialogElement() &&
                element->asHTMLDialogElement()->isInShowModal()) ||
               element == element->document()->fullscreenElement();
    case CSSSelector::PseudoType::PseudoHover:
        if (result.seenCombinator) {
            result.styleDamageFrom =
                (StyleDamageSource)(result.styleDamageFrom |
                                    StyleDamageFromElementStateDOMTree);
            result.styleDamageSourceNodeStateDOMTreeMap =
                result.styleDamageSourceNodeStateDOMTreeMap |
                Node::NodeStateHovered;
        } else {
            result.styleDamageFrom =
                (StyleDamageSource)(result.styleDamageFrom |
                                    StyleDamageFromElementState);
            result.styleDamageSourceNodeStateMap =
                result.styleDamageSourceNodeStateMap | Node::NodeStateHovered;
        }
        return element->state() & Node::NodeState::NodeStateHovered;
    case CSSSelector::PseudoType::PseudoActive:
        if (result.seenCombinator) {
            result.styleDamageFrom =
                (StyleDamageSource)(result.styleDamageFrom |
                                    StyleDamageFromElementStateDOMTree);
            result.styleDamageSourceNodeStateDOMTreeMap =
                result.styleDamageSourceNodeStateDOMTreeMap |
                Node::NodeStateActive;
        } else {
            result.styleDamageFrom =
                (StyleDamageSource)(result.styleDamageFrom |
                                    StyleDamageFromElementState);
            result.styleDamageSourceNodeStateMap =
                result.styleDamageSourceNodeStateMap | Node::NodeStateActive;
        }
        return element->state() & Node::NodeState::NodeStateActive;
    case CSSSelector::PseudoType::PseudoFocus:
        if (result.seenCombinator) {
            result.styleDamageFrom =
                (StyleDamageSource)(result.styleDamageFrom |
                                    StyleDamageFromElementStateDOMTree);
            result.styleDamageSourceNodeStateDOMTreeMap =
                result.styleDamageSourceNodeStateDOMTreeMap |
                Node::NodeStateFocused;
        } else {
            result.styleDamageFrom =
                (StyleDamageSource)(result.styleDamageFrom |
                                    StyleDamageFromElementState);
            result.styleDamageSourceNodeStateMap =
                result.styleDamageSourceNodeStateMap | Node::NodeStateFocused;
        }
        return element->state() & Node::NodeState::NodeStateFocused;
    case CSSSelector::PseudoType::PseudoTarget:
        if (result.seenCombinator) {
            result.styleDamageFrom =
                (StyleDamageSource)(result.styleDamageFrom |
                                    StyleDamageFromElementStateDOMTree);
            result.styleDamageSourceNodeStateDOMTreeMap =
                result.styleDamageSourceNodeStateDOMTreeMap |
                Node::NodeStateTarget;
        } else {
            result.styleDamageFrom =
                (StyleDamageSource)(result.styleDamageFrom |
                                    StyleDamageFromElementState);
            result.styleDamageSourceNodeStateMap =
                result.styleDamageSourceNodeStateMap | Node::NodeStateTarget;
        }
        return element->state() & Node::NodeState::NodeStateTarget;
    case CSSSelector::PseudoType::PseudoVisited:
        // Selectors 4 permits treating every link as unvisited to protect
        // browsing history
        // (https://drafts.csswg.org/selectors/#visited-privacy).
        return false;
    case CSSSelector::PseudoType::PseudoAnyLink:
    case CSSSelector::PseudoType::PseudoLink:
        if (result.seenCombinator) {
            result.styleDamageFrom =
                (StyleDamageSource)(result.styleDamageFrom |
                                    StyleDamageFromElementStateDOMTree);
            result.styleDamageSourceNodeStateDOMTreeMap =
                result.styleDamageSourceNodeStateDOMTreeMap |
                Node::NodeStateLink;
        } else {
            result.styleDamageFrom =
                (StyleDamageSource)(result.styleDamageFrom |
                                    StyleDamageFromElementState);
            result.styleDamageSourceNodeStateMap =
                result.styleDamageSourceNodeStateMap | Node::NodeStateLink;
        }
        return element->state() & Node::NodeState::NodeStateLink;
    case CSSSelector::PseudoType::PseudoRoot:
        result.styleDamageFrom = (StyleDamageSource)(result.styleDamageFrom |
                                                     StyleDamageFromDOMTree);
        return element == element->document()->documentElement();
    case CSSSelector::PseudoType::PseudoFullScreen:
        // Matching is driven explicitly:
        // Document::enterFullscreen/exitFullscreen force a style recalc on the
        // affected element when this changes.
        result.styleDamageFrom = (StyleDamageSource)(result.styleDamageFrom |
                                                     StyleDamageFromDOMTree);
        return element == element->document()->fullscreenElement();
    case CSSSelector::PseudoType::PseudoScope: {
        Node* scope = result.scope ? result.scope.getValue()
                                   : element->document()->documentElement();
        return element == scope;
    }
    case CSSSelector::PseudoType::PseudoNesting:
        // CSS Nesting desugars & into the parent rule's selector at parse
        // time (combineNestedSelectorBranch()), so & never reaches matching
        // -- except inside :is()/:not() arguments, which are not desugared
        // yet; such a branch never matches.
        return false;
    case CSSSelector::PseudoType::PseudoFirstChild:
        result.styleDamageFrom = (StyleDamageSource)(result.styleDamageFrom |
                                                     StyleDamageFromDOMTree);
        result.seenCombinator = true;
        return isFirstChild(element);
    case CSSSelector::PseudoType::PseudoLastChild:
        result.styleDamageFrom = (StyleDamageSource)(result.styleDamageFrom |
                                                     StyleDamageFromDOMTree);
        result.seenCombinator = true;
        return isLastChild(element);
    case CSSSelector::PseudoType::PseudoFirstOfType:
        result.styleDamageFrom = (StyleDamageSource)(result.styleDamageFrom |
                                                     StyleDamageFromDOMTree);
        result.seenCombinator = true;
        return element->parentElement() && isFirstOfType(element);
    case CSSSelector::PseudoType::PseudoLastOfType:
        result.styleDamageFrom = (StyleDamageSource)(result.styleDamageFrom |
                                                     StyleDamageFromDOMTree);
        result.seenCombinator = true;
        return element->parentElement() && isLastOfType(element);
    case CSSSelector::PseudoType::PseudoOnlyChild:
        result.styleDamageFrom = (StyleDamageSource)(result.styleDamageFrom |
                                                     StyleDamageFromDOMTree);
        result.seenCombinator = true;
        return isFirstChild(element) && isLastChild(element);
    case CSSSelector::PseudoType::PseudoOnlyOfType:
        result.styleDamageFrom = (StyleDamageSource)(result.styleDamageFrom |
                                                     StyleDamageFromDOMTree);
        result.seenCombinator = true;
        return element->parentElement() && isFirstOfType(element) &&
               isLastOfType(element);
    case CSSSelector::PseudoType::PseudoPlaceholderShown:
        result.styleDamageFrom = (StyleDamageSource)(result.styleDamageFrom |
                                                     StyleDamageFromAttribute);
        return element->isHTMLElement() && element->isHTMLFormControl() &&
               element->asHTMLFormControl()->isPlaceholderVisible();
    case CSSSelector::PseudoType::PseudoEmpty:
        result.styleDamageFrom = (StyleDamageSource)(result.styleDamageFrom |
                                                     StyleDamageFromDOMTree);
        result.seenCombinator = true;
        return isEmpty(element);
    case CSSSelector::PseudoType::PseudoNthChild:
        if (selector->selectorArguments().size()) {
            return matchesNthChildOf(element, selector, result,
                                     isQueryingSelector);
        }
        result.styleDamageFrom = (StyleDamageSource)(result.styleDamageFrom |
                                                     StyleDamageFromDOMTree);
        result.seenCombinator = true;
        return element->parentElement() &&
               selector->matchNth(nthChildIndex(element));
    case CSSSelector::PseudoType::PseudoNthOfType:
        result.styleDamageFrom = (StyleDamageSource)(result.styleDamageFrom |
                                                     StyleDamageFromDOMTree);
        result.seenCombinator = true;
        return element->parentElement() &&
               selector->matchNth(nthOfTypeIndex(element));
    case CSSSelector::PseudoType::PseudoNthLastChild:
        if (selector->selectorArguments().size()) {
            return matchesNthChildOf(element, selector, result,
                                     isQueryingSelector);
        }
        result.styleDamageFrom = (StyleDamageSource)(result.styleDamageFrom |
                                                     StyleDamageFromDOMTree);
        result.seenCombinator = true;
        return element->parentElement() &&
               selector->matchNth(nthLastChildIndex(element));
    case CSSSelector::PseudoType::PseudoNthLastOfType:
        result.styleDamageFrom = (StyleDamageSource)(result.styleDamageFrom |
                                                     StyleDamageFromDOMTree);
        result.seenCombinator = true;
        return element->parentElement() &&
               selector->matchNth(nthLastOfTypeIndex(element));
    case CSSSelector::PseudoType::PseudoDir: {
        result.styleDamageFrom = (StyleDamageSource)(result.styleDamageFrom |
                                                     StyleDamageFromAttribute |
                                                     StyleDamageFromDOMTree);
        String* argument = selector->argument();
        if (argument->length() != 3 || !argument->containsOnlyASCIIChars()) {
            return false;
        }
        if (argument->equalsIgnoreCase("ltr")) {
            return !element->hasRTLDirectionality();
        }
        return argument->equalsIgnoreCase("rtl") &&
               element->hasRTLDirectionality();
    }
    case CSSSelector::PseudoType::PseudoLang: {
        result.styleDamageFrom = (StyleDamageSource)(result.styleDamageFrom |
                                                     StyleDamageFromAttribute);
        String* value = element->getLaunguage();
        String* argument = selector->argument();

        if (value->equals(String::emptyString) ||
            !value->startsWith(argument, false)) {
            break;
        }
        if (value->length() != argument->length() &&
            value->charAt(argument->length()) != '-') {
            break;
        }

        return true;
    }
    case CSSSelector::PseudoType::PseudoHas:
        return matchesHas(element, selector, result, isQueryingSelector);
    case CSSSelector::PseudoType::PseudoNot: {
        // :not() matches when NONE of its complex-selector-list branches
        // match (Selectors-4 negation-pseudo semantics).
        result.styleDamageFrom =
            (StyleDamageSource)(result.styleDamageFrom | StyleDamageFromAll);
        AtomicString elementName = element->name().localNameAtomic();
        AtomicString elementId = element->atomicId();
        const GCAtomicTightVector<AtomicString>& elementClasses =
            element->classNames();
        GCVector<CSSSelectorList*>& args = selector->selectorArguments();
        for (size_t i = 0; i < args.size(); i++) {
            MatchResult sub(result.scope, result.hasSubject);
            Match m =
                matchSelector(element, elementName, elementId, elementClasses,
                              *args[i], 0, sub, isQueryingSelector);
            result.styleDamageFrom =
                (StyleDamageSource)(result.styleDamageFrom |
                                    sub.styleDamageFrom);
            result.seenCombinator = result.seenCombinator || sub.seenCombinator;
            if (m == Match::SelectorMatches) {
                return false;
            }
        }
        return true;
    }
    case CSSSelector::PseudoType::PseudoIs:
    case CSSSelector::PseudoType::PseudoWhere: {
        // :is()/:where() match when ANY branch of their (forgiving)
        // complex-selector-list matches.
        AtomicString elementName = element->name().localNameAtomic();
        AtomicString elementId = element->atomicId();
        const GCAtomicTightVector<AtomicString>& elementClasses =
            element->classNames();
        GCVector<CSSSelectorList*>& args = selector->selectorArguments();
        for (size_t i = 0; i < args.size(); i++) {
            MatchResult sub(result.scope, result.hasSubject);
            Match m =
                matchSelector(element, elementName, elementId, elementClasses,
                              *args[i], 0, sub, isQueryingSelector);
            result.styleDamageFrom =
                (StyleDamageSource)(result.styleDamageFrom |
                                    sub.styleDamageFrom);
            result.seenCombinator = result.seenCombinator || sub.seenCombinator;
            if (m == Match::SelectorMatches) {
                return true;
            }
        }
        return false;
    }
    case CSSSelector::PseudoType::PseudoDefined: {
        if (element->isHTMLElement() && !element->isHTMLUnknownElement()) {
            return true;
        }
        return false;
    }
    case CSSSelector::PseudoType::PseudoEnabled:
    case CSSSelector::PseudoType::PseudoDisabled: {
        result.styleDamageFrom = (StyleDamageSource)(result.styleDamageFrom |
                                                     StyleDamageFromAttribute);
        return HTMLFormControl::disabledStateForSelector(element) ==
               (selector->pseudoType() ==
                CSSSelector::PseudoType::PseudoDisabled);
    }
    case CSSSelector::PseudoType::PseudoDefault: {
        // https://html.spec.whatwg.org/multipage/semantics-other.html#selector-default
        // For options, the selected attribute defines the default.
        result.styleDamageFrom = (StyleDamageSource)(result.styleDamageFrom |
                                                     StyleDamageFromAttribute);
        return element->isHTMLOptionElement() &&
               element->asHTMLOptionElement()->defaultSelected();
    }
    case CSSSelector::PseudoType::PseudoChecked: {
        result.styleDamageFrom = (StyleDamageSource)(result.styleDamageFrom |
                                                     StyleDamageFromAttribute);
        if (element->isHTMLElement()) {
            if (element->isHTMLInputElement()) {
                if (element->asHTMLInputElement()->type()->equals("radio") ||
                    element->asHTMLInputElement()->type()->equals("checkbox")) {
                    if (element->asHTMLInputElement()->checked()) {
                        return true;
                    }
                }
            } else if (element->isHTMLOptionElement()) {
                if (element->asHTMLOptionElement()->selectedness()) {
                    return true;
                }
            }
        }
        return false;
    }
    case CSSSelector::PseudoType::PseudoHost: {
        if (!element->isShadowRootHost()) {
            return false;
        }
        // When a scope is set the rule came from m_hostScopedRules and must
        // only match the exact host element it was promoted from.
        if (result.scope && result.scope.getValue() != element) {
            return false;
        }
        return true;
    }
    case CSSSelector::PseudoType::PseudoHostFunction: {
        if (!element->isShadowRootHost()) {
            return false;
        }
        if (result.scope && result.scope.getValue() != element) {
            return false;
        }

        // :host() argument is a single compound selector (no combinators),
        // stored as one branch; matchSelector walks its SubSelector chain.
        STARFISH_ASSERT(selector->selectorArguments().size() == 1);
        result.styleDamageFrom =
            (StyleDamageSource)(result.styleDamageFrom | StyleDamageFromAll);
        AtomicString elementName = element->name().localNameAtomic();
        AtomicString elementId = element->atomicId();
        const GCAtomicTightVector<AtomicString>& elementClasses =
            element->classNames();
        MatchResult sub(result.scope, result.hasSubject);
        Match m = matchSelector(element, elementName, elementId, elementClasses,
                                *selector->selectorArguments()[0], 0, sub,
                                isQueryingSelector);
        result.styleDamageFrom =
            (StyleDamageSource)(result.styleDamageFrom | sub.styleDamageFrom);
        result.seenCombinator = result.seenCombinator || sub.seenCombinator;
        return m == Match::SelectorMatches;
    }
    default:
#ifdef STARFISH_ENABLE_TEST
    {
        // Code for reducing logging `STARFISH_UNIMPLEMENTED`
        static bool pseudoLogMap[CSSSelector::PseudoTotalCount];
        if (pseudoLogMap[selector->pseudoType()]) {
            return false;
        }
        pseudoLogMap[selector->pseudoType()] = true;
    }
#endif
        STARFISH_UNSUPPORTED("css pseudo-element: %d", selector->pseudoType());
        break;
    }
    return false;
}

bool StyleResolver::checkPseudoElement(Element* element,
                                       CSSPseudoSelector* selector,
                                       MatchResult& result)
{
    STARFISH_ASSERT(element != nullptr);
    STARFISH_ASSERT(selector != nullptr);

    switch (selector->pseudoType()) {
    case CSSSelector::PseudoType::PseudoFirstLine:
        result.pseudoType = PseudoElementType::PseudoElementFirstLine;
        m_usesFirstLineRule = true;
        return true;
    case CSSSelector::PseudoType::PseudoFirstLetter:
        result.pseudoType = PseudoElementType::PseudoElementFirstLetter;
        return true;
    case CSSSelector::PseudoType::PseudoBefore:
        result.pseudoType = PseudoElementType::PseudoElementBefore;
        return true;
    case CSSSelector::PseudoType::PseudoAfter:
        result.pseudoType = PseudoElementType::PseudoElementAfter;
        return true;
    // CSS Overflow 5: the carousel pseudo-elements. Double-colon only
    // (::updatePseudoType rejects the single-colon spellings above).
    case CSSSelector::PseudoType::PseudoScrollMarkerGroup:
        result.pseudoType = PseudoElementType::PseudoElementScrollMarkerGroup;
        return true;
    case CSSSelector::PseudoType::PseudoScrollMarker:
        result.pseudoType = PseudoElementType::PseudoElementScrollMarker;
        return true;
    case CSSSelector::PseudoType::PseudoSlotted: {
        // ::slotted() matches the element itself (not a generated box, so
        // result.pseudoType stays PseudoElementNone) against its single
        // compound-selector argument. The promoted-rule path (the ::slotted
        // block in matchAllRules, keyed by origin host via result.scope)
        // already guarantees `element` is slotted into the right tree before
        // reaching here; this check is defense in depth against any other
        // path that might call checkPseudoElement directly (mirroring
        // PseudoHost/PseudoHostFunction's own independent
        // isShadowRootHost() check above, for the same reason).
        if (!element->isSlotted() || element->isFlattenedAwaySlot()) {
            return false;
        }
        STARFISH_ASSERT(selector->selectorArguments().size() == 1);
        result.styleDamageFrom =
            (StyleDamageSource)(result.styleDamageFrom | StyleDamageFromAll);
        AtomicString elementName = element->name().localNameAtomic();
        AtomicString elementId = element->atomicId();
        const GCAtomicTightVector<AtomicString>& elementClasses =
            element->classNames();
        MatchResult sub(result.scope, result.hasSubject);
        Match m = matchSelector(element, elementName, elementId, elementClasses,
                                *selector->selectorArguments()[0], 0, sub);
        result.styleDamageFrom =
            (StyleDamageSource)(result.styleDamageFrom | sub.styleDamageFrom);
        result.seenCombinator = result.seenCombinator || sub.seenCombinator;
        return m == Match::SelectorMatches;
    }
    default:
        STARFISH_UNSUPPORTED("css pseudo-element: %d", selector->pseudoType());
        return false;
    }
}

} // namespace Starfish
