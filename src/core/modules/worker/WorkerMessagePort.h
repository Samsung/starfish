/*
 * Copyright (c) 2023-present Samsung Electronics Co., Ltd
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

#if defined(STARFISH_ENABLE_WORKER) && !defined(__StarfishWorkerMessagePort__)
#define __StarfishWorkerMessagePort__

#include "core/dom/MessagePort.h"
#include "core/modules/worker/WorkerProxy.h"

namespace Starfish {

// The entangled DOM objects and their queues belong to the same GC heap.
// The worker proxy transports only serialized messages between the two heaps.
class WorkerMessagePort final : public MessagePort {
public:
    WorkerMessagePort(WorkerProxy* proxy, uint64_t identifier);
    void registerDispatchMessageTask(
        SerializeWithTransferResult* message) override;
    void peerClosed() override;
    bool dispatchReceivedWorkerEvent(MessageEvent*) override
    {
        return false;
    }
    void receive(SerializeWithTransferResult* message);
    DEFINE_GETTER(WorkerProxy*, proxy);
    DEFINE_GETTER(uint64_t, identifier);

private:
    WorkerProxy* m_proxy;
    uint64_t m_identifier;
};

} // namespace Starfish

#endif
