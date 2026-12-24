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
    !defined(__StarfishServiceWorkerRegistration__)
#define __StarfishServiceWorkerRegistration__

#include "core/util/Archivable.h"
#include "core/modules/serviceworker/ServiceWorkerTypes.h"
#include "core/modules/serviceworker/ServiceWorkerJob.h"
#include "core/modules/serviceworker/ServiceWorker.h"
#include "core/modules/serviceworker/client/ServiceWorkerJobClientInterface.h"
#include "core/modules/serviceworker/push/PushManager.h"
#include "core/modules/serviceworker/notification/NotificationOptions.h"
#include "core/dom/EventTarget.h"

namespace Starfish {

class ServiceWorker;
class ServiceWorkerData;
class String;
class ServiceWorkerRegistrationData;
class NavigationPreloadManager;

class ServiceWorkerRegistration : public EventTarget {
public:
    ServiceWorkerRegistration(ExecutionContext* executionContext,
                              ServiceWorkerJobClientInterface* client);

    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(ServiceWorkerRegistration);

    virtual ExecutionContext* executionContext() const override;

    String* scope() const;                         // binding interface
    String* updateViaCache() const;                // binding interface
    ServiceWorker* installing() const;             // binding interface
    ServiceWorker* waiting() const;                // binding interface
    ServiceWorker* active() const;                 // binding interface
    Promise* unregister();                         // binding interface
    Promise* update();                             // binding interface
    NavigationPreloadManager* navigationPreload(); // binding interface
#if defined(STARFISH_ENABLE_SERVICE_WORKER_NOTIFICATION)
    Promise* showNotification(String* title); // binding interface
    Promise* showNotification(
        String* title, NotificationOptions& options); // binding interface
#endif
    void updateRegistrationState(ServiceWorkerRegistrationState state,
                                 ServiceWorker* serviceWorker);

    DEFINE_GETTER_SETTER(ServiceWorkerRegistrationData*, data, Data);
    DEFINE_GETTER_SETTER(PushManager*, pushManager, PushManager);
    DEFINE_GETTER(ServiceWorkerJobClientInterface*, jobClient);

#define VIRTUAL
#define OVERRIDE
    DECLARE_EVENT_LISTENER(updatefound);
#undef VIRTUAL
#undef OVERRIDE

private:
    ExecutionContext* m_executionContext;
    ServiceWorker* m_installingWorker;
    ServiceWorker* m_waitingWorker;
    ServiceWorker* m_activeWorker;

    ServiceWorkerRegistrationData* m_data;
    ServiceWorkerJobClientInterface* m_jobClient;
    PushManager* m_pushManager;
    Optional<NavigationPreloadManager*> m_navigationPreload;
};
} // namespace Starfish

#endif
