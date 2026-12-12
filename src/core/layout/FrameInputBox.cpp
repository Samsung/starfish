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
#include "Starfish.h"
#include "core/style/Style.h"
#include "core/style/ComputedStyle.h"
#include "core/dom/Node.h"
#include "FrameInputBox.h"
#include "core/dom/Document.h"
#include "core/dom/HTMLHtmlElement.h"
#include "core/dom/HTMLInputElement.h"
#include "core/dom/HTMLTextEditable.h"
#include "core/dom/Text.h"
#include "core/dom/PseudoElement.h"
#include "core/page/WebView.h"
#include "core/page/Window.h"
#include "core/layout/Frame.h"
#include "core/layout/FrameText.h"
#include "core/layout/FrameRangeBox.h"
#include "core/layout/FrameTreeBuilder.h"
#include "core/modules/canvas/Canvas.h"

namespace Starfish {

static ComputedStyle* createStyle(Node* from)
{
    ComputedStyle* childStyle = new ComputedStyle(from->style());
    childStyle->loadResources(from);
    childStyle->arrangeStyleValues(from->style(), from);
    childStyle->setDisplay(DisplayValue::InlineDisplayValue);
    return childStyle;
}

static FrameText* createFrameText(HTMLTextEditable* from)
{
    // Generate pseudo element
    PseudoElement* textElement = new PseudoElement(
        from->document(), nullptr, PseudoElementType::PseudoElementFormOnly);
    textElement->setParentNode(from);

    // Set style
    ComputedStyle* pseudoStyle = createStyle(from);
    pseudoStyle->setWhiteSpace(WhiteSpaceValue::PreWhiteSpaceValue);
    textElement->setStyle(pseudoStyle);

    // Edit text value to show
    String* textValue = from->visibleValue();
    if (textValue->length() == 0) {
        if (from->isHTMLTextAreaElement() ||
            (from->isEditableType() && from->placeholder()->length() != 0)) {
            textValue = from->placeholder();
        } else {
            // To prevent height shrink
            textValue = String::createUTF32String(0x202F);
        }
    }

    // Generate text node
    Text* textNode = new Text(from->document(), textValue);
    textNode->setParentNode(textElement);
    ComputedStyle* textStyle = createStyle(textElement);
    // TODO set styles for input elements
    textNode->setStyle(textStyle);

    FrameText* frameText = new FrameText(textNode, textStyle);
    textNode->setFrame(frameText);
    return frameText;
}

void* FrameInputBox::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(FrameInputBox));
    bool& typeInited = GCDescriptorCache<FrameInputBox>::inited;
    GC_descr& descr = GCDescriptorCache<FrameInputBox>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(FrameInputBox)] = { 0 };
        FrameInputBox::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(FrameInputBox));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

FrameInputBox::FrameInputBox(Node* node, ComputedStyle* style)
    : FrameBlockBox(node, style)
{
}

FrameInputBox* FrameInputBox::buildFrameTree(Node* current,
                                             FrameTreeBuilderContext& ctx,
                                             bool force)
{
    if (current->isHTMLInputElement() &&
        current->asHTMLInputElement()->type()->equals("hidden")) {
        return nullptr;
    }

    FrameInputBox* currentFrame = nullptr;
    FrameBlockBox* parent = ctx.currentBlockContainer();
    if (current->needsFrameTreeBuild() || force) {
        if (current->isHTMLInputElement() &&
            current->asHTMLInputElement()->type()->equals("range")) {
            currentFrame = new FrameRangeBox(current, nullptr);
        } else {
            currentFrame = new FrameInputBox(current, nullptr);
        }
        force = true;
    } else {
        currentFrame = current->frame()->asFrameInputBox();
    }

    if (current->childNeedsFrameTreeBuild() || force) {
        ctx.setCurrentBlockContainer(currentFrame);

        STARFISH_ASSERT(current->isHTMLTextEditable());

        HTMLTextEditable* textEditable = current->asHTMLTextEditable();
        if (textEditable->shouldCreateFrameText()) {
            FrameText* child = currentFrame->firstFrameTextChild();
            if (child) {
                child->setText(textEditable->value());
            } else {
                currentFrame->appendChild(createFrameText(textEditable));
            }
            currentFrame->markNeedsLayout();
        }

        ctx.setCurrentBlockContainer(parent);
    }

    STARFISH_ASSERT(currentFrame);
    return currentFrame;
}

