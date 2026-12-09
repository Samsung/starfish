/*
 * Copyright (c) 2020-present Samsung Electronics Co., Ltd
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
#include "core/dom/HTMLDialogElement.h"

#include "core/dom/Document.h"
#include "core/dom/DOMException.h"
#include "core/dom/Event.h"
#include "core/dom/ExecutionContext.h"

namespace Starfish {
void* HTMLDialogElement::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(HTMLDialogElement));
    bool& typeInited = GCDescriptorCache<HTMLDialogElement>::inited;
    GC_descr& descr = GCDescriptorCache<HTMLDialogElement>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(HTMLDialogElement)] = { 0 };
        GC_set_bit(desc, GC_WORD_OFFSET(HTMLDialogElement, m_returnValue));
        HTMLElement::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(HTMLDialogElement));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

bool HTMLDialogElement::open()
{
    return hasAttribute(starfish()->staticStrings()->m_open.toString());
}

void HTMLDialogElement::setOpen(bool open)
{
    if (open) {
        setAttribute(starfish()->staticStrings()->m_open, String::emptyString);
    } else {
        removeAttribute(starfish()->staticStrings()->m_open);
    }
}

void HTMLDialogElement::show()
{
    if (hasAttribute(starfish()->staticStrings()->m_open) != SIZE_MAX) {
        return;
    }

    setAttribute(starfish()->staticStrings()->m_open, String::emptyString);
}

void HTMLDialogElement::showModal()
{
    if (hasAttribute(starfish()->staticStrings()->m_open) != SIZE_MAX) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR,
                               "InvalidStateError");
    }

    if (!isConnected()) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR,
                               "InvalidStateError");
    }

    m_isInShowModal = true;
    setAttribute(starfish()->staticStrings()->m_open, String::emptyString);
    runDialogFocusingSteps();
}

Element* HTMLDialogElement::findFocusDelegate()
{
    // Prefer a focusable descendant with autofocus.
    // Otherwise use the first focusable descendant.
    Element* firstFocusable = nullptr;
    Node* node = firstChild();
    while (node) {
        Node* next = nullptr;
        if (node->isElement()) {
            Element* e = node->asElement();
            if (e->isFocusable()) {
                if (e->hasAttribute(starfish()->staticStrings()->m_autofocus) !=
                    SIZE_MAX) {
                    return e;
                }
                if (!firstFocusable) {
                    firstFocusable = e;
                }
            }
            next = e->firstChild();
        }
        if (!next) {
            while (node && node != this && !node->nextSibling()) {
                node = node->parentNode();
            }
            if (!node || node == this) {
                break;
            }
            next = node->nextSibling();
        }
        node = next;
    }
    return firstFocusable;
}

void HTMLDialogElement::runDialogFocusingSteps()
{
    // HTML dialog focusing steps. If there is no focus delegate,
    // the dialog itself gets focus.
    Element* target = findFocusDelegate();
    if (!target) {
        target = this;
    }
    // The focusing steps do not scroll, unlike the focus() method.
    FocusOptions options;
    options.setPreventScroll(true);
    target->focus(options);
}

void HTMLDialogElement::close(String* returnValue)
{
    if (hasAttribute(starfish()->staticStrings()->m_open) == SIZE_MAX) {
        return;
    }

    m_isInShowModal = false;
    removeAttribute(starfish()->staticStrings()->m_open);

    if (returnValue->equals(String::emptyString)) {
        m_returnValue = returnValue;
    }

    String* eventType =
        executionContext()->starfish()->staticStrings()->m_close.localName();
    Event* e = new Event(executionContext(), eventType);
    dispatchEventByUA(e);
}

void HTMLDialogElement::didAttributeChanged(QualifiedName name,
                                            Optional<String*> old,
                                            String* value,
                                            bool attributeCreated,
                                            bool attributeRemoved)
{
    HTMLElement::didAttributeChanged(name, old, value, attributeCreated,
                                     attributeRemoved);
    StaticStrings* ss = starfish()->staticStrings();
    if (name == ss->m_open) {
        document()->clearDialogsInShowModalCache();
        document()->invalidFocusRingCacheIfNeeded();
    }
}

// https://html.spec.whatwg.org/#the-dialog-element: the removing steps set
// is modal to false.
void HTMLDialogElement::didNodeRemovedFromDocumentTree()
{
    HTMLElement::didNodeRemovedFromDocumentTree();
    if (m_isInShowModal) {
        m_isInShowModal = false;
        document()->clearDialogsInShowModalCache();
    }
}
} // namespace Starfish
