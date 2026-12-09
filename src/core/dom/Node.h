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

#ifndef __StarfishNode__
#define __StarfishNode__

#include "core/dom/EventTarget.h"
#include "core/style/Style.h"
#include "core/style/ComputedStyle.h"

namespace Starfish {

class CSSSelector;
class CharacterData;
class ComputedStyle;
class Document;
class DocumentFragment;
class DOMTokenList;
class Element;
class Frame;
class HTMLCollection;
class HTMLCustomElement;
class HTMLSlotElement;
class HTMLFormControl;
class HTMLTextEditable;
class HTMLListContainer;
class NodeList;
class RareNodeMembers;
class RareElementMembers;
class NodeOrDOMString;
class PseudoElement;
class StyleResolver;
class StyleResolveContext;
class MutationObserverRegistration;

enum class MutationObserverOptionType : uint8_t;

typedef GCVector<std::pair<String*, HTMLCollection*>> ActiveHTMLCollectionList;
typedef GCVector<std::pair<std::pair<String*, String*>, HTMLCollection*>>
    ActiveStringPairHTMLCollectionList;
typedef GCVector<std::pair<String*, NodeList*>> ActiveNodeListVector;

class RareNodeMembers : public gc {
public:
    RareNodeMembers()
        : m_children(nullptr)
        , m_childNodeList(nullptr)
        , m_domTokenList(nullptr)
        , m_activeHtmlCollectionListsForTagName(nullptr)
        , m_activeHtmlCollectionListsForTagNameNS(nullptr)
        , m_activeHtmlCollectionListsForClassName(nullptr)
        , m_activeNodeListVectorForName(nullptr)
        , m_registeredMutationObservers(nullptr)
        , m_manualSlotAssignment(nullptr)
    {
    }

    virtual ~RareNodeMembers()
    {
    }

    virtual bool isRareElementMembers() const
    {
        return false;
    }

    RareElementMembers* asRareElementMembers() const
    {
        STARFISH_ASSERT(isRareElementMembers());
        return (RareElementMembers*)(this);
    }

    ActiveHTMLCollectionList* ensureActiveHtmlCollectionListForTagName();
    ActiveStringPairHTMLCollectionList*
    ensureActiveHtmlCollectionListForTagNameNS();
    ActiveHTMLCollectionList* ensureActiveHtmlCollectionListForClassName();
    ActiveNodeListVector* ensureActiveNodeListVectorForName();

    NodeList* ensureQueryInActiveNodeListVectorForName(Node* ownerNode,
                                                       String* query);

    GCVector<MutationObserverRegistration*>*
    ensureRegisteredMutationObservers();

    HTMLCollection* hasQueryInActiveHtmlCollectionList(
        ActiveHTMLCollectionList* list, String* query);
    HTMLCollection* hasQueryInActiveHtmlCollectionList(
        ActiveStringPairHTMLCollectionList* list,
        std::pair<String*, String*> query);
    void putActiveHtmlCollectionListWithQuery(ActiveHTMLCollectionList* list,
                                              String* query,
                                              HTMLCollection* coll);
    void putActiveHtmlCollectionListWithQuery(
        ActiveStringPairHTMLCollectionList* list,
        std::pair<String*, String*> query, HTMLCollection* coll);
    void invalidateActiveActiveNodeListCacheIfNeeded();

    HTMLCollection* m_children;
    NodeList* m_childNodeList;
    DOMTokenList* m_domTokenList;

    ActiveHTMLCollectionList* m_activeHtmlCollectionListsForTagName;
    ActiveStringPairHTMLCollectionList* m_activeHtmlCollectionListsForTagNameNS;
    ActiveHTMLCollectionList* m_activeHtmlCollectionListsForClassName;
    ActiveNodeListVector* m_activeNodeListVectorForName;
    Optional<GCVector<MutationObserverRegistration*>*>
        m_registeredMutationObservers;
    Optional<HTMLSlotElement*> m_manualSlotAssignment;
};

struct GetRootNodeOptions {
public:
    STARFISH_MAKE_STACK_ALLOCATED()
    GetRootNodeOptions();

