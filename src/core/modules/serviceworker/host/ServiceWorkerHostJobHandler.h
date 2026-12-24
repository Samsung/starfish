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

#if defined(STARFISH_ENABLE_SERVICE_WORKER) && defined(STARFISH_WEBWORKER_HOST)
#ifndef __ServiceWorkerHostJobHandler__
#define __ServiceWorkerHostJobHandler__

#include "core/modules/serviceworker/ServiceWorkerUpdateViaCache.h"
#include "core/modules/serviceworker/ServiceWorkerTypes.h"
#include "core/util/Id.h"
#include <string>

namespace Starfish {

class PerProcess;
class MessageLoop;
class ServiceWorker;
class ServiceWorkerJob;
class ServiceWorkerData;
class JobQueue;
class ServiceWorkerRegistrationData;
class ExceptionData;
class ServiceWorkerServerInterface;
class ContextRequestData;
class FetchEventRequestData;
class ServiceWorkerHostConnection;
class RegistrationStore;
class RemoteMessagePort;
class NavigationPreloadData;
class ServiceWorkerGlobalScope;
class BlobURLData;
class ResourceRequest;
class ServiceWorkerMessageData;
class ServiceWorkerContainer;

// A service worker client (a window) connected to this process.
struct ServiceWorkerClientEntry : public gc {
    String* url;
    ServiceWorkerHostConnection* connection;
    // Both count up, so that the later of two has the larger number.
    uint32_t creationOrder;
    // 0 if it has never been focused.
    uint32_t focusOrder;
    // The client that contains this one, if it is that of an iframe.
    ServiceWorkerClientId parentId;
    bool isVisible;
    // A dedicated worker rather than a window.
    bool isWorker;
    // Not execution ready: its navigation has no response yet.
    // https://html.spec.whatwg.org/multipage/webappapis.html#concept-environment-execution-ready-flag
    bool isReserved;
};
// A fetch that arrived while the worker to handle it was still activating.
struct FetchWaitingForActivation : public gc {
    ServiceWorkerData* worker;
    FetchEventRequestData* data;
    ServiceWorkerHostConnection* connection;
    FetchWaitingForActivation(ServiceWorkerData* worker_,
                              FetchEventRequestData* data_,
                              ServiceWorkerHostConnection* connection_)
        : worker(worker_)
        , data(data_)
        , connection(connection_)
    {
    }
};
using ServiceWorkerClientMap =
    GCUnorderedMap<ServiceWorkerClientId, ServiceWorkerClientEntry*, IdHash>;

using ServiceWorkerRegistrationKey = String*;

struct RegistrationIdentifier : public gc {
    String* m_scope;
    String* m_origin;
};

class ServiceWorkerHostJobHandler : public gc {
public:
    ServiceWorkerHostJobHandler(PerProcess* perProcess,
                                ServiceWorkerServerInterface* server);

    void scheduleJob(ServiceWorkerJob* job);
    void runJob(JobQueue* jobQueue);
    void finishJob(ServiceWorkerJob* job);
    void registerServiceWorker(ServiceWorkerJob* job);
    void unregisterServiceWorker(ServiceWorkerJob* job);
    void update(ServiceWorkerJob* job);
    void startServiceWorkerContext(ServiceWorkerData* serviceWorkerData);
    void runServiceWorker(ServiceWorkerData* serviceWorker);
    void install(ServiceWorkerJob* job, ServiceWorkerData* worker,
                 ServiceWorkerRegistrationData* registration);
    void finishInstall(ServiceWorkerJob* job, ServiceWorkerData* worker,
                       ServiceWorkerRegistrationData* registration,
                       bool installFailed);
    void updateRegistrationState(ServiceWorkerRegistrationData* registration,
                                 ServiceWorkerRegistrationState target,
                                 ServiceWorkerData* source);
    void updateWorkerState(ServiceWorkerData* worker, ServiceWorkerState state);
    ServiceWorkerData* getNewestWorker(
        ServiceWorkerRegistrationData* registration);

    void activate(ServiceWorkerRegistrationData* registration);
    void finishActivate(ServiceWorkerData* worker,
                        ServiceWorkerRegistrationData* registration);
    void tryActivate(ServiceWorkerRegistrationData* registration);
    // Every waitUntil() promise of an event has settled.
    void extensionsSettled(ServiceWorkerRegistrationData* registration);
    bool serviceWorkerHasNoPendingEvents(ServiceWorkerData* serviceWorker);

    void resolveJobPromise(
        ServiceWorkerJob* job,
        NULLABLE ServiceWorkerRegistrationData* registration);

