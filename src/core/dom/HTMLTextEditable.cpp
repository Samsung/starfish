/*
 * Copyright (c) 2018-present Samsung Electronics Co., Ltd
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

#include "core/dom/HTMLTextEditable.h"
#include "core/dom/CompositionEvent.h"
#include "core/dom/DOMException.h"
#include "core/dom/Document.h"
#include "core/dom/KeyboardEvent.h"
#include "core/page/BrowsingContext.h"
#include "core/page/Window.h"
#include "core/page/WebBase.h"
#include "core/page/WebView.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/modules/message_loop/Timer.h"
#include "core/modules/renderer/Renderer.h"

namespace Starfish {

// TODO HTMLInputElement will inherit this class

// TODO: We should discuss the maxlength limitation
// because the spec doesn't describe the actual number.
// 524288 is Chromium's
static const int INITIAL_MAXLENGTH = 524288;

HTMLTextEditable::HTMLTextEditable(Document* document,
                                   const QualifiedName& qname)
    : HTMLFormControl(document, qname)
    , m_dirtyValueFlag(false)
    , m_shouldDrawCaret(false)
    , m_selectionBackward(false)
    , m_hasScheduledSelectionChange(false)
    , m_caretBlinkingIntervalId(TimerInvalidID)
    , m_currentCaretPosition(0)
    , m_selectionAnchor(0)
    , m_currentEditingText(String::emptyString)
    , m_maxlength(INITIAL_MAXLENGTH)
    , m_editStatus(EditStatus::None)
    , m_havePreedit(false)
    , m_preeditEndPos(0)
    , m_preeditStartPos(0)
{
}

bool HTMLTextEditable::readonly() const
{
    return getAttribute(starfish()->staticStrings()->m_readonly).hasValue();
}

void HTMLTextEditable::didStateChanged(int oldState, int newState)
{
    HTMLElement::didStateChanged(oldState, newState);

    if (disabled()) {
        return;
    }

    bool oldGotFocus = oldState & Node::NodeStateFocused;
    bool newGotFocus = newState & Node::NodeStateFocused;

    if (isEditableType()) {
        if (!oldGotFocus && newGotFocus) {
            if (!shouldUsePlaceholder()) {
                m_currentCaretPosition = visibleValue()->length();
                m_selectionAnchor = m_currentCaretPosition;
            }
            m_caretBlinkingIntervalId = window()->setInterval(
                [](void* data) {
                    HTMLTextEditable* e = (HTMLTextEditable*)data;
                    e->m_shouldDrawCaret = !e->m_shouldDrawCaret;
                    e->setNeedsPainting();
                },
                500, this);
            webView()->renderer()->showSoftwareKeyboardIfPossible();
        } else if (oldGotFocus && !newGotFocus) {
            webView()->renderer()->hideSoftwareKeyboardIfPossible();
            m_shouldDrawCaret = false;
            m_currentEditingText = String::emptyString;
            window()->clearInterval(m_caretBlinkingIntervalId);
        } else if (oldGotFocus && newGotFocus) {
            webView()->renderer()->showSoftwareKeyboardIfPossible();
        }
    }
}

LayoutUnit HTMLTextEditable::caretThickness() const
{
    return LayoutUnit(CARET_THICKNESS);
}

String* HTMLTextEditable::placeholder()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_placeholder);
}

bool HTMLTextEditable::handleDefaultEvent(Event* event)
{
    if (HTMLFormControl::handleDefaultEvent(event)) {
        return true;
    }

    if (isDisabled() || !isEditableType()) {
        return false;
    }

    if ((event->isMouseEvent() && event->type()->equals("mousedown")) ||
        (event->isTouchEvent() && event->type()->equals("touchstart"))) {
        return true;
    }

    if (document()->browsingContext()->focusedNode() != this) {
        return false;
    }

    String* value = this->value();
    clampSelectionToLength(value->length());
    size_t selectionStart = selectionStartPosition();
    size_t selectionEnd = selectionEndPosition();
    bool hasSelection = selectionStart != selectionEnd;

    String* oldValue = value;
    if (shouldUsePlaceholder()) {
        value = String::emptyString;
    }
    if (event->isKeyboardEvent() && event->type()->equals("keydown")) {
        bool isUseful = false;
        switch (event->asKeyboardEvent()->keyValue()) {
        case LWE::KeyValue::ArrowLeftKey: {
            if (hasSelection) {
                m_currentCaretPosition = selectionStart;
            } else if (m_currentCaretPosition > 0) {
                m_currentCaretPosition--;
            }
            m_shouldDrawCaret = true;
            isUseful = true;
            resetCurrentContext();
        } break;
        case LWE::KeyValue::ArrowRightKey: {
            if (hasSelection) {
                m_currentCaretPosition = selectionEnd;
            } else if (m_currentCaretPosition < value->length()) {
                m_currentCaretPosition++;
            }
            m_shouldDrawCaret = true;
            isUseful = true;
            resetCurrentContext();
        } break;
        case LWE::KeyValue::BackspaceKey: {
            if (hasSelection) {
                value = removeSelectedText(value);
                isUseful = true;
            } else if (value->length()) {
                if (m_currentCaretPosition > 0 &&
                    (int32_t)value->length() > minLength()) {
                    StringBuilder sb;
                    sb.appendSubString(value, 0, m_currentCaretPosition - 1);
                    sb.appendSubString(value, m_currentCaretPosition,
                                       value->length());
                    value = sb.finalize();
                    m_currentCaretPosition--;
                    m_shouldDrawCaret = true;
                }
                isUseful = true;
            }
            resetCurrentContext();
        } break;
        case LWE::KeyValue::DeleteKey: {
            if (hasSelection) {
                value = removeSelectedText(value);
                isUseful = true;
            } else if (value->length()) {
                if (m_currentCaretPosition < value->length() &&
                    (int32_t)value->length() > minLength()) {
                    StringBuilder sb;
                    sb.appendSubString(value, 0, m_currentCaretPosition);
                    sb.appendSubString(value, m_currentCaretPosition + 1,
                                       value->length());
                    value = sb.finalize();
                    m_shouldDrawCaret = true;
                }
                isUseful = true;
            }
            resetCurrentContext();
        } break;
        case LWE::KeyValue::EnterKey: {
            if (!ignoreLineBreaks() &&
                m_currentCaretPosition < (size_t)maxLength()) {
                value = removeSelectedText(value);
                value = value->insert(String::createASCIIString("\n"),
                                      m_currentCaretPosition);
                m_currentCaretPosition++;
                m_shouldDrawCaret = true;
                isUseful = true;
            }
            resetCurrentContext();
            webView()->renderer()->hideSoftwareKeyboardIfPossible();
        } break;
        default: {
            if (String::isASCIIPrintableKey(
                    event->asKeyboardEvent()->keyValue()) &&
                m_currentCaretPosition < (size_t)maxLength()) {
                char key = (char)event->asKeyboardEvent()->keyValue();
                value = removeSelectedText(value);

                StringBuilder sb;
                sb.appendSubString(value, 0, m_currentCaretPosition);
                sb.appendString(String::createASCIIString(key));
                sb.appendSubString(value, m_currentCaretPosition,
                                   value->length());
                value = sb.finalize();

                m_currentCaretPosition++;
                m_shouldDrawCaret = true;
                isUseful = true;
            }
        } break;
        }

        if (isUseful) {
            if (!value->equals(oldValue) || m_shouldDrawCaret) {
                setValue(value);
            }
            didEditSelection(selectionStart, selectionEnd);
            return true;
        }
    } else if (event->isCompositionEvent()) {
        STARFISH_LOG_INFO("Composition Event [%s]",
                          event->type()->toUTF8NonGCString().data());
        if (hasSelection) {
            setValue(removeSelectedText(this->value()));
        }
        if (m_currentCaretPosition < (size_t)maxLength()) {
            String* data = event->asCompositionEvent()->data();

            if (event->type()->equals("compositionstart")) {
            } else if (event->type()->equals("compositionupdate")) {
                STARFISH_LOG_INFO("CompositionUpdate data[%s]",
                                  data->toUTF8NonGCString().data());
                setEditStatus(EditStatus::PreeditStart);
                if (data->isEmpty()) {
                    setEditStatus(EditStatus::PreeditEnd);
                }

                if (m_editStatus == EditStatus::PreeditStart ||
                    m_editStatus == EditStatus::PreeditEnd) {
                    consumeLastPreedit();
                }

                m_havePreedit = false;
                if (m_editStatus == EditStatus::PreeditStart) {
                    m_preeditStartPos = m_currentCaretPosition;

                    m_currentEditingText = data;
                    String* v = this->value()->insert(m_currentEditingText,
                                                      m_preeditStartPos);
                    setValue(v);
                    m_currentCaretPosition += m_currentEditingText->length();
                    m_preeditEndPos = m_currentCaretPosition;
                    m_havePreedit = true;
                }
                m_shouldDrawCaret = true;
            } else if (event->type()->equals("compositionend")) {
                setEditStatus(EditStatus::Commit);

                consumeLastPreedit();

                m_currentEditingText = data;
                String* v = this->value()->insert(m_currentEditingText,
                                                  m_currentCaretPosition);
                setValue(v);
                m_currentCaretPosition += m_currentEditingText->length();

                setEditStatus(EditStatus::None);
            }
        }
        if (!value->equals(oldValue)) {
            setValue(value);
        }
        STARFISH_LOG_INFO("Result [text:%s][cursor:%d]",
                          this->value()->toUTF8NonGCString().data(),
                          (int)m_currentCaretPosition);

        didEditSelection(selectionStart, selectionEnd);
        return true;
    }
    return false;
}

void HTMLTextEditable::setEditStatus(EditStatus status)
{
    STARFISH_LOG_INFO("Set edit status[%d]", status);
    m_editStatus = status;
}

void HTMLTextEditable::consumeLastPreedit()
{
    if (m_havePreedit) {
        int count = m_preeditEndPos - m_preeditStartPos;
        int start = m_currentCaretPosition - count;

        // The preedit range can be stale if the value was mutated out from
        // under the composition (e.g. script setting input.value
        // mid-composition). Only remove when the recorded range is still within
        // the value.
        if (count > 0 && start >= 0 &&
            (size_t)(start + count) <= value()->length()) {
            String* v = value()->remove(start, count);
            setValue(v);

            m_currentCaretPosition -= count;
        }
    }
    m_havePreedit = false;
    m_preeditEndPos = 0;
    m_preeditStartPos = 0;
}

void HTMLTextEditable::resetCurrentContext()
{
    setEditStatus(EditStatus::None);
    m_preeditStartPos = 0;
    m_preeditEndPos = 0;
    m_havePreedit = false;
}

// Selection offsets count UTF-16 code units while the value is kept in
// characters, so a character outside the BMP is two units wide.
static size_t toCodeUnitOffset(String* value, size_t position)
{
    auto chars = value->bufferAccessData();
    position = std::min(position, chars.length);
    if (chars.bufferDataKind != StringBufferAccessData::UTF32Data) {
        return position;
    }
    size_t units = position;
    for (size_t i = 0; i < position; i++) {
        if (chars.charAt(i) > 0xFFFF) {
            units++;
        }
    }
    return units;
}

// An offset inside a surrogate pair rounds down to the character's start.
static size_t fromCodeUnitOffset(String* value, size_t offset)
{
    auto chars = value->bufferAccessData();
    if (chars.bufferDataKind != StringBufferAccessData::UTF32Data) {
        return std::min(offset, chars.length);
    }
    size_t units = 0;
    size_t i = 0;
    for (; i < chars.length; i++) {
        units += chars.charAt(i) > 0xFFFF ? 2 : 1;
        if (units > offset) {
            break;
        }
    }
    return i;
}

size_t HTMLTextEditable::selectionStartPosition()
{
    return std::min(std::min(m_selectionAnchor, m_currentCaretPosition),
                    value()->length());
}

size_t HTMLTextEditable::selectionEndPosition()
{
    return std::min(std::max(m_selectionAnchor, m_currentCaretPosition),
                    value()->length());
}

String* HTMLTextEditable::removeSelectedText(String* value)
{
    size_t start = selectionStartPosition();
    size_t end = selectionEndPosition();
    m_currentCaretPosition = m_selectionAnchor = start;
    if (start == end) {
        return value;
    }
    m_shouldDrawCaret = true;
    StringBuilder sb;
    sb.appendSubString(value, 0, start);
    sb.appendSubString(value, end, value->length());
    return sb.finalize();
}

// Editing collapses the selection to the caret.
void HTMLTextEditable::didEditSelection(size_t oldStart, size_t oldEnd)
{
    m_selectionAnchor = m_currentCaretPosition;
    if (oldStart != m_currentCaretPosition ||
        oldEnd != m_currentCaretPosition) {
        scheduleSelectionChange();
    }
}

// https://html.spec.whatwg.org/multipage/form-control-infrastructure.html#set-the-selection-range
void HTMLTextEditable::setSelection(size_t start, size_t end, bool backward)
{
    start = std::min(start, end);
    size_t oldStart = selectionStartPosition();
    size_t oldEnd = selectionEndPosition();
    bool oldBackward = m_selectionBackward;

    m_selectionBackward = backward;
    m_selectionAnchor = backward ? end : start;
    m_currentCaretPosition = backward ? start : end;
    setNeedsPainting();

    if (start != oldStart || end != oldEnd || backward != oldBackward) {
        Event* e =
            new Event(executionContext(), String::createASCIIString("select"));
        e->setBubbles(true);
        dispatchEventIdleTimeByUA(e);
        scheduleSelectionChange();
    }
}

void HTMLTextEditable::setSelectionRange(uint32_t start, uint32_t end)
{
    setSelectionRange(start, end, String::emptyString);
}

void HTMLTextEditable::setSelectionRange(uint32_t start, uint32_t end,
                                         String* direction)
{
    if (!selectionAPIApplies()) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR);
    }
    String* value = this->value();
    // There is no "none" direction on this platform, so it means "forward".
    setSelection(fromCodeUnitOffset(value, start),
                 fromCodeUnitOffset(value, end), direction->equals("backward"));
}

void HTMLTextEditable::select()
{
    // https://html.spec.whatwg.org/multipage/form-control-infrastructure.html#dom-textarea/input-select
    if (!isEditableType()) {
        return;
    }
    setSelection(0, value()->length(), false);
}

uint32_t HTMLTextEditable::selectionStartOffset()
{
    return toCodeUnitOffset(value(), selectionStartPosition());
}

uint32_t HTMLTextEditable::selectionEndOffset()
{
    return toCodeUnitOffset(value(), selectionEndPosition());
}

String* HTMLTextEditable::selectionDirectionValue()
{
    if (m_selectionBackward) {
        return String::createASCIIString("backward");
    }
    return String::createASCIIString("forward");
}

void HTMLTextEditable::setSelectionStart(Optional<uint32_t> start)
{
    // https://html.spec.whatwg.org/multipage/form-control-infrastructure.html#dom-textarea/input-selectionstart
    uint32_t newStart = start ? start.value() : 0;
    uint32_t end = selectionAPIApplies() ? selectionEndOffset() : 0;
    setSelectionRange(newStart, std::max(end, newStart),
                      selectionDirectionValue());
}

void HTMLTextEditable::setSelectionEnd(Optional<uint32_t> end)
{
    uint32_t start = selectionAPIApplies() ? selectionStartOffset() : 0;
    setSelectionRange(start, end ? end.value() : 0, selectionDirectionValue());
}

void HTMLTextEditable::setSelectionDirection(Optional<String*> direction)
{
    uint32_t start = selectionAPIApplies() ? selectionStartOffset() : 0;
    uint32_t end = selectionAPIApplies() ? selectionEndOffset() : 0;
    setSelectionRange(start, end,
                      direction ? direction.value() : String::emptyString);
}

// A shorter relevant value clips both selection endpoints (HTML form
// control infrastructure, "APIs for the text control selections").
void HTMLTextEditable::clampSelectionToLength(size_t length)
{
    m_currentCaretPosition = std::min(m_currentCaretPosition, length);
    m_selectionAnchor = std::min(m_selectionAnchor, length);
}

// The value setters move the caret to the end, unselecting any text and
// resetting the direction.
void HTMLTextEditable::moveCaretToEndOfValue()
{
    m_currentCaretPosition = m_selectionAnchor = value()->length();
    m_selectionBackward = false;
}

// https://w3c.github.io/selection-api/#scheduling-selectionhange-event
void HTMLTextEditable::scheduleSelectionChange()
{
    if (m_hasScheduledSelectionChange) {
        return;
    }
    m_hasScheduledSelectionChange = true;
    executionContext()->webBase()->messageLoop()->addIdler(
        executionContext()->globalScope(),
        [](size_t, void* data) {
            auto* element = reinterpret_cast<HTMLTextEditable*>(data);
            element->m_hasScheduledSelectionChange = false;
            Event* e = new Event(element->executionContext(),
                                 String::createASCIIString("selectionchange"));
            e->setBubbles(true);
            element->dispatchEventByUA(e);
        },
        this);
}
} // namespace Starfish