    // Constructor for internal use
    GetRootNodeOptions(bool composed);

    bool composed() const;
    void setComposed(bool composed);

private:
    bool m_composed;
};

class Node : public EventTarget, public DocumentHoldable {
protected:
    Node(Document* document)
        : EventTarget()
        , DocumentHoldable(document)
        , m_inParsing(false)
        , m_inHTMLConstructionSite(false)
        , m_needsStyleRecalc(true)
        , m_needsStyleRecalcOnlyForAnimation(false)
        , m_childNeedsStyleRecalc(true)
        , m_needsFrameTreeBuild(true)
        , m_childNeedsFrameTreeBuild(true)
        , m_isConnected(false)
        , m_didPrepareAnimation(false)
        , m_inShadowRoot(false)
        , m_isSlotted(false)
        , m_isRegisteredToObserverBefore(false)
        , m_didInlineStyleModifiedAfterAttributeSet(false)
        , m_tabIndexWasSetExplicitly(false)
        , m_gotInheritedStyleDirty(false)
        , m_hasDirAttribute(false)
        , m_hasHiddenAttribute(false)
        , m_isRunningOpacityAnimation(false)
        , m_isRunningTransformAnimation(false)
        , m_canBeCountingRoot(false)
        , m_canBeQuoteRoot(false)
        , m_hasRelationalStyle(false)
        , m_affectsHasStyleOfAncestor(false)
        , m_hasStyleDependsOnParent(false)
        , m_hasChildDependingOnHasStyle(false)
        , m_state(NodeStateNormal)
        , m_rareNodeMembers(nullptr)
        , m_nextSibling(nullptr)
        , m_previousSibling(nullptr)
        , m_firstChild(nullptr)
        , m_lastChild(nullptr)
        , m_parentNode(nullptr)
        , m_style(nullptr)
        , m_frame(nullptr)
    {
    }

public:
    /* 4.4 Interface Node */

    enum NodeType {
        ELEMENT_NODE = 1,
        ATTRIBUTE_NODE = 2, // historical
        TEXT_NODE = 3,
        CDATA_SECTION_NODE = 4,    // historical
        ENTITY_REFERENCE_NODE = 5, // historical
        ENTITY_NODE = 6,           // historical
        PROCESSING_INSTRUCTION_NODE = 7,
        COMMENT_NODE = 8,
        DOCUMENT_NODE = 9,
        DOCUMENT_TYPE_NODE = 10,
        DOCUMENT_FRAGMENT_NODE = 11,
        NOTATION_NODE = 12, // historical
    };

    enum DocumentPosition {
        DOCUMENT_POSITION_DISCONNECTED = 0x01,
        DOCUMENT_POSITION_PRECEDING = 0x02,
        DOCUMENT_POSITION_FOLLOWING = 0x04,
        DOCUMENT_POSITION_CONTAINS = 0x08,
        DOCUMENT_POSITION_CONTAINED_BY = 0x10,
        DOCUMENT_POSITION_IMPLEMENTATION_SPECIFIC = 0x20,
    };

    virtual NodeType nodeType() const = 0;
    virtual String* nodeName() = 0;
    virtual Optional<String*> prefix()
    {
        // For nodes other than elements and attributes, the prefix is always
        // null
        return Optional<String*>();
    }

    virtual void beginParsing()
    {
        m_inParsing = true;
    }
    virtual void finishParsing()
    {
        m_inParsing = false;
    }

    bool isConnected() const
    {
        return m_isConnected;
    }

    void setConnected()
    {
        m_isConnected = true;
    }

    void clearConnected()
    {
        m_isConnected = false;
    }

    void setIsInShadowRoot(bool s)
    {
        m_inShadowRoot = s;
    }

    bool isInShadowRoot() const
    {
        return m_inShadowRoot;
    }

