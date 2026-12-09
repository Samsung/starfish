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

#include "core/dom/DOMPoint.h"
#include "core/dom/DOMQuad.h"
#include "core/dom/DOMRect.h"
#include "core/dom/DOMRectList.h"
#include "core/dom/Range.h"
#include "core/dom/Text.h"
#include "core/dom/Traverse.h"
#include "core/dom/DOMException.h"
#include "core/dom/CharacterData.h"
#include "core/page/Window.h"
#include "core/page/WebView.h"
#include "core/layout/Frame.h"
#include "core/layout/FrameBox.h"
#include "core/layout/FrameBlockBox.h"
#include "core/dom/Text.h"
#include "core/dom/DocumentFragment.h"
#include "core/dom/HTMLBodyElement.h"
#include "core/dom/HTMLScriptElement.h"
#include "core/dom/svg/SVGScriptElement.h"
#include "core/dom/parser/HTMLParser.h"

namespace Starfish {

Range::Range(Document* document)
    : ScriptWrappable(this)
    , m_document(document)
    , m_start(document)
    , m_end(document)
{
    document->attachRange(this);
}

Range::Range(Document* document, Node* startContainer, unsigned startOffset,
             Node* endContainer, unsigned endOffset)
    : ScriptWrappable(this)
    , m_document(document)
    , m_start(document)
    , m_end(document)
{
    document->attachRange(this);
    setStart(startContainer, startOffset);
    setEnd(endContainer, endOffset);
}

Range* Range::create(Document* document)
{
    return new Range(document);
}

Range* Range::create(Document* document, Node* startContainer,
                     unsigned startOffset, Node* endContainer,
                     unsigned endOffset)
{
    return new Range(document, startContainer, startOffset, endContainer,
                     endOffset);
}

ScriptBindingInstance* Range::scriptBindingInstance()
{
    return m_document->scriptBindingInstance();
}

Node* Range::startContainer()
{
    return m_start.m_node;
}

unsigned Range::startOffset()
{
    return m_start.m_offset;
}

Node* Range::endContainer()
{
    return m_end.m_node;
}

unsigned Range::endOffset()
{
    return m_end.m_offset;
}

bool Range::collapsed()
{
    return m_start == m_end;
}

Node* Range::commonAncestorContainer()
{
    return Traverse::commonAncestor(startContainer(), endContainer());
}

void Range::setDocument(Document* document)
{
    if (document == m_document) {
        return;
    }
    // shortcut: a range is tracked by one document, so a detached subtree
    // holding it that is adopted into another document stops updating it.
    m_document->detachRange(this);
    m_document = document;
    m_document->attachRange(this);
}

void Range::setStart(Node* node, unsigned offset)
{
    if (!isValidOffset(node, offset)) {
        return;
    }

    BoundaryPoint newStart(node, offset);

    if (!compareRoots(m_start, newStart)) {
        setDocument(node->document());
        m_end = newStart;
    } else if (compareBoundaryPoints(newStart, m_end) > 0) {
        m_end = newStart;
    }

    m_start = newStart;
}

void Range::setEnd(Node* node, unsigned offset)
{
    if (!isValidOffset(node, offset)) {
        return;
    }

    BoundaryPoint newEnd(node, offset);

    if (!compareRoots(m_start, newEnd)) {
        setDocument(node->document());
        m_start = newEnd;
    } else if (compareBoundaryPoints(m_start, newEnd) > 0) {
        m_start = newEnd;
    }

    m_end = newEnd;
}

void Range::setStartBefore(Node* node)
{
    Node* parent = node->parentNode();
    if (!parent) {
        throw new DOMException(m_document->executionContext(),
                               DOMException::Code::INVALID_NODE_TYPE_ERR);
        return;
    }

    setStart(parent, node->index());
}

void Range::setStartAfter(Node* node)
{
    Node* parent = node->parentNode();
    if (!parent) {
        throw new DOMException(m_document->executionContext(),
                               DOMException::Code::INVALID_NODE_TYPE_ERR);
        return;
    }

    setStart(parent, node->index() + 1);
}

void Range::setEndBefore(Node* node)
{
    Node* parent = node->parentNode();
    if (!parent) {
        throw new DOMException(m_document->executionContext(),
                               DOMException::Code::INVALID_NODE_TYPE_ERR);
        return;
    }

    setEnd(parent, node->index());
}

void Range::setEndAfter(Node* node)
{
    Node* parent = node->parentNode();
    if (!parent) {
        throw new DOMException(m_document->executionContext(),
                               DOMException::Code::INVALID_NODE_TYPE_ERR);
        return;
    }

    setEnd(parent, node->index() + 1);
}

void Range::collapse(bool toStart)
{
    if (toStart) {
        m_end = m_start;
    } else {
        m_start = m_end;
    }
}

void Range::selectNode(Node* node)
{
    Node* parent = node->parentNode();
    if (!parent) {
        throw new DOMException(m_document->executionContext(),
                               DOMException::Code::INVALID_NODE_TYPE_ERR);
        return;
    }

    unsigned index = node->index();
    setStart(parent, index);
    setEnd(parent, index + 1);
}

void Range::selectNodeContents(Node* node)
{
    if (node->nodeType() == Node::DOCUMENT_TYPE_NODE) {
        throw new DOMException(m_document->executionContext(),
                               DOMException::Code::INVALID_NODE_TYPE_ERR);
        return;
    }

    unsigned length = 0;
    if (node->isCharacterData()) {
        length = node->asCharacterData()->length();
    } else {
        Node* child = node->firstChild();
        while (child) {
            child = child->nextSibling();
            length++;
        }
    }

    setStart(node, 0);
    setEnd(node, length);
}

short Range::compareBoundaryPoints(unsigned how, Range* sourceRange)
{
    if (how != START_TO_START && how != START_TO_END && how != END_TO_END &&
        how != END_TO_START) {
        throw new DOMException(m_document->executionContext(),
                               DOMException::Code::NOT_SUPPORTED_ERR);
        return 0;
    }

    if (root() != sourceRange->root()) {
        throw new DOMException(m_document->executionContext(),
                               DOMException::Code::WRONG_DOCUMENT_ERR);
        return 0;
    }

    switch (how) {
    case START_TO_START:
        return compareBoundaryPoints(m_start, sourceRange->m_start);
    case START_TO_END:
        return compareBoundaryPoints(m_end, sourceRange->m_start);
    case END_TO_END:
        return compareBoundaryPoints(m_end, sourceRange->m_end);
    case END_TO_START:
        return compareBoundaryPoints(m_start, sourceRange->m_end);
    }

    STARFISH_ASSERT_NOT_REACHED();
    return 0;
}

void Range::insertNode(Node* node)
{
    Node* startNode = startContainer();
    if (startNode->isProcessingInstruction() || startNode->isComment()) {
        throw new DOMException(m_document->executionContext(),
                               DOMException::HIERARCHY_REQUEST_ERR);
    }
    bool isStartText = startNode->isText();
    if (isStartText && !startNode->parentNode()) {
        throw new DOMException(m_document->executionContext(),
                               DOMException::HIERARCHY_REQUEST_ERR);
    }
    if (startNode == node) {
        throw new DOMException(m_document->executionContext(),
                               DOMException::HIERARCHY_REQUEST_ERR);
    }

    Node* referenceNode =
        isStartText ? startNode
                    : Traverse::childAtOrNull(startNode, startOffset());
    Node* parent = referenceNode ? referenceNode->parentNode() : startNode;
    parent->validatePreinsert(node, referenceNode);

    if (isStartText) {
        referenceNode = startNode->asText()->splitText(startOffset());
    }
    if (node == referenceNode) {
        referenceNode = referenceNode->nextSibling();
    }

    node->remove();

    unsigned newOffset =
        referenceNode ? referenceNode->index() : parent->nodeLength();
    newOffset += node->isDocumentFragment() ? node->nodeLength() : 1;

    parent->insertBefore(node, referenceNode);

    if (collapsed()) {
        setEnd(parent, newOffset);
    }
}

DOMRectList* Range::getClientRects()
{
    GCVector<DOMQuad*> quads;
    borderAndTextQuads(quads);
    if (quads.empty()) {
        return DOMRectList::create(m_document->executionContext());
    }
    return DOMRectList::create(m_document->executionContext(), quads);
}

DOMRect* Range::getBoundingClientRect(bool layoutIfNeeds /* = true */)
{
    GCVector<DOMQuad*> quads;
    borderAndTextQuads(quads, layoutIfNeeds);
    if (quads.empty()) {
        return new DOMRect(m_document->executionContext());
    }

    DOMRect* rect = quads[0]->getBounds();

    for (size_t i = 1; i < quads.size(); ++i) {
        rect->unite(quads[i]->getBounds());
    }

    return rect;
}

void Range::borderAndTextQuads(GCVector<DOMQuad*>& quads,
                               bool layoutIfNeeds /* = true */)
{
    if (layoutIfNeeds) {
        m_document->window()->webView()->layoutIfNeeded(false);
    }

    GCUnorderedSet<Node*> selectedElements;
    Node* stop = pastLastNode();
    for (Node* n = firstNode(); n != stop; n = Traverse::next(n, nullptr)) {
        if (n->isElement()) {
            if ((selectedElements.find(n) == selectedElements.end()) ||
                (!n->contains(startContainer()) &&
                 !n->contains(endContainer()))) {
                selectedElements.insert(n);
            }
        }
    }
    // The text boxes of each text node, gathered in one pass over every block
    // the range reaches into (a block holding many covered text nodes would
    // otherwise be walked once per node) and consumed below in node order, so
    // the quads keep the content order the walk of the range yields. A range
    // within a single text node - the per-character sweep an editor or the
    // APL viewhost does - needs no such bookkeeping and takes the direct
    // walk.
    Node* first = firstNode();
    bool singleTextNode =
        first && first->isText() && Traverse::next(first, nullptr) == stop;
    GCUnorderedMap<Node*, GCVector<InlineTextBox*>> textBoxesByNode;
    GCUnorderedSet<Frame*> checkedFrameBlockBox;
    for (Node* n = first; n != stop; n = Traverse::next(n, nullptr)) {
        if (n->isElement()) {
            if (selectedElements.find(n) == selectedElements.end() ||
                selectedElements.find(n->parentNode()) !=
                    selectedElements.end()) {
                continue;
            }
            n->asElement()->getClientQuads(quads, layoutIfNeeds);
        } else if (n->isText()) {
            // The part of this node's text that the range covers.
            unsigned start = (n == startContainer()) ? startOffset() : 0;
            unsigned end =
                (n == endContainer()) ? endOffset() : n->nodeLength();
            Frame* f = n->frame();
            if (start >= end || !f || !f->isFrameText()) {
                continue;
            }
            Frame* nearestFrameBlockBox = f->parent();
            while (nearestFrameBlockBox &&
                   !nearestFrameBlockBox->isFrameBlockBox()) {
                nearestFrameBlockBox = nearestFrameBlockBox->parent();
            }
            if (!nearestFrameBlockBox) {
                continue;
            }
            if (singleTextNode) {
                nearestFrameBlockBox->asFrameBlockBox()->iterateChildFrameBox(
                    [&](FrameBox* childBox) {
                        if (childBox->isInlineTextBox() &&
                            childBox->node() == n) {
                            addTextQuads(childBox->asInlineTextBox(), start,
                                         end, quads);
                        }
                    });
                continue;
            }
            if (checkedFrameBlockBox.insert(nearestFrameBlockBox).second) {
                // Nested blocks are not descended into: their text is reached
                // through its own nearest block.
                nearestFrameBlockBox->asFrameBox()
                    ->iterateChildFrameBoxOnCondition([&](FrameBox* childBox) {
                        if (childBox != nearestFrameBlockBox &&
                            childBox->isFrameBlockBox()) {
                            return false;
                        }
                        if (childBox->isInlineTextBox() && childBox->node() &&
                            childBox->node()->isText()) {
                            textBoxesByNode[childBox->node()].push_back(
                                childBox->asInlineTextBox());
                        }
                        return true;
                    });
            }
            auto boxes = textBoxesByNode.find(n);
            if (boxes == textBoxesByNode.end()) {
                continue;
            }
            for (InlineTextBox* box : boxes->second) {
                addTextQuads(box, start, end, quads);
            }
        }
    }
}

// https://drafts.csswg.org/cssom-view/#dom-range-getclientrects
// "For each Text node ... include the CSS border boxes of each ... text
// fragment ... covered by the range": one quad per inline text box, cut down
// to the characters in [start, end). A box is one run of the node's text on
// one line, so the covered slice is measured with the box's own font, which
// is what laid the run out.
void Range::addTextQuads(InlineTextBox* box, unsigned start, unsigned end,
                         GCVector<DOMQuad*>& quads)
{
    // A box whose node range is unknown (runs merged across nodes) stands
    // for the node as a whole and contributes its whole rect, as every box
    // did before per-character rects. A box showing something other than
    // the node's own text (a collapsed " ", a mirrored or hyphenated copy,
    // several runs merged in visual order) has no per-character offsets
    // either: its whole box stands for the covered characters.
    LayoutUnit width = box->width();
    LayoutUnit x = 0;
    if (box->coversNodeText()) {
        size_t boxStart = box->nodeStart();
        size_t boxEnd = box->nodeEnd();
        size_t sliceStart = std::max<size_t>(start, boxStart);
        size_t sliceEnd = std::min<size_t>(end, boxEnd);
        if (sliceStart >= sliceEnd) {
            return;
        }
        if ((sliceStart != boxStart || sliceEnd != boxEnd) &&
            box->hasExactNodeText()) {
            StringView text = box->text();
            Font* font = box->style()->font();
            LayoutUnit before = 0;
            if (sliceStart != boxStart) {
                before = font->measureText(
                    StringView(text.string(), boxStart, sliceStart));
            }
            width = font->measureText(
                StringView(text.string(), sliceStart, sliceEnd));
            // Glyphs of a right-to-left run advance from the box's right
            // edge.
            x = (box->charDirection() == CharDirection::Rtl)
                    ? box->width() - before - width
                    : before;
        }
    }

    LayoutRect rect = computeBoxExtent(LayoutRect(x, 0, width, box->height()),
                                       box->computeScreenMatrix());
    quads.push_back(
        new DOMQuad(m_document->executionContext(),
                    DOMPointInit(rect.location().x(), rect.location().y()),
                    DOMPointInit(rect.location().x() + rect.size().width(),
                                 rect.location().y()),
                    DOMPointInit(rect.location().x() + rect.size().width(),
                                 rect.location().y() + rect.size().height()),
                    DOMPointInit(rect.location().x(),
                                 rect.location().y() + rect.size().height())));
}

Range* Range::cloneRange()
{
    return Range::create(m_document, startContainer(), startOffset(),
                         endContainer(), endOffset());
}

void Range::detach()
{
    // The detach() method, when invoked, must do nothing.
    // Its functionality (disabling a Range object) was removed, but the method
    // itself is preserved for compatibility.
}

bool Range::isPointInRange(Node* node, unsigned offset)
{
    BoundaryPoint newPoint(node, offset);
    if (!compareRoots(m_start, newPoint)) {
        return false;
    }

    if (!isValidOffset(node, offset)) {
        return false;
    }

    if (compareBoundaryPoints(newPoint, m_start) < 0 ||
        compareBoundaryPoints(newPoint, m_end) > 0) {
        return false;
    }

    return true;
}

short Range::comparePoint(Node* node, unsigned offset)
{
    BoundaryPoint newPoint(node, offset);
    if (!compareRoots(m_start, newPoint)) {
        throw new DOMException(m_document->executionContext(),
                               DOMException::Code::WRONG_DOCUMENT_ERR);
        return 0;
    }

    if (!isValidOffset(node, offset)) {
        return 0;
    }

    if (compareBoundaryPoints(newPoint, m_start) < 0) {
        return -1;
    }
    if (compareBoundaryPoints(newPoint, m_end) > 0) {
        return 1;
    }
    return 0;
}

bool Range::intersectsNode(Node* node)
{
    if (Traverse::root(startContainer()) != Traverse::root(node)) {
        return false;
    }

    Node* parent = node->parentNode();
    if (!parent) {
        return true;
    }

    unsigned offset = node->index();
    BoundaryPoint newPoint1(parent, offset);
    BoundaryPoint newPoint2(parent, offset + 1);

    if (compareBoundaryPoints(newPoint1, m_end) < 0 &&
        compareBoundaryPoints(newPoint2, m_start) > 0) {
        return true;
    }
    return false;
}

String* Range::toString()
{
    Node* startNode = startContainer();
    Node* endNode = endContainer();
    Node::NodeType startType = startNode->nodeType();
    Node::NodeType endType = endNode->nodeType();
    StringBuilder sb;

    if (startNode == endNode) {
        if (startType == Node::TEXT_NODE ||
            startType == Node::CDATA_SECTION_NODE) {
            String* data = startNode->asCharacterData()->data();
            unsigned length = data->length();
            sb.appendSubString(data, std::min(startOffset(), length),
                               std::min(endOffset(), length));
            return sb.finalize();
        }
    }

    if (startType == Node::TEXT_NODE || startType == Node::CDATA_SECTION_NODE) {
        String* data = startNode->asCharacterData()->data();
        unsigned length = data->length();
        sb.appendSubString(data, std::min(startOffset(), length), length);
    }

    Node* node;
    if (Node* child = Traverse::childAt(startNode, startOffset())) {
        node = child;
    } else {
        node = Traverse::nextSkippingChildren(startNode, nullptr);
    }

    Node* lastNode;
    if (Node* child = Traverse::childAt(endNode, endOffset())) {
        lastNode = child;
    } else {
        lastNode = Traverse::nextSkippingChildren(endNode, nullptr);
    }

    while (node != lastNode) {
        Node::NodeType type = node->nodeType();
        if (type == Node::TEXT_NODE || type == Node::CDATA_SECTION_NODE) {
            if (isPointInRange(node, 0) &&
                isPointInRange(node, node->nodeLength())) {
                String* data = node->asCharacterData()->data();
                unsigned length = data->length();
                sb.appendSubString(data, 0, length);
            }
        }
        node = Traverse::next(node, nullptr);
    }

    if (endType == Node::TEXT_NODE || endType == Node::CDATA_SECTION_NODE) {
        String* data = endNode->asCharacterData()->data();
        unsigned length = data->length();
        sb.appendSubString(data, 0, std::min(endOffset(), length));
    }

    return sb.finalize();
}

Node* Range::firstNode()
{
    Node* node = startContainer();
    if (node->isCharacterData()) {
        return node;
    }
    if (Node* child = Traverse::childAt(node, m_start.m_offset)) {
        return child;
    }
    if (!m_start.m_offset) {
        return node;
    }
    return Traverse::nextSkippingChildren(node, nullptr);
}

Node* Range::pastLastNode()
{
    Node* node = endContainer();
    if (node->isCharacterData()) {
        return Traverse::nextSkippingChildren(node, nullptr);
    }
    if (Node* child = Traverse::childAt(node, m_end.m_offset)) {
        return child;
    }
    return Traverse::nextSkippingChildren(node, nullptr);
}

bool Range::isValidOffset(Node* node, unsigned offset)
{
    if (node->nodeType() == Node::DOCUMENT_TYPE_NODE) {
        throw new DOMException(m_document->executionContext(),
                               DOMException::Code::INVALID_NODE_TYPE_ERR);
        return false;
    }

    if (offset > node->nodeLength() ||
        offset > static_cast<unsigned>(std::numeric_limits<int>::max())) {
        throw new DOMException(m_document->executionContext(),
                               DOMException::Code::INDEX_SIZE_ERR);
        return false;
    }

    return true;
}

bool Range::compareRoots(const BoundaryPoint& bp1, const BoundaryPoint& bp2)
{
    Node* rootA = Traverse::root(bp1.m_node);
    Node* rootB = Traverse::root(bp2.m_node);
    return rootA == rootB;
}

short Range::compareBoundaryPoints(const BoundaryPoint& bp1,
                                   const BoundaryPoint& bp2)
{
    STARFISH_ASSERT(compareRoots(bp1, bp2));

    Node* nodeA = bp1.m_node;
    Node* nodeB = bp2.m_node;
    unsigned offsetA = bp1.m_offset;
    unsigned offsetB = bp2.m_offset;

    if (nodeA == nodeB) {
        if (offsetA == offsetB) {
            return 0;
        } else if (offsetA < offsetB) {
            return -1;
        } else {
            return 1;
        }
    }

    Node* ancestor = Traverse::commonAncestor(nodeA, nodeB);
    STARFISH_ASSERT(ancestor);
    Node* childA = nodeA;
    Node* childB = nodeB;

    while (childA && childA->parentNode() != ancestor) {
        childA = childA->parentNode();
    }
    while (childB && childB->parentNode() != ancestor) {
        childB = childB->parentNode();
    }

    if (ancestor == nodeA) {
        return offsetA <= childB->index() ? -1 : 1;
    } else if (ancestor == nodeB) {
        return childA->index() < offsetB ? -1 : 1;
    } else {
        STARFISH_ASSERT(childA && childB);
        return childA->index() < childB->index() ? -1 : 1;
    }
}

static void removeChildStep(BoundaryPoint& bp, Node* parent, Node* child)
{
    if (bp.m_node == child || bp.m_node->isDescendantOf(child)) {
        bp.m_node = parent;
        bp.m_offset = child->index();
    } else if (bp.m_node == parent && bp.m_offset > child->index()) {
        bp.m_offset--;
    }
}

void Range::willRemoveChild(Node* parent, Node* child)
{
    // https://dom.spec.whatwg.org/#concept-node-remove
    removeChildStep(m_start, parent, child);
    removeChildStep(m_end, parent, child);
}

void Range::didInsertChild(Node* parent, Node* child)
{
    // https://dom.spec.whatwg.org/#concept-node-insert; child is
    // already linked, so its index is the reference child's former index.
    if (m_start.m_node == parent && m_start.m_offset > child->index()) {
        m_start.m_offset++;
    }
    if (m_end.m_node == parent && m_end.m_offset > child->index()) {
        m_end.m_offset++;
    }
}

static void replaceDataStep(BoundaryPoint& bp, Node* node, unsigned offset,
                            unsigned count, unsigned dataLength)
{
    if (bp.m_node != node) {
        return;
    }
    if (bp.m_offset > offset + count) {
        bp.m_offset = bp.m_offset + dataLength - count;
    } else if (bp.m_offset > offset) {
        bp.m_offset = offset;
    }
}

void Range::didReplaceData(Node* node, unsigned offset, unsigned count,
                           unsigned dataLength)
{
    // https://dom.spec.whatwg.org/#concept-cd-replace
    replaceDataStep(m_start, node, offset, count, dataLength);
    replaceDataStep(m_end, node, offset, count, dataLength);
}

static void splitTextStep(BoundaryPoint& bp, Node* node, unsigned offset,
                          Node* newNode)
{
    if (bp.m_node == node && bp.m_offset > offset) {
        bp.m_node = newNode;
        bp.m_offset -= offset;
    } else if (bp.m_node == node->parentNode() &&
               bp.m_offset == node->index() + 1) {
        bp.m_offset++;
    }
}

void Range::didSplitText(Node* node, unsigned offset, Node* newNode)
{
    // https://dom.spec.whatwg.org/#concept-text-split
    splitTextStep(m_start, node, offset, newNode);
    splitTextStep(m_end, node, offset, newNode);
}

static void mergeTextStep(BoundaryPoint& bp, Node* node, Node* mergedNode,
                          unsigned length)
{
    if (bp.m_node == mergedNode) {
        bp.m_node = node;
        bp.m_offset += length;
    } else if (bp.m_node == mergedNode->parentNode() &&
               bp.m_offset == mergedNode->index()) {
        bp.m_node = node;
        bp.m_offset = length;
    }
}

void Range::didMergeText(Node* node, Node* mergedNode, unsigned length)
{
    // https://dom.spec.whatwg.org/#dom-node-normalize
    mergeTextStep(m_start, node, mergedNode, length);
    mergeTextStep(m_end, node, mergedNode, length);
}

Node* Range::root()
{
    return Traverse::root(startContainer());
}

void Range::deleteContents()
{
    processContents(Delete);
}

DocumentFragment* Range::extractContents()
{
    return processContents(Extract);
}

DocumentFragment* Range::cloneContents()
{
    return processContents(Clone);
}

void Range::surroundContents(Node* newParent)
{
    Node* start = startContainer();
    if (start->isText()) {
        start = start->parentNode();
    }
    Node* end = endContainer();
    if (end->isText()) {
        end = end->parentNode();
    }
    if (start != end) {
        throw new DOMException(m_document->executionContext(),
                               DOMException::Code::INVALID_NODE_TYPE_ERR);
    }

    Node::NodeType type = newParent->nodeType();
    if (type == Node::DOCUMENT_NODE || type == Node::DOCUMENT_TYPE_NODE ||
        type == Node::DOCUMENT_FRAGMENT_NODE) {
        throw new DOMException(m_document->executionContext(),
                               DOMException::Code::INVALID_NODE_TYPE_ERR);
    }

    DocumentFragment* fragment = extractContents();
    if (newParent->hasChildNodes()) {
        while (Node* first = newParent->firstChild()) {
            newParent->removeChild(first);
        }
    }

    insertNode(newParent);
    newParent->appendChild(fragment);
    selectNode(newParent);
    return;
}

// The part of below is taken from Webkit Project.
// (Source/WebCore/dom/Range.cpp)

static inline Node* highestAncestorUnderCommonRoot(Node* node, Node* rootNode)
{
    if (node == rootNode)
        return nullptr;
    while (node->parentNode() != rootNode)
        node = node->parentNode();
    return node;
}

static inline void removeCharacterData(CharacterData& data,
                                       unsigned startOffset, unsigned endOffset)
{
    if (data.length() - endOffset) {
        data.deleteData(endOffset, data.length() - endOffset);
    }
    if (startOffset) {
        data.deleteData(0, startOffset);
    }
}

static void processNodes(Range::ProcessingType type, GCVector<Node*>& nodes,
                         Node* oldContainer, Node* newContainer)
{
    for (auto& node : nodes) {
        switch (type) {
        case Range::Delete: {
            oldContainer->removeChild(node);
            break;
        }
        case Range::Extract: {
            newContainer->appendChild(node);
            break;
        }
        case Range::Clone: {
            newContainer->appendChild(node->cloneNode(true));
            break;
        }
        }
    }
}

static Node* processContentsBetweenOffsets(Range::ProcessingType type,
                                           DocumentFragment* documentFragment,
                                           Node* container,
                                           unsigned startOffset,
                                           unsigned endOffset)
{
    Node* result = nullptr;
    switch (container->nodeType()) {
    case Node::TEXT_NODE:
    case Node::CDATA_SECTION_NODE:
    case Node::COMMENT_NODE: {
        endOffset = std::min(endOffset, ((CharacterData*)container)->length());
        startOffset = std::min(startOffset, endOffset);
        if (type == Range::Extract || type == Range::Clone) {
            CharacterData* characters =
                (CharacterData*)(container->cloneNode(true));
            removeCharacterData(*characters, startOffset, endOffset);
            if (documentFragment) {
                result = documentFragment;
                result->appendChild(characters);
            } else
                result = std::move(characters);
        }
        if (type == Range::Extract || type == Range::Delete) {
            ((CharacterData*)container)
                ->deleteData(startOffset, endOffset - startOffset);
        }
        break;
    }
    case Node::PROCESSING_INSTRUCTION_NODE:
        break;
    case Node::ELEMENT_NODE:
    case Node::ATTRIBUTE_NODE:
    case Node::DOCUMENT_NODE:
    case Node::DOCUMENT_TYPE_NODE:
    case Node::DOCUMENT_FRAGMENT_NODE: {
        if (type == Range::Extract || type == Range::Clone) {
            if (documentFragment)
                result = documentFragment;
            else
                result = container->cloneNode(false);
        }
        GCVector<Node*> nodes;
        Node* n = container->firstChild();
        for (unsigned i = startOffset; n && i; i--)
            n = n->nextSibling();
        for (unsigned i = startOffset; n && i < endOffset;
             i++, n = n->nextSibling()) {
            if (type != Range::Delete && n->isDocumentType()) {
                return nullptr;
            }
            nodes.push_back(n);
        }
        processNodes(type, nodes, container, result);
        break;
    }
    default:
        break;
    }
    return result;
}

static Node* processAncestorsAndTheirSiblings(
    Range::ProcessingType type, Node* container,
    Range::ContentsProcessDirection direction, Node* passedContainer,
    Node* rootNode)
{
    Node* copyedContainer = passedContainer;

    GCVector<Node*> ancestors;
    for (Node* ancestor = container->parentNode();
         ancestor && ancestor != rootNode; ancestor = ancestor->parentNode())
        ancestors.push_back(ancestor);

    Node* firstChildInAncestorToProcess = direction == Range::ProcessForward
                                              ? container->nextSibling()
                                              : container->previousSibling();
    for (auto& ancestor : ancestors) {
        if (type == Range::Extract || type == Range::Clone) {
            auto copyedAncestor = ancestor->cloneNode(false);
            if (copyedContainer) {
                copyedAncestor->appendChild(copyedContainer);
            }
            copyedContainer = std::move(copyedAncestor);
        }

        GCVector<Node*> nodes;
        for (Node* child = firstChildInAncestorToProcess; child;
             child = (direction == Range::ProcessForward)
                         ? child->nextSibling()
                         : child->previousSibling())
            nodes.push_back(child);

        for (auto& child : nodes) {
            switch (type) {
            case Range::Delete: {
                ancestor->removeChild(child);
                break;
            }
            case Range::Extract:
                if (direction == Range::ProcessForward) {
                    copyedContainer->appendChild(child);
                } else {
                    copyedContainer->insertBefore(
                        child, copyedContainer->firstChild());
                }
                break;
            case Range::Clone:
                if (direction == Range::ProcessForward) {
                    copyedContainer->appendChild(child->cloneNode(true));
                } else {
                    copyedContainer->insertBefore(
                        child->cloneNode(true), copyedContainer->firstChild());
                }
                break;
            }
        }
        firstChildInAncestorToProcess = direction == Range::ProcessForward
                                            ? ancestor->nextSibling()
                                            : ancestor->previousSibling();
    }
    return copyedContainer;
}

static inline unsigned lengthOfContentsInNode(Node* node)
{
    switch (node->nodeType()) {
    case Node::DOCUMENT_TYPE_NODE:
    case Node::ATTRIBUTE_NODE:
        return 0;
    case Node::TEXT_NODE:
    case Node::CDATA_SECTION_NODE:
    case Node::COMMENT_NODE:
    case Node::PROCESSING_INSTRUCTION_NODE:
        return ((CharacterData*)(node))->length();
    case Node::ELEMENT_NODE:
    case Node::DOCUMENT_NODE:
    case Node::DOCUMENT_FRAGMENT_NODE:
        return node->nodeLength();
    default:
        break;
    }
    STARFISH_ASSERT_NOT_REACHED();
    return 0;
}

static inline Node* childOfCommonRootBeforeOffset(Node* container,
                                                  unsigned offset,
                                                  Node* rootNode)
{
    if (!rootNode->contains(container))
        return 0;

    if (container == rootNode) {
        container = container->firstChild();
        for (unsigned i = 0; container && i < offset; i++)
            container = container->nextSibling();
    } else {
        while (container->parentNode() != rootNode)
            container = container->parentNode();
    }
    return container;
}

static unsigned computeNodeIdx(Node* node)
{
    unsigned count = 0;
    for (Node* sibling = node->previousSibling(); sibling;
         sibling = sibling->previousSibling())
        ++count;
    return count;
}

DocumentFragment* Range::processContents(ProcessingType type)
{
    DocumentFragment* fragment = nullptr;
    if (type == Extract || type == Clone) {
        fragment = m_document->createDocumentFragment();
    }

    if (collapsed()) {
        return fragment;
    }

    // The steps below mutate the tree, and this range follows those
    // mutations; the spec works from the original boundary points.
    BoundaryPoint start(m_start);
    BoundaryPoint end(m_end);

    Node* rootNode = Traverse::commonAncestor(start.m_node, end.m_node);
    Node* partialStart = highestAncestorUnderCommonRoot(start.m_node, rootNode);
    Node* partialEnd = highestAncestorUnderCommonRoot(end.m_node, rootNode);
    Node* leftContents = nullptr;
    if (start.m_node != rootNode && rootNode->contains(start.m_node)) {
        auto firstResult = processContentsBetweenOffsets(
            type, nullptr, start.m_node, start.m_offset,
            lengthOfContentsInNode(start.m_node));
        leftContents =
            processAncestorsAndTheirSiblings(type, start.m_node, ProcessForward,
                                             std::move(firstResult), rootNode);
    }

    Node* rightContents = nullptr;
    if (end.m_node != rootNode && rootNode->contains(end.m_node)) {
        auto firstResult = processContentsBetweenOffsets(
            type, nullptr, end.m_node, 0, end.m_offset);
        rightContents =
            processAncestorsAndTheirSiblings(type, end.m_node, ProcessBackward,
                                             std::move(firstResult), rootNode);
    }

    Node* processStart =
        childOfCommonRootBeforeOffset(start.m_node, start.m_offset, rootNode);
    if (processStart && start.m_node != rootNode)
        processStart = processStart->nextSibling();
    Node* processEnd =
        childOfCommonRootBeforeOffset(end.m_node, end.m_offset, rootNode);

    if (type == Extract || type == Delete) {
        if (partialStart && rootNode->contains(partialStart)) {
            setStart(partialStart->parentNode(),
                     computeNodeIdx(partialStart) + 1);
        } else if (partialEnd && rootNode->contains(partialEnd)) {
            setStart(partialEnd->parentNode(), computeNodeIdx(partialEnd));
        } else {
            m_start = start;
        }
        m_end = m_start;
    }

    if ((type == Extract || type == Clone) && leftContents) {
        fragment->appendChild(leftContents);
    }

    if (processStart) {
        GCVector<Node*> nodes;
        for (Node* node = processStart; node && node != processEnd;
             node = node->nextSibling())
            nodes.push_back(node);
        processNodes(type, nodes, rootNode, fragment);
    }

    if ((type == Extract || type == Clone) && rightContents) {
        fragment->appendChild(rightContents);
    }
    return fragment;
}

DocumentFragment* Range::createContextualFragment(String* fragment)
{
    // https://html.spec.whatwg.org/multipage/dynamic-markup-insertion.html#dom-range-createcontextualfragment
    Node* node = m_start.m_node;
    Document* doc = node->isDocument() ? node->asDocument() : node->document();

    Element* element = nullptr;
    if (node->isElement()) {
        element = node->asElement();
    } else if (node->isCharacterData()) {
        element = node->parentElement();
    }

    if (!element || (!doc->typeIsXML() && element->isHTMLElement() &&
                     element->localName()->equals("html"))) {
        element = new HTMLBodyElement(
            doc, doc->starfish()->staticStrings()->m_bodyTagName);
    }

    DocumentFragment* fragmentNode =
        fragmentParsingAlgorithm(doc, fragment, element);

    // Unmark all scripts in fragmentNode as "already started" and clear
    // parser-inserted so they execute when inserted into a document.
    Traverse::traverse(fragmentNode, [](Node* n) {
        if (n->isHTMLScriptElement()) {
            HTMLScriptElement* script = n->asHTMLScriptElement();
            script->clearParserInserted();
            script->clearAlreadyStarted();
        } else if (n->isSVGScriptElement()) {
            SVGScriptElement* script = n->asSVGScriptElement();
            script->clearParserInserted();
            script->clearAlreadyStarted();
        }
    });

    return fragmentNode;
}

} // namespace Starfish
