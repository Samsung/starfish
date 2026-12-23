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

#include "core/modules/worker/WorkerConfig.h"
#include "core/modules/worker/util/LocalStorageHelper.h"
#include "core/modules/serviceworker/RegistrationStore.h"
#include "core/modules/serviceworker/ServiceWorkerData.h"
#include "core/modules/serviceworker/client/ServiceWorkerClientConnection.h"
#include "core/modules/serviceworker/client/ServiceWorkerProcessManager.h"
#include "core/modules/serviceworker/client/RegistrationManager.h"

namespace Starfish {

RegistrationManager::RegistrationManager(const std::string& rootPath)
    : m_registrationStore(new RegistrationStoreLocalStorage(rootPath))
{
    refreshRegistrationList();
}

void RegistrationManager::refreshRegistrationList(const std::string path)
{
    if (!path.empty()) {
        LocalStorageHelper::File::mkdirIfNotExists(path);
        m_registrationStore->setWorkingPath(path);
    }
    m_registrationStore->loadRegistrationList();
    m_activatedRegistrations.clear();
    m_registrationStore->activatedRegistrations(m_activatedRegistrations);
}

Optional<RegistrationStoreData*> RegistrationManager::matchRegistration(
    String* clientURL)
{
    // The longest scope that prefixes the client URL wins.
    Optional<RegistrationStoreData*> match;
    for (auto registration : m_activatedRegistrations) {
        if (clientURL->startsWith(registration->scopeURL) &&
            (!match ||
             registration->scopeURL->length() > match->scopeURL->length())) {
            match = registration;
        }
    }
    return match;
}

void RegistrationManager::activateRegistration(String* scope, String* scriptURL)
{
    TRACE(CLIENT, CSTR(scope), CSTR(scriptURL));
    for (auto registration : m_activatedRegistrations) {
        if (registration->scopeURL->equals(scope)) {
            registration->scriptURL = scriptURL;
            return;
        }
    }
    auto registration = new RegistrationStoreData();
    registration->scopeURL = scope;
    registration->scriptURL = scriptURL;
    m_activatedRegistrations.push_back(registration);
}

void RegistrationManager::unregisterRegistration(String* scope)
{
    TRACE(CLIENT, CSTR(scope));
    for (auto it = m_activatedRegistrations.begin();
         it != m_activatedRegistrations.end(); it++) {
        if ((*it)->scopeURL->equals(scope)) {
            m_activatedRegistrations.erase(it);
            return;
        }
    }
}

void RegistrationManager::startRegisteredServiceWorkerContext(
    ServiceWorkerClientConnection* connection, Id<GlobalScope> id,
    RegistrationStoreData* registration)
{
    TRACE(CLIENT);

    auto worker = new ServiceWorkerData();
    worker->clientContextId = id;
    worker->scopeURL = registration->scopeURL;
    worker->scriptURL = registration->scriptURL;

    connection->startServiceWorkerContext(worker);
}

} // namespace Starfish

#endif // #ifdef STARFISH_ENABLE_SERVICE_WORKER
