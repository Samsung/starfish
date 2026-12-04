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
// Copyright (c) 2014 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "StarfishConfig.h"
#include "Starfish.h"

#include "core/dom/HTMLSelectElement.h"

#include "core/dom/Event.h"
#include "core/dom/Document.h"
#include "core/dom/DOMRect.h"
#include "core/dom/HTMLBRElement.h"
#include "core/dom/HTMLCollection.h"
#include "core/dom/HTMLOptionElement.h"
#include "core/dom/HTMLOptionsCollection.h"
#include "core/dom/HTMLOptGroupElement.h"
#include "core/dom/Node.h"
#include "core/dom/MutationObservationScope.h"
#include "core/dom/Traverse.h"
#include "core/layout/Frame.h"
#include "core/layout/FrameBox.h"
#include "core/page/BrowsingContext.h"
#include "core/page/WebView.h"
#include "core/page/Window.h"
#include "core/style/ComputedStyle.h"
#include "core/style/StyleUtil.h"
#include "core/modules/renderer/Renderer.h"

namespace Starfish {

HTMLSelectElement::HTMLSelectElement(Document* document,
                                     const QualifiedName& qname)
    : HTMLFormControl(document, qname)
    , m_selectedOptions(nullptr)
    , m_options(nullptr)
{
}

void* HTMLSelectElement::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(HTMLSelectElement));
    bool& typeInited = GCDescriptorCache<HTMLSelectElement>::inited;
    GC_descr& descr = GCDescriptorCache<HTMLSelectElement>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(HTMLSelectElement)] = { 0 };
        GC_set_bit(desc, GC_WORD_OFFSET(HTMLSelectElement, m_selectedOptions));
        GC_set_bit(desc, GC_WORD_OFFSET(HTMLSelectElement, m_options));
        HTMLFormControl::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(HTMLSelectElement));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

namespace {
    bool excludesOptionDescendants(Node* node)
    {
        return node->isHTMLSelectElement() || node->isHTMLOptionElement() ||
               node->isHTMLHRElement() ||
               (node->isHTMLElement() &&
                (node->localName()->equals("datalist") ||
                 node->localName()->equals("selectedcontent")));
    }

    Optional<HTMLSelectElement*> optionOwner(Optional<Node*> parent,
                                             bool& inGroup)
    {
        for (; parent; parent = parent->parentNode()) {
            if (parent->isHTMLSelectElement()) {
                return parent->asHTMLSelectElement();
            }
            if (excludesOptionDescendants(parent.value()) ||
                (inGroup && parent->isHTMLOptGroupElement())) {
                break;
            }
            inGroup |= parent->isHTMLOptGroupElement();
        }
        return {};
    }

    // The option list includes ordinary wrappers but at most one optgroup.
    // Traverse wrappers iteratively; recursion here is limited to one group.
    // https://html.spec.whatwg.org/multipage/form-elements.html#concept-select-option-list
    template <typename F>
    Optional<HTMLOptionElement*> findOption(Optional<Node*> first, Node* root,
                                            bool inGroup, const F& matches)
    {
        for (auto node = first; node;) {
            if (node->isHTMLOptionElement()) {
                auto* option = node->asHTMLOptionElement();
                if (matches(option)) {
                    return option;
                }
            } else if (node->isHTMLOptGroupElement()) {
                if (!inGroup) {
                    auto match = findOption(node->firstChild(), node.value(),
                                            true, matches);
                    if (match) {
                        return match;
                    }
                }
            } else if (!excludesOptionDescendants(node.value())) {
                node = Traverse::next(node.value(), root);
                continue;
            }
            node = Traverse::nextSkippingChildren(node.value(), root);
        }
        return {};
    }

    template <typename F>
    void visitOptions(Optional<Node*> first, Node* root, bool inGroup,
                      const F& visit)
    {
        findOption(first, root, inGroup, [&](HTMLOptionElement* option) {
            visit(option);
            return false;
        });
    }
} // namespace

