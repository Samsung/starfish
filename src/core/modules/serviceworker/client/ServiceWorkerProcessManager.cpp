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

#include "StarfishConfig.h"
#include "Starfish.h"
#include "StoragePathProvider.h"

#include "core/util/Id.h"
#include "core/util/Archivable.h"
#include "core/page/GlobalScope.h"
#include "core/page/WebBase.h"
#include "platform/file/PlatformFile.h"
#include "platform/process/base/ProcessType.h"
#include "platform/process/base/Process.h"
#include "core/modules/networking/Socket.h"
#include "core/modules/threading/IRunnable.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/modules/threading/AdaptedThread.h"
#include "core/modules/threading/ThreadPool.h"
#include "core/dom/ExecutionContext.h"
#include "core/dom/Document.h"
#include "core/page/BrowsingContext.h"
#include "core/page/Window.h"
#include "core/dom/WebOrigin.h"

#include "core/modules/worker/WorkerConfig.h"
#include "core/modules/worker/PerProcess.h"
#include "core/modules/worker/WorkerSettings.h"
#include "core/modules/worker/WorkerIPCAddress.h"
#include "core/modules/worker/util/network/IORunnable.h"
#include "core/modules/worker/util/network/Connection.h"
#include "core/modules/serviceworker/Message.h"
#include "core/modules/serviceworker/ServiceWorkerTypes.h"
#include "core/modules/serviceworker/MessageServiceWorker.h"
#include "core/modules/serviceworker/ConnectionInterface.h"
#include "core/modules/serviceworker/ServiceWorkerRegistrationData.h"
#include "core/modules/serviceworker/client/ServiceWorkerClientConnection.h"
#include "core/modules/serviceworker/client/FetchEventHandler.h"
#include "core/modules/serviceworker/client/WorkerFetchBridge.h"

#if !defined(STARFISH_USE_WORKER_PROCESS)
#include "core/modules/serviceworker/host/ServiceWorkerServerInterface.h"
#include "core/modules/serviceworker/host/ServiceWorkerServer.h"
namespace LWEDelegate {
extern Starfish::Starfish* g_starfishInstance;
}
#endif
#include "core/modules/serviceworker/ServiceWorker.h"
#include "core/modules/serviceworker/client/RegistrationManager.h"
#include "core/modules/serviceworker/RegistrationStore.h"
#include "core/modules/serviceworker/client/ServiceWorkerProcessManager.h"

#include "core/modules/serviceworker/push/PushServiceAgent.h"
#include <EscargotPublic.h>

#include "core/modules/serviceworker/util/MessageQueue/MessageQueue.h"
#include "core/modules/serviceworker/host/ServiceWorkerAgent.h"

#include <sys/stat.h>

#ifdef STARFISH_ENABLE_SERVICE_WORKER

using Escargot::Globals;

