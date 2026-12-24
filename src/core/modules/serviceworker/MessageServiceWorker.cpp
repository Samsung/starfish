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

#include "EscargotPublic.h"
#include "core/util/Id.h"
#include "core/util/Archiver.h"
#include "core/util/Archivable.h"

#include "core/modules/serviceworker/ServiceWorkerTypes.h"
#include "core/modules/serviceworker/MessageServiceWorker.h"
#include "core/modules/serviceworker/ServiceWorkerRegistrationData.h"
#include "core/modules/serviceworker/ServiceWorkerData.h"
#include "core/dom/DOMException.h"
#include "core/serialize/MemorySerializer.h"
#include "core/dom/MessagePort.h"
#include "core/modules/serviceworker/RemoteMessagePort.h"

#include <sstream>

#ifdef STARFISH_ENABLE_SERVICE_WORKER

namespace Starfish {

// UpdateRegistrationState

void UpdateRegistrationState::archive(Archiver& ar)
{
    ar.MemberArchivable("registration", (Archivable**)&registration);
    ar.MemberEnum("target", target);
    ar.MemberArchivable("source", (Archivable**)&source);
}

// UpdateWorkerStateData

UpdateWorkerStateData::UpdateWorkerStateData(ServiceWorkerData* worker,
                                             ServiceWorkerState state_)
    : workerId(worker->id)
    , scriptURL(worker->scriptURL)
    , state(state_)
{
}

const char* UpdateWorkerStateData::archiveId() const
{
    return "UpdateWorkerStateData";
}

void UpdateWorkerStateData::archive(Archiver& ar)
{
    ar.MemberId("workerId", workerId);
    ar.Member("scriptURL") & scriptURL;
    ar.MemberEnum("state", state);
}

// ServiceWorkerMessageData

void ServiceWorkerMessageData::serialize(
    ExecutionContext* context, ScriptValue value,
    const GCVector<ScriptObject>& transfer,
    Optional<ServiceWorkerPeerConnection*> connection)
{
    // https://html.spec.whatwg.org/multipage/structured-data.html#structuredserializewithtransfer
    GCVector<ScriptObject> ports;
    GCVector<ScriptArrayBuffer> buffers;
    for (size_t i = 0; i < transfer.size(); i++) {
        ScriptObject item = transfer[i];
        bool isPort = false;
        if (!item->isArrayBufferObject()) {
            Optional<ScriptWrappable*> object = toScriptWrappable(item);
            isPort = object && object->isMessagePort();
        }
        if ((!isPort && !item->isArrayBufferObject()) ||
            std::find(transfer.begin(), transfer.begin() + i, item) !=
                transfer.begin() + i) {
            throw new DOMException(context, DOMException::DATA_CLONE_ERR,
                                   "Object cannot be transferred");
        }
        if (isPort) {
            ports.push_back(item);
        } else {
            buffers.push_back(item->asArrayBufferObject());
        }
    }

    SerializedRawScriptValueData* raw =
        MemorySerializer::serialize(context, value, ports)
            ->data()
            ->asSerializedRawScriptValueData();
    std::string bytes(raw->internal()->data(), raw->internal()->size());
    std::string encoded = Base64Utils::encodeBase64(bytes);
    serialized = String::fromUTF8(encoded.data(), encoded.size());

    // Checked after serialization, which may have detached them.
    for (auto item : ports) {
        if (toScriptWrappable(item)->asMessagePort()->isDetached()) {
            throw new DOMException(context, DOMException::DATA_CLONE_ERR,
                                   "Object is already detached");
        }
    }
    for (auto buffer : buffers) {
        buffer->detachArrayBuffer();
    }
    std::string ids;
    for (auto item : ports) {
        auto moved = toScriptWrappable(item)->asMessagePort();
        if (!connection) {
            m_portsInProcess.push_back(moved->transfer());
            moved->setDetached();
            continue;
        }
        auto port = RemoteMessagePort::replace(moved, connection.value());
        m_movedPorts.push_back(port);
        if (!ids.empty()) {
            ids += ',';
        }
        auto id = port->id()->toUTF8NonGCString();
        ids.append(id.data(), id.size());
    }
    this->ports = String::fromUTF8(ids.data(), ids.size());
}

void ServiceWorkerMessageData::didSend()
{
    for (auto port : m_movedPorts) {
        port->start();
    }
}

void ServiceWorkerMessageData::receivePorts(
    ExecutionContext* context,
    Optional<ServiceWorkerPeerConnection*> connection)
{
    for (auto moved : m_portsInProcess) {
        auto port = new MessagePort(context);
        port->transferReceive(moved);
        m_receivedPorts.push_back(port);
    }
    if (ports->isEmpty()) {
        return;
    }
    auto text = ports->toUTF8NonGCString();
    std::stringstream ids(std::string(text.data(), text.size()));
    std::string id;
    while (std::getline(ids, id, ',')) {
        m_receivedPorts.push_back(RemoteMessagePort::receivePort(
            context, String::fromUTF8(id.data(), id.size()),
            connection.value()));
    }
}

Optional<ScriptValue> ServiceWorkerMessageData::deserialize(
    ExecutionContext* context)
{
    GCVector<ScriptObject> transferred;
    for (auto port : m_receivedPorts) {
        transferred.push_back(port->scriptObject());
    }
    auto encoded = serialized->toUTF8NonGCString();
    std::string bytes =
        Base64Utils::decodeBase64(std::string(encoded.data(), encoded.size()));
    try {
        return MemorySerializer::deserialize(context, bytes.data(),
                                             bytes.size(), transferred);
    } catch (DOMException*) {
        return nullptr;
    }
}

} // namespace Starfish

#endif // #ifdef STARFISH_ENABLE_SERVICE_WORKER
