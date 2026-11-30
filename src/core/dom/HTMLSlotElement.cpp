/*
 * Copyright (c) 2024-present Samsung Electronics Co., Ltd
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
#include "binding/generated/ElementOrTextUnion.h"
#include "core/dom/DOMException.h"
#include "core/dom/Document.h"
#include "core/dom/HTMLSlotElement.h"
#include "core/dom/ShadowRoot.h"
#include "core/dom/Text.h"
#include "core/layout/FrameTreeBuilder.h"

namespace Starfish {

HTMLSlotElement::HTMLSlotElement(Document* document, const QualifiedName& qname)
    : HTMLElement(document, qname)
{
}

void* HTMLSlotElement::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(HTMLSlotElement));
    bool& typeInited = GCDescriptorCache<HTMLSlotElement>::inited;
    GC_descr& descr = GCDescriptorCache<HTMLSlotElement>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(HTMLSlotElement)] = { 0 };
        HTMLSlotElement::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(HTMLSlotElement));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

String* HTMLSlotElement::slotName()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_name);
}

void HTMLSlotElement::clearAssignedNodes()
{
    for (auto n : m_assignedNodes) {
        n->setIsSlotted(false);
    }
    m_assignedNodes.clear();
}

// https://html.spec.whatwg.org/multipage/scripting.html#dom-slot-assign
void HTMLSlotElement::assign(const GCVector<ElementOrText>& nodes)
{
    // A union member that is neither Element nor Text (null, Attr, etc.)
    // converts to the "None" member; per WebIDL union conversion rules, throw
    // TypeError before mutating any slot state.
    // https://webidl.spec.whatwg.org/#es-union
    for (auto& n : nodes) {
        if (n.isNoneValue()) {
            throw new DOMException(
                executionContext(), DOMException::Code::SCRIPT_TYPE_ERR,
                "Failed to execute 'assign' on 'HTMLSlotElement': The"
                " provided value is not of type '(Element or Text)'.");
        }
    }

    // Step 1: clear back references for this slot's previous manual nodes.
    for (auto* old : m_manuallyAssignedNodes) {
        old->setManualSlotAssignment(nullptr);
    }

    // Step 2: deduplicate nodes, keeping the first occurrence.
    GCVector<Node*> deduped;
    for (auto& n : nodes) {
        Node* slottable = n.isElementValue()
                              ? static_cast<Node*>(n.getElementValue())
                              : static_cast<Node*>(n.getTextValue());
        bool seen = false;
        for (auto* d : deduped) {
            if (d == slottable) {
                seen = true;
                break;
            }
        }
        if (!seen) {
            deduped.push_back(slottable);
        }
    }

    Optional<ShadowRoot*> thisRoot =
        isInShadowRoot() ? Optional<ShadowRoot*>(parentShadowRoot())
                         : NullOption;

    // Step 3: remove each node from any previous manual slot and update its
    // back reference to this slot. Record any distinct manual shadow root that
    // loses a node so its cached assignments and slottable flags are refreshed
    // alongside this slot's root.
    GCVector<ShadowRoot*> prevRoots;
    for (auto* nd : deduped) {
        if (Optional<HTMLSlotElement*> prevSlot = nd->manualSlotAssignment()) {
            if (prevSlot.value() != this) {
                GCVector<Node*>& list = prevSlot->m_manuallyAssignedNodes;
                for (size_t i = 0; i < list.size(); i++) {
                    if (list[i] == nd) {
                        list.erase(list.begin() + i);
                        break;
                    }
                }
                if (prevSlot->isInShadowRoot()) {
                    ShadowRoot* prevRoot = prevSlot->parentShadowRoot();
                    if (prevRoot->slotAssignmentEnum() ==
                            SlotAssignmentMode::Manual &&
                        (!thisRoot || prevRoot != thisRoot.value())) {
                        bool seen = false;
                        for (auto* r : prevRoots) {
                            if (r == prevRoot) {
                                seen = true;
                                break;
                            }
                        }
                        if (!seen) {
                            prevRoots.push_back(prevRoot);
                        }
                    }
                }
            }
        }
        nd->setManualSlotAssignment(this);
    }

    // Step 4: replace this slot's manual assignment list.
    m_manuallyAssignedNodes = deduped;

    // Step 5: run "assign slottables for a tree" for any previous manual
    // shadow root that lost a node, and for this slot's root if it is a
    // manual shadow root.
    for (auto* prevRoot : prevRoots) {
        prevRoot->connectSlotWithSlottables();
    }
    if (thisRoot &&
        thisRoot.value()->slotAssignmentEnum() == SlotAssignmentMode::Manual) {
        thisRoot.value()->connectSlotWithSlottables();
    }
}

void HTMLSlotElement::didAttributeChanged(QualifiedName name,
                                          Optional<String*> old, String* value,
                                          bool attributeCreated,
                                          bool attributeRemoved)
{
    HTMLElement::didAttributeChanged(name, old, value, attributeCreated,
                                     attributeRemoved);
    if (name == starfish()->staticStrings()->m_name) {
        Node* nd = parentNode();
        while (nd) {
            if (nd->isShadowRoot()) {
                nd->asShadowRoot()->updateSlotElements();
                break;
            }
            nd = nd->parentNode();
        }
    }
}

void HTMLSlotElement::signalSlotChangeForFallbackMutation()
{
    // WHATWG DOM "insert"/"remove": when a node is inserted into or removed
    // from a slot whose assigned nodes is empty, signal a slot change for the
    // slot (it is rendering its fallback content). Ancestor slots showing
    // fallback are reached by slotchange bubbling, so only the directly mutated
    // slot is signaled here.
    if (!isInShadowRoot() || immutableAssignedNodes().size()) {
        return;
    }
    document()->signalSlotChange(this);
}

void HTMLSlotElement::didNodeInserted(Node* parent, Node* newChild)
{
    HTMLElement::didNodeInserted(parent, newChild);
    // The insertion dispatch walks this up the ancestor chain with parent fixed
    // to the insertion point; act only on a direct child insertion into this.
    if (parent == this) {
        signalSlotChangeForFallbackMutation();
    }
}

void HTMLSlotElement::didNodeRemoved(Node* parent, Node* oldChild)
{
    HTMLElement::didNodeRemoved(parent, oldChild);
    if (parent == this) {
        signalSlotChangeForFallbackMutation();
    }
}

void HTMLSlotElement::didNodeRemovedFromDocumentTree()
{
    // A formerly-assigned node that is not itself being removed from the
    // document (e.g. only this <slot> left the shadow tree, not its host) gets
    // no didNodeRemovedFromDocumentTree() call of its own, and nothing else
    // will ever revisit it: Element::firstRenderingChild() only descends into
    // a shadow-root host's shadow tree, so the top-down style-recalc and frame
    // clear walks skip an unassigned light-DOM child for good. Clear its
    // now-stale frame and style here instead of leaving them behind.
    for (auto* assignee : m_assignedNodes) {
        assignee->setIsSlotted(false);
        FrameTreeBuilder::clearTree(assignee);
        assignee->clearCachedStyleRecursively();
    }
    m_assignedNodes.clear();
}

void HTMLSlotElement::findFlattenedSlottables(GCVector<Node*>& result)
{
    // WHATWG DOM "find flattened slottables": a slot whose root is not a shadow
    // root contributes nothing (e.g. a slot detached from its tree).
    if (!isInShadowRoot()) {
        return;
    }

    // Slottables are the assigned nodes, or — when none are assigned — this
    // slot's own slottable children (its fallback content), in tree order.
    // A slottable is an Element or a Text node.
    auto append = [&](Node* nd) {
        // A slotted child that is itself a slot is expanded in place; any other
        // node (including a slot in a non-shadow root) is appended as-is.
        if (nd->isFlattenedAwaySlot()) {
            nd->asHTMLSlotElement()->findFlattenedSlottables(result);
        } else {
            result.push_back(nd);
        }
    };

    if (m_assignedNodes.size()) {
        for (Node* nd : m_assignedNodes) {
            append(nd);
        }
    } else {
        for (Node* child = firstChild(); child; child = child->nextSibling()) {
            if (child->isElement() || child->isText()) {
                append(child);
            }
        }
    }
}

GCVector<Node*> HTMLSlotElement::assignedNodes(
    Optional<AssignedNodesOptions> options)
{
    if (options && options.value().flatten()) {
        GCVector<Node*> result;
        findFlattenedSlottables(result);
        return result;
    }
    return m_assignedNodes;
}

GCVector<Element*> HTMLSlotElement::assignedElements(
    Optional<AssignedNodesOptions> options)
{
    GCVector<Node*> tempResult = assignedNodes(options);
    GCVector<Element*> result;
    for (Node* nd : tempResult) {
        if (nd->isElement()) {
            result.push_back(nd->asElement());
        }
    }
    return result;
}

} // namespace Starfish
