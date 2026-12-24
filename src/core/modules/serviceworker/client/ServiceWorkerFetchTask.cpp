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

#if defined(STARFISH_ENABLE_SERVICE_WORKER)

#include "StarfishConfig.h"
#include "Starfish.h"

#include "core/dom/ExecutionContext.h"
#include "core/dom/WebOrigin.h"
#include "core/dom/ExecutionContext.h"
#include "binding/ScriptBindingInstance.h"
#include "binding/ScriptEngineInstance.h"
#include "core/page/GlobalScope.h"
#include "core/modules/worker/util/LocalStorageHelper.h"
#include "core/modules/worker/WorkerConfig.h"
#include "core/modules/serviceworker/ServiceWorkerRegistrationData.h"
#include "core/modules/serviceworker/client/ServiceWorkerFetchTask.h"
#include "core/modules/serviceworker/client/ServiceWorkerClientConnection.h"
#include "core/modules/serviceworker/client/ServiceWorkerProcessManager.h"
#include "core/modules/serviceworker/client/FetchEventHandler.h"
#include "core/modules/serviceworker/FetchEventData.h"
#include "core/util/String.h"
#include "core/modules/serviceworker/FetchCacheStream.h"
#include "core/modules/resource_request/ResourceRequestJob.h"
#include "core/fetch/HeadersData.h"
#include "core/modules/worker/WorkerGlobalScope.h"
#include "core/fetch/Request.h"
#include "core/fetch/Response.h"
#include "core/fetch/ResponseData.h"
#include "core/dom/WebOrigin.h"
#include "core/page/WebBase.h"