Optional<HTMLSelectElement*> HTMLSelectElement::ownerOfOption(
    Optional<Node*> parent)
{
    bool inGroup = false;
    return optionOwner(parent, inGroup);
}

String* HTMLSelectElement::value()
{
    Optional<HTMLOptionElement*> first = firstSelectedOptionElement();
    return first ? first->value() : String::emptyString;
}

void HTMLSelectElement::setValue(String* value)
{
    bool matched = false;
    visitOptions(firstChild(), this, false, [&](HTMLOptionElement* option) {
        bool select = !matched && option->value()->equals(value);
        option->setSelectedness(select);
        if (select) {
            matched = true;
            option->setDirtiness(true);
        }
    });
}

void HTMLSelectElement::computeListOfOptionElements(
    Node* parent, GCVector<HTMLOptionElement*>& list)
{
    visitOptions(parent->firstChild(), parent, parent->isHTMLOptGroupElement(),
                 [&](HTMLOptionElement* option) { list.push_back(option); });
}

// IDL method
HTMLCollection* HTMLSelectElement::selectedOptions()
{
    if (!m_selectedOptions) {
        m_selectedOptions = new HTMLCollection(
            this, NodeListImpl::SelectedOptionsFilter, this, false);
    }
    return m_selectedOptions;
}

String* HTMLSelectElement::type()
{
    if (multiple()) {
        return String::createASCIIString("select-multiple");
    } else {
        return String::createASCIIString("select-one");
    }
}

int HTMLSelectElement::size()
{
    String* size = getAttributeOrEmpty(starfish()->staticStrings()->m_size);
    if (!size->equals(String::emptyString)) {
        return String::parseInt(size);
    }

    return 0;
}

void HTMLSelectElement::setSize(int size)
{
    if (size > 0) {
        setAttribute(starfish()->staticStrings()->m_size,
                     String::fromInt(size));
    }
}

int HTMLSelectElement::displaySize()
{
    int s = size();
    if (s > 0) {
        return s;
    }

    // https://html.spec.whatwg.org/multipage/form-elements.html#the-select-element
    return multiple() ? 4 : 1;
}

void HTMLSelectElement::reset()
{
    visitOptions(firstChild(), this, false, [](HTMLOptionElement* option) {
        option->setSelectedness(option->defaultSelected());
        option->setDirtiness(false);
    });
    resetSelectedness();
}

// IDL method
HTMLOptionsCollection* HTMLSelectElement::options()
{
    if (!m_options) {
        m_options = new HTMLOptionsCollection(
            this, NodeListImpl::OptionElementFilter, this, false);
    }

    return m_options;
}

unsigned HTMLSelectElement::length()
{
    return options()->length();
}

// https://html.spec.whatwg.org/multipage/common-dom-interfaces.html#dom-htmloptionscollection-length
// "If the given value is greater than 100,000, then return."
static const unsigned kMaxSelectListItems = 100000;

void HTMLSelectElement::setLength(unsigned newLength)
{
    unsigned currentLength = length();
    if (currentLength < newLength) {
        if (newLength > kMaxSelectListItems) {
            return;
        }
        while (currentLength < newLength) {
            appendChild(new HTMLOptionElement(document()));
            currentLength++;
        }
    } else {
        while (currentLength > newLength) {
            remove(currentLength - 1);
            currentLength--;
        }
    }
}

HTMLOptionElement* HTMLSelectElement::item(unsigned index)
{
    if (Element* option = options()->item(index)) {
        return option->asHTMLOptionElement();
    }

    return nullptr;
}

HTMLOptionElement* HTMLSelectElement::namedItem(String* name)
{
    if (Element* option = options()->namedItem(name)) {
        return option->asHTMLOptionElement();
    }

    return nullptr;
}

