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

#include "StarfishConfig.h"
#include "Starfish.h"
#include "core/dom/Document.h"
#include "core/dom/HTMLTablePartElement.h"
#include "core/dom/HTMLTableBorder.h"
#include "core/style/Style.h"
#include "core/style/StyleRule.h"

namespace Starfish {
void HTMLTablePartElement::didAttributeChanged(QualifiedName name,
                                               Optional<String*> old,
                                               String* value,
                                               bool attributeCreated,
                                               bool attributeRemoved)
{
    HTMLElement::didAttributeChanged(name, old, value, attributeCreated,
                                     attributeRemoved);
    if (name == starfish()->staticStrings()->m_align ||
        name == starfish()->staticStrings()->m_valign) {
        setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
    }
}

void HTMLTablePartElement::styleForPresentationAttribute(
    CSSStyleValuePairVectorHolder& cssValues, MatchedStyleRules<>& matchedRules,
    Optional<const MutablePropertyValueList*> cssCustomValues)
{
    HTMLElement::styleForPresentationAttribute(cssValues, matchedRules,
                                               cssCustomValues);

    String* valign = getAttributeOrEmpty(starfish()->staticStrings()->m_valign);
    if (isValidValign(valign)) {
        CSSStyleValuePair pair;
        pair.setKeyKind(CSSStyleValuePair::KeyKind::VerticalAlign);
        pair.setValueKind(CSSStyleValuePair::ValueKind::VerticalAlignValueKind);
        pair.setValue(valignValue(valign));
        cssValues.push_back(pair);
    }

    String* align = getAttributeOrEmpty(starfish()->staticStrings()->m_align);
    if (isValidAlign(align)) {
        CSSStyleValuePair pair;
        pair.setKeyKind(CSSStyleValuePair::KeyKind::TextAlign);
        pair.setValueKind(CSSStyleValuePair::ValueKind::TextAlignValueKind);
        pair.setValue(alignValue(align));
        cssValues.push_back(pair);
    }

    // A table in a display:none subtree has no stored style (getComputedStyle
    // resolves it unstored); its never-painted cells keep their own borders.
    auto table = findParentTable();
    if (table && table->style() &&
        table->style()->borderCollapse() ==
            BorderCollapseValue::CollapseBorderCollapseValue) {
        if (isHTMLTHElement() || isHTMLTableCellElement()) {
            if (parentElement()->isHTMLTableRowElement()) {
                // find tag name rules..
                auto begin = &matchedRules[0];
                auto iter = begin;
                auto end = matchedRules.data() + matchedRules.size();
                Optional<size_t> lastTagNameIndex;
                while (iter != end) {
                    if (!iter->first->isUARule()) {
                        if (iter->first->isSimpleTagSelector()) {
                            if (iter->first->selectorList()[0]
                                    .m_selector->selectorText() == name()) {
                                lastTagNameIndex = std::distance(begin, iter);
                            }
                        }
                    }
                    iter++;
                }
                Optional<CSSStyleDeclaration*> declaration;
                if (lastTagNameIndex) {
                    declaration = new CSSStyleDeclaration(document());
                }
                auto inheritBorder = [&](const TableBorder::Properties& side) {
                    CSSStyleValuePair pair;
                    pair.setValueKind(CSSStyleValuePair::Inherit);
                    for (auto key : { side.width, side.style, side.color }) {
                        pair.setKeyKind(key);
                        if (declaration) {
                            declaration->addValuePair(pair);
                        } else {
                            cssValues.push_back(pair);
                        }
                    }
                };
                inheritBorder(TableBorder::sides[TableBorder::Top]);
                inheritBorder(TableBorder::sides[TableBorder::Bottom]);
                if (!previousElementSibling()) {
                    inheritBorder(TableBorder::sides[TableBorder::Left]);
                }
                if (!nextElementSibling()) {
                    inheritBorder(TableBorder::sides[TableBorder::Right]);
                }
                if (lastTagNameIndex && declaration) {
                    CSSSelectorList sl(matchedRules[lastTagNameIndex.value()]
                                           .first->selectorList());
                    StyleRule* rule =
                        new StyleRule(std::move(sl), declaration.value());
                    matchedRules.insert(
                        lastTagNameIndex.value() + 1,
                        std::make_pair(rule, document()->documentURI()));
                }
            }
        }
    }
}

bool HTMLTablePartElement::isValidAlign(String* align)
{
    if (align->isEmpty()) {
        return false;
    }

    if (align->equalsIgnoreCase("left") || align->equalsIgnoreCase("right") ||
        align->equalsIgnoreCase("middle") ||
        align->equalsIgnoreCase("center") ||
        align->equalsIgnoreCase("-webkit-center")) {
        return true;
    }
    return false;
}

TextAlignValue HTMLTablePartElement::alignValue(String* align)
{
    STARFISH_ASSERT(!align->isEmpty());
    if (align->equalsIgnoreCase("left")) {
        return TextAlignValue::LeftTextAlignValue;
    } else if (align->equalsIgnoreCase("right")) {
        return TextAlignValue::RightTextAlignValue;
    } else if (align->equalsIgnoreCase("middle") ||
               align->equalsIgnoreCase("center")) {
        return TextAlignValue::CenterTextAlignValue;
    } else if (align->equalsIgnoreCase("-webkit-center")) {
        return TextAlignValue::WebKitCenterTextAlignValue;
    } else {
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }
}

bool HTMLTablePartElement::isValidValign(String* valign)
{
    if (valign->isEmpty()) {
        return false;
    }

    if (valign->equalsIgnoreCase("baseline") ||
        valign->equalsIgnoreCase("top") || valign->equalsIgnoreCase("middle") ||
        valign->equalsIgnoreCase("bottom")) {
        return true;
    }
    return false;
}

VerticalAlignValue HTMLTablePartElement::valignValue(String* valign)
{
    STARFISH_ASSERT(!valign->isEmpty());
    if (valign->equalsIgnoreCase("baseline")) {
        return VerticalAlignValue::BaselineVAlignValue;
    } else if (valign->equalsIgnoreCase("top")) {
        return VerticalAlignValue::TopVAlignValue;
    } else if (valign->equalsIgnoreCase("middle")) {
        return VerticalAlignValue::MiddleVAlignValue;
    } else if (valign->equalsIgnoreCase("bottom")) {
        return VerticalAlignValue::BottomVAlignValue;
    } else {
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }
}

HTMLTableElement* HTMLTablePartElement::findParentTable()
{
    Node* parent = parentNode();
    while (parent && !parent->isHTMLTableElement()) {
        parent = parent->parentNode();
    }
    if (parent == nullptr) {
        return nullptr;
    }
    return parent->asHTMLTableElement();
}

void HTMLTablePartElement::additionalBorderRules(
    CSSStyleValuePairVectorHolder& cssValues,
    HTMLTableElement::CellBorders borders)
{
    if (borders == HTMLTableElement::NoBorders) {
        return;
    }
    bool rowsOnly = borders == HTMLTableElement::SolidBordersRowsOnly;
    bool colsOnly = borders == HTMLTableElement::SolidBordersColsOnly;
    CSSStyleValuePair width(CSSStyleValuePair::BorderWidthValueKind,
                            ThinBorderWidthValue);
    if (!rowsOnly && !colsOnly) {
        width.setLengthValue(CSSLength(CSSLength::PX, 1));
    }
    CSSStyleValuePair style(CSSStyleValuePair::BorderStyleValueKind,
                            borders == HTMLTableElement::InsetBorders
                                ? InsetBorderStyleValue
                                : SolidBorderStyleValue);
    CSSStyleValuePair color;
    color.setValueKind(CSSStyleValuePair::Inherit);
    for (const auto& side : TableBorder::sides) {
        bool horizontal = side.width == TableBorder::Key::BorderTopWidth ||
                          side.width == TableBorder::Key::BorderBottomWidth;
        if ((rowsOnly && !horizontal) || (colsOnly && horizontal)) {
            continue;
        }
        width.setKeyKind(side.width);
        cssValues.push_back(width);
        style.setKeyKind(side.style);
        cssValues.push_back(style);
        color.setKeyKind(side.color);
        cssValues.push_back(color);
    }
}

void HTMLTablePartElement::additionalPadding(
    CSSStyleValuePairVectorHolder& cssValues, String* padding)
{
    CSSStyleValuePair pair;
    if (pair.updateValueUnitLengthOrCalc(
            CSSTokenValue(padding->toUTF8NonGCString()), 0)) {
        using Key = CSSStyleValuePair::KeyKind;
        for (auto key : { Key::PaddingTop, Key::PaddingRight,
                          Key::PaddingBottom, Key::PaddingLeft }) {
            pair.setKeyKind(key);
            cssValues.push_back(pair);
        }
    }
}
} // namespace Starfish
