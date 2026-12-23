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
#include "binding/ScriptBindingInstance.h"
#include "core/dom/AbortController.h"
#include "core/dom/AbortSignal.h"
#include "core/dom/ExecutionContext.h"
#include "core/fetch/stream/WritableStream.h"
#include "core/fetch/stream/WritableStreamDefaultController.h"

namespace Starfish {

WritableStreamDefaultController::WritableStreamDefaultController(
    ExecutionContext* executionContext, WritableStream* stream)
    : ScriptWrappable(this)
    , m_executionContext(executionContext)
    , m_stream(stream)
    , m_abortReason(scriptUndefined())
    , m_abortSignaled(false)
{
}

ScriptBindingInstance* WritableStreamDefaultController::scriptBindingInstance()
{
    return m_executionContext->scriptBindingInstance();
}

// https://streams.spec.whatwg.org/#ws-default-controller-signal
AbortSignal* WritableStreamDefaultController::signal()
{
    if (!m_abortController) {
        m_abortController = new AbortController(m_executionContext);
        if (m_abortSignaled) {
            m_abortController->signal()->signalAbort(m_abortReason);
            m_abortReason = scriptUndefined();
        }
    }
    return m_abortController->signal();
}

// https://streams.spec.whatwg.org/#ws-default-controller-error
void WritableStreamDefaultController::error(ScriptValue error)
{
    if (m_stream->state() != WritableStream::Writable) {
        return;
    }
    m_stream->controllerError(error);
}

void WritableStreamDefaultController::signalAbort(ScriptValue reason)
{
    if (m_abortController) {
        m_abortController->signal()->signalAbort(reason);
        return;
    }
    if (!m_abortSignaled) {
        m_abortSignaled = true;
        m_abortReason = reason;
    }
}

} // namespace Starfish
