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
#include "core/dom/ShadowRoot.h"
#include "core/dom/Document.h"
#include "core/dom/Element.h"
#include "core/dom/HTMLSlotElement.h"
#include "core/dom/HTMLDetailsElement.h"
#include "core/dom/MutationObservationScope.h"
#include "core/dom/Traverse.h"
#include "core/dom/parser/HTMLParser.h"
#include "core/dom/xml/XMLSerializer.h"
#include "core/layout/FrameTreeBuilder.h"
#include "core/style/AdoptedStyleSheets.h"

namespace Starfish {

DEFINE_EVENT_LISTENER(ShadowRoot, slotchange);

ShadowRoot::ShadowRoot(Document* document, ShadowRootMode mode, Element* host)
    : DocumentFragment(document)
    , m_mode(mode)
    , m_delegatesFocus(false)
    , m_slotAssignmentEnum(SlotAssignmentMode::Named)
    , m_clonable(false)
    , m_serializable(false)
    , m_availableToElementInternals(false)
    , m_declarative(false)
    , m_userAgent(false)
    , m_host(host)
    , m_styleResolver(new StyleResolver(m_document, this))
    , m_adoptedStyleSheetsProxy(nullptr)
{
    // A shadow root is connected when its host is connected. Unlike ordinary
    // nodes, it is not appended as a child of its host, so the regular
    // insertion walk cannot initialize this state when the root is attached
    // to a host that is already in the document.
    if (host->isConnected()) {
        setConnected();
    }

    // add ua sheet
    m_styleResolver->addSheet(document->styleResolver().sheets()[0]);
}

String* ShadowRoot::innerHTML()
{
    return XMLSerializer::serializeToXML(this, false);
}

void ShadowRoot::setInnerHTML(String* html)
{
    ChildListMutationObservationScope scope;
    scope.startChildListMutationScope(this);
    while (firstChild()) {
        removeChild(firstChild());
    }

    // The fragment parsing algorithm takes an *element* as its context, and the
    // spec picks the shadow host for a ShadowRoot -- markup like <td> must be
    // parsed as if it were written inside the host, not inside a fragment with
    // no element context at all.
    DocumentFragment* df = fragmentParsingAlgorithm(document(), html, host());
    appendChild(df);
}

ScriptProxyObject ShadowRoot::adoptedStyleSheetsObservableArray(
    Escargot::ExecutionStateRef* state)
{
    return AdoptedStyleSheets::observableArray(state, this);
}

void ShadowRoot::setAdoptedStyleSheetsFromObservableArray(
    Escargot::ExecutionStateRef* state, Escargot::ValueRef* value)
{
    AdoptedStyleSheets::setFromObservableArray(state, this, value);
}

void* ShadowRoot::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(ShadowRoot));
    bool& typeInited = GCDescriptorCache<ShadowRoot>::inited;
    GC_descr& descr = GCDescriptorCache<ShadowRoot>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(ShadowRoot)] = { 0 };
        ShadowRoot::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(ShadowRoot));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

String* ShadowRoot::mode() const
{
    if (isOpened()) {
        return starfish()->staticStrings()->m_open.localName();
    }
    return starfish()->staticStrings()->m_close.localName();
}

void ShadowRoot::updateSlotElements(bool shouldConnectSlotWithSlottables)
{
    m_namedSlotElements.clear();
    if (slotAssignmentEnum() == SlotAssignmentMode::Named) {
        Traverse::traverse(this, [&](Node* node) {
            if (node->isHTMLSlotElement()) {
                auto slot = node->asHTMLSlotElement();
                auto slotName = slot->slotName();
                auto iter = m_namedSlotElements.find(slotName);
                if (iter == m_namedSlotElements.end()) {
                    m_namedSlotElements.insert(std::make_pair(slotName, slot));
                }
                // Assignments are cleared by connectSlotWithSlottables()
                // below, which also snapshots them first to detect
                // slotchange. Clearing here would lose that snapshot on the
                // name=/slot-set-change path.
            }
        });
    }
    // Manual assignment keeps no name map: connectSlotWithSlottables()
    // distributes host children from each slot's manual assignment list.

    if (shouldConnectSlotWithSlottables) {
        connectSlotWithSlottables();
    }
}

void ShadowRoot::assignSlot()
{
    updateSlotElements(false);
    connectSlotWithSlottables();
}

