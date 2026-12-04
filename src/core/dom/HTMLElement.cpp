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

#include "core/dom/HTMLElement.h"
#include "core/dom/MutationObservationScope.h"
#include "core/dom/HTMLDetailsElement.h"
#include "core/dom/KeyboardEvent.h"

#include "Starfish.h"
#include "core/dom/Event.h"
#include "core/dom/Text.h"
#include "core/dom/Document.h"
#include "core/dom/DOMException.h"
#include "core/dom/HTMLBRElement.h"
#include "core/dom/DocumentFragment.h"
#include "core/dom/parser/HTMLParserIdioms.h"
#include "core/dom/RenderedText.h"
#include "core/layout/FrameBox.h"
#include "core/layout/FrameBlockBox.h"
#include "core/page/BrowsingContext.h"
#include "core/page/Window.h"
#include "core/page/WebView.h"

namespace Starfish {

static const char kHiddenUntilFound[] = "until-found";

static bool isEditinghost(Node* node)
{
    // https://w3c.github.io/editing/execCommand.html#editing-host
    if ((node && node->isHTMLElement() &&
         node->asHTMLElement()->contentEditable()->equals("true")) ||
        node->document()->inDesignMode()) {
        return true;
    }
    return false;
}

static bool isEditable(Node* node)
{
    // https://w3c.github.io/editing/execCommand.html#editable
    if (!node) {
        return false;
    }
    if (isEditinghost(node)) {
        return false;
    }
    if (node->isHTMLElement() &&
        node->asHTMLElement()->contentEditable()->equals("false")) {
        return false;
    }
    if (!node->parentNode()) {
        return false;
    }
    if (!isEditinghost(node->parentNode()) && !isEditable(node->parentNode())) {
        return false;
    }
    if (node->isHTMLElement()) {
        return true;
    }

    // TODO :: return true if the node is SVG Element

    if (node->isElement() && node->asElement()->tagName()->equals("math")) {
        return true;
    }

    return !node->isElement() && node->parentNode()->isHTMLElement();
}

HTMLElement::HTMLElement(Document* document, const QualifiedName& qname)
    : Element(document, qname)
{
    STARFISH_ASSERT(namespaceURI().hasValue());
    STARFISH_ASSERT(name().hasSameNamespaceURI(HTML_NAMESPACE));
}

void* HTMLElement::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(HTMLElement));
    bool& typeInited = GCDescriptorCache<HTMLElement>::inited;
    GC_descr& descr = GCDescriptorCache<HTMLElement>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(HTMLElement)] = { 0 };
        HTMLElement::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(HTMLElement));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

