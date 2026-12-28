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

#include "core/dom/Event.h"
#include "core/dom/HTMLCollection.h"
#include "core/dom/HTMLOptionElement.h"
#include "core/dom/HTMLOptGroupElement.h"
#include "core/dom/HTMLSelectElement.h"
#include "core/dom/ShadowRoot.h"
#include "core/dom/Text.h"
#include "core/dom/Traverse.h"

namespace Starfish {

HTMLOptionElement::HTMLOptionElement(Document* document)
    : HTMLOptionElement(document,
                        document->starfish()->staticStrings()->m_optionTagName,
                        String::emptyString, String::emptyString, false, false)
{
}

HTMLOptionElement::HTMLOptionElement(Document* document, String* text,
                                     String* value, bool defaultSelected)
    : HTMLOptionElement(document,
                        document->starfish()->staticStrings()->m_optionTagName,
                        text, value, defaultSelected, false)
{
}

HTMLOptionElement::HTMLOptionElement(Document* document, String* text,
                                     String* value, bool defaultSelected,
                                     bool selected)
    : HTMLOptionElement(document,
                        document->starfish()->staticStrings()->m_optionTagName,
                        text, value, defaultSelected, selected)
{
}

HTMLOptionElement::HTMLOptionElement(Document* document,
                                     const QualifiedName& qname, String* text,
                                     String* value, bool defaultSelected,
                                     bool selected)

    : HTMLFormControl(document, qname)
    , m_dirtiness(false)
    , m_selectedness(false)
{
    if (!text->equals(String::emptyString)) {
        setTextContent(text);
    }
    if (!value->equals(String::emptyString)) {
        setValue(value);
    }

    if (defaultSelected) {
        setAttribute(starfish()->staticStrings()->m_selected,
                     String::emptyString);
    }
    // The factory's fourth argument overrides the selected content attribute.
    m_selectedness = selected;
}

void* HTMLOptionElement::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(HTMLOptionElement));
    bool& typeInited = GCDescriptorCache<HTMLOptionElement>::inited;
    GC_descr& descr = GCDescriptorCache<HTMLOptionElement>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(HTMLOptionElement)] = { 0 };
        HTMLFormControl::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(HTMLOptionElement));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

// https://html.spec.whatwg.org/multipage/form-elements.html#dom-option-selected
bool HTMLOptionElement::selected()
{
    return m_selectedness;
}

void HTMLOptionElement::setSelected(bool selected)
{
    setSelectedness(selected);
    m_dirtiness = true;
    if (auto select = selectElement()) {
        select->resetSelectedness(selected ? this : nullptr);
    }
}

bool HTMLOptionElement::dirtiness()
{
    return m_dirtiness;
}

void HTMLOptionElement::setDirtiness(bool dirtiness)
{
    m_dirtiness = dirtiness;
}

// https://html.spec.whatwg.org/multipage/form-elements.html#concept-option-selectedness
bool HTMLOptionElement::selectedness()
{
    return m_selectedness;
}

void HTMLOptionElement::setSelectedness(bool selectedness)
{
    if (m_selectedness == selectedness) {
        return;
    }
    m_selectedness = selectedness;
    auto select = selectElement();
    updateSelectMarker(selectedness && select && !select->multiple() &&
                       select->displaySize() == 1);
    setNeedsStyleRecalc(StyleChangeReason::AttributeChange);
    if (isConnected()) {
        setNeedsFrameTreeBuild();
    }
}

void HTMLOptionElement::updateSelectMarker(bool visible)
{
    auto root = internalShadowRoot();
    if (visible) {
        if (!root || !root->firstChild()) {
            auto* markup =
                starfish()->staticStrings()->m_optionDropdownMarkerMarkup;
            Node* marker = createNodeWithHTML(markup)->firstChild();
            internalEnsureShadowRoot()->appendChild(marker);
        }
    } else if (root && root->firstChild()) {
        root->removeChild(root->firstChild());
    }
}

// The value IDL attribute, on getting, must return the element's value.
// On setting, the element's value content attribute must be set to the new
// value.
// https://html.spec.whatwg.org/multipage/form-elements.html#dom-option-value
String* HTMLOptionElement::value()
{
    auto value =
        getAttribute(AttributeName(starfish()->staticStrings()->m_value));
    return value ? value.value() : text();
}

void HTMLOptionElement::setValue(String* value)
{
    setAttribute(AttributeName(starfish()->staticStrings()->m_value), value);
}

