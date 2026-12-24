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

#if defined(STARFISH_ENABLE_WORKER)

#include "StarfishConfig.h"

#include "core/page/WebBase.h"
#include "core/dom/ErrorEvent.h"
#include "core/dom/ExecutionContext.h"
#include "core/page/WebBase.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "binding/ScriptBindingInstance.h"
#include "StaticStrings.h"
#include "core/modules/worker/Worker.h"
#include "core/modules/worker/WorkerThread.h"
#include "core/modules/worker/WorkerHostProxy.h"
#include "core/modules/worker/DedicatedWorkerGlobalScope.h"
#include "core/modules/worker/WorkerObjectProxy.h"

namespace Starfish {

WorkerObjectProxy::WorkerObjectProxy(ExecutionContext* executionContext,
                                     Worker* worker)
    : WorkerProxy(executionContext, worker->workerThread())
    , m_workerObject(worker)
{
    entangleTarget(m_workerObject, m_workerObject->workerHostProxy());
}

MessageLoop* WorkerObjectProxy::targetMessageLoop()
{
    return m_workerObject->executionContext()->webBase()->messageLoop();
}

ExecutionContext* WorkerObjectProxy::targetExecutionContext()
{
    return m_workerObject->executionContext();
}

String* WorkerObjectProxy::workerName() const
{
    return m_workerObject->workerOptions().name();
}

WorkerType WorkerObjectProxy::workerType() const
{
    return m_workerObject->workerOptions().workerType();
}

void WorkerObjectProxy::postSerializedMessage(
    SerializeWithTransferResult* serializedMessage)
{
    postMessageToEntangledEventTarget(serializedMessage);
}

void WorkerObjectProxy::reportError(const ErrorData& error)
{
    if (m_isClosed) {
        return;
    }
    // The strings live on this thread's heap, so the task carries copies.
    struct Report {
        Worker* worker;
        std::string message;
        std::string filename;
        uint32_t lineno;
        uint32_t colno;
    };
    targetMessageLoop()->addIdlerWithNoGCRootingInOtherThread(
        m_workerThread->workerMessageLoopGlobalScope(),
        [](size_t, void* data) {
            std::unique_ptr<Report> report(static_cast<Report*>(data));
            Worker* worker = report->worker;
            // The page terminated it in the meantime.
            if (worker->workerHostProxy()->isClosed()) {
                return;
            }
            auto context = worker->executionContext();
            // https://html.spec.whatwg.org/multipage/webappapis.html#report-an-exception
            // The error attribute stays null: the value cannot leave its realm.
            ErrorEventInit init;
            init.setCancelable(true);
            init.setMessage(String::fromUTF8(report->message.data(),
                                             report->message.size()));
            init.setFilename(String::fromUTF8(report->filename.data(),
                                              report->filename.size()));
            init.setLineno(report->lineno);
            init.setColno(report->colno);
            init.setError(scriptNull());
            auto event = new ErrorEvent(
                context, worker->staticStrings()->m_error.localName(), init);
            worker->dispatchEventByUA(event);
            // Nor did the Worker's handlers handle it: report it for the
            // Worker's own global.
            if (!event->defaultPrevented()) {
                context->scriptBindingInstance()
                    ->dispatchErrorEventToGlobalScope(init);
            }
        },
        [](void* data) { delete static_cast<Report*>(data); },
        new Report{ m_workerObject, error.message()->toUTF8NonGCString(),
                    error.filename()->toUTF8NonGCString(), error.lineno(),
                    error.colno() });
}

void WorkerObjectProxy::terminateWorker()
{
    // The task runs on the page's thread, possibly after this thread and its
    // heap are gone; it carries the Worker, which lives on the page's heap.
    postTask([](void* data) { static_cast<Worker*>(data)->terminate(); },
             m_workerObject);
    close();
}

} // namespace Starfish

#endif
