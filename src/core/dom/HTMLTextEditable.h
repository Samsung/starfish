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

#ifndef __StarfishHTMLTextEditable__
#define __StarfishHTMLTextEditable__

#include "core/dom/HTMLFormElement.h"

namespace Starfish {

enum EditStatus { None, PreeditStart, PreeditEnd, Commit };

class HTMLTextEditable : public HTMLFormControl {
    const int CARET_THICKNESS = 2;

public:
    virtual bool isHTMLTextEditable() const override
    {
        return true;
    }

    virtual bool shouldCreateFrameText()
    {
        return true;
    }

    virtual String* visibleValue()
    {
        return m_value;
    }

    virtual bool isEditableType()
    {
        return true;
    }

    virtual LayoutLocation& currentCaretLayoutLocation()
    {
        return m_currentCaretLayoutLocation;
    }

    virtual size_t currentCaretPosition()
    {
        return m_currentCaretPosition;
    }

    virtual bool shouldDrawCaret()
    {
        return m_shouldDrawCaret;
    }

    virtual bool ignoreLineBreaks()
    {
        return false;
    }

    virtual bool shouldUsePlaceholder()
    {
        return false;
    }

    virtual void didStateChanged(int oldState, int newState) override;
    virtual bool handleDefaultEvent(Event* event) override;
    virtual LayoutUnit caretThickness() const;

    bool isMutable()
    {
        return !disabled() && !readonly();
    }

    bool readonly() const;
    String* placeholder();

    void setEditStatus(EditStatus editStatus);
    void resetCurrentContext();

    // https://html.spec.whatwg.org/multipage/form-control-infrastructure.html#textFieldSelection
    // The APIs count UTF-16 code units; the caret and the selection anchor
    // count the value's characters.
    virtual bool selectionAPIApplies()
    {
        return true;
    }
    void select();
    uint32_t selectionStartOffset();
    uint32_t selectionEndOffset();
    String* selectionDirectionValue();
    void setSelectionStart(Optional<uint32_t> start);
    void setSelectionEnd(Optional<uint32_t> end);
    void setSelectionDirection(Optional<String*> direction);
    void setSelectionRange(uint32_t start, uint32_t end);
    void setSelectionRange(uint32_t start, uint32_t end, String* direction);

protected:
    HTMLTextEditable(Document* document, const QualifiedName& qname);

    static inline void fillGCDescriptor(GC_word* desc)
    {
        GC_set_bit(desc,
                   GC_WORD_OFFSET(HTMLTextEditable, m_currentEditingText));
        HTMLFormControl::fillGCDescriptor(desc);
    }

    void consumeLastPreedit();
    void moveCaretToEndOfValue();
    void clampSelectionToLength(size_t length);

    bool m_dirtyValueFlag;
    bool m_shouldDrawCaret;
    bool m_selectionBackward;
    bool m_hasScheduledSelectionChange;
    size_t m_caretBlinkingIntervalId;
    size_t m_currentCaretPosition;
    // The other end of the selection; equal to the caret when collapsed.
    size_t m_selectionAnchor;
    LayoutLocation m_currentCaretLayoutLocation;
    String* m_currentEditingText;
    int32_t m_maxlength;
    EditStatus m_editStatus;
    bool m_havePreedit;
    int m_preeditEndPos;
    int m_preeditStartPos;

private:
    size_t selectionStartPosition();
    size_t selectionEndPosition();
    String* removeSelectedText(String* value);
    void setSelection(size_t start, size_t end, bool backward);
    void didEditSelection(size_t oldStart, size_t oldEnd);
    void scheduleSelectionChange();
};
} // namespace Starfish

#endif