void HTMLSelectElement::add(HTMLOptionElementOrHTMLOptGroupElement element,
                            Optional<HTMLElementOrlong> before)
{
    HTMLElement* newElement;
    if (element.isHTMLOptionElementValue()) {
        newElement = element.getHTMLOptionElementValue();
    } else {
        STARFISH_ASSERT(element.isHTMLOptGroupElementValue());
        newElement = element.getHTMLOptGroupElementValue();
    }

    HTMLElement* beforeElement = nullptr;
    if (before.hasValue()) {
        if (before.getValue().isHTMLElementValue()) {
            beforeElement = before.getValue().getHTMLElementValue();
        } else if (before.getValue().islongValue()) {
            beforeElement = item(before.getValue().getlongValue());
        }
    }
    insertBefore(newElement, beforeElement);
}

void HTMLSelectElement::remove(int index)
{
    if (index < 0) {
        return;
    }

    if (HTMLOptionElement* option = item(index)) {
        option->remove();
    }
}

bool HTMLSelectElement::defaultIndexedSetter(
    unsigned index, Optional<HTMLOptionElement*> option)
{
    if (!option) {
        remove(index);
        return true;
    }

    if (index > length()) {
        // The spec has no limit here; bound it like the length setter so a
        // script cannot force billions of options.
        if (index > kMaxSelectListItems) {
            return true;
        }
        setLength(index);
    }

    if (index == length()) {
        appendChild(option.value());
        return true;
    }

    HTMLOptionElement* oldOption = item(index);
    STARFISH_ASSERT(oldOption);
    Node* parent = oldOption->parentNode();
    STARFISH_ASSERT(parent);

    parent->replaceChild(option.value(), oldOption);
    return true;
}

int32_t HTMLSelectElement::selectedIndex()
{
    int32_t index = -1;
    auto selected =
        findOption(firstChild(), this, false, [&](HTMLOptionElement* option) {
            ++index;
            return option->selectedness();
        });
    return selected ? index : -1;
}

void HTMLSelectElement::setSelectedIndex(int32_t index)
{
    size_t position = 0;
    visitOptions(firstChild(), this, false, [&](HTMLOptionElement* option) {
        bool select = index >= 0 && position == static_cast<size_t>(index);
        ++position;
        option->setSelectedness(select);
        if (select) {
            option->setDirtiness(true);
        }
    });
}

// A newly selected option wins in a single select. During form reset the
// last selected default wins, or a collapsed select picks its first enabled
// option if none is selected.
// https://html.spec.whatwg.org/multipage/form-elements.html#selectedness-setting-algorithm
void HTMLSelectElement::resetSelectedness(
    Optional<HTMLOptionElement*> preferred)
{
    if (multiple()) {
        return;
    }
    Optional<HTMLOptionElement*> firstEnabled;
    Optional<HTMLOptionElement*> selected;
    visitOptions(firstChild(), this, false, [&](HTMLOptionElement* option) {
        if (option->selectedness()) {
            if (preferred && preferred.value() != option) {
                option->setSelectedness(false);
            } else {
                if (selected) {
                    selected->setSelectedness(false);
                }
                selected = option;
            }
        }
        if (!firstEnabled && !option->isDisabled()) {
            firstEnabled = option;
        }
    });
    if (selected) {
        selected->updateSelectMarker(displaySize() == 1);
    } else if (firstEnabled && displaySize() == 1) {
        firstEnabled->setSelectedness(true);
    }
}

void HTMLSelectElement::didAttributeChanged(QualifiedName name,
                                            Optional<String*> old,
                                            String* value, bool created,
                                            bool removed)
{
    HTMLFormControl::didAttributeChanged(name, old, value, created, removed);
    if (name == starfish()->staticStrings()->m_size) {
        resetSelectedness();
        setNeedsFrameTreeBuild();
    } else if (name == starfish()->staticStrings()->m_multiple) {
        if (removed) {
            resetSelectedness(firstSelectedOptionElement());
        } else if (auto selected = firstSelectedOptionElement()) {
            selected->updateSelectMarker(false);
        }
        setNeedsFrameTreeBuild();
    }
}

