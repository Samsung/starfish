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

#include "core/util/Id.h"
#include "core/util/Archiver.h"
#include "core/util/Archivable.h"
#include "core/modules/networking/Socket.h"
#include "core/modules/threading/IRunnable.h"
#include "core/modules/serviceworker/Task.h"
#include "core/modules/serviceworker/Message.h"
#include "platform/process/base/ProcessType.h"

#include "core/dom/ExecutionContext.h"
#include "core/dom/DOMException.h"
#include "core/page/GlobalScope.h"

#include "core/modules/worker/util/network/IORunnable.h"
#include "core/modules/worker/util/network/Connection.h"

#include "core/modules/serviceworker/ServiceWorker.h"
#include "core/modules/serviceworker/ServiceWorkerTypes.h"
#include "core/modules/serviceworker/ExceptionData.h"
#include "core/modules/serviceworker/MessageServiceWorker.h"
#include "core/modules/serviceworker/ConnectionInterface.h"
#include "core/modules/serviceworker/ServiceWorkerJobData.h"
#include "core/modules/serviceworker/ServiceWorkerRegistrationData.h"
#include "core/modules/serviceworker/ServiceWorkerRegistration.h"
#include "core/modules/serviceworker/ServiceWorkerJob.h"
#include "core/modules/serviceworker/ServiceWorkerRequest.h"
#include "core/modules/serviceworker/ServiceWorkerContainer.h"
#include "core/modules/serviceworker/client/ServiceWorkerProcessManager.h"
#include "core/modules/serviceworker/client/RegistrationManager.h"
#include "core/modules/serviceworker/client/ServiceWorkerClientConnection.h"
#include "core/modules/serviceworker/client/FetchEventHandler.h"
#include "core/modules/serviceworker/client/WorkerFetchBridge.h"
#include "core/modules/serviceworker/BlobURLData.h"
#include "core/fileapi/Blob.h"
#include "core/modules/serviceworker/FetchEventData.h"
#include "core/modules/serviceworker/NavigationPreloadManager.h"
#include "core/modules/serviceworker/RemoteMessagePort.h"

#include "core/util/debug/Trace.h"
#include "Starfish.h"
#include "core/dom/Event.h"
#include "core/dom/EventTarget.h"
#include "core/page/WebBase.h"
#include "core/modules/message_loop/MessageLoop.h"

#include "core/page/Navigator.h"
#include "core/dom/Document.h"
#include "core/page/Window.h"