    void setIsSlotted(bool s)
    {
        m_isSlotted = s;
    }

    bool isSlotted() const
    {
        return m_isSlotted;
    }

    // A <slot> in a shadow tree is expanded into its flattened slottables by
    // WHATWG DOM "find flattened slottables", so it is never itself one of the
    // nodes ::slotted() represents. (It does stay in the rendering tree as a
    // boxless node -- see RenderingSiblingIterator.) A <slot> whose root is
    // not a shadow root takes no part in slot assignment and is an ordinary
    // element: selector-matchable like any other, and appended as-is when it
    // is itself slotted into a shadow slot.
    bool isFlattenedAwaySlot() const
    {
        return isHTMLSlotElement() && isInShadowRoot();
    }

    void markIsRegisteredToObserverBefore()
    {
        m_isRegisteredToObserverBefore = true;
    }

    ShadowRoot* parentShadowRoot() const
    {
        STARFISH_ASSERT(isInShadowRoot());
        Node* nd = parentNode();
        while (true) {
            if (nd->isShadowRoot()) {
                return nd->asShadowRoot();
            }
            nd = nd->parentNode();
        }
    }

    StyleResolver& styleResolver();

    Document* ownerDocument() const
    {
        if (isDocument()) {
            return nullptr;
        } else {
            return m_document;
        }
    }

    Node* getRootNode()
    {
        Node* n = this;
        while (n) {
            if (!n->parentNode()) {
                break;
            }
            n = n->parentNode();
        }
        return n;
    }

    Node* getRootNode(GetRootNodeOptions options);

    Optional<HTMLSlotElement*> findAssignedSlot();

    Node* renderingParentNode() const;

    // The nearest rendering ancestor that generates a box, i.e. the node whose
    // frame this node's own frame (or, for a boxless node, its children's
    // frames) hangs off. Differs from renderingParentNode() only across
    // `display: contents` ancestors, which stay in the rendering tree for
    // style inheritance but own no frame (css-display-3
    // #valdef-display-contents).
    Node* renderingBoxParentNode() const;

    // The slot this node is assigned to (flat-tree / "find a slot"), or an
    // empty Optional when unassigned. Closed-shadow aware (uses
    // internalShadowRoot); only elements and text are slottable. When present
    // the value is non-null. Shared by rendering and event-path traversal.
    Optional<HTMLSlotElement*> assignedSlotInternal() const;

    // Back reference for HTMLSlotElement.assign() manual slot assignment
    // (https://html.spec.whatwg.org/multipage/scripting.html#dom-slot-assign).
    Optional<HTMLSlotElement*> manualSlotAssignment() const
    {
        if (m_rareNodeMembers) {
            return m_rareNodeMembers->m_manualSlotAssignment;
        }
        return NullOption;
    }

    void setManualSlotAssignment(Optional<HTMLSlotElement*> slot)
    {
        if (!slot) {
            if (m_rareNodeMembers) {
                m_rareNodeMembers->m_manualSlotAssignment = nullptr;
            }
            return;
        }
        ensureRareMembers()->m_manualSlotAssignment = slot;
    }

    Node* parentNode() const
    {
        return m_parentNode;
    }

    virtual Element* parentElement()
    {
        Node* parent = parentNode();
        if (parent && parent->nodeType() == ELEMENT_NODE) {
            return parent->asElement();
        } else {
            return nullptr;
        }
    }

    Element* renderingParentElement()
    {
        Node* parent = renderingParentNode();
        if (parent && parent->nodeType() == ELEMENT_NODE) {
            return parent->asElement();
        } else {
            return nullptr;
        }
    }

    virtual String* localName()
    {
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }

    bool hasChildNodes() const
    {
        return firstChild();
    }

    NodeList* childNodes();

    Node* firstChild() const
    {
        return m_firstChild;
    }

    virtual Node* firstRenderingChild()
    {
        return m_firstChild;
    }

    Node* lastChild() const
    {
        return m_lastChild;
    }

