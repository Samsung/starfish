/*
 * Copyright (c) 2022-present Samsung Electronics Co., Ltd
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
#include "Starfish.h"
#include "StoragePathProvider.h"

#include "binding/ScriptWrappable.h"
#include "core/dom/ExecutionContext.h"
#include "core/modules/worker/WorkerConfig.h"
#include "core/modules/worker/util/LocalStorageHelper.h"
#include "core/modules/serviceworker/host/ServiceWorkerGlobalScope.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/modules/worker/WebWorker.h"
#include "core/fetch/Fetch.h"
#include "core/fetch/Request.h"
#include "core/fetch/Response.h"
#include "core/fetch/stream/ReadableStream.h"
#include "core/fetch/stream/ReadableStreamDefaultReader.h"
#include "core/fetch/ResponseData.h"
#include "core/fetch/stream/ReadableStreamBuffer.h"
#include "core/fetch/stream/ReadableStream.h"
#include "core/modules/worker/WorkerGlobalScope.h"
#include "core/modules/worker/WorkerManager.h"
#include "core/modules/serviceworker/FetchEventData.h"
#include "core/util/String.h"
#include "core/modules/serviceworker/ServiceWorkerRegistrationData.h"
#include "core/modules/serviceworker/FetchCacheStream.h"
#include "core/modules/serviceworker/host/ServiceWorkerGlobalScope.h"
#include "core/modules/serviceworker/host/ServiceWorkerHostConnection.h"
#include "core/modules/serviceworker/host/ServiceWorkerAgent.h"
#include "core/modules/serviceworker/host/FetchEvent.h"
#include "core/modules/serviceworker/host/ServiceWorkerFetchJob.h"
#include "core/dom/DOMException.h"

namespace Starfish {

// https://w3c.github.io/ServiceWorker/#on-fetch-request-algorithm
Optional<Response*> ServiceWorkerFetchJob::handleFetch(
    FetchEventRequestData* data, ServiceWorkerRegistrationData* registration)
{
    TRACE(HOST);
    m_id = data->fetchTaskId;
    auto requestData = data->toRequestData();
    m_url = requestData->m_url->urlString();

    m_handleFetchFailed = false;
    m_respondWithEntered = false;
    m_eventCanceled = false;
    m_response = nullptr;
    m_eventHandled = nullptr;
    auto scriptBindingInstance =
        client()->executionContext()->scriptBindingInstance();

    STARFISH_ASSERT(requestData->m_destination !=
                    RequestDestination::ServiceWorker);

    if (requestData->m_destination == RequestDestination::Embed ||
        requestData->m_destination == RequestDestination::Object) {
        // Return null: the request goes to the network.
        fallBackToNetwork();
        return nullptr;
    }

    m_eventHandled = new Promise(scriptBindingInstance);

    struct Param : public gc {
        Param(Request* request_, Promise* preloadResponse_,
              ServiceWorkerFetchJob* job_)
            : request(request_)
            , preloadResponse(preloadResponse_)
            , job(job_)
        {
        }
        Request* request;
        Promise* preloadResponse;
        ServiceWorkerFetchJob* job;
    };

    auto request = new Request(client()->executionContext(), requestData);
    if (data->hasBody) {
        request->requestBody()->setBodyInit(
            Optional<BodyInit>(BodyInit::createUSVString(data->body)));
    }
    for (auto header : data->headerMap) {
        request->headers()->set(
            String::fromUTF8(header.first.data(), header.first.size()),
            String::fromUTF8(header.second.data(), header.second.size()));
    }

    // 15.6-15.8 If request is a navigation request and the registration's
    // navigation preload enabled flag is set, fetch it now, alongside the
    // event. A preload that fails rejects preloadResponse.
    Promise* preloadResponse;
    if (requestData->m_mode == RequestMode::Navigate &&
        requestData->m_method->equals("GET") &&
        registration->isNavigationPreloadEnabled) {
        auto preloadRequest = request->clone();
        preloadRequest->headers()->noCheckValidSet(
            "service-worker-navigation-preload",
            registration->navigationPreloadHeaderValue->toUTF8NonGCString());
        RequestInfo info = RequestOrUSVString::createRequest(preloadRequest);
        preloadResponse = Fetch::fetch(client()->executionContext(), info);
    } else {
        preloadResponse = new Promise(scriptBindingInstance);
        preloadResponse->fulfill(scriptUndefined());
    }

    // 24. Queue a task task to run the following substeps: ... dispatch e at
    //     activeWorker's global object.
    client()->webBase()->messageLoop()->addIdler(
        client(),
        [](size_t handle, void* data) {
            TRACE(HOST);

            auto p = static_cast<Param*>(data);
            auto client = p->job->client();
            auto executionContext = client->executionContext();
            auto request = p->request;
            String* eventType = executionContext->starfish()
                                    ->staticStrings()
                                    ->m_fetch.localName();
            auto event = new FetchEvent(executionContext, eventType);

            request->headers()->setGuard(Guard::Immutable);

            event->setCancelable(true);
            event->setRequest(request);
            event->setPreloadResponse(p->preloadResponse);
            // The client's id: of the client that made the request, or, for a
            // navigation, of the one that the response is going to create.
            auto id = p->job->contextId().toString();
            auto clientId = String::createASCIIString(id.data(), id.size());
            if (request->requestData()->isSubresourceRequest()) {
                event->setClientId(clientId);
            } else {
                event->setResultingClientId(clientId);
            }
            event->setHandled(p->job->eventHandled());

            event->setFetchJob(p->job);

            TRACE(HOST, "dispatch FetchEvent:",
                  request->url()->toUTF8String().data());

            client->dispatchEventByUA(event);

            // 24-13. Invoke Update Service Worker Extended Events Set with
            // activeWorker and e.

            if (event->respondWithEntered()) {
                p->job->setRespondWithEntered(true);
            } else if (event->defaultPrevented()) {
                // https://w3c.github.io/ServiceWorker/#handle-fetch
                // 24.14. If e’s canceled flag is set, set handleFetchFailed.
                p->job->failJob();
            } else {
                // 26. If respondWithEntered is false, ... return null: the
                // request goes to the network as if no worker were there.
                p->job->fallBackToNetwork();
            }

            // 24-16. If response is null, request’s body is not null, and
            // request’s body's source is null, then:
        },
        new Param(request, preloadResponse, this));

    // 25. Wait for task to have executed or for handleFetchFailed to be true.

    return m_response;
}

void ServiceWorkerFetchJob::onCompleteFetch(FetchEvent* event)
{
    TRACE(HOST);

    if (event->respondWithError()) {
        setHandleFetchFailed(true);
    }

    // The event's own flag: a respondWith() from a microtask settles during
    // the dispatch, before the job learns that respondWith was entered.
    if (!event->respondWithEntered()) {
        if (eventCanceled()) {
            return failJob();
        }
        return;
    }

    if (handleFetchFailed()) {
        return failJob();
    }

    successJob();
}

void ServiceWorkerFetchJob::failJob()
{
    TRACE(HOST);
    if (eventHandled()) {
        auto exception =
            new DOMException(client()->executionContext(),
                             DOMException::NETWORK_ERR, "NetworkError");
        eventHandled()->reject(exception->scriptValue());
    }

    auto data = FetchEventResponseData::createFetchEventResponseData(
        m_contextId, m_id, m_url);
    data->isSuccessful = false;

    m_connection->respondFetchEvent(data);
}

void ServiceWorkerFetchJob::fallBackToNetwork()
{
    TRACE(HOST);
    if (eventHandled()) {
        eventHandled()->fulfill(scriptUndefined());
    }

    auto data = FetchEventResponseData::createFetchEventResponseData(
        m_contextId, m_id, m_url);
    data->isFallback = true;

    m_connection->respondFetchEvent(data);
}

// Reads the body of the response to its end and passes it on to the client.
class ServiceWorkerFetchJob::BodySender final : public ReadRequest {
public:
    BodySender(ServiceWorkerFetchJob* job, ReadableStream* stream)
        : m_job(job)
        , m_stream(stream)
    {
    }

    void readNext()
    {
        m_stream->reader()->readDefaultReadRequest(this);
    }

    void chunkSteps(ScriptBindingInstance* instance, ScriptValue chunk) override
    {
        // https://fetch.spec.whatwg.org/#incrementally-read-loop
        // A chunk that is not a Uint8Array object is an error.
        auto bytes = scriptBufferSourceBytes(chunk);
        if (!bytes) {
            send(FetchEventBodyData::Type::Error);
            return;
        }
        auto data = reinterpret_cast<const char*>(bytes.value().first);
        send(
            FetchEventBodyData::Type::Chunk,
            Base64Utils::encodeBase64(std::string(data, bytes.value().second)));
        enqueueMicrotask(
            instance,
            [](void* data) { static_cast<BodySender*>(data)->readNext(); },
            this);
    }

    void closeSteps(ScriptBindingInstance*, ScriptValue) override
    {
        send(FetchEventBodyData::Type::Close);
    }

    void errorSteps(ScriptBindingInstance*, ScriptValue) override
    {
        send(FetchEventBodyData::Type::Error);
    }

private:
    void send(FetchEventBodyData::Type type,
              const std::string& chunk = std::string())
    {
        auto data = new FetchEventBodyData();
        data->contextId = m_job->m_contextId;
        data->fetchTaskId = m_job->m_id;
        data->type = type;
        data->chunk = chunk;
        m_job->m_connection->sendFetchEventBody(data);
    }

    ServiceWorkerFetchJob* m_job;
    ReadableStream* m_stream;
};

void ServiceWorkerFetchJob::successJob()
{
    TRACE(HOST, "successJob:", CSTR(m_url));

    // The response of a cache is in a file already, unless the worker has
    // deleted the cache since.
    if (LocalStorageHelper::File::exists(m_response->cachePath()) &&
        !m_response->responseBody()->bodyDisturbedOrLocked()) {
        respond(m_response->cachePath(), true);
        return;
    }

    auto stream = new FetchCacheStream(ServiceWorkerAgent::instance()
                                           ->starfish()
                                           ->storagePathProvider()
                                           .getServiceWorkerDataDirectoryPath(),
                                       true);
    stream->open("temp");
    // A stream that script has not closed yet may stay open for as long as the
    // page reads it.
    auto body = m_response->responseBody();
    if (body->bodyInit().hasValue() &&
        body->bodyInit().value().isReadableStreamValue() &&
        !body->body()->bodyComplete() && !body->bodyDisturbedOrLocked()) {
        auto path = stream->writeResponseHead(m_url, m_response);
        if (path.empty()) {
            failJob();
            return;
        }
        respond(path, false, true);
        body->body()->lock();
        (new BodySender(this, body->body()))->readNext();
        return;
    }

    stream->writeResponse(
        m_url, m_response,
        [](void* data, const std::string& path) {
            auto job = static_cast<ServiceWorkerFetchJob*>(data);
            // A body that was used or that fails makes the response a network
            // error.
            // https://w3c.github.io/ServiceWorker/#fetch-event-respondwith
            if (path.empty()) {
                job->failJob();
            } else {
                job->respond(path, false);
            }
        },
        this);
}

void ServiceWorkerFetchJob::respond(const std::string& path, bool isCached,
                                    bool isStreaming)
{
    if (eventHandled()) {
        eventHandled()->fulfill(scriptUndefined());
    }

    auto data = FetchEventResponseData::createFetchEventResponseData(
        m_contextId, m_id, m_url);
    data->isSuccessful = true;
    data->isCached = isCached;
    data->isStreaming = isStreaming;
    (isCached ? data->cachePath : data->responsePath) = path;
    m_connection->respondFetchEvent(data);
}

} // namespace Starfish
#endif
