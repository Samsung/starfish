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
#include "core/dom/DOMException.h"
#include "core/dom/ExecutionContext.h"
#include "core/fetch/stream/WritableStream.h"
#include "core/fetch/stream/WritableStreamDefaultWriter.h"

namespace Starfish {

namespace {
    Promise* newRejectedPromise(ScriptBindingInstance* instance,
                                ScriptValue reason)
    {
        auto* promise = new Promise(instance);
        promise->reject(reason);
        return promise;
    }

    Promise* newResolvedPromise(ScriptBindingInstance* instance)
    {
        auto* promise = new Promise(instance);
        promise->fulfill(scriptUndefined());
        return promise;
    }

    ScriptValue releasedError(ScriptBindingInstance* instance)
    {
        return createScriptValue(scriptTypeError(
            instance, String::fromUTF8("The writer has been released")));
    }

    // Sets [[PromiseIsHandled]]: a rejection the stream reports through
    // another promise as well is not an unhandled one.
    void markHandled(Promise* promise)
    {
        auto handler = createScriptFunction(
            promise->scriptBindingInstance(), "",
            [](ScriptExecutionState, ScriptValue, size_t, ScriptValue*,
               bool) -> ScriptValue { return scriptUndefined(); },
            1, true, false);
        promise->then(scriptUndefined(), handler);
    }
} // namespace

// https://streams.spec.whatwg.org/#set-up-writable-stream-default-writer
WritableStreamDefaultWriter::WritableStreamDefaultWriter(
    ExecutionContext* executionContext, WritableStream* stream)
    : ScriptWrappable(this)
    , m_scriptBindingInstance(executionContext->scriptBindingInstance())
    , m_closedPending(false)
    , m_readyPending(false)
{
    if (stream->locked()) {
        throw new DOMException(executionContext,
                               DOMException::Code::SCRIPT_TYPE_ERR);
    }
    m_stream = stream;
    stream->setWriter(this);
    auto* instance = m_scriptBindingInstance;
    switch (stream->state()) {
    case WritableStream::Writable:
        if (!stream->closeQueuedOrInFlight() && stream->backpressure()) {
            m_readyPromise = new Promise(instance);
            m_readyPending = true;
        } else {
            m_readyPromise = newResolvedPromise(instance);
        }
        m_closedPromise = new Promise(instance);
        m_closedPending = true;
        break;
    case WritableStream::Erroring:
        m_readyPromise = newRejectedPromise(instance, stream->storedError());
        markHandled(m_readyPromise);
        m_closedPromise = new Promise(instance);
        m_closedPending = true;
        break;
    case WritableStream::Closed:
        m_readyPromise = newResolvedPromise(instance);
        m_closedPromise = newResolvedPromise(instance);
        break;
    case WritableStream::Errored:
        m_readyPromise = newRejectedPromise(instance, stream->storedError());
        markHandled(m_readyPromise);
        m_closedPromise = newRejectedPromise(instance, stream->storedError());
        markHandled(m_closedPromise);
        break;
    }
}

ScriptBindingInstance* WritableStreamDefaultWriter::scriptBindingInstance()
{
    return m_scriptBindingInstance;
}

// https://streams.spec.whatwg.org/#default-writer-desired-size
Optional<double> WritableStreamDefaultWriter::desiredSize()
{
    if (!m_stream) {
        throwScriptException(m_scriptBindingInstance,
                             releasedError(m_scriptBindingInstance));
    }
    switch (m_stream->state()) {
    case WritableStream::Errored:
        return {};
    case WritableStream::Erroring:
        return {};
    case WritableStream::Closed:
        return 0.0;
    case WritableStream::Writable:
        break;
    }
    return m_stream->controllerGetDesiredSize();
}

// https://streams.spec.whatwg.org/#default-writer-abort
Promise* WritableStreamDefaultWriter::abort(ScriptValue reason)
{
    if (!m_stream) {
        return newRejectedPromise(m_scriptBindingInstance,
                                  releasedError(m_scriptBindingInstance));
    }
    return m_stream->streamAbort(reason);
}

// https://streams.spec.whatwg.org/#default-writer-close
Promise* WritableStreamDefaultWriter::close()
{
    if (!m_stream) {
        return newRejectedPromise(m_scriptBindingInstance,
                                  releasedError(m_scriptBindingInstance));
    }
    if (m_stream->closeQueuedOrInFlight()) {
        return m_stream->rejectedWithTypeError("The stream is already closing");
    }
    return m_stream->streamClose();
}

// https://streams.spec.whatwg.org/#writable-stream-default-writer-release
void WritableStreamDefaultWriter::releaseLock()
{
    if (!m_stream) {
        return;
    }
    ScriptValue error = releasedError(m_scriptBindingInstance);
    ensureReadyPromiseRejected(error);
    ensureClosedPromiseRejected(error);
    m_stream->setWriter(NullOption);
    m_stream = NullOption;
}

// https://streams.spec.whatwg.org/#writable-stream-default-writer-write
Promise* WritableStreamDefaultWriter::write(ScriptValue chunk)
{
    if (!m_stream) {
        return newRejectedPromise(m_scriptBindingInstance,
                                  releasedError(m_scriptBindingInstance));
    }
    WritableStream* stream = m_stream.value();
    double chunkSize = stream->controllerGetChunkSize(chunk);
    // The size algorithm is script and may have released this writer.
    if (!m_stream) {
        return newRejectedPromise(m_scriptBindingInstance,
                                  releasedError(m_scriptBindingInstance));
    }
    switch (stream->state()) {
    case WritableStream::Errored:
        return newRejectedPromise(m_scriptBindingInstance,
                                  stream->storedError());
    case WritableStream::Closed:
        return stream->rejectedWithTypeError("The stream is closing or closed");
    case WritableStream::Erroring:
        if (stream->closeQueuedOrInFlight()) {
            return stream->rejectedWithTypeError(
                "The stream is closing or closed");
        }
        return newRejectedPromise(m_scriptBindingInstance,
                                  stream->storedError());
    case WritableStream::Writable:
        break;
    }
    if (stream->closeQueuedOrInFlight()) {
        return stream->rejectedWithTypeError("The stream is closing or closed");
    }
    return stream->writeChunk(chunk, chunkSize);
}

// https://streams.spec.whatwg.org/#writable-stream-default-writer-close-with-error-propagation
Promise* WritableStreamDefaultWriter::closeWithErrorPropagation()
{
    WritableStream* stream = m_stream.value();
    if (stream->closeQueuedOrInFlight() ||
        stream->state() == WritableStream::Closed) {
        return newResolvedPromise(m_scriptBindingInstance);
    }
    if (stream->state() == WritableStream::Errored) {
        return newRejectedPromise(m_scriptBindingInstance,
                                  stream->storedError());
    }
    return stream->streamClose();
}

// https://streams.spec.whatwg.org/#writable-stream-default-writer-ensure-closed-promise-rejected
void WritableStreamDefaultWriter::ensureClosedPromiseRejected(ScriptValue error)
{
    if (m_closedPending) {
        m_closedPromise->reject(error);
        m_closedPending = false;
    } else {
        m_closedPromise = newRejectedPromise(m_scriptBindingInstance, error);
    }
    markHandled(m_closedPromise);
}

// https://streams.spec.whatwg.org/#writable-stream-default-writer-ensure-ready-promise-rejected
void WritableStreamDefaultWriter::ensureReadyPromiseRejected(ScriptValue error)
{
    if (m_readyPending) {
        m_readyPromise->reject(error);
        m_readyPending = false;
    } else {
        m_readyPromise = newRejectedPromise(m_scriptBindingInstance, error);
    }
    markHandled(m_readyPromise);
}

void WritableStreamDefaultWriter::resolveClosedPromise()
{
    m_closedPromise->fulfill(scriptUndefined());
    m_closedPending = false;
}

void WritableStreamDefaultWriter::rejectClosedPromise(ScriptValue error)
{
    // A writer acquired after the stream errored already has it rejected.
    if (!m_closedPending) {
        return;
    }
    m_closedPromise->reject(error);
    m_closedPending = false;
    markHandled(m_closedPromise);
}

void WritableStreamDefaultWriter::resolveReadyPromise()
{
    m_readyPromise->fulfill(scriptUndefined());
    m_readyPending = false;
}

void WritableStreamDefaultWriter::resetReadyPromise()
{
    m_readyPromise = new Promise(m_scriptBindingInstance);
    m_readyPending = true;
}

} // namespace Starfish
