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

#if defined(STARFISH_ENABLE_SERVICE_WORKER) && defined(STARFISH_WEBWORKER_HOST)

#include <EscargotPublic.h>

#include "StarfishConfig.h"
#include "binding/ScriptBindingInstance.h"
#include "binding/ScriptBindingWorkerInstance.h"
#include "core/modules/worker/WebWorker.h"
#include "core/util/debug/Trace.h"
#include "core/modules/serviceworker/host/ServiceWorkerScriptController.h"
#include "core/modules/serviceworker/host/ServiceWorkerGlobalScope.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/modules/serviceworker/util/ParallelTask.h"
#include "core/modules/serviceworker/ServiceWorker.h"
#include "binding/ScriptWrappable.h"
#include "core/modules/serviceworker/host/ServiceWorkerServer.h"
#include "core/modules/serviceworker/host/ServiceWorkerAgent.h"
#include "core/modules/serviceworker/host/ServiceWorkerHostJobHandler.h"
#include "core/modules/serviceworker/host/ExtendableEvent.h"

#include "Starfish.h"
#include "core/storage/StorageNamespace.h"
#include "core/modules/serviceworker/cache/CustomStorage.h"
#include "core/modules/serviceworker/cache/CachePolyfillLoader.h"
#include "core/modules/serviceworker/host/Internal.h"
#include "core/modules/serviceworker/host/Clients.h"
#include "core/modules/serviceworker/ServiceWorker.h"
#include "core/modules/serviceworker/ServiceWorkerContainer.h"
#include "core/modules/serviceworker/ServiceWorkerRegistration.h"

