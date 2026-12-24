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

#ifndef __StarfishHTMLDocumentBuilderElement__
#define __StarfishHTMLDocumentBuilderElement__

#include "core/dom/builder/DocumentBuilder.h"

namespace Starfish {

class Window;
class Resource;
class HTMLParser;
class FormDataSetItem;

class HTMLDocumentBuilder : public DocumentBuilder {
    friend class HTMLResourceClient;

public:
    HTMLDocumentBuilder(Document* document)
        : DocumentBuilder(document)
        , m_parser(nullptr)
        , m_resource(nullptr)
    {
    }

    virtual void build(ResourceURL* url, ReferrerURL* referrerURL,
                       HistoryManagerAction type);
    virtual void build(String* str);
    virtual void resume();
    void openFunctionExplicitCalled();
    void parseSource(String* source);

    virtual bool isHTMLDocumentBuilder()
    {
        return true;
    }

    HTMLParser* parser()
    {
        return m_parser;
    }

    Resource* resource() const
    {
        return m_resource;
    }

protected:
    HTMLParser* m_parser;
    Resource* m_resource;

private:
    String* encodeFormDataSet(GCVector<FormDataSetItem*>* formDataSet,
                              String* formEnctype);
};
} // namespace Starfish

#endif
