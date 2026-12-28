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
#include "core/dom/Element.h"
#include "core/dom/HTMLElement.h"
#include "core/dom/Node.h"
#include "core/dom/NodeListImpl.h"
#include "core/dom/HTMLInputElement.h"
#include "core/dom/Traverse.h"
#include "core/dom/HTMLOptionElement.h"
#include "core/dom/HTMLLabelElement.h"

namespace Starfish {

bool isChildNode(Node* node, void* data, GCVector<Node*>* collection)
{
    Node* parent = (Node*)data;
    return node->parentNode() == data;
};

bool isChildElement(Node* node, void* data, GCVector<Node*>* collection)
{
    Node* parent = (Node*)data;
    return node->parentNode() == parent && node->isElement();
};

struct HTMLTagCollectionData : public gc {
    QualifiedName* name;
    QualifiedName* lowerName;
};

bool isSameHTMLTagName(Node* node, void* data, GCVector<Node*>* collection)
{
    HTMLTagCollectionData* tagNames = (HTMLTagCollectionData*)data;
    QualifiedName* tagName = tagNames->name;
    QualifiedName* lowerTagName = tagNames->lowerName;
    if (node->isElement()) {
        QualifiedName* testName =
            node->isHTMLElement() ? lowerTagName : tagName;
        const QualifiedName& nodeName = node->asElement()->name();
        if (nodeName.toString()->equals(testName->localName())) {
            return true;
        }
        if (testName->localName()->equals("*")) {
            return true;
        }
    }
    return false;
};

bool isSameXMLTagName(Node* node, void* data, GCVector<Node*>* collection)
{
    QualifiedName* tagName = (QualifiedName*)data;
    if (node->isElement()) {
        const QualifiedName& nodeName = node->asElement()->name();
        if (nodeName.toString()->equals(tagName->localName())) {
            return true;
        }
        if (tagName->localName()->equals("*")) {
            return true;
        }
    }
    return false;
};

bool isSameTagNameNS(Node* node, void* data, GCVector<Node*>* collection)
{
    QualifiedName* tagNameNS = (QualifiedName*)data;
    if (node->isElement()) {
        const QualifiedName& elementName = node->asElement()->name();
        if (tagNameNS->hasNamespaceURI() &&
            tagNameNS->hasSameNamespaceURI("*")) {
            if (tagNameNS->hasSameLocalName("*")) {
                return true;
            }

            if (tagNameNS->equalsLocalName(elementName)) {
                return true;
            }
        } else {
            if (tagNameNS->hasSameLocalName("*")) {
                if (tagNameNS->equalsNamespace(elementName)) {
                    return true;
                }
            }

            if (tagNameNS->equalsNamespace(elementName) &&
                tagNameNS->equalsLocalName(elementName)) {
                return true;
            }
        }
    }
    return false;
};

bool hasClassNames(Node* node, void* data, GCVector<Node*>* collection)
{
    String* classNames = (String*)data;
    if (node->isElement()) {
        Element* element = node->asElement();
        if (element->classNames().size() > 0) {
            size_t length = classNames->length();
            bool isWhiteSpaceState = true;

            UTF32String str;
            for (size_t i = 0; i < length; i++) {
                char32_t ch = classNames->charAt(i);
                if (isWhiteSpaceState) {
                    if (ch != ' ' && ch != '\n' && ch != '\t' && ch != '\f' &&
                        ch != '\r') {
                        isWhiteSpaceState = false;
                        str += ch;
                    }
                } else {
                    if (ch == ' ' || ch == '\n' || ch == '\t' || ch == '\f' ||
                        ch == '\r') {
                        isWhiteSpaceState = true;

                        String* tok = new StringDataUTF32(std::move(str));

                        if (!element->hasClassName(tok)) {
                            return false;
                        }

                        str.clear();
                    } else {
                        str += ch;
                    }
                }
            }

            if (str.length()) {
                StringDataOnStackUTF32 tok(str.data(), str.length());
                if (!element->hasClassName(&tok)) {
                    return false;
                }
            }

            return true;
        }
    }

    return false;
};

// https://html.spec.whatwg.org/multipage/browsers.html#named-access-on-the-window-object
bool isSameNamedAccess(Node* node, void* data, GCVector<Node*>* collection)
{
    QualifiedName* namedAccess = (QualifiedName*)data;

    if (node->isElement()) {
        // a, applet, area, embed, form, frameset, img, or object elements
        // that have a name content attribute whose value is name, or

        // https://html.spec.whatwg.org/multipage/forms.html#form-associated-element
        // form-associated elements : button, fieldset, input, object, output,
        // select, textarea, img
        Element* element = node->asElement();
        QualifiedName name = element->name();
        StaticStrings* ss = node->starfish()->staticStrings();
        bool shouldConsiderNameAttribute = false;
        if (name == ss->m_aTagName) {
            shouldConsiderNameAttribute = true;
        } else if (name == ss->m_areaTagName) {
            shouldConsiderNameAttribute = true;
        } else if (name == ss->m_embedTagName) {
            shouldConsiderNameAttribute = true;
        } else if (name == ss->m_formTagName) {
            shouldConsiderNameAttribute = true;
        } else if (name == ss->m_framesetTagName) {
            shouldConsiderNameAttribute = true;
        } else if (name == ss->m_imgTagName) {
            shouldConsiderNameAttribute = true;
        } else if (name == ss->m_objectTagName) {
            shouldConsiderNameAttribute = true;
        } else if (name == ss->m_buttonTagName) {
            shouldConsiderNameAttribute = true;
        } else if (name == ss->m_inputTagName) {
            shouldConsiderNameAttribute = true;
        } else if (name == ss->m_outputTagName) {
            shouldConsiderNameAttribute = true;
        } else if (name == ss->m_selectTagName) {
            shouldConsiderNameAttribute = true;
        } else if (name == ss->m_textareaTagName) {
            shouldConsiderNameAttribute = true;
        }

        if (shouldConsiderNameAttribute) {
            Optional<String*> attr = element->getAttribute(ss->m_name);
            if (attr.hasValue() &&
                attr.getValue()->equals(namedAccess->localName())) {
                return true;
            }
        }

        // HTML elements that have an id content attribute whose value is
        // name
        if (element->hasId() &&
            element->atomicId() == namedAccess->localNameAtomic()) {
            return true;
        }
    }
    return false;
};

// https://html.spec.whatwg.org/multipage/dom.html#dom-document-getelementsbyname
bool hasNameAttribute(Node* node, void* data, GCVector<Node*>* collection)
{
    if (!node->isElement()) {
        return false;
    }
    auto* element = node->asElement();
    if (!element->name().hasSameNamespaceURI(HTML_NAMESPACE)) {
        return false;
    }
    auto name =
        element->getAttribute(node->starfish()->staticStrings()->m_name);
    return name && name.value()->equals(static_cast<String*>(data));
}

struct TableRowsCollectionData : public gc {
    Node* root;
};

static void appendRowChildren(Node* parent, GCVector<Node*>* collection)
{
    for (Node* child = parent->firstChild(); child;
         child = child->nextSibling()) {
        if (child->isHTMLTableRowElement()) {
            collection->push_back(child);
        }
    }
}

bool isSameTableElement(Node* node, void* data, GCVector<Node*>* collection)
{
    if (!data) {
        if (node->isHTMLTableRowElement()) {
            return true;
        }
        return false;
    }
    // https://html.spec.whatwg.org/multipage/tables.html#dom-table-rows
    // orders rows by section, not tree order, so the whole list is built
    // when the walk visits the table's first child.
    Node* table = static_cast<TableRowsCollectionData*>(data)->root;
    if (node != table->firstChild()) {
        return false;
    }
    for (Node* child = node; child; child = child->nextSibling()) {
        if (child->isHTMLTHeadElement()) {
            appendRowChildren(child, collection);
        }
    }
    for (Node* child = node; child; child = child->nextSibling()) {
        if (child->isHTMLTableRowElement()) {
            collection->push_back(child);
        } else if (child->isHTMLTBodyElement()) {
            appendRowChildren(child, collection);
        }
    }
    for (Node* child = node; child; child = child->nextSibling()) {
        if (child->isHTMLTFootElement()) {
            appendRowChildren(child, collection);
        }
    }
    return false;
};

bool isTBodiesElement(Node* node, void* data, GCVector<Node*>* collection)
{
    if (node->isHTMLTBodyElement()) {
        return true;
    }
    return false;
}

bool isTableCellsElement(Node* node, void* data, GCVector<Node*>* collection)
{
    if (node->isHTMLTableCellElement()) {
        return true;
    }
    return false;
}

Optional<Element*> NodeListImpl::findFormItem(
    const std::function<bool(Element*)>& match) const
{
    // https://html.spec.whatwg.org/multipage/forms.html#dom-form-elements
    // A fieldset's collection is rooted at the fieldset regardless of form
    // ownership.
    // https://html.spec.whatwg.org/multipage/form-elements.html#dom-fieldset-elements
    Optional<HTMLFormElement*> form =
        m_root->isHTMLFormElement() ? m_root->asHTMLFormElement() : nullptr;
    bool images = m_formItemFilter == FormImagesFilter;
    Optional<String*> name = static_cast<String*>(m_data);
    Node* root = form && !images && form->isConnected() && form->hasId()
                     ? form->getRootNode()
                     : m_root;
    for (Optional<Node*> node = root->firstChild(); node;
         node = Traverse::next(node.value(), root)) {
        if (!node.value()->isElement()) {
            continue;
        }
        auto* element = node.value()->asElement();
        if (name &&
            !(element->hasId() && element->id()->equals(name.value())) &&
            !element
                 ->getAttributeOrEmpty(
                     element->starfish()->staticStrings()->m_name)
                 ->equals(name.value())) {
            continue;
        }
        bool member =
            form ? (images ? form->ownsImage(element)
                           : form->ownsListedElement(element))
                 : HTMLFormControl::isListedFormAssociatedElement(element);
        if (member && match(element)) {
            return element;
        }
    }
    return {};
}

bool isSelectedOption(Node* node, void* data, GCVector<Node*>* collection)
{
    return isOptionElement(node, data, collection) &&
           node->asHTMLOptionElement()->selectedness();
}

bool isOptionElement(Node* node, void* data, GCVector<Node*>* collection)
{
    if (!node->isHTMLOptionElement()) {
        return false;
    }
    auto owner = node->asHTMLOptionElement()->selectElement();
    return owner && owner.value() == static_cast<HTMLSelectElement*>(data);
}

bool isMapAreasElement(Node* node, void* data, GCVector<Node*>* collection)
{
    if (node->isHTMLAreaElement()) {
        return true;
    }
    return false;
}

bool isAssociatedLabelElement(Node* node, void* data,
                              GCVector<Node*>* collection)
{
    if (node->isHTMLLabelElement()) {
        if (node->asHTMLLabelElement()->control() == (HTMLElement*)data) {
            return true;
        }
    }
    return false;
}

void NodeListImpl::getherDescendant(GCVector<Node*>* collection,
                                    Node* root) const
{
    STARFISH_ASSERT(m_filter);
    Node* child = root->firstChild();
    while (child) {
        if (m_filter(child, m_data, collection)) {
            collection->push_back(child);
        }

        getherDescendant(collection, child);
        child = child->nextSibling();
    }
}

void NodeListImpl::getherDescendantIncludingRoot(GCVector<Node*>* collection,
                                                 Node* root) const
{
    STARFISH_ASSERT(m_filter && root);
    if (m_filter(root, m_data, collection)) {
        collection->push_back(root);
    }

    getherDescendant(collection, root);
}

size_t NodeListImpl::length() const
{
    if (m_formItemFilter != None) {
        size_t count = 0;
        findFormItem([&count](Element*) {
            ++count;
            return false;
        });
        return count;
    }
    if (m_canCache) {
        fillCacheIfNeed();
        return m_cachedNodeList.size();
    }
    GCVector<Node*> collection;
    if (m_includeRoot) {
        getherDescendantIncludingRoot(&collection, m_root);
    } else {
        getherDescendant(&collection, m_root);
    }
    return collection.size();
}

Optional<Node*> NodeListImpl::item(size_t index) const
{
    if (m_formItemFilter != None) {
        size_t position = 0;
        auto match =
            findFormItem([&](Element*) { return position++ == index; });
        if (!match) {
            return {};
        }
        return match.value();
    }
    if (m_canCache) {
        fillCacheIfNeed();
        if (index < m_cachedNodeList.size()) {
            return m_cachedNodeList[index];
        }
    } else {
        GCVector<Node*> collection;
        if (m_includeRoot) {
            getherDescendantIncludingRoot(&collection, m_root);
        } else {
            getherDescendant(&collection, m_root);
        }
        if (index < collection.size()) {
            return collection[index];
        }
    }
    return {};
}

void NodeListImpl::fillCacheIfNeed() const
{
    STARFISH_ASSERT(m_canCache);
    if (!m_isCacheValid) {
        if (m_includeRoot) {
            getherDescendantIncludingRoot(&m_cachedNodeList, m_root);
        } else {
            getherDescendant(&m_cachedNodeList, m_root);
        }
        m_isCacheValid = true;
    }
}

void NodeListImpl::setItems(GCVector<Node*>& elements)
{
    m_cachedNodeList.insert(m_cachedNodeList.end(), elements.begin(),
                            elements.end());
}
} // namespace Starfish
