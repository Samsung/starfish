/*
 * Copyright (c) 2024-present Samsung Electronics Co., Ltd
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

#if defined(STARFISH_ENABLE_SHARED_WORKER) && defined(STARFISH_WEBWORKER_HOST)

#include "StarfishConfig.h"
#include "Starfish.h"

#include "core/modules/message_loop/MessageLoop.h"
#include "core/modules/threading/Mutex.h"
#include "core/modules/threading/Locker.h"
#include "core/util/debug/Trace.h"
#include "core/modules/worker/WorkerIPCAddress.h"
#include "core/modules/worker/WorkerConfig.h"
#include "core/modules/worker/PerProcess.h"
#include "core/modules/worker/WorkerHostManager.h"
#include "core/modules/worker/util/LocalStorageHelper.h"
#include "core/modules/sharedworker/SharedWorkerMessage.h"
#include "core/modules/sharedworker/SharedWorkerKey.h"
#include "core/modules/sharedworker/SharedWorkerMessagePortConnection.h"
#include "core/modules/sharedworker/host/SharedWorkerThread.h"
#include "core/modules/sharedworker/host/SharedWorkerGlobalScope.h"
#include "core/modules/sharedworker/host/SharedWorkerAgentServer.h"
#include "core/modules/sharedworker/host/SharedWorkerAgent.h"

namespace Starfish {

WorkerAgent* WorkerAgent::create(Starfish* starfish)
{
    TRACE(SHAREDWORKER);

    if (!WorkerAgent::g_workerAgentInstance) {
        WorkerAgent::g_workerAgentInstance =
            new (NoGC) SharedWorkerAgent(starfish);
    }

    return WorkerAgent::g_workerAgentInstance;
}

SharedWorkerAgent* SharedWorkerAgent::instance()
{
    STARFISH_ASSERT(WorkerAgent::g_workerAgentInstance != nullptr);

    return reinterpret_cast<SharedWorkerAgent*>(
        WorkerAgent::g_workerAgentInstance);
}

SharedWorkerAgent::SharedWorkerAgent(Starfish* starfish)
    : WorkerAgent(starfish)
    , m_messageLoop(MessageLoop::create())
    , m_mutex(new Mutex())
{
    PerProcess* perProcess = m_workerHostManager->perProcess();
    perProcess->initialize();

    m_ipcAddress = new WorkerIPCAddress(
        starfish->storagePathProvider().getSharedWorkerDataDirectoryPath());
    m_ipcAddress->acquire();

    m_server = new SharedWorkerAgentServer(
        perProcess, m_ipcAddress->createIPCAddress(WORKER_IPC_PROCESS_NAME));
}

void SharedWorkerAgent::start()
{
    m_server->start();
}

void SharedWorkerAgent::destroy()
{
    TRACE(SHAREDWORKER);
    if (WorkerAgent::g_workerAgentInstance == nullptr) {
        return;
    }

    if (m_clientFunc) {
        m_clientFunc(WorkerAgentState::Terminated);
    }

    m_server->close();
    m_server->~SharedWorkerAgentServer();
    m_server = nullptr;

    m_ipcAddress->release();

    WorkerAgent::destroy();
}

SharedWorkerThread* SharedWorkerAgent::getWorkerThread(
    const SharedWorkerMessage::RequestGetSharedWorker& message)
{
    const auto& iter = m_workerThreads.find(message.sharedWorkerKey());
    if (iter != m_workerThreads.end()) {
        SharedWorkerThread* thread = iter->second;
        if (!thread->wasTerminated()) {
            return iter->second;
        } else {
            m_workerThreads.erase(iter);
        }
    }

    SharedWorkerThread* thread = new SharedWorkerThread(
        m_starfish, m_messageLoop, message.name(), message.sharedWorkerKey(),
        message.workerHostInitData());

    m_workerThreads.insert({ message.sharedWorkerKey(), thread });

    return thread;
}

uint32_t SharedWorkerAgent::createIdentifier()
{
    IdHash hash;

    while (true) {
        uint32_t identifier = hash(SharedWorkerIdentifier::generate());
        std::string path =
            m_ipcAddress->getIPCHandlePath() + "/" + std::to_string(identifier);
        if (!LocalStorageHelper::File::exists(path)) {
            return identifier;
        }
    }
}

MessagePortConnectionInfo* SharedWorkerAgent::createConnectionInfo(
    uint32_t clientID, uint32_t pid, size_t sharedWorkerKey,
    SharedWorkerThread* thread)
{
    uint32_t identifier = createIdentifier();
    auto* info = new MessagePortConnectionInfo(identifier, clientID, pid,
                                               sharedWorkerKey, thread);

    {
        Locker<Mutex> lock(*m_mutex);
        m_connectionInfos.push_back(info);
    }

    return info;
}

void SharedWorkerAgent::connectWorkerThread(
    const SharedWorkerMessage::RequestGetSharedWorker& message)
{
    STARFISH_ASSERT(m_messageLoop->calledOnValidThread());

    SharedWorkerThread* thread =
        SharedWorkerAgent::instance()->getWorkerThread(message);
    // A shared worker can only accept owners with the same secure context
    // status as its first owner (HTML, "obtain a shared worker").
    if (thread->workerHostInitData().isSecureContext !=
        message.workerHostInitData().isSecureContext) {
        m_server->rejectConnection(message.clientID(), message.pid());
        return;
    }

    MessagePortConnectionInfo* info = createConnectionInfo(
        message.clientID(), message.pid(), message.sharedWorkerKey(), thread);
    if (!thread->isRunning()) {
        thread->startWithIdentifier(info->identifier);
    } else {
        thread->requestSharedWorkerConnection(info);
    }
}

void SharedWorkerAgent::didGlobalScopeConnected(
    SharedWorkerGlobalScope* globalScope,
    SharedWorkerMessagePortConnection* connection)
{
    STARFISH_ASSERT(!m_messageLoop->calledOnValidThread());

    m_messageLoop->addIdlerWithNoGCRootingInOtherThread(
        nullptr,
        [](size_t handle, void* data, void* data1) {
            auto* connection =
                static_cast<SharedWorkerMessagePortConnection*>(data1);

            SharedWorkerAgent::instance()
                ->server()
                ->responseShareWorkerConnection(connection);
        },
        globalScope, connection);
}

Optional<MessagePortConnectionInfo*> SharedWorkerAgent::getConnectionInfo(
    uint32_t identifier)
{
    Locker<Mutex> lock(*m_mutex);

    const auto& iter =
        std::find_if(m_connectionInfos.begin(), m_connectionInfos.end(),
                     [identifier](MessagePortConnectionInfo* info) {
                         return info->identifier == identifier;
                     });

    if (iter != m_connectionInfos.end()) {
        return *iter;
    }

    return Optional<MessagePortConnectionInfo*>();
}

void SharedWorkerAgent::closeSharedWorker(uint32_t pid)
{
    TRACE(SHAREDWORKER, pid);
    STARFISH_ASSERT(m_messageLoop->calledOnValidThread());

    for (const auto& iter : m_workerThreads) {
        iter.second->closeSharedWorkerConnection(pid);
    }

    removeConnectionInfoByPid(pid);
}

void SharedWorkerAgent::removeConnectionInfoByPid(uint32_t pid)
{
    Locker<Mutex> lock(*m_mutex);

    m_connectionInfos.erase(
        std::remove_if(m_connectionInfos.begin(), m_connectionInfos.end(),
                       [pid](MessagePortConnectionInfo* info) {
                           return info->pid == pid;
                       }),
        m_connectionInfos.end());
}

void SharedWorkerAgent::removeConnectionInfoBySharedWorkerKey(
    size_t sharedWorkerKey)
{
    Locker<Mutex> lock(*m_mutex);

    m_connectionInfos.erase(
        std::remove_if(m_connectionInfos.begin(), m_connectionInfos.end(),
                       [sharedWorkerKey](MessagePortConnectionInfo* info) {
                           return info->sharedWorkerKey == sharedWorkerKey;
                       }),
        m_connectionInfos.end());
}

void SharedWorkerAgent::terminateWorkerThreadInOtherThread(
    size_t sharedWorkerKey)
{
    TRACE(SHAREDWORKER, sharedWorkerKey);
    STARFISH_ASSERT(!m_messageLoop->calledOnValidThread());

    struct Param {
        size_t sharedWorkerKey;
    };
    Param* p = new Param();
    p->sharedWorkerKey = sharedWorkerKey;

    m_messageLoop->addIdlerWithNoGCRootingInOtherThread(
        nullptr,
        [](size_t handle, void* data) {
            auto* p = static_cast<Param*>(data);

            SharedWorkerAgent::instance()->terminateWorkerThread(
                p->sharedWorkerKey);

            delete p;
        },
        p);
}

void SharedWorkerAgent::terminateWorkerThread(size_t sharedWorkerKey)
{
    TRACE(SHAREDWORKER, sharedWorkerKey);
    STARFISH_ASSERT(m_messageLoop->calledOnValidThread());

    const auto& iter = m_workerThreads.find(sharedWorkerKey);
    if (iter == m_workerThreads.end()) {
        return;
    }

    iter->second->terminate();

    m_workerThreads.erase(iter);

    removeConnectionInfoBySharedWorkerKey(sharedWorkerKey);
}

} // namespace Starfish

#endif