void HTMLSelectElement::optionSubtreeChanged(Node* parent, Node* child,
                                             bool inserted)
{
    if (multiple() || !child->isElement()) {
        return;
    }
    bool inGroup = false;
    auto owner = optionOwner(parent, inGroup);
    if (!owner || owner.value() != this) {
        return;
    }
    bool hasOption = false;
    Optional<HTMLOptionElement*> preferred;
    visitOptions(child, child, inGroup, [&](HTMLOptionElement* option) {
        hasOption = true;
        if (inserted && option->selectedness()) {
            preferred = option;
        } else if (!inserted) {
            option->updateSelectMarker(false);
        }
    });
    if (hasOption &&
        (inserted ||
         !ChildListMutationObservationScope::deferSelectResetForRemoval(
             parent))) {
        resetSelectedness(preferred);
    }
}

void HTMLSelectElement::didNodeInserted(Node* parent, Node* newChild)
{
    HTMLElement::didNodeInserted(parent, newChild);
    optionSubtreeChanged(parent, newChild, true);
}

void HTMLSelectElement::didNodeRemoved(Node* parent, Node* oldChild)
{
    HTMLElement::didNodeRemoved(parent, oldChild);
    optionSubtreeChanged(parent, oldChild, false);
}

Optional<HTMLOptionElement*> HTMLSelectElement::firstSelectedOptionElement()
{
    return findOption(firstChild(), this, false, [](HTMLOptionElement* option) {
        return option->selectedness();
    });
}

// https://html.spec.whatwg.org/multipage/form-elements.html#send-select-update-notifications
void HTMLSelectElement::fireSelectUpdateNotification()
{
    queueEvent(starfish()->staticStrings()->m_input, true, false);
    queueEvent(starfish()->staticStrings()->m_change, true, false);
}

// https://html.spec.whatwg.org/multipage/form-elements.html#the-select-element
bool HTMLSelectElement::handleDefaultEvent(Event* event)
{
    if (HTMLElement::handleDefaultEvent(event)) {
        return true;
    }

    if (isDisabled()) {
        // Don't do anything. Just propagate.
        return false;
    }

    if (event->isMouseEvent() || event->isTouchEvent()) {
        if (event->type()->equalsIgnoreCase("click")) {
            if (event->target()->isHTMLOptionElement()) {
                HTMLOptionElement* option =
                    event->target()->asHTMLOptionElement();
                auto owner = option->selectElement();
                if (owner && owner.value() == this) {
                    if (displaySize() == 1) {
                        showDropdownMenu();
                    } else {
                        // TODO: select / deselect items from a list
                    }
                }
            }
        }
    }

    return false;
}