    Node* previousSibling() const
    {
        return m_previousSibling;
    }

    Node* nextSibling() const
    {
        return m_nextSibling;
    }

    String* baseURI() const;

    Optional<String*> nodeValue() const;
    void setNodeValue(Optional<String*> newVal);

    Optional<String*> textContent() const;
    void setTextContent(Optional<String*> val);

    bool isEqualNode(Optional<Node*> other);
    bool isSameNode(Optional<Node*> other);

    void normalize();

    bool isDescendantOf(Optional<Node*> other);

    unsigned index();

    Node* cloneNode(bool deep = false);
    Node* makeShadowClone();
    void validatePreinsert(Node* node, Optional<Node*> child);

    unsigned short compareDocumentPosition(Node* other);

    bool contains(Optional<Node*> other) const
    {
        if (!other) {
            return false;
        }
        return contains(other.value());
    }

    bool contains(const Node* other) const
    {
        if (this == other) {
            return true;
        }
        for (Node* parent = other->parentNode(); parent != nullptr;
             parent = parent->parentNode()) {
            if (parent == this) {
                return true;
            }
        }
        return false;
    }

    // https://dom.spec.whatwg.org/#dom-node-lookupnamespaceuri
    Optional<String*> lookupPrefix(Optional<String*> namespaceUri);
    // https://dom.spec.whatwg.org/#dom-node-lookupnamespaceuri
    Optional<String*> lookupNamespaceURI(Optional<String*> prefix);
    // https://dom.spec.whatwg.org/#dom-node-isdefaultnamespace
    bool isDefaultNamespace(Optional<String*> namespaceUri);

    bool isInDocumentScope();
    bool isInDocumentScopeAndDocumentParticipateInRendering();

    Node* appendChild(Node* child);
    Node* insertBefore(Node* child, Optional<Node*> childRef = nullptr);
    Node* replaceChild(Node* child, Node* childToRemove);
    Node* removeChild(Node* child);

    Node* parserAppendChild(Node* child);
    void parserRemoveChild(Node*);
    void parserInsertBefore(Node* newChild, Node* refChild);
    void parserTakeAllChildrenFrom(Node* oldParent);

    /* 4.5. Interface Document */
    HTMLCollection* getElementsByTagName(String* name);
    HTMLCollection* getElementsByTagName(QualifiedName qualifiedName);
    HTMLCollection* getElementsByTagNameNS(Optional<String*> ns, String* name);
    HTMLCollection* getElementsByClassName(String* classNames);

    void parseSelector(GCVector<CSSSelectorList*>& selectorListContainer,
                       String* selectors);
    Element* querySelector(String* selector);
    NodeList* querySelectorAll(String* selector);

    /* Other methods (not in Node Interface) */

    // When you want to add State,
    // You need to update ComputedStyle::m_styleDamageSourceNodeStateMap and
    // Node::m_state
    enum NodeState {
        NodeStateNormal = 0,
        NodeStateActive = 1 << 0,
        NodeStateFocused = 1 << 1,
        NodeStateHovered = 1 << 2,
        NodeStateTarget = 1 << 3,
        NodeStateLink = 1 << 4,
        // Set on the shadow-including inclusive ancestors of the focused
        // element (:focus-within).
        NodeStateFocusWithin = 1 << 5,
        // Set with NodeStateFocused when focus should be indicated
        // (:focus-visible).
        NodeStateFocusVisible = 1 << 6,
    };

    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(Node);

    void setFirstChild(Node* s)
    {
        m_firstChild = s;
    }

    void setNextSibling(Node* s)
    {
        m_nextSibling = s;
    }

    void setPreviousSibling(Node* s)
    {
        m_previousSibling = s;
    }

    void setParentNode(Node* s)
    {
        if (s != m_parentNode) {
            m_affectsHasStyleOfAncestor = false;
            m_hasStyleDependsOnParent = false;
        }
        m_parentNode = s;
    }

    void setDocument(Document* s)
    {
        m_document = s;
    }

