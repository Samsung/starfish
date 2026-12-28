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

#ifndef __StarfishBroadcastChannel__
#define __StarfishBroadcastChannel__

#include "core/dom/EventTarget.h"
#include "core/util/WeakPointer.h"

namespace Starfish {

class MessageEvent;
class SerializeWithTransferResult;
class WebOrigin;
class WorkerProxy;

// https://html.spec.whatwg.org/multipage/web-messaging.html#broadcasting-to-other-browsing-contexts
class BroadcastChannel : public EventTarget {
public:
    BroadcastChannel(ExecutionContext* executionContext, String* name);

    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(BroadcastChannel);

    ExecutionContext* executionContext() const override
    {
        return m_executionContext;
    }

    DEFINE_GETTER(String*, name);
    DEFINE_GETTER(bool, isClosed);
#if defined(STARFISH_ENABLE_WORKER)
    DEFINE_GETTER(uint64_t, creationSequence);
#endif

    void postMessage(ScriptValue message);
    void close();

#define VIRTUAL
#define OVERRIDE
    DECLARE_EVENT_LISTENER(message);
    DECLARE_EVENT_LISTENER(messageerror);
#undef VIRTUAL
#undef OVERRIDE

    // https://html.spec.whatwg.org/multipage/web-messaging.html#eligible-for-messaging
    bool isEligibleForMessaging() const;
    // Deserializes the record in this channel's realm. The event is a
    // messageerror when that fails.
    MessageEvent* createEvent(SerializeWithTransferResult* record);

protected:
    void didChangeEventListeners() override;

private:
    ExecutionContext* m_executionContext;
    String* m_name;
#if defined(STARFISH_ENABLE_WORKER)
    uint64_t m_creationSequence;
#endif
    bool m_isClosed{ false };
};

// The open channels of one GC heap: those of every document of this instance,
// or those of one dedicated worker. It also lists the names that the workers
// owned by this heap have open. A message travels from a heap to its owner and
// to its workers, each of which passes it on, through the proxies that already
// carry Worker.postMessage(). Channel objects stay on their own heaps.
class BroadcastChannelRegistry : public gc {
public:
    static BroadcastChannelRegistry* ensure(ExecutionContext* context);
    static Optional<BroadcastChannelRegistry*> find(ExecutionContext* context);

    void add(BroadcastChannel* channel);
    void remove(BroadcastChannel* channel);
    void updateListenerRoot(BroadcastChannel* channel, bool hasListener);
    void removeAll(ExecutionContext* context);

    // Consumes the record.
    void post(BroadcastChannel* source, SerializeWithTransferResult* record);

#if defined(STARFISH_ENABLE_WORKER)
    // The other side of the proxy opened or closed its channels of a name.
    void addWorkerChannel(WorkerProxy* proxy, String* name);
    void removeWorkerChannel(WorkerProxy* proxy, String* name);
    void removeWorker(WorkerProxy* proxy);
#if defined(STARFISH_ENABLE_TEST)
    size_t workerSubscriptionCountForTest() const
    {
        return m_workerChannels.size();
    }
#endif
    // The record belongs to the heap of the other side of the proxy.
    void receive(WorkerProxy* proxy, String* name,
                 SerializeWithTransferResult* record, uint64_t sequence);
#endif

private:
    struct Entry {
        WeakPointer<BroadcastChannel> channel;
        // Only message and messageerror listeners keep an open channel alive.
        Optional<BroadcastChannel*> listening;
    };

    void dropCollectedChannels();
    // In creation order, which is also the delivery order.
    GCVector<BroadcastChannel*> openChannels(const WebOrigin* origin,
                                             String* name);

    GCVector<Entry> m_entries;
#if defined(STARFISH_ENABLE_WORKER)
    struct WorkerChannel {
        WorkerProxy* proxy;
        String* name;
    };

    // The owner of this heap, if it is a worker's, and the workers that have
    // the name open.
    GCVector<WorkerProxy*> neighbors(ExecutionContext* context, String* name,
                                     Optional<WorkerProxy*> except = {});
    bool hasOpenChannel(String* name);
    void closeUpstreamIfUnused(ExecutionContext* context, String* name);
    void didCollectWorkerChannel(BroadcastChannel* channel);
    static void sendCopies(const GCVector<WorkerProxy*>& proxies, String* name,
                           ExecutionContext* context,
                           SerializeWithTransferResult* record,
                           uint64_t sequence);

    GCVector<WorkerChannel> m_workerChannels;
    GCUnorderedSet<String*> m_collectedWorkerChannelNames;
#endif
};

} // namespace Starfish

#endif
