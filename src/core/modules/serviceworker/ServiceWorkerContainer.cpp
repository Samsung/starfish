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
#include "binding/ScriptBindingInstance.h"

#include "core/util/Id.h"
#include "core/modules/serviceworker/Task.h"
#include "core/modules/serviceworker/ServiceWorkerContainer.h"
#include "core/dom/ExecutionContext.h"

#include "core/modules/worker/WorkerConfig.h"

#include "platform/process/base/ProcessType.h"
#include "core/modules/threading/IRunnable.h"
#include "core/modules/worker/util/network/IORunnable.h"
#include "core/modules/worker/util/network/Connection.h"

#include "core/modules/serviceworker/MessageServiceWorker.h"
#include "Starfish.h"
#include "StaticStrings.h"
#include "core/modules/serviceworker/ConnectionInterface.h"
#include "core/modules/serviceworker/RegistrationOptions.h"
#include "core/modules/serviceworker/ServiceWorker.h"

#include "core/page/GlobalScope.h"
#include "core/dom/WebOrigin.h"
#include "core/dom/DOMException.h"
#include "core/page/WebBase.h"
#include "core/storage/StorageInternal.h"
#include "core/modules/message_loop/MessageLoop.h"

#include "core/modules/serviceworker/ServiceWorkerRegistration.h"

#if defined(STARFISH_WEBWORKER_NOT_HOST)
#include "core/modules/serviceworker/client/ServiceWorkerClientConnection.h"
#include "core/modules/serviceworker/client/ServiceWorkerProcessManager.h"
#endif

#include "core/modules/serviceworker/ServiceWorkerRequest.h"
#include "core/modules/serviceworker/MessageServiceWorker.h"
#include "Starfish.h"
#include "StaticStrings.h"
#include "core/dom/MessageEvent.h"
#include "core/dom/WebOrigin.h"

