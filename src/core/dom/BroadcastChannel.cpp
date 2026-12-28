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
#include "core/dom/HTMLIFrameElement.h"
#include "core/dom/MessageEvent.h"
#include "core/dom/WebOrigin.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/page/BrowsingContext.h"
#include "core/page/WebBase.h"
#include "core/page/Window.h"
#include "core/serialize/Serializer.h"
#if defined(STARFISH_ENABLE_WORKER)
#include <mutex>
#include <unordered_map>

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
    , m_creationSequence(0)
#endif
{
    if (executionContext->hasDocument()) {
        auto* context = executionContext->document()->browsingContext();
        if (!context || (context->isDisposed() && !context->isUnloading())) {
            // Made with a constructor kept from a destroyed Window, which
            // never becomes eligible for messaging again.
            return;
        }
    }
    BroadcastChannelRegistry::ensure(executionContext)->add(this);
#if defined(STARFISH_ENABLE_WORKER)
    // Publish the route before assigning the channel's position relative to
    // posts from other agents.
    m_creationSequence = nextBroadcastSequence();
#endif
}

// https://html.spec.whatwg.org/multipage/document-lifecycle.html#unload-a-document
// A document stays fully active while it and its descendants fire pagehide and
// unload, but Document::isFullyActive() is false from the start of dispose().
static bool isFullyActiveOrUnloading(Document* document)
{
    while (true) {
        auto* context = document->browsingContext();
        if (!context || context->document() != document ||
            (context->isDisposed() && !context->isUnloading())) {
            return false;
        }
        if (context->isTopLevelBrowsingContext()) {
            return true;
        }
        document = context->sourceElement()->document();
    }
}

bool BroadcastChannel::isEligibleForMessaging() const
{
#if defined(STARFISH_ENABLE_WORKER)
    if (!m_executionContext->hasDocument()) {
        return !m_executionContext->workerGlobalScope()->isClosing();
    }
#endif
    return isFullyActiveOrUnloading(m_executionContext->document());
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

namespace {
    // Routes must be visible even while an ancestor's event loop is busy.
    // The shared index holds only native names and opaque edge identities.
    // Each registry keeps its own child proxies on its own GC heap.
    class WorkerBroadcastRoutes {
    public:
        using Edge = uintptr_t;

        static Edge edge(WorkerProxy* proxy)
        {
            return reinterpret_cast<Edge>(proxy);
        }

        void add(Edge edge, Edge parent)
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_routes.emplace(edge, Route{ parent, {} });
        }

        void remove(Edge edge)
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            auto route = m_routes.find(edge);
            STARFISH_ASSERT(route != m_routes.end());
            for (const auto& entry : route->second.names) {
                updateAncestors(route->second.parent, entry.first, false);
            }
            m_routes.erase(route);
        }

        void setLocal(Edge edge, const std::u16string& name, bool open)
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            auto route = m_routes.find(edge);
            // The owner can terminate a worker while its script is running.
            if (route == m_routes.end()) {
                return;
            }
            auto& names = route->second.names;
            auto entry = names.find(name);
            if (entry == names.end()) {
                if (!open) {
                    return;
                }
                entry = names.emplace(name, Subscription{}).first;
            }
            if (entry->second.local == open) {
                return;
            }
            auto& subscription = entry->second;
            subscription.local = open;
            if (subscription.children == 0) {
                if (!open) {
                    names.erase(entry);
                }
                updateAncestors(route->second.parent, name, open);
            }
        }

        void collect(const GCVector<WorkerProxy*>& workers,
                     const std::u16string& name,
                     GCVector<WorkerProxy*>& matches)
        {
            // Reserve outside the lock so GC cannot run while it is held.
            matches.reserve(matches.size() + workers.size());
            std::lock_guard<std::mutex> lock(m_mutex);
            for (auto* worker : workers) {
                auto route = m_routes.find(edge(worker));
                STARFISH_ASSERT(route != m_routes.end());
                if (route->second.names.count(name)) {
                    matches.push_back(worker);
                }
            }
        }

#if defined(STARFISH_ENABLE_TEST)
        size_t count(const GCVector<WorkerProxy*>& workers)
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            size_t subscriptions = 0;
            for (auto* worker : workers) {
                subscriptions += m_routes.at(edge(worker)).names.size();
            }
            return subscriptions;
        }
#endif

    private:
        struct Subscription {
            size_t children = 0;
            bool local = false;
        };

        struct Route {
            Edge parent;
            std::unordered_map<std::u16string, Subscription> names;
        };

        void updateAncestors(Edge edge, const std::u16string& name, bool open)
        {
            while (edge) {
                auto route = m_routes.find(edge);
                if (route == m_routes.end()) {
                    return;
                }
                auto& names = route->second.names;
                if (open) {
                    auto& subscription = names[name];
                    bool alreadySubscribed =
                        subscription.children || subscription.local;
                    ++subscription.children;
                    if (alreadySubscribed) {
                        return;
                    }
                } else {
                    auto entry = names.find(name);
                    STARFISH_ASSERT(entry != names.end() &&
                                    entry->second.children > 0);
                    if (--entry->second.children || entry->second.local) {
                        return;
                    }
                    names.erase(entry);
                }
                edge = route->second.parent;
            }
        }

        std::mutex m_mutex;
        std::unordered_map<Edge, Route> m_routes;
    };

    WorkerBroadcastRoutes& workerBroadcastRoutes()
    {
        static WorkerBroadcastRoutes routes;
        return routes;
    }
} // namespace

#endif

