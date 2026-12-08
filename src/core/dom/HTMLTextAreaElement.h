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

#ifndef __StarfishHTMLTextAreaElement__
#define __StarfishHTMLTextAreaElement__

#include "core/dom/HTMLTextEditable.h"

namespace Starfish {

class HTMLTextAreaElement : public HTMLTextEditable {
public:
    HTMLTextAreaElement(Document* document, const QualifiedName& qname);

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

    void init(ScriptBindingInstance* instance, void* domObjectPointer) override;
    void didNodeInserted(Node* parent, Node* newChild) override;
    void didAttributeChanged(QualifiedName name, Optional<String*> old,
                             String* val, bool attributeCreated,
                             bool attributeRemoved) override;
    virtual void styleForPresentationAttribute(
        CSSStyleValuePairVectorHolder& cssValues,
        MatchedStyleRules<>& matchedRules,
        Optional<const MutablePropertyValueList*> cssCustomValues) override;
    virtual void reset() override;
    bool supportsFocus() override;
    bool isHTMLTextAreaElement() const override;
    bool isPlaceholderVisible() override;

    Node* clone() override;
    String* type() override;
    String* value() override;

    String* apiValue();
    void setApiValue(String* value);

    uint32_t selectionStart()
    {
        return selectionStartOffset();
    }
    uint32_t selectionEnd()
    {
        return selectionEndOffset();
    }
    String* selectionDirection()
    {
        return selectionDirectionValue();
    }

    String* defaultValue();
    void setDefaultValue(String* value);

    int textLength();

    uint32_t cols();
    void setCols(uint32_t value);

    uint32_t rows();
    void setRows(uint32_t value);

    virtual bool isListedElement() override
    {
        return true;
    }

    virtual bool isResettableElement() override
    {
        return true;
    }
};
} // namespace Starfish

#endif