    void remove()
    {
        if (m_parentNode)
            m_parentNode->removeChild(this);
    }

    void after(const GCVector<NodeOrDOMString>& array);
    void before(const GCVector<NodeOrDOMString>& array);
    void replaceWith(const GCVector<NodeOrDOMString>& array);

    template <typename T>
    Node* childMatchedBy(Node* parent, T fn)
    {
        Node* child = parent->firstChild();
        while (child) {
            if (fn(child)) {
                return child;
            }
            Node* matchedDescendant = childMatchedBy(child, fn);
            if (matchedDescendant) {
                return matchedDescendant;
            }
            child = child->nextSibling();
        }
        return nullptr;
    }

    virtual Node* clone() = 0;

    Node* nearestParentElement();

    void setState(NodeState state, bool enable);

    int state()
    {
        return m_state;
    }

    unsigned nodeLength() const;

    bool isSpecificTypeNodeFollowing(NodeType type) const;
    bool isSpecificTypeNodePreceding(NodeType type) const;

    // MUST uses same bit with StyleResolver::StyleDamageFrom
    enum StyleChangeReason {
        JustNeedsRecalcSelf = 0,
        InlineStyleChange = 0,
        IdChange = 1,
        ClassChange = 1 << 1,
        AttributeChange = 1 << 2,
        ElementStateChange = 1 << 3,
        DOMTreeChange = 1 << 4,
        ElementStateChangeDomTree = 1 << 5,
    };
    void setNeedsStyleRecalc(
        StyleChangeReason reason = StyleChangeReason::JustNeedsRecalcSelf,
        bool scheduleRendering = true);
    void invalidateHasStyle()
    {
        if (UNLIKELY(m_hasRelationalStyle || m_affectsHasStyleOfAncestor ||
                     m_hasChildDependingOnHasStyle)) {
            invalidateDependentHasStyles();
        }
    }
    void invalidateAutoDirectionality();
    void setSiblingsNeedsStyleRecalcIfNeeded(StyleChangeReason reason);
    void setChildrenNeedsStyleRecalcIfNeeded(StyleChangeReason reason);

    bool needsStyleRecalc()
    {
        return m_needsStyleRecalc;
    }

    void markNeedsStyleRecalc()
    {
        m_needsStyleRecalc = true;
    }

    void clearNeedsStyleRecalc()
    {
        m_needsStyleRecalc = false;
    }

    void setNeedsStyleRecalcForAnimation();
    bool needsStyleRecalcForAnimation()
    {
        return m_needsStyleRecalcOnlyForAnimation;
    }

    void clearNeedsStyleRecalcForAnimation()
    {
        m_needsStyleRecalcOnlyForAnimation = false;
    }

    void setChildNeedsStyleRecalc()
    {
        m_childNeedsStyleRecalc = true;
        Node* parent = renderingParentNode();
        while (parent) {
            if (parent->m_childNeedsStyleRecalc) {
                break;
            }
            parent->m_childNeedsStyleRecalc = true;
            parent = parent->renderingParentNode();
        }
    }

    void markChildNeedsStyleRecalc()
    {
        m_childNeedsStyleRecalc = true;
    }

    bool childNeedsStyleRecalc()
    {
        return m_childNeedsStyleRecalc;
    }

    void clearChildNeedsStyleRecalc()
    {
        m_childNeedsStyleRecalc = false;
    }

    void setNeedsFrameTreeBuild();
    void setNeedsFrameTreeBuildWithoutSelf();
    // Marks the visibleRect of the stacking context this node paints into
    // (climbing to the nearest rendering ancestor that has a frame when this
    // node has none, e.g. display:none flipping on) dirty for the next
    // stacking-context properties pass.
    void markAncestorStackingContextVisibleRectDirty();

    void markNeedsFrameTreeBuild()
    {
        m_needsFrameTreeBuild = true;
    }

    bool needsFrameTreeBuild()
    {
        return m_needsFrameTreeBuild;
    }

