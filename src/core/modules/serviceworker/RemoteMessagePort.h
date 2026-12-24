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
    !defined(__StarfishRemoteMessagePort__)
#define __StarfishRemoteMessagePort__

#include "core/dom/MessagePort.h"
#include "core/modules/serviceworker/MessageServiceWorker.h"

namespace Starfish {

// Stands, in this process, for a port whose peer was transferred to or from a
// service worker, which lives in another process. Each process has one, with
// the same id, entangled with its own end of the channel.
// https://html.spec.whatwg.org/multipage/web-messaging.html#message-ports
class RemoteMessagePort final : public MessagePort {
public:
    // Takes the place of |port|, along with its messages, which are not sent
    // until start().
    static RemoteMessagePort* replace(MessagePort* port,
                                      ServiceWorkerPeerConnection* connection);
    // Returns the end that script gets.
    static MessagePort* receivePort(ExecutionContext* context, String* id,
                                    ServiceWorkerPeerConnection* connection);

    static void receiveMessage(ServiceWorkerMessageData* data);
    static void receiveClose(String* id);

    void registerDispatchMessageTask(
        SerializeWithTransferResult* message) override;
    void peerClosed() override;

    DEFINE_GETTER(String*, id);

private:
    RemoteMessagePort(ExecutionContext* context, String* id,
                      ServiceWorkerPeerConnection* connection);

    static GCVector<RemoteMessagePort*>& openPorts();
    static Optional<RemoteMessagePort*> find(String* id);
    void forget();

    String* m_id;
    ServiceWorkerPeerConnection* m_connection;
};

} // namespace Starfish

#endif
