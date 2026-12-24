/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd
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

#include "StarfishConfig.h"
#include "core/dom/DOMException.h"
#include "core/dom/WebOrigin.h"
#include "core/dom/ExecutionContext.h"
#include "platform/loader/ResourceURL.h"
#include "core/modules/serviceworker/ServiceWorkerData.h"
#include "core/modules/serviceworker/ServiceWorkerRegistrationData.h"
#include "core/modules/serviceworker/util/ParallelTask.h"
#include "core/modules/serviceworker/host/WindowClient.h"
#include "core/modules/serviceworker/host/Clients.h"
#include "core/modules/serviceworker/host/ServiceWorkerAgent.h"
#include "core/modules/serviceworker/host/ServiceWorkerGlobalScope.h"
#include "core/modules/serviceworker/host/ServiceWorkerHostJobHandler.h"
#include "core/modules/serviceworker/host/ServiceWorkerServer.h"

#include <EscargotPublic.h>

namespace Starfish {

static ServiceWorkerHostJobHandler* jobHandler()
{
    return ServiceWorkerAgent::instance()->serviceWorkerServer()->jobHandler();
}

static bool isSameOrigin(ServiceWorkerGlobalScope* globalScope, String* url)
{
    auto origin = WebOrigin::createDocumentOrigin(new ResourceURL(url));
    return origin->isSameOrigin(globalScope->executionContext()->webOrigin());
}

static Client* createClient(ServiceWorkerGlobalScope* globalScope,
                            ServiceWorkerClientId id,
                            ServiceWorkerClientEntry* entry)
{
    return entry->isWorker ? new Client(globalScope, id, entry)
                           : new WindowClient(globalScope, id);
}

Clients::Clients(ServiceWorkerGlobalScope* globalScope)
    : ScriptWrappable(this)
    , m_globalScope(globalScope)
{
}

ScriptBindingInstance* Clients::scriptBindingInstance()
{
    return m_globalScope->scriptBindingInstance();
}

Promise* Clients::get(String* id)
{
    // https://w3c.github.io/ServiceWorker/#clients-get
    class GetTask : public IdleTask {
    public:
        GetTask(ServiceWorkerGlobalScope* globalScope, Promise* promise,
                String* id)
            : IdleTask(globalScope)
            , m_promise(promise)
            , m_id(id)
        {
        }
        void run() override
        {
            auto global = static_cast<ServiceWorkerGlobalScope*>(globalScope());
            for (const auto& client : jobHandler()->clients()) {
                std::string id = client.first.toString();
                if (!m_id->equals(id.data(), id.size()) ||
                    !isSameOrigin(global, client.second->url)) {
                    continue;
                }
                m_promise->fulfill(
                    createClient(global, client.first, client.second)
                        ->scriptValue());
                return;
            }
            m_promise->fulfill(scriptUndefined());
        }

    private:
        Promise* m_promise;
        String* m_id;
    };
    // 1. Let promise be a new promise.
    auto promise = new Promise(scriptBindingInstance());
    // 2. Run these substeps in parallel: ... resolve promise in a task.
    IdleTask::queue(new GetTask(m_globalScope, promise, id));
    // 3. Return promise.
    return promise;
}

Promise* Clients::matchAll()
{
    ClientQueryOptions options;
    return matchAll(options);
}

Promise* Clients::matchAll(ClientQueryOptions& options)
{
    // https://w3c.github.io/ServiceWorker/#clients-matchall
    class MatchAllTask : public IdleTask {
    public:
        MatchAllTask(ServiceWorkerGlobalScope* globalScope, Promise* promise,
                     bool includeUncontrolled, bool includeWindows,
                     bool includeWorkers)
            : IdleTask(globalScope)
            , m_promise(promise)
            , m_includeUncontrolled(includeUncontrolled)
            , m_includeWindows(includeWindows)
            , m_includeWorkers(includeWorkers)
        {
        }
        void run() override
        {
            auto global = static_cast<ServiceWorkerGlobalScope*>(globalScope());
            auto handler = jobHandler();
            auto registrationId = global->serviceWorkerData()->registrationId;
            // 2.1. Let targetClients be a new list.
            GCVector<std::pair<ServiceWorkerClientEntry*, Client*>> matched;
            // 2.2. For each service worker client client ...
            //      whose origin is the same as the associated service
            //      worker's origin:
            for (const auto& client : handler->clients()) {
                // 2.2.1. If client's execution ready flag is unset, continue.
                if (client.second->isReserved) {
                    continue;
                }
                if (client.second->isWorker ? !m_includeWorkers
                                            : !m_includeWindows) {
                    continue;
                }
                if (!isSameOrigin(global, client.second->url)) {
                    continue;
                }
                // 2.2.2. If options["includeUncontrolled"] is false, and if
                // client's active service worker is not the associated
                // service worker, continue.
                if (!m_includeUncontrolled &&
                    handler->controllingRegistrationId(client.first) !=
                        registrationId) {
                    continue;
                }
                matched.push_back(std::make_pair(
                    client.second,
                    createClient(global, client.first, client.second)));
            }
            // 2.5.4. Sort clientObjects such that WindowClients that have been
            // focused come first, the most recently focused one first, and the
            // others follow in the order they were created.
            typedef std::pair<ServiceWorkerClientEntry*, Client*> Match;
            std::sort(matched.begin(), matched.end(),
                      [](const Match& a, const Match& b) {
                          if (a.first->focusOrder != b.first->focusOrder) {
                              return a.first->focusOrder > b.first->focusOrder;
                          }
                          return a.first->creationOrder <
                                 b.first->creationOrder;
                      });
            GCVector<ScriptValue> matchedClients;
            for (const auto& match : matched) {
                matchedClients.push_back(match.second->scriptValue());
            }
            // 2.5.5. Resolve promise with a new frozen array of
            // clientObjects in promise's relevant Realm.
            Optional<ScriptValue> error;
            ScriptValue array = evaluateScript(
                global->scriptBindingInstance(),
                [](ScriptExecutionState state, void* data) -> ScriptValue {
                    auto* clients = static_cast<GCVector<ScriptValue>*>(data);
                    ScriptValue array = createScriptArray(
                        state, clients->data(), clients->size());
                    freezeArray(state, array->asObject()->asArrayObject());
                    return array;
                },
                &matchedClients, error);
            if (error) {
                m_promise->reject(error.value());
                return;
            }
            m_promise->fulfill(array);
        }

    private:
        Promise* m_promise;
        bool m_includeUncontrolled;
        bool m_includeWindows;
        bool m_includeWorkers;
    };
    // 1. Let promise be a new promise.
    auto promise = new Promise(scriptBindingInstance());
    // Shared workers are not tracked, so "sharedworker" matches nothing.
    String* type = options.type();
    bool includeWindows = type->equals("window") || type->equals("all");
    bool includeWorkers = type->equals("worker") || type->equals("all");
    // 2. Run the following steps in parallel: ... resolve in a task.
    IdleTask::queue(new MatchAllTask(m_globalScope, promise,
                                     options.includeUncontrolled(),
                                     includeWindows, includeWorkers));
    // 3. Return promise.
    return promise;
}

Promise* Clients::claim()
{
    // https://w3c.github.io/ServiceWorker/#clients-claim
    // 2. Let promise be a new promise.
    auto promise = new Promise(scriptBindingInstance());
    auto handler = jobHandler();
    auto worker = m_globalScope->serviceWorkerData();
    auto registration = handler->getRegistration(worker->registrationId);
    // 1. If the service worker is not an active worker, return a promise
    //    rejected with an "InvalidStateError" DOMException.
    if (!registration || registration->activeWorker() != worker) {
        promise->reject(
            (new DOMException(m_globalScope->executionContext(),
                              DOMException::INVALID_STATE_ERR,
                              "The service worker is not an active worker"))
                ->scriptValue());
        return promise;
    }
    // 3. Run the following substeps in parallel:
    class ClaimTask : public IdleTask {
    public:
        ClaimTask(ServiceWorkerGlobalScope* globalScope, Promise* promise,
                  ServiceWorkerRegistrationData* registration)
            : IdleTask(globalScope)
            , m_promise(promise)
            , m_registration(registration)
        {
        }
        void run() override
        {
            auto global = static_cast<ServiceWorkerGlobalScope*>(globalScope());
            auto handler = jobHandler();
            // 3.1. For each service worker client client whose origin is the
            // same as the service worker's origin:
            for (const auto& client : handler->clients()) {
                // 3.1.1. If client's execution ready flag is unset, continue.
                if (client.second->isReserved ||
                    !isSameOrigin(global, client.second->url)) {
                    continue;
                }
                // 3.1.4. Let registration be the result of running Match
                // Service Worker Registration given client's URL.
                // 3.1.5. If registration is not the service worker's
                // containing service worker registration, continue.
                if (!client.second->url->startsWith(m_registration->scope)) {
                    continue;
                }
                // 3.1.6. If client's active service worker is not the
                // service worker, then: set it and notify the client.
                handler->claim(client.first, m_registration);
            }
            // 3.2. Resolve promise with undefined.
            m_promise->fulfill(scriptUndefined());
        }

    private:
        Promise* m_promise;
        ServiceWorkerRegistrationData* m_registration;
    };
    IdleTask::queue(new ClaimTask(m_globalScope, promise, registration));
    // 4. Return promise.
    return promise;
}

} // namespace Starfish

#endif
