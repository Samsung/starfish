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
#include "core/dom/HTMLFormControlsCollection.h"
#include "core/dom/HTMLFormElement.h"
#include "core/dom/RadioNodeList.h"

namespace Starfish {
HTMLFormControlsCollection::HTMLFormControlsCollection(HTMLFormElement* form)
    : HTMLCollection(form, NodeListImpl::FormElementsFilter, nullptr)
{
}

Optional<RadioNodeListOrElement> HTMLFormControlsCollection::namedItem(
    String* name)
{
    return RadioNodeList::namedItem(m_nodeListImpl.root()->asHTMLFormElement(),
                                    name, NodeListImpl::FormElementsFilter);
}
} // namespace Starfish
