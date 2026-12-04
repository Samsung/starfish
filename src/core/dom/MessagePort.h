/*
 * Copyright (c) 2017-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishMessagePort__
#define __StarfishMessagePort__

#include "core/dom/EventTarget.h"
#include "core/dom/StructuredSerializeOptions.h"
#include "core/serialize/Serializer.h"

namespace Starfish {

class EventListener;
class MessagePort;
class MessageEvent;
class WorkerMessagePort;

class PortMessageQueue : public gc {
public:
    PortMessageQueue()
        : m_enabled(false)
    {
    }
    void moveAllTasks(PortMessageQueue* other)
    {
        STARFISH_ASSERT(other->m_innerQueue.empty());
        takeTasks(other->m_innerQueue);
    }

    void takeTasks(GCVector<SerializeWithTransferResult*>& tasks)
    {
        compact();
        tasks.swap(m_innerQueue);
        ++m_generation;
    }

    size_t appendScheduled(SerializeWithTransferResult* message)
    {
        m_innerQueue.push_back(message);
        return m_generation;
    }

    Optional<SerializeWithTransferResult*> takeScheduled(size_t generation)
    {
        if (generation != m_generation || m_first == m_innerQueue.size()) {
            return {};
        }
        auto* message = m_innerQueue[m_first];
        m_innerQueue[m_first++] = nullptr;
        if (m_first >= m_innerQueue.size() - m_first) {
            compact();
        }
        return message;
    }
    void addTask(MessagePort* target,
                 SerializeWithTransferResult* serializedMessage);
    void enableBy(MessagePort* target);
    bool empty() const
    {
        return m_first == m_innerQueue.size();
    }

    bool enabled()
    {
        return m_enabled;
    }

protected:
    void compact()
    {
        if (m_first) {
            m_innerQueue.erase(m_innerQueue.begin(),
                               m_innerQueue.begin() + m_first);
            m_first = 0;
        }
    }
    size_t m_first{ 0 };
    size_t m_generation{ 0 };
    bool m_enabled;
    GCVector<SerializeWithTransferResult*> m_innerQueue;
};

class MessagePort : public EventTarget, public Transferable {
public:
    enum class Owner { Realm, Transport };
    explicit MessagePort(ExecutionContext* executionContext,
                         Owner owner = Owner::Realm);

    // Interface ScriptWrappable
    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    virtual bool isMessagePort() const override;
    virtual bool isTransferable() const override;
    virtual Transferable* toTransferable() const override;

    // Interface Transferable
    virtual TransferedData* transfer() override;
    virtual void transferReceive(TransferedData* transfered) override;

    virtual ExecutionContext* executionContext() const override;

    virtual void registerDispatchMessageTask(
        SerializeWithTransferResult* serializedMessage);

    void postMessage(ScriptValue message);
    void postMessage(ScriptValue message, GCVector<ScriptObject>& transfer);
    void start();
    void close();
#if defined(STARFISH_ENABLE_WORKER)
    virtual void peerClosed()
    {
    }
    virtual bool dispatchReceivedWorkerEvent(MessageEvent* event);
#endif

    EventListener* onmessage();
    void setOnmessage(EventListener* listener);
    EventListener* onmessageerror();
    void setOnmessageerror(EventListener* listener);

    static void entangle(MessagePort* port1, MessagePort* port2);
    void disentangle();
    MessagePort* entangledPort() const
    {
        return m_entangledPort;
    }
    void setEntangledPort(MessagePort* port)
    {
        m_entangledPort = port;
    }
    void clearEntangledPort()
    {
        m_entangledPort = nullptr;
    }

    bool hasBeenShipped()
    {
        return m_hasBeenShipped;
    }
    void setHasBeenShipped()
    {
        m_hasBeenShipped = true;
    }

    PortMessageQueue* portMessageQueue()
    {
        return m_portMessageQueue;
    }

    void dispatchMessageEvent(SerializeWithTransferResult* serializedMessage);

    DEFINE_GETTER_SETTER(ScriptValueSerializer, serializer, Serializer);

protected:
    void disconnectPeer();
    ExecutionContext* m_executionContext;
    MessagePort* m_entangledPort;
    bool m_hasBeenShipped;
    PortMessageQueue* m_portMessageQueue;
    ScriptValueSerializer m_serializer;
};

class TransferedMessagePort : public TransferedPlatformObjectData {
public:
    explicit TransferedMessagePort(MessagePort* origin);

    ScriptWrappable* createTransferReceivingInstance(
        ExecutionContext* executionContext) const override;
#if defined(STARFISH_ENABLE_AUDIO_WORKLET)
    bool isExposedToWorklets() const override
    {
        return true;
    }
#endif

#if defined(STARFISH_ENABLE_WORKER)
    void prepareForWorkerTransfer(WorkerProxy* sender) override;
    void sendQueuedWorkerMessages() override;
    Optional<WorkerMessagePort*> workerPort() const
    {
        return m_workerPort;
    }
#endif
    Optional<MessagePort*> pendingPort() const
    {
        return m_pendingPort;
    }

protected:
#if defined(STARFISH_ENABLE_WORKER)
    Optional<WorkerMessagePort*> m_workerPort;
#endif
    Optional<MessagePort*> m_pendingPort;
};
} // namespace Starfish

#endif
