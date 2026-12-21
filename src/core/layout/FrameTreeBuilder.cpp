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
#include "core/dom/Document.h"
#include "core/dom/Node.h"
#include "core/dom/Element.h"
#include "core/dom/HTMLElement.h"
#include "core/dom/HTMLHtmlElement.h"
#include "core/dom/HTMLInputElement.h"
#include "platform/loader/ImageResource.h"
#include "core/dom/HTMLListContainer.h"
#include "core/dom/HTMLLIElement.h"
#include "core/dom/HTMLSelectElement.h"
#include "core/dom/HTMLSlotElement.h"
#include "core/dom/PseudoElement.h"
#include "core/dom/Text.h"
#include "core/dom/Traverse.h"
#include "core/dom/svg/SVGSVGElement.h"
#include "core/dom/svg/SVGUseElement.h"
#include "core/page/Window.h"
#include "core/page/WebView.h"
#include "core/layout/Frame.h"
#include "core/layout/FrameText.h"
#include "core/layout/FrameCounterText.h"
#include "core/layout/FrameQuoteText.h"
#include "core/layout/FrameInline.h"
#include "core/layout/FrameBlockBox.h"
#include "core/layout/FrameDocument.h"
#include "core/layout/FrameFlexibleBox.h"
#include "core/layout/FrameGridBox.h"
#include "core/layout/FrameReplaced.h"
#include "core/layout/FrameReplacedImage.h"
#include "core/layout/FrameTableBox.h"
#include "core/layout/FrameTableRowBox.h"
#include "core/layout/FrameTableSectionBox.h"
#include "core/layout/FrameTableCellBox.h"
#include "core/layout/FrameTableColBox.h"
#include "core/layout/FrameTableCaptionBox.h"
#include "core/layout/FrameTableObjectBox.h"
#include "core/layout/FrameTreeBuilder.h"
#include "core/layout/FrameInputBox.h"
#include "core/layout/FrameButtonBox.h"
#include "core/layout/FrameSelectBox.h"
#include "core/layout/FrameOptGroupBox.h"
#include "core/layout/FrameOptionBox.h"
#ifdef STARFISH_ENABLE_MULTIMEDIA
#include "core/layout/FrameReplacedVideo.h"
#endif
#include "core/layout/FrameReplacedIFrame.h"
#ifdef STARFISH_ENABLE_CANVAS
#include "core/layout/FrameReplacedCanvas.h"
#endif
#include "core/layout/FrameReplacedObject.h"
#include "core/layout/FrameLineBreak.h"
#include "core/layout/svg/FrameSVGSVGBox.h"

