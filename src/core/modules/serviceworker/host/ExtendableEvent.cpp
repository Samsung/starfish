/*
 * Copyright (c) 2022-present Samsung Electronics Co., Ltd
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

#if defined(STARFISH_ENABLE_SERVICE_WORKER) && defined(STARFISH_WEBWORKER_HOST)

#include <EscargotPublic.h>

#include "StarfishConfig.h"
#include "binding/ScriptWrappable.h"
#include "core/page/WebBase.h"
#include "core/dom/DOMException.h"
#include "core/dom/ExecutionContext.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/util/debug/Trace.h"
#include "core/modules/serviceworker/host/ServiceWorkerAgent.h"
#include "core/modules/serviceworker/ServiceWorkerRegistrationData.h"
#include "core/modules/serviceworker/host/ServiceWorkerGlobalScope.h"
#include "core/modules/serviceworker/host/ServiceWorkerHostJobHandler.h"
#include "core/modules/serviceworker/host/ServiceWorkerServer.h"
#include "core/modules/serviceworker/host/ServiceWorkerServerInterface.h"
#include "core/modules/serviceworker/ServiceWorkerData.h"
#include "core/modules/worker/WorkerGlobalScope.h"
#include "core/modules/serviceworker/host/ExtendableEvent.h"

namespace Starfish {

void ExtendableEvent::waitUntil(Promise* promise)
{
    TRACEF(HOST, "%s, %d", type()->toUTF8String().data(), isTrusted());

    if (!isTrusted()) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR,
                               "InvalidStateError");
        return;
    }

    if (!isEventActive()) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR,
                               "InvalidStateError");
        return;
    }

    addLifetimePromise(promise);
}

void ExtendableEvent::addLifetimePromise(Promise* promise)
{
    auto onSettledCallback = [](Escargot::ExecutionStateRef* state,
                                ScriptValue thisValue, size_t argc,
                                ScriptValue* argv,
                                bool isNewExPression) -> ScriptValue {
        STARFISH_ASSERT(state->resolveCallee().hasValue());

        auto onPromiseCallback = state->resolveCallee().value();
        auto extendableEvent = static_cast<ExtendableEvent*>(
            onPromiseCallback->asFunctionObject()->extraData());

        extendableEvent->enqueueWaitUntilMicrotask();

        return scriptUndefined();
    };

    auto onSettledFunction =
        createScriptFunction(scriptBindingInstance(), std::string(""),
                             onSettledCallback, 1, true, false);
    onSettledFunction->asFunctionObject()->setExtraData(this);

    auto onRejectedFunction = createScriptFunction(
        scriptBindingInstance(), std::string(""),
        [](Escargot::ExecutionStateRef* state, ScriptValue thisValue,
           size_t argc, ScriptValue* argv,
           bool isNewExPression) -> ScriptValue {
            auto extendableEvent =
                static_cast<ExtendableEvent*>(state->resolveCallee()
                                                  .value()
                                                  ->asFunctionObject()
                                                  ->extraData());
            extendableEvent->m_extensionRejected = true;
            extendableEvent->enqueueWaitUntilMicrotask();
            return scriptUndefined();
        },
        1, true, false);
    onRejectedFunction->asFunctionObject()->setExtraData(this);

    promise->then(onSettledFunction, onRejectedFunction);

    m_extendLifetimePromises.push_back(promise);
    incrementPendingPromiseCount();
}

void ExtendableEvent::enqueueWaitUntilMicrotask()
{
    TRACE_SCOPE(HOST);

    // https://w3c.github.io/ServiceWorker/#dom-extendableevent-waituntil
    // 5. Upon fulfillment or rejection of f, queue a microtask to run these
    // substeps:
    enqueueMicrotask(
        scriptBindingInstance(),
        [](void* data) {
            auto extendableEvent = static_cast<ExtendableEvent*>(data);
            // 5.1. Decrement the pending promises count by one.
            extendableEvent->decrementPendingPromiseCount();
            // 5.2. If the pending promises count is 0, then: ...
            if (extendableEvent->pendingPromisesCount() == 0) {
                extendableEvent->queueExtensionsSettledTask();
            }
        },
        this);
}

void ExtendableEvent::queueExtensionsSettledTask()
{
    executionContext()->webBase()->messageLoop()->addIdler(
        executionContext()->globalScope(),
        [](size_t handle, void* data) {
            TRACE_SCOPE(HOST);
            auto extendableEvent = static_cast<ExtendableEvent*>(data);
            // The event may have been extended again while being dispatched.
            if (extendableEvent->pendingPromisesCount() != 0) {
                return;
            }

            if (extendableEvent->m_extensionsSettledCallback) {
                auto callback = extendableEvent->m_extensionsSettledCallback;
                extendableEvent->m_extensionsSettledCallback = nullptr;
                callback(extendableEvent->m_extensionsSettledData,
                         extendableEvent->m_extensionRejected);
                return;
            }

            auto jobHandler = ServiceWorkerAgent::instance()
                                  ->serviceWorkerServer()
                                  ->jobHandler();

            // 1. Let registration be the current global object's associated
            // service worker's containing service worker registration.
            auto globalScope = static_cast<ServiceWorkerGlobalScope*>(
                extendableEvent->executionContext()->globalScope());
            auto registration = jobHandler->getRegistration(
                globalScope->serviceWorkerData()->registrationId);

            // 2. If registration is unregistered, invoke Try Clear Registration
            // with registration.
            if (!registration) {
                // It has been cleared already.
                return;
            }
            jobHandler->extensionsSettled(registration);
        },
        this);
}

void ExtendableEvent::whenExtensionsSettled(ExtensionsSettledCallback callback,
                                            void* data)
{
    if (pendingPromisesCount() == 0) {
        callback(data, m_extensionRejected);
        return;
    }
    m_extensionsSettledCallback = callback;
    m_extensionsSettledData = data;
}

void ExtendableEvent::incrementPendingPromiseCount()
{
    if (++m_pendingPromisesCount == 1) {
        serviceWorkerData()->addPendingEvent();
    }
}

void ExtendableEvent::decrementPendingPromiseCount()
{
    if (--m_pendingPromisesCount == 0) {
        serviceWorkerData()->removePendingEvent();
    }
}

ServiceWorkerData* ExtendableEvent::serviceWorkerData()
{
    return static_cast<ServiceWorkerGlobalScope*>(
               executionContext()->globalScope())
        ->serviceWorkerData();
}

unsigned int ExtendableEvent::pendingPromisesCount()
{
    return m_pendingPromisesCount;
}

bool ExtendableEvent::isEventActive() const
{
    return m_pendingPromisesCount > 0 || isDispatched();
}

} // namespace Starfish

#endif