void BroadcastChannelRegistry::add(BroadcastChannel* channel)
{
#if defined(STARFISH_ENABLE_WORKER)
    auto* context = channel->executionContext();
    auto owner = ownerProxy(context);
    if (owner && channel->isEligibleForMessaging()) {
        workerBroadcastRoutes().setLocal(
            WorkerBroadcastRoutes::edge(owner.value()->entangledWorkerProxy()),
            channel->name()->toUTF16NonGCString(), true);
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
    // The message loop drops the tasks of the context without running them.
    m_waitingReceivers.erase(std::remove(m_waitingReceivers.begin(),
                                         m_waitingReceivers.end(), context),
                             m_waitingReceivers.end());
}

void BroadcastChannelRegistry::didStartDelivery(ExecutionContext* receiver)
{
    auto it = std::find(m_waitingReceivers.begin(), m_waitingReceivers.end(),
                        receiver);
    // document.open() calls removeAll() but leaves the tasks in place.
    if (it != m_waitingReceivers.end()) {
        m_waitingReceivers.erase(it);
    }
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
        m_waitingReceivers.push_back(receiver);
        receiver->webBase()->messageLoop()->addIdler(
            receiver->globalScope(),
            [](size_t, void* data, void* data1, void* data2) {
                auto* channel = static_cast<BroadcastChannel*>(data);
                auto* delivery = static_cast<Delivery*>(data1);
                static_cast<BroadcastChannelRegistry*>(data2)->didStartDelivery(
                    channel->executionContext());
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
            channel, delivery, this);
    }
}

#if defined(STARFISH_ENABLE_WORKER)
void BroadcastChannelRegistry::addWorker(WorkerProxy* proxy)
{
    auto owner = ownerProxy(proxy->ownerExecutionContext());
    auto parent =
        owner
            ? WorkerBroadcastRoutes::edge(owner.value()->entangledWorkerProxy())
            : 0;
    workerBroadcastRoutes().add(WorkerBroadcastRoutes::edge(proxy), parent);
    m_workers.push_back(proxy);
}

void BroadcastChannelRegistry::removeWorker(WorkerProxy* proxy)
{
    auto worker = std::find(m_workers.begin(), m_workers.end(), proxy);
    STARFISH_ASSERT(worker != m_workers.end());
    m_workers.erase(worker);
    workerBroadcastRoutes().remove(WorkerBroadcastRoutes::edge(proxy));
}

#if defined(STARFISH_ENABLE_TEST)
size_t BroadcastChannelRegistry::workerSubscriptionCountForTest() const
{
    return workerBroadcastRoutes().count(m_workers);
}
#endif

GCVector<WorkerProxy*> BroadcastChannelRegistry::neighbors(
    ExecutionContext* context, String* name, Optional<WorkerProxy*> except)
{
    GCVector<WorkerProxy*> proxies;
    auto owner = ownerProxy(context);
    if (owner && owner != except) {
        proxies.push_back(owner.value());
    }
    if (!m_workers.empty()) {
        auto firstChild = proxies.size();
        workerBroadcastRoutes().collect(m_workers, name->toUTF16NonGCString(),
                                        proxies);
        // A worker shares the origin of its owner.
        proxies.erase(
            std::remove_if(proxies.begin() + firstChild, proxies.end(),
                           [context, except](WorkerProxy* proxy) {
                               return except == Optional<WorkerProxy*>(proxy) ||
                                      !proxy->ownerExecutionContext()
                                           ->webOrigin()
                                           ->isSameOrigin(context->webOrigin());
                           }),
            proxies.end());
    }
    return proxies;
}

bool BroadcastChannelRegistry::hasOpenChannel(String* name)
{
    // Called only for a dedicated worker's local subscription.
    for (auto& entry : m_entries) {
        auto channel = entry.channel.get();
        if (channel && channel.value()->name()->equals(name) &&
            channel.value()->isEligibleForMessaging()) {
            return true;
        }
    }
    return false;
}

void BroadcastChannelRegistry::closeUpstreamIfUnused(ExecutionContext* context,
                                                     String* name)
{
    auto owner = ownerProxy(context);
    if (owner && !context->workerGlobalScope()->isClosing() &&
        !hasOpenChannel(name)) {
        workerBroadcastRoutes().setLocal(
            WorkerBroadcastRoutes::edge(owner.value()->entangledWorkerProxy()),
            name->toUTF16NonGCString(), false);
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
    // A task from another thread can run before older tasks of this thread, but
    // HTML delivers broadcasts in posting order. Queue behind the ones that
    // still wait. Decide once: a listener below can post a newer message.
    bool mustWait = !m_waitingReceivers.empty();
    for (auto& entry : events) {
        auto* channel = entry.first;
        if (!mustWait) {
            if (!channel->isClosed() && channel->isEligibleForMessaging()) {
                channel->dispatchEventByUA(entry.second);
            }
            continue;
        }
        auto* receiver = channel->executionContext();
        m_waitingReceivers.push_back(receiver);
        receiver->webBase()->messageLoop()->addIdler(
            receiver->globalScope(),
            [](size_t, void* data, void* data1, void* data2) {
                auto* channel = static_cast<BroadcastChannel*>(data);
                static_cast<BroadcastChannelRegistry*>(data2)->didStartDelivery(
                    channel->executionContext());
                if (!channel->isClosed() && channel->isEligibleForMessaging()) {
                    channel->dispatchEventByUA(
                        static_cast<MessageEvent*>(data1));
                }
            },
            channel, entry.second, this);
    }
}
#endif

} // namespace Starfish