void HTMLElement::didAttributeChanged(QualifiedName name, Optional<String*> old,
                                      String* value, bool attributeCreated,
                                      bool attributeRemoved)
{
    Element::didAttributeChanged(name, old, value, attributeCreated,
                                 attributeRemoved);
    StaticStrings* ss = starfish()->staticStrings();
    if (name == ss->m_onclick) {
        setAttributeEventListener(ss->m_click, value, this);
    } else if (name == ss->m_onchange) {
        setAttributeEventListener(ss->m_change, value, this);
    } else if (name == ss->m_onmouseout) {
        setAttributeEventListener(ss->m_mouseout, value, this);
    } else if (name == ss->m_onmouseover) {
        setAttributeEventListener(ss->m_mouseover, value, this);
    } else if (name == ss->m_onmouseup) {
        setAttributeEventListener(ss->m_mouseup, value, this);
    } else if (name == ss->m_onmousedown) {
        setAttributeEventListener(ss->m_mousedown, value, this);
    } else if (name == ss->m_onmousemove) {
        setAttributeEventListener(ss->m_mousemove, value, this);
    } else if (name == ss->m_onmouseenter) {
        setAttributeEventListener(ss->m_mouseenter, value, this);
    } else if (name == ss->m_onmouseleave) {
        setAttributeEventListener(ss->m_mouseleave, value, this);
#ifdef STARFISH_ENABLE_LEGACY_TOUCH_EVENT_APIS
    } else if (name == ss->m_ontouchstart) {
        setAttributeEventListener(ss->m_touchstart, value, this);
    } else if (name == ss->m_ontouchend) {
        setAttributeEventListener(ss->m_touchend, value, this);
    } else if (name == ss->m_ontouchmove) {
        setAttributeEventListener(ss->m_touchmove, value, this);
    } else if (name == ss->m_ontouchcancel) {
        setAttributeEventListener(ss->m_touchcancel, value, this);
#endif
    } else if (name == ss->m_onpointerdown) {
        setAttributeEventListener(ss->m_pointerdown, value, this);
    } else if (name == ss->m_onpointerup) {
        setAttributeEventListener(ss->m_pointerup, value, this);
    } else if (name == ss->m_onpointermove) {
        setAttributeEventListener(ss->m_pointermove, value, this);
    } else if (name == ss->m_onload) {
        setAttributeEventListener(ss->m_load, value, this);
    } else if (name == ss->m_onerror) {
        setAttributeEventListener(ss->m_error, value, this);
    } else if (name == ss->m_dir) {
        if (attributeCreated) {
            m_hasDirAttribute = true;
        } else if (attributeRemoved) {
            m_hasDirAttribute = false;
        }
        String* orgValue = value;
        value = value->toASCIILower();
        if (value->equals("")) {
            return;
        } else if (value->equals("ltr") || value->equals("rtl")) {
            if (!orgValue->equals(value)) {
                setAttribute(ss->m_dir, value);
            }
        } else {
            setAttribute(ss->m_dir, String::emptyString);
        }
        setNeedsStyleRecalc();
    } else if (name == ss->m_onfocus) {
        setAttributeEventListener(ss->m_focus, value, this);
    } else if (name == ss->m_onblur) {
        setAttributeEventListener(ss->m_blur, value, this);
    } else if (name == ss->m_onfocusin) {
        setAttributeEventListener(ss->m_focusin, value, this);
    } else if (name == ss->m_onfocusout) {
        setAttributeEventListener(ss->m_focusout, value, this);
    } else if (name == ss->m_onwheel) {
        setAttributeEventListener(ss->m_wheel, value, this);
    } else if (name == ss->m_onscroll) {
        setAttributeEventListener(ss->m_scroll, value, this);
    } else if (name == ss->m_onkeydown) {
        setAttributeEventListener(ss->m_keydown, value, this);
    } else if (name == ss->m_onkeypress) {
        setAttributeEventListener(ss->m_keypress, value, this);
    } else if (name == ss->m_onresize) {
        setAttributeEventListener(ss->m_resize, value, this);
    } else if (name == ss->m_ontoggle) {
        setAttributeEventListener(ss->m_toggle, value, this);
    } else if (name == ss->m_onsubmit) {
        setAttributeEventListener(ss->m_submit, value, this);
    } else if (name == ss->m_oninput) {
        setAttributeEventListener(ss->m_input, value, this);
    } else if (name == ss->m_oninvalid) {
        setAttributeEventListener(ss->m_invalid, value, this);
    } else if (name == ss->m_hidden) {
        if (attributeCreated) {
            m_hasHiddenAttribute = true;
        } else if (attributeRemoved) {
            m_hasHiddenAttribute = false;
        }
        setNeedsStyleRecalc(StyleChangeReason::AttributeChange);
    } else if (name == ss->m_open) {
        setNeedsStyleRecalc(StyleChangeReason::AttributeChange);
    }
}

