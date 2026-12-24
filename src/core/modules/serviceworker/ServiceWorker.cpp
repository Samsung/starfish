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

#ifdef STARFISH_ENABLE_SERVICE_WORKER

#include "StarfishConfig.h"
#include "Starfish.h"
#include "core/modules/serviceworker/ServiceWorker.h"
#include "core/dom/DOMException.h"
#include "core/dom/ExecutionContext.h"
#include "core/page/GlobalScope.h"
#include "core/modules/serviceworker/MessageServiceWorker.h"
#if defined(STARFISH_WEBWORKER_HOST)
#include "core/modules/serviceworker/host/ServiceWorkerAgent.h"
#include "core/modules/serviceworker/host/ServiceWorkerGlobalScope.h"
#include "core/modules/serviceworker/host/ServiceWorkerHostJobHandler.h"
#include "core/modules/serviceworker/host/ServiceWorkerServer.h"
#endif
#if defined(STARFISH_WEBWORKER_NOT_HOST)
#include "core/modules/serviceworker/client/ServiceWorkerClientConnection.h"
#include "core/modules/serviceworker/client/ServiceWorkerProcessManager.h"
#endif

namespace Starfish {

DEFINE_EVENT_LISTENER(ServiceWorker, statechange);

String* ServiceWorker::scriptURL() const
{
    STARFISH_ASSERT(m_data != nullptr);

    return m_data->scriptURL;
}

String* ServiceWorker::state() const
{
    STARFISH_ASSERT(m_data != nullptr);

    switch (m_data->state) {
    case ServiceWorkerState::Parsed:
        return String::createASCIIString("parsed");
    case ServiceWorkerState::Installing:
        return String::createASCIIString("installing");
    case ServiceWorkerState::Installed:
        return String::createASCIIString("installed");
    case ServiceWorkerState::Activating:
        return String::createASCIIString("activating");
    case ServiceWorkerState::Activated:
        return String::createASCIIString("activated");
    case ServiceWorkerState::Redundant:
        return String::createASCIIString("redundant");
    }
    STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
}

void ServiceWorker::postMessage(ScriptValue message,
                                GCVector<ScriptObject>& transfer)
{
    // https://w3c.github.io/ServiceWorker/#service-worker-postmessage-options
    // 2. If serviceWorker's state is "redundant", then return.
    if (m_data->state == ServiceWorkerState::Redundant) {
        return;
    }
#if defined(STARFISH_WEBWORKER_NOT_HOST)
    auto connection = ServiceWorkerProcessManager::instance()->getConnection(
        m_executionContext->baseURL()->baseURI());
#else
    // Both service workers are in this process.
    Optional<ServiceWorkerPeerConnection*> connection;
#endif
    // 4. Let serializeWithTransferResult be
    //    StructuredSerializeWithTransfer(message, options["transfer"]).
    //    Rethrow any exceptions.
    auto data = new ServiceWorkerMessageData();
    data->clientId = m_executionContext->globalScope()->uid();
    data->workerId = m_data->id;
    data->registrationId = m_data->registrationId;
    data->scriptURL = m_data->scriptURL;
    data->serialize(m_executionContext, message, transfer, connection);
    // 5. ... queue a task on the service worker's event loop to dispatch an
    //    ExtendableMessageEvent; the service worker lives in another process.
#if defined(STARFISH_WEBWORKER_NOT_HOST)
    connection->postMessageToServiceWorker(data);
    data->didSend();
#else
    ServiceWorkerAgent::instance()
        ->serviceWorkerServer()
        ->jobHandler()
        ->postMessageToServiceWorker(data, NullOption,
                                     static_cast<ServiceWorkerGlobalScope*>(
                                         m_executionContext->globalScope())
                                         ->serviceWorkerData());
#endif
}

ExecutionContext* ServiceWorker::executionContext() const
{
    return m_executionContext;
}
} // namespace Starfish

#endif // #ifdef STARFISH_ENABLE_SERVICE_WORKER
