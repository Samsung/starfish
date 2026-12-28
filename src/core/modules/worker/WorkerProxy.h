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

#if defined(STARFISH_ENABLE_WORKER) && !defined(__StarfishWorkerProxy__)
#define __StarfishWorkerProxy__

#include "binding/ScriptWrappable.h"

namespace Starfish {

class ExecutionContext;
class EventTarget;
class GlobalScope;
class MessageLoop;
class SerializeWithTransferResult;
class WorkerThread;
class WorkerMessagePort;

class WorkerProxy : public gc {
public:
    using PostTask = void (*)(void*);

    static void onPostMessageDone(
        WorkerProxy* WorkerProxy,
        SerializeWithTransferResult* serializedMessage);

    // Drops the tasks still queued for this proxy and frees the messages it
    // posted. Only once the other side's thread is joined: until then that
    // thread may still post a task or read a message.
    void dispose();

    void entangleTarget(EventTarget* eventTarget, WorkerProxy* proxy);

    void postTask(PostTask task, void* data);
    void registerPort(uint64_t id, WorkerMessagePort* port);
    void unregisterPort(uint64_t id);
    void closePort(uint64_t id);
    void postPortMessage(uint64_t id, SerializeWithTransferResult* message);

#if !defined(STARFISH_WEBWORKER_HOST)
    void postBroadcastChannelOpened(String* name);
    void postBroadcastChannelClosed(String* name);
    // Consumes the record.
    void postBroadcastMessage(String* name, SerializeWithTransferResult* record,
                              uint64_t sequence);
#endif

    void postMessage(ScriptValue message,
                     const GCVector<ScriptObject>& transfer);

    // Takes this side out of the exchange while the other side's thread is
    // still running: its tasks stop delivering to this side, and the tasks
    // already queued on this side's loop are dropped.
    void close();

    DEFINE_GETTER(ExecutionContext*, ownerExecutionContext);
    DEFINE_GETTER(WorkerThread*, workerThread);
    DEFINE_GETTER(bool, isClosed);

    EventTarget* entangledEventTarget() const;
    WorkerProxy* entangledWorkerProxy() const;

protected:
    WorkerProxy(ExecutionContext* executionContext, WorkerThread* workerThread);

    virtual MessageLoop* targetMessageLoop() = 0;
    virtual ExecutionContext* targetExecutionContext() = 0;

    virtual void postSerializedMessage(
        SerializeWithTransferResult* serializedMessage) = 0;

    void postMessageToEntangledEventTarget(
        SerializeWithTransferResult* serializedMessage);

    SerializeWithTransferResult* createSerializedMessage();
    void removeSerializedMessage(
        SerializeWithTransferResult* serializedMessage);

    void clearPendingPostTask();
#if !defined(STARFISH_WEBWORKER_HOST)
    void sendBroadcast(uint64_t destination, String* name,
                       Optional<SerializeWithTransferResult*> record,
                       uint64_t sequence = 0);
    void receiveBroadcast(uint64_t destination, String* name,
                          SerializeWithTransferResult* record,
                          uint64_t sequence);
#endif
    void sendMessage(SerializeWithTransferResult* message,
                     uint64_t destination);

    ExecutionContext* m_ownerExecutionContext;
    WorkerThread* m_workerThread;
    EventTarget* m_entangledEventTarget;
    WorkerProxy* m_entangledWorkerProxy;
    Optional<GCUnorderedMap<uint64_t, WorkerMessagePort*>*> m_ports;
    std::atomic_bool m_isClosed;
    GCAtomicVector<SerializeWithTransferResult*> m_serializedMessages;
};

} // namespace Starfish

#endif
