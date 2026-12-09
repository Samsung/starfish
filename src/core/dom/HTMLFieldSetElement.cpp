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
#include "core/dom/HTMLFieldSetElement.h"
#include "core/dom/HTMLCollection.h"

namespace Starfish {

void* HTMLFieldSetElement::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(HTMLFieldSetElement));
    bool& typeInited = GCDescriptorCache<HTMLFieldSetElement>::inited;
    GC_descr& descr = GCDescriptorCache<HTMLFieldSetElement>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(HTMLFieldSetElement)] = { 0 };
        HTMLFormControl::fillGCDescriptor(desc);
        GC_set_bit(desc, GC_WORD_OFFSET(HTMLFieldSetElement, m_elements));
        descr = GC_make_descriptor(desc, GC_WORD_LEN(HTMLFieldSetElement));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

String* HTMLFieldSetElement::type()
{
    return String::createASCIIString("fieldset");
}

HTMLCollection* HTMLFieldSetElement::elements()
{
    if (!m_elements) {
        m_elements =
            new HTMLCollection(this, NodeListImpl::FormElementsFilter, nullptr);
    }
    return m_elements.value();
}
} // namespace Starfish