namespace Starfish {

ServiceWorkerGlobalScope::ServiceWorkerGlobalScope(WebWorker* webWorker,
                                                   ResourceURL* url,
                                                   String* charSet)
    : WorkerGlobalScope(webWorker)
{
    TRACE_SCOPE(HOST);
    STARFISH_ASSERT(webWorker != nullptr);
    STARFISH_ASSERT(url != nullptr);
    STARFISH_ASSERT(charSet != nullptr);

    m_scriptBindingInstance =
        new ScriptBindingWorkerInstance<ServiceWorkerGlobalScope>(
            webWorker->scriptEngineInstance(), this);

    initGlobalScope(url, charSet);
    initCacheStorage();

    ServiceWorkerHostJobHandler* jobHander =
        ServiceWorkerAgent::instance()->serviceWorkerServer()->jobHandler();
    m_workerScriptController = new ServiceWorkerScriptController(
        m_executionContext, jobHander->registrationStore());

    m_internal = new Internal(this, m_scriptBindingInstance);
    m_internal->setUrl(url);
}

CustomStorage* ServiceWorkerGlobalScope::workerStorage()
{
    TRACE_SCOPE(HOST);
    auto storageInternal = m_localStorageNamespace->storageInternal(
        m_executionContext->webOrigin());
    return new CustomStorage(m_scriptBindingInstance, storageInternal);
}

void ServiceWorkerGlobalScope::initCacheStorage()
{
    TRACE_SCOPE(HOST);

    if (!CachePolyfillLoader::load(m_workerScriptController)) {
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        return;
    }

    // shortcut: the page process writes the same file; across the two
    // processes the last writer wins. Upgrade with a merge before write or
    // a file lock if pages and service workers must both persist.
    m_localStorageNamespace = m_webWorker->starfish()->localStorageNamespace();
}

Internal* ServiceWorkerGlobalScope::internal()
{
    return m_internal;
}

DEFINE_EVENT_LISTENER(ServiceWorkerGlobalScope, install);
DEFINE_EVENT_LISTENER(ServiceWorkerGlobalScope, activate);
DEFINE_EVENT_LISTENER(ServiceWorkerGlobalScope, fetch);
DEFINE_EVENT_LISTENER(ServiceWorkerGlobalScope, message);
DEFINE_EVENT_LISTENER(ServiceWorkerGlobalScope, messageerror);

Clients* ServiceWorkerGlobalScope::clients()
{
    // https://w3c.github.io/ServiceWorker/#dom-serviceworkerglobalscope-clients
    // [SameObject]
    if (!m_clients) {
        m_clients = new Clients(this);
    }
    return m_clients;
}

ServiceWorkerContainer* ServiceWorkerGlobalScope::ensureContainer()
{
    if (!m_container) {
        m_container = new ServiceWorkerContainer(m_executionContext);
    }
    return m_container;
}

ServiceWorker* ServiceWorkerGlobalScope::serviceWorkerObject(
    ServiceWorkerData* worker)
{
    return ensureContainer()->serviceWorkerObject(worker);
}

ServiceWorker* ServiceWorkerGlobalScope::serviceWorker()
{
    // https://w3c.github.io/ServiceWorker/#dom-serviceworkerglobalscope-serviceworker
    // Return the result of getting the service worker object that represents
    // this's service worker in this's relevant settings object.
    return ensureContainer()->serviceWorkerObject(m_serviceWorker);
}

ServiceWorkerRegistration* ServiceWorkerGlobalScope::registration()
{
    // https://w3c.github.io/ServiceWorker/#service-worker-global-scope-registration
    // Return the result of getting the service worker registration object
    // representing this's service worker's containing registration.
    auto registration = ServiceWorkerAgent::instance()
                            ->serviceWorkerServer()
                            ->jobHandler()
                            ->getRegistration(m_serviceWorker->registrationId);
    if (!registration) {
        // Cleared while the worker still runs; the object map keeps the object
        // if script has asked for it before.
        registration = new ServiceWorkerRegistrationData();
        registration->id = m_serviceWorker->registrationId;
        registration->scope = m_serviceWorker->scopeURL;
    }
    return ensureContainer()->registrationObject(registration);
}

void ServiceWorkerGlobalScope::setServiceWorkerData(
    ServiceWorkerData* serviceWorker)
{
    TRACE_SCOPE(HOST);
    m_serviceWorker = serviceWorker;
}

ServiceWorkerScriptController*
ServiceWorkerGlobalScope::serviceWorkerScriptController()
{
    return reinterpret_cast<ServiceWorkerScriptController*>(
        m_workerScriptController);
}

Promise* ServiceWorkerGlobalScope::skipWaiting()
{
    TRACE_SCOPE(HOST);
    // Note: The skipWaiting() method allows this service worker to progress
    // from the registration's waiting position to active even while service
    // worker clients are using the registration.

    // https://www.w3.org/TR/service-workers/#dom-serviceworkerglobalscope-skipwaiting
    // The skipWaiting() method steps are:
    // 1. Let promise be a new promise.
    Promise* promise = new Promise(m_scriptBindingInstance);

    // 2. Run the following substeps in parallel:
    class SkipWaitingTask : public IdleTask {
    public:
        SkipWaitingTask(ServiceWorkerGlobalScope* s, Promise* p)
            : IdleTask(s)
            , promise_(p)
        {
        }

        void run() override
        {
            TRACE_SCOPE(HOST);
            // TODO: use this serviceWorker
            // auto serviceWorkerRef = globalScope_->serviceWorker();
            ServiceWorkerData* serviceWorker =
                static_cast<ServiceWorkerGlobalScope*>(globalScope())
                    ->serviceWorkerData();

            STARFISH_ASSERT(serviceWorker != nullptr);

            // 2-1. Set service worker's skip waiting flag.
            serviceWorker->setSkipWaiting(true);

            // 2-2. Invoke Try Activate with service worker's containing
            // service worker registration.
            ServiceWorkerHostJobHandler* jobHander =
                ServiceWorkerAgent::instance()
                    ->serviceWorkerServer()
                    ->jobHandler();

            ServiceWorkerRegistrationData* registration =
                jobHander->getRegistration(serviceWorker->registrationId);
            STARFISH_ASSERT(registration != nullptr);

            jobHander->tryActivate(registration);

            // 2-3. Resolve promise with undefined.
            promise_->fulfill(scriptUndefined());
        }

    private:
        Promise* promise_{ nullptr };
    };

    IdleTask::queue(new SkipWaitingTask(this, promise));

    // 3. Return promise.
    return promise;
}

void* ServiceWorkerGlobalScope::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(ServiceWorkerGlobalScope));
    bool& typeInited = GCDescriptorCache<ServiceWorkerGlobalScope>::inited;
    GC_descr& descr = GCDescriptorCache<ServiceWorkerGlobalScope>::descr;
    if (typeInited == false) {
        GC_word desc[GC_BITMAP_SIZE(ServiceWorkerGlobalScope)] = { 0 };
        ServiceWorkerGlobalScope::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(ServiceWorkerGlobalScope));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}
} // namespace Starfish

#endif /* STARFISH_WEBWORKER_HOST */