void ShadowRoot::connectSlotWithSlottables()
{
    // Assigns host's children to slots based on slot attribute or default slot.
    // Elements with slot="name" go to matching named slot; others go to default
    // slot. Text nodes always go to default slot (empty string key).

    // Gather every <slot> in this shadow tree (tree order). When several slots
    // share a name only the first in tree order is assigned slottables (the
    // winner, recorded in m_namedSlotElements); the rest are left empty. We
    // must still snapshot, clear, and check those losers for slotchange,
    // because inserting/removing a slot can shift which one wins and a slot
    // that loses its slottables fires slotchange too.
    //
    // These locals retain GC pointers (slots, and the snapshot below) across
    // reassignment, which allocates and may trigger GC. Use GC-tracked vectors
    // so their contents are scanned and stay alive — a std::vector's heap
    // buffer is not scanned by the collector, so it cannot keep its elements
    // reachable.
    GCVector<HTMLSlotElement*> slots;
    Traverse::traverse(this, [&](Node* node) {
        if (node->isHTMLSlotElement()) {
            slots.push_back(node->asHTMLSlotElement());
        }
    });

    // Snapshot each slot's assigned nodes before reassigning so we can detect
    // changes and "signal a slot change" (WHATWG DOM): slotchange fires only
    // for slots whose assigned-node list actually changes.
    GCVector<GCVector<Node*>> oldAssignedNodes;
    oldAssignedNodes.reserve(slots.size());
    for (auto* slot : slots) {
        oldAssignedNodes.push_back(slot->m_assignedNodes);
    }

    // Clear existing assignments
    for (auto* slot : slots) {
        slot->clearAssignedNodes();
    }

    if (slotAssignmentEnum() == SlotAssignmentMode::Manual) {
        // https://html.spec.whatwg.org/multipage/scripting.html#dom-slot-assign
        // Assign only manually assigned slottables that are children of host.
        for (auto* slot : slots) {
            for (Node* node : slot->m_manuallyAssignedNodes) {
                if (node->parentNode() == host()) {
                    slot->m_assignedNodes.push_back(node);
                    node->setIsSlotted(true);
                }
            }
        }
    } else {
        // Traverse host children and assign to appropriate slots
        Node* node = host()->firstChild();
        bool detailsSlots = host()->isHTMLDetailsElement();
        Optional<Element*> detailsSummary;
        if (detailsSlots) {
            detailsSummary = host()->asHTMLDetailsElement()->firstSummary();
        }
        while (node != nullptr) {
            if (detailsSlots && (node->isElement() || node->isText())) {
                host()
                    ->asHTMLDetailsElement()
                    ->slotFor(node, detailsSummary)
                    ->m_assignedNodes.push_back(node);
                node->setIsSlotted(true);
            } else if (node->isElement()) {
                auto slotName = node->asElement()->slot();
                // Named slot: element has slot attribute
                // Default slot: element has no slot attribute
                auto iter = m_namedSlotElements.find(
                    slotName->length() ? slotName : String::emptyString);
                if (iter != m_namedSlotElements.end()) {
                    iter->second->m_assignedNodes.push_back(node);
                    node->setIsSlotted(true);
                }
            } else if (node->isText()) {
                // Text nodes always assigned to default slot
                auto iter = m_namedSlotElements.find(String::emptyString);
                if (iter != m_namedSlotElements.end()) {
                    iter->second->m_assignedNodes.push_back(node);
                    node->setIsSlotted(true);
                }
            }
            node = node->nextSibling();
        }
    }

    auto contains = [](const GCVector<Node*>& nodes, Node* node) -> bool {
        for (size_t i = 0; i < nodes.size(); i++) {
            if (nodes[i] == node) {
                return true;
            }
        }
        return false;
    };

    // Signal a slot change for each slot whose assignment differs from before.
    for (size_t i = 0; i < slots.size(); i++) {
        const GCVector<Node*>& oldNodes = oldAssignedNodes[i];
        const GCVector<Node*>& newNodes = slots[i]->m_assignedNodes;
        bool changed = oldNodes.size() != newNodes.size();
        for (size_t j = 0; !changed && j < oldNodes.size(); j++) {
            if (oldNodes[j] != newNodes[j]) {
                changed = true;
            }
        }
        if (changed) {
            document()->signalSlotChange(slots[i]);

            // The slot's flat-tree children are its assigned nodes, or its
            // own children (fallback content) when nothing is assigned. The
            // top-down style-recalc walk only descends into a slot whose
            // "child needs recalc" bit is set, and fallback content is not
            // visited at all while nodes are assigned, so when the last
            // assigned node leaves, mark the fallback content dirty
            // ourselves: it is about to render for the first time (or again)
            // with whatever style it last had -- possibly none.
            if (newNodes.empty()) {
                for (Node* child = slots[i]->firstChild(); child;
                     child = child->nextSibling()) {
                    child->setNeedsStyleRecalc();
                }
            } else if (oldNodes.empty()) {
                // The fallback content just left the flat tree; nothing will
                // visit it again, so drop its now-stale frame and style rather
                // than keep serving them until the slot empties again.
                for (Node* child = slots[i]->firstChild(); child;
                     child = child->nextSibling()) {
                    FrameTreeBuilder::clearTree(child);
                    child->clearCachedStyleRecursively();
                }
            }

            // The nodes moved between slots keep their frames, so a style
            // recalc alone would not move their boxes; rebuild from the
            // slot's box parent (or the slot's own box) so both the old and
            // the new slot re-collect their children.
            slots[i]->setNeedsFrameTreeBuild();
        }

        // A node newly assigned here (whether it had no slot before, or a
        // different one) may now be reached by this tree's `::slotted()`
        // rules, yet the mutation that caused the reassignment -- a change
        // elsewhere in the shadow tree, not on the node itself -- never marks
        // it dirty on its own.
        //
        // A node that loses its assignment here needs the same call for a
        // different reason: once unassigned, Node::renderingParentNode()
        // resolves straight to the host (assignedSlotInternal() no longer
        // finds a slot for it), so setNeedsStyleRecalc() propagates the
        // "child needs recalc" bit up through the host and its ancestors --
        // the only thing that makes the top-down style-recalc walk redescend
        // into this shadow tree. Skipping that call left a slot that just
        // lost its last assigned node (and so started rendering its fallback
        // content) unvisited: the fallback content kept a null ComputedStyle,
        // and FrameTreeBuilder crashed dereferencing it.
        for (size_t j = 0; j < oldNodes.size(); j++) {
            if (!contains(newNodes, oldNodes[j])) {
                oldNodes[j]->setNeedsStyleRecalc();

                // If this node did not end up reassigned to some other slot
                // in this same pass (isSlotted() is the ground truth set by
                // the reassignment loop above), it just fell out of the flat
                // tree entirely. setNeedsStyleRecalc() alone cannot fix its
                // style: Element::firstRenderingChild() only descends into a
                // shadow-root host's shadow tree, so the top-down recalc walk
                // will never visit an unassigned light-DOM child again to
                // refresh (or clear) it. Clear its stale style now instead.
                if (!oldNodes[j]->isSlotted()) {
                    // Clear the detached frame subtree before wiping style so
                    // FrameTreeBuilder::clearTree() can still descend through
                    // frameless display:contents nodes.
                    FrameTreeBuilder::clearTree(oldNodes[j]);
                    oldNodes[j]->clearCachedStyleRecursively();
                }
            }
        }
        for (size_t j = 0; j < newNodes.size(); j++) {
            if (!contains(oldNodes, newNodes[j])) {
                newNodes[j]->setNeedsStyleRecalc();
            }
        }
    }
}

