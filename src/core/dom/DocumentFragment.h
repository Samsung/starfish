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

#ifndef __StarfishDocumentFragment__
#define __StarfishDocumentFragment__

#include "core/dom/Node.h"

namespace Starfish {

class DocumentFragment : public Node {
public:
    DocumentFragment(Document* document)
        : Node(document)
    {
    }

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(DocumentFragment);

    /* 4.4 Interface Node */
    virtual NodeType nodeType() const override
    {
        return Node::NodeType::DOCUMENT_FRAGMENT_NODE;
    }

    virtual String* nodeName() override;

    virtual Node* clone() override;

    Element* getElementById(String* id);

    // Whether this holds the contents of a template element, which are inert.
    DEFINE_GETTER_SETTER(bool, isTemplateContents, IsTemplateContents);

protected:
    static inline void fillGCDescriptor(GC_word* desc)
    {
        Node::fillGCDescriptor(desc);
    }

private:
    bool m_isTemplateContents{ false };
};
} // namespace Starfish

#endif
