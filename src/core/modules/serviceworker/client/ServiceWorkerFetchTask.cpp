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
#include "core/page/GlobalScope.h"
#include "core/modules/worker/util/LocalStorageHelper.h"
#include "core/modules/worker/WorkerConfig.h"
#include "core/modules/serviceworker/ServiceWorkerRegistrationData.h"
#include "core/modules/serviceworker/client/ServiceWorkerFetchTask.h"
#include "core/modules/serviceworker/client/ServiceWorkerClientConnection.h"
#include "core/modules/serviceworker/client/ServiceWorkerProcessManager.h"
#include "core/modules/serviceworker/client/FetchEventHandler.h"
#include "core/modules/serviceworker/FetchEventData.h"
#include "core/modules/serviceworker/FetchCacheStream.h"
#include "core/modules/resource_request/ResourceRequestJob.h"
#include "core/fetch/Request.h"
#include "core/page/WebBase.h"

namespace Starfish {

ServiceWorkerFetchTask::ServiceWorkerFetchTask(ResourceRequest* resourceRequest,
                                               ResourceRequestJobInterface* job)
    : m_resourceRequest(resourceRequest)
    , m_job(job)
{
    auto fetchEventHandler =
        ServiceWorkerProcessManager::instance()->findFetchEventHandler(
            m_resourceRequest->executionContext()->globalScope()->uid());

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
    return true;
}

void ServiceWorkerFetchTask::onResponse(FetchEventResponseData* data)
{
    TRACE(CLIENT, m_resourceRequest->url()->href()->toUTF8String().data());

    if (data->isFallback) {
        // Send it again with this task disabled, so it goes to the network.
        m_enabled = false;
        m_job->send(m_body, m_allowCache);
        return;
    }

    if (!data->isSuccessful) {
        m_resourceRequest->handleError(ProgressState::InError,
                                       RequestErrorType::UnknownError);
        return;
    }

    bool result = false;
    if (data->isCached) {
        TRACE(CLIENT, "Response from cache");
        result = FetchCacheStream::readResponseFromFile(data->cachePath,
                                                        m_resourceRequest);

    } else {
        TRACE(CLIENT, "Response from ServiceWorker fetch");
        result = FetchCacheStream::readResponseFromFile(data->responsePath,
                                                        m_resourceRequest);
        LocalStorageHelper::File::remove(data->responsePath);
    }

    if (!result) {
        m_resourceRequest->handleError(ProgressState::InError,
                                       RequestErrorType::UnknownError);
        TRACE(CLIENT, "Fail to read script file");
        return;
    }

    // The worker may answer with another origin's response, e.g.
    // respondWith(fetch(e.request)) for a no-cors image, and that response's
    // type is not carried over, so it never counts as same-origin.
    m_resourceRequest->m_responseData->m_corsTainted = true;
    m_resourceRequest->handleResponseEOF();
}

} // namespace Starfish

#endif
