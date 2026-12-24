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

#ifdef STARFISH_ENABLE_SERVICE_WORKER

#include "StarfishConfig.h"

#include "core/modules/resource_request/ResourceRequest.h"
#include "core/util/debug/Trace.h"
#include "core/modules/serviceworker/client/ServiceWorkerClientConnection.h"
#include "core/modules/serviceworker/client/ServiceWorkerFetchTask.h"
#include "core/modules/serviceworker/client/FetchEventHandler.h"
#include "core/modules/serviceworker/client/WorkerFetchBridge.h"
#include "core/modules/serviceworker/FetchEventData.h"

namespace Starfish {

void FetchEventHandler::addFetch(ServiceWorkerFetchTask* task)
{
    m_fetchTaskMap.insert(std::make_pair(task->id(), task));

    if (!m_isStarted) {
        TRACE_SCOPE(CLIENT);
        m_pendingTasks.push_back(task);
        return;
    }

    TRACE_SCOPE(CLIENT, CSTR(task->resourceRequest()->url()->urlString()));
    STARFISH_ASSERT(m_connection || m_bridge);
    STARFISH_ASSERT(m_scopeURL);
    sendEvent(task);
}

void FetchEventHandler::start(ServiceWorkerClientConnection* connection,
                              String* scopeURL)
{
    TRACE_SCOPE(CLIENT);
    STARFISH_ASSERT(connection);
    STARFISH_ASSERT(scopeURL);
    m_connection = connection;
    m_scopeURL = scopeURL;

    for (auto task : m_pendingTasks) {
        sendEvent(task);
    }

    m_pendingTasks.clear();

    m_isStarted = true;
}

void FetchEventHandler::start(WorkerFetchBridge* bridge)
{
    m_bridge = bridge;
    auto& scopeURL = bridge->scopeURL();
    m_scopeURL = String::fromUTF8(scopeURL.data(), scopeURL.size());
    m_isStarted = true;
    m_fetchFromServiceWorker = true;
    bridge->setHandler(this);
}

void FetchEventHandler::waitFor(ServiceWorkerFetchTask* task)
{
    STARFISH_ASSERT(m_bridge);
    // A streamed body follows its response in answers of its own.
    while (m_fetchTaskMap.find(task->id()) != m_fetchTaskMap.end()) {
        if (!m_bridge->waitFor(task->id())) {
            m_fetchTaskMap.erase(task->id());
            task->fail();
        }
    }
}

void FetchEventHandler::respondFetchEvent(FetchEventResponseData* data)
{
    TRACE(CLIENT);

    auto it = m_fetchTaskMap.find(data->fetchTaskId);
    if (it == m_fetchTaskMap.end()) {
        STARFISH_LOG_WARN("Cannot find fetch task!");
        return;
    }

    auto task = it->second;
    STARFISH_ASSERT(
        task->resourceRequest()->url()->urlString()->equals(data->url));

    // First, as following a redirect adds the task again.
    if (!data->isStreaming) {
        m_fetchTaskMap.erase(it);
    }
    task->onResponse(data);
}

void FetchEventHandler::receiveFetchEventBody(FetchEventBodyData* data)
{
    auto it = m_fetchTaskMap.find(data->fetchTaskId);
    if (it == m_fetchTaskMap.end()) {
        return;
    }
    auto task = it->second;
    if (data->type != FetchEventBodyData::Type::Chunk) {
        m_fetchTaskMap.erase(it);
    }
    task->onBody(data);
}

void FetchEventHandler::sendEvent(ServiceWorkerFetchTask* task)
{
    auto data = FetchEventRequestData::createFetchEventRequestData(
        task->resourceRequest());
    data->scopeURL = m_scopeURL;
    data->fetchTaskId = task->id();
    if (task->body() && !task->body()->isEmpty()) {
        data->hasBody = true;
        data->body = task->body();
    }

    TRACE(CLIENT, CSTR(data->url));
    if (m_bridge) {
        m_bridge->send(data);
    } else {
        m_connection->fetchEvent(data);
    }
}

bool FetchEventHandler::isInScope(ResourceURL* url)
{
    return m_scopeURL && url->urlString()->startsWith(m_scopeURL);
}

ServiceWorkerFetchKey FetchEventHandler::fetchTaskId()
{
    return m_fetchTaskId++;
}

} // namespace Starfish

#endif