namespace Starfish {

FrameTreeBuilderContext::FrameTreeBuilderContext(
    FrameBlockBox* currentBlockContainer)
{
    m_isInFrameInlineFlow = false;
    m_isInFrameFlexFlow = false;
    m_isInFrameGridFlow = false;
    m_seenNewFrameCounter = false;
    m_seenNewFrameQuote = false;
    m_lastAnonymousTableObjectParent = nullptr;
    setCurrentBlockContainer(currentBlockContainer);
}

void FrameTreeBuilderContext::setCurrentBlockContainer(
    FrameBlockBox* blockContainer)
{
    m_currentBlockContainer = blockContainer;
    m_isInFrameFlexFlow = blockContainer->isFrameFlexibleBox();
    m_isInFrameGridFlow = blockContainer->isFrameGridBox();
}

FrameBlockBox* FrameTreeBuilderContext::currentBlockContainer()
{
    return m_currentBlockContainer;
}

void FrameTreeBuilderContext::setLastAnonymousTableObjectParent(
    FrameTableObjectBox* parent)
{
    m_lastAnonymousTableObjectParent = parent;
}

FrameTableObjectBox* FrameTreeBuilderContext::lastAnonymousTableObjectParent()
{
    return m_lastAnonymousTableObjectParent;
}

std::unordered_map<Node*, FrameInline*>&
FrameTreeBuilderContext::frameInlineItem()
{
    return m_frameInlineItem;
}

bool FrameTreeBuilderContext::isInFrameInlineFlow() const
{
    return m_isInFrameInlineFlow;
}

void FrameTreeBuilderContext::setIsInFrameInlineFlow(bool b)
{
    m_isInFrameInlineFlow = b;
}

bool FrameTreeBuilderContext::isInFrameFlexFlow() const
{
    return m_isInFrameFlexFlow;
}

bool FrameTreeBuilderContext::isInFrameGridFlow() const
{
    return m_isInFrameGridFlow;
}

void FrameTreeBuilderContext::setIsInFrameFlexFlow(bool b)
{
    m_isInFrameFlexFlow = b;
}

void FrameTreeBuilderContext::setIsInFrameGridFlow(bool b)
{
    m_isInFrameGridFlow = b;
}

bool FrameTreeBuilderContext::isInFrameTableFlow() const
{
    return m_currentBlockContainer->isFrameTableObjectBox() ||
           m_lastAnonymousTableObjectParent != nullptr;
}

void FrameTreeBuilder::clearTree(Node* current)
{
    if (!current->frame()) {
        // A frameless node may still have children holding frames: a
        // `display: contents` node never owns one, and a node that just lost
        // its box (e.g. a slot styled display:none whose slotted content was
        // rendered before) has not had its children swept yet. Keep
        // descending while there is a style to go on; the descendants of a
        // display:none subtree had theirs cleared, so the walk stops there.
        if (!current->style()) {
            return;
        }
    }

    current->setFrame(nullptr);

    RenderingSiblingIterator iter(current->firstRenderingChild());
    while (true) {
        Optional<Node*> child = iter.next();
        if (!child) {
            break;
        }
        clearTree(child.value());
    }

    // A slot's rendering children are its assigned nodes; its fallback
    // content, rendered until those nodes were assigned, may still hold
    // frames that the walk above no longer reaches.
    if (current->isHTMLSlotElement() &&
        current->asHTMLSlotElement()->immutableAssignedNodes().size()) {
        for (Node* child = current->firstChild(); child;
             child = child->nextSibling()) {
            clearTree(child);
        }
    }
}

void FrameTreeBuilder::needsFrameTreeBuildFromChildrenOfThisFrame(Frame* f)
{
    Frame* parent = f;
    while (parent->firstChild()) {
        parent->removeChild(parent->firstChild());
    }

    RenderingSiblingIterator iter(f->node()->firstRenderingChild());
    while (true) {
        Optional<Node*> child = iter.next();
        if (!child) {
            break;
        }
        child->markNeedsFrameTreeBuild();
        clearTree(child.value());
    }

    Node* node = parent->node();
    while (node) {
        node->markChildNeedsFrameTreeBuild();
        node = node->renderingParentNode();
    }

    parent->propagateMarkNeedsLayout();
}

Frame* FrameTreeBuilder::findNearestBlock(Frame* f)
{
    if (!f) {
        return nullptr;
    } else {
        while (f) {
            if (!f->isAnonymous() &&
                (f->isBlockLevel() || f->isFrameTableCellBox())) {
                break;
            }
            f = f->parent();
        }
        return f;
    }
}

Frame* FrameTreeBuilder::findNearestBlockStartPositionOfFrameTreeBuildCandidate(
    Frame* f)
{
    if (!f) {
        return nullptr;
    } else {
        while (f) {
            if (!f->isAnonymous() && !f->didSpiltFrameInline() &&
                (f->isBlockLevel(true) || f->isFrameTableCellBox() ||
                 f->isFrameInputBox() || f->isFrameSVGBox() ||
                 f->isFrameSVGSVGBox())) {
                break;
            }
            f = f->parent();
        }
        return f;
    }
}

template <typename T>
static T* createAnonymousBlockBox(FrameBlockBox* blockContainer, Node* node,
                                  DisplayValue display)
{
    ComputedStyle* style = new ComputedStyle(blockContainer->style());
    style->setDisplay(display);
    style->loadResources(node);
    style->arrangeStyleValues(blockContainer->style(), node);

    return new T(nullptr, style);
}

template <typename T>
static T* wrapWithAnonymousBlockBox(FrameBlockBox* blockContainer, Node* node,
                                    DisplayValue display, Frame* frame)
{
    T* blockBox = createAnonymousBlockBox<T>(blockContainer, node, display);
    blockBox->appendChild(frame);
    blockContainer->appendChild(blockBox);
    return blockBox;
}

void FrameTreeBuilder::insertFlexItemChild(FrameBlockBox* blockContainer,
                                           Frame* currentFrame,
                                           Node* currentNode,
                                           FrameTreeBuilderContext& ctx)
{
    bool isFlexItem =
        (currentFrame->isBlockLevel() || currentFrame->isFrameSVGSVGBox()) &&
        !currentFrame->isFrameLineBreak() &&
        !currentFrame->isAbsolutePositioned();
    if (isFlexItem) {
        blockContainer->appendChild(currentFrame);
        currentFrame->markFlexItem();
    } else {
        Frame* last = blockContainer->lastChild();

        if (last && last->isAnonymous()) {
            last->appendChild(currentFrame);
            last->markFlexItem();
        } else {
            Frame* f = wrapWithAnonymousBlockBox<FrameBlockBox>(
                blockContainer, currentNode, DisplayValue::BlockDisplayValue,
                currentFrame);
            f->markFlexItem();
        }
    }
}

void FrameTreeBuilder::insertGridItemChild(FrameBlockBox* blockContainer,
                                           Frame* currentFrame,
                                           Node* currentNode,
                                           FrameTreeBuilderContext& ctx)
{
    // FIXME
    bool isGridItem =
        (currentFrame->isBlockLevel() || currentFrame->isFrameSVGSVGBox()) &&
        !currentFrame->isFrameLineBreak();

    if (isGridItem) {
        blockContainer->appendChild(currentFrame);
        currentFrame->markGridItem();
    } else {
        Frame* last = blockContainer->lastChild();
        if (last && last->isAnonymous()) {
        } else {
            Frame* f = wrapWithAnonymousBlockBox<FrameBlockBox>(
                blockContainer, currentNode, DisplayValue::BlockDisplayValue,
                currentFrame);
            f->markGridItem();
        }
    }
}

static bool isProperTableChild(Frame* child, Frame* parent)
{
    if (parent->isFrameTableBox()) {
        return (child->isFrameTableColBox() &&
                child->style()->display() ==
                    DisplayValue::TableColumnGroupDisplayValue) ||
               child->isFrameTableCaptionBox() ||
               child->isFrameTableSectionBox();
    } else if (parent->isFrameTableColBox() &&
               parent->style()->display() ==
                   DisplayValue::TableColumnGroupDisplayValue) {
        return child->isFrameTableColBox() &&
               child->style()->display() ==
                   DisplayValue::TableColumnDisplayValue;
    } else if (parent->isFrameTableSectionBox()) {
        return child->isFrameTableRowBox();
    } else if (parent->isFrameTableRowBox()) {
        return child->isFrameTableCellBox();
    } else if (parent->isFrameTableCaptionBox() ||
               parent->isFrameTableCellBox()) {
        return !child->isFrameTableObjectBox() || child->isFrameTableBox();
    } else {
        return false;
    }
}

static FrameTableObjectBox* findProperAnonymousTableObjectParent(
    Frame* child, Frame* lastAnonymousTableObjectParent)
{
    Frame* parent = lastAnonymousTableObjectParent;
    while (!parent->isFrameTableBox() && parent->isAnonymous()) {
        if (isProperTableChild(child, parent)) {
            return parent->asFrameTableObjectBox();
        }
        parent = parent->parent();
    }

    if (parent->isFrameTableBox() && parent->isAnonymous()) {
        if (isProperTableChild(child, parent)) {
            return parent->asFrameTableObjectBox();
        }
    }
    return nullptr;
}

FrameTableObjectBox* FrameTreeBuilder::createAnonymousTableObjectParent(
    FrameBlockBox* blockContainer,
    FrameTableObjectBox* lastAnonymousTableObjectParent, Frame* currentFrame,
    Node* currentNode, FrameTreeBuilderContext& ctx)
{
    Frame* parent = nullptr;
    if ((currentFrame->isFrameTableColBox() &&
         currentFrame->style()->display() ==
             DisplayValue::TableColumnGroupDisplayValue) ||
        currentFrame->isFrameTableCaptionBox() ||
        currentFrame->isFrameTableSectionBox()) {
        if (ctx.isInFrameInlineFlow()) {
            parent = createAnonymousBlockBox<FrameTableBox>(
                blockContainer, currentNode,
                DisplayValue::InlineTableDisplayValue);
        } else {
            parent = createAnonymousBlockBox<FrameTableBox>(
                blockContainer, currentNode, DisplayValue::TableDisplayValue);
        }
    } else if ((currentFrame->isFrameTableColBox() &&
                currentFrame->style()->display() ==
                    DisplayValue::TableColumnDisplayValue)) {
        parent = createAnonymousBlockBox<FrameTableColBox>(
            blockContainer, currentNode,
            DisplayValue::TableColumnGroupDisplayValue);
    } else if (currentFrame->isFrameTableRowBox()) {
        parent = createAnonymousBlockBox<FrameTableSectionBox>(
            blockContainer, currentNode,
            DisplayValue::TableRowGroupDisplayValue);
    } else if (currentFrame->isFrameTableCellBox()) {
        parent = createAnonymousBlockBox<FrameTableRowBox>(
            blockContainer, currentNode, DisplayValue::TableRowDisplayValue);
    } else {
        parent = createAnonymousBlockBox<FrameTableCellBox>(
            blockContainer, currentNode, DisplayValue::TableCellDisplayValue);
    }

    if (parent->isFrameTableBox()) {
        insertChild(blockContainer, parent, currentNode, ctx);
    } else {
        insertTableObjectChild(blockContainer, lastAnonymousTableObjectParent,
                               parent, currentNode, ctx);
    }

    return parent->asFrameTableObjectBox();
}

void FrameTreeBuilder::insertTableObjectChild(
    FrameBlockBox* blockContainer,
    FrameTableObjectBox* lastAnonymousTableObjectParent, Frame* currentFrame,
    Node* currentNode, FrameTreeBuilderContext& ctx)
{
    Frame* parent = nullptr;
    if (isProperTableChild(currentFrame, blockContainer)) {
        parent = blockContainer;
    } else if (lastAnonymousTableObjectParent) {
        parent = findProperAnonymousTableObjectParent(
            currentFrame, lastAnonymousTableObjectParent);
    }

    if (!parent) {
        parent = createAnonymousTableObjectParent(
            blockContainer, lastAnonymousTableObjectParent, currentFrame,
            currentNode, ctx);
    }
    if (parent->isFrameTableCellBox()) {
        insertChild(parent->asFrameBlockBox(), currentFrame, currentNode, ctx);
    } else {
        parent->appendChild(currentFrame);
    }
}

static bool isIgnorableWhiteSpace(Frame* parent, Frame* child)
{
    bool containOnlyWhiteSpace =
        child->isFrameText() &&
        child->asFrameText()->text()->containsOnlyWhitespace();
    if (parent) {
        if (parent->isFrameTableObjectBox() && !parent->isFrameTableCellBox() &&
            !parent->isFrameTableCaptionBox()) {
            return containOnlyWhiteSpace;
        } else if (!parent->firstChild()) {
            return containOnlyWhiteSpace && child->shouldIgnoreNewlineChar();
        } else {
            return false;
        }
    }
    return containOnlyWhiteSpace && child->shouldIgnoreNewlineChar();
}

void FrameTreeBuilder::insertChild(FrameBlockBox* blockContainer,
                                   Frame* currentFrame, Node* currentNode,
                                   FrameTreeBuilderContext& ctx)
{
    if (ctx.isInFrameTableFlow()) {
        FrameTableObjectBox* tableParent = nullptr;
        if (blockContainer->isFrameTableObjectBox()) {
            tableParent = blockContainer->asFrameTableObjectBox();
        } else {
            tableParent = ctx.lastAnonymousTableObjectParent();
        }
        if (isIgnorableWhiteSpace(tableParent, currentFrame)) {
            return;
        }
    }

    bool isNormalFlowBlockChild = currentFrame->isBlockLevel() &&
                                  !currentFrame->isFrameLineBreak() &&
                                  currentFrame->isNormalFlow();

    if (ctx.isInFrameInlineFlow() && !isNormalFlowBlockChild) {
        auto iter =
            ctx.frameInlineItem().find(currentNode->renderingBoxParentNode());
        if (iter != ctx.frameInlineItem().end()) {
            iter->second->appendChild(currentFrame);
        }
        return;
    } else if (ctx.isInFrameFlexFlow()) {
        insertFlexItemChild(blockContainer, currentFrame, currentNode, ctx);
        return;
    } else if (ctx.isInFrameGridFlow()) {
        insertGridItemChild(blockContainer, currentFrame, currentNode, ctx);
        return;
    } else if (currentFrame->isFrameTableObjectBox() &&
               !currentFrame->isFrameTableBox()) {
        insertTableObjectChild(blockContainer,
                               ctx.lastAnonymousTableObjectParent(),
                               currentFrame, currentNode, ctx);
        return;
    } else {
        if (blockContainer->isFrameTableObjectBox()) {
            if (!blockContainer->isFrameTableCellBox() &&
                !blockContainer->isFrameTableCaptionBox()) {
                if (blockContainer->isFrameTableColBox()) {
                    if (blockContainer->style()->display() ==
                        DisplayValue::TableColumnGroupDisplayValue) {
                        if (!(currentFrame->isFrameTableColBox() &&
                              currentFrame->style()->display() ==
                                  DisplayValue::TableColumnDisplayValue)) {
                            return;
                        }
                    } else {
                        return;
                    }
                }

                insertTableObjectChild(blockContainer,
                                       ctx.lastAnonymousTableObjectParent(),
                                       currentFrame, currentNode, ctx);
                return;
            }
        }
    }

    if (isIgnorableWhiteSpace(blockContainer, currentFrame)) {
        return;
    }

    if (blockContainer->hasBlockFlow()) {
        if (isNormalFlowBlockChild) {
            // Block... + Block case
            blockContainer->appendChild(currentFrame);
        } else {
            // Block... + Inline case
            Frame* last = blockContainer->lastChild();

            STARFISH_ASSERT(last);

            if (!last->isAnonymous() || last->isFrameTableBox()) {
                if (isIgnorableWhiteSpace(nullptr, currentFrame)) {
                    return;
                }

                wrapWithAnonymousBlockBox<FrameBlockBox>(
                    blockContainer, currentNode,
                    DisplayValue::BlockDisplayValue, currentFrame);
            } else {
                last->appendChild(currentFrame);
            }
        }
    } else {
        if (blockContainer->firstChild() && isNormalFlowBlockChild) {
            // Inline... + Block case
            FrameBox* blockBox = createAnonymousBlockBox<FrameBlockBox>(
                blockContainer, currentNode, DisplayValue::BlockDisplayValue);
            Frame* child = blockContainer->firstChild();
            while (child) {
                blockContainer->removeChild(child);
                blockBox->appendChild(child);
                child = blockContainer->firstChild();
            }

            blockContainer->appendChild(blockBox);
            blockContainer->appendChild(currentFrame);
        } else {
            // Inline... + Inline case
            blockContainer->appendChild(currentFrame);
        }
    }
}

Frame* findPseudoFrameForTable(Frame* frame, bool isBefore = true)
{
    Frame* pseudoFrame = frame;
    while (pseudoFrame) {
        if (pseudoFrame->node() && pseudoFrame->node()->isPseudoElement()) {
            break;
        }
        pseudoFrame =
            isBefore ? pseudoFrame->firstChild() : pseudoFrame->lastChild();
    }
    return pseudoFrame;
}

static PseudoElement* buildListCounter(Node* parent,
                                       FrameCounterText::CounterType type)
{
    // Generate style for PseudoElement
    ComputedStyle* pseudoStyle = new ComputedStyle(parent->style());
    pseudoStyle->loadResources(parent, parent->style());
    pseudoStyle->arrangeStyleValues(parent->style(), parent);
    pseudoStyle->setDisplay(DisplayValue::InlineBlockDisplayValue);

    // Generate pseudo element
    PseudoElement* pseudoElement = new PseudoElement(
        parent->document(), nullptr, PseudoElementType::PseudoElementCounter);
    pseudoElement->setStyle(pseudoStyle);
    pseudoElement->setParentNode(parent);
    pseudoElement->setFrame(new FrameBlockBox(pseudoElement, nullptr));
    pseudoElement->clearNeedsStyleRecalc();
    pseudoElement->clearNeedsFrameTreeBuild();

    // Generate style for Text
    ComputedStyle* textStyle = new ComputedStyle(pseudoElement->style());
    textStyle->loadResources(pseudoElement, pseudoElement->style());
    textStyle->arrangeStyleValues(pseudoElement->style(), pseudoElement);
    textStyle->setWhiteSpace(WhiteSpaceValue::PreWhiteSpaceValue);

    // Generate text node
    Text* textNode = new Text(parent->document(), String::emptyString);
    textNode->setParentNode(pseudoElement);
    textNode->setStyle(textStyle);
    textNode->setFrame(new FrameCounterText(textNode, type));
    textNode->clearNeedsStyleRecalc();
    textNode->clearNeedsFrameTreeBuild();

    pseudoElement->frame()->appendChild(textNode->frame());

    return pseudoElement;
}

// The marker goes in the list item's first line, so an absolutely
// positioned descendant cannot host it; the list item itself can be
// positioned.
static FrameBlockBox* findOutsideCounterAttachableFrameBlockBox(
    Frame* root, bool isListItem = true)
{
    if ((isListItem || !root->isAbsolutePositioned()) &&
        root->isFrameBlockBox() && !root->asFrameBlockBox()->hasBlockFlow() &&
        root->hasChildren()) {
        return root->asFrameBlockBox();
    }
    Frame* f = root->firstChild();
    while (f) {
        FrameBlockBox* subresult =
            findOutsideCounterAttachableFrameBlockBox(f, false);
        if (subresult) {
            return subresult;
        }
        f = f->next();
    }
    return nullptr;
}

void FrameTreeBuilder::buildListCounterInsideIfNeeds(
    FrameTreeBuilderContext& ctx, Node* parent)
{
    DisplayValue display = parent->style()->display();
    if (display != DisplayValue::ListItemDisplayValue) {
        return;
    }
    if (!parent->style()->hasVisibleListCounter()) {
        return;
    }
    if (parent->style()->listStylePosition() !=
        ListStylePositionValue::ListStylePositionInside) {
        return;
    }
    Frame* parentFrame = parent->frame();
    if (!parentFrame) {
        return;
    }

    PseudoElement* pseudoElement =
        buildListCounter(parent, FrameCounterText::CounterTypeListInside);
    ctx.setSeenNewFrameCounter();

    FrameTreeBuilder::insertChild(ctx.currentBlockContainer(),
                                  pseudoElement->frame(), pseudoElement, ctx);
}

void FrameTreeBuilder::buildListCounterOutsideIfNeeds(
    FrameTreeBuilderContext& ctx, Node* parent)
{
    DisplayValue display = parent->style()->display();
    if (display != DisplayValue::ListItemDisplayValue) {
        return;
    }
    if (!parent->style()->hasVisibleListCounter()) {
        return;
    }
    if (parent->style()->listStylePosition() !=
        ListStylePositionValue::ListStylePositionOutside) {
        return;
    }
    Frame* parentFrame = parent->frame();
    if (!parentFrame) {
        return;
    }

    PseudoElement* pseudoElement =
        buildListCounter(parent, FrameCounterText::CounterTypeListOutside);
    pseudoElement->style()->setWidth(Length(Length::Fixed, 0));
    ctx.setSeenNewFrameCounter();

    // Append frame
    FrameBlockBox* t = findOutsideCounterAttachableFrameBlockBox(parentFrame);
    if (t) {
        t->prependChild(pseudoElement->frame());
    } else {
        STARFISH_ASSERT(parentFrame->isFrameBlockBox());
        FrameBlockBox* wrapper = createAnonymousBlockBox<FrameBlockBox>(
            parentFrame->asFrameBlockBox(), parent,
            DisplayValue::BlockDisplayValue);
        wrapper->appendChild(pseudoElement->frame());
        parentFrame->prependChild(wrapper);
    }
}

void FrameTreeBuilder::createPseudoElement(Node* parent,
                                           PseudoElementType pseudoId,
                                           FrameTreeBuilderContext& ctx)
{
    STARFISH_ASSERT(pseudoId >= PseudoElementGeneralTypeStart &&
                    pseudoId <= PseudoElementGeneralTypeEnd);
    if (!parent->isElement() || parent->isPseudoElement()) {
        return;
    }
    if (!parent->style()->seenPseudoElement(pseudoId)) {
        return;
    }

    PseudoElement* pseudoElement = nullptr;
    if (pseudoId >= PseudoElementMappedTypeStart &&
        pseudoId <= PseudoElementMappedTypeEnd) {
        pseudoElement = parent->asElement()
                            ->rareMembers()
                            ->asRareElementMembers()
                            ->m_pseudoElementMap->pseudoElement(pseudoId);
        if (!pseudoElement) {
            // null means !pseudoElementFrameIsNeeded(pseudoStyle) or content is
            // null
            return;
        }
    } else {
        pseudoElement = new PseudoElement(parent->document(),
                                          parent->asElement(), pseudoId);
        pseudoElement->setParentNode(parent);
    }

    Frame* pseudoParentFrame = nullptr;
    ComputedStyle* parentStyle = parent->style();
    if (pseudoId == PseudoElementType::PseudoElementFirstLetter) {
        if (Frame* nextFrame =
                FirstLetterPseudoElement::firstLetterFrameText(pseudoElement)) {
            pseudoParentFrame = nextFrame->parent();
            parentStyle = nextFrame->style();
        }
    } else if (pseudoElement->renderingBoxParentNode()) {
        pseudoParentFrame = pseudoElement->renderingBoxParentNode()->frame();
    }

    if (!pseudoParentFrame) {
        return;
    }

    ComputedStyle* pseudoStyle = parent->style()->pseudoStyle(
        parent->asElement(), pseudoId, parentStyle);
    if (!pseudoElementFrameIsNeeded(pseudoStyle)) {
        return;
    }
    if ((pseudoId == PseudoElementType::PseudoElementBefore ||
         pseudoId == PseudoElementType::PseudoElementAfter) &&
        !pseudoStyle->content()) {
        return;
    }

    if (pseudoId < PseudoElementMappedTypeStart ||
        pseudoId > PseudoElementMappedTypeEnd) {
        pseudoElement->setStyle(pseudoStyle);
    }

    if (pseudoElement->isFirstLetterPseudoElement()) {
        Frame* pseudoFrame;
        if (pseudoStyle->floating() != FloatValue::NoneFloatValue) {
            pseudoFrame = new FrameBlockBox(pseudoElement, nullptr);
        } else {
            pseudoFrame = new FrameInline(pseudoElement);
        }
        Frame* originalFrameText =
            FirstLetterPseudoElement::firstLetterFrameText(pseudoElement);
        pseudoParentFrame->insertBefore(originalFrameText, pseudoFrame);

        STARFISH_ASSERT(originalFrameText->isFrameText());
        String* originalText = originalFrameText->asFrameText()->text();
        size_t length =
            FirstLetterPseudoElement::firstLetterLength(originalText);

        Text* letter = new Text(originalFrameText->node()->document(),
                                originalText->substring(0, length));
        ComputedStyle* letterStyle = new ComputedStyle(pseudoStyle);
        letterStyle->loadResources(pseudoElement);
        letterStyle->arrangeStyleValues(pseudoStyle, pseudoElement);
        letter->setStyle(letterStyle);
        letter->setParentNode(pseudoElement);
        letter->clearNeedsStyleRecalc();
        FrameText* letterFrameText = new FrameText(letter, letterStyle);
        letter->setFrame(letterFrameText);
        pseudoFrame->appendChild(letterFrameText);

        Text* remainingText = new Text(
            originalFrameText->node()->document(),
            originalText->substring(length, originalText->length() - length));
        remainingText->setStyle(originalFrameText->style());
        remainingText->setParentNode(parent);
        FrameText* remainingFrameText =
            new FrameText(remainingText, originalFrameText->style());
        remainingText->setFrame(remainingFrameText);

        pseudoParentFrame->insertBefore(originalFrameText, remainingFrameText);
        pseudoParentFrame->removeChild(originalFrameText);
        originalFrameText->setParent(pseudoParentFrame);
    } else if (pseudoElement->isBeforePseudoElement() ||
               pseudoElement->isAfterPseudoElement()) {
        if (!pseudoElement->style()->hasRareComputeStyleData()) {
            return;
        }

        buildTree(pseudoElement, ctx, true);
    }

    STARFISH_ASSERT(parent->isElement());
}

// A drop-down select shows only its selected option. The HTML parser keeps
// other elements, such as <hr> or <div>, inside a select. They get no box
// while the select is a drop-down.
static bool isHiddenInDropDownSelect(Node* node)
{
    if (!node->isElement() || node->isHTMLOptionElement() ||
        node->isHTMLOptGroupElement()) {
        return false;
    }
    Node* parent = node->parentNode();
    if (parent && parent->isHTMLOptGroupElement()) {
        parent = parent->parentNode();
    }
    return parent && parent->isHTMLSelectElement() &&
           parent->asHTMLSelectElement()->displaySize() == 1;
}

Frame* FrameTreeBuilder::createFrame(Node* current,
                                     FrameTreeBuilderContext& ctx, bool force)
{
    DisplayValue display = current->style()->display();
    bool isVisible = display != DisplayValue::NoneDisplayValue &&
                     !isHiddenInDropDownSelect(current);
    if (!isVisible) {
        current->clearNeedsFrameTreeBuild();
        FrameTreeBuilder::clearTree(current);
        return nullptr;
    }

    if (ComputedStyle::isDisplayTableValueType(display) &&
        current->style()->originalVisibility() ==
            VisibilityValue::CollapseVisibilityValue) {
        return nullptr;
    }

#ifdef STARFISH_ENABLE_MULTIMEDIA
    if (current->isHTMLVideoElement()) {
        return new FrameReplacedVideo(current);
    }
#endif
#ifdef STARFISH_ENABLE_CANVAS
    if (current->isHTMLCanvasElement()) {
        return new FrameReplacedCanvas(current);
    }
#endif
    if (current->isHTMLInputElement()) {
        auto resource = current->asHTMLInputElement()->imageButtonResource();
        if (resource && resource.value()->imageData()) {
            return new FrameReplacedImage(current);
        }
    }
    if (current->isHTMLImageElement()) {
        return new FrameReplacedImage(current);
    } else if (current->isHTMLIFrameElement()) {
        return new FrameReplacedIFrame(current);
    } else if (current->isHTMLBRElement()) {
        return new FrameLineBreak(current);
    } else if (current->isHTMLObjectElement()) {
        return new FrameReplacedObject(current);
    } else if (current->isHTMLSelectElement()) {
        return new FrameSelectBox(current, nullptr);
    } else if (current->isHTMLOptGroupElement()) {
        return new FrameOptGroupBox(current, nullptr);
    } else if (current->isHTMLOptionElement()) {
        return FrameOptionBox::buildFrameTree(current, ctx, force);
    } else if (display == DisplayValue::BoxDisplayValue ||
               display == DisplayValue::InlineBoxDisplayValue) {
        // Note: box(-webkit-box) and inline-box(-webkit-inline-box) are that
        // existed before flex became a spec. Since these was deprecated by
        // flex, we don't need to fully support it.
        // However, during commercial support(VD), there are behaviors caused
        // by these features. So to support these as easily as possible,
        // we handle them as a flex.
        return new FrameFlexibleBox(current, nullptr);
    } else if (display == DisplayValue::FlexDisplayValue ||
               display == DisplayValue::InlineFlexDisplayValue) {
        return new FrameFlexibleBox(current, nullptr);
    } else if (display == DisplayValue::GridDisplayValue ||
               display == DisplayValue::InlineGridDisplayValue) {
        return new FrameGridBox(current, nullptr);
    } else if (display == DisplayValue::TableDisplayValue ||
               display == DisplayValue::InlineTableDisplayValue) {
        return new FrameTableBox(current, nullptr);
    } else if (display == DisplayValue::TableCaptionDisplayValue) {
        return new FrameTableCaptionBox(current, nullptr);
    } else if (display == DisplayValue::TableHeaderGroupDisplayValue ||
               display == DisplayValue::TableRowGroupDisplayValue ||
               display == DisplayValue::TableFooterGroupDisplayValue) {
        return new FrameTableSectionBox(current, nullptr);
    } else if (display == DisplayValue::TableRowDisplayValue) {
        return new FrameTableRowBox(current, nullptr);
    } else if (display == DisplayValue::TableColumnGroupDisplayValue ||
               display == DisplayValue::TableColumnDisplayValue) {
        return new FrameTableColBox(current, nullptr);
    } else if (display == DisplayValue::TableCellDisplayValue) {
        return new FrameTableCellBox(current, nullptr);
    } else if (current->isHTMLButtonElement()) {
        return new FrameButtonBox(current, nullptr);
    } else if (current->isHTMLInputElement() ||
               current->isHTMLTextAreaElement()) {
        return FrameInputBox::buildFrameTree(current, ctx, force);
    } else {
        if (display == DisplayValue::BlockDisplayValue ||
            display == DisplayValue::FlowRootDisplayValue ||
            display == DisplayValue::InlineBlockDisplayValue ||
            display == DisplayValue::ListItemDisplayValue) {
            return new FrameBlockBox(current, nullptr);
        } else if (display == DisplayValue::InlineDisplayValue ||
                   display == DisplayValue::InlineListItemDisplayValue) {
            if (current->isCharacterData() &&
                current->asCharacterData()->isText()) {
                // mark needs painting dirty check
                // because layout repaint tracker don't track damage
                // without length change. hidden text paints nothing, so it
                // may skip the mark (a visibility flip repaints via style
                // damage on the ancestor).
                if (!current->style() ||
                    current->style()->visibility() == VisibleVisibilityValue) {
                    current->webView()->markNeedsPaintingConsiderInRendering();
                }
                return new FrameText(current, current->style());
            } else if (current->isComment()) {
                FrameTreeBuilder::clearTree(current);
                return nullptr;
            } else {
                return new FrameInline(current);
            }
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
    }
}

static Node* createPseudoContentText(Node* parent, String* text)
{
    ComputedStyle* style = new ComputedStyle(parent->style());
    style->setDisplay(DisplayValue::InlineDisplayValue);
    style->loadResources(parent);
    style->arrangeStyleValues(parent->style(), parent);

    Text* node = new Text(parent->document(), text);
    node->setStyle(style);
    node->setParentNode(parent);
    node->clearNeedsStyleRecalc();
    node->clearNeedsFrameTreeBuild();

    return node;
}

void FrameTreeBuilder::buildPseudoContentChild(FrameTreeBuilderContext& context,
                                               Node* parent, ContentData* child)
{
    STARFISH_ASSERT(parent->isBeforePseudoElement() ||
                    parent->isAfterPseudoElement());
    // The pseudo-element owns a frame unless it is itself `display: contents`,
    // in which case its content runs attach to the surrounding context.
    STARFISH_ASSERT(parent->frame() || parent->style()->display() ==
                                           DisplayValue::ContentsDisplayValue);
#ifndef NDEBUG
    FrameBlockBox* forCheckIntegrity = context.currentBlockContainer();
#endif
    if (child->isText()) {
        auto node = createPseudoContentText(parent, child->text()->text());
        FrameText* frame = new FrameText(node, nullptr);
        node->setFrame(frame);
        FrameTreeBuilder::insertChild(context.currentBlockContainer(), frame,
                                      node, context);
    } else if (child->isCounter()) {
        auto node = createPseudoContentText(parent, String::emptyString);
        FrameCounterText* frame = new FrameCounterText(
            node, FrameCounterText::CounterTypePseudoContent);
        node->style()->setContentCounter(child->counter());
        node->setFrame(frame);
        FrameTreeBuilder::insertChild(context.currentBlockContainer(), frame,
                                      node, context);
        context.setSeenNewFrameCounter();
    } else if (child->isQuote()) {
        auto node = createPseudoContentText(parent, String::emptyString);
        FrameQuoteText* frame = new FrameQuoteText(node, child->quote());
        node->style()->setContentQuote(child->quote());
        node->setFrame(frame);
        FrameTreeBuilder::insertChild(context.currentBlockContainer(), frame,
                                      node, context);
        context.setSeenNewFrameQuote();
    }
    STARFISH_ASSERT(forCheckIntegrity == context.currentBlockContainer());
}

void FrameTreeBuilder::buildBoxlessSubtree(Node* current,
                                           FrameTreeBuilderContext& ctx,
                                           bool force)
{
    // `display: contents` (css-display-3 #valdef-display-contents): the
    // element generates no box, and its children and pseudo-elements generate
    // boxes as if they were children of its parent. So they are built into the
    // unchanged context -- same block container, inline/flex/table flow --
    // exactly where this element's own frame would have gone.
    bool rebuild = current->needsFrameTreeBuild() || force;
    if (rebuild) {
        clearTree(current);
        current->clearNeedsFrameTreeBuild();
        force = true;
        createPseudoElement(current, PseudoElementType::PseudoElementBefore,
                            ctx);
    }

    if (current->isBeforePseudoElement() || current->isAfterPseudoElement()) {
        // A boxless ::before/::after still renders its `content`; the text
        // and counter runs go where the pseudo-element's own box would have.
        if (ContentDataGroup* content = current->style()->content()) {
            for (auto iter = content->begin(); iter != content->end(); iter++) {
                buildPseudoContentChild(ctx, current, &(*iter));
            }
        }
    } else if (current->childNeedsFrameTreeBuild() || force) {
        Node* frameCreationTarget = current;
        if (current->isElement()) {
            Optional<ShadowRoot*> shadowRoot =
                current->asElement()->internalShadowRoot();
            if (shadowRoot) {
                frameCreationTarget = shadowRoot.value();
            }
        }

        RenderingSiblingIterator iter(
            frameCreationTarget->firstRenderingChild());
        while (true) {
            Optional<Node*> child = iter.next();
            if (!child) {
                break;
            }
            buildTree(child.value(), ctx, force);
        }
        frameCreationTarget->clearChildNeedsFrameTreeBuild();
        current->clearChildNeedsFrameTreeBuild();
    }

    if (rebuild) {
        createPseudoElement(current, PseudoElementType::PseudoElementAfter,
                            ctx);
    }
}

// css-pseudo-4 #generated-content: ::before and ::after are suppressed when
// the originating element is replaced. A checkbox or radio button with
// appearance: none drops its native widget and is not replaced.
static bool suppressesBeforeAndAfter(Node* current, Frame* frame)
{
    if (frame->isFrameReplaced()) {
        return true;
    }
    if (!frame->isFrameInputBox()) {
        return false;
    }
    if (current->style()->appearance() != NoneAppearanceValue ||
        !current->isHTMLInputElement()) {
        return true;
    }
    String* type = current->asHTMLInputElement()->type();
    return !type->equals("checkbox") && !type->equals("radio");
}

Frame* FrameTreeBuilder::buildTree(Node* current, FrameTreeBuilderContext& ctx,
                                   bool force = false)
{
    bool prevIsInFrameInlineFlow = ctx.isInFrameInlineFlow();
    bool didSplitBlock = false;
    bool needsCreatePseudoElement = false;
    GCVector<FrameInline*> stackedFrameInline;
    Frame* currentFrame;

    if (ctx.isInFrameFlexFlow() || ctx.isInFrameGridFlow()) {
        if (!current->isCharacterData() && current->style()) {
            current->style()->blockify(current, true);
        }
    }

    if (current->style()->display() == DisplayValue::ContentsDisplayValue) {
        buildBoxlessSubtree(current, ctx, force);
        return nullptr;
    }

    if (UNLIKELY(current->isSVGSVGElement())) {
        currentFrame = FrameTreeBuilder::buildSVGFrameTree(
            current->asSVGElement(), nullptr, force);
        if (currentFrame && !currentFrame->parent()) {
            FrameTreeBuilder::insertChild(ctx.currentBlockContainer(),
                                          currentFrame, current, ctx);
        }
    } else {
        if (current->needsFrameTreeBuild() || force) {
            if (current->frame()) {
                clearTree(current);
            }

            needsCreatePseudoElement = true;

            if (current->needsFrameTreeBuild()) {
                force = true;
            }

            currentFrame = createFrame(current, ctx, force);
            if (!currentFrame) {
                // Mark the formatting-context root that lays the parent out,
                // not the parent itself: a parent such as a table row group
                // is laid out by its table and never clears its own flag.
                if (current->parentElement() &&
                    current->parentElement()->frame()) {
                    current->parentElement()
                        ->frame()
                        ->propagateMarkNeedsLayout();
                }
                return nullptr;
            }

            current->setFrame(currentFrame);
            current->clearNeedsFrameTreeBuild();

            if (currentFrame->isNormalFlow()) {
                if ((currentFrame->isBlockLevel() &&
                     (!currentFrame->isFrameTableObjectBox() ||
                      currentFrame->isFrameTableBox())) &&
                    ctx.isInFrameInlineFlow()) {
                    // divide block. when comes Inline.. + Block(normal flow)
                    didSplitBlock = true;
                    currentFrame->markDidSpiltFrameInline();

                    STARFISH_ASSERT(current->renderingBoxParentNode());
                    Frame* parent = current->renderingBoxParentNode()->frame();
                    while (parent) {
                        if (!parent->isAnonymous() &&
                            parent->isFrameBlockBox()) {
                            break;
                        }
                        parent = parent->parent();
                    }

                    // Walk the inline ancestors up to the block being split;
                    // a boxless (display: contents) ancestor on the way has
                    // no frame and no inline item, so it is simply passed
                    // over.
                    Node* nd = current->renderingParentNode();
                    while (nd) {
                        if (nd->frame() && nd->frame()->isFrameBlockBox()) {
                            break;
                        }
                        auto iter = ctx.frameInlineItem().find(nd);
                        if (iter != ctx.frameInlineItem().end()) {
                            FrameInline* in = new FrameInline(nd);
                            if (in->style()->boxDecorationBreak() ==
                                SliceBoxDecorationBreakValue) {
                                if (iter->second->isLeftMBPCleared()) {
                                    in->setLeftMBPCleared(true);
                                }
                                if (iter->second->isRightMBPCleared()) {
                                    in->setRightMBPCleared(true);
                                }

                                if (in->style()->direction() ==
                                    DirectionValue::LtrDirectionValue) {
                                    in->setLeftMBPCleared(true);
                                    iter->second->setRightMBPCleared(true);
                                } else {
                                    iter->second->setLeftMBPCleared(true);
                                    in->setRightMBPCleared(true);
                                }
                            }

                            stackedFrameInline.push_back(in);
                            iter->second = in;
                        }
                        nd = nd->renderingParentNode();
                    }

                    STARFISH_ASSERT(parent);
                    ctx.setCurrentBlockContainer(parent->asFrameBlockBox());
                    ctx.setIsInFrameInlineFlow(false);
                }
            }

            if (!currentFrame->parent()) {
                FrameBlockBox* oldBlockContainer = ctx.currentBlockContainer();
                FrameTreeBuilder::insertChild(oldBlockContainer, currentFrame,
                                              current, ctx);
                STARFISH_ASSERT(oldBlockContainer ==
                                ctx.currentBlockContainer());

                // An in-flow box is laid out by its parent regardless of its
                // own flag, but an out-of-flow one is laid out by its
                // containing block only if it is dirty: a fresh frame with no
                // layout yet must not pass for a clean, skippable subtree.
                if (currentFrame->parent() && currentFrame->isFrameBox() &&
                    !currentFrame->isNormalFlow()) {
                    currentFrame->markNeedsLayout();
                }

                if (currentFrame->isFrameText() &&
                    currentFrame->style()->textTransform() !=
                        NoneTextTransformValue) {
                    currentFrame->asFrameText()->transformText(
                        currentFrame->asFrameText()->text());
                }
            }
        } else {
            currentFrame = current->frame();
            if (currentFrame && currentFrame->isFrameInputBox() &&
                current->childNeedsFrameTreeBuild()) {
                FrameInputBox::buildFrameTree(current, ctx, false);
                current->clearChildNeedsFrameTreeBuild();
            }
        }
    }

    // display is none or current that can't be inserted
    if (!currentFrame || !currentFrame->parent()) {
        return nullptr;
    }

    Frame* parent = currentFrame->parent();
    bool shouldSkipChildren =
        (currentFrame->isFrameReplaced() || currentFrame->isFrameLineBreak() ||
         currentFrame->isFrameInputBox() || currentFrame->isFrameText() ||
         (currentFrame->isFrameTableColBox() &&
          current->style()->display() ==
              DisplayValue::TableColumnDisplayValue) ||
         current->isBeforePseudoElement() || current->isAfterPseudoElement() ||
         currentFrame->isFrameOptionBox() ||
         // content-visibility: hidden skips the contents. The element keeps
         // its own box and has no content, which acts as size containment.
         current->style()->usedContentVisibility() ==
             ContentVisibilityValue::HiddenContentVisibilityValue);

    FrameBlockBox* back = ctx.currentBlockContainer();
    FrameTableObjectBox* lastAnonymousTableObject = nullptr;
    if (parent->isFrameTableObjectBox() && parent->isAnonymous()) {
        lastAnonymousTableObject = parent->asFrameTableObjectBox();
    } else if (!parent->isFrameTableObjectBox() && parent->isFrameBlockBox() &&
               parent->isAnonymous() &&
               parent->parent()->isFrameTableCellBox() &&
               parent->parent()->isAnonymous()) {
        lastAnonymousTableObject = parent->parent()->asFrameTableObjectBox();
    }

    ctx.setLastAnonymousTableObjectParent(nullptr);

    if (currentFrame->isFrameBlockBox()) {
        ctx.setCurrentBlockContainer(currentFrame->asFrameBlockBox());
    }

    if (currentFrame->isFrameInline()) {
        ctx.setIsInFrameInlineFlow(true);
        ctx.frameInlineItem().insert(
            std::make_pair(current, currentFrame->asFrameInline()));
    } else {
        ctx.setIsInFrameInlineFlow(false);
    }

    // Rebuilding a container's children also detaches its generated boxes.
    // ::before and ::after must bracket the rebuilt children in tree order.
    bool rebuildGeneratedContent =
        (needsCreatePseudoElement || (current->childNeedsFrameTreeBuild() &&
                                      !currentFrame->firstChild())) &&
        !suppressesBeforeAndAfter(current, currentFrame);
    if (needsCreatePseudoElement) {
        buildListCounterInsideIfNeeds(ctx, current);
    }
    if (rebuildGeneratedContent) {
        createPseudoElement(current, PseudoElementType::PseudoElementBefore,
                            ctx);
    }

    // This part was added to build svg frame for showing marker of the select
    // element.
    if (currentFrame->isFrameOptionBox()) {
        RenderingSiblingIterator iter(current->firstRenderingChild());
        while (true) {
            Optional<Node*> child = iter.next();
            if (!child) {
                break;
            }
            if (!child->isText()) {
                buildTree(child.value(), ctx, force);
            }
        }
        current->clearChildNeedsFrameTreeBuild();
    }

    if (!shouldSkipChildren && (current->childNeedsFrameTreeBuild() || force)) {
        Node* frameCreationTarget = current;

        if (current->isElement()) {
            Optional<ShadowRoot*> shadowRoot =
                current->asElement()->internalShadowRoot();
            if (shadowRoot) {
                frameCreationTarget = shadowRoot.value();
            }
        }

        if (currentFrame->isFrameDocument() ||
            currentFrame->needToEstablishBlockFormattingContext()) {
            currentFrame->markNeedsLayout();
            if (currentFrame->isFrameTableCellBox() ||
                currentFrame->isFrameTableCaptionBox()) {
                Frame* p = currentFrame->parent();
                while (!p->isFrameTableBox()) {
                    p = p->parent();
                }
                p->markNeedsLayout();
            }
        }

        RenderingSiblingIterator iter(
            frameCreationTarget->firstRenderingChild());
        while (true) {
            Optional<Node*> child = iter.next();
            if (!child) {
                break;
            }
            buildTree(child.value(), ctx, force);
        }
        frameCreationTarget->clearChildNeedsFrameTreeBuild();

    } else if (current->isBeforePseudoElement() ||
               current->isAfterPseudoElement()) {
        ContentDataGroup* content = current->style()->content();
        if (content) {
            auto iter = content->begin();
            while (iter != content->end()) {
                buildPseudoContentChild(ctx, current, &(*iter));
                iter++;
            }
        }
    }

    if (rebuildGeneratedContent) {
        createPseudoElement(current, PseudoElementType::PseudoElementAfter,
                            ctx);
    }

    if (lastAnonymousTableObject) {
        ctx.setLastAnonymousTableObjectParent(lastAnonymousTableObject);
    }

    if (currentFrame->isFrameBlockBox()) {
        ctx.setCurrentBlockContainer(back);
    }

    if (didSplitBlock) {
        FrameInline* prev = nullptr;
        for (size_t i = stackedFrameInline.size(); i > 0; i--) {
            FrameInline* in = stackedFrameInline[i - 1];
            if (i == stackedFrameInline.size()) {
                STARFISH_ASSERT(ctx.currentBlockContainer()->hasBlockFlow());

                FrameBlockBox* blockBox =
                    createAnonymousBlockBox<FrameBlockBox>(
                        ctx.currentBlockContainer(), current,
                        DisplayValue::BlockDisplayValue);

                FrameTreeBuilder::insertChild(ctx.currentBlockContainer(),
                                              blockBox, current, ctx);
                blockBox->appendChild(in);
            } else {
                prev->appendChild(in);
            }
            prev = in;
        }
    }

    ctx.setIsInFrameInlineFlow(prevIsInFrameInlineFlow);

    if (needsCreatePseudoElement) {
        createPseudoElement(current,
                            PseudoElementType::PseudoElementFirstLetter, ctx);
        buildListCounterOutsideIfNeeds(ctx, current);
    }

    return currentFrame;
}

void FrameTreeBuilder::buildFrameTree(Document* document)
{
    STARFISH_ASSERT(document->frame());

    bool seenNewFrameCounter = false;
    bool seenNewFrameQuote = false;
    Node* n = document->rootElement();

    if (n) {
        if (n->style()->display() != DisplayValue::NoneDisplayValue) {
            FrameTreeBuilderContext ctx(document->frame()->asFrameBlockBox());
            buildTree(n, ctx);
            seenNewFrameCounter |= ctx.seenNewFrameCounter();
            seenNewFrameQuote |= ctx.seenNewFrameQuote();
        }
        n->clearNeedsFrameTreeBuild();
        n->clearChildNeedsFrameTreeBuild();
    }

    document->clearNeedsFrameTreeBuild();
    document->clearChildNeedsFrameTreeBuild();

    FrameDocument* frameRoot = document->frame()->asFrameDocument();
    if (frameRoot->popCountingOutdatedFlag() ||
        frameRoot->popQuoteOutdatedFlag() || seenNewFrameCounter ||
        seenNewFrameQuote) {
        CountingContext countingContext;
        QuoteContext quoteContext;
        traverseFrameTreeToFillText(document->frame(), countingContext,
                                    quoteContext);
    }
}

void CountingContext::resetPseudoCounter(Node* container,
                                         AtomicString& counterName,
                                         int32_t resetValue)
{
    if (!m_pseudoCounters.size() ||
        m_pseudoCounters.back().first != container) {
        m_pseudoCounters.emplace_back(container,
                                      std::unordered_set<AtomicString>());
    }
    std::unordered_set<AtomicString>& currentSet =
        m_pseudoCounters.back().second;
    if (currentSet.find(counterName) != currentSet.end()) {
        STARFISH_ASSERT(m_pseudoCounterIndice[counterName].size());
        m_pseudoCounterIndice[counterName].back() = resetValue;
    } else {
        currentSet.insert(counterName);
        m_pseudoCounterIndice[counterName].push_back(resetValue);
    }
}

// The net list-item increment an element declares itself through
// counter-increment, replacing the implicit one of a list item.
// https://drafts.csswg.org/css-lists-3/#declaring-a-list-item
static bool explicitListItemIncrement(Node* node, int32_t& net)
{
    if (!node->style() || !node->style()->counterIncrement()) {
        return false;
    }
    bool found = false;
    net = 0;
    for (const auto& increment : *node->style()->counterIncrement()) {
        if (increment.first.string()->equals("list-item")) {
            found = true;
            net += increment.second;
        }
    }
    return found;
}

int32_t CountingContext::getAndUpdateListCounterIndex(Frame* frame)
{
    if (!m_listCounterIndice.size()) {
        return 0;
    }

    // A list item can be any element with display: list-item, not just li.
    // Use the marker's originating element, not an enclosing li whose
    // value attribute belongs to a different list item.
    // https://drafts.csswg.org/css-lists-3/#declaring-a-list-item
    Node* node = frame->node();
    while (node) {
        if (node->isElement() &&
            node->style()->display() == DisplayValue::ListItemDisplayValue) {
            break;
        }
        node = node->parentNode();
    }

    STARFISH_ASSERT(m_listCounterIndice.size() == m_listCounterReverses.size());
    STARFISH_ASSERT(node && node->style()->display() ==
                                DisplayValue::ListItemDisplayValue);

    // The stored index is the value the next item takes under the implicit
    // list-item increment of one. An explicit counter-increment on list-item
    // replaces that increment (css-lists-3 "declaring a list item"), so it
    // shifts this item's value by the difference; the summary UA rule uses
    // list-item 0 to keep the marker out of the count. The li value
    // attribute sets the counter after any increment, so it wins outright.
    // https://html.spec.whatwg.org/multipage/rendering.html#the-details-and-summary-elements
    int32_t step = m_listCounterReverses.back() ? -1 : 1;
    int32_t value = m_listCounterIndice.back();
    int32_t net;
    if (node->isHTMLLIElement() && node->asHTMLLIElement()->hasValue()) {
        value = node->asHTMLLIElement()->value();
    } else if (explicitListItemIncrement(node, net)) {
        value += net - step;
    }
    m_listCounterIndice.back() = value + step;
    return value;
}

void CountingContext::setCounterIfNeeds(Frame* from)
{
    Node* node = from->node();
    if (!node) {
        return;
    }
    // List counter (list-style-type, list-style-position, list-style-image)
    if (node->isHTMLListContainer()) {
        auto list = node->asHTMLListContainer();
        int32_t start = list->startNumber();
        if (list->reversed() &&
            !node->asElement()->getAttribute(
                node->starfish()->staticStrings()->m_start)) {
            // css-lists-3 reversed(): without an explicit value the counter
            // starts where the last item ends at the magnitude of its own
            // increment. startNumber() assumes the implicit -1 per item, so
            // take out what explicit list-item increments add to that, for
            // every item and once more for the last one.
            int32_t last = 0;
            for (Node* n = node->firstChild(); n;) {
                if (n->isHTMLListContainer()) {
                    n = Traverse::nextSkippingChildren(n, node);
                    continue;
                }
                if (n->isHTMLLIElement()) {
                    int32_t net;
                    last = explicitListItemIncrement(n, net) ? net + 1 : 0;
                    start -= last;
                }
                n = Traverse::next(n, node);
            }
            start -= last;
        }
        m_listCounterIndice.push_back(start);
        if (list->reversed()) {
            m_listCounterReverses.push_back(true);
        } else {
            m_listCounterReverses.push_back(false);
        }
    }
    // Pseudo counter (counter-reset, counter-increment)
    if (node->style()->counterReset()) {
        CounterBaseList* counterData = node->style()->counterReset();
        size_t dataSize = counterData->size();
        Node* parent = node->parentNode();
        for (size_t i = 0; i < dataSize; i++) {
            auto& item = (*counterData)[i];
            resetPseudoCounter(parent, item.first, item.second);
        }
    }
    if (node->style()->counterIncrement()) {
        CounterBaseList* counterData = node->style()->counterIncrement();
        size_t dataSize = counterData->size();
        Node* parent = node->parentNode();
        for (size_t i = 0; i < dataSize; i++) {
            auto& item = (*counterData)[i];
            AtomicString& counterName = item.first;
            int32_t incrementValue = item.second;
            auto matchResult = m_pseudoCounterIndice.find(counterName);
            if (matchResult != m_pseudoCounterIndice.end()) {
                matchResult->second.back() += incrementValue;
            } else {
                // If 'counter-increment' or 'content' on an element or
                // pseudo-element refers to a counter that is not in the scope
                // of any 'counter-reset', implementations should behave as
                // though a 'counter-reset' had reset the counter to 0 on that
                // element or pseudo-element.
                resetPseudoCounter(parent, counterName, incrementValue);
            }
        }
    }
}

void CountingContext::unsetCounterIfNeeds(Frame* from)
{
    Node* node = from->node();
    if (!node) {
        return;
    }
    // List counter (list-style-type, list-style-position, list-style-image)
    if (node->isHTMLListContainer()) {
        m_listCounterIndice.pop_back();
        m_listCounterReverses.pop_back();
    }
    // Pseudo counter (counter-reset, counter-increment)
    if (m_pseudoCounters.size() && m_pseudoCounters.back().first == node) {
        std::unordered_set<AtomicString>& currentSet =
            m_pseudoCounters.back().second;
        auto iter = currentSet.begin();
        while (iter != currentSet.end()) {
            const AtomicString& counterName = *iter;
            std::vector<int32_t>& counter = m_pseudoCounterIndice[counterName];
            STARFISH_ASSERT(counter.size());
            counter.pop_back();
            if (!counter.size()) {
                m_pseudoCounterIndice.erase(counterName);
            }
            iter++;
        }
        m_pseudoCounters.pop_back();
    }
}

bool isNeedsTabBeforeNode(Node* node)
{
    Frame* f = node->frame();
    if (f && (!f->isFrameTableCellBox() ||
              f->asFrameTableCellBox()->absoluteColumnIndex() <= 0))
        return false;
    return true;
}

bool isNeedsNewlinesBeforeNode(Node* node)
{
    if (node->isHTMLParagraphElement() || node->isHTMLDivElement() ||
        node->isHTMLOListElement() || node->isHTMLLIElement() ||
        node->isHTMLUListElement() || node->isHTMLBRElement()) {
        return true;
    }

    Frame* f = node->frame();
    if (node->isHTMLOptionElement() || node->isHTMLOptGroupElement())
        return false;

    if (!f || f->isFrameTableCellBox())
        return false;

    return !f->isFrameInline() && !node->isHTMLBodyElement() &&
           f->isFrameBlockBox() && f->asFrameBlockBox()->hasBlockFlow();
}

String* dumpText(Node* node, bool* lastTextNode)
{
    String* result = String::emptyString;
    if (isNeedsTabBeforeNode(node) && *lastTextNode) {
        result = result->concat('\t');
    } else if (isNeedsNewlinesBeforeNode(node) && *lastTextNode) {
        result = result->concat('\n');
    }

    if (node->isText() &&
        node->parentNode()->style()->visibility() ==
            VisibilityValue::VisibleVisibilityValue &&
        node->parentNode()->parentNode()->style()->display() !=
            DisplayValue::NoneDisplayValue) {
        result = result->concat(
            node->asText()->wholeText()->stripAndCollapseASCIIwhitespace());
        *lastTextNode = true;
    }

    RenderingSiblingIterator iter(node->firstRenderingChild());
    while (true) {
        Optional<Node*> child = iter.next();
        if (!child) {
            break;
        }
        result = result->concat(dumpText(child.value(), lastTextNode));
    }
    return result;
}

void CountingContext::updateFrameCounterText(FrameCounterText* frame)
{
    STARFISH_ASSERT(frame->node());
    if (frame->isPseudoContentType()) {
        const AtomicString& counterName = frame->counterId();
        auto matchResult = m_pseudoCounterIndice.find(counterName);
        if (matchResult == m_pseudoCounterIndice.end()) {
            frame->updateCounterText(0);
        } else {
            frame->updateCounterText(matchResult->second);
        }
        return;
    }

    STARFISH_ASSERT(frame->isListType());
    frame->updateCounterText(getAndUpdateListCounterIndex(frame));

    if (frame->isListInsideType()) {
        return;
    }
    // Set proper text indent when position outside
    STARFISH_ASSERT(frame->isListOutsideType());
    STARFISH_ASSERT(frame->style()->listStylePosition() ==
                    ListStylePositionValue::ListStylePositionOutside);
    STARFISH_ASSERT(frame->parent());
    STARFISH_ASSERT(frame->parent()->node());
    STARFISH_ASSERT(frame->parent()->node()->isPseudoElement());
    LayoutUnit indent = frame->style()->font()->measureText(frame->text());
    frame->parent()->style()->setTextIndent(
        Length(Length::Fixed, -indent.toFloat()));
}

void QuoteContext::updateFrameQuoteText(FrameQuoteText* frame)
{
    STARFISH_ASSERT(frame->node());
    // TODO: Custom quotation marks
    // TODO: Different quotation marks in each language
    switch (frame->quote()) {
    case OpenQuoteValue:
        if (m_quoteLevel == 0) {
            frame->setText(String::createUTF32String(0x201C));
        } else {
            frame->setText(String::createUTF32String(0x2018));
        }
        incrementQuoteLevel();
        break;
    case CloseQuoteValue:
        if (m_quoteLevel == 0) {
            frame->setText(String::emptyString);
        } else if (m_quoteLevel == 1) {
            frame->setText(String::createUTF32String(0x201D));
        } else {
            frame->setText(String::createUTF32String(0x2019));
        }
        decrementQuoteLevel();
        break;
    case NoOpenQuoteValue:
        incrementQuoteLevel();
        frame->setText(String::emptyString);
        break;
    case NoCloseQuoteValue:
        decrementQuoteLevel();
        frame->setText(String::emptyString);
        break;
    default:
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }
}

void FrameTreeBuilder::traverseFrameTreeToFillText(
    Frame* root, CountingContext& countingContext, QuoteContext& quoteContext)
{
    STARFISH_ASSERT(root);
    if (root->isFrameText()) {
        if (root->isFrameCounterText()) {
            countingContext.updateFrameCounterText(root->asFrameCounterText());
        } else if (root->isFrameQuoteText()) {
            quoteContext.updateFrameQuoteText(root->asFrameQuoteText());
        }
        return;
    }

    countingContext.setCounterIfNeeds(root);
    Frame* child = root->firstChild();
    while (child) {
        traverseFrameTreeToFillText(child, countingContext, quoteContext);
        child = child->next();
    }
    countingContext.unsetCounterIfNeeds(root);
}

#ifdef STARFISH_ENABLE_TEST
void dump(Frame* frm, unsigned depth)
{
    for (unsigned i = 0; i < depth; i++) {
        printf("  ");
    }

    printf("\033[0;33m[%u]\033[0m", depth);
    frm->dump(depth);
    printf("\n");

    Frame* f = frm->firstChild();
    while (f) {
        dump(f, depth + 1);
        f = f->next();
    }
}

void FrameTreeBuilder::dumpFrameTree(Document* document, unsigned depth)
{
    dump(document->frame(), depth);
}

String* FrameTreeBuilder::dumpFrameTreeAsText(Document* document,
                                              unsigned depth)
{
    bool lastTextNode = false;
    return dumpText(document, &lastTextNode);
}

#endif
} // namespace Starfish
