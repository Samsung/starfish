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
    !defined(__StarfishServiceWorkerProcessManager__)
#define __StarfishServiceWorkerProcessManager__

#include "StarfishBase.h"
#include "platform/process/base/ProcessType.h" // PID
#include "core/modules/serviceworker/ServiceWorkerTypes.h"
#include "core/util/Id.h"

#include <future>

namespace Starfish {

class ProcessHost;
class ServiceWorkerClientConnection;
class PerProcess;
class GlobalScope;
class ServiceWorkerAgent;
class PushServiceAgent;
class ServiceWorkerFetchTask;
class FetchEventHandler;
class Blob;
class String;
class RegistrationManager;
class RemoteMessagePort;
class WorkerIPCAddress;

class Window;
class WorkerFetchBridge;
struct RegistrationStoreData;

struct ProcessData {
    ProcessData()
        : pid(-1)
        , connection(nullptr)
    {
    }
    PID pid;
    std::string origin;
    std::string connectionAddress;
    ServiceWorkerClientConnection* connection{ nullptr };
};

class ServiceWorkerProcessManager : public gc {
public:
    static ServiceWorkerProcessManager* instance();

    void init(PerProcess* perProcess);
    void destroy();

    ServiceWorkerClientConnection* getConnection(String* originSerialized);
    bool startWorkerOnThread(std::string scriptURL);
    void registerActiveGlobalScope(Id<GlobalScope> id,
                                   GlobalScope* globalScope);
    void deregisterActiveGlobalScope(Id<GlobalScope> id);
    // A navigation that may still leave the active document alone has a
    // reserved client, whose service worker answers its request. It either
    // becomes an active global scope or is discarded.
    // https://html.spec.whatwg.org/multipage/browsing-the-web.html#navigation-params-reserved-environment
    void reserveClient(GlobalScope* globalScope);
    void discardReservedClient(GlobalScope* globalScope);
    // For a dedicated worker that |creator| starts, which is a client too.
    std::shared_ptr<WorkerFetchBridge> registerWorker(Window* creator,
                                                      String* scriptURL);
    void deregisterWorker(WorkerFetchBridge* bridge);
    Optional<WorkerFetchBridge*> findWorker(Id<GlobalScope> id);
    // Sends the text of a message as it is.
    void sendMessage(const std::string& message);
    // The Clients API lists the most recently focused client first.
    void notifyFocus(Id<GlobalScope> id);
    // Tells the service workers' process of a client, or of its new state.
    void registerClient(GlobalScope* globalScope);
    Optional<Blob*> findBlob(String* blobURL);
    NULLABLE GlobalScope* findGlobalScope(Id<GlobalScope> id);
    GCVector<ServiceWorkerEnvironment*> getSettingsObjects(String* scriptURL);

    PushServiceAgent* pushServiceAgent()
    {
        return m_pushServiceAgent;
    }

    RegistrationManager* registrationManager()
    {
        return m_registrationManager;
    }

    // Kept alive by the process at their other side.
    GCVector<RemoteMessagePort*>& remotePorts()
    {
        return m_remotePorts;
    }

    Optional<FetchEventHandler*> findFetchEventHandler(Id<GlobalScope> id);

private:
    ServiceWorkerProcessManager() = default;
    ~ServiceWorkerProcessManager() = default;

    bool processExist(const std::string identifier);
    // The registration that controls a new client. A blob URL inherits the
    // controller of |creator|.
    Optional<RegistrationStoreData*> matchClient(String* url,
                                                 Optional<Window*> creator);
    void registerWorkerClient(Id<GlobalScope> id);
    // Sets up who handles the fetches of a new client.
    void createFetchEventHandler(GlobalScope* globalScope);
    void sendClient(GlobalScope* globalScope, bool isReserved);

    static ServiceWorkerProcessManager* m_instance;

    PerProcess* m_perProcess{ nullptr };
    WorkerIPCAddress* m_ipcAddress{ nullptr };
    PushServiceAgent* m_pushServiceAgent{ nullptr };
    ServiceWorkerClientConnection* m_connection{ nullptr };
    RegistrationManager* m_registrationManager{ nullptr };
    GCVector<RemoteMessagePort*> m_remotePorts;

    std::unordered_map<std::string, std::shared_ptr<ProcessData>>
        m_mapOriginToProcessData;
    GCUnorderedMap<Id<GlobalScope>, GlobalScope*, IdHash>
        m_mapIdToActiveGlobalScope;
    struct WorkerClient {
        std::shared_ptr<WorkerFetchBridge> bridge;
        std::string url;
    };
    std::unordered_map<Id<GlobalScope>, WorkerClient, IdHash> m_workers;
    // In the order they were created.
    std::vector<Id<GlobalScope>> m_activeGlobalScopeIds;
    // The client last reported to have the focus.
    Id<GlobalScope> m_focusedClientId;
    GCUnorderedMap<Id<GlobalScope>, FetchEventHandler*, IdHash>
        m_fetchEventHandlers;

#if !defined(STARFISH_USE_WORKER_PROCESS)
    std::promise<void> m_promiseStopThreadSignal;
#endif
};
} // namespace Starfish

#endif