bool HTMLOptionElement::isDisabled()
{
    if (disabled()) {
        return true;
    }

    for (Optional<Node*> p = parentNode(); p; p = p->parentNode()) {
        if (p->isHTMLOptGroupElement()) {
            return p->asHTMLOptGroupElement()->disabled();
        }
        if (p->isHTMLOptionElement() || p->isHTMLSelectElement() ||
            p->isHTMLHRElement() ||
            (p->isHTMLElement() && p->localName()->equals("datalist"))) {
            break;
        }
    }

    return false;
}

Optional<HTMLSelectElement*> HTMLOptionElement::selectElement()
{
    return HTMLSelectElement::ownerOfOption(parentNode());
}

String* HTMLOptionElement::text()
{
    return collectText(false);
}

// The HTML-aware text algorithm gathers text before collapsing whitespace, so
// adjacent text nodes can contribute to the same word or whitespace run.
// https://html.spec.whatwg.org/multipage/form-elements.html#get-html-aware-text-content
String* HTMLOptionElement::collectText(bool includeAltText)
{
    StringBuilder text;
    for (Optional<Node*> node = firstChild(); node;) {
        if (node->isHTMLScriptElement() || node->isSVGScriptElement() ||
            node->isHTMLImageElement()) {
            if (includeAltText && node->isHTMLImageElement()) {
                auto alt = node->asElement()->getAttributeNS(
                    {}, starfish()->staticStrings()->m_alt.localName());
                if (alt) {
                    text.appendString(alt.value());
                }
            }
            node = Traverse::nextSkippingChildren(node.value(), this);
        } else {
            if (node->isText()) {
                text.appendString(node->asText()->data());
            }
            node = Traverse::next(node.value(), this);
        }
    }
    // Every piece is a whole string, so a single text node can be reused.
    return text.finalizeToStringView()
        .string()
        ->stripAndCollapseASCIIwhitespace();
}

void HTMLOptionElement::setText(String* value)
{
    setTextContent(value);
}

String* HTMLOptionElement::label()
{
    auto label =
        getAttribute(AttributeName(starfish()->staticStrings()->m_label));
    return label ? label.value() : text();
}

void HTMLOptionElement::setLabel(String* value)
{
    setAttribute(AttributeName(starfish()->staticStrings()->m_label), value);
}

String* HTMLOptionElement::displayLabel()
{
    // Native select controls fall back to the option's text for an empty
    // label and include image alternatives in that text.
    auto label =
        getAttribute(AttributeName(starfish()->staticStrings()->m_label));
    return label && !label->isEmpty() ? label.value() : collectText(true);
}

int HTMLOptionElement::index()
{
    auto select = selectElement();
    if (!select) {
        return 0;
    }

    for (unsigned index = 0; index < select->length(); index++) {
        if (this == select->item(index))
            return index;
    }

    return 0;
}

bool HTMLOptionElement::defaultSelected()
{
    Optional<String*> val =
        getAttribute(starfish()->staticStrings()->m_selected);
    return val.hasValue();
}

bool HTMLOptionElement::handleDefaultEvent(Event* event)
{
    if (HTMLElement::handleDefaultEvent(event)) {
        return true;
    }

    if (isDisabled()) {
        return false;
    }

    if (event->isMouseEvent() || event->isTouchEvent()) {
        if (event->type()->equalsIgnoreCase("click")) {
            auto select = selectElement();

            if (select) {
                if (select->multiple()) {
                    // toggle for in multiple mode
                    if (selected()) {
                        setSelected(false);
                    } else {
                        setSelected(true);
                    }
                } else {
                    // single selection only
                    setSelected(true);
                }
            }
        }
    }

    return false;
}

void HTMLOptionElement::didAttributeChanged(QualifiedName name,
                                            Optional<String*> old, String* val,
                                            bool attributeCreated,
                                            bool attributeRemoved)
{
    HTMLFormControl::didAttributeChanged(name, old, val, attributeCreated,
                                         attributeRemoved);

    const bool isSelectedAttribute =
        name == starfish()->staticStrings()->m_selected;
    if ((isSelectedAttribute ||
         name == starfish()->staticStrings()->m_disabled) &&
        (attributeCreated || attributeRemoved)) {
        bool selectThis = false;
        if (isSelectedAttribute) {
            // :default depends on the attribute even for a dirty option.
            setNeedsStyleRecalc(StyleChangeReason::AttributeChange);
            if (!m_dirtiness) {
                selectThis = attributeCreated && !selectedness();
                setSelectedness(attributeCreated);
            }
        }
        if (auto select = selectElement()) {
            select->resetSelectedness(selectThis ? this : nullptr);
        }
    } else if (name == starfish()->staticStrings()->m_label) {
        if (attributeCreated || !old->equals(val)) {
            setNeedsFrameTreeBuild();
        }
    }
}

} // namespace Starfish