Optional<HTMLSlotElement*> ShadowRoot::assignedSlot(String* name)
{
    auto iter = m_namedSlotElements.find(name);
    if (iter == m_namedSlotElements.end()) {
        return nullptr;
    }
    return iter->second;
}

void ShadowRoot::didNodeInserted(Node* parent, Node* newChild)
{
    DocumentFragment::didNodeInserted(parent, newChild);

    Traverse::traverse(newChild, [](Node* nd) { nd->setIsInShadowRoot(true); });

    updateSlotElements();

    if (isInDocumentScope()) {
        document()->updateDOMVersion();
    }
}

void ShadowRoot::didNodeRemoved(Node* parent, Node* oldChild)
{
    DocumentFragment::didNodeRemoved(parent, oldChild);

    // Snapshot every node assigned to a <slot> leaving with oldChild before
    // clearAssignedNodes() wipes that bookkeeping below. connectSlotWithSlott
    // ables() (called via updateSlotElements() below) only compares old/new
    // assignments for slots still in this tree, so a formerly-assigned node
    // whose slot left with oldChild would otherwise never be checked for
    // having fallen out of the flat tree.
    GCVector<Node*> formerAssignees;
    Traverse::traverse(oldChild, [&formerAssignees](Node* nd) {
        nd->setIsInShadowRoot(false);
        // A <slot> detached from this tree holds no slottables. The document
        // -tree cleanup that normally clears this (didNodeRemovedFromDocument
        // Tree) is gated on isInDocumentScope() and is skipped for detached
        // shadow trees, so clear here so assignedNodes() reflects removal.
        if (nd->isHTMLSlotElement()) {
            auto* slot = nd->asHTMLSlotElement();
            for (auto* assignee : slot->immutableAssignedNodes()) {
                formerAssignees.push_back(assignee);
            }
            slot->clearAssignedNodes();
        }
    });

    updateSlotElements();

    // A former assignee not reassigned elsewhere by updateSlotElements()
    // above (isSlotted() is the ground truth it sets) has fallen out of the
    // flat tree for good: nothing will ever revisit it to refresh or clear
    // its now-stale style, so do it here. See the matching comment in
    // connectSlotWithSlottables().
    for (auto* nd : formerAssignees) {
        if (!nd->isSlotted()) {
            FrameTreeBuilder::clearTree(nd);
            nd->clearCachedStyleRecursively();
        }
    }

    if (isInDocumentScope()) {
        document()->updateDOMVersion();
    }
}

} // namespace Starfish
