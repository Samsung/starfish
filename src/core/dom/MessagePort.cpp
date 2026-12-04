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

#include "StarfishConfig.h"
#include "Starfish.h"
#include "core/dom/DOMException.h"
#include "core/dom/ExecutionContext.h"
#if defined(STARFISH_WEBWORKER_NOT_HOST)
#include "core/dom/Document.h"
#include "core/page/BrowsingContext.h"
#include "core/page/Window.h"
#endif
#include "core/dom/MessageEvent.h"
#include "core/dom/MessagePort.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/serialize/Serializer.h"
#include "core/page/WebBase.h"
#include "core/modules/worker/WorkerMessagePort.h"

namespace Starfish {

MessagePort::MessagePort(ExecutionContext* executionContext, Owner owner)
    : EventTarget()
    , m_executionContext(executionContext)
    , m_entangledPort(nullptr)
    , m_hasBeenShipped(false)
    , m_portMessageQueue(new PortMessageQueue())
    , m_serializer(Serializer::serializeWithTransfer)
{
#if defined(STARFISH_WEBWORKER_NOT_HOST)
    if (owner == Owner::Transport || !executionContext->hasDocument()) {
        return;
    }
#if defined(STARFISH_ENABLE_AUDIO_WORKLET)
    if (executionContext->isWorklet()) {
        return;
    }
#endif
    auto* window = executionContext->document()->window();
    if (!window->browsingContext() || window->browsingContext()->isDisposed()) {
        // A constructor retained from a destroyed Window has no live endpoint.
        setDetached();
        return;
    }
    window->registerDisposer(this, [](void* holder) {
        auto* port = static_cast<MessagePort*>(holder);
        port->disconnectPeer();
        // Destroying a document removes its tasks without running them.
        // A queue already shipped out belongs to the transfer, not this Window.
        // https://html.spec.whatwg.org/multipage/document-lifecycle.html#destroy-a-document
        GCVector<SerializeWithTransferResult*> pending;
        port->portMessageQueue()->takeTasks(pending);
        for (auto* record : pending) {
            delete record;
        }
    });
#endif
}

TransferedData* MessagePort::transfer()
{
    setHasBeenShipped();
    if (m_entangledPort) {
        m_entangledPort->setHasBeenShipped();
    }
    return new TransferedMessagePort(this);
}

TransferedMessagePort::TransferedMessagePort(MessagePort* origin)
{
    // Transfer immediately detaches the sending port. Its peer may keep
    // posting before the destination gets to deserialize the transfer.
    // Those messages belong to the transferred queue.
    Optional<MessagePort*> peer = origin->entangledPort();
    if (!peer && origin->portMessageQueue()->empty()) {
        return;
    }
    // HTML transfers the port message queue independently of [[RemotePort]].
    // Its queued messages survive an explicit close by the sender.
    auto* pending = new MessagePort(origin->executionContext(),
                                    MessagePort::Owner::Transport);
    origin->portMessageQueue()->moveAllTasks(pending->portMessageQueue());
    if (peer) {
        MessagePort::entangle(pending, peer.value());
    }
    m_pendingPort = pending;
}

void MessagePort::transferReceive(TransferedData* transfered)
{
    STARFISH_ASSERT(transfered->isTransferedPlatformObjectData());
    TransferedMessagePort* holder =
        (TransferedMessagePort*)(transfered->asTransferedPlatformObjectData());
    setHasBeenShipped();
#if defined(STARFISH_ENABLE_WORKER)
    if (auto channel = holder->workerPort()) {
        auto* port = channel.value();
        auto* receiver = port->proxy()->entangledWorkerProxy();
        entangle(this, new WorkerMessagePort(receiver, port->identifier()));
        return;
    }
#endif
    if (auto pending = holder->pendingPort()) {
        auto* port = pending.value();
        port->portMessageQueue()->moveAllTasks(m_portMessageQueue);
        if (auto* peer = port->entangledPort()) {
            entangle(this, peer);
        }
    }
}

ExecutionContext* MessagePort::executionContext() const
{
    return m_executionContext;
}

void MessagePort::entangle(MessagePort* port1, MessagePort* port2)
{
    STARFISH_ASSERT(port1 != port2);
    if (port1->isDetached() || port2->isDetached()) {
        return;
    }
    if (port1->entangledPort() == port2) {
        STARFISH_ASSERT(port2->entangledPort() == port1);
        return;
    }
    // If one of the ports is already entangled, then disentangle it and
    // the port that it was entangled with.
    port1->disentangle();
    port2->disentangle();
    // Associate the two ports to be entangled, so that they form the two
    // parts of a new channel.
    port1->setEntangledPort(port2);
    port2->setEntangledPort(port1);
}

void MessagePort::disentangle()
{
    if (m_entangledPort) {
        STARFISH_ASSERT(m_entangledPort->entangledPort() == this);
        m_entangledPort->clearEntangledPort();
        clearEntangledPort();
    }
}

void MessagePort::postMessage(ScriptValue message)
{
    GCVector<ScriptObject> emptyTransfer;
    postMessage(message, emptyTransfer);
}

void MessagePort::postMessage(ScriptValue message,
                              GCVector<ScriptObject>& transfer)
{
    // https://html.spec.whatwg.org/multipage/web-messaging.html#dom-messageport-postmessage
    // Let targetPort be the port with which this MessagePort is entangled,
    // if any; otherwise let it be null.
    MessagePort* targetPort = m_entangledPort;
    // Let doomed be false.
    bool doomed = false;
    // If any of the objects in transfer are this MessagePort,
    // then throw a "DataCloneError" DOMException.
    //
    // If targetPort is not null and any of the objects in transfer are
    // targetPort, then set doomed to true, and optionally report to a developer
    // console that the target port was posted to itself, causing the
    // communication channel to be lost.
    for (size_t i = 0; i < transfer.size(); i++) {
        ScriptWrappable* sw = toScriptWrappable(transfer[i]);
        if (sw && sw->isMessagePort()) {
            MessagePort* port = sw->asMessagePort();
            if (port == this) {
                throw new DOMException(executionContext(),
                                       DOMException::DATA_CLONE_ERR);
            } else if (targetPort && !doomed && port == targetPort) {
                doomed = true;
            }
        }
    }
    // Let serializeWithTransferResult be
    // StructuredSerializeWithTransfer(message, transfer).
    // Rethrow any exceptions.
    SerializeWithTransferResult* serializedRecord =
        new (GC) SerializeWithTransferResult();
    // TODO use memoryMap to check targetPort has been transfered
    m_serializer(executionContext(), message, transfer, *serializedRecord);
    // If there is no targetPort (i.e. if this MessagePort is not entangled),
    // or if doomed is true, then return.
    if (!targetPort || doomed) {
        delete serializedRecord;
        return;
    }

    targetPort->dispatchMessageEvent(serializedRecord);
}

static bool isPortQueueRunnable(ExecutionContext* context)
{
#if defined(STARFISH_WEBWORKER_NOT_HOST)
#if defined(STARFISH_ENABLE_AUDIO_WORKLET)
    if (context->isWorklet()) {
        return true;
    }
#endif
    if (context->hasDocument()) {
        return context->document()->isFullyActive();
    }
#endif
    return true;
}

void MessagePort::registerDispatchMessageTask(
    SerializeWithTransferResult* serializedMessage)
{
    // A queued task belongs to the port-message queue, even after start().
    // Shipping the port moves its messages and invalidates the old idlers.
    size_t generation = m_portMessageQueue->appendScheduled(serializedMessage);
    executionContext()->webBase()->messageLoop()->addIdler(
        executionContext()->globalScope(),
        [](size_t, void* data, void* generation) {
            auto* self = static_cast<MessagePort*>(data);
            // A window task can run only while its document is fully active.
            // Until then the queue still owns it, including on port transfer.
            // https://html.spec.whatwg.org/multipage/webappapis.html#concept-task-runnable
            if (!isPortQueueRunnable(self->executionContext())) {
                return;
            }
            auto record = self->m_portMessageQueue->takeScheduled(
                reinterpret_cast<size_t>(generation));
            if (record) {
                auto* message = record.value();
                auto* event =
                    new MessageEvent(self->executionContext(), message);
                delete message;
                self->dispatchEventByUA(event);
            }
        },
        this, reinterpret_cast<void*>(generation));
}

void MessagePort::start()
{
    m_portMessageQueue->enableBy(this);
}

void MessagePort::close()
{
    setDetached();
    disconnectPeer();
}

void MessagePort::disconnectPeer()
{
#if defined(STARFISH_ENABLE_WORKER)
    if (m_entangledPort) {
        m_entangledPort->peerClosed();
    }
#endif
    disentangle();
}

EventListener* MessagePort::onmessage()
{
    QualifiedName attr = staticStrings()->m_message;
    return attributeEventListener(attr);
}

void MessagePort::setOnmessage(EventListener* listener)
{
    QualifiedName attr = staticStrings()->m_message;
    if (listener) {
        setAttributeEventListener(attr, listener);
    } else {
        clearAttributeEventListener(attr);
    }
    // The first time a MessagePort object's onmessage IDL attribute is set,
    // the port's port message queue must be enabled, as if the start() method
    // had been called.
    start();
}

EventListener* MessagePort::onmessageerror()
{
    QualifiedName attr = staticStrings()->m_messageerror;
    return attributeEventListener(attr);
}

void MessagePort::setOnmessageerror(EventListener* listener)
{
    QualifiedName attr = staticStrings()->m_messageerror;
    if (listener) {
        setAttributeEventListener(attr, listener);
    } else {
        clearAttributeEventListener(attr);
    }
}

void MessagePort::dispatchMessageEvent(
    SerializeWithTransferResult* serializedMessage)
{
    m_portMessageQueue->addTask(this, serializedMessage);
}

void PortMessageQueue::addTask(MessagePort* target,
                               SerializeWithTransferResult* serializedMessage)
{
    if (m_enabled) {
        target->registerDispatchMessageTask(serializedMessage);
    } else {
        m_innerQueue.push_back(serializedMessage);
    }
}

void PortMessageQueue::enableBy(MessagePort* target)
{
    if (!m_enabled) {
        m_enabled = true;
        GCVector<SerializeWithTransferResult*> pending;
        takeTasks(pending);
        for (auto* message : pending) {
            target->registerDispatchMessageTask(message);
        }
    }
}

#if defined(STARFISH_ENABLE_WORKER)
WorkerMessagePort::WorkerMessagePort(WorkerProxy* proxy, uint64_t identifier)
    : MessagePort(proxy->ownerExecutionContext(), Owner::Transport)
    , m_proxy(proxy)
    , m_identifier(identifier)
{
    proxy->registerPort(identifier, this);
    start();
}

void WorkerMessagePort::registerDispatchMessageTask(
    SerializeWithTransferResult* message)
{
    m_proxy->postPortMessage(m_identifier, message);
}

void WorkerMessagePort::peerClosed()
{
    m_proxy->closePort(m_identifier);
}

bool MessagePort::dispatchReceivedWorkerEvent(MessageEvent* event)
{
    if (!portMessageQueue()->enabled() ||
        serializer() != Serializer::serializeWithTransfer ||
        !isPortQueueRunnable(executionContext())) {
        return false;
    }
    dispatchEventByUA(event);
    return true;
}

void WorkerMessagePort::receive(SerializeWithTransferResult* message)
{
    Optional<MessagePort*> target = entangledPort();
    if (!target) {
        return;
    }
    // A port can be shipped to another Window after the worker is created.
    // Deserialize in the receiving port's realm, including any transferred
    // objects.
    // https://html.spec.whatwg.org/multipage/web-messaging.html#message-port-post-message-steps
    auto* event = new MessageEvent(target.value()->executionContext(), message);
    if (target.value()->dispatchReceivedWorkerEvent(event)) {
        return;
    }
    // Queue a receiver-owned record. The sending heap can release its copy
    // even when this port hasn't started yet or is shipped to another realm.
    GCVector<ScriptObject> ports;
    for (auto* port : event->ports()) {
        ports.push_back(port->scriptObject());
    }
    postMessage(event->data(), ports);
}

void TransferedMessagePort::sendQueuedWorkerMessages()
{
    if (m_workerPort && m_pendingPort) {
        GCVector<SerializeWithTransferResult*> pending;
        m_pendingPort.value()->portMessageQueue()->takeTasks(pending);
        for (auto* message : pending) {
            m_workerPort.value()->registerDispatchMessageTask(message);
        }
        if (!m_workerPort.value()->entangledPort()) {
            // The worker still needs the route to receive queued records.
            // Retire it after the last record, in the same delivery order.
            m_workerPort.value()->peerClosed();
        }
    }
}

void TransferedMessagePort::prepareForWorkerTransfer(WorkerProxy* sender)
{
    static std::atomic<uint64_t> nextIdentifier{ 1 };
    if (m_pendingPort) {
        auto* pending = m_pendingPort.value();
        Optional<MessagePort*> peer = pending->entangledPort();
        if (peer || !pending->portMessageQueue()->empty()) {
            auto* port =
                new WorkerMessagePort(sender, nextIdentifier.fetch_add(1));
            if (peer) {
                MessagePort::entangle(port, peer.value());
            }
            m_workerPort = port;
        } else {
            m_pendingPort = nullptr;
        }
    }
}
#endif

ScriptWrappable* TransferedMessagePort::createTransferReceivingInstance(
    ExecutionContext* executionContext) const
{
    return new MessagePort(executionContext);
}
} // namespace Starfish