    void clearNeedsFrameTreeBuild()
    {
        m_needsFrameTreeBuild = false;
    }

    void markChildNeedsFrameTreeBuild()
    {
        m_childNeedsFrameTreeBuild = true;
    }

    bool childNeedsFrameTreeBuild()
    {
        return m_childNeedsFrameTreeBuild;
    }

    void clearChildNeedsFrameTreeBuild()
    {
        m_childNeedsFrameTreeBuild = false;
    }

    void propagateMarkChildNeedsFrameTreeBuild();
    void setNeedsLayout(Optional<ComputedStyle*> newStyle = NullOption);
    // Requests a layout of the content of the <svg> viewport this node lives
    // in, instead of a layout of the whole browsing context. Only valid for
    // nodes inside an SVG viewport; falls back to setNeedsLayout() otherwise.
    void setNeedsSVGViewportContentLayout();
    void setNeedsPainting();
    void setNeedsComposite();

    void setStyle(ComputedStyle* style, Optional<StyleResolveContext*> ctx =
                                            Optional<StyleResolveContext*>())
    {
        ComputedStyle* old = m_style;
        m_style = style;
        didComputedStyleChanged(old, style, ctx);
    }

    ComputedStyle* style() const
    {
        return m_style;
    }

    // Clears this node's cached ComputedStyle and, for an element, recurses
    // into its light-DOM subtree. Use when a node falls out of the rendering
    // (flat) tree in a way the top-down style-recalc walk will never revisit
    // -- e.g. removed from the document, or a shadow-host child left
    // unassigned by every slot -- since no future walk will otherwise clear
    // its now-stale style.
    void clearCachedStyleRecursively();

    void setFrame(Frame* frame)
    {
        m_frame = frame;
    }

    Frame* frame()
    {
        return m_frame;
    }
#ifdef STARFISH_ENABLE_TEST
    virtual void dump()
    {
        printf("%s[%p] ", nodeName()->toUTF8NonGCString().data(), this);
    }
#endif
    void loadFontAndChangeFontPercentToFixedIfNeeded(Starfish* starfish,
                                                     float fixedParentFontSize,
                                                     Length parentFontSize,
                                                     Length rootFontSize,
                                                     Font* parentFont);

    std::pair<OverflowValue, OverflowValue> appliedOverflow();
    OverflowValue appliedOverflowX()
    {
        return appliedOverflow().first;
    }
    OverflowValue appliedOverflowY()
    {
        return appliedOverflow().second;
    }

    Element* firstElementChild();
    Element* lastElementChild();
    unsigned long childElementCount();
    void prepend(const GCVector<NodeOrDOMString>& nodes);
    void append(const GCVector<NodeOrDOMString>& nodes);
    void replaceChildren(const GCVector<NodeOrDOMString>& nodes);

    HTMLCollection* children();
    DOMTokenList* classList();
    virtual NamedNodeMap* attributes();

    Element* nextElementSibling();
    Element* previousElementSibling();

    virtual void didComputedStyleChanged(ComputedStyle* oldStyle,
                                         ComputedStyle* newStyle,
                                         Optional<StyleResolveContext*> ctx);

    template <typename F>
    void notifyDOMEventToParentTree(Node* parent, const F& fn)
    {
        while (parent) {
            fn(parent);
            parent = parent->parentNode();
        }
    }

    virtual void didCharacterDataModified(String* before, String* after)
    {
    }
    virtual void didNodeInserted(Node* parent, Node* newChild);
    virtual void didNodeRemoved(Node* parent, Node* oldChild);

    // These two callbacks are fired only document participate in rendering
    virtual void didNodeInsertedToDocumentTree()
    {
        m_inHTMLConstructionSite = false;
    }
    virtual void didNodeRemovedFromDocumentTree();

    virtual void didNodeAdopted(Document* oldDocument)
    {
    }

    virtual void didStateChanged(int oldState, int newState)
    {
    }

