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

#ifndef __StarfishHTMLButtonElement__
#define __StarfishHTMLButtonElement__

#include "core/dom/HTMLFormElement.h"

namespace Starfish {

class HTMLButtonElement : public HTMLFormControl {
public:
    HTMLButtonElement(Document* document, const QualifiedName& qname);

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    virtual bool isHTMLButtonElement() const override;

    // 4.10.6 Interface Button
    String* type() override;
    String* value() override;
    void setValue(String* value) override;

    // Other methods
    bool handleDefaultEvent(Event* event) override;

    virtual bool isListedElement() override
    {
        return true;
    }

    virtual bool isResettableElement() override
    {
        return false;
    }

    bool supportsFocus() override
    {
        return true;
    }
};
} // namespace Starfish

#endif