void HTMLSelectElement::showDropdownMenu()
{
    if (webView()->useExternalPopup()) {
        // register the callback to be called when an item is selected
        webView()->renderer()->registerCallbackHandler(
            WindowHandlerOnDropdownMenuItemSelected,
            [this](void* param) -> void {
                struct Param {
                    int position;
                };
                Param* p = (Param*)param;
                onDropdownMenuItemSelected(p->position);
                delete p;
            });

        // calls the platform's dropdownmenu UI
        struct Param {
            std::vector<std::string>* list;
            int checkedPosition;
        };

        Param* p = new Param();
        p->list = new std::vector<std::string>();
        p->checkedPosition = selectedIndex();

        GCVector<HTMLOptionElement*> list;
        computeListOfOptionElements(this, list);
        for (auto item : list) {
            if (item->isHTMLOptionElement()) {
                auto o = item->asHTMLOptionElement();
                GCVector<StringView> tokens;
                StringUtils::wordTokenizer(o->text(), tokens);
                StringBuilder sb;
                for (size_t i = 0; i < tokens.size(); i++) {
                    sb.appendString(tokens[i].substring());
                    if (i < tokens.size() - 1) {
                        sb.appendChar(' ');
                    }
                }
                p->list->push_back(sb.finalize()->toUTF8NonGCString().data());
            }
        }

        webView()->renderer()->callHandler(WindowHandlerShowDropdownMenu,
                                           (void*)p);
    } else {
        if (frame() == nullptr) {
            return;
        }

        StringBuilder builder;
        builder.appendString(
            "(function(commitSelection) {\n"
            "var dialogArguments = {\n");
        addSelectedIndex(builder);
        addBaseStyle(builder);
        addChildren(builder);
        addProperty("anchorRectInScreen", getBoundingClientRect(), builder);
        addProperty("zoomFactor", 1, builder);
        addProperty("scaleFactor", webView()->screenInfo().devicePixelRatio,
                    builder);
        bool isRTL = style()->direction() == DirectionValue::RtlDirectionValue;
        addProperty("isRTL", isRTL, builder);
        if (frame()->isFrameBox()) {
            addProperty("paddingStart",
                        isRTL ? frame()->asFrameBox()->paddingRight().toDouble()
                              : frame()->asFrameBox()->paddingLeft().toDouble(),
                        builder);
        }
        builder.appendString("};\n");

        String* iframeId = String::fromUTF8("STARFISH_DROPDOWN_MENU");
        builder.appendString("var iframeId ='");
        builder.appendString(iframeId);
        builder.appendString("';\n");

        DOMRect* rect = getBoundingClientRect();
        builder.appendString("var rect");
        builder.appendString("= {");
        addProperty("x", rect->x() + window()->scrollX(), builder);
        addProperty("y", rect->y() + window()->scrollY(), builder);
        addProperty("width", rect->width(), builder);
        addProperty("height", rect->height(), builder);
        builder.appendString("};\n");

        int padding = static_cast<int>(
            roundf(2 * webView()->screenInfo().devicePixelRatio));
        int min_height = static_cast<int>(
            roundf(12 * webView()->screenInfo().devicePixelRatio));
        builder.appendString(String::fromUTF8("var optionStyle = '"));
        builder.appendString(
            String::fromUTF8("option, optgroup {padding-top:"));
        builder.appendString(String::fromInt(padding));
        builder.appendString(String::fromUTF8("px;} option {padding-bottom: "));
        builder.appendString(String::fromInt(padding));
        builder.appendString(String::fromUTF8("px;min-height: "));
        builder.appendString(String::fromInt(min_height));
        builder.appendString(
            String::fromUTF8("px;display: flex;align-items: center;}'\n"));

        constexpr char pickerJs[] =
#include "core/dom/picker.js"
            ;
        String* picker = String::createASCIIStringWithNoCopy(pickerJs);
        builder.appendString(picker);

        builder.appendString("\n})");
        // Open the popup in the select's own document.
        auto* instance = scriptBindingInstance();
        auto openPicker = evaluateString(instance, builder.finalize());
        auto commitSelection = createScriptCallback(
            "commitSelectPicker",
            [](ScriptExecutionState state, ScriptValue, size_t argc,
               ScriptValue* argv, bool) -> ScriptValue {
                if (argc) {
                    auto position = scriptValueAsInt32(argv[0]);
                    auto* select = toScriptWrappable(toCalleeObject(state))
                                       ->asHTMLSelectElement();
                    if (position && select->isInDocumentScope()) {
                        select->onDropdownMenuItemSelected(position.value());
                    }
                }
                return scriptUndefined();
            },
            1);
        callScriptFunction(instance, openPicker, &commitSelection, 1,
                           scriptUndefined());
    }
}

void HTMLSelectElement::addSelectedIndex(StringBuilder& data)
{
    addProperty("selectedIndex", selectedIndex(), data);
}

// Picker data is inserted into a script evaluated in the select's document.
static void appendPickerString(StringBuilder& data, String* value)
{
    data.appendChar('\'');
    size_t start = 0;
    for (size_t i = 0; i < value->length(); ++i) {
        const char* escape;
        switch (value->charAt(i)) {
        case '\'':
            escape = "\\'";
            break;
        case '\\':
            escape = "\\\\";
            break;
        case '\n':
            escape = "\\n";
            break;
        case '\r':
            escape = "\\r";
            break;
        case 0x2028:
            escape = "\\u2028";
            break;
        case 0x2029:
            escape = "\\u2029";
            break;
        default:
            continue;
        }
        data.appendSubString(value, start, i);
        data.appendString(escape, strlen(escape));
        start = i + 1;
    }
    data.appendSubString(value, start, value->length());
    data.appendChar('\'');
}