void HTMLElement::styleForPresentationAttribute(
    CSSStyleValuePairVectorHolder& cssValues, MatchedStyleRules<>& matchedRules,
    Optional<const MutablePropertyValueList*> cssCustomValues)
{
    if (m_hasDirAttribute) {
        CSSStyleValuePair pair;
        String* str = getAttributeOrEmpty(starfish()->staticStrings()->m_dir);
        str = str->toASCIILower();
        if (str->equals("ltr")) {
            pair.setKeyKind(CSSStyleValuePair::KeyKind::Direction);
            pair.setValueKind(CSSStyleValuePair::ValueKind::DirectionValueKind);
            pair.setValue(DirectionValue::LtrDirectionValue);
            cssValues.push_back(pair);

            pair.setKeyKind(CSSStyleValuePair::KeyKind::UnicodeBidi);
            pair.setValueKind(
                CSSStyleValuePair::ValueKind::UnicodeBidiValueKind);
            pair.setValue(UnicodeBidiValue::IsolateUnicodeBidiValue);
            cssValues.push_back(pair);
        } else if (str->equals("rtl")) {
            CSSStyleValuePair pair;
            pair.setKeyKind(CSSStyleValuePair::KeyKind::Direction);
            pair.setValueKind(CSSStyleValuePair::ValueKind::DirectionValueKind);
            pair.setValue(DirectionValue::RtlDirectionValue);
            cssValues.push_back(pair);

            pair.setKeyKind(CSSStyleValuePair::KeyKind::UnicodeBidi);
            pair.setValueKind(
                CSSStyleValuePair::ValueKind::UnicodeBidiValueKind);
            pair.setValue(UnicodeBidiValue::IsolateUnicodeBidiValue);
            cssValues.push_back(pair);
        } else {
            pair.setKeyKind(CSSStyleValuePair::KeyKind::Direction);
            pair.setValueKind(CSSStyleValuePair::ValueKind::DirectionValueKind);
            pair.setValue(DirectionValue::LtrDirectionValue);
            cssValues.push_back(pair);
        }
    } else if (m_hasHiddenAttribute) {
        CSSStyleValuePair pair;
        Optional<String*> hiddenValue =
            getAttribute(starfish()->staticStrings()->m_hidden);
        if (hiddenValue.hasValue() &&
            hiddenValue.value()->equalsIgnoreCase(kHiddenUntilFound)) {
            // hidden=until-found keeps the box and locks its contents.
            pair.setKeyKind(CSSStyleValuePair::KeyKind::ContentVisibility);
            pair.setValueKind(
                CSSStyleValuePair::ValueKind::ContentVisibilityValueKind);
            pair.setValue(ContentVisibilityValue::HiddenContentVisibilityValue);
        } else {
            pair.setKeyKind(CSSStyleValuePair::KeyKind::Display);
            pair.setValueKind(CSSStyleValuePair::ValueKind::DisplayValueKind);
            pair.setValue(DisplayValue::NoneDisplayValue);
        }
        cssValues.push_back(pair);
    }
}

int HTMLElement::tabIndex()
{
    auto* names = starfish()->staticStrings();
    auto attr = getAttribute(names->m_tabindex);
    int value;
    if (attr && parseHTMLInteger(attr.value(), value)) {
        return value;
    }
    // The default tabIndex depends on the element type even when the
    // element is disabled or hidden.
    // https://html.spec.whatwg.org/multipage/interaction.html#dom-tabindex
    return isHTMLInputElement() || isHTMLButtonElement() ||
                   isHTMLSelectElement() || isHTMLTextAreaElement() ||
                   localName() == names->m_objectTagName.localName() ||
                   localName() == names->m_frameTagName.localName() ||
                   localName() == names->m_areaTagName.localName() ||
                   HTMLDetailsElement::summaryOwner(this)
               ? 0
               : -1;
}

LayoutRect HTMLElement::offsetRect()
{
    window()->browsingContext()->webView()->layoutIfNeeded(false);
    if (frame()) {
        Frame* frameObject = frame();
        if (frameObject->isFrameBox()) {
            FrameBox* box = frameObject->asFrameBox();
            return LayoutRect(box->marginLeft(), box->marginTop(),
                              box->contentWidth() + box->paddingWidth() +
                                  box->borderWidth(),
                              box->contentHeight() + box->paddingHeight() +
                                  box->borderHeight());
        } else {
            if (frameObject->isFrameInline()) {
                Frame* nearestFrameBox = frameObject->nearestAncestorFrameBox();
                if (nearestFrameBox) {
                    Node* offsetParentNode = frameObject->offsetParent();
                    FrameBox* offsetParent;
                    if (!offsetParentNode) {
                        offsetParent = document()->frame()->asFrameBox();
                    } else if (offsetParentNode->frame()->isFrameBox()) {
                        offsetParent = offsetParentNode->frame()->asFrameBox();
                    } else {
                        offsetParent = document()->frame()->asFrameBox();
                    }
                    FrameBox* box = nearestFrameBox->asFrameBox();
                    LayoutRect result(0, 0, 0, 0);
                    box->iterateChildFrameBox([&](FrameBox* childBox) {
                        if (childBox->isInlineNonReplacedBox()) {
                            if (childBox->asInlineNonReplacedBox()
                                    ->origin()
                                    ->node() == this) {
                                LayoutRect rect =
                                    childBox->absoluteRect(offsetParent);

                                result.unite(rect);
                            }
                        }
                    });
                    return result;
                }
            } else {
                STARFISH_UNIMPLEMENTED();
            }
        }
    } else {
    }
    return LayoutRect(0, 0, 0, 0);
}