    bool tryClearRegistration(ServiceWorkerRegistrationData* registration);
    void clearRegistration(ServiceWorkerRegistrationData* registration);
    void terminateServiceWorker(ServiceWorkerData* serviceWorker);

    void rejectJobPromise(ServiceWorkerJob* job, ExceptionData* errorData);

    NULLABLE ServiceWorkerRegistrationData* getRegistration(String* scope);
    NULLABLE ServiceWorkerRegistrationData* getRegistration(
        ServiceWorkerRegistrationId registrationId);
    void forgetRegistration(ServiceWorkerRegistrationData* registration);
    bool isUsedByAnyClient(ServiceWorkerRegistrationData* registration);

    void setRegistration(String* scope,
                         ServiceWorkerUpdateViaCache updateViaCacheMode);

    NULLABLE ServiceWorkerRegistrationData* matchRegistration(
        ServiceWorkerRequest* request, String* clientURL);

    // Asks the clients for the Blob of a blob URL that this process does not
    // have, and answers |request| with it. Returns false if none can have it.
    bool fetchBlobURL(ResourceRequest* request);
    void receiveBlobURL(BlobURLData* data);

    // Fills in the result.
    void runNavigationPreload(NavigationPreloadData* data);

    void updateServiceWorkerClient(ContextRequestData* request,
                                   ServiceWorkerHostConnection* connection);
    const ServiceWorkerClientMap& clients() const
    {
        return m_clients;
    }
    // The registration whose active worker controls the client; invalid when
    // the client is not controlled.
    ServiceWorkerRegistrationId controllingRegistrationId(
        ServiceWorkerClientId clientId);
    // The client no longer uses the registration that controlled it.
    void releaseClient(ServiceWorkerClientId clientId);
    void claim(ServiceWorkerClientId clientId,
               ServiceWorkerRegistrationData* registration);
    void notifyControllerChange(ServiceWorkerClientId clientId,
                                ServiceWorkerRegistrationData* registration);
    // |connection| is the sending client's, if it is one.
    // |connection| is that of a client, |sender| another service worker.
    void postMessageToServiceWorker(
        ServiceWorkerMessageData* data,
        Optional<ServiceWorkerHostConnection*> connection,
        Optional<ServiceWorkerData*> sender = NullOption);
    void postMessageToClient(ServiceWorkerMessageData* data);

    // Nothing left to serve: no registration, not even an unregistered one
    // still in use, and no connected client that may register again.
    bool isIdle()
    {
        return m_scopeToRegistrationMap.size() == 0 &&
               m_uninstallingRegistrations.empty() && m_clients.empty();
    }

    void handleFetch(FetchEventRequestData* data,
                     ServiceWorkerHostConnection* connection);

    // Kept alive by the process at their other side.
    GCVector<RemoteMessagePort*>& remotePorts()
    {
        return m_remotePorts;
    }

    RegistrationStore* registrationStore()
    {
        return m_registrationStore;
    }

private:
    void softUpdate(ServiceWorkerRegistrationData* registration,
                    ServiceWorkerGlobalScope* global);
    // Runs task with the container of each of the registration's workers that
    // has one, on the worker's event loop.
    void queueContainerTask(ServiceWorkerRegistrationData* registration,
                            void (*task)(ServiceWorkerContainer*, void*),
                            void* data);
    void queueTask(void (*fn)(size_t, void*), void* data);

    MessageLoop* m_messageLoop;
    ServiceWorkerServerInterface* m_SWServer;
    RegistrationStore* m_registrationStore;

    GCUnorderedMap<ServiceWorkerRegistrationKey, JobQueue*>
        m_scopeToJobQueueMap;

    GCUnorderedMap<ServiceWorkerClientId, ServiceWorkerRegistrationId, IdHash>
        m_clientIdToRegistrationIdMap;
    ServiceWorkerClientMap m_clients;
    uint32_t m_clientOrder{ 0 };

    struct BlobURLRequest : public gc {
        uint32_t id;
        ResourceRequest* request;
        size_t pendingAnswers;
    };
    GCVector<BlobURLRequest*> m_blobURLRequests;
    uint32_t m_lastBlobURLRequestId{ 0 };

    ServiceWorkerRegistrationMap m_scopeToRegistrationMap;
    // Unregistered registrations that clients still use: out of the scope
    // map, but still found by id until Clear Registration.
    GCVector<ServiceWorkerRegistrationData*> m_uninstallingRegistrations;
    GCVector<FetchWaitingForActivation*> m_fetchesWaitingForActivation;
    GCVector<RemoteMessagePort*> m_remotePorts;
};
} // namespace Starfish

#endif
#endif
