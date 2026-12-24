/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd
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

#include "StarfishConfig.h"
#include "core/dom/DOMException.h"
#include "core/modules/serviceworker/MessageServiceWorker.h"
#include "core/modules/serviceworker/host/Client.h"
#include "core/modules/serviceworker/host/ServiceWorkerAgent.h"
#include "core/modules/serviceworker/host/ServiceWorkerGlobalScope.h"
#include "core/modules/serviceworker/host/ServiceWorkerHostJobHandler.h"
#include "core/modules/serviceworker/host/ServiceWorkerServer.h"
#include "core/modules/serviceworker/ServiceWorkerData.h"

namespace Starfish {

Client::Client(ServiceWorkerGlobalScope* globalScope, ServiceWorkerClientId id,
               ServiceWorkerClientEntry* entry)
    : ScriptWrappable(this)
    , m_globalScope(globalScope)
    , m_id(id)
    , m_url(entry->url)
    , m_isNested(entry->parentId.isValid())
    , m_isWorker(entry->isWorker)
{
}

ScriptBindingInstance* Client::scriptBindingInstance()
{
    return m_globalScope->scriptBindingInstance();
}

String* Client::id() const
{
    std::string id = m_id.toString();
    return String::fromUTF8(id.data(), id.size());
}

String* Client::frameType() const
{
    if (m_isWorker) {
        return String::fromUTF8("none");
    }
    // A page cannot open an auxiliary browsing context here.
    return m_isNested ? String::fromUTF8("nested")
                      : String::fromUTF8("top-level");
}

String* Client::type() const
{
    return String::fromUTF8(m_isWorker ? "worker" : "window");
}

void Client::postMessage(ScriptValue message, GCVector<ScriptObject>& transfer)
{
    // https://w3c.github.io/ServiceWorker/#client-postmessage-options
    auto handler =
        ServiceWorkerAgent::instance()->serviceWorkerServer()->jobHandler();
    auto client = handler->clients().find(m_id);
    if (client == handler->clients().end()) {
        return;
    }
    // 3. Let serializeWithTransferResult be
    //    StructuredSerializeWithTransfer(message, options["transfer"]).
    //    Rethrow any exceptions.
    auto data = new ServiceWorkerMessageData();
    data->clientId = m_id;
    data->workerId = m_globalScope->serviceWorkerData()->id;
    data->registrationId = m_globalScope->serviceWorkerData()->registrationId;
    data->scriptURL = m_globalScope->serviceWorkerData()->scriptURL;
    data->serialize(m_globalScope->executionContext(), message, transfer,
                    client->second->connection);
    // 4. Run the following steps in parallel: ... queue a task on the
    //    client's event loop; the client lives in another process.
    handler->postMessageToClient(data);
}

} // namespace Starfish

#endif