    bool hasRareMembers()
    {
        return m_rareNodeMembers != nullptr;
    }
    RareNodeMembers* rareMembers()
    {
        return m_rareNodeMembers;
    }
    virtual RareNodeMembers* ensureRareMembers();

    void invalidateNodeListCacheDueToChangeClassNameOfDescendant();

    bool isPseudoElement() const
    {
        return getPseudoId() != PseudoElementType::PseudoElementNone;
    }

    bool isBeforePseudoElement() const
    {
        return getPseudoId() == PseudoElementType::PseudoElementBefore;
    }

    bool isAfterPseudoElement() const
    {
        return getPseudoId() == PseudoElementType::PseudoElementAfter;
    }

    bool isFirstLetterPseudoElement() const
    {
        return getPseudoId() == PseudoElementType::PseudoElementFirstLetter;
    }

    bool isCounterPseudoElement() const
    {
        return getPseudoId() == PseudoElementType::PseudoElementCounter;
    }

    virtual PseudoElementType getPseudoId() const
    {
        return PseudoElementType::PseudoElementNone;
    }

    virtual bool isContainerNode()
    {
        return true;
    }

    virtual bool isHTMLFormControl() const
    {
        return false;
    }

    HTMLFormControl* asHTMLFormControl()
    {
        STARFISH_ASSERT(isHTMLFormControl());
        return reinterpret_cast<HTMLFormControl*>(this);
    }

    virtual bool isHTMLTextEditable() const
    {
        return false;
    }

    HTMLTextEditable* asHTMLTextEditable() const
    {
        STARFISH_ASSERT(isHTMLTextEditable());
        return (HTMLTextEditable*)this;
    }

    virtual bool isLabelable() const
    {
        return false;
    }

    virtual bool isHTMLListContainer() const
    {
        return false;
    }

    virtual bool isHTMLHyperlinkContainer() const
    {
        return false;
    }

    virtual bool isHTMLTablePartElement() const
    {
        return false;
    }

    virtual bool isHTMLTableColGroupElement() const
    {
        return false;
    }

    virtual bool isHTMLTBodyElement() const
    {
        return false;
    }

    HTMLListContainer* asHTMLListContainer() const
    {
        STARFISH_ASSERT(isHTMLListContainer());
        return (HTMLListContainer*)this;
    }

    PseudoElement* asPseudoElement()
    {
        STARFISH_ASSERT(isPseudoElement());
        return reinterpret_cast<PseudoElement*>(this);
    }

    virtual bool isHTMLCustomElement() const
    {
        return false;
    }

    HTMLCustomElement* asHTMLCustomElement()
    {
        STARFISH_ASSERT(isHTMLCustomElement());
        return reinterpret_cast<HTMLCustomElement*>(this);
    }

    bool isRunningOpacityAnimation()
    {
        return m_isRunningOpacityAnimation;
    }

    bool isRunningTransformAnimation()
    {
        return m_isRunningTransformAnimation;
    }

    void markRunningOpacityAnimation()
    {
        m_isRunningOpacityAnimation = true;
    }

    void markRunningTransformAnimation()
    {
        m_isRunningTransformAnimation = true;
    }

    void clearRunningOpacityAnimation()
    {
        m_isRunningOpacityAnimation = false;
    }

    void clearRunningTransformAnimation()
    {
        m_isRunningTransformAnimation = false;
    }

    void markDidPrepareAnimation()
    {
        m_didPrepareAnimation = true;
    }

    void clearDidPrepareAnimation()
    {
        m_didPrepareAnimation = false;
    }

    bool didPrepareAnimation()
    {
        return m_didPrepareAnimation;
    }

    bool hasQuote()
    {
        if (m_style != nullptr) {
            return m_style->hasQuote();
        }
        return false;
    }

    bool inHTMLConstructionSite()
    {
        return m_inHTMLConstructionSite;
    }

    void setInHTMLConstructionSite(bool value)
    {
        m_inHTMLConstructionSite = value;
    }

    ExecutionContext* executionContext() const override;

