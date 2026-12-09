/*
 * Copyright (c) 2019-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishExecutionContext__
#define __StarfishExecutionContext__

namespace Starfish {

class GlobalScope;
class ScriptBindingInstance;
class WebBase;
class ServiceWorker;
class ResourceURL;
class String;
class Document;
class WebOrigin;
class ResourceRequest;
class ContentSecurityPolicy;
class Event;
class WebSocket;
class WorkerGlobalScope;
class Worker;

class ExecutionContext : public gc {
public:
    ExecutionContext(GlobalScope* globalScope, ScriptBindingInstance* instance,
                     ResourceURL* uri, String* charSet,
                     void* documentOrWorkerGlobalScope, bool hasDocument);

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

    bool isSecureContext() const
    {
        return m_isSecureContext;
    }
    void setSecureContext(bool secure)
    {
        m_isSecureContext = secure;
    }
    void setSecureContextFromCreationURL(ResourceURL* url);

    bool hasDocument() const
    {
        return m_hasDocument;
    }
    bool hasWorkerGlobalScope() const
    {
        return !m_hasDocument;
    }
#if defined(STARFISH_ENABLE_AUDIO_WORKLET)
    // An AudioWorkletGlobalScope's context: its own realm, with the owner
    // document that hasDocument() reports.
    bool isWorklet() const
    {
        return m_isWorklet;
    }
    void setIsWorklet()
    {
        m_isWorklet = true;
        m_isSecureContext = true;
    }
#endif

    Document* document();

    WorkerGlobalScope* workerGlobalScope();

    GlobalScope* globalScope() const
    {
        return m_globalScope;
    }

    ScriptBindingInstance* scriptBindingInstance() const
    {
        return m_scriptBindingInstance;
    }

    uint64_t createdTick()
    {
        return m_createdTick;
    }

    Starfish* starfish() const;
    WebBase* webBase() const;

    bool allowLocalFileAccess(ResourceURL* url);

    ResourceURL* documentURI() const
    {
        return m_documentURI;
    }
    void setDocumentURI(ResourceURL* newURL)
    {
        m_documentURI = newURL;
    }
    String* urlString();

    String* referrer();
    DEFINE_SETTER(ResourceURL*, referrer, Referrer)

    ResourceURL* baseURL() const;
    DEFINE_SETTER(ResourceURL*, baseURL, BaseURL)

    DEFINE_GETTER_SETTER(String*, characterSet, CharacterSet)
    DEFINE_GETTER_SETTER(WebOrigin*, webOrigin, WebOrigin)

    void addActiveResourceRequests(ResourceRequest* request);
    void removeActiveResourceRequests(ResourceRequest* request);
    void disposeActiveResourceRequests();
#ifdef STARFISH_ENABLE_WEBSOCKET
    void addActiveWebSockets(WebSocket* webSocket);
    void removeActiveWebSockets(WebSocket* webSocket);
    void disposeActiveWebSockets();
#endif
#if defined(STARFISH_ENABLE_WORKER) && !defined(STARFISH_WEBWORKER_HOST)
    void addActiveWorker(Worker* worker);
    void removeActiveWorker(Worker* worker);
    void disposeActiveWorkers();
#endif
    void addPointerInRootSet(void* ptr);
    void removePointerFromRootSet(void* ptr);
    void clearPointerRootMap();
#ifndef NDEBUG
    size_t countPointersInRootSet(void* ptr);
#endif

    DEFINE_GETTER_SETTER(ContentSecurityPolicy*, contentSecurityPolicy,
                         ContentSecurityPolicy)

    void initContentSecurityPolicy(ContentSecurityPolicy* inheritedPolicy);

    void dispatchEventIdleTimeByUA(Event* event);

    bool isContextThread();

private:
    GlobalScope* const m_globalScope;
    void* m_documentOrWorkerGlobalScope;
    bool m_hasDocument;
    bool m_isSecureContext{ false };
#if defined(STARFISH_ENABLE_AUDIO_WORKLET)
    bool m_isWorklet{ false };
#endif
    ScriptBindingInstance* const m_scriptBindingInstance;
    uint64_t m_createdTick;
    ResourceURL* m_documentURI;
    ResourceURL* m_referrer;
    ResourceURL* m_baseURL;
    GCVector<ResourceRequest*> m_activeResourceRequests;
#ifdef STARFISH_ENABLE_WEBSOCKET
    GCVector<WebSocket*> m_activeWebSockets;
#endif
#if defined(STARFISH_ENABLE_WORKER) && !defined(STARFISH_WEBWORKER_HOST)
    // Standalone shared/service hosts omit the Worker binding in
    // build/worker.cmake, so they cannot own dedicated Worker objects.
    // Keep terminating workers rooted until their native threads are joined.
    GCVector<Worker*> m_activeWorkers;
#endif
    GCUnorderedMap<void*, size_t> m_rootMap;
    String* m_characterSet;
    WebOrigin* m_webOrigin;
    ContentSecurityPolicy* m_contentSecurityPolicy;

    static inline void fillGCDescriptor(GC_word* desc)
    {
        GC_set_bit(desc, GC_WORD_OFFSET(ExecutionContext, m_globalScope));
        GC_set_bit(desc, GC_WORD_OFFSET(ExecutionContext,
                                        m_documentOrWorkerGlobalScope));
        GC_set_bit(desc,
                   GC_WORD_OFFSET(ExecutionContext, m_scriptBindingInstance));
        GC_set_bit(desc, GC_WORD_OFFSET(ExecutionContext, m_documentURI));
        GC_set_bit(desc, GC_WORD_OFFSET(ExecutionContext, m_referrer));
        GC_set_bit(desc, GC_WORD_OFFSET(ExecutionContext, m_baseURL));
        GC_set_bit(desc,
                   GC_WORD_OFFSET(ExecutionContext, m_activeResourceRequests));
#ifdef STARFISH_ENABLE_WEBSOCKET
        GC_set_bit(desc, GC_WORD_OFFSET(ExecutionContext, m_activeWebSockets));
#endif
#if defined(STARFISH_ENABLE_WORKER) && !defined(STARFISH_WEBWORKER_HOST)
        GC_set_bit(desc, GC_WORD_OFFSET(ExecutionContext, m_activeWorkers));
#endif
        // we should mark every word of m_rootMap
        // because, we don't know that
        // where pointer of std:pair<Key,Value>* is located in GCUnodrderedMap
        // it depends on how std::unordered_map is implementated
        for (size_t i = 0; i < sizeof(m_rootMap); i += sizeof(size_t)) {
            GC_set_bit(desc, GC_WORD_OFFSET(ExecutionContext, m_rootMap) +
                                 (i / sizeof(size_t)));
        }
        GC_set_bit(desc, GC_WORD_OFFSET(ExecutionContext, m_characterSet));
        GC_set_bit(desc, GC_WORD_OFFSET(ExecutionContext, m_webOrigin));
        GC_set_bit(desc,
                   GC_WORD_OFFSET(ExecutionContext, m_contentSecurityPolicy));
#ifdef STARFISH_ENABLE_SERVICE_WORKER
        GC_set_bit(desc,
                   GC_WORD_OFFSET(ExecutionContext, m_activeServiceWorker));
#endif
    }

#ifdef STARFISH_ENABLE_SERVICE_WORKER
public:
    NULLABLE ServiceWorker* activeServiceWorker() const;
    void setActiveServiceWorker(ServiceWorker* serviceWorker);

private:
    // TODO: We assume there is only one service worker per execution context.
    // We should use a map if multiple sw needs to be supported.
    // e.g) GCUnorderedMap<std::string, ServiceWorker*> m_mapServiceWorker;
    // map<scriptURL, ServiceWorker*>
    ServiceWorker* m_activeServiceWorker{ nullptr };
#endif /* STARFISH_ENABLE_SERVICE_WORKER */
};
} // namespace Starfish

#endif
