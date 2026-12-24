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

#if defined(STARFISH_ENABLE_WORKER) && !defined(__StarfishWorkerGlobalScope__)
#define __StarfishWorkerGlobalScope__

#include "core/dom/EventTarget.h"
#include "core/page/GlobalScope.h"
#include "core/fetch/Fetch.h"
#include "core/extra/Performance.h"
#include "core/modules/crypto/Crypto.h"
#include "core/modules/worker/WorkerType.h"
#include "core/page/WindowOrWorkerGlobalScope.h"

namespace Starfish {

class WebWorker;
class WorkerScriptController;
class WorkerLocation;
class WorkerNavigator;
class ErrorEventInit;
class ResourceURL;
class IDBFactory;

typedef void (*TimerHandler)(void* data);

class FontSelector;
class FetchEventHandler;

class WorkerGlobalScope : public EventTarget, public GlobalScope {
public:
    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(WorkerGlobalScope);

    virtual void initJavaScriptGlobalBinding(
        ScriptExecutionState state,
        ScriptBindingInstance* scriptBindingInstance) = 0;

    DedicatedWorkerGlobalScope* asDedicatedWorkerGlobalScope();

    ExecutionContext* executionContext() const override
    {
        return m_executionContext;
    }

    WebWorker* webWorker()
    {
        return m_webWorker;
    }

    WorkerScriptController* workerScriptController()
    {
        return m_workerScriptController;
    }

    WorkerGlobalScope* self()
    {
        return this;
    }

    WorkerLocation* location()
    {
        return m_workerLocation;
    }

    WorkerNavigator* navigator()
    {
        return m_workerNavigator;
    }

    Crypto* crypto()
    {
        if (!m_crypto) {
            m_crypto = Crypto::create(executionContext());
        }
        return m_crypto;
    }

    bool isClosing() const
    {
        return m_closing;
    }

#if defined(STARFISH_ENABLE_SERVICE_WORKER) && \
    defined(STARFISH_WEBWORKER_NOT_HOST)
    // Empty if no service worker controls this worker.
    DEFINE_GETTER_SETTER(Optional<FetchEventHandler*>, fetchEventHandler,
                         FetchEventHandler);
#endif

    ScriptBindingInstance* scriptBindingInstance() override
    {
        return m_scriptBindingInstance;
    }

    // Returns whether the event was not canceled, i.e. the error not handled.
    virtual bool dispatchErrorEvent(ErrorEventInit& errorInfo);

    bool terminate();

    virtual void dispose();

    uint32_t setTimeout(TimerHandler handler, int32_t delay, void* data);
    void clearTimeout(int32_t id);
    uint32_t setInterval(TimerHandler handler, int32_t delay, void* data);
    void clearInterval(int32_t id);

    void importScript(ResourceURL* url);
    void importModuleScript(ResourceURL* url);
    void importScripts(GCVector<String*>& urls);

    bool loadMainScript(WorkerType type = WorkerType::Classic);

    // Blob-URL workers evaluate a source captured on the page thread
    // instead of fetching the (unreachable) blob: URL.
    void setInlineMainScript(const std::string& source)
    {
        m_inlineMainScript = String::fromUTF8(source.data(), source.size());
    }

    Promise* fetch(RequestInfo& input);
    Promise* fetch(RequestInfo& input, RequestInit& init);

    String* btoa(ExecutionContext* executionContext, String* data);
    String* atob(ExecutionContext* executionContext, String* data);

    void queueMicrotask(ExecutionContext* executionContext,
                        ScriptObject callback);

    ScriptValue structuredClone(ExecutionContext* executionContext,
                                ScriptValue value);
    ScriptValue structuredClone(ExecutionContext* executionContext,
                                ScriptValue value,
                                StructuredSerializeOptions options);

#ifdef STARFISH_ENABLE_CANVAS
    Promise* createImageBitmap(
        ExecutionContext* executionContext, ImageBitmapSource image,
        ImageBitmapOptions options = ImageBitmapOptions());
    Promise* createImageBitmap(
        ExecutionContext* executionContext, ImageBitmapSource image, int32_t sx,
        int32_t sy, int32_t sw, int32_t sh,
        ImageBitmapOptions options = ImageBitmapOptions());
#endif

