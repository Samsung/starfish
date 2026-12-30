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
#include "core/dom/ExecutionContext.h"
#include "core/fetch/stream/GenericTransformStream.h"
#include "core/fetch/stream/QueuingStrategy.h"
#include "core/fetch/stream/ReadableStream.h"
#include "core/fetch/stream/TransformStream.h"
#include "core/fetch/stream/TransformStreamDefaultController.h"
#include "core/fetch/stream/WritableStream.h"

namespace Starfish {

TransformStream::TransformStream(ExecutionContext* executionContext)
    : ScriptWrappable(this)
    , m_executionContext(executionContext)
    , m_readable(nullptr)
    , m_writable(nullptr)
    , m_controller(new TransformStreamDefaultController(this))
    , m_finishReason(scriptUndefined())
    , m_blockedChunk(scriptUndefined())
    , m_finishOperation(FinishOperation::Close)
    , m_backpressure(true)
{
}

// https://streams.spec.whatwg.org/#transformstream-set-up
TransformStream::TransformStream(ExecutionContext* executionContext,
                                 GenericTransformStream* transformer)
    : TransformStream(executionContext)
{
    m_nativeTransformer = transformer;
    auto* startPromise = new Promise(scriptBindingInstance());
    m_writable = new WritableStream(executionContext, this, QueuingStrategy(1),
                                    startPromise->scriptValue());
    m_readable = new ReadableStream(executionContext, this, QueuingStrategy(0),
                                    startPromise->scriptValue());
    startPromise->fulfill(scriptUndefined());
}

// https://streams.spec.whatwg.org/#ts-constructor
TransformStream::TransformStream(ExecutionContext* executionContext,
                                 Optional<ScriptObject> transformer,
                                 ScriptValue writableStrategy,
                                 ScriptValue readableStrategy)
    : TransformStream(executionContext)
{
    m_transformer = transformer;
    struct Setup {
        TransformStream* stream;
        ScriptValue writableStrategy;
        ScriptValue readableStrategy;
        Promise* startPromise;
    } setup{ this, writableStrategy, readableStrategy,
             new Promise(scriptBindingInstance()) };
    Optional<ScriptValue> exception;
    auto result = evaluateScript(
        scriptBindingInstance(),
        [](ScriptExecutionState state, void* data) -> ScriptValue {
            auto* setup = static_cast<Setup*>(data);
            auto* stream = setup->stream;
            // The strategies are converted as arguments, before the
            // transformer dictionary; members are read in lexicographical
            // order.
            QueuingStrategy writableStrategy(1);
            writableStrategy.read(state, setup->writableStrategy);
            QueuingStrategy readableStrategy(0);
            readableStrategy.read(state, setup->readableStrategy);
            Optional<ScriptValue> start;
            if (stream->m_transformer) {
                auto* transformer = stream->m_transformer.value();
                stream->m_cancelAlgorithm =
                    readStreamCallback(state, transformer, "cancel");
                stream->m_flushAlgorithm =
                    readStreamCallback(state, transformer, "flush");
                auto readableType =
                    readStreamMember(state, transformer, "readableType");
                start = readStreamCallback(state, transformer, "start");
                stream->m_transformAlgorithm =
                    readStreamCallback(state, transformer, "transform");
                auto writableType =
                    readStreamMember(state, transformer, "writableType");
                if (!isUndefinedScriptValue(readableType) ||
                    !isUndefinedScriptValue(writableType)) {
                    throwScriptRangeError(
                        state,
                        createScriptASCIIString("Invalid type is specified"));
                }
            }
            readableStrategy.validateHighWaterMark(state);
            writableStrategy.validateHighWaterMark(state);

            // https://streams.spec.whatwg.org/#initialize-transform-stream
            auto startPromise = setup->startPromise->scriptValue();
            stream->m_writable =
                new WritableStream(stream->m_executionContext, stream,
                                   writableStrategy, startPromise);
            stream->m_readable =
                new ReadableStream(stream->m_executionContext, stream,
                                   readableStrategy, startPromise);
            if (!start) {
                return scriptUndefined();
            }
            auto controller = stream->m_controller->scriptValue();
            return callScriptFunction(
                state, start.value(), &controller, 1,
                createScriptValue(stream->m_transformer.value()));
        },
        &setup, exception);
    if (exception) {
        throwScriptException(scriptBindingInstance(), exception.value());
    }
    setup.startPromise->resolve(result);
}

ScriptBindingInstance* TransformStream::scriptBindingInstance()
{
    return m_executionContext->scriptBindingInstance();
}

// https://streams.spec.whatwg.org/#transform-stream-default-sink-write-algorithm
ScriptValue TransformStream::sinkWrite(ScriptValue chunk)
{
    if (!m_backpressure) {
        return controllerPerformTransform(chunk);
    }
    m_blockedChunk = chunk;
    if (!m_backpressureRelieved) {
        m_backpressureRelieved =
            createScriptCallback("", backpressureRelieved, 1);
    }
    return thenScriptPromise(scriptBindingInstance(),
                             backpressureChangePromise(),
                             m_backpressureRelieved.value(), scriptUndefined());
}

ScriptValue TransformStream::backpressureRelieved(ScriptExecutionState state,
                                                  ScriptValue, size_t,
                                                  ScriptValue*, bool)
{
    auto* stream = static_cast<TransformStream*>(scriptCalleeWrappable(state));
    auto chunk = stream->m_blockedChunk;
    stream->m_blockedChunk = scriptUndefined();
    auto* writable = stream->m_writable;
    if (writable->state() == WritableStream::Erroring) {
        throwScriptException(stream->scriptBindingInstance(),
                             writable->storedError());
    }
    STARFISH_ASSERT(writable->state() == WritableStream::Writable);
    return stream->controllerPerformTransform(chunk);
}

// https://streams.spec.whatwg.org/#transform-stream-default-sink-abort-algorithm
ScriptValue TransformStream::sinkAbort(ScriptValue reason)
{
    return finish(FinishOperation::Abort, m_cancelAlgorithm, &reason, 1,
                  reason);
}

// https://streams.spec.whatwg.org/#transform-stream-default-sink-close-algorithm
ScriptValue TransformStream::sinkClose()
{
    auto controller = m_controller->scriptValue();
    return finish(FinishOperation::Close, m_flushAlgorithm, &controller, 1,
                  scriptUndefined());
}

// https://streams.spec.whatwg.org/#transform-stream-default-source-pull-algorithm
ScriptValue TransformStream::sourcePull()
{
    STARFISH_ASSERT(m_backpressure);
    setBackpressure(false);
    return backpressureChangePromise();
}

// https://streams.spec.whatwg.org/#transform-stream-default-source-cancel-algorithm
ScriptValue TransformStream::sourceCancel(ScriptValue reason)
{
    return finish(FinishOperation::Cancel, m_cancelAlgorithm, &reason, 1,
                  reason);
}

// The steps the abort, close and cancel algorithms share. Whichever comes
// first runs the transformer callback; the others wait for its outcome.
ScriptValue TransformStream::finish(FinishOperation operation,
                                    Optional<ScriptValue> callback,
                                    ScriptValue* argv, size_t argc,
                                    ScriptValue reason)
{
    if (m_finishPromise) {
        return m_finishPromise.value()->scriptValue();
    }
    auto* promise = new Promise(scriptBindingInstance());
    m_finishPromise = promise;
    m_finishOperation = operation;
    m_finishReason = reason;
    auto result = m_nativeTransformer && operation == FinishOperation::Close
                      ? invokeNativeTransformer({})
                      : invokeTransformer(callback, argv, argc);
    controllerClearAlgorithms();
    thenScriptPromise(scriptBindingInstance(), result,
                      createScriptCallback("", finishReaction<false>, 1),
                      createScriptCallback("", finishReaction<true>, 1));
    return promise->scriptValue();
}

template <bool rejected>
ScriptValue TransformStream::finishReaction(ScriptExecutionState state,
                                            ScriptValue, size_t argc,
                                            ScriptValue* argv, bool)
{
    static_cast<TransformStream*>(scriptCalleeWrappable(state))
        ->finishSettled(rejected, argc ? argv[0] : scriptUndefined());
    return scriptUndefined();
}

void TransformStream::finishSettled(bool rejected, ScriptValue value)
{
    auto* promise = m_finishPromise.value();
    auto reason = m_finishReason;
    m_finishReason = scriptUndefined();
    bool cancelling = m_finishOperation == FinishOperation::Cancel;
    // An error raised on the other side meanwhile wins over success.
    if (!rejected) {
        if (cancelling && m_writable->state() == WritableStream::Errored) {
            promise->reject(m_writable->storedError());
            return;
        }
        if (!cancelling && m_readable->state() == ReadableStream::Errored) {
            promise->reject(m_readable->storedError());
            return;
        }
    }
    switch (m_finishOperation) {
    case FinishOperation::Abort:
        m_readable->error(rejected ? value : reason);
        break;
    case FinishOperation::Close:
        if (rejected) {
            m_readable->error(value);
        } else {
            m_readable->close();
        }
        break;
    case FinishOperation::Cancel:
        m_writable->controllerErrorIfNeeded(rejected ? value : reason);
        unblockWrite();
        break;
    }
    if (rejected) {
        promise->reject(value);
    } else {
        promise->fulfill(scriptUndefined());
    }
}

// https://streams.spec.whatwg.org/#transform-stream-error
void TransformStream::streamError(ScriptValue error)
{
    m_readable->error(error);
    errorWritableAndUnblockWrite(error);
}

// https://streams.spec.whatwg.org/#transform-stream-error-writable-and-unblock-write
void TransformStream::errorWritableAndUnblockWrite(ScriptValue error)
{
    controllerClearAlgorithms();
    m_writable->controllerErrorIfNeeded(error);
    unblockWrite();
}

// https://streams.spec.whatwg.org/#transform-stream-set-backpressure
void TransformStream::setBackpressure(bool backpressure)
{
    STARFISH_ASSERT(m_backpressure != backpressure);
    m_backpressure = backpressure;
    if (m_backpressureChangePromise) {
        auto* promise = m_backpressureChangePromise.value();
        m_backpressureChangePromise = NullOption;
        promise->fulfill(scriptUndefined());
    }
}

ScriptValue TransformStream::backpressureChangePromise()
{
    if (!m_backpressureChangePromise) {
        m_backpressureChangePromise = new Promise(scriptBindingInstance());
    }
    return m_backpressureChangePromise.value()->scriptValue();
}

// https://streams.spec.whatwg.org/#transform-stream-unblock-write
void TransformStream::unblockWrite()
{
    if (m_backpressure) {
        setBackpressure(false);
    }
}

// https://streams.spec.whatwg.org/#transform-stream-default-controller-clear-algorithms
void TransformStream::controllerClearAlgorithms()
{
    m_transformer = NullOption;
    m_nativeTransformer = NullOption;
    m_transformAlgorithm = NullOption;
    m_flushAlgorithm = NullOption;
    m_cancelAlgorithm = NullOption;
}

// https://streams.spec.whatwg.org/#transform-stream-default-controller-enqueue
Optional<ScriptValue> TransformStream::controllerEnqueue(ScriptValue chunk)
{
    if (!m_readable->controllerCanCloseOrEnqueue()) {
        return createScriptValue(
            scriptTypeError(scriptBindingInstance(),
                            String::fromUTF8("Stream is not readable")));
    }
    if (auto exception = m_readable->controllerEnqueue(chunk)) {
        errorWritableAndUnblockWrite(exception.value());
        return m_readable->storedError();
    }
    if (m_readable->controllerHasBackpressure() != m_backpressure) {
        setBackpressure(true);
    }
    return {};
}

// https://streams.spec.whatwg.org/#transform-stream-default-controller-terminate
void TransformStream::controllerTerminate()
{
    m_readable->close();
    errorWritableAndUnblockWrite(createScriptValue(
        scriptTypeError(scriptBindingInstance(),
                        String::fromUTF8("The stream has been terminated"))));
}

// https://streams.spec.whatwg.org/#transform-stream-default-controller-perform-transform
ScriptValue TransformStream::controllerPerformTransform(ScriptValue chunk)
{
    ScriptValue result;
    if (m_transformAlgorithm) {
        ScriptValue argv[] = { chunk, m_controller->scriptValue() };
        result = invokeTransformer(m_transformAlgorithm, argv, 2);
    } else if (m_nativeTransformer) {
        result = invokeNativeTransformer(chunk);
    } else {
        // The identity transform of a transformer without transform().
        auto* promise = new Promise(scriptBindingInstance());
        if (auto exception = controllerEnqueue(chunk)) {
            promise->reject(exception.value());
        } else {
            promise->fulfill(scriptUndefined());
        }
        result = promise->scriptValue();
    }
    if (!m_transformRejected) {
        m_transformRejected = createScriptCallback("", transformRejected, 1);
    }
    return thenScriptPromise(scriptBindingInstance(), result, scriptUndefined(),
                             m_transformRejected.value());
}

ScriptValue TransformStream::transformRejected(ScriptExecutionState state,
                                               ScriptValue, size_t argc,
                                               ScriptValue* argv, bool)
{
    auto* stream = static_cast<TransformStream*>(scriptCalleeWrappable(state));
    auto reason = argc ? argv[0] : scriptUndefined();
    stream->streamError(reason);
    throwScriptException(stream->scriptBindingInstance(), reason);
    return scriptUndefined();
}

// Invokes a callback whose Web IDL return type is a promise: a missing
// callback counts as one that returned undefined, an exception as a rejection.
ScriptValue TransformStream::invokeTransformer(Optional<ScriptValue> callback,
                                               ScriptValue* argv, size_t argc)
{
    if (!callback) {
        return toScriptPromise(scriptBindingInstance(), scriptUndefined());
    }
    return callScriptPromiseFunction(scriptBindingInstance(), callback.value(),
                                     argv, argc,
                                     createScriptValue(m_transformer.value()));
}

// Runs the native transform algorithm, or the flush algorithm without a chunk.
// An exception becomes a rejection.
ScriptValue TransformStream::invokeNativeTransformer(
    Optional<ScriptValue> chunk)
{
    struct Invocation {
        GenericTransformStream* transformer;
        Optional<ScriptValue> chunk;
    } invocation{ m_nativeTransformer.value(), chunk };
    Optional<ScriptValue> exception;
    evaluateScript(
        scriptBindingInstance(),
        [](ScriptExecutionState state, void* data) -> ScriptValue {
            auto* invocation = static_cast<Invocation*>(data);
            if (invocation->chunk) {
                invocation->transformer->transform(state,
                                                   invocation->chunk.value());
            } else {
                invocation->transformer->flush(state);
            }
            return scriptUndefined();
        },
        &invocation, exception);
    auto* promise = new Promise(scriptBindingInstance());
    if (exception) {
        promise->reject(exception.value());
    } else {
        promise->fulfill(scriptUndefined());
    }
    return promise->scriptValue();
}

} // namespace Starfish