FrameText* FrameInputBox::firstFrameTextChild()
{
    // InputBox should have at most one FrameText box that is internally
    // used to display an inputBox's value. A block-level ::before or ::after
    // (an appearance: none checkbox keeps them) wraps it in an anonymous
    // block.
    for (Frame* c = firstChild(); c; c = c->next()) {
        if (c->isFrameText()) {
            return c->asFrameText();
        }
        if (c->isAnonymous() && c->isFrameBlockBox()) {
            for (Frame* t = c->firstChild(); t; t = t->next()) {
                if (t->isFrameText()) {
                    return t->asFrameText();
                }
            }
        }
    }

    return nullptr;
}

ComputedStyle* FrameInputBox::createInputElementStyleFrom(Node* parent)
{
    ComputedStyle* childStyle = new ComputedStyle(parent->style());
    childStyle->loadResources(parent);
    childStyle->arrangeStyleValues(parent->style(), parent);
    childStyle->setDisplay(DisplayValue::InlineDisplayValue);
    return childStyle;
}

void FrameInputBox::layout(LayoutContext& ctx,
                           Frame::LayoutWantToResolve resolveWhat)
{
    HTMLTextEditable* textEditable = node()->asHTMLTextEditable();
    if (textEditable->isHTMLInputElement() &&
        (textEditable->asHTMLInputElement()->type()->equals("checkbox"))) {
        Length fontSize;
        bool parentHasFixedHeight = ctx.parentHasFixedHeight(this);
        if (style()->width().isAuto() || style()->height().isAuto() ||
            !style()->height().isDefinite(parentHasFixedHeight)) {
            fontSize =
                Length(Length::Fixed, document()->webView()->defaultFontSize());
        } else {
            LayoutUnit parentContentHeight;
            if (parentHasFixedHeight) {
                parentContentHeight = ctx.parentFixedHeight(this);
            }

            LayoutUnit width = style()->width().specifiedValue(
                ctx.parentContentWidth(this), this);
            LayoutUnit height =
                style()->height().specifiedValue(parentContentHeight, this);
            fontSize = Length(Length::Fixed, std::min(width, height));
        }

        // Aligning type="checkbox" to baseline if no valign is given
        String* verticalAlign =
            textEditable->asHTMLInputElement()->getAttributeOrEmpty(
                ctx.starfish()->staticStrings()->m_valign);
        if (verticalAlign->equals(String::emptyString)) {
            style()->setVerticalAlign(VerticalAlignValue::BaselineVAlignValue);
        }

        style()->setFontSize(fontSize);
        style()->loadFont(textEditable);
        // TODO: propagate fontsize
    }

    FrameBlockBox::layout(ctx, resolveWhat);

    // Align text to center vertically if necessary
    if (textEditable->shouldCreateFrameText() &&
        textEditable->ignoreLineBreaks()) {
        layoutLineBoxesVerticallyCenter();
    }

    // Update caret location
    LayoutUnit x, y;
    LayoutUnit fontHeight =
        textEditable->style()->font()->metrics().m_fontHeight;
    bool isLTR = style()->direction() == DirectionValue::LtrDirectionValue;
    size_t cPos = textEditable->currentCaretPosition();
    LayoutUnit defaultVerticalVias = (contentHeight() - fontHeight) / 2;

    if (!cPos) {
        y = paddingTop() + borderTop() + defaultVerticalVias;
        if (isLTR) {
            x = paddingLeft() + borderLeft();
        } else {
            x = paddingRight() + borderRight();
        }
    } else {
        bool found = false;
        size_t lastEndIndex = 0;
        LayoutUnit lastY = 0;

        // Find textBox put caret inside
        iterateChildFrameBox([&](FrameBox* box) {
            if (!box->isInlineTextBox()) {
                return;
            }
            StringView stringView = box->asInlineTextBox()->text();
            auto absPoint = box->absolutePoint(this);
            lastEndIndex = stringView.end();
            lastY = absPoint.y();
            if (!found && stringView.start() < cPos &&
                stringView.end() >= cPos) {
                found = true;
                x = absPoint.x();
                y = absPoint.y();
                StringView newStringView(stringView);
                newStringView.setEnd(cPos);
                LayoutUnit offset = style()->font()->measureText(newStringView);
                if (isLTR) {
                    x += offset;
                } else {
                    STARFISH_ASSERT(box->width() - offset >= 0);
                    x += (box->width() - offset);
                }
            }
        });
        if (!found && !textEditable->ignoreLineBreaks()) {
            // Last Linebox were removed while processing layout
            STARFISH_ASSERT(lastEndIndex < cPos);
            x = paddingLeft() + borderLeft();
            y = lastY;
            auto str = textEditable->visibleValue();
            if (String::isNewline(str->charAt(str->length() - 1))) {
                y += fontHeight;
            }
        }
    }
    textEditable->currentCaretLayoutLocation().setX(x);
    textEditable->currentCaretLayoutLocation().setY(y);

    LayoutUnit caretThickness = textEditable->caretThickness();
    if (x + caretThickness > contentWidth()) {
        textEditable->ensureRareElementMembers()->m_scrollLeft =
            x + caretThickness - contentWidth();
    }

    // Move scroll top if necessary
    if (!textEditable->ignoreLineBreaks()) {
        LayoutUnit comparingHeight =
            contentHeight() + paddingTop() + borderTop();
        if (y + fontHeight > comparingHeight) {
            textEditable->ensureRareElementMembers()->m_scrollTop =
                y + fontHeight - comparingHeight;
        }
    }
}