Element* HTMLElement::offsetParent()
{
    window()->browsingContext()->webView()->layoutIfNeeded(false);

    Frame* frameObject = frame();
    return frameObject ? frameObject->offsetParent() : nullptr;
}

long HTMLElement::offsetLeft()
{
    window()->browsingContext()->webView()->layoutIfNeeded(false);

    Frame* frameObject = frame();
    if (frameObject) {
        return LayoutUnit(frameObject->offsetLeft()).round();
    }
    return 0;
}

long HTMLElement::offsetTop()
{
    window()->browsingContext()->webView()->layoutIfNeeded(false);

    Frame* frameObject = frame();
    if (frameObject) {
        return LayoutUnit(frameObject->offsetTop()).round();
    }
    return 0;
}

String* HTMLElement::innerText()
{
    // Style and the frame tree decide what is rendered; line breaking does
    // not change the result, so no layout is needed.
    if (Window* window = document()->window()) {
        window->browsingContext()->buildFrameTreeIfNeeds();
    }
    // An element that is not being rendered gives its descendant text
    // content instead (HTML, "the innerText and outerText properties").
    // display:contents generates no box but its contents are rendered.
    if (!frame() && !(style() && style()->display() == ContentsDisplayValue)) {
        auto v = textContent();
        return v.hasValue() ? v.getValue() : String::emptyString;
    }
    return collectRenderedText(this);
}

void HTMLElement::setInnerText(String* text)
{
    DocumentFragment* fragment = renderedTextFragment(document(), text);
    ChildListMutationObservationScope scope;
    scope.startChildListMutationScope(this);
    scope.removeAllChildren();
    appendChild(fragment);
}

String* HTMLElement::outerText()
{
    return innerText();
}

// Merge with the next text node (HTML, "the innerText and outerText
// properties").
static void mergeWithNextTextNode(Node* node)
{
    Node* next = node->nextSibling();
    if (!next || !next->isText()) {
        return;
    }
    CharacterData* data = node->asCharacterData();
    data->replaceData(data->length(), 0, next->asCharacterData()->data());
    if (next->parentNode()) {
        next->parentNode()->removeChild(next);
    }
}

void HTMLElement::setOuterText(String* text)
{
    Node* parent = parentNode();
    if (!parent) {
        throw new DOMException(executionContext(),
                               DOMException::NO_MODIFICATION_ALLOWED_ERR,
                               "The element has no parent");
    }
    Node* next = nextSibling();
    Node* previous = previousSibling();
    DocumentFragment* fragment = renderedTextFragment(document(), text);
    // Replacing with nothing still leaves a text node to merge into.
    if (!fragment->firstChild()) {
        fragment->appendChild(new Text(document(), String::emptyString));
    }
    parent->replaceChild(fragment, this);
    if (next && next->previousSibling() && next->previousSibling()->isText()) {
        mergeWithNextTextNode(next->previousSibling());
    }
    if (previous && previous->isText()) {
        mergeWithNextTextNode(previous);
    }
}

String* HTMLElement::dir()
{
    String* dir =
        getAttributeOrEmpty(starfish()->staticStrings()->m_dir)->toASCIILower();
    if (dir->equals("ltr") || dir->equals("rtl") || dir->equals("auto")) {
        return dir;
    }
    return String::emptyString;
}

bool HTMLElement::hidden()
{
    return hasAttribute(starfish()->staticStrings()->m_hidden) != SIZE_MAX;
}

void HTMLElement::setHidden(bool h)
{
    auto s = starfish()->staticStrings()->m_hidden;
    if (h) {
        setAttribute(s, String::emptyString);
    } else {
        removeAttribute(s);
    }
}

void HTMLElement::setDir(String* dir)
{
    setAttribute(starfish()->staticStrings()->m_dir, dir);
}

String* HTMLElement::title()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_title);
}

void HTMLElement::setTitle(String* title)
{
    setAttribute(starfish()->staticStrings()->m_title, title);
}

