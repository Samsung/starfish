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

#ifdef STARFISH_ENABLE_SERVICE_WORKER
#include "StarfishConfig.h"
#include "Starfish.h"
#include "core/page/GlobalScope.h"

#include "core/dom/ExecutionContext.h"
#include "core/dom/WebOrigin.h"

#include "core/modules/worker/WorkerConfig.h"
#include "core/modules/serviceworker/notification/NotificationJob.h"

#include "core/modules/serviceworker/ServiceWorkerRegistrationData.h"
#include "core/modules/serviceworker/NavigationPreloadManager.h"
#include "core/modules/serviceworker/ServiceWorkerRegistration.h"
#include "core/modules/serviceworker/client/FetchEventHandler.h"
#include "core/modules/serviceworker/client/ServiceWorkerProcessManager.h"
#include "core/modules/serviceworker/ServiceWorkerContainer.h"
#include "core/dom/Document.h"
#include "core/page/Window.h"
#include "core/page/Navigator.h"
#include "core/dom/DOMException.h"
#if defined(STARFISH_WEBWORKER_HOST)
#include "core/modules/serviceworker/host/ServiceWorkerGlobalScope.h"
#endif

namespace Starfish {

// DEFINE_EVENT_LISTENER(ServiceWorkerRegistration, updatefound);

EventListener* ServiceWorkerRegistration::onupdatefound()
{
    TRACE_SCOPE(SWCWORKER);
    QualifiedName attr = staticStrings()->m_updatefound;

    return attributeEventListener(attr);
}

void ServiceWorkerRegistration::setOnupdatefound(EventListener* onupdatefound)
{
    TRACE_SCOPE(SWCWORKER);
    QualifiedName attr = staticStrings()->m_updatefound;

    if (onupdatefound) {
        setAttributeEventListener(attr, onupdatefound);
    } else {
        clearAttributeEventListener(attr);
    }
}

ServiceWorkerRegistration::ServiceWorkerRegistration(
    ExecutionContext* executionContext, ServiceWorkerJobClientInterface* client)
    : EventTarget()
    , m_executionContext(executionContext)
    , m_installingWorker(nullptr)
    , m_waitingWorker(nullptr)
    , m_activeWorker(nullptr)
    , m_data(new ServiceWorkerRegistrationData())
    , m_jobClient(client)
    , m_pushManager(new PushManager(executionContext, this))
{
    STARFISH_ASSERT(m_data != nullptr);
}

ExecutionContext* ServiceWorkerRegistration::executionContext() const
{
    return m_executionContext;
}

void ServiceWorkerRegistration::updateRegistrationState(
    ServiceWorkerRegistrationState state, ServiceWorker* serviceWorker)
{
    TRACE_SCOPE(SVCWORKER, toUnderlyingType(state));
    switch (state) {
    case ServiceWorkerRegistrationState::Installing:
        m_installingWorker = serviceWorker;
        break;
    case ServiceWorkerRegistrationState::Waiting:
        m_waitingWorker = serviceWorker;
        break;
    case ServiceWorkerRegistrationState::Active:
        m_activeWorker = serviceWorker;
        break;
    default:
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        break;
    }
}

String* ServiceWorkerRegistration::scope() const
{
    return m_data->scope;
}

String* ServiceWorkerRegistration::updateViaCache() const
{
    STARFISH_ASSERT(m_data != nullptr);
    return UpdateViaCacheUtils::updateViaCacheToString(m_data->updateViaCache);
}

ServiceWorker* ServiceWorkerRegistration::installing() const
{
    return m_installingWorker;
}

ServiceWorker* ServiceWorkerRegistration::waiting() const
{
    return m_waitingWorker;
}

ServiceWorker* ServiceWorkerRegistration::active() const
{
    return m_activeWorker;
}

Promise* ServiceWorkerRegistration::unregister()
{
    STARFISH_ASSERT(m_jobClient != nullptr);
    TRACE_SCOPE(SVCWORKER, "0: called");

    // https://w3c.github.io/ServiceWorker/#navigator-service-worker-unregister

    // 1. Let promise be a promise.
    Promise* promise = new Promise(scriptBindingInstance());

    // 2. Let job be the result of running Create Job with unregister, the scope
    // url of the service worker registration, null, promise, and the context
    // object’s relevant settings object.
    auto job = m_jobClient->createJob(ServiceWorkerJobType::Unregister,
                                      data()->scope, nullptr, promise,
                                      m_jobClient->serviceWorkerEnvironment());

    // 3. Invoke Schedule Job with job.
    m_jobClient->scheduleJob(job);

    // 4. Return promise.
    return promise;
}

NavigationPreloadManager* ServiceWorkerRegistration::navigationPreload()
{
    if (!m_navigationPreload) {
        m_navigationPreload = new NavigationPreloadManager(this);
    }
    return m_navigationPreload.value();
}

Promise* ServiceWorkerRegistration::update()
{
    // https://w3c.github.io/ServiceWorker/#service-worker-registration-update
    Promise* promise = new Promise(scriptBindingInstance());
    // 2. Let newestWorker be the result of running Get Newest Worker.
    ServiceWorker* newestWorker = m_installingWorker;
    if (!newestWorker) {
        newestWorker = m_waitingWorker ? m_waitingWorker : m_activeWorker;
    }
    // 3. If newestWorker is null, return a promise rejected with an
    //    "InvalidStateError" DOMException and abort these steps.
    // 4. If this's relevant global object is a ServiceWorkerGlobalScope and
    //    its associated service worker's state is "installing", the same.
    //    The state is "parsed" while the script is evaluated, where a script
    //    that updates its own registration would never stop doing so.
    bool isInstalling = false;
#if defined(STARFISH_WEBWORKER_HOST)
    isInstalling = static_cast<ServiceWorkerGlobalScope*>(
                       executionContext()->globalScope())
                       ->serviceWorkerData()
                       ->state <= ServiceWorkerState::Installing;
#endif
    if (!newestWorker || isInstalling) {
        promise->reject(
            (new DOMException(executionContext(),
                              DOMException::INVALID_STATE_ERR,
                              "The registration has no worker to update"))
                ->scriptValue());
        return promise;
    }
    // 6. Let job be the result of running Create Job with update, this's
    //    scope url, newestWorker's script url, promise, and this's relevant
    //    settings object.
    auto job =
        m_jobClient->createJob(ServiceWorkerJobType::Update, data()->scope,
                               newestWorker->data()->scriptURL, promise,
                               m_jobClient->serviceWorkerEnvironment());
    job->data()->updateViaCacheMode = data()->updateViaCache;
    // 8. Invoke Schedule Job with job.
    m_jobClient->scheduleJob(job);
    return promise;
}

#if defined(STARFISH_ENABLE_SERVICE_WORKER_NOTIFICATION)
Promise* ServiceWorkerRegistration::showNotification(String* title)
{
    STARFISH_ASSERT(title != nullptr);
    NotificationOptions options;
    return showNotification(title, options);
}

Promise* ServiceWorkerRegistration::showNotification(
    String* title, NotificationOptions& options)
{
    STARFISH_ASSERT(title != nullptr);
    Promise* promise = new Promise(scriptBindingInstance());

    // TODO: If active worker is null,
    // then reject promise with TypeError and return promise

    NotificationJob* notification =
        new NotificationJob(executionContext(), title, options);

    notification->runNotification(promise);

    return promise;
}

#endif // defined(STARFISH_ENABLE_SERVICE_WORKER_NOTIFICATION)

} // namespace Starfish

#endif
