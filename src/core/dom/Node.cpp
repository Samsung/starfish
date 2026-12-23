/*
 * Copyright (c) 2015-present Samsung Electronics Co., Ltd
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

#include "core/dom/Node.h"

#include "Starfish.h"
#include "core/dom/Attr.h"
#include "core/dom/CharacterData.h"
#include "core/dom/Document.h"
#include "core/dom/HTMLDetailsElement.h"
#include "core/dom/DocumentFragment.h"
#include "core/dom/DocumentType.h"
#include "core/dom/ProcessingInstruction.h"
#include "core/dom/DOMException.h"
#include "core/dom/DOMTokenList.h"
#include "core/dom/Traverse.h"
#include "core/dom/Element.h"
#include "core/dom/HTMLCollection.h"
#include "core/dom/HTMLElement.h"
#include "core/dom/HTMLSlotElement.h"
#include "core/dom/HTMLHtmlElement.h"
#include "core/dom/HTMLTemplateElement.h"
#include "core/dom/MutationObserver.h"
#include "core/dom/MutationObservationScope.h"
#include "core/dom/NodeList.h"
#include "core/dom/SelectorQuery.h"
#include "core/dom/ShadowRoot.h"
#include "core/dom/Text.h"
#include "core/layout/Frame.h"
#include "core/layout/FrameBox.h"
#include "core/layout/FrameBlockBox.h"
#include "core/layout/FrameTableBox.h"
#include "core/layout/FrameTableCollapsedBorders.h"
#include "core/layout/FrameTreeBuilder.h"
#include "core/layout/StackingContext.h"
#include "core/layout/svg/FrameSVGBox.h"
#include "core/layout/svg/FrameSVGSVGBox.h"
#include "core/page/Window.h"
#include "core/page/BrowsingContext.h"
#include "core/page/WebView.h"
#include "core/animation/AnimationExecutor.h"
#include "core/style/CSSParser.h"
#include "core/style/CSSStyleDeclaration.h"
#include "binding/generated/NodeOrDOMStringUnion.h"

namespace Starfish {

ActiveHTMLCollectionList*
RareNodeMembers::ensureActiveHtmlCollectionListForTagName()
{
    if (m_activeHtmlCollectionListsForTagName == nullptr) {
        m_activeHtmlCollectionListsForTagName =
            new (GC) ActiveHTMLCollectionList;
    }
    return m_activeHtmlCollectionListsForTagName;
}

ActiveStringPairHTMLCollectionList*
RareNodeMembers::ensureActiveHtmlCollectionListForTagNameNS()
{
    if (m_activeHtmlCollectionListsForTagNameNS == nullptr) {
        m_activeHtmlCollectionListsForTagNameNS =
            new (GC) ActiveStringPairHTMLCollectionList;
    }
    return m_activeHtmlCollectionListsForTagNameNS;
}

ActiveHTMLCollectionList*
RareNodeMembers::ensureActiveHtmlCollectionListForClassName()
{
    if (m_activeHtmlCollectionListsForClassName == nullptr) {
        m_activeHtmlCollectionListsForClassName =
            new (GC) ActiveHTMLCollectionList;
    }
    return m_activeHtmlCollectionListsForClassName;
}

ActiveNodeListVector* RareNodeMembers::ensureActiveNodeListVectorForName()
{
    if (m_activeNodeListVectorForName == nullptr) {
        m_activeNodeListVectorForName = new (GC) ActiveNodeListVector;
    }
    return m_activeNodeListVectorForName;
}

HTMLCollection* RareNodeMembers::hasQueryInActiveHtmlCollectionList(
    ActiveHTMLCollectionList* list, String* query)
{
    for (size_t i = 0; i < list->size(); i++) {
        if ((*list)[i].first->equals(query)) {
            return (*list)[i].second;
        }
    }
    return nullptr;
}

HTMLCollection* RareNodeMembers::hasQueryInActiveHtmlCollectionList(
    ActiveStringPairHTMLCollectionList* list, std::pair<String*, String*> query)
{
    for (size_t i = 0; i < list->size(); i++) {
        if ((*list)[i].first == query) {
            return (*list)[i].second;
        }
    }
    return nullptr;
}

NodeList* RareNodeMembers::ensureQueryInActiveNodeListVectorForName(
    Node* ownerNode, String* query)
{
    ensureActiveNodeListVectorForName();
    for (size_t i = 0; i < m_activeNodeListVectorForName->size(); i++) {
        if ((*m_activeNodeListVectorForName)[i].first->equals(query)) {
            return (*m_activeNodeListVectorForName)[i].second;
        }
    }

    QualifiedName* ptr = new QualifiedName(
        AtomicString::emptyAtomicString(),
        AtomicString::createAtomicString(ownerNode->starfish(), query));

    m_activeNodeListVectorForName->emplace_back(std::make_pair(
        query,
        new NodeList(ownerNode, NodeListImpl::NamedAccessFilter, ptr, false)));
    return m_activeNodeListVectorForName->back().second;
}

GCVector<MutationObserverRegistration*>*
RareNodeMembers::ensureRegisteredMutationObservers()
{
    if (!m_registeredMutationObservers) {
        m_registeredMutationObservers =
            new (GC) GCVector<MutationObserverRegistration*>();
    }
    return m_registeredMutationObservers.getValue();
}

void RareNodeMembers::putActiveHtmlCollectionListWithQuery(
    ActiveHTMLCollectionList* list, String* query, HTMLCollection* coll)
{
    STARFISH_ASSERT(!hasQueryInActiveHtmlCollectionList(list, query));
    STARFISH_ASSERT(query);
    STARFISH_ASSERT(coll);
    list->push_back(std::make_pair(query, coll));
}

void RareNodeMembers::putActiveHtmlCollectionListWithQuery(
    ActiveStringPairHTMLCollectionList* list, std::pair<String*, String*> query,
    HTMLCollection* coll)
{
    STARFISH_ASSERT(!hasQueryInActiveHtmlCollectionList(list, query));
    STARFISH_ASSERT(query.second);
    STARFISH_ASSERT(coll);
    list->push_back(std::make_pair(query, coll));
}

void RareNodeMembers::invalidateActiveActiveNodeListCacheIfNeeded()
{
    if (m_children) {
        m_children->getNodeListImpl().invalidateCache();
    }

    if (m_activeHtmlCollectionListsForTagName) {
        for (size_t i = 0; i < m_activeHtmlCollectionListsForTagName->size();
             i++) {
            (*m_activeHtmlCollectionListsForTagName)[i]
                .second->getNodeListImpl()
                .invalidateCache();
        }
    }

    if (m_activeHtmlCollectionListsForTagNameNS) {
        for (size_t i = 0; i < m_activeHtmlCollectionListsForTagNameNS->size();
             i++) {
            (*m_activeHtmlCollectionListsForTagNameNS)[i]
                .second->getNodeListImpl()
                .invalidateCache();
        }
    }

    if (m_activeHtmlCollectionListsForClassName) {
        for (size_t i = 0; i < m_activeHtmlCollectionListsForClassName->size();
             i++) {
            (*m_activeHtmlCollectionListsForClassName)[i]
                .second->getNodeListImpl()
                .invalidateCache();
        }
    }

    if (m_childNodeList) {
        m_childNodeList->getNodeListImpl().invalidateCache();
    }
}

GetRootNodeOptions::GetRootNodeOptions()
    : GetRootNodeOptions(false)
{
}

GetRootNodeOptions::GetRootNodeOptions(bool composed)
    : m_composed(composed)
{
}

bool GetRootNodeOptions::composed() const
{
    return m_composed;
}

void GetRootNodeOptions::setComposed(bool composed)
{
    m_composed = composed;
}

StyleResolver& Node::styleResolver()
{
    if (UNLIKELY(isInShadowRoot())) {
        return parentShadowRoot()->styleResolver();
    } else if (UNLIKELY(isShadowRoot())) {
        return asShadowRoot()->styleResolver();
    } else {
        return document()->styleResolver();
    }
}

NodeList* Node::childNodes()
{
    STARFISH_ASSERT(m_document);
    auto rareData = ensureRareMembers();
    if (rareData->m_childNodeList == nullptr) {
        rareData->m_childNodeList =
            new NodeList(this, NodeListImpl::ChildNodeFilter, this, true);
    }
    return rareData->m_childNodeList;
}

static bool isNodeInNodes(Node* node, const GCVector<NodeOrDOMString>& nodes)
{
    size_t size = nodes.size();
    for (size_t i = 0; i < size; ++i) {
        if (nodes[i].isNodeValue() &&
            nodes[i].getNodeValue()->isEqualNode(node)) {
            return true;
        }
    }
    return false;
}

static Node* findViablePreviousSibling(Node* node,
                                       const GCVector<NodeOrDOMString>& nodes)
{
    Node* sibling = node->previousSibling();
    while (sibling) {
        if (!isNodeInNodes(sibling, nodes)) {
            return sibling;
        }
        sibling = sibling->previousSibling();
    }
    return nullptr;
}

static Node* findViableNextSibling(Node* node,
                                   const GCVector<NodeOrDOMString>& nodes)
{
    Node* sibling = node->nextSibling();
    while (sibling) {
        if (!isNodeInNodes(sibling, nodes)) {
            return sibling;
        }
        sibling = sibling->nextSibling();
    }
    return nullptr;
}

static Node* nodeOrStringToNode(const NodeOrDOMString& nodeOrString,
                                Document* document)
{
    if (nodeOrString.isNodeValue()) {
        return nodeOrString.getNodeValue();
    }
    return new Text(document, nodeOrString.getDOMStringValue());
}

static Node* convertNodesIntoNode(const GCVector<NodeOrDOMString>& nodes,
                                  Document* document)
{
    size_t size = nodes.size();
    if (size == 1) {
        return nodeOrStringToNode(nodes[0], document);
    }

    Node* fragment = new DocumentFragment(document);
    for (size_t i = 0; i < size; ++i) {
        fragment->appendChild(nodeOrStringToNode(nodes[i], document));
    }
    return fragment;
}

void Node::before(const GCVector<NodeOrDOMString>& nodes)
{
    Node* parent = parentNode();
    if (!parent) {
        return;
    }

    Node* viablePreviousSibling = findViablePreviousSibling(this, nodes);
    Node* node = convertNodesIntoNode(nodes, document());
    if (node) {
        parent->insertBefore(node, viablePreviousSibling
                                       ? viablePreviousSibling->nextSibling()
                                       : parent->firstChild());
    }
}

void Node::after(const GCVector<NodeOrDOMString>& nodes)
{
    Node* parent = parentNode();
    if (!parent) {
        return;
    }
    Node* viableNextSibling = findViableNextSibling(this, nodes);
    Node* node = convertNodesIntoNode(nodes, document());
    if (node) {
        parent->insertBefore(node, viableNextSibling);
    }
}

void Node::replaceWith(const GCVector<NodeOrDOMString>& nodes)
{
    Node* parent = parentNode();
    if (!parent) {
        return;
    }
    Node* viableNextSibling = findViableNextSibling(this, nodes);
    Node* node = convertNodesIntoNode(nodes, document());

    if (parent == parentNode()) {
        parent->replaceChild(node, this);
    } else {
        parent->insertBefore(node, viableNextSibling);
    }
}

String* Node::baseURI() const
{
    return document()->baseURL()->urlString();
}

Optional<String*> Node::nodeValue() const
{
    switch (nodeType()) {
    case ATTRIBUTE_NODE:
        return asAttr()->value();
    case TEXT_NODE:
    case CDATA_SECTION_NODE:
    case COMMENT_NODE:
        return asCharacterData()->data();
    case PROCESSING_INSTRUCTION_NODE:
        return asProcessingInstruction()->data();
    default:
        return nullptr;
    }
}

void Node::setNodeValue(Optional<String*> val)
{
    String* str = String::emptyString;
    if (val.hasValue()) {
        str = val.getValue();
    }

    switch (nodeType()) {
    case ATTRIBUTE_NODE:
        asAttr()->setValue(str);
        break;
    case TEXT_NODE:
    case CDATA_SECTION_NODE:
    case COMMENT_NODE:
        asCharacterData()->setData(str);
        break;
    case PROCESSING_INSTRUCTION_NODE:
        asProcessingInstruction()->setData(str);
        break;
    default:
        break;
    }
}

Optional<String*> Node::textContent() const
{
    switch (nodeType()) {
    case DOCUMENT_FRAGMENT_NODE:
    case ELEMENT_NODE: {
        // The DOM descendant text content preserves every character.
        StringBuilder sb;
        for (Node* child = firstChild(); child;
             child = Traverse::next(child, this)) {
            if (child->isText() || child->nodeType() == CDATA_SECTION_NODE) {
                sb.appendString(child->asCharacterData()->data());
            }
        }
        return sb.finalize();
    }
    case ATTRIBUTE_NODE:
        return asAttr()->value();
    case TEXT_NODE:
    case CDATA_SECTION_NODE:
    case COMMENT_NODE:
    case PROCESSING_INSTRUCTION_NODE:
        return asCharacterData()->data();
    default:
        return nullptr;
    }
}

void Node::setTextContent(Optional<String*> val)
{
    String* str = String::emptyString;
    if (val.hasValue()) {
        str = val.getValue();
    }

    ChildListMutationObservationScope scope;
    scope.startChildListMutationScope(this);
    switch (nodeType()) {
    case DOCUMENT_FRAGMENT_NODE:
    case ELEMENT_NODE: {
        // Note: This is an optimization to mimic the behavior of Chrome.
        Node* fc = firstChild();
        if (fc && !fc->nextSibling() && fc->isText()) {
            String* original = fc->asText()->data();
            if (val && !val->isEmpty() && original &&
                original->equals(val.value())) {
                return;
            }
        }

        while (firstChild()) {
            removeChild(firstChild());
        }

        if (!str->equals(String::emptyString)) {
            appendChild(new Text(document(), str));
        }
        break;
    }
    case ATTRIBUTE_NODE:
        asAttr()->setValue(str);
        break;
    case TEXT_NODE:
    case CDATA_SECTION_NODE:
    case COMMENT_NODE:
    case PROCESSING_INSTRUCTION_NODE:
        asCharacterData()->setData(str);
        break;
    default:
        break;
    }
}

Node* Node::cloneNode(bool deep)
{
    Node* newNode = clone();
    STARFISH_ASSERT(newNode);

    if (deep) {
        for (Node* child = firstChild(); child; child = child->nextSibling()) {
            Node* newChild = child->cloneNode(true);
            STARFISH_ASSERT(newChild);
            newNode->appendChild(newChild);
        }
        // A <template>'s children live in its content fragment, not in the
        // node's own child list, so the loop above does not reach them. Per
        // the HTML "cloning steps for template", clone the content children
        // only when the clone-children (deep) flag is set.
        if (isHTMLTemplateElement()) {
            DocumentFragment* srcContent = asHTMLTemplateElement()->content();
            DocumentFragment* dstContent =
                newNode->asHTMLTemplateElement()->content();
            for (Node* c = srcContent->firstChild(); c != nullptr;
                 c = c->nextSibling()) {
                dstContent->appendChild(c->cloneNode(true));
            }
        }
    }
    return newNode;
}

Node* Node::getRootNode(GetRootNodeOptions options)
{
    bool composed = options.composed();
    if (composed) {
        return getRootNode();
    } else {
        Node* n = this;
        while (n) {
            if (!n->parentNode() || n->isShadowRoot()) {
                break;
            }
            n = n->parentNode();
        }
        return n;
    }
}

Optional<HTMLSlotElement*> Node::assignedSlotInternal() const
{
    // Pseudo-elements are generated in the flat tree, not distributed as
    // light-DOM children into slots in their originating element.
    // https://drafts.csswg.org/css-shadow-1/#flat-tree
    if (isPseudoElement()) {
        return NullOption;
    }

    // "find a slot" for this node, closed-shadow aware via internalShadowRoot
    // (not subject to the scriptable assignedSlot's open-flag restriction).
    // Only elements and text are slottable; an element uses its slot= name (or
    // the default slot), text always uses the default slot.
    Node* nd = parentNode();
    if (!nd || !nd->isElement()) {
        return NullOption;
    }
    Optional<ShadowRoot*> sr = nd->asElement()->internalShadowRoot();
    if (!sr) {
        return NullOption;
    }
    if (nd->isHTMLDetailsElement() && (isElement() || isText())) {
        // The native details slots are selected by role, not slot= names.
        return nd->asHTMLDetailsElement()->slotFor(const_cast<Node*>(this));
    }

    // Manual slot assignment: "find a slot" returns the manually assigned
    // slot if it resides in this host's shadow tree
    // (https://dom.spec.whatwg.org/#finding-a-slot).
    if (sr.value()->slotAssignmentEnum() == SlotAssignmentMode::Manual) {
        if (Optional<HTMLSlotElement*> manualSlot = manualSlotAssignment()) {
            for (Node* p = manualSlot->parentNode(); p; p = p->parentNode()) {
                if (p->isShadowRoot()) {
                    if (p == sr.value()) {
                        return manualSlot;
                    }
                    break;
                }
            }
        }
        return NullOption;
    }

    String* slotName;
    if (isElement()) {
        slotName = asElement()->slot();
        if (!slotName->length()) {
            slotName = String::emptyString;
        }
    } else if (isText()) {
        slotName = String::emptyString;
    } else {
        return NullOption;
    }
    Optional<HTMLSlotElement*> slot = sr.value()->assignedSlot(slotName);
    if (slot.hasValue() && slot.value()) {
        return slot.value();
    }
    return NullOption;
}

Optional<HTMLSlotElement*> Node::findAssignedSlot()
{
    // https://dom.spec.whatwg.org/#dom-slotable-assignedslot
    // "find a slot" with the open flag set: return null if the shadow root is
    // not open (shadowRoot() returns null for closed shadow roots).
    if (!parentElement() || !parentElement()->shadowRoot()) {
        return nullptr;
    }
    return assignedSlotInternal();
}

Node* Node::renderingParentNode() const
{
    // Returns the parent in the rendering (flat) tree. A slotted node's
    // flat-tree parent is its slot (css-scoping-1 #flat-tree): the slot is
    // what it inherits from and, when the slot generates a box, lays out in.

    if (Optional<HTMLSlotElement*> slot = assignedSlotInternal()) {
        return slot.value();
    }

    // Shadow root boundary: return host element
    Node* nd = parentNode();
    if (UNLIKELY(nd && nd->isShadowRoot())) {
        return nd->asShadowRoot()->host();
    }

    return nd;
}

Node* Node::renderingBoxParentNode() const
{
    Node* nd = renderingParentNode();
    while (nd && nd->style() &&
           nd->style()->display() == DisplayValue::ContentsDisplayValue) {
        nd = nd->renderingParentNode();
    }
    return nd;
}

Node* Node::makeShadowClone()
{
    if (isSVGUseElement()) {
        return nullptr;
    }

    Node* newNode = clone();
    if (newNode) {
        for (Node* child = firstChild(); child; child = child->nextSibling()) {
            Node* newChild = child->makeShadowClone();
            if (newChild) {
                newNode->appendChild(newChild);
            }
        }
    }
    return newNode;
}

bool Node::isEqualNode(Optional<Node*> otherInput)
{
    if (!otherInput) {
        return false;
    }
    Node* other = otherInput.value();
    if (this == other) {
        return true;
    }
    if (nodeType() != other->nodeType()) {
        return false;
    }

    switch (nodeType()) {
    case DOCUMENT_TYPE_NODE: {
        DocumentType* thisNode = asDocumentType();
        DocumentType* otherNode = other->asDocumentType();
        if (!(thisNode->nodeName()->equals(otherNode->nodeName()) &&
              thisNode->publicId()->equals(otherNode->publicId()) &&
              thisNode->systemId()->equals(otherNode->systemId()))) {
            return false;
        }
        break;
    }
    case ELEMENT_NODE: {
        Element* thisNode = asElement();
        Element* otherNode = other->asElement();
        if (!(thisNode->localName()->equals(otherNode->localName())) ||
            !(thisNode->prefix() == otherNode->prefix()) ||
            !(thisNode->namespaceURI() == otherNode->namespaceURI()) ||
            !(thisNode->hasSameAttributes(otherNode))) {
            return false;
        }
        break;
    }
    case ATTRIBUTE_NODE: {
        Attr* thisAttr = asAttr();
        Attr* otherAttr = other->asAttr();
        if (!(thisAttr->localName()->equals(otherAttr->localName())) ||
            !(thisAttr->namespaceURI() == otherAttr->namespaceURI()) ||
            !(thisAttr->value()->equals(otherAttr->value()))) {
            return false;
        }
        break;
    }
    case PROCESSING_INSTRUCTION_NODE: {
        ProcessingInstruction* thisNode = asProcessingInstruction();
        ProcessingInstruction* otherNode = other->asProcessingInstruction();
        if (!(thisNode->nodeName()->equals(otherNode->nodeName()) &&
              thisNode->target()->equals(otherNode->target()) &&
              thisNode->data()->equals(otherNode->data()))) {
            return false;
        }
        break;
    }
    case TEXT_NODE:
    case CDATA_SECTION_NODE:
    case COMMENT_NODE:
        STARFISH_ASSERT(nodeValue().hasValue());
        STARFISH_ASSERT(other->nodeValue().hasValue());
        if (!nodeValue().getValue()->equals(other->nodeValue().getValue())) {
            return false;
        }
        break;
    default: {
        // for any other node, do nothing
        break;
    }
    }

    Node* child = firstChild();
    Node* otherChild = other->firstChild();
    while (child && otherChild) {
        if (!child->isEqualNode(otherChild)) {
            return false;
        }
        child = child->nextSibling();
        otherChild = otherChild->nextSibling();
    }
    if (child || otherChild) {
        return false;
    }

    return true;
}

bool Node::isSameNode(Optional<Node*> other)
{
    if (other) {
        return other.value() == this;
    }
    return false;
}

void Node::normalize()
{
    Node* node = this;
    while (Node* firstChild = node->firstChild()) {
        node = firstChild;
    }

    while (node) {
        if (node == this) {
            break;
        }

        if (node->nodeType() == TEXT_NODE && !node->isCDATASection()) {
            node = node->asText()->mergeWithTextSiblings();
        } else {
            node = Traverse::nextPostOrder(node, nullptr);
        }
    }
}

bool Node::isDescendantOf(Optional<Node*> other)
{
    // Return true if other is an ancestor of this, otherwise false
    if (!other) {
        return false;
    }
    for (Node* n = parentNode(); n; n = n->parentNode()) {
        if (n == other.value()) {
            return true;
        }
    }
    return false;
}

unsigned Node::index()
{
    STARFISH_ASSERT(parentNode());
    Node* parent = parentNode();
    Node* child = parent->firstChild();
    unsigned index = 0;

    while (child != this) {
        index++;

        STARFISH_ASSERT(child != nullptr);
        child = child->nextSibling();
    }

    return index;
}

static OverflowValue viewportOverflow(OverflowValue v)
{
    return v == ClipOverflow ? HiddenOverflow : v;
}

std::pair<OverflowValue, OverflowValue> Node::appliedOverflow()
{
    if (isDocument()) {
        HTMLElement* htmlElement = document()->rootElement();
        HTMLElement* bodyElement = document()->body();
        OverflowValue htmlOverflowX = VisibleOverflow;
        OverflowValue bodyOverflowX = VisibleOverflow;
        OverflowValue appliedOverflowX = AutoOverflow;

        if (htmlElement && htmlElement->style()) {
            htmlOverflowX = htmlElement->style()->overflowX();
        }

        if (bodyElement && bodyElement->style()) {
            bodyOverflowX = bodyElement->style()->overflowX();
        }
        // css-overflow-3 #overflow-propagation: clip applied to the viewport
        // is interpreted as hidden.
        htmlOverflowX = viewportOverflow(htmlOverflowX);
        bodyOverflowX = viewportOverflow(bodyOverflowX);

        if (htmlOverflowX == HiddenOverflow) {
            if (bodyOverflowX == VisibleOverflow ||
                bodyOverflowX == HiddenOverflow) {
                appliedOverflowX = HiddenOverflow;
            }
        } else if (bodyOverflowX == HiddenOverflow) {
            if (htmlOverflowX == VisibleOverflow) {
                appliedOverflowX = HiddenOverflow;
            }
        }

        OverflowValue htmlOverflowY = VisibleOverflow;
        OverflowValue bodyOverflowY = VisibleOverflow;
        OverflowValue appliedOverflowY = AutoOverflow;

        if (htmlElement && htmlElement->style()) {
            htmlOverflowY = htmlElement->style()->overflowY();
        }

        if (bodyElement && bodyElement->style()) {
            bodyOverflowY = bodyElement->style()->overflowY();
        }
        htmlOverflowY = viewportOverflow(htmlOverflowY);
        bodyOverflowY = viewportOverflow(bodyOverflowY);

        if (htmlOverflowY == HiddenOverflow) {
            appliedOverflowY = HiddenOverflow;
        } else if (bodyOverflowY == HiddenOverflow) {
            if (htmlOverflowY == VisibleOverflow) {
                appliedOverflowY = HiddenOverflow;
            }
        }

        return std::make_pair(appliedOverflowX, appliedOverflowY);
    }

    if (isHTMLHtmlElement()) {
        return std::make_pair(VisibleOverflow, VisibleOverflow);
    }

    ComputedStyle* s = style();
    if (!s) {
        return std::make_pair(VisibleOverflow, VisibleOverflow);
    }
    OverflowValue x = s->overflowX();
    OverflowValue y = s->overflowY();
    // css-overflow-3: a box is a scroll container in both axes or in
    // neither, so clip paired with a scrolling axis is used as hidden.
    if (x == ClipOverflow && y >= HiddenOverflow) {
        x = HiddenOverflow;
    } else if (y == ClipOverflow && x >= HiddenOverflow) {
        y = HiddenOverflow;
    }
    return std::make_pair(x, y);
}

Element* Node::firstElementChild()
{
    Node* child = firstChild();
    while (child) {
        if (child->isElement()) {
            break;
        }
        child = child->nextSibling();
    }

    if (child) {
        return child->asElement();
    } else {
        return nullptr;
    }
}

Element* Node::lastElementChild()
{
    Node* child = lastChild();
    while (child) {
        if (child->isElement()) {
            break;
        }
        child = child->previousSibling();
    }

    if (child) {
        return child->asElement();
    } else {
        return nullptr;
    }
}

Element* Node::nextElementSibling()
{
    Node* sibling = nextSibling();
    while (sibling) {
        if (sibling->isElement()) {
            break;
        }
        sibling = sibling->nextSibling();
    }

    if (sibling) {
        return sibling->asElement();
    } else {
        return nullptr;
    }
}

Element* Node::previousElementSibling()
{
    Node* sibling = previousSibling();
    while (sibling) {
        if (sibling->isElement()) {
            break;
        }
        sibling = sibling->previousSibling();
    }

    if (sibling) {
        return sibling->asElement();
    } else {
        return nullptr;
    }
}

unsigned long Node::childElementCount()
{
    unsigned long count = 0;
    Node* child = firstChild();
    while (child) {
        if (child->isElement()) {
            count++;
        }
        child = child->nextSibling();
    }
    return count;
}

void Node::prepend(const GCVector<NodeOrDOMString>& nodes)
{
    Node* node = convertNodesIntoNode(nodes, document());
    insertBefore(node, firstChild());
}

void Node::append(const GCVector<NodeOrDOMString>& nodes)
{
    Node* node = convertNodesIntoNode(nodes, document());
    appendChild(node);
}

void Node::replaceChildren(const GCVector<NodeOrDOMString>& nodes)
{
    // https://dom.spec.whatwg.org/#dom-parentnode-replacechildren
    // Avoid allocating a throwaway empty DocumentFragment when clearing.
    Node* node = nullptr;
    if (!nodes.empty()) {
        // 1. Convert nodes into a node given this's node document.
        node = convertNodesIntoNode(nodes, document());

        // 2. Ensure pre-insertion validity of node into this before null.
        // Must happen before removing any existing children so a failed
        // validation leaves this unchanged.
        validatePreinsert(node, nullptr);
    }

    // 3. Replace all with node within this.
    ChildListMutationObservationScope scope;
    scope.startChildListMutationScope(this);
    while (Node* child = firstChild()) {
        removeChild(child);
    }
    if (node) {
        appendChild(node);
    }
    // "replace all" always queues a mutation record with null siblings.
    scope.clearSiblings();
}

Node* Node::nearestParentElement()
{
    Node* t = this;
    while (t && !t->isHTMLElement() && !t->isDocument() && !t->isSVGElement()) {
        t = t->parentNode();
    }

    return t;
}

static void setSiblingsNeedsStyleRecalcIfNeededWithStateChange(Node* startNode,
                                                               int oldState,
                                                               int newState)
{
    Node* node = startNode->nextSibling();
    while (node) {
        if (node->isElement()) {
            int stateDamageMap = 0;
            if (node->style()) {
                stateDamageMap =
                    node->style()->styleDamageSourceNodeStateDOMTreeMap();
            }

            if ((stateDamageMap & oldState) | (stateDamageMap & newState)) {
                node->setNeedsStyleRecalc(
                    Node::StyleChangeReason::ElementStateChangeDomTree);
            }
        }

        node = node->nextSibling();
    }
}

static void setChildrenNeedsStyleRecalcIfNeededWithStateChange(Node* startNode,
                                                               int oldState,
                                                               int newState)
{
    Node* child = startNode->firstChild();
    while (child) {
        if (child->isElement()) {
            int stateDamageMap = 0;
            if (child->style()) {
                stateDamageMap =
                    child->style()->styleDamageSourceNodeStateDOMTreeMap();
            }

            if ((stateDamageMap & oldState) | (stateDamageMap & newState)) {
                child->setNeedsStyleRecalc(
                    Node::StyleChangeReason::ElementStateChangeDomTree);
            }
        }
        child = child->nextSibling();
    }
}

void Node::setState(NodeState state, bool enable)
{
    int newState = m_state;

    if (state == NodeStateNormal) {
        newState = 0;
    } else {
        if (enable) {
            newState = newState | state;
        } else {
            newState = newState & ~state;
        }
    }

    if (m_state != newState) {
        invalidateHasStyle();
        int oldState = m_state;
        m_state = newState;

        if (document()->doesParticipateInRendering()) {
            StyleResolver::StyleDamageSource cmr;
            int stateDamageMap = 0;
            if (style() && style()->styleDamageSource()) {
                cmr = style()->styleDamageSource();
                stateDamageMap = style()->styleDamageSourceNodeStateMap();
            } else {
                cmr = StyleResolver::StyleDamageSource::NoDamage;
            }

            if (cmr &
                StyleResolver::StyleDamageSource::StyleDamageFromElementState) {
                if ((stateDamageMap & oldState) | (stateDamageMap & newState)) {
                    m_needsStyleRecalc = true;
                    if (renderingParentNode()) {
                        renderingParentNode()->setChildNeedsStyleRecalc();
                    }
                }
            }

            setSiblingsNeedsStyleRecalcIfNeededWithStateChange(this, oldState,
                                                               newState);
            setChildrenNeedsStyleRecalcIfNeededWithStateChange(this, oldState,
                                                               newState);
        }

        window()->browsingContext()->setNeedsStyleRecalc();

        didStateChanged(oldState, newState);
    }
}

unsigned Node::nodeLength() const
{
    switch (nodeType()) {
    case DOCUMENT_TYPE_NODE:
        return 0;
    case TEXT_NODE:
    case CDATA_SECTION_NODE:
    case PROCESSING_INSTRUCTION_NODE:
    case COMMENT_NODE:
        return this->asCharacterData()->length();
    default:
        unsigned childCount = 0;
        Node* child = firstChild();
        while (child) {
            childCount++;
            child = child->nextSibling();
        }
        return childCount;
    }
    STARFISH_ASSERT_NOT_REACHED();
    return 0;
}

bool Node::isSpecificTypeNodeFollowing(NodeType type) const
{
    Node* next = Traverse::next(this, nullptr);
    while (next) {
        if (next->nodeType() == type) {
            return true;
        }
        next = Traverse::next(next, nullptr);
    }
    return false;
}

bool Node::isSpecificTypeNodePreceding(NodeType type) const
{
    Node* prev = Traverse::previous(this, nullptr);
    while (prev) {
        if (prev->nodeType() == type) {
            return true;
        }
        prev = Traverse::previous(prev, nullptr);
    }
    return false;
}

unsigned short isPreceding(const Node* node, const Node* isPrec,
                           const Node* refNode)
{
    if (node == isPrec) {
        return Node::DOCUMENT_POSITION_PRECEDING;
    } else if (node == refNode) {
        return Node::DOCUMENT_POSITION_FOLLOWING;
    }

    for (Node* child = node->firstChild(); child != nullptr;
         child = child->nextSibling()) {
        unsigned short result = isPreceding(child, isPrec, refNode);
        if (result != 0) {
            return result;
        }
    }
    return 0;
}

unsigned short Node::compareDocumentPosition(Node* other)
{
    // spec does not say what to do when other is nullptr
    if (!other) {
        return DOCUMENT_POSITION_DISCONNECTED;
    }

    if (this == other) {
        return 0;
    }

    Attr* attr1 = nodeType() == ATTRIBUTE_NODE ? asAttr() : nullptr;
    Attr* attr2 =
        other->nodeType() == ATTRIBUTE_NODE ? other->asAttr() : nullptr;

    Node* node1 = attr1 ? attr1->ownerElement() : this;
    Node* node2 = attr2 ? attr2->ownerElement() : other;
    const Node* root = isDocument() ? this : getRootNode();

    if (!node1 || !node2) {
        return DOCUMENT_POSITION_DISCONNECTED +
               DOCUMENT_POSITION_IMPLEMENTATION_SPECIFIC +
               (this > other ? DOCUMENT_POSITION_PRECEDING
                             : DOCUMENT_POSITION_FOLLOWING);
    }

    if (attr1 && attr2 && node1 == node2 && node1) {
        auto& v = attr1->ownerElement()->attributesVector();
        for (size_t i = 0; i < v.size(); i++) {
            const QualifiedName& attrName = v[i].name();
            if (attr1 && attrName == attr1->qname()) {
                return DOCUMENT_POSITION_IMPLEMENTATION_SPECIFIC +
                       DOCUMENT_POSITION_FOLLOWING;
            }

            if (attr2 && attrName == attr2->qname()) {
                return DOCUMENT_POSITION_IMPLEMENTATION_SPECIFIC +
                       DOCUMENT_POSITION_PRECEDING;
            }
        }
    }

    // spec does not say what to do for node's connection
    // follow other browsers
    if (node1->isConnected() != node2->isConnected() ||
        node1->getRootNode() != node2->getRootNode()) {
        unsigned short result = isPreceding(root, other, this);
        if (result == 0) {
            result = DOCUMENT_POSITION_FOLLOWING;
        }

        return DOCUMENT_POSITION_DISCONNECTED +
               DOCUMENT_POSITION_IMPLEMENTATION_SPECIFIC + result;
    }

    if ((attr1 == nullptr && node1->contains(node2)) ||
        (attr2 && node1 == node2)) {
        return DOCUMENT_POSITION_CONTAINED_BY + DOCUMENT_POSITION_FOLLOWING;
    }

    if ((attr2 == nullptr && node2->contains(node1)) ||
        (attr1 && node1 == node2)) {
        return DOCUMENT_POSITION_CONTAINS + DOCUMENT_POSITION_PRECEDING;
    }

    unsigned short result = isPreceding(root, node2, node1);
    if (result == 0) {
        result = DOCUMENT_POSITION_FOLLOWING;
    }

    return result;
}

// https://dom.spec.whatwg.org/#locate-a-namespace
static Optional<String*> locateNamespace(Node* node, Optional<String*> prefix)
{
    switch (node->nodeType()) {
    case Node::NodeType::ELEMENT_NODE: {
        Element* element = node->asElement();
        // If its namespace is not null and its namespace prefix is prefix,
        // then return namespace.
        const QualifiedName& name = element->name();
        if (name.namespaceURI().hasValue() && name.hasSamePrefix(prefix)) {
            return name.namespaceURI().getValue().string();
        }

        // If it has an attribute whose namespace is the XMLNS namespace,
        // namespace prefix is "xmlns", and local name is prefix, or if
        // prefix is null and it has an attribute whose namespace is the
        // XMLNS namespace, namespace prefix is null, and local name is
        // "xmlns", then return its value if it is not the empty string,
        // and null otherwise.
        auto& v = element->attributesVector();
        for (size_t i = 0; i < v.size(); i++) {
            const QualifiedName& attrName = v[i].name();
            if (attrName.hasSameNamespaceURI(XMLNS_NAMESPACE) &&
                ((attrName.hasSamePrefix("xmlns") &&
                  attrName.hasSameLocalName(prefix)) ||
                 (!prefix.hasValue() && !attrName.hasPrefix() &&
                  attrName.hasSameLocalName("xmlns")))) {
                return v[i].value();
            }
        }

        // If its parent element is null, then return null.
        // Return the result of running locate a namespace on its parent
        // element using prefix.
        return node->parentElement()
                   ? locateNamespace(node->parentElement(), prefix)
                   : Optional<String*>();
    }
    case Node::NodeType::DOCUMENT_NODE:
        // If its document element is null, then return null.
        // Return the result of running locate a namespace on its document
        // element using prefix.
        return node->asDocument()->documentElement()
                   ? locateNamespace(node->asDocument()->documentElement(),
                                     prefix)
                   : Optional<String*>();
    case Node::NodeType::DOCUMENT_TYPE_NODE:
    case Node::NodeType::DOCUMENT_FRAGMENT_NODE:
        // Return null.
        return Optional<String*>();
    case Node::NodeType::ATTRIBUTE_NODE:
        // If its element is null, then return null.
        // Return the result of running locate a namespace on its element
        // using prefix.
        return node->asAttr()->ownerElement()
                   ? locateNamespace(node->asAttr()->ownerElement(), prefix)
                   : Optional<String*>();
    default:
        // If its parent element is null, then return null.
        // Return the result of running locate a namespace on its parent
        // element using prefix.
        return node->parentElement()
                   ? locateNamespace(node->parentElement(), prefix)
                   : Optional<String*>();
    }
}

// https://dom.spec.whatwg.org/#locate-a-namespace-prefix
static Optional<String*> locateNamespacePrefix(Element* element,
                                               Optional<String*> namespaceUri)
{
    // If element’s namespace is namespace and its namespace prefix is not null,
    // then return its namespace prefix.
    QualifiedName name = element->name();
    if (name.hasSameNamespaceURI(namespaceUri) && name.prefix().hasValue()) {
        return name.prefixString();
    }

    // If element has an attribute whose namespace prefix is "xmlns" and value
    // is namespace, then return element’s first such attribute’s local name.
    auto& v = element->attributesVector();
    for (size_t i = 0; i < v.size(); i++) {
        if (v[i].name().prefix().hasValue()) {
            if (v[i].name().prefix().getValue().string()->equals("xmlns")) {
                if (v[i].name().namespaceURI().hasValue()) {
                    if (v[i].name().hasSameNamespaceURI(namespaceUri)) {
                        return v[i].name().localName();
                    }
                }
            }
        }
    }

    // If element’s parent element is not null, then return the result of
    // running locate a namespace prefix on that element using namespace.
    if (element->parentElement() != nullptr) {
        return locateNamespacePrefix(element->parentElement(), namespaceUri);
    }

    // Return null.
    return Optional<String*>();
}

// https://dom.spec.whatwg.org/#dom-node-lookupprefix
Optional<String*> Node::lookupPrefix(Optional<String*> namespaceUri)
{
    // If namespace is null or the empty string, then return null.
    if (!namespaceUri.hasValue() || namespaceUri.getValue()->equals("")) {
        return Optional<String*>();
    }

    switch (nodeType()) {
    case ELEMENT_NODE:
        // Return the result of locating a namespace prefix for it using
        // namespace.
        return locateNamespacePrefix(asElement(), namespaceUri);
    case DOCUMENT_NODE: {
        // Return the result of locating a namespace prefix for its document
        // element, if its document element is non-null, and null otherwise.
        Element* documentElement = asDocument()->documentElement();
        if (documentElement) {
            return locateNamespacePrefix(documentElement, namespaceUri);
        } else {
            return Optional<String*>();
        }
    }
    case DOCUMENT_TYPE_NODE:
    case DOCUMENT_FRAGMENT_NODE:
        return Optional<String*>();
    case ATTRIBUTE_NODE:
        // Return the result of locating a namespace prefix for its element, if
        // its element is non-null, and null otherwise.
        if (asAttr()->ownerElement()) {
            return locateNamespacePrefix(asAttr()->ownerElement(),
                                         namespaceUri);
        }
        return Optional<String*>();
    default: {
        // Return the result of locating a namespace prefix for its parent
        // element, if its parent element is non-null, and null otherwise.
        Element* parent = parentElement();
        if (parent) {
            return locateNamespacePrefix(parent, namespaceUri);
        } else {
            return Optional<String*>();
        }
    }
    }
    return String::emptyString;
}

// https://dom.spec.whatwg.org/#dom-node-lookupnamespaceuri
Optional<String*> Node::lookupNamespaceURI(Optional<String*> prefix)
{
    // If prefix is the empty string, then set it to null.
    if (prefix.hasValue() && prefix.getValue()->equals(String::emptyString)) {
        prefix = Optional<String*>();
    }
    // Return the result of running locate a namespace for the context object
    // using prefix.
    return locateNamespace(this, prefix);
}

// https://dom.spec.whatwg.org/#dom-node-isdefaultnamespace
bool Node::isDefaultNamespace(Optional<String*> namespaceUri)
{
    // If namespace is the empty string, then set it to null.
    if (namespaceUri.hasValue() &&
        namespaceUri.getValue()->equals(String::emptyString)) {
        namespaceUri = Optional<String*>();
    }

    // Let defaultNamespace be the result of running locate a namespace for
    // context object using null.
    Optional<String*> defaultNamespace = locateNamespace(this, nullptr);
    if (defaultNamespace.hasValue() != namespaceUri.hasValue()) {
        return false;
    }

    // Return true if defaultNamespace is the same as namespace, and false
    // otherwise.
    return defaultNamespace.hasValue()
               ? defaultNamespace.getValue()->equals(namespaceUri.getValue())
               : true;
}

HTMLCollection* Node::children()
{
    if (!hasRareMembers()) {
        ensureRareMembers();
    } else if (m_rareNodeMembers->m_children) {
        return m_rareNodeMembers->m_children;
    }

    m_rareNodeMembers->m_children =
        new HTMLCollection(this, NodeListImpl::ChildElementFilter, this, true);
    return m_rareNodeMembers->m_children;
}

DOMTokenList* Node::classList()
{
    if (isElement()) {
        if (!hasRareMembers()) {
            ensureRareMembers();
        } else if (m_rareNodeMembers->m_domTokenList) {
            return m_rareNodeMembers->m_domTokenList;
        }

        m_rareNodeMembers->m_domTokenList =
            new DOMTokenList(asElement(), starfish()->staticStrings()->m_class);
        return m_rareNodeMembers->m_domTokenList;
    }
    return nullptr;
}

NamedNodeMap* Node::attributes()
{
    return nullptr;
}

Node* Node::getDoctypeChild()
{
    for (Node* c = firstChild(); c != nullptr; c = c->nextSibling()) {
        if (c->isDocumentType()) {
            return c;
        }
    }
    return nullptr;
}

void Node::validatePreinsert(Node* node, Optional<Node*> child) // (node, child)
{
    // 4.2.1 pre-insertion validity
    if (!(isDocument() || isElement() || isDocumentFragment())) {
        throw new DOMException(
            executionContext(), DOMException::HIERARCHY_REQUEST_ERR,
            "Parent is not a Document, DocumentFragment, or Element node.");
    }

    for (Node* p = this; p != nullptr; p = p->parentNode()) {
        if (p == node) {
            throw new DOMException(
                executionContext(), DOMException::HIERARCHY_REQUEST_ERR,
                "Node is a host-including inclusive ancestor of parent.");
        }
    }

    if (child && child->parentNode() != this) {
        throw new DOMException(
            executionContext(), DOMException::Code::NOT_FOUND_ERR,
            "Child is not null and its parent is not parent.");
    }
    if (!(node->isDocumentType() || node->isElement() || node->isText() ||
          node->isProcessingInstruction() || node->isComment() ||
          node->isDocumentFragment())) {
        throw new DOMException(executionContext(),
                               DOMException::HIERARCHY_REQUEST_ERR,
                               "Node is not a DocumentFragment, DocumentType, "
                               "Element, Text, ProcessingInstruction, or "
                               "Comment.");
    }
    if ((node->isText() && isDocument()) ||
        (node->isDocumentType() && !isDocument())) {
        throw new DOMException(executionContext(),
                               DOMException::HIERARCHY_REQUEST_ERR,
                               "Either node is a Text node and parent is a "
                               "document, or node is a doctype and parent is "
                               "not a document.");
    }
    if (isDocument()) {
        if (node->isDocumentFragment()) {
            Node* nodeChild = node->firstChild();
            unsigned childElementCount = 0;
            while (nodeChild) {
                if (nodeChild->isElement()) {
                    childElementCount++;
                } else if (nodeChild->isText()) {
                    throw new DOMException(
                        executionContext(), DOMException::HIERARCHY_REQUEST_ERR,
                        "If node has more than one element child or has a Text "
                        "node child. Otherwise, if node has one element child "
                        "and "
                        "either parent has an element child, child is a "
                        "doctype, "
                        "or child is not null and a doctype is following "
                        "child.");
                }
                nodeChild = nodeChild->nextSibling();
            }
            if (childElementCount > 1) {
                throw new DOMException(
                    executionContext(), DOMException::HIERARCHY_REQUEST_ERR,
                    "If node has more than one element child or has a Text "
                    "node child. Otherwise, if node has one element child and "
                    "either parent has an element child, child is a doctype, "
                    "or child is not null and a doctype is following child.");
            }
            if (childElementCount == 1) {
                Node* c = firstChild();
                while (c) {
                    if (c->isElement()) {
                        throw new DOMException(
                            executionContext(),
                            DOMException::HIERARCHY_REQUEST_ERR,
                            "If node has more than one element child or has a "
                            "Text "
                            "node child. Otherwise, if node has one element "
                            "child and "
                            "either parent has an element child, child is a "
                            "doctype, "
                            "or child is not null and a doctype is following "
                            "child.");
                    }
                    c = c->nextSibling();
                }
                if (child && (child->isDocumentType() ||
                              child->isSpecificTypeNodeFollowing(
                                  NodeType::DOCUMENT_TYPE_NODE))) {
                    throw new DOMException(
                        executionContext(), DOMException::HIERARCHY_REQUEST_ERR,
                        "If node has more than one element child or has a Text "
                        "node child. Otherwise, if node has one element child "
                        "and "
                        "either parent has an element child, child is a "
                        "doctype, "
                        "or child is not null and a doctype is following "
                        "child.");
                }
            }
        } else if (node->isElement()) {
            Node* c = firstChild();
            while (c) {
                if (c->isElement()) {
                    throw new DOMException(
                        executionContext(), DOMException::HIERARCHY_REQUEST_ERR,
                        "parent has an element child, child is "
                        "a doctype, or child is not null and a "
                        "doctype is following child.");
                }
                c = c->nextSibling();
            }
            if (child && (child->isDocumentType() ||
                          child->isSpecificTypeNodeFollowing(
                              NodeType::DOCUMENT_TYPE_NODE))) {
                throw new DOMException(executionContext(),
                                       DOMException::HIERARCHY_REQUEST_ERR,
                                       "parent has an element child, child is "
                                       "a doctype, or child is not null and a "
                                       "doctype is following child.");
            }
        } else if (node->isDocumentType()) {
            Node* c = firstChild();
            while (c) {
                if (c->isDocumentType() || (!child && c->isElement())) {
                    throw new DOMException(
                        executionContext(), DOMException::HIERARCHY_REQUEST_ERR,
                        "parent has a doctype child, child is "
                        "non-null and an element is preceding "
                        "child, or child is null and parent has "
                        "an element child.");
                }
                c = c->nextSibling();
            }
            if (child &&
                child->isSpecificTypeNodePreceding(NodeType::ELEMENT_NODE)) {
                throw new DOMException(executionContext(),
                                       DOMException::HIERARCHY_REQUEST_ERR,
                                       "parent has a doctype child, child is "
                                       "non-null and an element is preceding "
                                       "child, or child is null and parent has "
                                       "an element child.");
            }
        }
    }
}

bool Node::isInDocumentScope()
{
    Node* t = this;
    while (t) {
        if (t->isDocument()) {
            return true;
        }
        if (t->isShadowRoot()) {
            return t->asShadowRoot()->host()->isInDocumentScope();
        }
        t = t->parentNode();
    }
    return false;
}

bool Node::isInDocumentScopeAndDocumentParticipateInRendering()
{
    Node* t = this;
    while (t) {
        if (t->isDocument()) {
            return t->asDocument()->doesParticipateInRendering();
        }
        if (t->isShadowRoot()) {
            return t->asShadowRoot()
                ->host()
                ->isInDocumentScopeAndDocumentParticipateInRendering();
        }
        t = t->parentNode();
    }
    return false;
}

static void notifyNodeInsertedToDocumentTree(Node* head, Node* node)
{
    // adopt node
    if (node->document() != head->document()) {
        auto oldDocument = node->document();
        node->setDocument(head->document());
        node->didNodeAdopted(oldDocument);
    }

    if (head->isConnected()) {
        node->setConnected();
    }

    node->didNodeInsertedToDocumentTree();
    Node* child = node->firstChild();
    while (child) {
        notifyNodeInsertedToDocumentTree(head, child);
        child = child->nextSibling();
    }

    // A shadow tree is in its host's document scope, but it does not hang off
    // firstChild() -- so it has to be walked explicitly. Without this, a tree
    // populated while its host was still detached never gets the notification:
    // a <style> in it would never register its sheet, which is the order a
    // custom element uses when it attaches its shadow root in the constructor.
    if (node->isElement()) {
        Optional<ShadowRoot*> shadowRoot =
            node->asElement()->internalShadowRoot();
        if (shadowRoot) {
            notifyNodeInsertedToDocumentTree(head, shadowRoot.value());
        }
    }
}

static void setChildrenNeedsStyleRecalc(Node* node)
{
    node->setNeedsStyleRecalc(Node::JustNeedsRecalcSelf);

    RenderingSiblingIterator iter(node->firstRenderingChild());
    while (true) {
        Optional<Node*> child = iter.next();
        if (!child) {
            break;
        }
        setChildrenNeedsStyleRecalc(child.value());
    }
}

static void didInsertNode(Node* self, Node* child)
{
    ChildListMutationObservationScope scope;
    scope.startChildListMutationScope(self);
    scope.childAdded(child);
    scope.enqueueChildListMutationRecordIfNeeds();

    child->setParentNode(self);
    self->document()->updateRangesForInsertedChild(self, child);

    Node* parent = self;
    while (parent) {
        parent->didNodeInserted(self, child);
        parent = parent->parentNode();
    }
    if (self->isInDocumentScope()) {
        notifyNodeInsertedToDocumentTree(self, child);
        if (self->document()->doesParticipateInRendering()) {
            // Don't set every child to recalc with
            // StyleChangeReason::DOMTreeChange damage If we want to implement
            // has(..) selector, we need to implement another damage type
            child->setSiblingsNeedsStyleRecalcIfNeeded(
                Node::StyleChangeReason::DOMTreeChange);
            setChildrenNeedsStyleRecalc(child);
        }
    }
}

Node* Node::appendChild(Node* child)
{
    if (!isContainerNode()) {
        throw new DOMException(executionContext(),
                               DOMException::HIERARCHY_REQUEST_ERR,
                               "This node type does not support this method.");
    }

    // spec does not say what to do when child is null
    STARFISH_ASSERT(child);

    validatePreinsert(child, nullptr);

    if (child->isDocumentFragment()) {
        ChildListMutationObservationScope scope;
        scope.startChildListMutationScope(this);

        ChildListMutationObservationScope scopeForFragment;
        scopeForFragment.startChildListMutationScope(child);
        while (Node* nd = child->firstChild()) {
            child->removeChild(nd);
            scopeForFragment.updateSiblingIfNeeds(nd, true);
            appendChild(nd);
        }
        return child;
    }

    if (child->parentNode()) {
        Node* p = child->parentNode();
        child = p->removeChild(child);
    }

    STARFISH_ASSERT(child->parentNode() == nullptr);
    STARFISH_ASSERT(child->nextSibling() == nullptr);
    STARFISH_ASSERT(child->previousSibling() == nullptr);

    if (m_lastChild) {
        child->setPreviousSibling(m_lastChild);
        m_lastChild->setNextSibling(child);
    } else {
        m_firstChild = child;
    }
    m_lastChild = child;

    didInsertNode(this, child);

    return child;
}

Node* Node::insertBefore(Node* child, Optional<Node*> childRef)
{
    // Spec does not say what to do when node is null
    if (child == nullptr) {
        throw new DOMException(executionContext(),
                               DOMException::HIERARCHY_REQUEST_ERR,
                               "Node is null.");
    }

    validatePreinsert(child, childRef);

    if (!childRef) {
        return appendChild(child);
    }
    if (child == childRef.value()) {
        return child;
    }

    if (child->isDocumentFragment()) {
        ChildListMutationObservationScope scope;
        scope.startChildListMutationScope(this);

        ChildListMutationObservationScope scopeForFragment;
        scopeForFragment.startChildListMutationScope(child);
        while (Node* nd = child->firstChild()) {
            child->removeChild(nd);
            scopeForFragment.updateSiblingIfNeeds(nd, true);
            insertBefore(nd, childRef.value());
        }
        return child;
    }

    if (child->parentNode()) {
        child->parentNode()->removeChild(child);
    }

    STARFISH_ASSERT(child->parentNode() == nullptr);
    STARFISH_ASSERT(child->nextSibling() == nullptr);
    STARFISH_ASSERT(child->previousSibling() == nullptr);

    Node* prev = childRef->previousSibling();
    childRef->setPreviousSibling(child);
    STARFISH_ASSERT(m_lastChild != prev);
    if (prev) {
        STARFISH_ASSERT(m_firstChild != childRef.value());
        prev->setNextSibling(child);
    } else {
        STARFISH_ASSERT(m_firstChild == childRef.value());
        m_firstChild = child;
    }

    child->setPreviousSibling(prev);
    child->setNextSibling(childRef.value());

    didInsertNode(this, child);

    return child;
}

void Node::validateReplace(Node* node, Node* child) // node, child
{
    // 4.2.1 replace validity
    if (!(isDocument() || isDocumentFragment() || isElement())) {
        throw new DOMException(
            executionContext(), DOMException::HIERARCHY_REQUEST_ERR,
            "Parent is not a Document, DocumentFragment, or Element node.");
    }

    for (Node* p = this; p != nullptr; p = p->parentNode()) {
        if (p == node) {
            throw new DOMException(
                executionContext(), DOMException::HIERARCHY_REQUEST_ERR,
                "Node is a host-including inclusive ancestor of parent.");
        }
    }

    if (child != nullptr && child->parentNode() != this) {
        throw new DOMException(
            executionContext(), DOMException::Code::NOT_FOUND_ERR,
            "Child is not null and its parent is not parent.");
    }
    if (!(node->isDocumentType() || node->isDocumentFragment() ||
          node->isElement() || node->isText() ||
          node->isProcessingInstruction() || node->isComment())) {
        throw new DOMException(executionContext(),
                               DOMException::HIERARCHY_REQUEST_ERR,
                               "Node is not a DocumentFragment, DocumentType, "
                               "Element, Text, ProcessingInstruction, or "
                               "Comment.");
    }
    if ((node->isText() && isDocument()) ||
        (node->isDocumentType() && !isDocument())) {
        throw new DOMException(executionContext(),
                               DOMException::HIERARCHY_REQUEST_ERR,
                               "Either node is a Text node and parent is a "
                               "document, or node is a doctype and parent is "
                               "not a document.");
    }
    if (isDocument()) {
        if (node->isDocumentFragment()) {
            Node* nodeChild = node->firstChild();
            unsigned childElementCount = 0;
            while (nodeChild) {
                if (nodeChild->isElement()) {
                    childElementCount++;
                } else if (nodeChild->isText()) {
                    throw new DOMException(executionContext(),
                                           DOMException::HIERARCHY_REQUEST_ERR,
                                           "node has a Text node child.");
                }
                nodeChild = nodeChild->nextSibling();
            }
            if (childElementCount > 1) {
                throw new DOMException(executionContext(),
                                       DOMException::HIERARCHY_REQUEST_ERR,
                                       "node has more than one element child.");
            }
            if (childElementCount == 1) {
                Node* c = firstChild();
                while (c) {
                    if (c->isElement() && c != child) {
                        throw new DOMException(
                            executionContext(),
                            DOMException::HIERARCHY_REQUEST_ERR,
                            "node has one element child and parent has"
                            "an element child that is not child.");
                    }
                    c = c->nextSibling();
                }

                if (child && child->isSpecificTypeNodeFollowing(
                                 NodeType::DOCUMENT_TYPE_NODE)) {
                    throw new DOMException(
                        executionContext(), DOMException::HIERARCHY_REQUEST_ERR,
                        "node has one element child and doctype"
                        "is following child.");
                }
            }
        } else if (node->isElement()) {
            Node* c = firstChild();
            while (c) {
                if (c->isElement() && c != child) {
                    throw new DOMException(
                        executionContext(), DOMException::HIERARCHY_REQUEST_ERR,
                        "parent has an element child that is "
                        "not child or a doctype is following "
                        "child.");
                }
                c = c->nextSibling();
            }
            if (child && child->isSpecificTypeNodeFollowing(
                             NodeType::DOCUMENT_TYPE_NODE)) {
                throw new DOMException(executionContext(),
                                       DOMException::HIERARCHY_REQUEST_ERR,
                                       "doctype is following child.");
            }
        } else if (node->isDocumentType()) {
            Node* c = firstChild();
            while (c) {
                if (c->isDocumentType() && c != child) {
                    throw new DOMException(
                        executionContext(), DOMException::HIERARCHY_REQUEST_ERR,
                        "parent has an element child that is "
                        "not child or a doctype is following "
                        "child.");
                }
                c = c->nextSibling();
            }
            if (child &&
                child->isSpecificTypeNodePreceding(NodeType::ELEMENT_NODE)) {
                throw new DOMException(executionContext(),
                                       DOMException::HIERARCHY_REQUEST_ERR,
                                       "doctype is following child.");
            }
        }
    }
}

Node* Node::replaceChild(Node* child, Node* childToRemove)
{
    STARFISH_ASSERT(child);

    validateReplace(child, childToRemove);

    STARFISH_ASSERT(childToRemove);
    STARFISH_ASSERT(childToRemove->parentNode() == this);

    if (child == childToRemove) {
        Node* next = childToRemove->nextSibling();
        removeChild(childToRemove);
        insertBefore(child, next);
        return childToRemove;
    }
    if (child->parentNode()) {
        child->parentNode()->removeChild(child);
    }

    ChildListMutationObservationScope scope;
    scope.startChildListMutationScope(this);

    insertBefore(child, childToRemove);
    Node* removed = removeChild(childToRemove);
    scope.updateSiblingIfNeeds(childToRemove, true);
    return removed;
}

void notifyNodeRemoveFromDocumentTree(Node* node)
{
    node->clearConnected();
    node->didNodeRemovedFromDocumentTree();
    Node* child = node->firstChild();
    while (child) {
        notifyNodeRemoveFromDocumentTree(child);
        child = child->nextSibling();
    }

    // Mirror of the insertion walk: the shadow tree leaves document scope with
    // its host, so its <style> sheets must be unregistered too -- otherwise the
    // shadow resolver keeps a sheet whose element is gone.
    if (node->isElement()) {
        Optional<ShadowRoot*> shadowRoot =
            node->asElement()->internalShadowRoot();
        if (shadowRoot) {
            notifyNodeRemoveFromDocumentTree(shadowRoot.value());
        }
    }
}

Node* Node::removeChild(Node* child)
{
    STARFISH_ASSERT(child);

    if (child->parentNode() != this) {
        throw new DOMException(executionContext(), DOMException::NOT_FOUND_ERR,
                               "Child's parent is not parent.");
    }

    Frame* old = child->frame();
    if (old) {
        if (frame() && frame()->isFrameBlockBox() &&
            frame()->asFrameBlockBox()->hasBlockFlow() &&
            old->parent() == frame() &&
            frame()->style()->display() == DisplayValue::BlockDisplayValue &&
            old->style()->display() == DisplayValue::BlockDisplayValue &&
            !child->nextSibling()) {
            frame()->removeChild(old);
            child->setFrame(nullptr);
            setNeedsLayout();
        } else if (old->isFrameBox() && old->isAbsolutePositioned() &&
                   old->parent() && !old->parent()->isFrameTableObjectBox() &&
                   !child->isSVGChildElement()) {
            // An out-of-flow box never changes how its siblings are wrapped
            // (it joins whatever inline run or container it appears in and
            // does not split inlines), so its frame can be detached in place;
            // the siblings' frames stay valid. Rebuilding the containing
            // block's whole subtree instead was the largest per-mutation cost
            // for content made of absolutely positioned boxes.
            old->parent()->removeChild(old);
            FrameTreeBuilder::clearTree(child);
            markAncestorStackingContextVisibleRectDirty();
            webView()->setNeedsEstablishesStackingContext();
            setNeedsLayout();
        } else {
            child->setNeedsFrameTreeBuild();
        }
    } else if (child->style() && child->style()->display() ==
                                     DisplayValue::ContentsDisplayValue) {
        // A display:contents child owns no frame, but its descendants' frames
        // sit under this node's frame; rebuild so they do not outlive it.
        child->setNeedsFrameTreeBuild();
    }

    if (document()) {
        document()->willNodeBeRemoved(this, child);
    }

    Node* prevChild = child->previousSibling();
    Node* nextChild = child->nextSibling();

    if (nextChild) {
        nextChild->setPreviousSibling(prevChild);
    }
    if (prevChild) {
        prevChild->setNextSibling(nextChild);
    }
    if (m_firstChild == child) {
        m_firstChild = nextChild;
    }
    if (m_lastChild == child) {
        m_lastChild = prevChild;
    }

    ChildListMutationObservationScope scope;
    scope.startChildListMutationScope(this);
    scope.childRemoved(child);

    child->setPreviousSibling(nullptr);
    child->setNextSibling(nullptr);
    child->setParentNode(nullptr);

    if (isInDocumentScope() && document()->doesParticipateInRendering()) {
        notifyNodeRemoveFromDocumentTree(child);
    }

    // Don't set every child to recalc with StyleChangeReason::DOMTreeChange
    // damage If we want to implement has(..) selector, we need to implement
    // another damage type
    if (firstChild()) {
        firstChild()->setSiblingsNeedsStyleRecalcIfNeeded(
            Node::StyleChangeReason::DOMTreeChange);
    }

    Node* parent = this;
    while (parent) {
        parent->didNodeRemoved(this, child);
        parent = parent->parentNode();
    }

    return child;
}

Node* Node::parserAppendChild(Node* child)
{
    STARFISH_ASSERT(child);
    STARFISH_ASSERT(child->parentNode() == nullptr);
    STARFISH_ASSERT(child->nextSibling() == nullptr);
    STARFISH_ASSERT(child->previousSibling() == nullptr);

    if (m_lastChild) {
        child->setPreviousSibling(m_lastChild);
        m_lastChild->setNextSibling(child);
    } else {
        m_firstChild = child;
    }
    m_lastChild = child;

    child->setParentNode(this);

    ChildListMutationObservationScope scope;
    scope.startChildListMutationScope(this);
    scope.childAdded(child);

    if (isInDocumentScope()) {
        notifyNodeInsertedToDocumentTree(this, child);
    }

    Node* parent = this;
    while (parent) {
        parent->didNodeInserted(this, child);
        parent = parent->parentNode();
    }

    setChildrenNeedsStyleRecalc(child);

    return child;
}

void Node::parserRemoveChild(Node* child)
{
    document()->willNodeBeRemoved(this, child);

    Node* prevChild = child->previousSibling();
    Node* nextChild = child->nextSibling();

    if (nextChild) {
        nextChild->setPreviousSibling(prevChild);
    }
    if (prevChild) {
        prevChild->setNextSibling(nextChild);
    }
    if (m_firstChild == child) {
        m_firstChild = nextChild;
    }
    if (m_lastChild == child) {
        m_lastChild = prevChild;
    }

    ChildListMutationObservationScope scope;
    scope.startChildListMutationScope(this);
    scope.childRemoved(child);

    child->setPreviousSibling(nullptr);
    child->setNextSibling(nullptr);
    child->setParentNode(nullptr);

    if (isInDocumentScope()) {
        notifyNodeRemoveFromDocumentTree(child);
    }

    Node* parent = this;
    while (parent) {
        parent->didNodeRemoved(this, child);
        parent = parent->parentNode();
    }
}

void Node::parserInsertBefore(Node* child, Node* childRef)
{
    STARFISH_ASSERT(child);

    if (childRef == nullptr) {
        appendChild(child);
        return;
    }

    STARFISH_ASSERT(childRef->parentNode() == this);
    if (childRef->previousSibling() == child || childRef == child) {
        // nothing to do
        return;
    }

    if (child == childRef) {
        return;
    }
    if (child->parentNode()) {
        child->parentNode()->removeChild(child);
    }

    STARFISH_ASSERT(child->parentNode() == nullptr);
    STARFISH_ASSERT(child->nextSibling() == nullptr);
    STARFISH_ASSERT(child->previousSibling() == nullptr);

    Node* prev = childRef->previousSibling();
    childRef->setPreviousSibling(child);
    STARFISH_ASSERT(m_lastChild != prev);
    if (prev) {
        STARFISH_ASSERT(m_firstChild != childRef);
        prev->setNextSibling(child);
    } else {
        STARFISH_ASSERT(m_firstChild == childRef);
        m_firstChild = child;
    }

    child->setParentNode(this);
    child->setPreviousSibling(prev);
    child->setNextSibling(childRef);
    document()->updateRangesForInsertedChild(this, child);

    ChildListMutationObservationScope scope;
    scope.startChildListMutationScope(this);
    scope.childAdded(child);

    Node* parent = this;
    while (parent) {
        parent->didNodeInserted(this, child);
        parent = parent->parentNode();
    }

    if (isInDocumentScope()) {
        notifyNodeInsertedToDocumentTree(this, child);
    }

    setChildrenNeedsStyleRecalc(child);
}

void Node::parserTakeAllChildrenFrom(Node* oldParent)
{
    while (Node* child = oldParent->firstChild()) {
        oldParent->parserRemoveChild(child);
        parserAppendChild(child);
    }
}

struct HTMLTagCollectionData : public gc {
    QualifiedName* name;
    QualifiedName* lowerName;
};

HTMLCollection* Node::getElementsByTagName(String* name)
{
    QualifiedName qname(
        AtomicString::emptyAtomicString(),
        AtomicString::createAtomicString(window()->starfish(), name));
    return getElementsByTagName(qname);
}

HTMLCollection* Node::getElementsByTagName(QualifiedName qualifiedName)
{
    RareNodeMembers* rareData = ensureRareMembers();
    ActiveHTMLCollectionList* activeLists =
        rareData->ensureActiveHtmlCollectionListForTagName();
    HTMLCollection* list = rareData->hasQueryInActiveHtmlCollectionList(
        activeLists, qualifiedName.localName());
    if (list) {
        return list;
    }
    if (document()->typeIsXML()) {
        list = new HTMLCollection(this, NodeListImpl::XMLTagNameFilter,
                                  new QualifiedName(qualifiedName), true);
    } else {
        HTMLTagCollectionData* data = new HTMLTagCollectionData;
        data->name = new QualifiedName(qualifiedName);
        data->lowerName = new QualifiedName(
            AtomicString::emptyAtomicString(),
            AtomicString::createAttrAtomicString(window()->starfish(),
                                                 qualifiedName.localName()));
        list = new HTMLCollection(this, NodeListImpl::HTMLTagNameFilter, data,
                                  true);
    }
    rareData->putActiveHtmlCollectionListWithQuery(
        activeLists, qualifiedName.localName(), list);
    return list;
}

HTMLCollection* Node::getElementsByTagNameNS(Optional<String*> ns, String* name)
{
    if (ns.hasValue() && ns.getValue()->equals(String::emptyString)) {
        ns = Optional<String*>();
    }

    QualifiedName qName(document()->createAttributeNameNS(ns, name));
    RareNodeMembers* rareData = ensureRareMembers();
    ActiveStringPairHTMLCollectionList* activeLists =
        rareData->ensureActiveHtmlCollectionListForTagNameNS();
    HTMLCollection* list = rareData->hasQueryInActiveHtmlCollectionList(
        activeLists,
        std::make_pair(qName.hasNamespaceURI()
                           ? qName.namespaceURI().getValue().string()
                           : nullptr,
                       qName.localName()));
    if (list) {
        return list;
    }

    if (isElement()) {
        list = new HTMLCollection(this, NodeListImpl::TagNameNSFilter,
                                  new QualifiedName(qName), true, false);
    } else {
        STARFISH_ASSERT(isDocument());
        list = new HTMLCollection(this, NodeListImpl::TagNameNSFilter,
                                  new QualifiedName(qName), true, true);
    }

    rareData->putActiveHtmlCollectionListWithQuery(
        activeLists,
        std::make_pair(qName.hasNamespaceURI()
                           ? qName.namespaceURI().getValue().string()
                           : nullptr,
                       qName.localName()),
        list);
    return list;
}

HTMLCollection* Node::getElementsByClassName(String* classNames)
{
    RareNodeMembers* rareData = ensureRareMembers();
    ActiveHTMLCollectionList* activeLists =
        rareData->ensureActiveHtmlCollectionListForClassName();
    HTMLCollection* list =
        rareData->hasQueryInActiveHtmlCollectionList(activeLists, classNames);
    if (list) {
        return list;
    }

    list = new HTMLCollection(this, NodeListImpl::ClassNamesFilter, classNames,
                              true);
    rareData->putActiveHtmlCollectionListWithQuery(activeLists, classNames,
                                                   list);
    return list;
}

void Node::parseSelector(GCVector<CSSSelectorList*>& selectorListContainer,
                         String* selectors)
{
    if (selectors->equals(String::emptyString)) {
        throw new DOMException(executionContext(), DOMException::SYNTAX_ERR,
                               "Failed to execute 'querySelector' on "
                               "'Document': The provided selector is empty.");
    }

    CSSParser parser(this);
    RefPtr<CSSToken> token = parser.makeToken(selectors);

    GCVector<StyleRuleBase*> nullVec;
    parser.parseStyleRule(token, nullVec,
                          CSSParser::AllowedRulesType::RegularRules,
                          &selectorListContainer, true);

    if (selectorListContainer.size() < 1) {
        throw new DOMException(executionContext(), DOMException::SYNTAX_ERR,
                               "Failed to execute 'querySelector' on "
                               "'Document': The provided selector is invalid.");
    }
}

Element* Node::querySelector(String* selectors)
{
    GCVector<CSSSelectorList*> selectorListContainer;
    parseSelector(selectorListContainer, selectors);

    SelectorQuery selectorQuery(selectorListContainer);
    return selectorQuery.queryFirst(*this);
}

NodeList* Node::querySelectorAll(String* selectors)
{
    GCVector<CSSSelectorList*> selectorListContainer;
    parseSelector(selectorListContainer, selectors);

    SelectorQuery selectorQuery(selectorListContainer);
    return selectorQuery.queryAll(*this);
}

void Node::propagateMarkChildNeedsFrameTreeBuild()
{
    Node* n = this;
    while (n) {
        n->markChildNeedsFrameTreeBuild();
        n = n->renderingParentNode();
    }
}

void Node::markAncestorStackingContextVisibleRectDirty()
{
    Node* n = this;
    while (n) {
        Frame* f = n->frame();
        if (f) {
            f->markAncestorStackingContextVisibleRectDirty();
            return;
        }
        if (n->isElement() && n->style() &&
            n->style()->display() != DisplayValue::NoneDisplayValue) {
            // Rendered but its box is not rebuilt yet: the context its old
            // box owned cannot get this mark, so it must not be carried over
            // to the new box.
            n->webView()->prevStackingContextVisibleRects()[n].outdated = true;
        }
        n = n->renderingParentNode();
    }
}

void Node::setNeedsFrameTreeBuild()
{
    if (!document()->doesParticipateInRendering()) {
        return;
    }

    markAncestorStackingContextVisibleRectDirty();
    window()->browsingContext()->setNeedsFrameTreeBuild();

    Frame* old = frame();
    if (old) {
        // fast path for SVG
        if (UNLIKELY(isSVGChildElement())) {
            if (old->parent()) {
                Node* node = renderingParentNode();
                while (node) {
                    if (node->childNeedsFrameTreeBuild()) {
                        break;
                    }
                    node->markChildNeedsFrameTreeBuild();
                    node = node->renderingParentNode();
                }

                old->parent()->removeChild(old);
                return;
            }
        }

        Frame* blockParent = FrameTreeBuilder::
            findNearestBlockStartPositionOfFrameTreeBuildCandidate(
                old->parent());
        if (!blockParent) {
            blockParent = document()->frame();
        }

        STARFISH_ASSERT(blockParent);
        FrameTreeBuilder::needsFrameTreeBuildFromChildrenOfThisFrame(
            blockParent);
    } else {
        if (isElement() && !needsFrameTreeBuild()) {
            if (renderingBoxParentNode() && renderingBoxParentNode()->frame()) {
                Frame* blockParent = FrameTreeBuilder::
                    findNearestBlockStartPositionOfFrameTreeBuildCandidate(
                        renderingBoxParentNode()->frame());
                if (blockParent) {
                    FrameTreeBuilder::
                        needsFrameTreeBuildFromChildrenOfThisFrame(blockParent);
                    return;
                }
            }

            markNeedsFrameTreeBuild();
            Node* node = renderingParentNode();
            while (node) {
                if (node->childNeedsFrameTreeBuild()) {
                    break;
                }
                node->markChildNeedsFrameTreeBuild();
                node = node->renderingParentNode();
            }
        }
    }
}

void Node::setNeedsFrameTreeBuildWithoutSelf()
{
    if (!document()->doesParticipateInRendering()) {
        return;
    }

    markAncestorStackingContextVisibleRectDirty();
    if (isDocument() && frame() && frame()->firstChild()) {
        // A whole-document rebuild marks no node below the document, yet it
        // can change every box (a web font arriving re-measures all text).
        // The root element's box owns the document's contexts.
        if (StackingContext* sc =
                frame()->firstChild()->asFrameBox()->stackingContext()) {
            sc->markVisibleRectDirtyInSubtree();
        }
    }
    window()->browsingContext()->setNeedsFrameTreeBuild();

    if (needsFrameTreeBuild()) {
        return;
    }

    Frame* old = frame();
    if (old) {
        Frame* blockParent = FrameTreeBuilder::
            findNearestBlockStartPositionOfFrameTreeBuildCandidate(old);
        if (!blockParent) {
            blockParent = document()->frame();
        }

        STARFISH_ASSERT(blockParent);
        FrameTreeBuilder::needsFrameTreeBuildFromChildrenOfThisFrame(
            blockParent);
    } else {
        if (isElement()) {
            if (renderingBoxParentNode() && renderingBoxParentNode()->frame()) {
                Frame* blockParent = FrameTreeBuilder::
                    findNearestBlockStartPositionOfFrameTreeBuildCandidate(
                        renderingBoxParentNode()->frame());
                if (blockParent) {
                    FrameTreeBuilder::
                        needsFrameTreeBuildFromChildrenOfThisFrame(blockParent);
                    return;
                }
            }

            markNeedsFrameTreeBuild();
            Node* node = renderingParentNode();
            while (node) {
                if (node->childNeedsFrameTreeBuild()) {
                    break;
                }
                node->markChildNeedsFrameTreeBuild();
                node = node->renderingParentNode();
            }
        }
    }
}

// Store the direction from the input to the style that read it. A shadow
// root's parent for this purpose is its host.
Node* Node::hasStyleParent() const
{
    return isShadowRoot() ? asShadowRoot()->host() : parentNode();
}

void Node::recordHasStyleDependency(Node* input, Node* dependent)
{
    auto markDown = [](Node* parent, Node* child) {
        parent->m_hasChildDependingOnHasStyle = true;
        child->m_hasStyleDependsOnParent = true;
    };
    if (input == dependent->hasStyleParent()) {
        markDown(input, dependent);
        return;
    }
    if (dependent == input->hasStyleParent()) {
        input->m_affectsHasStyleOfAncestor = true;
        return;
    }
    // A rendered parent hop through a slot can join distinct DOM branches.
    // Connect them through their common shadow-including ancestor.
    auto depth = [](Node* node) {
        size_t result = 0;
        for (; node; node = node->hasStyleParent()) {
            ++result;
        }
        return result;
    };
    size_t inputDepth = depth(input);
    size_t dependentDepth = depth(dependent);
    while (input != dependent) {
        if (inputDepth >= dependentDepth) {
            input->m_affectsHasStyleOfAncestor = true;
            input = input->hasStyleParent();
            --inputDepth;
        }
        if (dependentDepth > inputDepth) {
            Node* parent = dependent->hasStyleParent();
            if (!parent) {
                return;
            }
            markDown(parent, dependent);
            dependent = parent;
            --dependentDepth;
        }
    }
}

void Node::invalidateDependentHasStyles()
{
    if (!isConnected() || !document()->doesParticipateInRendering()) {
        return;
    }
    // Consume each edge once. Until the next style read all subjects it led
    // to are already dirty. Matching puts back only edges still in use.
    bool schedule = false;
    GCVector<Node*> pending;
    Node* node = this;
    do {
        if (node->m_hasRelationalStyle) {
            node->m_hasRelationalStyle = false;
            node->markNeedsStyleRecalc();
            node->clearNeedsStyleRecalcForAnimation();
            if (auto* parent = node->renderingParentNode()) {
                parent->setChildNeedsStyleRecalc();
            }
            schedule = true;
        }
        if (node->m_hasChildDependingOnHasStyle) {
            node->m_hasChildDependingOnHasStyle = false;
            for (Node* child = node->firstChild(); child;
                 child = child->nextSibling()) {
                if (child->m_hasStyleDependsOnParent) {
                    child->m_hasStyleDependsOnParent = false;
                    pending.push_back(child);
                }
            }
            if (node->isElement()) {
                auto shadow = node->asElement()->internalShadowRoot();
                if (shadow && shadow->m_hasStyleDependsOnParent) {
                    shadow->m_hasStyleDependsOnParent = false;
                    pending.push_back(shadow.value());
                }
            }
        }
        if (node->m_affectsHasStyleOfAncestor) {
            node->m_affectsHasStyleOfAncestor = false;
            if (Node* parent = node->hasStyleParent()) {
                node = parent;
                continue;
            }
        }
        if (pending.empty()) {
            break;
        }
        node = pending.back();
        pending.pop_back();
    } while (true);
    if (schedule) {
        window()->browsingContext()->setNeedsStyleRecalc();
    }
}

void Node::setNeedsStyleRecalcForAnimation()
{
    if (!m_needsStyleRecalc) {
        m_needsStyleRecalc = true;
        m_needsStyleRecalcOnlyForAnimation = true;
    }

    if (renderingParentNode()) {
        renderingParentNode()->setChildNeedsStyleRecalc();
    }

    window()->browsingContext()->setNeedsStyleRecalc();
}

void Node::setNeedsStyleRecalc(StyleChangeReason reason, bool scheduleRendering)
{
    if (!isInDocumentScopeAndDocumentParticipateInRendering()) {
        return;
    }

    invalidateHasStyle();
    m_needsStyleRecalcOnlyForAnimation = false;

    if (reason <= StyleChangeReason::AttributeChange || isShadowRoot()) {
        if (!m_needsStyleRecalc) {
            m_needsStyleRecalc = true;
        }

        if (renderingParentNode()) {
            renderingParentNode()->setChildNeedsStyleRecalc();
        }
    } else {
        StyleResolver::StyleDamageSource cmr;
        if (style() && style()->styleDamageSource()) {
            cmr = style()->styleDamageSource();
        } else {
            cmr = StyleResolver::StyleDamageSource::NoDamage;
        }

        if (cmr & reason) {
            m_needsStyleRecalc = true;
            if (renderingParentNode()) {
                renderingParentNode()->setChildNeedsStyleRecalc();
            }
        }
    }

    if (reason) {
        // siblings
        setSiblingsNeedsStyleRecalcIfNeeded(reason);

        // children
        setChildrenNeedsStyleRecalcIfNeeded(reason);
    }

    if (scheduleRendering) {
        window()->browsingContext()->setNeedsStyleRecalc();
    } else {
        window()
            ->browsingContext()
            ->setNeedsStyleRecalcWithoutSchedulingRendering();
    }
}

// HTML auto directionality depends on contained text or a control's live
// value. A slottable can also supply the first strong character of its slot.
void Node::invalidateAutoDirectionality()
{
    if (!isInDocumentScope()) {
        return;
    }
    if (isHTMLElement()) {
        auto* html = asHTMLElement();
        bool bdi = html->name().equalsLocalName(staticStrings()->m_bdiTagName);
        if (m_hasDirAttribute || bdi) {
            String* dir = html->dir();
            if (dir->equals("auto") || (bdi && dir->isEmpty())) {
                setNeedsStyleRecalc(StyleChangeReason::AttributeChange);
            }
        }
    }
    if (isSlotted()) {
        if (auto slot = assignedSlotInternal()) {
            slot->invalidateAutoDirectionality();
        }
    }
}

void Node::setSiblingsNeedsStyleRecalcIfNeeded(StyleChangeReason reason)
{
    Node* node = nextSibling();
    while (node) {
        if (node->isElement()) {
            StyleResolver::StyleDamageSource cmr;
            if (node->style() && node->style()->styleDamageSource()) {
                cmr = node->style()->styleDamageSource();
            } else {
                cmr = StyleResolver::StyleDamageSource::NoDamage;
            }

            if (cmr & reason) {
                node->m_needsStyleRecalc = true;
                if (node->renderingParentNode()) {
                    node->renderingParentNode()->setChildNeedsStyleRecalc();
                }
            }
        }

        node = node->nextSibling();
    }
}

void Node::setChildrenNeedsStyleRecalcIfNeeded(StyleChangeReason reason)
{
    RenderingSiblingIterator iter(firstRenderingChild());
    while (true) {
        Optional<Node*> child = iter.next();
        if (!child) {
            break;
        }
        if (child->isElement()) {
            StyleResolver::StyleDamageSource cmr;
            if (child->style() && child->style()->styleDamageSource()) {
                cmr = child->style()->styleDamageSource();
            } else {
                cmr = StyleResolver::StyleDamageSource::NoDamage;
            }
            if (cmr & reason) {
                child->m_needsStyleRecalc = true;
                if (child->renderingParentNode()) {
                    child->renderingParentNode()->setChildNeedsStyleRecalc();
                }
            }
            child->setChildrenNeedsStyleRecalcIfNeeded(reason);
        }
    }
}

void Node::setNeedsLayout(Optional<ComputedStyle*> newStyle)
{
    if (!isInDocumentScopeAndDocumentParticipateInRendering()) {
        return;
    }

    window()->browsingContext()->setNeedsLayout();
    Frame* frame = this->frame();
    if (frame) {
        frame->propagateMarkNeedsLayout(newStyle);
    }
}

void Node::setNeedsSVGViewportContentLayout()
{
    if (!isInDocumentScopeAndDocumentParticipateInRendering()) {
        return;
    }

    Frame* frame = this->frame();
    if (!frame || !frame->isFrameSVGBox()) {
        // No SVG box to scope the layout to (the frame tree may not be built
        // yet, or this is the <svg> element itself, whose own box is laid out
        // by the surrounding flow).
        setNeedsLayout();
        return;
    }

    FrameSVGSVGBox* viewport = frame->asFrameSVGBox()->outmostSVGViewportBox();
    if (!viewport || !viewport->node()) {
        setNeedsLayout();
        return;
    }

    // No propagateMarkNeedsLayout(): the queued pass lays out the viewport's
    // whole content, and leaving per-frame layout bits set for a layout that
    // never runs would outlive this change.
    window()->browsingContext()->addSVGViewportNeedingContentLayout(viewport);
}

void Node::setNeedsPainting()
{
    if (!isInDocumentScopeAndDocumentParticipateInRendering()) {
        return;
    }

    webView()->markNeedsPaintingConsiderInRendering();

    Frame* frame = this->frame();
    if (frame) {
        frame->markNeedsPainting();
        // The table paints the collapsed borders of its parts, maybe in
        // another layer than the part (e.g. a composited row).
        if (FrameTableBox* table =
                FrameTableBox::collapsedBordersOwner(frame)) {
            table->markNeedsPainting();
            CollapsedBorders::invalidateParts(table);
        }
    }
}

void Node::setNeedsComposite()
{
    if (!isInDocumentScopeAndDocumentParticipateInRendering()) {
        return;
    }

    window()->browsingContext()->setNeedsComposite();
}

void Node::didComputedStyleChanged(ComputedStyle* oldStyle,
                                   ComputedStyle* newStyle,
                                   Optional<StyleResolveContext*> ctx)
{
    if (newStyle && frame()) {
        bool wasRoot = frame()->needToEstablishBlockFormattingContext();
        frame()->computeStyleFlags();
        // The change marked the formatting context that the content was in.
        // Now it has its own, which is laid out only if it is marked itself.
        if (!wasRoot && frame()->needToEstablishBlockFormattingContext()) {
            frame()->markNeedsLayout();
        }
    }
    if (newStyle) {
        m_canBeCountingRoot =
            newStyle->counterIncrement() || newStyle->counterReset();
        m_canBeQuoteRoot = newStyle->hasQuote();
    } else {
        m_canBeCountingRoot = false;
        m_canBeQuoteRoot = false;
    }
}

void Node::didNodeInserted(Node* parent, Node* newChild)
{
    if (parent == this) {
        invalidateHasStyle();
    }
    if (newChild->isText() || newChild->firstChild() ||
        newChild->isHTMLSlotElement()) {
        invalidateAutoDirectionality();
    }
    if (parent == this) {
        // HTML insertion steps apply in disconnected trees as well.
        Traverse::traverse(newChild, [](Node* node) {
            if (node->isHTMLDetailsElement()) {
                node->asHTMLDetailsElement()->ensureExclusivity(false);
            }
        });
    }
    if (hasRareMembers()) {
        m_rareNodeMembers->invalidateActiveActiveNodeListCacheIfNeeded();
    }
    if (m_canBeCountingRoot) {
        document()->notifyCountingOutdated();
    }
    if (m_canBeQuoteRoot) {
        document()->notifyQuoteOutdated();
    }
}

void Node::didNodeRemoved(Node* parent, Node* oldChild)
{
    if (parent == this) {
        invalidateHasStyle();
    }
    if (oldChild->isText() || oldChild->firstChild() ||
        oldChild->isHTMLSlotElement()) {
        invalidateAutoDirectionality();
    }
    if (hasRareMembers()) {
        m_rareNodeMembers->invalidateActiveActiveNodeListCacheIfNeeded();
    }
    if (m_canBeCountingRoot) {
        document()->notifyCountingOutdated();
    }
    if (m_canBeQuoteRoot) {
        document()->notifyQuoteOutdated();
    }
}

static void clearStyle(Element* element)
{
    STARFISH_ASSERT(element != nullptr);

    Node* child = element->firstChild();
    while (child != nullptr) {
        if (child->isElement() == true) {
            child->clearNeedsStyleRecalc();
            if (child->style() != nullptr) {
                child->setStyle(nullptr);
                clearStyle(child->asElement());
            }
        } else {
            child->setStyle(nullptr);
        }
        child = child->nextSibling();
    }
}

void Node::clearCachedStyleRecursively()
{
    setStyle(nullptr);
    if (isElement()) {
        clearStyle(asElement());
    }
}

void Node::didNodeRemovedFromDocumentTree()
{
    if (document()->activeElement() == this) {
        document()->browsingContext()->releaseFocusedNode(this);
    }

    if (m_isRegisteredToObserverBefore) {
        document()->finalizeObservation(this);
    }

    clearDidPrepareAnimation();

    if (isElement()) {
        // Running transitions/animations are retired by the per element state
        // checks that style resolution drives, and a node outside the tree
        // never gets resolved again. Retire them here instead, or the entry
        // keeps the element - and with it the removed subtree and its
        // wrappers - alive for as long as the document lives.
        //
        // This walk runs once per removed element, so the empty executor -
        // every element on a page that animates nothing - is checked without
        // touching the executor's containers or the view's registration.
        AnimationExecutor* executor = document()->animationExecutor();
        if (executor->activeTransitions().size() ||
            executor->activeAnimations().size()) {
            executor->removeEntriesOfElement(asElement());
            webView()->updateActiveAnimationExecutorRegistration(executor);
        }
    }

    setState(NodeStateNormal, false);
    clearCachedStyleRecursively();
    FrameTreeBuilder::clearTree(this);
}

RareNodeMembers* Node::ensureRareMembers()
{
    STARFISH_ASSERT(!isElement());
    if (m_rareNodeMembers == nullptr) {
        m_rareNodeMembers = new RareNodeMembers();
    }
    STARFISH_ASSERT(!m_rareNodeMembers->isRareElementMembers());
    return m_rareNodeMembers;
}

void Node::invalidateNodeListCacheDueToChangeClassNameOfDescendant()
{
    if (hasRareMembers()) {
        if (m_rareNodeMembers->m_activeHtmlCollectionListsForClassName) {
            for (size_t i = 0;
                 i < m_rareNodeMembers->m_activeHtmlCollectionListsForClassName
                         ->size();
                 i++) {
                (*m_rareNodeMembers->m_activeHtmlCollectionListsForClassName)[i]
                    .second->getNodeListImpl()
                    .invalidateCache();
            }
        }
    }
}

ExecutionContext* Node::executionContext() const
{
    return document()->executionContext();
}

std::pair<bool, MutationObserverRegistration*>
Node::registerOrUpdateMutationObserver(
    MutationObserver* observer, MutationObserverOptionType options,
    const GCUnorderedSet<String*>& attributeFilter)
{
    markIsRegisteredToObserverBefore();

    bool isNewRegistration = false;
    MutationObserverRegistration* registration = nullptr;

    GCVector<MutationObserverRegistration*>* registeredMutationObservers =
        ensureRareMembers()->ensureRegisteredMutationObservers();
    for (auto* item : *registeredMutationObservers) {
        if (item->observer() == observer) {
            registration = item;
            registration->update(options, attributeFilter);
            break;
        }
        // TODO: For each node of this’s node list, remove all transient
        // registered observers whose source is registered from node’s
        // registered observer list.
    }
    if (!registration) {
        registration = new MutationObserverRegistration(observer, this, options,
                                                        attributeFilter);
        registeredMutationObservers->push_back(registration);
        isNewRegistration = true;
    }

    STARFISH_ASSERT(registration);
    return std::make_pair(isNewRegistration, registration);
}

void Node::unregisterMutationObserver(
    MutationObserverRegistration* registration)
{
    GCVector<MutationObserverRegistration*>* registeredMutationObservers =
        ensureRareMembers()->ensureRegisteredMutationObservers();
    registeredMutationObservers->erase(
        std::remove_if(
            registeredMutationObservers->begin(),
            registeredMutationObservers->end(),
            [registration](const MutationObserverRegistration* item) {
                return item == registration;
            }),
        registeredMutationObservers->end());
}

GCVector<MutationObserverRegistration*> Node::interestedObservers(
    const MutationObserverOptionType optionTypes,
    const Optional<QualifiedName>& name)
{
    GCVector<MutationObserverRegistration*> interestedObservers;
    if (!document()->hasMutationObserversOfType(optionTypes)) {
        return interestedObservers;
    }

    collectInterestedObservers(interestedObservers, this, optionTypes, name);
    Node* parent = parentNode();
    while (parent) {
        parent->collectInterestedObservers(interestedObservers, this,
                                           optionTypes, name);
        parent = parent->parentNode();
    }

    return interestedObservers;
}

void Node::collectInterestedObservers(
    GCVector<MutationObserverRegistration*>& interestedObservers, Node* target,
    const MutationObserverOptionType optionTypes,
    const Optional<QualifiedName>& name)
{
    GCVector<MutationObserverRegistration*>* registeredMutationObservers =
        ensureRareMembers()->ensureRegisteredMutationObservers();

    for (auto* registration : *registeredMutationObservers) {
        if (registration->isInterestedIn(target, optionTypes, name)) {
            interestedObservers.push_back(registration);
        }
    }
}

} // namespace Starfish