String* HTMLElement::lang()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_lang);
}

void HTMLElement::setLang(String* lang)
{
    setAttribute(starfish()->staticStrings()->m_lang, lang);
}

bool HTMLElement::supportsFocus()
{
    return HTMLDetailsElement::summaryOwner(this) || Element::supportsFocus();
}

bool HTMLElement::handleDefaultEvent(Event* event)
{
    if (Element::handleDefaultEvent(event)) {
        return true;
    }
    auto details = HTMLDetailsElement::summaryOwner(this);
    if (!details) {
        return false;
    }
    // Summary activation excludes interactive descendants, but not ordinary
    // phrasing content. See HTML "the summary element", activation behavior.
    auto target = event->eventPath().empty()
                      ? event->target()
                      : event->eventPath().front().shadowAdjustedTarget.value();
    if (target && target->isNode()) {
        auto ss = starfish()->staticStrings();
        for (Node* node = target->asNode(); node && node != this;
             node = node->parentNode()) {
            if (!node->isElement()) {
                continue;
            }
            auto element = node->asElement();
            auto tag = element->name();
            auto has = [&](const QualifiedName& attr) {
                return element->getAttribute(attr).hasValue();
            };
            if (tag == ss->m_buttonTagName || tag == ss->m_selectTagName ||
                tag == ss->m_textareaTagName || tag == ss->m_labelTagName ||
                tag == ss->m_detailsTagName || tag == ss->m_iframeTagName ||
                tag == ss->m_embedTagName ||
                (tag == ss->m_aTagName && has(ss->m_href)) ||
#if defined(STARFISH_ENABLE_MULTIMEDIA)
                ((tag == ss->m_audioTagName || tag == ss->m_videoTagName) &&
                 has(ss->m_controls)) ||
#endif
                (tag == ss->m_imgTagName && has(ss->m_usemap)) ||
                (tag == ss->m_inputTagName &&
                 !element->getAttributeOrEmpty(ss->m_type)
                      ->equalsIgnoreCase("hidden"))) {
                return false;
            }
        }
    }
    if (event->isMouseEvent() && event->type()->equals("click")) {
        details->setOpen(!details->open());
        return true;
    }
    if (event->isTrusted() && event->isKeyboardEvent() && target == this) {
        auto key = event->asKeyboardEvent()->key();
        if (event->type()->equals("keydown") &&
            (key->equals("Enter") || key->equals(" "))) {
            dispatchEventByUA(document()->createSimulatedMouseClickEvent());
            return true;
        }
    }
    return false;
}

void HTMLElement::click()
{
    // https://html.spec.whatwg.org/multipage/interaction.html#dom-click
    if (isDisabledFormControl() || document()->isElementInClickProgress(this)) {
        return;
    }

    document()->markElementInClickProgress(this);
    dispatchEvent(document()->createSimulatedMouseClickEvent());
    document()->unmarkElementInClickProgress(this);
}

String* HTMLElement::contentEditable()
{
    String* value =
        getAttributeOrEmpty(starfish()->staticStrings()->m_contentEditable);

    if (value->equalsIgnoreCase("true")) {
        return String::createASCIIString("true");
    } else if (value->equalsIgnoreCase("false")) {
        return String::createASCIIString("false");
    }
    return String::createASCIIString("inherit");
}

void HTMLElement::setContentEditable(const String* value)
{
    if (value->equalsIgnoreCase("true")) {
        setAttribute(starfish()->staticStrings()->m_contentEditable,
                     String::createASCIIString("true"));
    } else if (value->equalsIgnoreCase("false")) {
        setAttribute(starfish()->staticStrings()->m_contentEditable,
                     String::createASCIIString("false"));
    } else if (value->equalsIgnoreCase("inherit")) {
        removeAttribute(starfish()->staticStrings()->m_contentEditable);
    } else {
        throw new DOMException(document()->executionContext(),
                               DOMException::SYNTAX_ERR);
    }
    return;
}

bool HTMLElement::isContentEditable()
{
    return isEditinghost(this) || isEditable(this);
}

HTMLKnownElement::HTMLKnownElement(Document* document,
                                   const QualifiedName& qname)
    : HTMLElement(document, qname)
{
}

