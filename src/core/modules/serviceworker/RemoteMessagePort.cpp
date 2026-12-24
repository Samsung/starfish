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

#if defined(STARFISH_ENABLE_SERVICE_WORKER)

#include "StarfishConfig.h"
#include "core/dom/DOMException.h"
#include "core/dom/ExecutionContext.h"
#include "core/dom/MessageEvent.h"
#include "core/modules/serviceworker/RemoteMessagePort.h"
#if defined(STARFISH_WEBWORKER_HOST)
#include "core/modules/serviceworker/host/ServiceWorkerAgent.h"
#include "core/modules/serviceworker/host/ServiceWorkerHostConnection.h"
#include "core/modules/serviceworker/host/ServiceWorkerHostJobHandler.h"
#include "core/modules/serviceworker/host/ServiceWorkerServer.h"
#else
#include "core/modules/serviceworker/client/ServiceWorkerClientConnection.h"
#include "core/modules/serviceworker/client/ServiceWorkerProcessManager.h"
#endif

#include <unistd.h>

namespace Starfish {

RemoteMessagePort::RemoteMessagePort(ExecutionContext* context, String* id,
                                     ServiceWorkerPeerConnection* connection)
    : MessagePort(context, Owner::Transport)
    , m_id(id)
    , m_connection(connection)
{
    openPorts().push_back(this);
}

RemoteMessagePort* RemoteMessagePort::replace(
    MessagePort* port, ServiceWorkerPeerConnection* connection)
{
    // Unique among the processes that exchange ports.
    static uint32_t s_count = 0;
    auto id = std::to_string(getpid()) + "-" + std::to_string(++s_count);
    auto remote = new RemoteMessagePort(port->executionContext(),
                                        String::fromUTF8(id.data(), id.size()),
                                        connection);
    auto moved = static_cast<TransferedMessagePort*>(port->transfer());
    port->setDetached();
    if (auto pending = moved->pendingPort()) {
        pending->portMessageQueue()->moveAllTasks(remote->portMessageQueue());
        if (auto peer = pending->entangledPort()) {
            entangle(remote, peer);
        }
    }
    return remote;
}

MessagePort* RemoteMessagePort::receivePort(
    ExecutionContext* context, String* id,
    ServiceWorkerPeerConnection* connection)
{
    auto port = new MessagePort(context);
    auto remote = new RemoteMessagePort(context, id, connection);
    entangle(port, remote);
    remote->start();
    return port;
}

GCVector<RemoteMessagePort*>& RemoteMessagePort::openPorts()
{
#if defined(STARFISH_WEBWORKER_HOST)
    return ServiceWorkerAgent::instance()
        ->serviceWorkerServer()
        ->jobHandler()
        ->remotePorts();
#else
    return ServiceWorkerProcessManager::instance()->remotePorts();
#endif
}

Optional<RemoteMessagePort*> RemoteMessagePort::find(String* id)
{
    for (auto port : openPorts()) {
        if (port->m_id->equals(id)) {
            return port;
        }
    }
    return nullptr;
}

void RemoteMessagePort::forget()
{
    auto& ports = openPorts();
    auto it = std::find(ports.begin(), ports.end(), this);
    if (it != ports.end()) {
        ports.erase(it);
    }
}

void RemoteMessagePort::registerDispatchMessageTask(
    SerializeWithTransferResult* message)
{
    // shortcut: a message is cloned twice, once for a port in this process and
    // once for the other process. The peer can serialize for the latter right
    // away once ports are as frequent as to need it.
    auto event = new MessageEvent(executionContext(), message);
    delete message;
    GCVector<ScriptObject> transfer;
    for (auto port : event->ports()) {
        transfer.push_back(port->scriptObject());
    }
    auto data = new ServiceWorkerMessageData();
    data->targetPort = m_id;
    try {
        data->serialize(executionContext(), event->data(), transfer,
                        m_connection);
    } catch (DOMException*) {
        STARFISH_LOG_WARN("A message to a service worker is not cloneable");
        return;
    }
    m_connection->postMessageToPort(data);
    data->didSend();
}

void RemoteMessagePort::receiveMessage(ServiceWorkerMessageData* data)
{
    auto port = find(data->targetPort);
    if (!port || !port->entangledPort()) {
        return;
    }
    auto context = port->entangledPort()->executionContext();
    data->receivePorts(context, port->m_connection);
    auto value = data->deserialize(context);
    if (!value) {
        return;
    }
    GCVector<ScriptObject> transfer;
    for (auto received : data->receivedPorts()) {
        transfer.push_back(received->scriptObject());
    }
    port->postMessage(value.value(), transfer);
}

void RemoteMessagePort::peerClosed()
{
    forget();
    m_connection->closePort(m_id);
}

void RemoteMessagePort::receiveClose(String* id)
{
    if (auto port = find(id)) {
        port->forget();
        port->disentangle();
    }
}

} // namespace Starfish

#endif
