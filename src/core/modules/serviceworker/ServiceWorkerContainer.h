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

#if defined(STARFISH_ENABLE_SERVICE_WORKER) && \
    !defined(__StarfishServiceWorkerContainer__)
#define __StarfishServiceWorkerContainer__

#include "core/dom/EventTarget.h"
#include "core/dom/DOMException.h"
#include "core/util/Id.h"
#include "core/util/Archivable.h"
#include "core/modules/serviceworker/Task.h"
#include "core/modules/serviceworker/ExceptionData.h"

#include "core/modules/serviceworker/ServiceWorkerTypes.h"
#include "core/modules/serviceworker/ServiceWorkerJobData.h"
#include "core/modules/serviceworker/ServiceWorkerJob.h"
#include "core/modules/serviceworker/ServiceWorkerRegistrationData.h"
#include "core/modules/serviceworker/ServiceWorkerRequest.h"
#include "core/modules/serviceworker/client/ServiceWorkerJobClientInterface.h"

#include "core/modules/worker/WorkerType.h"

namespace Starfish {

class Promise;
class Document;
class ExecutionContext;
class ServiceWorker;
class ServiceWorkerRequest;
class ServiceWorkerClientConnection;
class ServiceWorkerRegistration;
class ServiceWorkerMessageData;
class ServiceWorkerData;
struct RegistrationOptions;

class ServiceWorkerContainer : public EventTarget,
                               public ServiceWorkerJobClientInterface {
public:
    ServiceWorkerContainer(ExecutionContext* executionContext);
    virtual ~ServiceWorkerContainer();

    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(ServiceWorkerContainer);
    virtual ExecutionContext* executionContext() const override;
    void dispose();

    Promise* registerServiceWorker(String* scriptURL); // binding interface
    Promise* registerServiceWorker(
        String* url, RegistrationOptions& options); // binding interface
    Promise* getRegistration(
        NULLABLE String* scriptURL = nullptr); // binding interface
    ServiceWorker* controller();               // binding interface
    Promise* getRegistrations();               // binding interface
    Promise* ready();                          // binding interface

#define VIRTUAL
#define OVERRIDE
    DECLARE_EVENT_LISTENER(controllerchange);
    DECLARE_EVENT_LISTENER(message);
    DECLARE_EVENT_LISTENER(messageerror);
#undef VIRTUAL
#undef OVERRIDE

    // https://w3c.github.io/ServiceWorker/#dom-client-postmessage
    void receiveMessage(ServiceWorkerMessageData* data);
    // https://w3c.github.io/ServiceWorker/#notify-controller-change-algorithm
    void notifyControllerChange(ServiceWorkerData* worker);
    // Resolves a pending ready promise if an active registration matches this
    // client. https://w3c.github.io/ServiceWorker/#activation-algorithm
    void updateReadyPromise();
    void updateRegistrationState(ServiceWorkerRegistrationData* registration,
                                 ServiceWorkerRegistrationState target,
                                 NULLABLE ServiceWorkerData* source);
    void updateWorkerState(ServiceWorkerId workerId, ServiceWorkerState state);

    // https://w3c.github.io/ServiceWorker/#get-the-service-worker-object
    ServiceWorker* serviceWorkerObject(ServiceWorkerData* worker);
    // https://w3c.github.io/ServiceWorker/#get-the-service-worker-registration-object
    ServiceWorkerRegistration* registrationObject(
        ServiceWorkerRegistrationData* registration);

    ServiceWorkerEnvironment* serviceWorkerEnvironment() override;
    void runNavigationPreload(NavigationPreloadData* data,
                              Promise* promise) override;

    Optional<ServiceWorkerJob*> findJob(Id<ServiceWorkerJob> id);

    void resolveJobPromise(
        ServiceWorkerJob* job,
        NULLABLE ServiceWorkerRegistrationData* registration);
    void rejectJobPromise(ServiceWorkerJob* job, ExceptionData* errorData);

    void matchRegistration(ServiceWorkerRequest* request,
                           ResourceURL* clientURL);
    void resolveMatchRegistration(ServiceWorkerRequest* request,
                                  ServiceWorkerRegistrationData* registration);

    ServiceWorkerRequest* createRequest(const char* requestName,
                                        Promise* promise);
    NULLABLE ServiceWorkerRequest* findRequest(Id<ServiceWorkerRequest> id);
    void finishRequest(ServiceWorkerRequest* request);

    GCVector<ServiceWorkerRegistration*>& serviceWorkerRegistrations()
    {
        return m_serviceWorkerRegistrations;
    };

private:
    enum class State {
        Started,
        Stopped,
        Disposed,
    };

    ExecutionContext* m_executionContext;
    GCUnorderedMap<Id<ServiceWorkerJob>, ServiceWorkerJob*, IdHash> m_jobMap;
    GCUnorderedMap<Id<ServiceWorkerRequest>, ServiceWorkerRequest*, IdHash>
        m_requestMap;
    State m_state;

    void startRegister(Optional<ResourceURL*> scopeURL, ResourceURL* scriptURL,
                       Promise* p, ServiceWorkerEnvironment* client,
                       WorkerType type,
                       ServiceWorkerUpdateViaCache updateViaCache);

    void scheduleJob(ServiceWorkerJob* job) override;
    ServiceWorkerJob* createJob(
        ServiceWorkerJobType type, NULLABLE String* scopeURL,
        NULLABLE String* scriptURL, Promise* p,
        NULLABLE ServiceWorkerEnvironment* client) override;
    void finishJob(ServiceWorkerJob* job);

    GCVector<ServiceWorker*> m_serviceWorkers;
    GCVector<ServiceWorkerRegistration*> m_serviceWorkerRegistrations;
    Promise* m_readyPromise{ nullptr };
    bool m_readyPromiseResolved{ false };
};
} // namespace Starfish

#endif
