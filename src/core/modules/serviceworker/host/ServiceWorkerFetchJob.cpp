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
#include "core/fetch/Response.h"
#include "core/fetch/ResponseData.h"
#include "core/fetch/stream/ReadableStreamBuffer.h"
#include "core/fetch/stream/ReadableStream.h"
#include "core/modules/worker/WorkerGlobalScope.h"
#include "core/modules/worker/WorkerManager.h"
#include "core/modules/serviceworker/FetchEventData.h"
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
    FetchEventRequestData* data)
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
    ServiceWorkerRegistration* registration = nullptr;
    auto scriptBindingInstance =
        client()->executionContext()->scriptBindingInstance();

    auto preloadResponse = new Promise(scriptBindingInstance);

    STARFISH_ASSERT(requestData->m_destination !=
                    RequestDestination::ServiceWorker);

    if (requestData->m_destination == RequestDestination::Embed ||
        requestData->m_destination == RequestDestination::Object) {
        return nullptr;
    }

    if (!requestData->isSubresourceRequest()) {
        // 15. Else if request is a non-subresource request, then:
    } else {
        // 16. Else if request is a subresource request, then:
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
    for (auto header : data->headerMap) {
        request->headers()->set(
            String::fromUTF8(header.first.data(), header.first.size()),
            String::fromUTF8(header.second.data(), header.second.size()));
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
            auto clientId = client->uid().toString();
            event->setClientId(
                String::createASCIIString(clientId.data(), clientId.size()));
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

void ServiceWorkerFetchJob::successJob()
{
    TRACE(HOST, "successJob:", CSTR(m_url));

    if (eventHandled()) {
        eventHandled()->fulfill(scriptUndefined());
    }

    auto data = FetchEventResponseData::createFetchEventResponseData(
        m_contextId, m_id, m_url);
    data->isSuccessful = true;

    // The worker may have deleted the cache its response came from.
    if (!LocalStorageHelper::File::exists(m_response->cachePath())) {
        data->isCached = false;
        auto stream =
            new FetchCacheStream(ServiceWorkerAgent::instance()
                                     ->starfish()
                                     ->storagePathProvider()
                                     .getServiceWorkerDataDirectoryPath(),
                                 true);
        stream->open("temp");
        stream->writeResponse(data->url->hashValue(), m_response);
        data->responsePath = m_response->cachePath();
    } else {
        data->isCached = true;
        data->cachePath = m_response->cachePath();
    }

    m_connection->respondFetchEvent(data);
}

} // namespace Starfish
#endif
