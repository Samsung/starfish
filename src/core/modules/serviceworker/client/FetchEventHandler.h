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

#if defined(STARFISH_ENABLE_SERVICE_WORKER) && \
    !defined(__StarfishFetchEventHandler__)
#define __StarfishFetchEventHandler__

#include "StarfishConfig.h"
#include "core/modules/serviceworker/ServiceWorkerTypes.h"

namespace Starfish {

class ResourceURL;
class ServiceWorkerFetchTask;
class ServiceWorkerClientConnection;
class FetchEventResponseData;
class FetchEventBodyData;
class WorkerFetchBridge;
class GlobalScope;

class FetchEventHandler : public gc {
public:
    void addFetch(ServiceWorkerFetchTask* task);
    void start(ServiceWorkerClientConnection* connection, String* scopeURL);

    // For a dedicated worker, which reaches the service worker over |bridge|.
    void start(WorkerFetchBridge* bridge);

    // Blocks until |task| is answered. Only for a dedicated worker.
    void waitFor(ServiceWorkerFetchTask* task);

    void respondFetchEvent(FetchEventResponseData* data);
    void receiveFetchEventBody(FetchEventBodyData* data);

    ServiceWorkerFetchKey fetchTaskId();
    bool isInScope(ResourceURL* url);

    DEFINE_GETTER_SETTER(bool, fetchFromServiceWorker, FetchFromServiceWorker);
    // The worker that controls the client, if it is a window.
    DEFINE_GETTER_SETTER(NULLABLE ServiceWorkerData*, controller, Controller);

private:
    GCVector<ServiceWorkerFetchTask*> m_pendingTasks;
    GCUnorderedMap<ServiceWorkerFetchKey, ServiceWorkerFetchTask*>
        m_fetchTaskMap;
    bool m_isStarted{ false };
    ServiceWorkerClientConnection* m_connection{ nullptr };
    // The worker's thread owns it and outlives this.
    WorkerFetchBridge* m_bridge{ nullptr };
    String* m_scopeURL{ nullptr }; // TODO: change to storage key
    bool m_fetchFromServiceWorker{ false };
    ServiceWorkerData* m_controller{ nullptr };
    ServiceWorkerFetchKey m_fetchTaskId{ 0 };

    void sendEvent(ServiceWorkerFetchTask* task);
};
} // namespace Starfish
#endif
