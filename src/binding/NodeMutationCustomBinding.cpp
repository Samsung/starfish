/*
 * Copyright (c) 2023-present Samsung Electronics Co., Ltd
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
#include "binding/ScriptBindingSecurity.h"
#include "binding/ScriptWrappable.h"
#include "binding/generated/NodeOrDOMStringUnion.h"
#include "core/dom/CharacterData.h"
#include "core/dom/CustomElementRegistry.h"
#include "core/dom/DOMException.h"
#include "core/dom/Document.h"
#include "core/dom/DocumentFragment.h"
#include "core/dom/DocumentType.h"
#include "core/dom/Element.h"

#include <EscargotPublic.h>

using namespace Escargot;

namespace Starfish {

using NodeMutation = void (Node::*)(const GCVector<NodeOrDOMString>&);

// Web IDL tries the interface member first, then converts other values to
// DOMString. The generated union currently recognizes only string values.
static ValueRef* mutateNodes(ExecutionStateRef* state, Node* node,
                             NodeMutation mutation, size_t argc,
                             ValueRef** argv)
{
    GCVector<NodeOrDOMString> nodes;
    nodes.reserve(argc);
    for (size_t i = 0; i < argc; ++i) {
        auto* value = argv[i];
        if (_CHECK_TYPEOF(value, Node)) {
            nodes.push_back(NodeOrDOMString::createNode(
                static_cast<Node*>(value->asObject()->extraData())));
        } else {
            nodes.push_back(NodeOrDOMString::createDOMString(
                toBrowserString(state, value)));
        }
    }
    try {
        (node->*mutation)(nodes);
    } catch (DOMException* exception) {
        state->throwException(exception->scriptValue());
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }
    return ValueRef::createUndefined();
}

#define DEFINE_NODE_MUTATION(type, method)                                  \
    ValueRef* method##type##Function(ExecutionStateRef* state,              \
                                     ValueRef* thisValue, size_t argc,      \
                                     ValueRef** argv, bool isNewExpression) \
    {                                                                       \
        CustomElementReactionStack reactionStack;                           \
        GENERATE_THIS_AND_CHECK_TYPE(type);                                 \
        return mutateNodes(state, originalObj, &Node::method, argc, argv);  \
    }

#define DEFINE_CHILD_NODE_MUTATIONS(type) \
    DEFINE_NODE_MUTATION(type, before)    \
    DEFINE_NODE_MUTATION(type, after)     \
    DEFINE_NODE_MUTATION(type, replaceWith)

#define DEFINE_PARENT_NODE_MUTATIONS(type) \
    DEFINE_NODE_MUTATION(type, prepend)    \
    DEFINE_NODE_MUTATION(type, append)     \
    DEFINE_NODE_MUTATION(type, replaceChildren)

DEFINE_CHILD_NODE_MUTATIONS(CharacterData)
DEFINE_CHILD_NODE_MUTATIONS(DocumentType)
DEFINE_CHILD_NODE_MUTATIONS(Element)
DEFINE_PARENT_NODE_MUTATIONS(Document)
DEFINE_PARENT_NODE_MUTATIONS(DocumentFragment)
DEFINE_PARENT_NODE_MUTATIONS(Element)

#undef DEFINE_PARENT_NODE_MUTATIONS
#undef DEFINE_CHILD_NODE_MUTATIONS
#undef DEFINE_NODE_MUTATION

} // namespace Starfish