namespace Starfish {

ServiceWorkerClientConnection::ServiceWorkerClientConnection()
{
}

void ServiceWorkerClientConnection::scheduleJob(ServiceWorkerJob* job)
{
    TRACE_SCOPE(CLIENT);
    STARFISH_ASSERT(job != nullptr);

    sendMessage("scheduleJob", job->data());
}

void ServiceWorkerClientConnection::matchRegistration(
    ServiceWorkerRequest* request, String* clientURL)
{
    TRACE_SCOPE(CLIENT);
    STARFISH_ASSERT(request != nullptr);
    STARFISH_ASSERT(clientURL != nullptr);

    sendMessage("matchRegistration", request,
                new StringArchivable(TypeName::String, clientURL));
}

void ServiceWorkerClientConnection::updateServiceWorkerClient(
    ContextRequestData* request)
{
    TRACE_SCOPE(CLIENT);
    STARFISH_ASSERT(request != nullptr);

    sendMessage("updateServiceWorkerClient", request);
}

void ServiceWorkerClientConnection::fetchEvent(
    FetchEventRequestData* FetchEventRequestData)
{
    TRACE_SCOPE(CLIENT);
    STARFISH_ASSERT(FetchEventRequestData != nullptr);

    sendMessage("fetchEvent", FetchEventRequestData);
}

void ServiceWorkerClientConnection::startServiceWorkerContext(
    ServiceWorkerData* serviceWorkerData)
{
    TRACE_SCOPE(CLIENT);
    STARFISH_ASSERT(serviceWorkerData != nullptr);

    sendMessage("startServiceWorkerContext", serviceWorkerData);
}

void ServiceWorkerClientConnection::postMessageToServiceWorker(
    ServiceWorkerMessageData* data)
{
    TRACE_SCOPE(CLIENT);
    sendMessage("postMessageToServiceWorker", data);
}

void ServiceWorkerClientConnection::navigationPreload(
    ServiceWorkerRequest* request, NavigationPreloadData* data)
{
    TRACE_SCOPE(CLIENT);
    sendMessage("navigationPreload", request, data);
}

void ServiceWorkerClientConnection::postMessageToPort(
    ServiceWorkerMessageData* data)
{
    TRACE_SCOPE(CLIENT);
    sendMessage("postMessageToPort", data);
}

void ServiceWorkerClientConnection::answerBlobURL(BlobURLData* data)
{
    auto blob = ServiceWorkerProcessManager::instance()->findBlob(data->url);
    if (blob) {
        data->isFound = true;
        data->mimeType = blob->type();
        data->bytes = Base64Utils::encodeBase64(
            std::string(static_cast<const char*>(blob->data()), blob->size()));
    }
    sendMessage("answerBlobURL", data);
}

void ServiceWorkerClientConnection::closePort(String* id)
{
    TRACE_SCOPE(CLIENT);
    sendMessage("closePort", new StringArchivable(TypeName::String, id));
}

void ServiceWorkerClientConnection::sendMessage(const char* msgName,
                                                NULLABLE Archivable* param1,
                                                NULLABLE Archivable* param2)
{
    TRACE_SCOPE(CLIENT);
    STARFISH_ASSERT(msgName != nullptr);

    JsonWriter writer;
    Message msg(msgName);

    // marshalling
    // NOTE: consider using variable arguments if needed
    if (param1 != nullptr) {
        msg.addParam(param1);
    }
    if (param2 != nullptr) {
        msg.addParam(param2);
    }

    msg.archive(writer);

    send(writer.GetString(), writer.GetSize() + 1);
}

void ServiceWorkerClientConnection::onReceived(Socket* socket, const char* data,
                                               size_t len)
{
    TRACE_SCOPE(CLIENT);
    Connection::onReceived(socket, data, len);

    const char* text = data;
    JsonReader reader(data);
    Message msg;
    msg.archive(reader);

    auto msgName = msg.name();

    if (msgName == "resolveJobPromise") {
        auto jobData = reinterpret_cast<ServiceWorkerJobData*>(msg.param(0));
        auto job = new ServiceWorkerJob(jobData);

        NULLABLE auto registration =
            static_cast<ServiceWorkerRegistrationData*>(msg.param(1));
        resolveJobPromise(job, registration);

    } else if (msgName == "rejectJobPromise") {
        auto jobData = reinterpret_cast<ServiceWorkerJobData*>(msg.param(0));
        auto job = new ServiceWorkerJob(jobData);

        auto errorData = reinterpret_cast<ExceptionData*>(msg.param(1));
        rejectJobPromise(job, errorData);

    } else if (msgName == "resolveRequest") {
        auto request = reinterpret_cast<ServiceWorkerRequest*>(msg.param(0));
        auto serviceWorkerContainer =
            findServiceWorkerContainer(request->contextId);

        // Find a request matched.
        if (serviceWorkerContainer != nullptr) {
            NULLABLE Archivable* archivable = msg.param(1);

            auto requestMatched =
                serviceWorkerContainer->findRequest(request->id);

            if ((requestMatched != nullptr) && requestMatched->postTask()) {
                requestMatched->postTask()->run(requestMatched, { archivable });
            }
        }
    } else if (msgName == "updateRegistrationState") {
        auto data = reinterpret_cast<UpdateRegistrationState*>(msg.param(0));
        updateRegistrationState(data->registration, data->target, data->source);
    } else if (msgName == "updateWorkerState") {
        // This is like a notification from the host.
        auto data = reinterpret_cast<UpdateWorkerStateData*>(msg.param(0));
        updateWorkerState(data);

    } else if (msgName == "fireEventRequest") {
        auto registration =
            downcast<ServiceWorkerRegistrationData*>(msg.param(0));
        auto eventName = reinterpret_cast<StringArchivable*>(msg.param(1));
        fireEventRequest(registration, eventName->value());

    } else if (msgName == "postMessageToClient") {
        auto data = downcast<ServiceWorkerMessageData*>(msg.param(0));
        auto container = findServiceWorkerContainer(data->clientId);
        if (container) {
            container->receiveMessage(data);
        }
    } else if (msgName == "postMessageToPort") {
        RemoteMessagePort::receiveMessage(
            downcast<ServiceWorkerMessageData*>(msg.param(0)));
    } else if (msgName == "requestBlobURL") {
        answerBlobURL(downcast<BlobURLData*>(msg.param(0)));
    } else if (msgName == "closePort") {
        RemoteMessagePort::receiveClose(
            downcast<StringArchivable*>(msg.param(0))->value());
    } else if (msgName == "notifyControllerChange") {
        auto worker = downcast<ServiceWorkerData*>(msg.param(0));
        auto container = findServiceWorkerContainer(worker->clientContextId);
        if (container) {
            container->notifyControllerChange(worker);
        }
    } else if (msgName == "notifyActivate") {
        auto worker = downcast<ServiceWorkerData*>(msg.param(0));
        ServiceWorkerProcessManager::instance()
            ->registrationManager()
            ->activateRegistration(worker);
        // https://w3c.github.io/ServiceWorker/#activation-algorithm
        // 7. ... If readyPromise is pending, resolve readyPromise.
        runContainerTask(
            worker->scopeURL,
            [](ServiceWorkerContainer* c, void*) { c->updateReadyPromise(); });
    } else if (msgName == "notifyUnregister") {
        auto scope = reinterpret_cast<StringArchivable*>(msg.param(0));
        ServiceWorkerProcessManager::instance()
            ->registrationManager()
            ->unregisterRegistration(scope->value());
    } else if (msgName == "respondFetchEvent") {
        auto data = reinterpret_cast<FetchEventResponseData*>(msg.param(0));
        if (auto bridge = ServiceWorkerProcessManager::instance()->findWorker(
                data->contextId)) {
            bridge->receive(data->fetchTaskId, text);
            return;
        }
        respondFetchEvent(data);
    } else if (msgName == "sendFetchEventBody") {
        auto data = downcast<FetchEventBodyData*>(msg.param(0));
        if (auto bridge = ServiceWorkerProcessManager::instance()->findWorker(
                data->contextId)) {
            bridge->receive(data->fetchTaskId, text);
            return;
        }
        auto handler =
            ServiceWorkerProcessManager::instance()->findFetchEventHandler(
                data->contextId);
        if (handler) {
            handler->receiveFetchEventBody(data);
        }
    } else {
        STARFISH_LOG_ERROR("Unknown message is received: %s", msgName.c_str());
        STARFISH_ASSERT_NOT_REACHED();
    }
}

void ServiceWorkerClientConnection::resolveJobPromise(
    ServiceWorkerJob* job, NULLABLE ServiceWorkerRegistrationData* registration)
{
    TRACE_SCOPE(CLIENT);
    STARFISH_ASSERT(job != nullptr);

    // find if this job owner context is still active.
    auto serviceWorkerContainer =
        findServiceWorkerContainer(job->data()->contextId);
    if (!serviceWorkerContainer.hasValue()) {
        return;
    }

    // TODO: consider passing job data and move findjob into container
    auto jobMatched = serviceWorkerContainer->findJob(job->data()->id);
    if (jobMatched.hasValue()) {
        serviceWorkerContainer->resolveJobPromise(jobMatched.value(),
                                                  registration);
    }
}

void ServiceWorkerClientConnection::rejectJobPromise(ServiceWorkerJob* job,
                                                     ExceptionData* errorData)
{
    TRACE_SCOPE(CLIENT);
    STARFISH_ASSERT(job != nullptr);
    STARFISH_ASSERT(errorData != nullptr);

    // find if this job owner context is still active.
    auto serviceWorkerContainer =
        findServiceWorkerContainer(job->data()->contextId);
    if (!serviceWorkerContainer.hasValue()) {
        return;
    }

    auto jobMatched = serviceWorkerContainer->findJob(job->data()->id);
    if (jobMatched.hasValue()) {
        serviceWorkerContainer->rejectJobPromise(jobMatched.value(), errorData);
    }
}

void ServiceWorkerClientConnection::runContainerTask(
    String* url, void (*task)(ServiceWorkerContainer*, void*), void* data)
{
    // Let settingsObjects be all environment settings objects whose origin is
    // url's origin. For each settingsObject of settingsObjects, queue a task
    // on settingsObject's responsible event loop.
    // The message being handled is that task already. Queueing another one
    // would let the messages after it, such as the response to a fetch or to
    // a request, overtake this one.
    auto manager = ServiceWorkerProcessManager::instance();
    for (auto settingsObject : manager->getSettingsObjects(url)) {
        // An earlier task may have closed this one's document.
        if (manager->findGlobalScope(settingsObject->globalScope()->uid())) {
            task(settingsObject->document()
                     ->window()
                     ->navigator()
                     ->serviceWorker(),
                 data);
        }
    }
}

void ServiceWorkerClientConnection::updateRegistrationState(
    ServiceWorkerRegistrationData* registration,
    ServiceWorkerRegistrationState target, ServiceWorkerData* source)
{
    TRACE_SCOPE(CLIENT);
    runContainerTask(
        registration->scope,
        [](ServiceWorkerContainer* container, void* data) {
            auto update = static_cast<UpdateRegistrationState*>(data);
            container->updateRegistrationState(update->registration,
                                               update->target, update->source);
        },
        new UpdateRegistrationState(registration, target, source));
}

void ServiceWorkerClientConnection::updateWorkerState(
    UpdateWorkerStateData* update)
{
    TRACE_SCOPE(CLIENT);
    ServiceWorkerProcessManager::instance()
        ->registrationManager()
        ->updateWorkerState(update->workerId, update->state);
    runContainerTask(
        update->scriptURL,
        [](ServiceWorkerContainer* container, void* data) {
            auto update = static_cast<UpdateWorkerStateData*>(data);
            container->updateWorkerState(update->workerId, update->state);
        },
        update);
}

void ServiceWorkerClientConnection::fireEventRequest(
    ServiceWorkerRegistrationData* registration, String* eventName)
{
    TRACE_SCOPE(CLIENT);
    struct Param : public gc {
        ServiceWorkerRegistrationId registrationId;
        String* eventName;
    };
    auto param = new Param();
    param->registrationId = registration->id;
    param->eventName = eventName;
    runContainerTask(
        registration->scope,
        [](ServiceWorkerContainer* container, void* data) {
            auto param = static_cast<Param*>(data);
            // For each registrationObject of registrationObjects, fire an
            // event on registrationObject.
            for (auto registration : container->serviceWorkerRegistrations()) {
                if (registration->data()->id == param->registrationId) {
                    registration->dispatchEventByUA(new Event(
                        container->executionContext(), param->eventName));
                    return;
                }
            }
        },
        param);
}

void ServiceWorkerClientConnection::respondFetchEvent(
    FetchEventResponseData* data)
{
    auto handler =
        ServiceWorkerProcessManager::instance()->findFetchEventHandler(
            data->contextId);
    if (!handler.hasValue()) {
        TRACE(CLIENT);
        return;
    }
    handler->respondFetchEvent(data);
}

Optional<ServiceWorkerContainer*>
ServiceWorkerClientConnection::findServiceWorkerContainer(
    ServiceWorkerContextId id)
{
    TRACE_SCOPE(CLIENT);
    auto swpm = ServiceWorkerProcessManager::instance();
    auto globalScope = swpm->findGlobalScope(id);
#if defined(STARFISH_WEBWORKER_NOT_HOST)
    if (globalScope != nullptr) {
        auto executionContext = globalScope->executionContext();
        if ((executionContext != nullptr) && executionContext->hasDocument()) {
            // TODO: use serviceworker bindings on window
            auto window = executionContext->document()->window();
            return window->navigator()->serviceWorker();
        }
    }
#endif
    return nullptr;
}

} // namespace Starfish
#endif // #ifdef STARFISH_ENABLE_SERVICE_WORKER