namespace Starfish {

#define SERVICE_WORKER_THREAD_POOL_SIZE 1

ServiceWorkerProcessManager* ServiceWorkerProcessManager::m_instance = nullptr;

ServiceWorkerProcessManager* ServiceWorkerProcessManager::instance()
{
    if (m_instance == nullptr) {
        m_instance = new ServiceWorkerProcessManager();
    }
    return m_instance;
}

void ServiceWorkerProcessManager::init(PerProcess* perProcess)
{
    TRACE_SCOPE(SVCWORKER);
    STARFISH_ASSERT(perProcess);

    Message::init();

    // For service workers, the PerProcess must always be initialized to
    // check app installation before the web page is loaded.
    m_perProcess = perProcess;
    m_perProcess->initialize();

    std::string dataDirPath = perProcess->starfish()
                                  ->storagePathProvider()
                                  .getServiceWorkerDataDirectoryPath();
    std::string ipcDataPath =
        PlatformFileUtil::joinPath(dataDirPath, WORKER_IPC_PROCESS_NAME);

    m_ipcAddress = new WorkerIPCAddress(ipcDataPath);

    m_pushServiceAgent = new PushServiceAgent();
    m_registrationManager = new RegistrationManager(dataDirPath);
}

void ServiceWorkerProcessManager::destroy()
{
    TRACE_SCOPE(SVCWORKER);
#if !defined(STARFISH_USE_WORKER_PROCESS)
    m_promiseStopThreadSignal.set_value();
#endif
}

static const int kMessageQueueTimeout = 500;

bool ServiceWorkerProcessManager::startWorkerOnThread(std::string scriptURL)
{
    TRACE_SCOPE(SVCWORKER);
    STARFISH_ASSERT(Globals::supportsThreading());

#if !defined(STARFISH_USE_WORKER_PROCESS)
    // TODO: create a Runnable for this thread once verified.
    std::thread(
        [](PerProcess* perProcess, std::future<void>&& stopTask) {
            TRACE0(SVCWORKER, "Worker thread starts");

            Globals::initializeThread();

            auto messageQueue = std::make_unique<MessageQueue>();

            // TODO: create global variables that a starfish instance has.
            // We can not use the starfish instance on the main thread.
            Starfish* starfish = nullptr;
            ServiceWorkerAgent* agent =
                ServiceWorkerAgent::create(starfish, perProcess);

            // start a message loop
            messageQueue->run(kMessageQueueTimeout, [&]() -> bool {
                // TODO: create a StopTask and push it into this queue.
                if (stopTask.wait_for(std::chrono::milliseconds(1)) !=
                    std::future_status::timeout) {
                    messageQueue->stop();
                    return false;
                }
                return true;
            });

            agent->destroy();

            TRACE0(SVCWORKER, "Worker thread ends");
        },
        m_perProcess, std::move(m_promiseStopThreadSignal.get_future()))
        .detach();
    return true;
#else
    return false;
#endif
}

// TODO: There should be a better place for this.
// Seemingly, PlatformFile can't check accessibility well in case
// a type of a given file is for a pipe or a socket.
static bool isFile(const std::string& name)
{
    struct stat buffer;
    return (stat(name.c_str(), &buffer) == 0);
}

bool ServiceWorkerProcessManager::processExist(const std::string identifier)
{
#if !defined(STARFISH_USE_WORKER_PROCESS)
    STARFISH_ASSERT_NOT_REACHED();
#endif
    // Here we use the socket handle promised exists.
    auto handlePath = m_ipcAddress->getIPCHandlePath(identifier);
    bool exist = isFile(handlePath);
    TRACE(SVCWORKER, "result: ", exist);
    return exist;
}

ServiceWorkerClientConnection* ServiceWorkerProcessManager::getConnection(
    String* originSerialized)
{
    TRACE_SCOPE(SVCWORKER);
    STARFISH_ASSERT(originSerialized != nullptr);

    std::string origin = CSTR(originSerialized);

    std::shared_ptr<ProcessData> processData = nullptr;

#ifdef SERVICE_WORKER_USE_SINGLE_HOST_CONNECTION
    std::string connectionName = WORKER_IPC_PROCESS_NAME;
#else
    std::string connectionName = Base64Utils::encodeBase64(origin);
#endif

    TRACE(SVCWORKER, "origin", origin);
    TRACE(SVCWORKER, "ipc connectionName", connectionName);

    // check if a process for this origin exists
    auto it = m_mapOriginToProcessData.find(origin);
    if (it == m_mapOriginToProcessData.end()) {
        processData = std::make_shared<ProcessData>();
        m_mapOriginToProcessData.insert(std::make_pair(origin, processData));

#if !defined(STARFISH_USE_WORKER_PROCESS)
        startWorkerOnThread("");
#else
        auto workerProcessExecutor =
            m_perProcess->workerSettings()->serviceWorkerProcessExecutor();
        if (workerProcessExecutor) {
            if (!workerProcessExecutor()) {
                STARFISH_LOG_ERROR("Fail to launch Service Worker process");
            }
        } else {
            // TODO: extract process creation
            // TODO: check if instance exists
            // create an arguments
            std::vector<std::string> args;

            // TODO: use a constant executable name
            args.push_back("./Starfish-serviceworker");
            args.push_back("--debug-worker=" +
                           GlobalOptions::instance().get("DEBUG_WORKER"));
            // They meet at a socket in this directory.
            args.push_back("--data-dir=" + m_perProcess->starfish()
                                               ->storagePathProvider()
                                               .getStorageDirectoryPath());

            if (!processExist(connectionName)) {
                if (ProcessUtil::launchProcess(args, &processData->pid) ==
                    true) {
                    TRACE(SVCWORKER, "launchProcess: success");
                } else {
                    TRACE(SVCWORKER, "launchProcess: fail");
                }
            }
        }

#endif

    } else {
        processData = it->second;
    }

    STARFISH_ASSERT(processData != nullptr);

    std::string address = m_ipcAddress->createIPCAddress(connectionName);

    if (m_connection != nullptr) {
        processData->connection = m_connection;
    } else {
        if (processData->connection == nullptr) {
            processData->connection = new ServiceWorkerClientConnection();
            m_perProcess->ioRunnable()->addClient(processData->connection);
            processData->connection->socket()->connect(address.c_str());
        }
#ifdef SERVICE_WORKER_USE_SINGLE_HOST_CONNECTION
        if (m_connection == nullptr) {
            m_connection = processData->connection;
            // The clients created before there was a connection.
            for (auto id : m_activeGlobalScopeIds) {
                registerClient(m_mapIdToActiveGlobalScope[id]);
            }
            for (const auto& worker : m_workers) {
                registerWorkerClient(worker.first);
            }
        }
#endif
    }

    STARFISH_ASSERT(processData->connection != nullptr);

    TRACE(SVCWORKER, "client: connect: ", address.c_str());
    TRACE(SVCWORKER, "client: origin: ", origin.c_str());

    return processData->connection;
}

GCVector<ServiceWorkerEnvironment*>
ServiceWorkerProcessManager::getSettingsObjects(String* scriptURL)
{
    TRACE_SCOPE(SVCWORKER);
    // Let settingsObjects be all environment settings objects whose origin is
    // worker's script url's origin.
    // The origin, not the script's directory: a page outside the script's
    // directory still observes the worker's state changes.
    auto origin = WebOrigin::createDocumentOrigin(new ResourceURL(scriptURL));
    GCVector<ServiceWorkerEnvironment*> settingsObjects;
    for (const auto& entry : m_mapIdToActiveGlobalScope) {
        auto executionContext = entry.second->executionContext();
        if (executionContext &&
            origin->isSameOrigin(executionContext->webOrigin())) {
            settingsObjects.push_back(executionContext);
        }
    }
    return settingsObjects;
}

void ServiceWorkerProcessManager::registerActiveGlobalScope(
    Id<GlobalScope> id, GlobalScope* globalScope)
{
    TRACE_SCOPE(SVCWORKER);
    STARFISH_ASSERT(globalScope != nullptr);

    TRACE(CLIENT, "1: ", CSTR(globalScope->executionContext()->urlString()));

    if (m_mapIdToActiveGlobalScope.insert(std::make_pair(id, globalScope))
            .second) {
        m_activeGlobalScopeIds.push_back(id);
    }

    // A reserved client has it already.
    if (!findFetchEventHandler(id)) {
        createFetchEventHandler(globalScope);
    }

    registerClient(globalScope);
}

void ServiceWorkerProcessManager::reserveClient(GlobalScope* globalScope)
{
    createFetchEventHandler(globalScope);
    sendClient(globalScope, true);
}

void ServiceWorkerProcessManager::discardReservedClient(
    GlobalScope* globalScope)
{
    // An answer that comes later finds no handler and is dropped.
    m_fetchEventHandlers.erase(globalScope->uid());
    if (m_connection) {
        m_connection->updateServiceWorkerClient(new ContextRequestData(
            globalScope->uid(), ServiceWorkerClientRequestType::Unregister,
            ServiceWorkerRegistrationId()));
    }
}

void ServiceWorkerProcessManager::createFetchEventHandler(
    GlobalScope* globalScope)
{
    auto id = globalScope->uid();
    auto fetchEventHandler = new FetchEventHandler();
    m_fetchEventHandlers.insert(std::make_pair(id, fetchEventHandler));

    // shortcut: the parent, which is who sets the src, is taken to be the
    // creator of a blob URL; use the real one once the URL's entry knows it.
    auto context = globalScope->executionContext();
    Optional<Window*> creator;
    if (context->hasDocument()) {
        auto parent =
            context->document()->browsingContext()->parentBrowsingContext();
        if (parent && parent->document()->webOrigin()->isSameOrigin(
                          context->webOrigin())) {
            creator = parent->window();
        }
    }

    auto registration = matchClient(context->urlString(), creator);
    if (registration) {
        auto scope = registration->scopeURL;
        TRACEF(CLIENT, "'%s' is a registered service worker.", CSTR(scope));
        TRACE(CLIENT, "ServiceWorker network mode");

        auto connection = getConnection(scope);
        m_registrationManager->startRegisteredServiceWorkerContext(
            connection, id, registration.getValue());
        fetchEventHandler->start(connection, scope);
        fetchEventHandler->setFetchFromServiceWorker(true);
        fetchEventHandler->setController(registration->activeWorker);
    } else {
        TRACE(CLIENT, "Starfish network mode");
    }
}

Optional<RegistrationStoreData*> ServiceWorkerProcessManager::matchClient(
    String* url, Optional<Window*> creator)
{
    // https://html.spec.whatwg.org/#navigate-fetch
    if (creator && url->startsWith("blob:")) {
        auto handler = findFetchEventHandler(creator->uid());
        if (!handler || !handler->controller()) {
            return NullOption;
        }
        url = handler->controller()->scopeURL;
    }
    return m_registrationManager->matchRegistration(url);
}

std::shared_ptr<WorkerFetchBridge> ServiceWorkerProcessManager::registerWorker(
    Window* creator, String* scriptURL)
{
    auto registration = matchClient(scriptURL, creator);
    auto id = Id<GlobalScope>::generate();
    auto bridge = std::make_shared<WorkerFetchBridge>(
        creator->webBase()->messageLoop(), id,
        registration ? CSTR(registration->scopeURL) : "");
    m_workers.insert(std::make_pair(
        id, WorkerClient{ bridge, std::string(CSTR(scriptURL)) }));
    if (registration) {
        m_registrationManager->startRegisteredServiceWorkerContext(
            getConnection(registration->scopeURL), id, registration.value());
    }
    registerWorkerClient(id);
    return bridge;
}

void ServiceWorkerProcessManager::registerWorkerClient(Id<GlobalScope> id)
{
    if (!m_connection) {
        return;
    }
    auto& url = m_workers.at(id).url;
    auto data =
        new ContextRequestData(id, ServiceWorkerClientRequestType::Register,
                               ServiceWorkerRegistrationId(),
                               String::fromUTF8(url.data(), url.size()));
    data->isWorker = true;
    m_connection->updateServiceWorkerClient(data);
}

void ServiceWorkerProcessManager::deregisterWorker(WorkerFetchBridge* bridge)
{
    m_workers.erase(bridge->clientId());
    if (m_connection) {
        m_connection->updateServiceWorkerClient(new ContextRequestData(
            bridge->clientId(), ServiceWorkerClientRequestType::Unregister,
            ServiceWorkerRegistrationId()));
    }
}

Optional<WorkerFetchBridge*> ServiceWorkerProcessManager::findWorker(
    Id<GlobalScope> id)
{
    auto worker = m_workers.find(id);
    if (worker == m_workers.end()) {
        return NullOption;
    }
    return worker->second.bridge.get();
}

void ServiceWorkerProcessManager::sendMessage(const std::string& message)
{
    m_connection->send(message.c_str(), message.size() + 1);
}

void ServiceWorkerProcessManager::registerClient(GlobalScope* globalScope)
{
    if (findGlobalScope(globalScope->uid())) {
        sendClient(globalScope, false);
    }
}

void ServiceWorkerProcessManager::sendClient(GlobalScope* globalScope,
                                             bool isReserved)
{
    // The Clients API enumerates every client, controlled or not.
    if (!m_connection) {
        return;
    }
    auto context = globalScope->executionContext();
    auto data = new ContextRequestData(
        globalScope->uid(), ServiceWorkerClientRequestType::Register,
        ServiceWorkerRegistrationId(), context->urlString());
    data->isReserved = isReserved;
    if (context->hasDocument()) {
        data->isVisible = !context->document()->hidden();
        auto browsingContext = context->document()->browsingContext();
        if (browsingContext && !browsingContext->isTopLevelBrowsingContext()) {
            data->parentId =
                browsingContext->parentBrowsingContext()->window()->uid();
        }
    }
    m_connection->updateServiceWorkerClient(data);
}

Optional<Blob*> ServiceWorkerProcessManager::findBlob(String* blobURL)
{
    BlobURLStore entry;
    if (!WebBase::stringToBlobURLString(blobURL, entry)) {
        return NullOption;
    }
    for (const auto& item : m_mapIdToActiveGlobalScope) {
        // A blob URL of an opaque origin is for its own environment only.
        if (item.second->webBase()->isValidBlobURL(entry) &&
            !entry.m_environmentOrigin->isOpaque()) {
            return static_cast<Blob*>(entry.m_blob);
        }
    }
    return NullOption;
}

void ServiceWorkerProcessManager::notifyFocus(Id<GlobalScope> id)
{
    if (m_connection && !(m_focusedClientId == id)) {
        m_focusedClientId = id;
        m_connection->updateServiceWorkerClient(
            new ContextRequestData(id, ServiceWorkerClientRequestType::Focus,
                                   ServiceWorkerRegistrationId()));
    }
}

void ServiceWorkerProcessManager::deregisterActiveGlobalScope(
    Id<GlobalScope> id)
{
    TRACE_SCOPE(SVCWORKER);
    // find activeWorker
    auto globalScope = findGlobalScope(id);

    STARFISH_ASSERT(globalScope != nullptr);

    TRACE(CLIENT, "1: ", CSTR(globalScope->executionContext()->urlString()));

    m_mapIdToActiveGlobalScope.erase(id);
    m_activeGlobalScopeIds.erase(std::remove(m_activeGlobalScopeIds.begin(),
                                             m_activeGlobalScopeIds.end(), id),
                                 m_activeGlobalScopeIds.end());

    if (GlobalOptions::instance().has("--leave-ipc-handle") == false) {
        if (m_connection != nullptr) {
            auto executionContext = globalScope->executionContext();
            auto activeServiceWorker = executionContext->activeServiceWorker();
            auto registrationId =
                activeServiceWorker
                    ? activeServiceWorker->data()->registrationId
                    : ServiceWorkerRegistrationId();

            m_connection->updateServiceWorkerClient(new ContextRequestData(
                id, ServiceWorkerClientRequestType::Unregister,
                registrationId));
        }
    } else {
        TRACE(IPC, "Not send unregistering service worker");
    }
}

NULLABLE GlobalScope* ServiceWorkerProcessManager::findGlobalScope(
    Id<GlobalScope> id)
{
    TRACE_SCOPE(SVCWORKER);
    auto it = m_mapIdToActiveGlobalScope.find(id);
    if (it == m_mapIdToActiveGlobalScope.end()) {
        return nullptr;
    }
    return it->second;
}

Optional<FetchEventHandler*> ServiceWorkerProcessManager::findFetchEventHandler(
    Id<GlobalScope> id)
{
    auto it = m_fetchEventHandlers.find(id);

    if (it == m_fetchEventHandlers.end()) {
        TRACE_SCOPE(SVCWORKER);
        return nullptr;
    }
    return it->second;
}

} // namespace Starfish

#endif // #ifdef STARFISH_ENABLE_SERVICE_WORKER