void* HTMLKnownElement::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(HTMLKnownElement));
    bool& typeInited = GCDescriptorCache<HTMLKnownElement>::inited;
    GC_descr& descr = GCDescriptorCache<HTMLKnownElement>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(HTMLKnownElement)] = { 0 };
        HTMLElement::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(HTMLKnownElement));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

DEFINE_EVENT_LISTENER(HTMLElement, abort);
DEFINE_EVENT_LISTENER(HTMLElement, blur);
DEFINE_EVENT_LISTENER(HTMLElement, click);
DEFINE_EVENT_LISTENER(HTMLElement, change);
DEFINE_EVENT_LISTENER(HTMLElement, error);
DEFINE_EVENT_LISTENER(HTMLElement, focus);
DEFINE_EVENT_LISTENER(HTMLElement, input);
// DEFINE_EVENT_LISTENER(HTMLElement, invalid);
DEFINE_EVENT_LISTENER(HTMLElement, keydown);
DEFINE_EVENT_LISTENER(HTMLElement, keypress);
DEFINE_EVENT_LISTENER(HTMLElement, keyup);
DEFINE_EVENT_LISTENER(HTMLElement, load);
DEFINE_EVENT_LISTENER(HTMLElement, loadstart);
DEFINE_EVENT_LISTENER(HTMLElement, mousedown);
DEFINE_EVENT_LISTENER(HTMLElement, mousemove);
DEFINE_EVENT_LISTENER(HTMLElement, mouseover);
DEFINE_EVENT_LISTENER(HTMLElement, mouseout);
DEFINE_EVENT_LISTENER(HTMLElement, mouseenter);
DEFINE_EVENT_LISTENER(HTMLElement, mouseleave);
DEFINE_EVENT_LISTENER(HTMLElement, mouseup);
DEFINE_EVENT_LISTENER(HTMLElement, progress);
DEFINE_EVENT_LISTENER(HTMLElement, scroll);
DEFINE_EVENT_LISTENER(HTMLElement, wheel);
DEFINE_EVENT_LISTENER(HTMLElement, resize);
DEFINE_EVENT_LISTENER(HTMLElement, submit);
DEFINE_EVENT_LISTENER(HTMLElement, toggle);
#ifdef STARFISH_ENABLE_LEGACY_TOUCH_EVENT_APIS
DEFINE_EVENT_LISTENER(HTMLElement, touchstart);
DEFINE_EVENT_LISTENER(HTMLElement, touchend);
DEFINE_EVENT_LISTENER(HTMLElement, touchmove);
DEFINE_EVENT_LISTENER(HTMLElement, touchcancel);
#endif
DEFINE_EVENT_LISTENER(HTMLElement, pointerdown);
DEFINE_EVENT_LISTENER(HTMLElement, pointerup);
DEFINE_EVENT_LISTENER(HTMLElement, pointermove);
#ifdef STARFISH_ENABLE_MULTIMEDIA
DEFINE_EVENT_LISTENER(HTMLElement, suspend);
DEFINE_EVENT_LISTENER(HTMLElement, emptied);
DEFINE_EVENT_LISTENER(HTMLElement, stalled);
DEFINE_EVENT_LISTENER(HTMLElement, loadedmetadata);
DEFINE_EVENT_LISTENER(HTMLElement, loadeddata);
DEFINE_EVENT_LISTENER(HTMLElement, canplay);
DEFINE_EVENT_LISTENER(HTMLElement, canplaythrough);
DEFINE_EVENT_LISTENER(HTMLElement, playing);
DEFINE_EVENT_LISTENER(HTMLElement, waiting);
DEFINE_EVENT_LISTENER(HTMLElement, seeking);
DEFINE_EVENT_LISTENER(HTMLElement, seeked);
DEFINE_EVENT_LISTENER(HTMLElement, ended);
DEFINE_EVENT_LISTENER(HTMLElement, durationchange);
DEFINE_EVENT_LISTENER(HTMLElement, timeupdate);
DEFINE_EVENT_LISTENER(HTMLElement, play);
DEFINE_EVENT_LISTENER(HTMLElement, pause);
DEFINE_EVENT_LISTENER(HTMLElement, ratechange);
DEFINE_EVENT_LISTENER(HTMLElement, volumechange);
#endif
} // namespace Starfish
