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

#ifdef STARFISH_ENABLE_WORKER

#include "StarfishConfig.h"
#include "Starfish.h"
#include "binding/ScriptBindingWorkerInstance.h"

#include "core/modules/message_loop/MessageLoop.h"
#if !defined(STARFISH_WEBWORKER_HOST)
#include "core/dom/BroadcastChannel.h"
#endif
#include "core/dom/ErrorEvent.h"
#include "core/dom/Event.h"
#include "core/dom/ExecutionContext.h"
#include "core/modules/worker/Worker.h"
#include "core/modules/worker/WorkerHostProxy.h"
#include "core/modules/worker/WebWorker.h"
#include "core/modules/worker/WorkerObjectProxy.h"
#include "core/modules/worker/DedicatedWorkerGlobalScope.h"

namespace Starfish {

DedicatedWorkerGlobalScope::DedicatedWorkerGlobalScope(WebWorker* webWorker,
                                                       ResourceURL* url,
                                                       String* charSet)
    : WorkerGlobalScope(webWorker)
    , m_workerObjectProxy(nullptr)
    , m_name(String::emptyString)
    , m_wasTerminated(false)
{
    m_scriptBindingInstance =
        new ScriptBindingWorkerInstance<DedicatedWorkerGlobalScope>(
            webWorker->scriptEngineInstance(), this);
    initGlobalScope(url, charSet);
}

void DedicatedWorkerGlobalScope::initialize(
    WorkerHost* workerHost, WorkerObjectProxy* workerObjectProxy)
{
    STARFISH_ASSERT(!m_workerObjectProxy);
    m_workerObjectProxy = workerObjectProxy;
    m_name = m_workerObjectProxy->workerName();

    WorkerHostProxy* hostProxy =
        m_workerObjectProxy->workerObject()->workerHostProxy();

    if (!hostProxy->initialize(workerHost)) {
        m_workerObjectProxy->close();
        return;
    }

    hostProxy->entangleTarget(this, workerObjectProxy);

    if (loadMainScript(m_workerObjectProxy->workerType())) {
        m_workerObjectProxy->postTask(
            [](void* data) {
                auto* hostProxy = static_cast<WorkerHostProxy*>(data);
                hostProxy->onScriptLoadFinished();
            },
            hostProxy);
    } else {
        // HTML "run a worker": a script that fails to fetch or parse fires
        // error at the Worker object. The task carries the Worker, which
        // lives on the page's heap, like terminateWorker()'s.
        m_workerObjectProxy->postTask(
            [](void* data) {
                Worker* worker = static_cast<Worker*>(data);
                worker->dispatchEventByUA(new Event(
                    worker->executionContext(),
                    worker->staticStrings()->m_error.localName(), EventInit()));
            },
            m_workerObjectProxy->workerObject());
        m_workerObjectProxy->terminateWorker();
    }
}

void DedicatedWorkerGlobalScope::postMessage(
    ScriptValue message, const GCVector<ScriptObject>& transfer)
{
    if (m_wasTerminated) {
        return;
    }

    STARFISH_ASSERT(m_workerObjectProxy);
    m_workerObjectProxy->postMessage(message, transfer);
}

void DedicatedWorkerGlobalScope::postMessage(
    ScriptValue message, const StructuredSerializeOptions& options)
{
    if (m_wasTerminated) {
        return;
    }

    STARFISH_ASSERT(m_workerObjectProxy);
    m_workerObjectProxy->postMessage(message, options.transfer());
}

#if !defined(STARFISH_WEBWORKER_HOST)
BroadcastChannelRegistry* DedicatedWorkerGlobalScope::ensureBroadcastChannels()
{
    if (!m_broadcastChannels) {
        m_broadcastChannels = new BroadcastChannelRegistry();
    }
    return m_broadcastChannels.value();
}
#endif

void DedicatedWorkerGlobalScope::close()
{
    if (!terminate()) {
        return;
    }

    // The closing worker is postponed to the next to process all currently
    // loaded scripts.
    m_webWorker->messageLoop()->addIdler(
        this,
        [](size_t handle, void* data) {
            auto* self = static_cast<DedicatedWorkerGlobalScope*>(data);
            self->workerObjectProxy()->terminateWorker();
        },
        this);
}

bool DedicatedWorkerGlobalScope::dispatchErrorEvent(ErrorEventInit& errorInfo)
{
    // https://html.spec.whatwg.org/multipage/webappapis.html#report-an-exception
    // 6. An error that an error handler throws is not given to the handlers
    //    again.
    bool notHandled = true;
    if (!m_isReportingError) {
        m_isReportingError = true;
        notHandled = WorkerGlobalScope::dispatchErrorEvent(errorInfo);
        m_isReportingError = false;
    }
    // 7.2. An error the worker did not handle goes to its Worker object.
    if (notHandled) {
        m_workerObjectProxy->reportError(errorInfo);
    }
    return notHandled;
}

void DedicatedWorkerGlobalScope::dispose()
{
    if (m_wasTerminated) {
        return;
    }

    m_wasTerminated = true;
    m_closing = true;

    if (m_workerObjectProxy) {
        m_workerObjectProxy->dispose();
        m_workerObjectProxy = nullptr;
    }

    WorkerGlobalScope::dispose();
}

ScriptBindingInstance* DedicatedWorkerGlobalScope::scriptBindingInstance()
{
    return executionContext()->scriptBindingInstance();
}

DEFINE_EVENT_LISTENER(DedicatedWorkerGlobalScope, message);
DEFINE_EVENT_LISTENER(DedicatedWorkerGlobalScope, messageerror);

} // namespace Starfish

#endif /* STARFISH_ENABLE_WORKER */
