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

#include "StarfishConfig.h"

#include "core/dom/ExecutionContext.h"
#include "core/page/GlobalScope.h"
#include "core/modules/resource_request/ResourceRequest.h"
#include "core/modules/serviceworker/FetchEventData.h"

#if defined(STARFISH_ENABLE_SERVICE_WORKER)

namespace Starfish {

FetchEventRequestData* FetchEventRequestData::createFetchEventRequestData(
    ResourceRequest* request)
{
    FetchEventRequestData* data = new FetchEventRequestData();
    data->contextId = request->executionContext()->globalScope()->uid();
    data->baseURL = request->url()->baseURL();
    data->url = request->url()->urlString();
    data->scopeURL = String::emptyString;
    data->destination = request->requestDestination();
    data->method = request->method();
    data->headerMap = request->resquestHeaderMap();
    auto requestData = request->requestData();
    data->mode = requestData->m_mode;
    data->credentials = requestData->m_credentials;
    data->cache = requestData->m_cache;
    // https://html.spec.whatwg.org/multipage/browsing-the-web.html#create-navigation-params-by-fetching
    // The redirect mode of a navigation request is "manual", though the
    // engine lets the network follow its redirects.
    data->redirect = requestData->m_mode == RequestMode::Navigate
                         ? RequestRedirect::Manual
                         : requestData->m_redirect;
    data->integrity = requestData->m_integrity;
    data->isReloadNavigation = requestData->m_reloadNavigation;
    data->isHistoryNavigation = requestData->m_historyNavigation;
    return data;
}

RequestData* FetchEventRequestData::toRequestData()
{
    RequestData* data = new RequestData();
    data->m_url = new ResourceURL(url, baseURL);
    data->m_destination = destination;
    data->m_method = method;
    data->m_mode = mode;
    data->m_credentials = credentials;
    data->m_cache = cache;
    data->m_redirect = redirect;
    data->m_integrity = integrity;
    data->m_reloadNavigation = isReloadNavigation;
    data->m_historyNavigation = isHistoryNavigation;
    return data;
}

FetchEventResponseData* FetchEventResponseData::createFetchEventResponseData(
    ServiceWorkerContextId contextId, ServiceWorkerFetchKey fetchTaskId,
    String* url)
{
    auto data = new FetchEventResponseData();
    data->contextId = contextId;
    data->fetchTaskId = fetchTaskId;
    data->url = url;
    return data;
}

} // namespace Starfish
#endif