    // True means newly registered.
    std::pair<bool, MutationObserverRegistration*>
    registerOrUpdateMutationObserver(
        MutationObserver* observer, const MutationObserverOptionType options,
        const GCUnorderedSet<String*>& attributeFilter);

    void unregisterMutationObserver(MutationObserverRegistration* registration);

    GCVector<MutationObserverRegistration*> interestedObservers(
        const MutationObserverOptionType optionTypes,
        const Optional<QualifiedName>& name);
    void collectInterestedObservers(
        GCVector<MutationObserverRegistration*>& interestedObservers,
        Node* target, const MutationObserverOptionType optionTypes,
        const Optional<QualifiedName>& name);

    bool isSVGChildElement()
    {
        return isSVGElement() && !isSVGSVGElement();
    }

private:
    void validateReplace(Node* node, Node* child);
    Node* hasStyleParent() const;
    static void recordHasStyleDependency(Node* input, Node* dependent);
    void invalidateDependentHasStyles();

protected:
    static inline void fillGCDescriptor(GC_word* desc)
    {
        GC_set_bit(desc, GC_WORD_OFFSET(Node, m_object));   // ScriptWrappable
        GC_set_bit(desc, GC_WORD_OFFSET(Node, m_document)); // DocumentHoladable
        GC_set_bit(desc, GC_WORD_OFFSET(Node, m_eventListeners)); // EventTarget
        GC_set_bit(desc, GC_WORD_OFFSET(Node, m_rareNodeMembers));
        GC_set_bit(desc, GC_WORD_OFFSET(Node, m_nextSibling));
        GC_set_bit(desc, GC_WORD_OFFSET(Node, m_previousSibling));
        GC_set_bit(desc, GC_WORD_OFFSET(Node, m_firstChild));
        GC_set_bit(desc, GC_WORD_OFFSET(Node, m_lastChild));
        GC_set_bit(desc, GC_WORD_OFFSET(Node, m_parentNode));
        GC_set_bit(desc, GC_WORD_OFFSET(Node, m_style));
        GC_set_bit(desc, GC_WORD_OFFSET(Node, m_frame));
    }

    Node* getDoctypeChild();
    bool m_inParsing : 1;
    bool m_inHTMLConstructionSite : 1;
    bool m_needsStyleRecalc : 1;
    bool m_needsStyleRecalcOnlyForAnimation : 1;
    bool m_childNeedsStyleRecalc : 1;
    bool m_needsFrameTreeBuild : 1;
    bool m_childNeedsFrameTreeBuild : 1;
    bool m_isConnected : 1;
    bool m_didPrepareAnimation : 1;
    bool m_inShadowRoot : 1;
    bool m_isSlotted : 1;
    bool m_isRegisteredToObserverBefore : 1;
    // for Element
    bool m_didInlineStyleModifiedAfterAttributeSet : 1;
    bool m_tabIndexWasSetExplicitly : 1;
    friend class StyleResolver;
    bool m_gotInheritedStyleDirty : 1; // this flag only used in style resolver
    // for HTMLElelement
    bool m_hasDirAttribute : 1;
    bool m_hasHiddenAttribute : 1;
    // for animation
    bool m_isRunningOpacityAnimation : 1;
    bool m_isRunningTransformAnimation : 1;
    bool m_canBeCountingRoot : 1;
    bool m_canBeQuoteRoot : 1;
    bool m_hasRelationalStyle : 1;
    bool m_affectsHasStyleOfAncestor : 1;
    bool m_hasStyleDependsOnParent : 1;
    bool m_hasChildDependingOnHasStyle : 1;

    int m_state : 7;

    RareNodeMembers* m_rareNodeMembers;

private:
    Node* m_nextSibling;
    Node* m_previousSibling;
    Node* m_firstChild;
    Node* m_lastChild;
    Node* m_parentNode;
    ComputedStyle* m_style;
    Frame* m_frame;
};
} // namespace Starfish

#endif