namespace Starfish {

ServiceWorkerContainer::ServiceWorkerContainer(
    ExecutionContext* executionContext)
    : EventTarget()
    , m_executionContext(executionContext)
    , m_state(State::Started)
{
}

ServiceWorkerContainer::~ServiceWorkerContainer()
{
}

void ServiceWorkerContainer::dispose()
{
    m_state = State::Disposed;
}

ExecutionContext* ServiceWorkerContainer::executionContext() const
{
    return m_executionContext;
}

ServiceWorkerEnvironment* ServiceWorkerContainer::serviceWorkerEnvironment()
{
    return m_executionContext;
}

Promise* ServiceWorkerContainer::registerServiceWorker(
    String* rawScriptURL, RegistrationOptions& options)
{
    TRACE_SCOPE(SVCWORKER);
    STARFISH_ASSERT(rawScriptURL != nullptr);

    // https://w3c.github.io/ServiceWorker/#navigator-service-worker-register

    // 1. Let p be a promise.
    Promise* p = new Promise(scriptBindingInstance());

    STARFISH_ASSERT(p != nullptr);

    // 2. Let client be the context object’s service worker client.
    ServiceWorkerEnvironment* client = serviceWorkerEnvironment();

    // 3. Let scriptURL be the result of parsing scriptURL with the context
    // object’s relevant settings object’s API base URL.
    auto scriptURL =
        new ResourceURL(rawScriptURL, client->baseURL()->baseURI());

    STARFISH_ASSERT(scriptURL != nullptr);

    // 4. Let scopeURL be null
    ResourceURL* scopeURL = nullptr;

    if (!options.scope()->isEmpty()) {
        // 5. If options.scope is present, set scopeURL to the result of parsing
        // options.scope with the context object’s relevant settings object’s
        // API base URL.
        scopeURL =
            new ResourceURL(options.scope(), client->baseURL()->baseURI());
    }

    // 6. Invoke Start Register with scopeURL, scriptURL, p, client, client’s
    // creation URL, options["type"], and options["updateViaCache"].
    startRegister(scopeURL, scriptURL, p, client, options.m_type,
                  options.m_updateViaCache);

    return p;
}

void ServiceWorkerContainer::startRegister(
    Optional<ResourceURL*> scopeURL, ResourceURL* scriptURL, Promise* promise,
    ServiceWorkerEnvironment* client, WorkerType type,
    ServiceWorkerUpdateViaCache updateViaCache)
{
    TRACE_SCOPE(SVCWORKER);
    STARFISH_ASSERT(scriptURL != nullptr);
    STARFISH_ASSERT(promise != nullptr);
    STARFISH_ASSERT(client != nullptr);

    // https://w3c.github.io/ServiceWorker/#start-register

    // 1. If scriptURL is failure, reject promise with a TypeError and abort
    // these steps.
    if (scriptURL->urlString()->isEmpty()) {
        auto exception = new DOMException(executionContext(),
                                          DOMException::Code::SCRIPT_TYPE_ERR,
                                          "serviceWorker.register() cannot be "
                                          "called with an empty script URL");
        promise->reject(exception->scriptValue());
        return;
    }

    // 2. Set scriptURL’s fragment to null.
    // The query stays: a script URL differing only in it is another script.
    auto scriptURLWithNoFragment = scriptURL->serialize(true);

    STARFISH_ASSERT(scriptURLWithNoFragment != nullptr);

    // 3. If scriptURL’s scheme is not one of "http" and "https", reject promise
    // with a TypeError and abort these steps.
    if (scriptURL->isHTTPFamilyURL() == false) {
        auto exception = new DOMException(
            executionContext(), DOMException::Code::SCRIPT_TYPE_ERR,
            "serviceWorker.register() must be called with a script URL whose "
            "protocol is either HTTP or HTTPS");
        promise->reject(exception->scriptValue());
        return;
    }

    // 4. If any of the strings in scriptURL’s path contains either ASCII
    // case-insensitive
    // "%2f" or ASCII case-insensitive "%5c", reject promise with a TypeError
    // and abort these steps.
    if (scriptURLWithNoFragment->contains("%2f", false) ||
        scriptURLWithNoFragment->contains("%5c", false)) {
        auto exception = new DOMException(
            executionContext(), DOMException::Code::SCRIPT_TYPE_ERR,
            "Script URL provided to serviceWorker.register() cannot have a "
            "path that contains '%2f' or '%5c'");
        promise->reject(exception->scriptValue());
        return;
    }

    // 5. If scopeURL is null, set scopeURL to the result of parsing the string
    // "./" with scriptURL.
    if (!scopeURL.hasValue()) {
        scopeURL = new ResourceURL(scriptURL->baseURI(),
                                   String::createASCIIString("./"));
        STARFISH_ASSERT(scopeURL != nullptr);
    }

    // 8. If scopeURL’s scheme is not one of "http" and "https", reject promise
    // with a TypeError and abort these steps.
    if (scopeURL->isHTTPFamilyURL() == false) {
        auto exception = new DOMException(
            executionContext(), DOMException::Code::SCRIPT_TYPE_ERR,
            "serviceWorker.register() must be called with a scope URL whose "
            "protocol is either HTTP or HTTPS");
        promise->reject(exception->scriptValue());
        return;
    }

    // 9. If any of the strings in scopeURL path contains either ASCII
    // case-insensitive
    // "%2f" or ASCII case-insensitive "%5c", reject promise with a TypeError
    // and abort these steps.
    auto scopeURLPath = scopeURL->getUrlPathString();
    if (scopeURLPath->contains("%2f", false) ||
        scopeURLPath->contains("%5c", false)) {
        auto exception = new DOMException(
            executionContext(), DOMException::Code::SCRIPT_TYPE_ERR,
            "Scope URL provided to serviceWorker.register() cannot have a path "
            "that contains '%2f' or '%5c'");
        promise->reject(exception->scriptValue());
        return;
    }

    // https://w3c.github.io/ServiceWorker/#register-algorithm
    // 2-3. Reject with a SecurityError when the script or scope URL is not
    // same origin with the registering client.
    if (!client->webOrigin()->isSameOrigin(
            WebOrigin::createDocumentOrigin(scriptURL)) ||
        !client->webOrigin()->isSameOrigin(
            WebOrigin::createDocumentOrigin(scopeURL.value()))) {
        auto exception = new DOMException(
            executionContext(), DOMException::Code::SECURITY_ERR,
            "The origin of the script URL or scope URL provided to "
            "serviceWorker.register() does not match the current origin");
        promise->reject(exception->scriptValue());
        return;
    }

    // 10. Let job be the result of running Create Job with register, scopeURL,
    // scriptURL, promise, and client.
    // 7. Set scopeURL’s fragment to null; the query stays part of the scope.
    auto job = createJob(ServiceWorkerJobType::Register,
                         scopeURL.value()->serialize(true),
                         scriptURLWithNoFragment, promise, client);

    // 11. Set job’s worker type to workerType.
    job->data()->workerType = type;

    // 12. Set job’s update via cache mode to updateViaCache.
    job->data()->updateViaCacheMode = updateViaCache;

    // 13. Set job’s referrer to referrer.
    job->data()->referrerURL =
        job->client() ? job->client()->referrer() : nullptr;

    // 14. Invoke Schedule Job with job.
    scheduleJob(job);
}

ServiceWorkerJob* ServiceWorkerContainer::createJob(
    ServiceWorkerJobType type, NULLABLE String* scopeURL,
    NULLABLE String* scriptURL, Promise* promise,
    NULLABLE ServiceWorkerEnvironment* client)
{
    TRACE_SCOPE(SVCWORKER);
    // https://w3c.github.io/ServiceWorker/#create-job

    auto job = new ServiceWorkerJob();

    STARFISH_ASSERT(job != nullptr);
    STARFISH_ASSERT(promise != nullptr);

    auto data = job->data();

    data->id = ServiceWorkerJobId::generate();
    data->contextId = executionContext()->globalScope()->uid();
    data->type = type;
    data->scopeURL = scopeURL;
    data->scriptURL = scriptURL;
    data->clientOrigin = executionContext()->webOrigin()->serialize();
    data->referrerURL = client ? client->referrer() : nullptr;

    job->setPromise(promise);
    job->setClient(client);

    return job;
}

void ServiceWorkerContainer::scheduleJob(ServiceWorkerJob* job)
{
    TRACE_SCOPE(SVCWORKER);
    STARFISH_ASSERT(job != nullptr);

    executionContext()->webBase()->messageLoop()->addIdler(
        executionContext()->globalScope(),
        [](size_t handle, void* data) {
            TRACE_SCOPE(SVCWORKER);
            ServiceWorkerJob* job = castTo<ServiceWorkerJob*>(data);
#if defined(STARFISH_ENABLE_SERVICE_WORKER) && \
    defined(STARFISH_WEBWORKER_NOT_HOST)
            auto swConnection =
                ServiceWorkerProcessManager::instance()->getConnection(
                    job->data()->scopeURL);
            // Make this client known to the service worker process, which
            // the Clients API enumerates.
            swConnection->updateServiceWorkerClient(new ContextRequestData(
                job->data()->contextId,
                ServiceWorkerClientRequestType::Register,
                ServiceWorkerRegistrationId(), job->client()->urlString()));
            swConnection->scheduleJob(job);
#else
            STARFISH_UNSUPPORTED("ServiceWorker: schedule job on host");
#endif
        },
        job);

    m_jobMap.insert(std::make_pair(job->data()->id, job));
}

Promise* ServiceWorkerContainer::getRegistration(NULLABLE String* rawClientURL)
{
    TRACE_SCOPE(SVCWORKER);
    TRACE(CLIENT, "0: ", CSTR(rawClientURL));

    // https://w3c.github.io/ServiceWorker/#navigator-service-worker-getRegistration

    // 1. Let client be the context object’s service worker client.
    ServiceWorkerEnvironment* client = serviceWorkerEnvironment();

    STARFISH_ASSERT(client != nullptr);
    STARFISH_ASSERT(client->baseURL() != nullptr);

    // 2. Let clientURL be the result of parsing clientURL with the context
    // object’s relevant settings object’s API base URL.
    auto clientURL =
        new ResourceURL(rawClientURL, client->baseURL()->baseURI());

    // 3. If clientURL is failure, return a promise rejected with a TypeError.
    if (clientURL->urlString()->isEmpty()) {
        auto exception = new DOMException(
            executionContext(), DOMException::Code::SCRIPT_TYPE_ERR,
            "serviceWorker.getRegistration() cannot be called with an empty "
            "script URL");
        Promise* promise = new Promise(scriptBindingInstance());
        promise->reject(exception->scriptValue());
        return promise;
    }

    // 4. Set clientURL’s fragment to null.
    auto clientURLWithNoFragment = clientURL->serialize(true);

    // 5. If the origin of clientURL is not client’s origin, return a promise
    // rejected with a "SecurityError" DOMException.

    if (client->webOrigin()->isSameOrigin(
            WebOrigin::createDocumentOrigin(clientURL)) == false) {
        auto exception = new DOMException(
            executionContext(), DOMException::Code::SECURITY_ERR,
            "Origin of clientURL is not client's origin");
        Promise* promise = new Promise(scriptBindingInstance());
        promise->reject(exception->scriptValue());
        return promise;
    }

    // 6. Let promise be a new promise.
    Promise* promise = new Promise(scriptBindingInstance());

    STARFISH_ASSERT(promise != nullptr);

    // 7. Run the following substeps in parallel:

    auto matchRegistrationRequest = createRequest("matchRegistration", promise);

    matchRegistrationRequest->setPostTask(new RequestTask(
        [](ServiceWorkerRequest& req, TaskResult& results, TaskParam& params) {
            TRACE_SCOPE(SVCWORKER);
            auto request = castTo<ServiceWorkerRequest*>(params[0]);
            auto container = castTo<ServiceWorkerContainer*>(params[1]);

            STARFISH_ASSERT(req.id == request->id);

            // 7.1 Let registration be the result of running Match Service
            // Worker Registration algorithm with clientURL as its argument.
            auto registration =
                static_cast<ServiceWorkerRegistrationData*>(results[0]);

            // 7.2 If registration is not null, then:
            if (registration != nullptr) {
                // 7.2.1 Resolve promise with the ServiceWorkerRegistration
                // object which represents registration.
                TRACE(CLIENT, "7.2.1: ", CSTR(registration->scope));

                auto swRegistration = new ServiceWorkerRegistration(
                    container->executionContext(), container);
                swRegistration->setData(registration);

                STARFISH_ASSERT(request->promise());
                request->promise()->fulfill(swRegistration->scriptValue());

            } else {
                // 7.3 Else:
                // 7.3.1 Resolve promise with undefined.
                TRACE(CLIENT, "7.3.1: null");
                request->promise()->fulfill(scriptUndefined());
            }
        },
        { matchRegistrationRequest, this }));

    matchRegistration(matchRegistrationRequest, clientURL);

    // 8. Return promise.
    return promise;
}

// https://w3c.github.io/ServiceWorker/#navigator-service-worker-getRegistrations
Promise* ServiceWorkerContainer::getRegistrations()
{
    TRACE_SCOPE(SVCWORKER);
    // 1. Let client be this's service worker client.
    auto client = serviceWorkerEnvironment();

    // 2. Let client storage key be the result of running obtain a storage key
    // given client.
    auto storageKey = StorageInternal::getStorageKey(client);

    // 3. Let promise be a new promise.
    auto promise = new Promise(scriptBindingInstance());

    // TODO: Send and receive data from Job handler
    STARFISH_UNSUPPORTED(
        "ServiceWorkerContainer getRegistration function: send and receive "
        "data from Job handler");

    auto registrationsObjects =
        createScriptArrayBuffer(scriptBindingInstance(), 0);
    promise->fulfill(createScriptValue(registrationsObjects));

    // 5. Return promise.
    return promise;
}

ServiceWorkerRequest* ServiceWorkerContainer::createRequest(
    const char* requestName, Promise* promise)
{
    STARFISH_ASSERT(requestName != nullptr);
    STARFISH_ASSERT(promise != nullptr);

    auto request = new ServiceWorkerRequest();
    request->id = RequestId::generate();
    request->contextId = executionContext()->globalScope()->uid();
    request->name = String::createASCIIString(requestName, strlen(requestName));
    request->scope = executionContext()->baseURL()->baseURI();
    request->setPromise(promise);
    return request;
}

void ServiceWorkerContainer::matchRegistration(ServiceWorkerRequest* request,
                                               ResourceURL* clientURL)
{
    TRACE_SCOPE(SVCWORKER);
    STARFISH_ASSERT(request != nullptr);
    STARFISH_ASSERT(clientURL != nullptr);

    executionContext()->webBase()->messageLoop()->addIdler(
        executionContext()->globalScope(),
        [](size_t handle, void* data1, void* data2) {
            TRACE_SCOPE(SVCWORKER);
            auto swrequest = castTo<ServiceWorkerRequest*>(data1);
            auto urlString = castTo<String*>(data2);
#if defined(STARFISH_ENABLE_SERVICE_WORKER) && \
    defined(STARFISH_WEBWORKER_NOT_HOST)
            auto swConnection =
                ServiceWorkerProcessManager::instance()->getConnection(
                    swrequest->scope);

            swConnection->matchRegistration(swrequest, urlString);
#else
            STARFISH_UNSUPPORTED("ServiceWorker: match registration on host");
#endif
        },
        request, clientURL->urlString());

    m_requestMap.insert(std::make_pair(request->id, request));
}

Promise* ServiceWorkerContainer::registerServiceWorker(String* url)
{
    TRACE_SCOPE(SVCWORKER);
    STARFISH_ASSERT(url != nullptr);
    RegistrationOptions defaultOptions;
    return registerServiceWorker(url, defaultOptions);
}

DEFINE_EVENT_LISTENER(ServiceWorkerContainer, controllerchange);
DEFINE_EVENT_LISTENER(ServiceWorkerContainer, message);
DEFINE_EVENT_LISTENER(ServiceWorkerContainer, messageerror);

bool ServiceWorkerContainer::coversClient(
    ServiceWorkerRegistration* registration)
{
    // Match Service Worker Registration: the registration's scope URL is a
    // prefix of the client's URL.
    return executionContext()->urlString()->startsWith(registration->scope());
}

Promise* ServiceWorkerContainer::ready()
{
    // https://w3c.github.io/ServiceWorker/#navigator-service-worker-ready
    // 1. If this's ready promise is null, then set this's ready promise to a
    //    new promise.
    if (!m_readyPromise) {
        m_readyPromise = new Promise(scriptBindingInstance());
        // 3. If readyPromise is pending, ... if registration is not null,
        //    and registration's active worker is not null, resolve
        //    readyPromise with registration.
        for (auto registration : m_serviceWorkerRegistrations) {
            auto active = registration->active();
            if (active &&
                (active->data()->state == ServiceWorkerState::Activating ||
                 active->data()->state == ServiceWorkerState::Activated)) {
                registrationActivated(registration);
            }
        }
    }
    // 4. Return readyPromise.
    return m_readyPromise;
}

void ServiceWorkerContainer::registrationActivated(
    ServiceWorkerRegistration* registration)
{
    // https://w3c.github.io/ServiceWorker/#activation-algorithm
    // 7.2. If readyPromise is null, then continue.
    // 7.3. If readyPromise is pending, resolve readyPromise with the
    //      registration.
    if (!m_readyPromise || m_readyPromiseResolved ||
        !coversClient(registration)) {
        return;
    }
    m_readyPromiseResolved = true;
    m_readyPromise->fulfill(registration->scriptValue());
}

ServiceWorker* ServiceWorkerContainer::serviceWorkerObject(
    ServiceWorkerData* worker)
{
    // https://w3c.github.io/ServiceWorker/#get-the-service-worker-object
    // 2. If objectMap[serviceWorker] does not exist, then: ... create one.
    auto matches = [worker](ServiceWorker* candidate) {
        return candidate &&
               candidate->data()->registrationId == worker->registrationId &&
               candidate->data()->scriptURL->equals(worker->scriptURL);
    };
    if (matches(controller())) {
        return controller();
    }
    for (auto registration : m_serviceWorkerRegistrations) {
        for (auto candidate : { registration->active(), registration->waiting(),
                                registration->installing() }) {
            if (matches(candidate)) {
                return candidate;
            }
        }
    }
    auto serviceWorker = new ServiceWorker(executionContext());
    serviceWorker->data()->scriptURL = worker->scriptURL;
    serviceWorker->data()->scopeURL = worker->scopeURL;
    serviceWorker->data()->state = worker->state;
    serviceWorker->data()->registrationId = worker->registrationId;
    return serviceWorker;
}

void ServiceWorkerContainer::receiveMessage(ServiceWorkerMessageData* data)
{
    // https://w3c.github.io/ServiceWorker/#client-postmessage-options
    // 4. ... queue a task on the client's event loop.
    // The client message queue is always enabled: messages are dispatched
    // without waiting for startMessages() or the document to finish loading.
    executionContext()->webBase()->messageLoop()->addIdler(
        executionContext()->globalScope(),
        [](size_t handle, void* data1, void* data2) {
            auto container = castTo<ServiceWorkerContainer*>(data1);
            auto message = castTo<ServiceWorkerMessageData*>(data2);
            if (container->m_state == State::Disposed) {
                return;
            }
            auto context = container->executionContext();
            auto staticStrings = context->starfish()->staticStrings();
            // 4.1. Let destination be the ServiceWorkerContainer object
            //      whose associated service worker client is client.
            // 4.2. Let origin be the serialization of the service worker's
            //      origin.
            // 4.3. Let source be the result of getting the service worker
            //      object that represents the service worker.
            auto worker = new ServiceWorkerData();
            worker->scriptURL = message->scriptURL;
            worker->registrationId = message->registrationId;
            auto source = container->serviceWorkerObject(worker);
            MessageEventInit init;
            init.setOrigin(WebOrigin::createDocumentOrigin(
                               new ResourceURL(message->scriptURL))
                               ->serialize());
            // 4.4. Let deserializeRecord be
            //      StructuredDeserializeWithTransfer(serializeWithTransferResult,
            //      destination's relevant Realm). If this throws, fire
            //      messageerror at destination with origin and source.
            String* type = staticStrings->m_message.localName();
            auto value = ServiceWorkerMessageData::deserialize(
                context, message->serialized);
            if (value) {
                init.setData(value.value());
            } else {
                type = staticStrings->m_messageerror.localName();
            }
            // 4.7. Dispatch a MessageEvent named message at destination.
            auto event = new MessageEvent(context, type, init);
            event->setSource(MessageEventSource::createServiceWorker(source));
            container->dispatchEventByUA(event);
        },
        this, data);
}

void ServiceWorkerContainer::notifyControllerChange(ServiceWorkerData* worker)
{
    // https://w3c.github.io/ServiceWorker/#notify-controller-change-algorithm
    // 2. Queue a task to fire an event named controllerchange at the
    //    ServiceWorkerContainer object that client is associated with.
    executionContext()->webBase()->messageLoop()->addIdler(
        executionContext()->globalScope(),
        [](size_t handle, void* data1, void* data2) {
            auto container = castTo<ServiceWorkerContainer*>(data1);
            auto worker = castTo<ServiceWorkerData*>(data2);
            if (container->m_state == State::Disposed) {
                return;
            }
            auto context = container->executionContext();
            context->setActiveServiceWorker(
                container->serviceWorkerObject(worker));
            container->dispatchEventByUA(
                new Event(context, context->starfish()
                                       ->staticStrings()
                                       ->m_controllerchange.localName()));
        },
        this, worker);
}

ServiceWorker* ServiceWorkerContainer::controller()
{
    TRACE_SCOPE(SVCWORKER);
    // 1. Let client be the context object’s service worker client.
    ExecutionContext* context = executionContext();

    STARFISH_ASSERT(context != nullptr);

    // 2. Return the ServiceWorker object that represents client’s active
    // service worker.
    auto client = context->activeServiceWorker();
    return client;
}

void ServiceWorkerContainer::resolveJobPromise(
    ServiceWorkerJob* job, NULLABLE ServiceWorkerRegistrationData* registration)
{
    TRACE_SCOPE(SVCWORKER);
    STARFISH_ASSERT(job != nullptr);

    // https://w3c.github.io/ServiceWorker/#resolve-job-promise-algorithm
    // TODO: get matched registration

    // 1. If job’s client is not null, queue a task, on job's client's
    // responsible event loop using the DOM manipulation task source, to run the
    // following substeps:

    // TODO: consider moving resolveJobPromise to ServiceWorkerClientConnection
    auto context = job->client();

    if (context != nullptr) {
        context->webBase()->messageLoop()->addIdler(
            context->globalScope(),
            [](size_t handle, void* data, void* data1, void* data2) {
                TRACE_SCOPE(SVCWORKER);
                ServiceWorkerJob* job = castTo<ServiceWorkerJob*>(data);
                ServiceWorkerContainer* container =
                    castTo<ServiceWorkerContainer*>(data1);
                // Null for a job that resolves without a registration, such as
                // unregister().
                NULLABLE ServiceWorkerRegistrationData* registration =
                    static_cast<ServiceWorkerRegistrationData*>(data2);

                // 1.1 Let convertedValue be null.
                auto convertedValue = scriptNull();

                if (job->data()->type == ServiceWorkerJobType::Register ||
                    job->data()->type == ServiceWorkerJobType::Update) {
                    // 1.2. If job's job type is either register or update, set
                    // convertedValue to the result of getting the service
                    // worker registration object that represents value in job's
                    // client.
                    //
                    // TODO: Implement `getting the service worker registration
                    // object`
                    // https://w3c.github.io/ServiceWorker/#get-the-service-worker-registration-object
                    auto executionContext = container->executionContext();
                    TRACE(SVCWORKER,
                          "new ServiceWorkerRegistration Client Object");
                    auto newRegistrationObject = new ServiceWorkerRegistration(
                        executionContext, container);

                    container->serviceWorkerRegistrations().push_back(
                        newRegistrationObject);

                    TRACE(SVCWORKER, "new ServiceWorker Client Object");
                    auto serviceWorker = new ServiceWorker(executionContext);

                    executionContext->setActiveServiceWorker(serviceWorker);

                    auto newRegistration = newRegistrationObject->data();

                    newRegistration->id = registration->id;
                    newRegistration->scope = registration->scope;
                    newRegistration->updateViaCache =
                        registration->updateViaCache;

                    serviceWorker->data()->scriptURL = job->data()->scriptURL;
                    serviceWorker->data()->registrationId = registration->id;
#if defined(STARFISH_WEBWORKER_NOT_HOST)
                    // The client now uses this registration's worker as its
                    // controller (see setActiveServiceWorker above).
                    ServiceWorkerProcessManager::instance()
                        ->getConnection(job->data()->scopeURL)
                        ->updateServiceWorkerClient(new ContextRequestData(
                            job->data()->contextId,
                            ServiceWorkerClientRequestType::Register,
                            registration->id, executionContext->urlString()));
#endif
                    newRegistrationObject->updateRegistrationState(
                        ServiceWorkerRegistrationState::Installing,
                        serviceWorker);

                    convertedValue = newRegistrationObject->scriptValue();
                } else {
                    // 1.3 Else, set convertedValue to value, in job's client's
                    // Realm.
                }

                // 1.4 Resolve job's job promise with convertedValue.
                job->promise()->fulfill(convertedValue);

                container->finishJob(job);
            },
            job, this, registration);
    } else {
        finishJob(job);
    }
}

void ServiceWorkerContainer::rejectJobPromise(ServiceWorkerJob* job,
                                              ExceptionData* errorData)
{
    TRACE_SCOPE(SVCWORKER);
    STARFISH_ASSERT(job != nullptr);
    STARFISH_ASSERT(errorData != nullptr);
    // https://w3c.github.io/ServiceWorker/#reject-job-promise-algorithm

    // 1. If job’s client is not null, queue a task, on job’s client's
    // responsible event loop using the DOM manipulation task source, to reject
    // job’s job promise with a new exception with errorData and a user
    // agent-defined message, in job’s client's Realm.
    auto context = job->client();

    if (context != nullptr) {
        context->webBase()->messageLoop()->addIdler(
            context->globalScope(),
            [](size_t handle, void* data, void* data1, void* data2) {
                ServiceWorkerJob* job = castTo<ServiceWorkerJob*>(data);
                ServiceWorkerContainer* container =
                    castTo<ServiceWorkerContainer*>(data1);
                ExceptionData* errorData = castTo<ExceptionData*>(data2);

                // TODO: consider generating an error message here.
                auto exception =
                    new DOMException(container->executionContext(),
                                     errorData->code, CSTR(errorData->message));

                job->promise()->reject(exception->scriptValue());
            },
            job, this, errorData);
    }

    // 2. For each equivalentJob in job’s list of equivalent jobs:
    // 2.1. If equivalentJob’s client is null, continue.
    // 2.2 Queue a task, on equivalentJob’s client's responsible event loop
    // using the DOM manipulation task source, to reject equivalentJob’s job
    // promise with a new exception with errorData and a user agent-defined
    // message, in equivalentJob’s client's Realm.
}

void ServiceWorkerContainer::finishJob(ServiceWorkerJob* job)
{
    TRACE_SCOPE(SVCWORKER);
    STARFISH_ASSERT(job != nullptr);
    m_jobMap.erase(job->data()->id);
}

Optional<ServiceWorkerJob*> ServiceWorkerContainer::findJob(
    Id<ServiceWorkerJob> id)
{
    TRACE_SCOPE(SVCWORKER);
    auto it = m_jobMap.find(id);
    if (it == m_jobMap.end()) {
        return nullptr;
    }
    return it->second;
}

NULLABLE ServiceWorkerRequest* ServiceWorkerContainer::findRequest(
    Id<ServiceWorkerRequest> id)
{
    TRACE_SCOPE(SVCWORKER);
    auto it = m_requestMap.find(id);
    if (it == m_requestMap.end()) {
        return nullptr;
    }
    return it->second;
}

void ServiceWorkerContainer::finishRequest(ServiceWorkerRequest* request)
{
    TRACE_SCOPE(SVCWORKER);
    STARFISH_ASSERT(request != nullptr);
    m_requestMap.erase(request->id);
}

} // namespace Starfish

#endif // #ifdef STARFISH_ENABLE_SERVICE_WORKER