namespace Starfish {

ServiceWorkerFetchTask::ServiceWorkerFetchTask(ResourceRequest* resourceRequest,
                                               ResourceRequestJobInterface* job)
    : m_resourceRequest(resourceRequest)
    , m_job(job)
{
    auto context = m_resourceRequest->executionContext();
    auto fetchEventHandler =
        context->hasWorkerGlobalScope()
            ? context->workerGlobalScope()->fetchEventHandler()
            : ServiceWorkerProcessManager::instance()->findFetchEventHandler(
                  context->globalScope()->uid());

    // In the global scope where the service worker is not registered, the
    // service worker fetch is disabled.
    if (fetchEventHandler.hasValue()) {
        m_fetchEventHandler = fetchEventHandler.getValue();
        m_id = m_fetchEventHandler->fetchTaskId();
        m_enabled = true;
    }
}

bool ServiceWorkerFetchTask::request(String* body, bool allowCache)
{
    // Only a controlled client's requests go to the service worker. Queuing an
    // uncontrolled one would replay it to the worker once some registration
    // activates, after the network has already answered it.
    if (!m_enabled || m_resourceRequest->requestData()->m_skipServiceWorker ||
        !m_fetchEventHandler->fetchFromServiceWorker()) {
        return false;
    }
    m_body = body;
    m_allowCache = allowCache;

    TRACE(CLIENT, m_resourceRequest->url()->href()->toUTF8String().data(),
          CSTR(body));

    m_fetchEventHandler->addFetch(this);
    if (m_resourceRequest->isSync() &&
        m_resourceRequest->executionContext()->hasWorkerGlobalScope()) {
        m_fetchEventHandler->waitFor(this);
    }
    return true;
}

void ServiceWorkerFetchTask::onResponse(FetchEventResponseData* data)
{
    MicroTaskExecutionManager scope(m_resourceRequest->executionContext()
                                        ->scriptBindingInstance()
                                        ->engineInstance());
    TRACE(CLIENT, m_resourceRequest->url()->href()->toUTF8String().data());

    if (data->isFallback) {
        // Send it again with this task disabled, so it goes to the network.
        m_enabled = false;
        m_job->send(m_body, m_allowCache);
        return;
    }

    if (!data->isSuccessful) {
        fail();
        return;
    }

    StoredResponse response;
    bool result =
        response.read(data->isCached ? data->cachePath : data->responsePath);
    if (!data->isCached) {
        LocalStorageHelper::File::remove(data->responsePath);
    }

    // https://fetch.spec.whatwg.org/#http-fetch step 5.6
    auto mode = m_resourceRequest->requestMode();
    auto redirect = mode == RequestMode::Navigate
                        ? RequestRedirect::Manual
                        : m_resourceRequest->requestData()->m_redirect;
    if (!result || response.type == ResponseType::Error ||
        (response.type == ResponseType::Opaque &&
         mode != RequestMode::NoCORS) ||
        (response.type == ResponseType::Cors &&
         mode == RequestMode::SameOrigin) ||
        (response.type == ResponseType::Opaqueredirect &&
         redirect != RequestRedirect::Manual) ||
        (response.redirected && redirect != RequestRedirect::Follow)) {
        fail();
        return;
    }

    if (Response::isValidRedirectStatus(response.status)) {
        if (redirect == RequestRedirect::Manual &&
            mode != RequestMode::Navigate) {
            response.type = ResponseType::Opaqueredirect;
        } else if (followRedirect(response)) {
            return;
        }
    }

    auto responseData = m_resourceRequest->m_responseData;
    responseData->m_fromServiceWorker = true;
    responseData->m_type = response.type;
    responseData->m_passedCorsCheck = response.type != ResponseType::Opaque;
    responseData->m_status = response.status;
    responseData->m_statusText = String::fromUTF8(response.statusText.data(),
                                                  response.statusText.size());
    responseData->m_mimeType =
        String::fromUTF8(response.mimeType.data(), response.mimeType.size());
    responseData->m_url =
        String::fromUTF8(response.url.data(), response.url.size());
    if (response.redirected) {
        responseData->m_redirected = true;
        m_resourceRequest->m_lastLocation = response.url;
        m_resourceRequest->m_lastEffectiveURL = response.url;
    }
    m_resourceRequest->m_responseHeaders->httpHeaderMap()->headerMap().swap(
        response.headers);
    if (data->isStreaming) {
        responseData->m_isStreaming = true;
        m_resourceRequest->changeReadyState(ReadyState::HeadersReceived, true);
        return;
    }
    responseData->m_responseBody.swap(response.body);
    m_resourceRequest->handleResponseEOF();
}

void ServiceWorkerFetchTask::onBody(FetchEventBodyData* data)
{
    MicroTaskExecutionManager scope(m_resourceRequest->executionContext()
                                        ->scriptBindingInstance()
                                        ->engineInstance());
    // The request may have been aborted since.
    if (m_resourceRequest->readyState() != ReadyState::HeadersReceived &&
        m_resourceRequest->readyState() != ReadyState::Loading) {
        return;
    }
    if (data->type == FetchEventBodyData::Type::Chunk) {
        std::string chunk = Base64Utils::decodeBase64(data->chunk);
        auto& body = m_resourceRequest->m_responseData->m_responseBody;
        body.insert(body.end(), chunk.begin(), chunk.end());
        m_resourceRequest->changeReadyState(ReadyState::Loading, true);
    } else if (data->type == FetchEventBodyData::Type::Close) {
        m_resourceRequest->handleResponseEOF();
    } else {
        fail();
    }
}

void ServiceWorkerFetchTask::fail()
{
    m_resourceRequest->handleError(ProgressState::InError,
                                   RequestErrorType::UnknownError);
}

// https://fetch.spec.whatwg.org/#http-redirect-fetch
bool ServiceWorkerFetchTask::followRedirect(const StoredResponse& response)
{
    auto location = response.headers.find(HTTPHeaderMap::kLocation);
    if (location == response.headers.end() || location->second.empty()) {
        return false;
    }
    auto requestData = new RequestData(*m_resourceRequest->requestData());
    auto url = new ResourceURL(
        String::fromUTF8(location->second.data(), location->second.size()),
        requestData->m_url->urlString());
    bool isNavigation = requestData->m_mode == RequestMode::Navigate;
    if (!url->isHTTPFamilyURL() || ++m_redirectCount > 20 ||
        (requestData->m_redirect != RequestRedirect::Follow && !isNavigation)) {
        fail();
        return true;
    }
    bool isPost = requestData->m_method->equals("POST");
    if (((response.status == 301 || response.status == 302) && isPost) ||
        (response.status == 303 && !requestData->m_method->equals("GET") &&
         !requestData->m_method->equals("HEAD"))) {
        requestData->m_method = String::createASCIIString("GET");
        m_body = String::emptyString;
    }
    requestData->m_url = url;
    m_resourceRequest->m_requestData = requestData;
    m_resourceRequest->m_requestWebOrigin =
        WebOrigin::createDocumentOrigin(url);
    m_resourceRequest->m_responseData->m_redirected = true;
    auto href = url->urlString()->toUTF8NonGCString();
    m_resourceRequest->m_lastLocation = std::string(href.data(), href.size());
    m_resourceRequest->m_lastEffectiveURL = m_resourceRequest->m_lastLocation;
    // A navigation, like a worker's own script, matches a registration again
    // for each URL.
    // https://fetch.spec.whatwg.org/#concept-http-fetch
    // shortcut: outside the scope of this registration it goes to the network,
    // though another one may match. Match it again once a navigation can
    // change its controller.
    if ((isNavigation ||
         requestData->m_destination == RequestDestination::Worker) &&
        !m_fetchEventHandler->isInScope(url)) {
        m_enabled = false;
    }
    m_job->send(m_body, m_allowCache);
    return true;
}

} // namespace Starfish

#endif
