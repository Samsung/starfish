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
    !defined(__StarfishRegistrationManager__)
#define __StarfishRegistrationManager__

namespace Starfish {

class ServiceWorkerClientConnection;
class RegistrationStore;
struct RegistrationStoreData;

class RegistrationManager : public gc {
public:
    RegistrationManager(const std::string& rootPath);

    void refreshRegistrationList(const std::string path = "");

    // https://w3c.github.io/ServiceWorker/#scope-match-algorithm
    Optional<RegistrationStoreData*> matchRegistration(String* clientURL);
    // The service worker host announces these, so a page created later in
    // this process finds registrations made after the process started.
    void activateRegistration(ServiceWorkerData* worker);
    void updateWorkerState(ServiceWorkerId workerId, ServiceWorkerState state);
    void unregisterRegistration(String* scope);

    void startRegisteredServiceWorkerContext(
        ServiceWorkerClientConnection* connection, Id<GlobalScope> id,
        RegistrationStoreData* registration);

private:
    RegistrationStore* m_registrationStore;
    GCVector<RegistrationStoreData*> m_activatedRegistrations;
};

} // namespace Starfish

#endif