void FrameInputBox::paintCaret(Canvas* canvas)
{
    STARFISH_ASSERT(node()->isHTMLTextEditable());
    HTMLTextEditable* textEditable = node()->asHTMLTextEditable();
    if (!textEditable->shouldDrawCaret()) {
        return;
    }

    LayoutUnit caretThickness = textEditable->caretThickness();
    LayoutUnit x, y;
    x = textEditable->currentCaretLayoutLocation().x();
    y = textEditable->currentCaretLayoutLocation().y();
    canvas->save();
    canvas->setFillColor(node()->style()->caretColor());
    canvas->drawRect(LayoutRect(x, y, caretThickness,
                                style()->font()->metrics().m_fontHeight));
    canvas->restore();
}

// appearance: none suppresses the native widget painting of checkbox/radio
// inputs (see the comment in paintBackgroundAndBorders), but it must not
// suppress the content of the other input types: their value text,
// placeholder and caret are content, not native decoration, and browsers
// keep painting them with appearance: none (a common CSS-reset pattern).
static bool paintsNativeWidgetAppearance(Node* node)
{
    if (!node->isHTMLInputElement()) {
        return false;
    }
    String* type = node->asHTMLInputElement()->type();
    return type->equals("checkbox") || type->equals("radio");
}

void FrameInputBox::paintBackgroundAndBorders(Canvas* canvas)
{
    // https://www.w3.org/TR/css-ui-4/#appearance-switching
    // appearance is a vendor- and implementation-specific property
    // that only Webkit based browsers support.
    // Chrome does not draw a checkbox when appearance: none
    // (Chrome draws a checkbox when appearance: checkbox, where the
    // value checkbox is webkit-specific, and not in W3C spec)
    if (style()->appearance() == NoneAppearanceValue &&
        paintsNativeWidgetAppearance(node())) {
        return;
    }

    FrameBox::paintBackgroundAndBorders(canvas);
}

void FrameInputBox::paintInlineContentBlock(Canvas* canvas,
                                            PaintPassMemos* memos)
{
    if (style()->appearance() == NoneAppearanceValue &&
        paintsNativeWidgetAppearance(node())) {
        return;
    }

    FrameBlockBox::paintInlineContentBlock(canvas, memos);
    paintCaret(canvas);
}

void FrameInputBox::paintContent(PaintingContext& ctx)
{
    if (style()->appearance() == NoneAppearanceValue &&
        paintsNativeWidgetAppearance(node())) {
        return;
    }

    if (canSkipPaintingStage(ctx)) {
        return;
    }

    FrameBlockBox::paintContent(ctx);

    if (ctx.m_paintingStage == PaintingStage::PaintingNormalFlowInline) {
        paintCaret(ctx.m_canvas);
    }
}
} // namespace Starfish
