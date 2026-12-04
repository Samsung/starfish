/*
 * Copyright (c) 2017-present Samsung Electronics Co., Ltd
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
#include "core/style/Style.h"
#include "core/style/ComputedStyle.h"
#include "core/dom/Node.h"
#include "FrameOptionBox.h"
#include "core/dom/HTMLOptionElement.h"
#include "core/dom/HTMLSelectElement.h"
#include "core/dom/PseudoElement.h"
#include "core/dom/Text.h"
#include "core/layout/FrameBlockBox.h"
#include "core/layout/FrameSelectBox.h"
#include "core/layout/Frame.h"
#include "core/layout/FrameText.h"
#include "core/layout/FrameTreeBuilder.h"
namespace Starfish {

static ComputedStyle* createTextStyleFrom(Node* node)
{
    ComputedStyle* childStyle = new ComputedStyle(node->style());
    childStyle->loadResources(node);
    childStyle->arrangeStyleValues(node->style(), node);
    childStyle->setDisplay(DisplayValue::InlineDisplayValue);
    return childStyle;
}

void* FrameOptionBox::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(FrameOptionBox));
    bool& typeInited = GCDescriptorCache<FrameOptionBox>::inited;
    GC_descr& descr = GCDescriptorCache<FrameOptionBox>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(FrameOptionBox)] = { 0 };
        FrameOptionBox::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(FrameOptionBox));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

FrameOptionBox::FrameOptionBox(Node* node, ComputedStyle* style)
    : FrameBlockBox(node, style)
{
}

FrameOptionBox* FrameOptionBox::buildFrameTree(Node* currentNode,
                                               FrameTreeBuilderContext& ctx,
                                               bool force)
{
    FrameOptionBox* currentFrame = nullptr;
    FrameBlockBox* parent = ctx.currentBlockContainer();
    if (currentNode->needsFrameTreeBuild() || force) {
        currentFrame = new FrameOptionBox(currentNode, nullptr);
        force = true;
    } else {
        currentFrame = currentNode->frame()->asFrameOptionBox();
    }

    if (currentNode->childNeedsFrameTreeBuild() || force) {
        ctx.setCurrentBlockContainer(currentFrame);
        String* textValue = currentNode->asHTMLOptionElement()->displayLabel();
        if (!textValue->isEmpty()) {
            // Generate pseudo element
            PseudoElement* textElement =
                new PseudoElement(currentNode->document(), nullptr,
                                  PseudoElementType::PseudoElementFormOnly);
            textElement->setParentNode(currentNode);

            // Set style
            ComputedStyle* pseudoStyle = createTextStyleFrom(currentNode);
            pseudoStyle->setWhiteSpace(WhiteSpaceValue::PreWhiteSpaceValue);
            textElement->setStyle(pseudoStyle);

            // Generate text node
            Text* textNode = new Text(currentNode->document(), textValue);
            textNode->setParentNode(textElement);
            ComputedStyle* textStyle = createTextStyleFrom(textElement);
            textNode->setStyle(textStyle);

            FrameText* frameText = new FrameText(textNode, textStyle);
            textNode->setFrame(frameText);
            currentFrame->appendChild(frameText);
        }
        ctx.setCurrentBlockContainer(parent);
    }

    STARFISH_ASSERT(currentFrame);
    return currentFrame;
}

void FrameOptionBox::layout(LayoutContext& ctx,
                            Frame::LayoutWantToResolve resolveWhat)
{
#if !defined(NDEBUG)
    const bool recordSuppression = !ctx.inComputingBasisSize();
    if (recordSuppression) {
        m_layoutSuppressed = true;
    }
#endif

    auto* option = node()->asHTMLOptionElement();
    auto select = option->selectElement();
    if (select && select->frame() && select->frame()->isFrameSelectBox()) {
        auto* box = select->frame()->asFrameSelectBox();
        const auto displaySize = select->displaySize();
        const bool drawsOption =
            (displaySize == 1 && option->selectedness() &&
             box->m_drawOptionsCount == 0) ||
            (displaySize > 1 && box->m_drawOptionsCount < displaySize);
        if (!drawsOption) {
            // Rebuilt descendants can invalidate line boxes from when the
            // option was drawn.
            clearLineBoxes(ctx);
            return;
        }
        if (resolveWhat & ResolveHeight) {
            box->m_drawOptionsCount++;
        }
    }

#if !defined(NDEBUG)
    if (recordSuppression) {
        m_layoutSuppressed = false;
    }
#endif
    FrameBlockBox::layout(ctx, resolveWhat);
}
} // namespace Starfish