void HTMLSelectElement::addBaseStyle(StringBuilder& data)
{
    ComputedStyle* s = style();
    data.appendString("baseStyle: {\n");

    addProperty("backgroundColor", s->backgroundColor().toHTMLColorCodeString(),
                data);
    addProperty("color", s->color().toHTMLColorCodeString(), data);
    addProperty("textTransform",
                StyleUtil::textTransformToString(s->textTransform()), data);
    addProperty("fontSize", s->fontSize().toString(), data);
    addProperty("fontStyle", StyleUtil::fontStyleToString(s->fontStyle()),
                data);
    addProperty("fontVariant", String::fromUTF8("normal"), data);

    size_t len = s->fontFamily()->m_length;
    data.appendString("fontFamily: [\n");
    for (size_t i = 0; i < len; ++i) {
        appendPickerString(data, s->fontFamily()[i + 1].m_familyName);
        if (i + 1 < len) {
            data.appendString(", ");
        }
    }
    data.appendString("]\n");

    data.appendString("},\n");
}

void HTMLSelectElement::addChildren(StringBuilder& data)
{
    data.appendString("children: [\n");
    size_t len = options()->length();
    for (size_t i = 0; i < len; ++i) {
        Element* child = options()->item(i);
        if (child->isHTMLOptionElement()) {
            addOption(child->asHTMLOptionElement(), i, data);
        } else if (child->isHTMLBRElement()) {
            addSeparator(child->asHTMLBRElement(), data);
        } else if (child->isHTMLOptGroupElement()) {
            // TODO: Implement optGroup
        }
    }
    data.appendString("],\n");
}

void HTMLSelectElement::addOption(HTMLOptionElement* element, int position,
                                  StringBuilder& data)
{
    STARFISH_ASSERT(element);
    data.appendString("{");
    addProperty("label", element->displayLabel(), data);
    // Options can share a value, so the popup identifies them by position.
    addProperty("value", position, data);
    if (!element->title()->isEmpty()) {
        addProperty("title", element->title(), data);
    }
    String* ariaLabel =
        element->getAttributeOrEmpty(starfish()->staticStrings()->m_ariaLabel);
    if (!ariaLabel->isEmpty()) {
        addProperty("ariaLabel", ariaLabel, data);
    }
    if (element->isDisabled()) {
        addProperty("disabled", true, data);
    }
    addElementStyle(element, data);
    data.appendString("},");
}

void HTMLSelectElement::addSeparator(HTMLBRElement* element,
                                     StringBuilder& data)
{
    STARFISH_ASSERT(element);
    data.appendString("{\n");
    data.appendString("type: \"separator\",\n");
    addProperty("title", element->title(), data);
    String* ariaLabel =
        element->getAttributeOrEmpty(starfish()->staticStrings()->m_ariaLabel);
    if (!ariaLabel->isEmpty()) {
        addProperty("ariaLabel", ariaLabel, data);
    }
    addProperty("disabled", true, data);
    addElementStyle(element, data);
    data.appendString("},");
}

