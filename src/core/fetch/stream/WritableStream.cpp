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
#include "core/fetch/stream/QueuingStrategy.h"
#include "core/fetch/stream/TransformStream.h"
#include "core/fetch/stream/WritableStream.h"
#include "core/fetch/stream/WritableStreamDefaultController.h"
#include "core/fetch/stream/WritableStreamDefaultWriter.h"

namespace Starfish {

struct WritableStream::SinkSettlement : public gc {
    WritableStream* stream;
    SinkOperation operation;
    bool rejected;
    ScriptValue value;
    SinkSettlement(WritableStream* stream, SinkOperation operation,
                   bool rejected, ScriptValue value)
        : stream(stream)
        , operation(operation)
        , rejected(rejected)
        , value(value)
    {
    }
};

WritableStream::WritableStream(ExecutionContext* executionContext)
    : ScriptWrappable(this)
    , m_executionContext(executionContext)
    , m_controller(new WritableStreamDefaultController(executionContext, this))
    , m_first(0)
    , m_highWaterMark(1)
    , m_queueTotalSize(0)
    , m_pendingAbortReason(scriptUndefined())
    , m_storedError(scriptUndefined())
    , m_observedOperation(SinkOperation::Start)
    , m_state(Writable)
    , m_backpressure(false)
    , m_started(false)
    , m_closeQueued(false)
    , m_hasChunkSizes(false)
    , m_pendingAbortWasAlreadyErroring(false)
    , m_observingSink(false)
{
}

void WritableStream::setStrategy(const QueuingStrategy& strategy)
{
    m_highWaterMark = strategy.highWaterMark;
    m_sizeAlgorithm = strategy.size;
    m_hasChunkSizes = strategy.size.hasValue();
    m_backpressure = controllerGetBackpressure();
}

// https://streams.spec.whatwg.org/#create-writable-stream
WritableStream::WritableStream(ExecutionContext* executionContext,
                               TransformStream* transform,
                               const QueuingStrategy& strategy,
                               ScriptValue startPromise)
    : WritableStream(executionContext)
{
    m_transform = transform;
    setStrategy(strategy);
    observeSinkResult(SinkOperation::Start, startPromise, {});
}

// https://streams.spec.whatwg.org/#ws-constructor
WritableStream::WritableStream(ExecutionContext* executionContext,
                               Optional<ScriptObject> underlyingSink,
                               ScriptValue strategy)
    : WritableStream(executionContext)
{
    m_sink = underlyingSink;
    struct Setup {
        WritableStream* stream;
        ScriptValue strategy;
        ScriptValue controller;
    } setup{ this, strategy, m_controller->scriptValue() };
    Optional<ScriptValue> exception;
    auto result = evaluateScript(
        scriptBindingInstance(),
        [](ScriptExecutionState state, void* data) -> ScriptValue {
            auto* setup = static_cast<Setup*>(data);
            auto* stream = setup->stream;
            // The strategy is converted as an argument, before the sink
            // dictionary; members are read in lexicographical order.
            QueuingStrategy strategy(1);
            strategy.read(state, setup->strategy);
            Optional<ScriptValue> start;
            if (stream->m_sink) {
                auto* sink = stream->m_sink.value();
                stream->m_abortAlgorithm =
                    readStreamCallback(state, sink, "abort");
                stream->m_closeAlgorithm =
                    readStreamCallback(state, sink, "close");
                start = readStreamCallback(state, sink, "start");
                auto type = readStreamMember(state, sink, "type");
                stream->m_writeAlgorithm =
                    readStreamCallback(state, sink, "write");
                if (!isUndefinedScriptValue(type)) {
                    throwScriptRangeError(
                        state,
                        createScriptASCIIString("Invalid type is specified"));
                }
            }
            strategy.validateHighWaterMark(state);
            stream->setStrategy(strategy);
            return start ? callScriptFunction(
                               state, start.value(), &setup->controller, 1,
                               createScriptValue(stream->m_sink.value()))
                         : scriptUndefined();
        },
        &setup, exception);
    if (exception) {
        throwScriptException(scriptBindingInstance(), exception.value());
    }
    observeSinkResult(SinkOperation::Start, result, {});
}

ScriptBindingInstance* WritableStream::scriptBindingInstance()
{
    return m_executionContext->scriptBindingInstance();
}

Promise* WritableStream::resolvedPromise()
{
    auto* promise = new Promise(scriptBindingInstance());
    promise->fulfill(scriptUndefined());
    return promise;
}

Promise* WritableStream::rejectedWithTypeError(const char* message)
{
    auto* instance = scriptBindingInstance();
    auto* promise = new Promise(instance);
    promise->reject(createScriptValue(
        scriptTypeError(instance, String::fromUTF8(message, strlen(message)))));
    return promise;
}

// https://streams.spec.whatwg.org/#ws-abort
Promise* WritableStream::abort(ScriptValue reason)
{
    if (locked()) {
        return rejectedWithTypeError("Cannot abort a locked stream");
    }
    return streamAbort(reason);
}

// https://streams.spec.whatwg.org/#ws-close
Promise* WritableStream::close()
{
    if (locked()) {
        return rejectedWithTypeError("Cannot close a locked stream");
    }
    if (closeQueuedOrInFlight()) {
        return rejectedWithTypeError("The stream is already closing");
    }
    return streamClose();
}

// https://streams.spec.whatwg.org/#ws-get-writer
WritableStreamDefaultWriter* WritableStream::getWriter()
{
    return new WritableStreamDefaultWriter(m_executionContext, this);
}

// https://streams.spec.whatwg.org/#writable-stream-abort
Promise* WritableStream::streamAbort(ScriptValue reason)
{
    if (m_state == Closed || m_state == Errored) {
        return resolvedPromise();
    }
    m_controller->signalAbort(reason);
    // An abort listener may have closed or errored the stream.
    if (m_state == Closed || m_state == Errored) {
        return resolvedPromise();
    }
    if (m_pendingAbortPromise) {
        return m_pendingAbortPromise.value();
    }
    bool wasAlreadyErroring = false;
    if (m_state == Erroring) {
        wasAlreadyErroring = true;
        reason = scriptUndefined();
    }
    auto* promise = new Promise(scriptBindingInstance());
    m_pendingAbortPromise = promise;
    m_pendingAbortReason = reason;
    m_pendingAbortWasAlreadyErroring = wasAlreadyErroring;
    if (!wasAlreadyErroring) {
        startErroring(reason);
    }
    return promise;
}

// https://streams.spec.whatwg.org/#writable-stream-close
Promise* WritableStream::streamClose()
{
    if (m_state == Closed || m_state == Errored) {
        return rejectedWithTypeError("The stream is closed or errored");
    }
    auto* promise = new Promise(scriptBindingInstance());
    m_closeRequest = promise;
    if (m_writer && m_backpressure && m_state == Writable) {
        m_writer->resolveReadyPromise();
    }
    controllerClose();
    return promise;
}

// https://streams.spec.whatwg.org/#writable-stream-close-queued-or-in-flight
bool WritableStream::closeQueuedOrInFlight() const
{
    return m_closeRequest || m_inFlightCloseRequest;
}

// https://streams.spec.whatwg.org/#writable-stream-deal-with-rejection
void WritableStream::dealWithRejection(ScriptValue error)
{
    if (m_state == Writable) {
        startErroring(error);
        return;
    }
    finishErroring();
}

// https://streams.spec.whatwg.org/#writable-stream-finish-erroring
void WritableStream::finishErroring()
{
    STARFISH_ASSERT(m_state == Erroring && !hasOperationMarkedInFlight());
    m_state = Errored;
    GCVector<Promise*> requests;
    for (size_t i = m_first; i < m_writeRequests.size(); i++) {
        if (m_writeRequests[i]) {
            requests.push_back(m_writeRequests[i]);
        }
    }
    resetQueue();
    ScriptValue storedError = m_storedError;
    for (auto* request : requests) {
        request->reject(storedError);
    }
    if (!m_pendingAbortPromise) {
        rejectCloseAndClosedPromiseIfNeeded();
        return;
    }
    auto* abortPromise = m_pendingAbortPromise.value();
    m_pendingAbortPromise = NullOption;
    if (m_pendingAbortWasAlreadyErroring) {
        abortPromise->reject(storedError);
        rejectCloseAndClosedPromiseIfNeeded();
        return;
    }
    ScriptValue reason = m_pendingAbortReason;
    m_pendingAbortReason = scriptUndefined();
    m_abortingPromise = abortPromise;
    if (m_transform) {
        auto result = m_transform->sinkAbort(reason);
        controllerClearAlgorithms();
        observeSinkPromise(SinkOperation::Abort, result);
        return;
    }
    Optional<ScriptValue> exception;
    auto result = invokeSink(m_abortAlgorithm, &reason, 1, exception);
    controllerClearAlgorithms();
    observeSinkResult(SinkOperation::Abort, result, exception);
}

// https://streams.spec.whatwg.org/#writable-stream-finish-in-flight-close
void WritableStream::finishInFlightClose()
{
    m_inFlightCloseRequest.value()->fulfill(scriptUndefined());
    m_inFlightCloseRequest = NullOption;
    STARFISH_ASSERT(m_state == Writable || m_state == Erroring);
    if (m_state == Erroring) {
        // The close succeeded, so the error that was pending is dropped.
        m_storedError = scriptUndefined();
        if (m_pendingAbortPromise) {
            m_pendingAbortPromise.value()->fulfill(scriptUndefined());
            m_pendingAbortPromise = NullOption;
        }
    }
    m_state = Closed;
    if (m_writer) {
        m_writer->resolveClosedPromise();
    }
}

// https://streams.spec.whatwg.org/#writable-stream-finish-in-flight-close-with-error
void WritableStream::finishInFlightCloseWithError(ScriptValue error)
{
    m_inFlightCloseRequest.value()->reject(error);
    m_inFlightCloseRequest = NullOption;
    if (m_pendingAbortPromise) {
        m_pendingAbortPromise.value()->reject(error);
        m_pendingAbortPromise = NullOption;
    }
    dealWithRejection(error);
}

// https://streams.spec.whatwg.org/#writable-stream-finish-in-flight-write
void WritableStream::finishInFlightWrite()
{
    m_inFlightWriteRequest.value()->fulfill(scriptUndefined());
    m_inFlightWriteRequest = NullOption;
}

// https://streams.spec.whatwg.org/#writable-stream-finish-in-flight-write-with-error
void WritableStream::finishInFlightWriteWithError(ScriptValue error)
{
    m_inFlightWriteRequest.value()->reject(error);
    m_inFlightWriteRequest = NullOption;
    dealWithRejection(error);
}

// https://streams.spec.whatwg.org/#writable-stream-has-operation-marked-in-flight
bool WritableStream::hasOperationMarkedInFlight() const
{
    return m_inFlightWriteRequest || m_inFlightCloseRequest;
}

// https://streams.spec.whatwg.org/#writable-stream-reject-close-and-closed-promise-if-needed
void WritableStream::rejectCloseAndClosedPromiseIfNeeded()
{
    STARFISH_ASSERT(m_state == Errored);
    if (m_closeRequest) {
        m_closeRequest.value()->reject(m_storedError);
        m_closeRequest = NullOption;
    }
    if (m_writer) {
        m_writer->rejectClosedPromise(m_storedError);
    }
}

// https://streams.spec.whatwg.org/#writable-stream-start-erroring
void WritableStream::startErroring(ScriptValue reason)
{
    STARFISH_ASSERT(m_state == Writable);
    m_state = Erroring;
    m_storedError = reason;
    if (m_writer) {
        m_writer->ensureReadyPromiseRejected(reason);
    }
    if (!hasOperationMarkedInFlight() && m_started) {
        finishErroring();
    }
}

// https://streams.spec.whatwg.org/#writable-stream-update-backpressure
void WritableStream::updateBackpressure(bool backpressure)
{
    STARFISH_ASSERT(m_state == Writable && !closeQueuedOrInFlight());
    if (m_writer && backpressure != m_backpressure) {
        if (backpressure) {
            m_writer->resetReadyPromise();
        } else {
            m_writer->resolveReadyPromise();
        }
    }
    m_backpressure = backpressure;
}

// https://streams.spec.whatwg.org/#writable-stream-default-controller-advance-queue-if-needed
void WritableStream::controllerAdvanceQueueIfNeeded()
{
    if (!m_started || m_inFlightWriteRequest) {
        return;
    }
    STARFISH_ASSERT(m_state == Writable || m_state == Erroring);
    if (m_state == Erroring) {
        finishErroring();
        return;
    }
    if (queueIsEmpty()) {
        return;
    }
    if (m_first == m_queue.size()) {
        controllerProcessClose();
    } else {
        controllerProcessWrite(m_queue[m_first]);
    }
}

// https://streams.spec.whatwg.org/#writable-stream-default-controller-clear-algorithms
void WritableStream::controllerClearAlgorithms()
{
    m_sink = NullOption;
    m_transform = NullOption;
    m_writeAlgorithm = NullOption;
    m_closeAlgorithm = NullOption;
    m_abortAlgorithm = NullOption;
    m_sizeAlgorithm = NullOption;
}

// https://streams.spec.whatwg.org/#writable-stream-default-controller-close
void WritableStream::controllerClose()
{
    m_closeQueued = true;
    controllerAdvanceQueueIfNeeded();
}

// https://streams.spec.whatwg.org/#writable-stream-default-controller-error
void WritableStream::controllerError(ScriptValue error)
{
    STARFISH_ASSERT(m_state == Writable);
    controllerClearAlgorithms();
    startErroring(error);
}

// https://streams.spec.whatwg.org/#writable-stream-default-controller-error-if-needed
void WritableStream::controllerErrorIfNeeded(ScriptValue error)
{
    if (m_state == Writable) {
        controllerError(error);
    }
}

// https://streams.spec.whatwg.org/#writable-stream-default-controller-get-backpressure
bool WritableStream::controllerGetBackpressure() const
{
    return controllerGetDesiredSize() <= 0;
}

// https://streams.spec.whatwg.org/#writable-stream-default-controller-get-chunk-size
double WritableStream::controllerGetChunkSize(ScriptValue chunk)
{
    if (!m_sizeAlgorithm) {
        return 1;
    }
    struct SizeCall {
        ScriptValue callback;
        ScriptValue chunk;
    } call{ m_sizeAlgorithm.value(), chunk };
    Optional<ScriptValue> exception;
    auto result = evaluateScript(
        scriptBindingInstance(),
        [](ScriptExecutionState state, void* data) -> ScriptValue {
            auto* call = static_cast<SizeCall*>(data);
            auto result = callScriptFunction(
                state, call->callback, &call->chunk, 1, scriptUndefined());
            return createScriptValue(scriptValueToNumber(state, result));
        },
        &call, exception);
    if (exception) {
        controllerErrorIfNeeded(exception.value());
        return 1;
    }
    return scriptValueAsDouble(result);
}

// https://streams.spec.whatwg.org/#writable-stream-default-controller-get-desired-size
double WritableStream::controllerGetDesiredSize() const
{
    return m_highWaterMark - m_queueTotalSize;
}

// https://streams.spec.whatwg.org/#writable-stream-default-controller-process-close
void WritableStream::controllerProcessClose()
{
    m_inFlightCloseRequest = m_closeRequest;
    m_closeRequest = NullOption;
    m_closeQueued = false;
    if (m_transform) {
        auto result = m_transform->sinkClose();
        controllerClearAlgorithms();
        observeSinkPromise(SinkOperation::Close, result);
        return;
    }
    Optional<ScriptValue> exception;
    auto result = invokeSink(m_closeAlgorithm, nullptr, 0, exception);
    controllerClearAlgorithms();
    observeSinkResult(SinkOperation::Close, result, exception);
}

// https://streams.spec.whatwg.org/#writable-stream-default-controller-process-write
void WritableStream::controllerProcessWrite(ScriptValue chunk)
{
    m_inFlightWriteRequest = m_writeRequests[m_first];
    m_writeRequests[m_first] = nullptr;
    if (m_transform) {
        observeSinkPromise(SinkOperation::Write, m_transform->sinkWrite(chunk));
        return;
    }
    ScriptValue argv[] = { chunk, m_controller->scriptValue() };
    Optional<ScriptValue> exception;
    auto result = invokeSink(m_writeAlgorithm, argv, 2, exception);
    observeSinkResult(SinkOperation::Write, result, exception);
}

Promise* WritableStream::writeChunk(ScriptValue chunk, double chunkSize)
{
    auto* promise = new Promise(scriptBindingInstance());
    // https://streams.spec.whatwg.org/#enqueue-value-with-size
    bool validSize = chunkSize >= 0 && std::isfinite(chunkSize);
    // A chunk whose size is rejected still takes its slot, next to its
    // promise: the stream is errored below and the queue is then dropped.
    m_queue.push_back(chunk);
    m_writeRequests.push_back(promise);
    if (m_hasChunkSizes) {
        m_sizes.push_back(validSize ? chunkSize : 0);
    }
    if (!validSize) {
        controllerErrorIfNeeded(createScriptValue(scriptRangeError(
            scriptBindingInstance(), String::fromUTF8("Invalid chunk size"))));
        return promise;
    }
    m_queueTotalSize += chunkSize;
    if (!closeQueuedOrInFlight() && m_state == Writable) {
        updateBackpressure(controllerGetBackpressure());
    }
    controllerAdvanceQueueIfNeeded();
    return promise;
}

bool WritableStream::queueIsEmpty() const
{
    return m_first == m_queue.size() && !m_closeQueued;
}

// https://streams.spec.whatwg.org/#dequeue-value
void WritableStream::dequeueValue()
{
    double size = m_hasChunkSizes ? m_sizes[m_first] : 1;
    m_queue[m_first] = nullptr;
    m_first++;
    m_queueTotalSize = std::max(0.0, m_queueTotalSize - size);
    if (m_first == m_queue.size()) {
        m_queue.clear();
        m_writeRequests.clear();
        m_sizes.clear();
        m_first = 0;
    } else if (m_first >= 32 && m_first >= m_queue.size() - m_first) {
        // Drop the consumed prefix once it outweighs what is still queued.
        m_queue.erase(m_queue.begin(), m_queue.begin() + m_first);
        m_writeRequests.erase(m_writeRequests.begin(),
                              m_writeRequests.begin() + m_first);
        if (m_hasChunkSizes) {
            m_sizes.erase(m_sizes.begin(), m_sizes.begin() + m_first);
        }
        m_first = 0;
    }
}

// https://streams.spec.whatwg.org/#reset-queue
void WritableStream::resetQueue()
{
    m_queue.clear();
    m_writeRequests.clear();
    m_sizes.clear();
    m_first = 0;
    m_queueTotalSize = 0;
    m_closeQueued = false;
}

ScriptValue WritableStream::invokeSink(Optional<ScriptValue> callback,
                                       ScriptValue* argv, size_t argc,
                                       Optional<ScriptValue>& exception)
{
    if (!callback) {
        return scriptUndefined();
    }
    struct SinkCall {
        ScriptValue callback;
        ScriptValue receiver;
        ScriptValue* argv;
        size_t argc;
    } call{ callback.value(), createScriptValue(m_sink.value()), argv, argc };
    return evaluateScript(
        scriptBindingInstance(),
        [](ScriptExecutionState state, void* data) -> ScriptValue {
            auto* call = static_cast<SinkCall*>(data);
            return callScriptFunction(state, call->callback, call->argv,
                                      call->argc, call->receiver);
        },
        &call, exception);
}

template <bool rejected>
ScriptValue WritableStream::sinkReaction(ScriptExecutionState state,
                                         ScriptValue, size_t argc,
                                         ScriptValue* argv, bool)
{
    auto* stream = static_cast<WritableStream*>(scriptCalleeWrappable(state));
    // Cleared first: settling may invoke the next sink algorithm.
    stream->m_observingSink = false;
    stream->sinkSettled(stream->m_observedOperation, rejected,
                        argc ? argv[0] : scriptUndefined());
    return scriptUndefined();
}

void WritableStream::scheduleSinkSettlement(SinkOperation operation,
                                            bool rejected, ScriptValue value)
{
    enqueueMicrotask(
        scriptBindingInstance(),
        [](void* data) {
            auto* settlement = static_cast<SinkSettlement*>(data);
            settlement->stream->sinkSettled(
                settlement->operation, settlement->rejected, settlement->value);
        },
        new SinkSettlement(this, operation, rejected, value));
}

// The sink runs one algorithm at a time, so one pair of reaction functions
// serves every promise it returns.
void WritableStream::createSinkReactions()
{
    if (!m_sinkFulfilled) {
        m_sinkFulfilled = createScriptCallback("", sinkReaction<false>, 1);
        m_sinkRejected = createScriptCallback("", sinkReaction<true>, 1);
    }
    // The shared reactions can attribute a result to one operation only.
    STARFISH_ASSERT(!m_observingSink);
}

void WritableStream::observeSinkPromise(SinkOperation operation,
                                        ScriptValue promise)
{
    createSinkReactions();
    m_observedOperation = operation;
    m_observingSink = true;
    thenScriptPromise(scriptBindingInstance(), promise, m_sinkFulfilled.value(),
                      m_sinkRejected.value());
}

// A sink algorithm's outcome is acted on in a promise reaction, also when the
// algorithm is absent, returned a plain value or threw: the standard wraps
// each of those in a promise first.
void WritableStream::observeSinkResult(SinkOperation operation,
                                       ScriptValue result,
                                       Optional<ScriptValue> exception)
{
    if (exception) {
        scheduleSinkSettlement(operation, true, exception.value());
        return;
    }
    if (!isObjectScriptValue(result)) {
        scheduleSinkSettlement(operation, false, scriptUndefined());
        return;
    }
    createSinkReactions();
    m_observedOperation = operation;
    m_observingSink = true;
    Optional<ScriptValue> error;
    observeScriptPromiseResolution(scriptBindingInstance(), result,
                                   m_sinkFulfilled.value(),
                                   m_sinkRejected.value(), error);
    if (error) {
        m_observingSink = false;
        scheduleSinkSettlement(operation, true, error.value());
    }
}

void WritableStream::sinkSettled(SinkOperation operation, bool rejected,
                                 ScriptValue value)
{
    switch (operation) {
    case SinkOperation::Start:
        // https://streams.spec.whatwg.org/#set-up-writable-stream-default-controller
        STARFISH_ASSERT(m_state == Writable || m_state == Erroring);
        m_started = true;
        if (rejected) {
            dealWithRejection(value);
        } else {
            controllerAdvanceQueueIfNeeded();
        }
        return;
    case SinkOperation::Write:
        // https://streams.spec.whatwg.org/#writable-stream-default-controller-process-write
        if (rejected) {
            if (m_state == Writable) {
                controllerClearAlgorithms();
            }
            finishInFlightWriteWithError(value);
            return;
        }
        finishInFlightWrite();
        STARFISH_ASSERT(m_state == Writable || m_state == Erroring);
        dequeueValue();
        if (!closeQueuedOrInFlight() && m_state == Writable) {
            updateBackpressure(controllerGetBackpressure());
        }
        controllerAdvanceQueueIfNeeded();
        return;
    case SinkOperation::Close:
        // https://streams.spec.whatwg.org/#writable-stream-default-controller-process-close
        if (rejected) {
            finishInFlightCloseWithError(value);
        } else {
            finishInFlightClose();
        }
        return;
    case SinkOperation::Abort: {
        // https://streams.spec.whatwg.org/#writable-stream-finish-erroring
        auto* promise = m_abortingPromise.value();
        m_abortingPromise = NullOption;
        if (rejected) {
            promise->reject(value);
        } else {
            promise->fulfill(scriptUndefined());
        }
        rejectCloseAndClosedPromiseIfNeeded();
        return;
    }
    }
}

} // namespace Starfish
