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

#include "StarfishConfig.h"
#include "Starfish.h"
#include "core/dom/BroadcastChannel.h"
#include "core/dom/DOMException.h"
#include "core/dom/Document.h"
#include "core/dom/ExecutionContext.h"
#include "core/dom/MessageEvent.h"
#include "core/dom/WebOrigin.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/page/BrowsingContext.h"
#include "core/page/WebBase.h"
#include "core/page/Window.h"
#include "core/serialize/Serializer.h"
#if defined(STARFISH_ENABLE_WORKER)
#include "core/modules/worker/DedicatedWorkerGlobalScope.h"
#include "core/modules/worker/WorkerObjectProxy.h"
#include "platform/loader/ResourceURL.h"
#endif

namespace Starfish {

#if defined(STARFISH_ENABLE_WORKER)
// HTML chooses destinations during postMessage(). A relay may run after
// another agent creates a channel, so carry the original posting sequence
// across every hop without sharing GC-managed objects between agents.
static uint64_t nextBroadcastSequence()
{
    static std::atomic<uint64_t> sequence{ 0 };
    return sequence.fetch_add(1, std::memory_order_relaxed);
}
#endif

BroadcastChannel::BroadcastChannel(ExecutionContext* executionContext,
                                   String* name)
    : EventTarget()
    , m_executionContext(executionContext)
    , m_name(name)
#if defined(STARFISH_ENABLE_WORKER)
    , m_creationSequence(nextBroadcastSequence())
#endif
{
    if (executionContext->hasDocument()) {
        auto* window = executionContext->document()->window();
        if (!window->browsingContext() ||
            window->browsingContext()->isDisposed()) {
            // Made with a constructor kept from a destroyed Window, which
            // never becomes eligible for messaging again.
            return;
        }
    }
    BroadcastChannelRegistry::ensure(executionContext)->add(this);
}

bool BroadcastChannel::isEligibleForMessaging() const
{
#if defined(STARFISH_ENABLE_WORKER)
    if (!m_executionContext->hasDocument()) {
        return !m_executionContext->workerGlobalScope()->isClosing();
    }
#endif
    return m_executionContext->document()->isFullyActive();
}

void BroadcastChannel::postMessage(ScriptValue message)
{
    // https://html.spec.whatwg.org/multipage/web-messaging.html#dom-broadcastchannel-postmessage
    if (!isEligibleForMessaging()) {
        return;
    }
    if (m_isClosed) {
        throw new DOMException(m_executionContext,
                               DOMException::INVALID_STATE_ERR,
                               "The channel is closed.");
    }
    auto* record = new (GC) SerializeWithTransferResult();
    Serializer::serializeWithTransfer(m_executionContext, message, {}, *record);
    // A getter of the message can close the channel. The remaining steps
    // still deliver the message then.
    BroadcastChannelRegistry::ensure(m_executionContext)->post(this, record);
}

void BroadcastChannel::close()
{
    if (!m_isClosed) {
        m_isClosed = true;
        if (auto registry =
                BroadcastChannelRegistry::find(m_executionContext)) {
            registry.value()->remove(this);
        }
    }
}

MessageEvent* BroadcastChannel::createEvent(SerializeWithTransferResult* record)
{
    auto* event = new MessageEvent(m_executionContext, record);
    // The sender is same origin with this channel.
    event->setOrigin(m_executionContext->webOrigin()->serialize());
    return event;
}

void BroadcastChannel::didChangeEventListeners()
{
    auto registry = BroadcastChannelRegistry::find(m_executionContext);
    if (m_isClosed || !registry) {
        return;
    }

    auto* strings = staticStrings();
    auto messages = getEventListeners(strings->m_message.localName());
    auto errors = getEventListeners(strings->m_messageerror.localName());
    registry.value()->updateListenerRoot(
        this, (messages && !messages.value()->empty()) ||
                  (errors && !errors.value()->empty()));
}

DEFINE_EVENT_LISTENER(BroadcastChannel, message);
DEFINE_EVENT_LISTENER(BroadcastChannel, messageerror);

BroadcastChannelRegistry* BroadcastChannelRegistry::ensure(
    ExecutionContext* context)
{
#if defined(STARFISH_ENABLE_WORKER)
    if (!context->hasDocument()) {
        return context->workerGlobalScope()
            ->asDedicatedWorkerGlobalScope()
            ->ensureBroadcastChannels();
    }
#endif
    return context->starfish()->ensureBroadcastChannels();
}

Optional<BroadcastChannelRegistry*> BroadcastChannelRegistry::find(
    ExecutionContext* context)
{
#if defined(STARFISH_ENABLE_WORKER)
    if (!context->hasDocument()) {
        return context->workerGlobalScope()
            ->asDedicatedWorkerGlobalScope()
            ->broadcastChannels();
    }
#endif
    return context->starfish()->broadcastChannels();
}

#if defined(STARFISH_ENABLE_WORKER)
// A worker's link to the document or worker that owns it. A data: worker has an
// opaque origin of its own, so its channels reach nothing outside it.
// https://html.spec.whatwg.org/multipage/workers.html#script-settings-for-workers
static Optional<WorkerProxy*> ownerProxy(ExecutionContext* context)
{
    if (context->hasDocument() || context->documentURI()->isDataURL()) {
        return {};
    }
    return context->workerGlobalScope()
        ->asDedicatedWorkerGlobalScope()
        ->workerObjectProxy();
}
#endif

void BroadcastChannelRegistry::add(BroadcastChannel* channel)
{
#if defined(STARFISH_ENABLE_WORKER)
    auto* context = channel->executionContext();
    auto owner = ownerProxy(context);
    if (owner && channel->isEligibleForMessaging()) {
        if (!hasOpenChannel(channel->name())) {
            owner.value()->postBroadcastChannelOpened(channel->name());
        }
        GC_REGISTER_FINALIZER_NO_ORDER(
            channel,
            [](void* object, void* data) {
                static_cast<BroadcastChannelRegistry*>(data)
                    ->didCollectWorkerChannel(
                        static_cast<BroadcastChannel*>(object));
            },
            this, nullptr, nullptr);
    }
#endif
    if (m_entries.size() == m_entries.capacity()) {
        dropCollectedChannels();
    }
    m_entries.push_back({ WeakPointer<BroadcastChannel>(channel), {} });
}

void BroadcastChannelRegistry::remove(BroadcastChannel* channel)
{
    for (auto it = m_entries.begin(); it != m_entries.end(); ++it) {
        if (it->channel.get() == Optional<BroadcastChannel*>(channel)) {
            m_entries.erase(it);
#if defined(STARFISH_ENABLE_WORKER)
            auto* context = channel->executionContext();
            if (ownerProxy(context)) {
                GC_REGISTER_FINALIZER_NO_ORDER(channel, nullptr, nullptr,
                                               nullptr, nullptr);
                closeUpstreamIfUnused(context, channel->name());
            }
#endif
            return;
        }
    }
}

void BroadcastChannelRegistry::updateListenerRoot(BroadcastChannel* channel,
                                                  bool hasListener)
{
    for (auto& entry : m_entries) {
        if (entry.channel.get() == Optional<BroadcastChannel*>(channel)) {
            entry.listening = hasListener ? channel : nullptr;
            return;
        }
    }
}

void BroadcastChannelRegistry::removeAll(ExecutionContext* context)
{
    m_entries.erase(
        std::remove_if(m_entries.begin(), m_entries.end(),
                       [context](const Entry& entry) {
                           auto channel = entry.channel.get();
                           return !channel ||
                                  channel.value()->executionContext() ==
                                      context;
                       }),
        m_entries.end());
}

void BroadcastChannelRegistry::dropCollectedChannels()
{
    m_entries.erase(
        std::remove_if(m_entries.begin(), m_entries.end(),
                       [](const Entry& entry) { return !entry.channel.get(); }),
        m_entries.end());
}

GCVector<BroadcastChannel*> BroadcastChannelRegistry::openChannels(
    const WebOrigin* origin, String* name)
{
    GCVector<BroadcastChannel*> channels;
    for (auto& entry : m_entries) {
        auto channel = entry.channel.get();
        if (channel && channel.value()->name()->equals(name) &&
            channel.value()->isEligibleForMessaging() &&
            channel.value()->executionContext()->webOrigin()->isSameOrigin(
                origin)) {
            channels.push_back(channel.value());
        }
    }
    return channels;
}

namespace {
    // One serialized copy, shared by the channels of a heap. A receiver whose
    // document goes away takes its task with it. The collector frees the copy
    // then, which can own memory outside of its heap (a Blob).
    struct Delivery : public gc {
        Delivery(SerializeWithTransferResult* record, size_t receivers)
            : record(record)
            , remaining(receivers)
        {
            GC_REGISTER_FINALIZER_NO_ORDER(
                this,
                [](void* delivery, void*) {
                    static_cast<Delivery*>(delivery)->freeRecord();
                },
                nullptr, nullptr, nullptr);
        }
        void freeRecord()
        {
            if (record) {
                delete record.value();
                record = nullptr;
            }
        }
        Optional<SerializeWithTransferResult*> record;
        size_t remaining;
    };
} // namespace

void BroadcastChannelRegistry::post(BroadcastChannel* source,
                                    SerializeWithTransferResult* record)
{
#if defined(STARFISH_ENABLE_WORKER)
    auto sequence = nextBroadcastSequence();
#endif
    auto* context = source->executionContext();
    auto* origin = context->webOrigin();
    auto channels = openChannels(origin, source->name());
    channels.erase(std::remove(channels.begin(), channels.end(), source),
                   channels.end());

#if defined(STARFISH_ENABLE_WORKER)
    auto proxies = neighbors(context, source->name());
    if (channels.empty() && proxies.size() == 1) {
        proxies[0]->postBroadcastMessage(source->name(), record, sequence);
        return;
    }
    sendCopies(proxies, source->name(), context, record, sequence);
#endif
    if (channels.empty()) {
        delete record;
        return;
    }

    auto* delivery = new Delivery(record, channels.size());
    for (auto* channel : channels) {
        // The task belongs to the receiver: it still runs when the sender's
        // window closes, and goes away with the receiver's.
        auto* receiver = channel->executionContext();
        receiver->webBase()->messageLoop()->addIdler(
            receiver->globalScope(),
            [](size_t, void* data, void* data1) {
                auto* channel = static_cast<BroadcastChannel*>(data);
                auto* delivery = static_cast<Delivery*>(data1);
                Optional<MessageEvent*> event;
                if (!channel->isClosed() && channel->isEligibleForMessaging()) {
                    event = channel->createEvent(delivery->record.value());
                }
                if (!--delivery->remaining) {
                    delivery->freeRecord();
                }
                if (event) {
                    channel->dispatchEventByUA(event.value());
                }
            },
            channel, delivery);
    }
}

#if defined(STARFISH_ENABLE_WORKER)
void BroadcastChannelRegistry::addWorkerChannel(WorkerProxy* proxy,
                                                String* name)
{
    for (const auto& entry : m_workerChannels) {
        if (entry.proxy == proxy && entry.name->equals(name)) {
            return;
        }
    }
    auto* context = proxy->ownerExecutionContext();
    if (auto owner = ownerProxy(context)) {
        if (!hasOpenChannel(name)) {
            owner.value()->postBroadcastChannelOpened(name);
        }
    }
    m_workerChannels.push_back({ proxy, name });
}

void BroadcastChannelRegistry::removeWorkerChannel(WorkerProxy* proxy,
                                                   String* name)
{
    auto it = std::find_if(m_workerChannels.begin(), m_workerChannels.end(),
                           [proxy, name](const WorkerChannel& entry) {
                               return entry.proxy == proxy &&
                                      entry.name->equals(name);
                           });
    if (it != m_workerChannels.end()) {
        m_workerChannels.erase(it);
        closeUpstreamIfUnused(proxy->ownerExecutionContext(), name);
    }
}

void BroadcastChannelRegistry::removeWorker(WorkerProxy* proxy)
{
    auto* context = proxy->ownerExecutionContext();
    auto owner = ownerProxy(context);
    GCVector<String*> removedNames;
    m_workerChannels.erase(
        std::remove_if(m_workerChannels.begin(), m_workerChannels.end(),
                       [&](const WorkerChannel& entry) {
                           if (entry.proxy != proxy) {
                               return false;
                           }
                           if (owner) {
                               removedNames.push_back(entry.name);
                           }
                           return true;
                       }),
        m_workerChannels.end());
    for (auto* name : removedNames) {
        closeUpstreamIfUnused(context, name);
    }
}

GCVector<WorkerProxy*> BroadcastChannelRegistry::neighbors(
    ExecutionContext* context, String* name, Optional<WorkerProxy*> except)
{
    GCVector<WorkerProxy*> proxies;
    auto owner = ownerProxy(context);
    if (owner && owner != except) {
        proxies.push_back(owner.value());
    }
    for (auto& entry : m_workerChannels) {
        // A worker shares the origin of its owner.
        if (Optional<WorkerProxy*>(entry.proxy) != except &&
            entry.name->equals(name) &&
            entry.proxy->ownerExecutionContext()->webOrigin()->isSameOrigin(
                context->webOrigin())) {
            proxies.push_back(entry.proxy);
        }
    }
    return proxies;
}

bool BroadcastChannelRegistry::hasOpenChannel(String* name)
{
    // Called only on a dedicated worker with an upstream proxy. Its local
    // channels and registered child routes already belong to this context.
    for (auto& entry : m_entries) {
        auto channel = entry.channel.get();
        if (channel && channel.value()->name()->equals(name) &&
            channel.value()->isEligibleForMessaging()) {
            return true;
        }
    }
    return std::any_of(m_workerChannels.begin(), m_workerChannels.end(),
                       [name](const WorkerChannel& entry) {
                           return entry.name->equals(name);
                       });
}

void BroadcastChannelRegistry::closeUpstreamIfUnused(ExecutionContext* context,
                                                     String* name)
{
    auto owner = ownerProxy(context);
    if (owner && !context->workerGlobalScope()->isClosing() &&
        !hasOpenChannel(name)) {
        owner.value()->postBroadcastChannelClosed(name);
    }
}

void BroadcastChannelRegistry::didCollectWorkerChannel(
    BroadcastChannel* channel)
{
    if (!channel->isEligibleForMessaging()) {
        return;
    }

    // Coalesce finalizers and recheck live channels on the worker's loop.
    // A channel of the same name may have opened since the collection.
    bool needsTask = m_collectedWorkerChannelNames.empty();
    m_collectedWorkerChannelNames.insert(channel->name());
    if (needsTask) {
        auto* context = channel->executionContext();
        context->webBase()->messageLoop()->addIdler(
            context->globalScope(),
            [](size_t, void* data, void* contextData) {
                auto* registry = static_cast<BroadcastChannelRegistry*>(data);
                auto* context = static_cast<ExecutionContext*>(contextData);
                GCUnorderedSet<String*> names;
                names.swap(registry->m_collectedWorkerChannelNames);
                registry->dropCollectedChannels();
                for (auto* name : names) {
                    registry->closeUpstreamIfUnused(context, name);
                }
            },
            this, context);
    }
}

void BroadcastChannelRegistry::sendCopies(const GCVector<WorkerProxy*>& proxies,
                                          String* name,
                                          ExecutionContext* context,
                                          SerializeWithTransferResult* record,
                                          uint64_t sequence)
{
    if (proxies.empty()) {
        return;
    }
    // Each proxy frees the record it sends, so each needs a copy. Cloning the
    // record rather than the script's value runs no getter a second time.
    DeserializeWithTransferResult clone;
    Serializer::deserializeWithTransfer(context, *record, clone);
    for (auto* proxy : proxies) {
        auto* copy = new (GC) SerializeWithTransferResult();
        Serializer::serializeWithTransfer(context, clone.m_deserialized, {},
                                          *copy);
        proxy->postBroadcastMessage(name, copy, sequence);
    }
}

void BroadcastChannelRegistry::receive(WorkerProxy* proxy, String* name,
                                       SerializeWithTransferResult* record,
                                       uint64_t sequence)
{
    auto* context = proxy->ownerExecutionContext();
    auto* origin = context->webOrigin();

    // A listener can terminate the worker whose heap holds the record, so
    // everything is read from it before the first event is dispatched.
    GCVector<std::pair<BroadcastChannel*, MessageEvent*>> events;
    for (auto* channel : openChannels(origin, name)) {
        if (channel->creationSequence() < sequence) {
            events.push_back({ channel, channel->createEvent(record) });
        }
    }
    try {
        sendCopies(neighbors(context, name, proxy), name, context, record,
                   sequence);
    } catch (DOMException*) {
        // The clone failed in this realm as it did for the events above,
        // which report it as messageerror. No script waits for this copy.
    }
    for (auto& entry : events) {
        if (!entry.first->isClosed() && entry.first->isEligibleForMessaging()) {
            entry.first->dispatchEventByUA(entry.second);
        }
    }
}
#endif

} // namespace Starfish
