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
#include "Starfish.h"
#include "core/dom/RadioNodeList.h"
#include "core/dom/HTMLFormElement.h"
#include "core/dom/HTMLInputElement.h"

namespace Starfish {

RadioNodeList::RadioNodeList(HTMLFormElement* form, String* name,
                             NodeListImpl::FilterFunctionType filter)
    : NodeList(form, filter, name)
{
}

Optional<RadioNodeListOrElement> RadioNodeList::namedItem(
    HTMLFormElement* form, String* name,
    NodeListImpl::FilterFunctionType filter)
{
    if (name->isEmpty()) {
        return {};
    }
    NodeListImpl candidates(form, filter, name);
    Optional<Element*> first;
    auto second = candidates.findFormItem([&first](Element* element) {
        if (first) {
            return true;
        }
        first = element;
        return false;
    });
    if (second) {
        return RadioNodeListOrElement::createRadioNodeList(
            new RadioNodeList(form, name, filter));
    }
    if (first) {
        return RadioNodeListOrElement::createElement(first.value());
    }
    return {};
}

String* RadioNodeList::value()
{
    auto checked = getNodeListImpl().findFormItem([](Element* element) {
        return element->isHTMLInputElement() &&
               element->asHTMLInputElement()->type()->equals("radio") &&
               element->asHTMLInputElement()->checked();
    });
    return checked ? checked.value()->asHTMLInputElement()->value()
                   : String::emptyString;
}

void RadioNodeList::setValue(String* value)
{
    auto match = getNodeListImpl().findFormItem([value](Element* element) {
        return element->isHTMLInputElement() &&
               element->asHTMLInputElement()->type()->equals("radio") &&
               element->asHTMLInputElement()->value()->equals(value);
    });
    if (match) {
        // HTML's RadioNodeList.value setter sets checkedness directly. Only
        // assigning input.checked also sets the input's dirty checkedness flag.
        match.value()->asHTMLInputElement()->setCheckedness(true);
    }
}

} // namespace Starfish
