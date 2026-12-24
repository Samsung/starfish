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
    !defined(__StarfishMessageServiceWorker__)
#define __StarfishMessageServiceWorker__

#include "binding/ScriptWrappable.h"
#include "core/util/Archivable.h"
#include "core/serialize/Serializer.h"
#include "core/modules/serviceworker/ServiceWorkerTypes.h"

namespace Starfish {
class String;
class ExecutionContext;
class ServiceWorkerData;
class ServiceWorkerRegistrationData;
class MessagePort;
class RemoteMessagePort;

// The connection to the process at the other side: the service workers' for a
// page, a page's for a service worker.
#if defined(STARFISH_WEBWORKER_HOST)
class ServiceWorkerHostConnection;
typedef ServiceWorkerHostConnection ServiceWorkerPeerConnection;
#else
class ServiceWorkerClientConnection;
typedef ServiceWorkerClientConnection ServiceWorkerPeerConnection;
#endif

class UpdateRegistrationState : public Archivable {
public:
    DEFINE_ARCHIVE_ID_GETTER(UpdateRegistrationState);

    ServiceWorkerRegistrationData* registration;
    ServiceWorkerRegistrationState target;
    ServiceWorkerData* source;

    UpdateRegistrationState() = default;
    UpdateRegistrationState(ServiceWorkerRegistrationData* registration_,
                            ServiceWorkerRegistrationState target_,
                            ServiceWorkerData* source_)
        : registration(registration_)
        , target(target_)
        , source(source_)
    {
    }

    // serialize/deserialize
    void archive(Archiver& ar) override;
};

class UpdateWorkerStateData : public Archivable {
public:
    ServiceWorkerId workerId;
    String* scriptURL;
    ServiceWorkerState state;

    UpdateWorkerStateData() = default;
    UpdateWorkerStateData(ServiceWorkerData* worker, ServiceWorkerState target);

    // serialize/deserialize
    const char* archiveId() const override;
    void archive(Archiver& ar) override;
};

// ContextRequestData

enum class ServiceWorkerClientRequestType : unsigned {
    Register = 0,
    Unregister,
    Focus,
};

class ContextRequestData : public Archivable {
public:
    DEFINE_ARCHIVE_ID_GETTER(ContextRequestData);

    // data
    ServiceWorkerContextId contextId;
    ServiceWorkerRegistrationId registrationId;
    ServiceWorkerClientRequestType type;
    // The client's creation URL, which the Clients API reports as Client.url.
    String* url{ String::emptyString };
    // For Register only: the client that contains this one, if it is the
    // document of an iframe, and whether it is visible.
    ServiceWorkerContextId parentId;
    bool isVisible{ false };
    // Whether the client is a dedicated worker rather than a window.
    bool isWorker{ false };
    // Whether the client is that of a navigation which has no response yet.
    bool isReserved{ false };

    // constructor
    ContextRequestData() = default;
    ContextRequestData(ServiceWorkerContextId id,
                       ServiceWorkerClientRequestType target,
                       ServiceWorkerRegistrationId regId,
                       String* url_ = String::emptyString)
        : contextId(id)
        , registrationId(regId)
        , type(target)
        , url(url_)
    {
    }

    // serialize/deserialize
    void archive(Archiver& ar) override
    {
        ar.MemberId("contextId", contextId);
        ar.MemberId("registrationId", registrationId);
        ar.MemberEnum("type", type);
        ar.Member("url") & url;
        ar.MemberId("parentId", parentId);
        ar.Member("isVisible") & isVisible;
        ar.Member("isWorker") & isWorker;
        ar.Member("isReserved") & isReserved;
    }
};

// A message posted between a service worker client and a service worker,
// which live in different processes.
// https://w3c.github.io/ServiceWorker/#dom-serviceworker-postmessage
// https://w3c.github.io/ServiceWorker/#dom-client-postmessage
class ServiceWorkerMessageData : public Archivable {
public:
    DEFINE_ARCHIVE_ID_GETTER(ServiceWorkerMessageData);

    // The service worker client on the page side of the message.
    ServiceWorkerContextId clientId;
    // The service worker on the other side.
    ServiceWorkerId workerId;
    ServiceWorkerRegistrationId registrationId;
    String* scriptURL{ String::emptyString };
    // For a message between ports: the RemoteMessagePort it is for.
    String* targetPort{ String::emptyString };
    // StructuredSerialize() output, base64-encoded for the JSON channel.
    String* serialized{ String::emptyString };
    // The ids of the RemoteMessagePorts that stand for the transferred ports,
    // separated by commas.
    String* ports{ String::emptyString };

    // StructuredSerializeWithTransfer(value, transfer), to be received at the
    // other end of |connection|, or in this process if there is none; throws a
    // DataCloneError DOMException.
    void serialize(ExecutionContext* context, ScriptValue value,
                   const GCVector<ScriptObject>& transfer,
                   Optional<ServiceWorkerPeerConnection*> connection);
    // Lets the messages of the ports that serialize() moved follow this one.
    // To be called once this message has been sent.
    void didSend();
    // Creates the transferred ports. To be called as the message arrives, as
    // messages for them may follow at once.
    void receivePorts(ExecutionContext* context,
                      Optional<ServiceWorkerPeerConnection*> connection);
    GCVector<MessagePort*>& receivedPorts()
    {
        return m_receivedPorts;
    }
    // StructuredDeserialize(serialized, context's realm); empty on failure,
    // which the receiver reports as a messageerror event.
    Optional<ScriptValue> deserialize(ExecutionContext* context);

    void archive(Archiver& ar) override
    {
        ar.MemberId("clientId", clientId);
        ar.MemberId("workerId", workerId);
        ar.MemberId("registrationId", registrationId);
        ar.Member("scriptURL") & scriptURL;
        ar.Member("targetPort") & targetPort;
        ar.Member("serialized") & serialized;
        ar.Member("ports") & ports;
    }

private:
    GCVector<RemoteMessagePort*> m_movedPorts;
    // The transferred ports of a message that stays in this process.
    GCVector<TransferedData*> m_portsInProcess;
    GCVector<MessagePort*> m_receivedPorts;
};

} // namespace Starfish

#endif
