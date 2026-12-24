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
    !defined(__StarfishNavigationPreloadManager__)
#define __StarfishNavigationPreloadManager__

#include "binding/ScriptWrappable.h"
#include "core/modules/serviceworker/ServiceWorkerTypes.h"
#include "core/util/Archivable.h"
#include "core/util/Archiver.h"

namespace Starfish {

class ServiceWorkerRegistration;

// An operation on a registration's navigation preload, and its result. The
// registration is in the service worker process.
class NavigationPreloadData : public Archivable {
public:
    enum class Operation : unsigned {
        Enable,
        Disable,
        SetHeaderValue,
        GetState,
    };

    DEFINE_ARCHIVE_ID_GETTER(NavigationPreloadData);

    ServiceWorkerRegistrationId registrationId;
    Operation operation{ Operation::GetState };
    bool enabled{ false };
    String* headerValue{ String::emptyString };
    // The registration has no active worker.
    bool isInvalidState{ false };

    void archive(Archiver& ar) override
    {
        ar.MemberId("registrationId", registrationId);
        ar.MemberEnum("operation", operation);
        ar.Member("enabled") & enabled;
        ar.Member("headerValue") & headerValue;
        ar.Member("isInvalidState") & isInvalidState;
    }

    // Settles the promise that the operation returned to script.
    void settle(ExecutionContext* executionContext, Promise* promise);
};

// https://w3c.github.io/ServiceWorker/#navigation-preload-manager
class NavigationPreloadManager : public ScriptWrappable {
public:
    explicit NavigationPreloadManager(ServiceWorkerRegistration* registration);
    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(NavigationPreloadManager)

    Promise* enable();
    Promise* disable();
    Promise* setHeaderValue(String* value);
    Promise* getState();

private:
    Promise* run(NavigationPreloadData::Operation operation,
                 String* value = String::emptyString);

    ServiceWorkerRegistration* m_registration;
};

} // namespace Starfish

#endif
