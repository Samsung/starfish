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

#include "core/dom/Selection.h"
#include "core/dom/DOMException.h"
#include "core/dom/Event.h"
#include "core/dom/ExecutionContext.h"
#include "core/dom/Document.h"
#include "core/dom/Range.h"
#include "core/dom/Traverse.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/page/WebBase.h"

namespace Starfish {

Selection::Selection(Document* document)
    : ScriptWrappable(this)
    , m_document(document)
    , m_direction(Direction::None)
    , m_hasScheduledSelectionChange(false)
{
}

ScriptBindingInstance* Selection::scriptBindingInstance()
{
    return m_document->scriptBindingInstance();
}

bool Selection::isInDocumentTree(Node* node)
{
    return Traverse::root(node) == m_document;
}

bool Selection::hasRangeInDocumentTree()
{
    return m_range && isInDocumentTree(m_range.value()->startContainer()) &&
           isInDocumentTree(m_range.value()->endContainer());
}

bool Selection::isShadowIncludingInclusiveDescendantOfDocument(Node* node)
{
    return node == m_document ||
           (node->isConnected() && node->ownerDocument() == m_document);
}

// A directionless selection reads like a forwards one: its anchor is the
// range's start, as WPT and every engine expect.
Optional<Node*> Selection::anchorNode()
{
    if (!m_range) {
        return nullptr;
    }
    Range* range = m_range.value();
    Node* node = m_direction == Direction::Backwards ? range->endContainer()
                                                     : range->startContainer();
    return isInDocumentTree(node) ? node : nullptr;
}

uint32_t Selection::anchorOffset()
{
    if (!anchorNode()) {
        return 0;
    }
    Range* range = m_range.value();
    return m_direction == Direction::Backwards ? range->endOffset()
                                               : range->startOffset();
}

Optional<Node*> Selection::focusNode()
{
    if (!m_range) {
        return nullptr;
    }
    Range* range = m_range.value();
    Node* node = m_direction == Direction::Backwards ? range->startContainer()
                                                     : range->endContainer();
    return isInDocumentTree(node) ? node : nullptr;
}

uint32_t Selection::focusOffset()
{
    if (!focusNode()) {
        return 0;
    }
    Range* range = m_range.value();
    return m_direction == Direction::Backwards ? range->startOffset()
                                               : range->endOffset();
}

bool Selection::isCollapsed()
{
    return !m_range || m_range.value()->collapsed();
}

uint32_t Selection::rangeCount()
{
    return hasRangeInDocumentTree() ? 1 : 0;
}

String* Selection::type()
{
    if (!hasRangeInDocumentTree()) {
        return String::createASCIIString("None");
    }
    if (m_range.value()->collapsed()) {
        return String::createASCIIString("Caret");
    }
    return String::createASCIIString("Range");
}

String* Selection::direction()
{
    if (!m_range || m_direction == Direction::None) {
        return String::createASCIIString("none");
    }
    if (m_direction == Direction::Forwards) {
        return String::createASCIIString("forward");
    }
    return String::createASCIIString("backward");
}

Range* Selection::getRangeAt(uint32_t index)
{
    if (index || !hasRangeInDocumentTree()) {
        throw new DOMException(m_document->executionContext(),
                               DOMException::Code::INDEX_SIZE_ERR);
    }
    return m_range.value();
}

void Selection::addRange(Range* range)
{
    if (!isInDocumentTree(range->startContainer()) || rangeCount()) {
        return;
    }
    setRange(range, Direction::None);
}

void Selection::removeRange(Range* range)
{
    if (!m_range || m_range.value() != range) {
        throw new DOMException(m_document->executionContext(),
                               DOMException::Code::NOT_FOUND_ERR);
    }
    setRange(NullOption, Direction::None);
}

void Selection::removeAllRanges()
{
    if (m_range) {
        setRange(NullOption, Direction::None);
    }
}

void Selection::empty()
{
    removeAllRanges();
}

// Range::setStart throws the InvalidNodeTypeError and IndexSizeError the
// selection methods require.
Range* Selection::collapsedRange(Node* node, uint32_t offset)
{
    Range* range = Range::create(m_document);
    range->setStart(node, offset);
    range->collapse(true);
    return range;
}

void Selection::collapse(Optional<Node*> node, uint32_t offset)
{
    if (!node) {
        removeAllRanges();
        return;
    }
    Range* range = collapsedRange(node.value(), offset);
    if (!isShadowIncludingInclusiveDescendantOfDocument(node.value())) {
        return;
    }
    setRange(range, Direction::None);
}

void Selection::setPosition(Optional<Node*> node, uint32_t offset)
{
    collapse(node, offset);
}

void Selection::collapseToStart()
{
    if (!m_range) {
        throw new DOMException(m_document->executionContext(),
                               DOMException::Code::INVALID_STATE_ERR);
    }
    Range* range = m_range.value()->cloneRange();
    range->collapse(true);
    setRange(range, Direction::None);
}

void Selection::collapseToEnd()
{
    if (!m_range) {
        throw new DOMException(m_document->executionContext(),
                               DOMException::Code::INVALID_STATE_ERR);
    }
    Range* range = m_range.value()->cloneRange();
    range->collapse(false);
    setRange(range, Direction::None);
}

void Selection::extend(Node* node, uint32_t offset)
{
    if (!isShadowIncludingInclusiveDescendantOfDocument(node)) {
        return;
    }
    if (!m_range) {
        throw new DOMException(m_document->executionContext(),
                               DOMException::Code::INVALID_STATE_ERR);
    }
    Range* oldRange = m_range.value();
    bool wasBackwards = m_direction == Direction::Backwards;
    Node* anchor =
        wasBackwards ? oldRange->endContainer() : oldRange->startContainer();
    uint32_t anchorAt =
        wasBackwards ? oldRange->endOffset() : oldRange->startOffset();
    Range* range = collapsedRange(node, offset);
    bool backwards = false;
    if (Traverse::root(node) == Traverse::root(anchor)) {
        backwards = range->comparePoint(anchor, anchorAt) > 0;
        if (backwards) {
            range->setEnd(anchor, anchorAt);
        } else {
            range->setStart(anchor, anchorAt);
        }
    }
    setRange(range, backwards ? Direction::Backwards : Direction::Forwards);
}

void Selection::setBaseAndExtent(Node* anchorNode, uint32_t anchorOffset,
                                 Node* focusNode, uint32_t focusOffset)
{
    if (anchorOffset > anchorNode->nodeLength() ||
        focusOffset > focusNode->nodeLength()) {
        throw new DOMException(m_document->executionContext(),
                               DOMException::Code::INDEX_SIZE_ERR);
    }
    if (!isShadowIncludingInclusiveDescendantOfDocument(anchorNode) ||
        !isShadowIncludingInclusiveDescendantOfDocument(focusNode)) {
        return;
    }
    Range* range = collapsedRange(anchorNode, anchorOffset);
    bool backwards = Traverse::root(anchorNode) == Traverse::root(focusNode) &&
                     range->comparePoint(focusNode, focusOffset) < 0;
    if (backwards) {
        range->setStart(focusNode, focusOffset);
    } else {
        range->setEnd(focusNode, focusOffset);
    }
    setRange(range, backwards ? Direction::Backwards : Direction::Forwards);
}

void Selection::selectAllChildren(Node* node)
{
    if (node->nodeType() == Node::DOCUMENT_TYPE_NODE) {
        throw new DOMException(m_document->executionContext(),
                               DOMException::Code::INVALID_NODE_TYPE_ERR);
    }
    if (!isInDocumentTree(node)) {
        return;
    }
    Range* range = Range::create(m_document);
    range->setStart(node, 0);
    range->setEnd(node, node->isCharacterData() ? 0 : node->nodeLength());
    setRange(range, Direction::Forwards);
}

void Selection::deleteFromDocument()
{
    if (hasRangeInDocumentTree()) {
        m_range.value()->deleteContents();
    }
}

bool Selection::containsNode(Node* node, bool allowPartialContainment)
{
    if (!m_range || !isInDocumentTree(node)) {
        return false;
    }
    // The node's first and last boundary points, in its parent when it has
    // one.
    Node* parent = node->parentNode();
    Node* container = parent ? parent : node;
    unsigned first = parent ? node->index() : 0;
    unsigned last = parent ? first + 1 : node->nodeLength();
    Range* range = m_range.value();
    short firstSide = range->comparePoint(container, first);
    short lastSide = range->comparePoint(container, last);
    if (allowPartialContainment) {
        return lastSide >= 0 && firstSide <= 0;
    }
    return firstSide >= 0 && lastSide <= 0;
}

String* Selection::toString()
{
    return m_range ? m_range.value()->toString() : String::emptyString;
}

void Selection::setRange(Optional<Range*> range, Direction direction)
{
    m_range = range;
    m_direction = direction;
    scheduleSelectionChange();
}

// https://w3c.github.io/selection-api/#scheduling-selectionhange-event
void Selection::scheduleSelectionChange()
{
    if (m_hasScheduledSelectionChange) {
        return;
    }
    m_hasScheduledSelectionChange = true;
    ExecutionContext* context = m_document->executionContext();
    context->webBase()->messageLoop()->addIdler(
        context->globalScope(),
        [](size_t, void* data) {
            auto* selection = reinterpret_cast<Selection*>(data);
            selection->m_hasScheduledSelectionChange = false;
            Document* document = selection->m_document;
            document->dispatchEventByUA(
                new Event(document->executionContext(),
                          String::createASCIIString("selectionchange")));
        },
        this);
}
} // namespace Starfish