void HTMLSelectElement::addElementStyle(HTMLElement* element,
                                        StringBuilder& data)
{
    ComputedStyle* s = style();
    data.appendString("style: {\n");

    if (s->visibility() == VisibilityValue::HiddenVisibilityValue) {
        addProperty("visibility", String::fromUTF8("hidden"), data);
    }
    if (s->display() == DisplayValue::NoneDisplayValue) {
        addProperty("display", String::fromUTF8("none"), data);
    }

    ComputedStyle* baseStyle = element->parentElement()->style();
    if (baseStyle->direction() == s->direction()) {
        if (s->direction() == DirectionValue::RtlDirectionValue) {
            addProperty("direction", String::fromUTF8("rtl"), data);

        } else {
            addProperty("direction", String::fromUTF8("ltr"), data);
        }
    }
    if (s->unicodeBidi() == UnicodeBidiValue::IsolateUnicodeBidiValue) {
        addProperty("unicodeBidi", String::fromUTF8("bidi-override"), data);
    }

    Unit::Color fgColor = s->color();
    if (baseStyle->color() != fgColor) {
        addProperty("color", fgColor.toHTMLColorCodeString(), data);
    }
    Unit::Color bgColor = s->backgroundColor();
    if (baseStyle->color() != bgColor && bgColor != Unit::Color()) {
        addProperty("backgroundColor", bgColor.toHTMLColorCodeString(), data);
    }

    if (baseStyle->fontSize() != s->fontSize()) {
        addProperty("fontSize", s->fontSize().toString(), data);
    }

    if (baseStyle->fontWeight() != s->fontWeight()) {
        addProperty("fontWeight",
                    StyleUtil::fontWeightToString(s->fontWeight()), data);
    }

    if (baseStyle->fontFamily() != s->fontFamily()) {
        size_t len = s->fontFamily()->m_length;
        data.appendString("fontFamily: [\n");
        for (size_t i = 0; i < len; ++i) {
            appendPickerString(data, s->fontFamily()[i + 1].m_familyName);
            if (i + 1 < len) {
                data.appendString(", ");
            }
        }
        data.appendString("]\n");
    }

    if (baseStyle->fontStyle() != s->fontStyle()) {
        addProperty("fontStyle", StyleUtil::fontStyleToString(s->fontStyle()),
                    data);
    }
    if (baseStyle->textTransform() != s->textTransform()) {
        addProperty("textTransform",
                    StyleUtil::textTransformToString(s->textTransform()), data);
    }

    data.appendString("},\n");
}

void HTMLSelectElement::addProperty(const char* name, String* value,
                                    StringBuilder& data)
{
    data.appendString(name, strlen(name));
    data.appendString(": ");
    appendPickerString(data, value);
    data.appendString(",\n");
}

void HTMLSelectElement::addProperty(const char* name, int value,
                                    StringBuilder& data)
{
    data.appendString(name, strlen(name));
    data.appendString(": ");
    data.appendString(String::fromInt(value));
    data.appendString(",\n");
}

void HTMLSelectElement::addProperty(const char* name, bool value,
                                    StringBuilder& data)
{
    data.appendString(name, strlen(name));
    data.appendString(": ");
    if (value) {
        data.appendString("true");
    } else {
        data.appendString("false");
    }
    data.appendString(",\n");
}

void HTMLSelectElement::addProperty(const char* name, float value,
                                    StringBuilder& data)
{
    data.appendString(name, strlen(name));
    data.appendString(": ");
    data.appendString(String::fromFloat(value));
    data.appendString(",\n");
}

void HTMLSelectElement::addProperty(const char* name, double value,
                                    StringBuilder& data)
{
    data.appendString(name, strlen(name));
    data.appendString(": ");
    data.appendString(String::fromDouble(value));
    data.appendString(",\n");
}

void HTMLSelectElement::addProperty(const char* name,
                                    const GCVector<String*>& values,
                                    StringBuilder& data)
{
    data.appendString(name, strlen(name));
    data.appendString(": [");
    for (size_t i = 0; i < values.size(); ++i) {
        if (i) {
            data.appendString(", ");
        }
        appendPickerString(data, values[i]);
    }
    data.appendString("],\n");
}

void HTMLSelectElement::addProperty(const char* name, const Unit::Rect& rect,
                                    StringBuilder& data)
{
    data.appendString(name, strlen(name));
    data.appendString(": {");
    addProperty("x", rect.x(), data);
    addProperty("y", rect.y(), data);
    addProperty("width", rect.width(), data);
    addProperty("height", rect.height(), data);
    data.appendString("},\n");
}

void HTMLSelectElement::onDropdownMenuItemSelected(int position)
{
    GCVector<HTMLOptionElement*> list;
    computeListOfOptionElements(this, list);

    if (isDisabled() || multiple() || position < 0 ||
        static_cast<size_t>(position) >= list.size() ||
        list[position]->isDisabled() || list[position]->selectedness()) {
        return;
    }

    setSelectedIndex(position);
    setNeedsFrameTreeBuild();
    fireSelectUpdateNotification();
}
} // namespace Starfish
