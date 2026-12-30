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

#ifndef __StarfishTransformStream__
#define __StarfishTransformStream__

#include "binding/ScriptWrappable.h"

namespace Starfish {

class ExecutionContext;
class GenericTransformStream;
class ReadableStream;
class TransformStreamDefaultController;
class WritableStream;

// https://streams.spec.whatwg.org/#ts-class
// The stream also holds the state the standard gives to its controller, as
// WritableStream does; the controller object only exposes it to script. Member
// functions carry the names of the abstract operations they implement.
class TransformStream : public ScriptWrappable {
public:
    TransformStream(ExecutionContext* executionContext,
                    Optional<ScriptObject> transformer,
                    ScriptValue writableStrategy, ScriptValue readableStrategy);
    // https://streams.spec.whatwg.org/#transformstream-set-up
    // A stream that runs the algorithms of |transformer| instead of script.
    TransformStream(ExecutionContext* executionContext,
                    GenericTransformStream* transformer);

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(TransformStream)

    ReadableStream* readable()
    {
        return m_readable;
    }
    WritableStream* writable()
    {
        return m_writable;
    }

    // https://streams.spec.whatwg.org/#transform-stream-default-sink-algorithms
    // The algorithms the two sides run instead of script callbacks. Each
    // returns a promise object.
    ScriptValue sinkWrite(ScriptValue chunk);
    ScriptValue sinkAbort(ScriptValue reason);
    ScriptValue sinkClose();
    // https://streams.spec.whatwg.org/#transform-stream-default-source-algorithms
    ScriptValue sourcePull();
    ScriptValue sourceCancel(ScriptValue reason);

    // https://streams.spec.whatwg.org/#transform-stream-default-controller-abstract-ops
    // Returns the exception to throw, if any.
    Optional<ScriptValue> controllerEnqueue(ScriptValue chunk);
    void controllerTerminate();
    void streamError(ScriptValue error);

private:
    enum class FinishOperation : uint8_t { Abort, Close, Cancel };

    explicit TransformStream(ExecutionContext* executionContext);

    void errorWritableAndUnblockWrite(ScriptValue error);
    void setBackpressure(bool backpressure);
    void unblockWrite();
    void controllerClearAlgorithms();
    ScriptValue controllerPerformTransform(ScriptValue chunk);

    ScriptValue backpressureChangePromise();
    ScriptValue invokeTransformer(Optional<ScriptValue> callback,
                                  ScriptValue* argv, size_t argc);
    ScriptValue invokeNativeTransformer(Optional<ScriptValue> chunk);
    ScriptValue finish(FinishOperation operation,
                       Optional<ScriptValue> callback, ScriptValue* argv,
                       size_t argc, ScriptValue reason);
    void finishSettled(bool rejected, ScriptValue value);

    static ScriptValue backpressureRelieved(ScriptExecutionState state,
                                            ScriptValue, size_t argc,
                                            ScriptValue* argv, bool);
    static ScriptValue transformRejected(ScriptExecutionState state,
                                         ScriptValue, size_t argc,
                                         ScriptValue* argv, bool);
    template <bool rejected>
    static ScriptValue finishReaction(ScriptExecutionState state, ScriptValue,
                                      size_t argc, ScriptValue* argv, bool);

    ExecutionContext* m_executionContext;
    ReadableStream* m_readable;
    WritableStream* m_writable;
    TransformStreamDefaultController* m_controller;

    // The transformer and its algorithms; cleared once no longer callable.
    Optional<ScriptObject> m_transformer;
    Optional<GenericTransformStream*> m_nativeTransformer;
    Optional<ScriptValue> m_transformAlgorithm;
    Optional<ScriptValue> m_flushAlgorithm;
    Optional<ScriptValue> m_cancelAlgorithm;

    // Created only when a write or a pull waits for the next change.
    Optional<Promise*> m_backpressureChangePromise;
    Optional<Promise*> m_finishPromise;
    ScriptValue m_finishReason;
    // The sink runs one write at a time, so one slot holds the chunk that
    // waits for backpressure and one function per outcome serves every write.
    ScriptValue m_blockedChunk;
    Optional<ScriptValue> m_backpressureRelieved;
    Optional<ScriptValue> m_transformRejected;

    FinishOperation m_finishOperation;
    bool m_backpressure;
};
} // namespace Starfish

#endif
