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
#include "core/dom/HTMLTableCellElement.h"

#include "core/dom/HTMLCollection.h"
#include "core/dom/HTMLTableElement.h"
#include "core/dom/HTMLTableRowElement.h"
#include "core/style/CSSParser.h"

namespace Starfish {

void HTMLTableCellElement::didAttributeChanged(QualifiedName name,
                                               Optional<String*> old,
                                               String* value,
                                               bool attributeCreated,
                                               bool attributeRemoved)
{
    HTMLTablePartElement::didAttributeChanged(
        name, old, value, attributeCreated, attributeRemoved);
    if (name == starfish()->staticStrings()->m_nowrap ||
        name == starfish()->staticStrings()->m_height ||
        name == starfish()->staticStrings()->m_width ||
        name == starfish()->staticStrings()->m_bgcolor) {
        setNeedsStyleRecalc();
    }
}

void HTMLTableCellElement::styleForPresentationAttribute(
    CSSStyleValuePairVectorHolder& cssValues, MatchedStyleRules<>& matchedRules,
    Optional<const MutablePropertyValueList*> cssCustomValues)
{
    HTMLTablePartElement::styleForPresentationAttribute(cssValues, matchedRules,
                                                        cssCustomValues);

    HTMLTableElement* table = tableElement();
    if (table && table->hasCellPaddingAttribute()) {
        String* value = table->cellpadding();
        if (value && !value->equals(String::emptyString)) {
            // Use px as the default unit
            if (!value->contains("px") && !value->contains("%")) {
                value = value->concat(String::createASCIIString("px"));
            }
        }

        CSSStyleValuePair pair;
        auto s = value->toUTF8NonGCString();
        if (CSSPropertyParser::parseLength(
                s.data(), CSSPropertyParser::AllowPercent, &pair)) {
            pair.setKeyKind(CSSStyleValuePair::PaddingTop);
            cssValues.push_back(pair);
            pair.setKeyKind(CSSStyleValuePair::PaddingRight);
            cssValues.push_back(pair);
            pair.setKeyKind(CSSStyleValuePair::PaddingBottom);
            cssValues.push_back(pair);
            pair.setKeyKind(CSSStyleValuePair::PaddingLeft);
            cssValues.push_back(pair);
        }
    }

    // A boolean attribute: its presence counts, whatever its value.
    if (getAttribute(starfish()->staticStrings()->m_nowrap)) {
        // https://html.spec.whatwg.org/multipage/rendering.html#tables-2
        // maps the attribute to `white-space: nowrap`, i.e. both longhands.
        CSSStyleValuePair pair;
        pair.setKeyKind(CSSStyleValuePair::KeyKind::WhiteSpaceCollapse);
        pair.setValueKind(
            CSSStyleValuePair::ValueKind::WhiteSpaceCollapseValueKind);
        pair.setValue(WhiteSpaceCollapseValue::CollapseWhiteSpaceCollapseValue);
        cssValues.push_back(pair);
        pair.setKeyKind(CSSStyleValuePair::KeyKind::TextWrapMode);
        pair.setValueKind(CSSStyleValuePair::ValueKind::TextWrapModeValueKind);
        pair.setValue(TextWrapModeValue::NoWrapTextWrapModeValue);
        cssValues.push_back(pair);
    }

    String* h = getAttributeOrEmpty(starfish()->staticStrings()->m_height);
    if (!h->isEmpty()) {
        // Use px as the default unit
        if (!h->contains("px") && !h->contains("%")) {
            h = h->concat(String::createASCIIString("px"));
        }

        CSSStyleValuePair pair;
        CSSTokenVector tokens;
        CSSTokenValue token(h->toUTF8NonGCString());
        tokens.push_back(token);
        if (pair.updateValueHeight(document(), tokens)) {
            pair.setKeyKind(CSSStyleValuePair::KeyKind::Height);
            cssValues.push_back(pair);
        }
    }

    String* w = getAttributeOrEmpty(starfish()->staticStrings()->m_width);
    if (!w->equals(String::emptyString)) {
        // Use px as the default unit
        if (!w->contains("px") && !w->contains("%")) {
            w = w->concat(String::createASCIIString("px"));
        }

        CSSStyleValuePair pair;
        CSSTokenVector tokens;
        CSSTokenValue token(w->toUTF8NonGCString());
        tokens.push_back(token);
        if (pair.updateValueWidth(document(), tokens)) {
            pair.setKeyKind(CSSStyleValuePair::KeyKind::Width);
            cssValues.push_back(pair);
        }
    }

    String* bgColor =
        getAttributeOrEmpty(starfish()->staticStrings()->m_bgcolor);
    if (!bgColor->isEmpty()) {
        CSSStyleValuePair pair;
        CSSTokenValue token(bgColor->toUTF8NonGCString());
        if (pair.updateValueUnitColor(token)) {
            pair.setKeyKind(CSSStyleValuePair::KeyKind::BackgroundColor);
            cssValues.push_back(pair);
        }
    }

    if (HTMLTableElement* tableElement = findParentTable()) {
        HTMLTableElement::CellBorders borders = tableElement->cellBorders();
        switch (borders) {
        case HTMLTableElement::NoBorders:
            break;
        case HTMLTableElement::InsetBorders:
            additionalBorderRulesTop(cssValues, "1px", "inset");
            additionalBorderRulesRight(cssValues, "1px", "inset");
            additionalBorderRulesBottom(cssValues, "1px", "inset");
            additionalBorderRulesLeft(cssValues, "1px", "inset");
            break;
        case HTMLTableElement::SolidBordersRowsOnly:
            additionalBorderRulesTop(cssValues, "thin", "solid");
            additionalBorderRulesBottom(cssValues, "thin", "solid");
            break;
        case HTMLTableElement::SolidBordersColsOnly:
            additionalBorderRulesRight(cssValues, "thin", "solid");
            additionalBorderRulesLeft(cssValues, "thin", "solid");
            break;
        case HTMLTableElement::SolidBorders:
            additionalBorderRulesTop(cssValues, "1px", "solid");
            additionalBorderRulesRight(cssValues, "1px", "solid");
            additionalBorderRulesBottom(cssValues, "1px", "solid");
            additionalBorderRulesLeft(cssValues, "1px", "solid");
            break;
        default:
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        String* padding = tableElement->cellpadding();
        if (!padding->isEmpty()) {
            additionalPadding(cssValues, padding);
        }
    }
}

HTMLTableElement* HTMLTableCellElement::tableElement()
{
    for (Node* p = parentNode(); p; p = p->parentNode()) {
        if (!(p->isHTMLTableElement() || p->isHTMLTableSectionElement() ||
              p->isHTMLTableRowElement())) {
            return nullptr;
        }
        if (p->isHTMLTableElement()) {
            return p->asHTMLTableElement();
        }
    }
    return nullptr;
}

uint32_t HTMLTableCellElement::colSpan()
{
    Optional<String*> colSpan =
        getAttribute(starfish()->staticStrings()->m_colspan);
    if (colSpan.hasValue()) {
        int colSpanVal = String::parseInt(colSpan.getValue());
        if (colSpanVal < 1) {
            return 1;
        }
        if (colSpanVal > MAX_COLSPAN) {
            return MAX_COLSPAN;
        }
        return colSpanVal;
    }

    return 1;
}

void HTMLTableCellElement::setColSpan(uint32_t colSpan)
{
    setAttribute(starfish()->staticStrings()->m_colspan,
                 String::fromInt(colSpan));
}

uint32_t HTMLTableCellElement::rowSpan()
{
    Optional<String*> rowSpan =
        getAttribute(starfish()->staticStrings()->m_rowspan);
    if (rowSpan.hasValue()) {
        int rowSpanVal = String::parseInt(rowSpan.getValue());
        if (rowSpanVal < 1) {
            return 1;
        }
        if (rowSpanVal > MAX_ROWSPAN) {
            return MAX_ROWSPAN;
        }
        return rowSpanVal;
    }

    return 1;
}

void HTMLTableCellElement::setRowSpan(uint32_t rowSpan)
{
    setAttribute(starfish()->staticStrings()->m_rowspan,
                 String::fromInt(rowSpan));
}

int32_t HTMLTableCellElement::cellIndex()
{
    Node* parent = parentNode();
    if (parent->isHTMLTableRowElement()) {
        HTMLTableRowElement* row = parent->asHTMLTableRowElement();
        HTMLCollection* cells = row->cells();
        size_t length = cells->length();
        for (size_t i = 0; i < length; i++) {
            if (cells->item(i).value() == this) {
                return i;
            }
        }
    }
    return -1;
}

String* HTMLTableCellElement::scope()
{
    String* scope = getAttributeOrEmpty(starfish()->staticStrings()->m_scope);
    if (scope->isEmpty() || scope->equalsIgnoreCase("col") ||
        scope->equalsIgnoreCase("colgroup") || scope->equalsIgnoreCase("row") ||
        scope->equalsIgnoreCase("rowgroup")) {
        return scope;
    }

    STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
}

void HTMLTableCellElement::setScope(String* scope)
{
    setAttribute(starfish()->staticStrings()->m_scope, scope);
}

String* HTMLTableCellElement::ch()
{
    Optional<String*> ret = getAttribute(starfish()->staticStrings()->m_char);
    if (ret.hasValue()) {
        return ret.getValue();
    }
    // TODO : Set defualt Value that is the decimal point character for the
    // current language as set by the lang attribute
    STARFISH_UNSUPPORTED(
        "default ch other than english lang is unsupported(%s)",
        __PRETTY_FUNCTION__);
    return String::createASCIIString(".");
}

void HTMLTableCellElement::setCh(String* ch)
{
    setAttribute(starfish()->staticStrings()->m_char, ch);
}
} // namespace Starfish
