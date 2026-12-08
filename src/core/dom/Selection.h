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

#ifndef __StarfishSelection__
#define __StarfishSelection__

#include "binding/ScriptWrappable.h"

namespace Starfish {

class Document;
class Node;
class Range;

// https://w3c.github.io/selection-api/#selection-interface
// The selection's range is not live: like every Range here it keeps its
// boundary points when the DOM changes, and no selection is painted.
class Selection : public ScriptWrappable {
public:
    explicit Selection(Document* document);

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(Selection)

    Optional<Node*> anchorNode();
    uint32_t anchorOffset();
    Optional<Node*> focusNode();
    uint32_t focusOffset();
    bool isCollapsed();
    uint32_t rangeCount();
    String* type();
    String* direction();
    Range* getRangeAt(uint32_t index);
    void addRange(Range* range);
    void removeRange(Range* range);
    void removeAllRanges();
    void empty();
    void collapse(Optional<Node*> node, uint32_t offset = 0);
    void setPosition(Optional<Node*> node, uint32_t offset = 0);
    void collapseToStart();
    void collapseToEnd();
    void extend(Node* node, uint32_t offset = 0);
    void setBaseAndExtent(Node* anchorNode, uint32_t anchorOffset,
                          Node* focusNode, uint32_t focusOffset);
    void selectAllChildren(Node* node);
    void deleteFromDocument();
    bool containsNode(Node* node, bool allowPartialContainment = false);
    String* toString();

private:
    enum class Direction : uint8_t { None, Forwards, Backwards };

    bool isInDocumentTree(Node* node);
    bool hasRangeInDocumentTree();
    bool isShadowIncludingInclusiveDescendantOfDocument(Node* node);
    Range* collapsedRange(Node* node, uint32_t offset);
    void setRange(Optional<Range*> range, Direction direction);
    void scheduleSelectionChange();

    Document* m_document;
    Optional<Range*> m_range;
    Direction m_direction;
    bool m_hasScheduledSelectionChange;
};
} // namespace Starfish

#endif