    Performance* performance();

    CustomStorage* workerStorage();
    void initCacheStorage();

#if defined(STARFISH_ENABLE_IDB)
    IDBFactory* indexedDB();
#endif

#define VIRTUAL
#define OVERRIDE
    DECLARE_EVENT_LISTENER(error);
#undef VIRTUAL
#undef OVERRIDE

protected:
    WorkerGlobalScope(WebWorker* webWorker);
#ifdef STARFISH_ENABLE_CANVAS
    Optional<FontSelector*> m_canvasFonts;

public:
    FontSelector* canvasFonts();

protected:
#endif

    WebWorker* m_webWorker;
    ScriptBindingInstance* m_scriptBindingInstance{ nullptr };
    ExecutionContext* m_executionContext{ nullptr };
    WorkerScriptController* m_workerScriptController{ nullptr };
    WorkerLocation* m_workerLocation{ nullptr };
    WorkerNavigator* m_workerNavigator{ nullptr };
    Crypto* m_crypto{ nullptr };
    std::atomic_bool m_closing;
    WorkerType m_type{ WorkerType::Classic };
    String* m_inlineMainScript{ nullptr };
#if defined(STARFISH_ENABLE_SERVICE_WORKER) && \
    defined(STARFISH_WEBWORKER_NOT_HOST)
    Optional<FetchEventHandler*> m_fetchEventHandler;
#endif

#if defined(STARFISH_ENABLE_IDB)
    IDBFactory* m_idbFactory{ nullptr };
#endif

    static inline void fillGCDescriptor(GC_word* desc)
    {
        GC_set_bit(desc, GC_WORD_OFFSET(WorkerGlobalScope,
                                        m_object)); // ScriptWrappable
        GC_set_bit(desc, GC_WORD_OFFSET(WorkerGlobalScope,
                                        m_eventListeners)); // EventTarget
#ifdef STARFISH_ENABLE_CANVAS
        GC_set_bit(desc, GC_WORD_OFFSET(WorkerGlobalScope, m_canvasFonts));
#endif
        GC_set_bit(desc, GC_WORD_OFFSET(WorkerGlobalScope, m_webWorker));
        GC_set_bit(desc,
                   GC_WORD_OFFSET(WorkerGlobalScope, m_scriptBindingInstance));
        GC_set_bit(desc, GC_WORD_OFFSET(WorkerGlobalScope, m_executionContext));
        GC_set_bit(desc,
                   GC_WORD_OFFSET(WorkerGlobalScope, m_workerScriptController));
        GC_set_bit(desc, GC_WORD_OFFSET(WorkerGlobalScope, m_workerLocation));
        GC_set_bit(desc, GC_WORD_OFFSET(WorkerGlobalScope, m_workerNavigator));
        GC_set_bit(desc, GC_WORD_OFFSET(WorkerGlobalScope, m_crypto));
        GC_set_bit(desc, GC_WORD_OFFSET(WorkerGlobalScope, m_inlineMainScript));
#if defined(STARFISH_ENABLE_SERVICE_WORKER) && \
    defined(STARFISH_WEBWORKER_NOT_HOST)
        GC_set_bit(desc,
                   GC_WORD_OFFSET(WorkerGlobalScope, m_fetchEventHandler));
#endif
#if defined(STARFISH_ENABLE_IDB)
        GC_set_bit(desc, GC_WORD_OFFSET(WorkerGlobalScope, m_idbFactory));
#endif
    }

    void initGlobalScope(ResourceURL* url, String* charSet);

private:
};
} // namespace Starfish

#endif
