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

#ifndef __StarfishHTMLScriptElement__
#define __StarfishHTMLScriptElement__

#include "core/dom/HTMLElement.h"

namespace Starfish {

class HTMLScriptElement : public HTMLElement {
    friend class ScriptDownloadClient;
    friend class DeferredScriptDownloadClient;

public:
    HTMLScriptElement(Document* document, const QualifiedName& qname)
        : HTMLElement(document, qname)
        , m_isAlreadyStarted(false)
        , m_isParserInserted(false)
        , m_didScriptExecuted(false)
        , m_shouldResumeParsing(false)
        , m_didModuleLoadOrErrorEventFired(false)
        , m_nonce(nullptr)
    {
#ifdef STARFISH_TC_COVERAGE
        STARFISH_LOG_INFO("+++tag:script");
#endif
    }

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(HTMLScriptElement);

    /* Other methods (not in DOM API) */

    String* src();
    void setSrc(String* src);

    String* type();
    static bool supports(String* type);
    void setType(String* type);

    String* charset();
    void setCharset(String* charset);

    Optional<String*> crossOrigin();
    void setCrossOrigin(Optional<String*> crossOrigin);

    String* text();
    void setText(String* s);

    bool async();
    void setAsync(bool b);

    bool defer();
    void setDefer(bool b);

    bool isModule();
    bool isImportMap();

    String* nonce() const;
    void setNonce(String* str);

    bool shouldResumeParsing()
    {
        return m_shouldResumeParsing;
    }
    void setShouldResumeParsing(bool b)
    {
        m_shouldResumeParsing = b;
    }

    virtual void didCharacterDataModified(String* before,
                                          String* after) override;
    virtual void didNodeInserted(Node* parent, Node* newChild) override;
    virtual void didAttributeChanged(QualifiedName name, Optional<String*> old,
                                     String* value, bool attributeCreated,
                                     bool attributeRemoved) override;

    virtual void didNodeInsertedToDocumentTree() override;
    virtual Node* clone() override;
    void markParserInserted()
    {
        m_isParserInserted = true;
    }
    void clearParserInserted()
    {
        m_isParserInserted = false;
    }
    void clearAlreadyStarted()
    {
        m_isAlreadyStarted = false;
    }
    bool didScriptExecuted()
    {
        return m_didScriptExecuted;
    }
    bool executeScript(bool forceSync = false, bool inParser = false);
    bool executeScriptImpl(bool forceSync, bool inParser);
    void markScriptExecuted()
    {
        m_isAlreadyStarted = true;
        m_didScriptExecuted = true;
    }

    bool isValidClassicScriptType();
    bool isValidScriptType();
    bool isEventForSupported();

    bool blockForNoModule();

    bool didModuleLoadOrErrorEventFired()
    {
        return m_didModuleLoadOrErrorEventFired;
    }

    void markModuleLoadOrErrorEventFired()
    {
        m_didModuleLoadOrErrorEventFired = true;
    }

    static void requestDynamicImportedModule(ExecutionContext* executionContext,
                                             ResourceURL* targetURL,
                                             Promise* promise);

protected:
    bool m_isAlreadyStarted : 1;
    bool m_isParserInserted : 1;
    bool m_didScriptExecuted : 1;
    bool m_shouldResumeParsing : 1;
    bool m_didModuleLoadOrErrorEventFired : 1;
    Optional<String*> m_nonce;
};
} // namespace Starfish

#endif
