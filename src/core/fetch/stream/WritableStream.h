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

#ifndef __StarfishWritableStream__
#define __StarfishWritableStream__

#include "binding/ScriptWrappable.h"

namespace Starfish {

class ExecutionContext;
struct QueuingStrategy;
class TransformStream;
class WritableStreamDefaultController;
class WritableStreamDefaultWriter;

// https://streams.spec.whatwg.org/#ws-class
// The stream also holds the state the standard gives to its controller (the
// sink algorithms and the queue), as ReadableStream does for its source; the
// controller object only exposes it to script. Member functions carry the
// names of the abstract operations they implement.
class WritableStream : public ScriptWrappable {
public:
    enum State : uint8_t { Writable, Erroring, Closed, Errored };
    enum class SinkOperation : uint8_t { Start, Write, Close, Abort };

    WritableStream(ExecutionContext* executionContext,
                   Optional<ScriptObject> underlyingSink, ScriptValue strategy);
    // The writable side of |transform|, which supplies the sink algorithms.
    WritableStream(ExecutionContext* executionContext,
                   TransformStream* transform, const QueuingStrategy& strategy,
                   ScriptValue startPromise);

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(WritableStream)

    ExecutionContext* executionContext()
    {
        return m_executionContext;
    }

    bool locked() const
    {
        return m_writer.hasValue();
    }
    Promise* abort(ScriptValue reason = scriptUndefined());
    Promise* close();
    WritableStreamDefaultWriter* getWriter();

    State state() const
    {
        return m_state;
    }
    ScriptValue storedError() const
    {
        return m_storedError;
    }
    bool backpressure() const
    {
        return m_backpressure;
    }
    void setWriter(Optional<WritableStreamDefaultWriter*> writer)
    {
        m_writer = writer;
    }

    // https://streams.spec.whatwg.org/#ws-abstract-ops
    Promise* streamAbort(ScriptValue reason);
    Promise* streamClose();
    bool closeQueuedOrInFlight() const;
    void startErroring(ScriptValue reason);

    // https://streams.spec.whatwg.org/#ws-default-controller-abstract-ops
    void controllerError(ScriptValue error);
    void controllerErrorIfNeeded(ScriptValue error);
    double controllerGetChunkSize(ScriptValue chunk);
    double controllerGetDesiredSize() const;
    // WritableStreamAddWriteRequest followed by
    // WritableStreamDefaultControllerWrite.
    Promise* writeChunk(ScriptValue chunk, double chunkSize);

    Promise* rejectedWithTypeError(const char* message);

private:
    explicit WritableStream(ExecutionContext* executionContext);
    void setStrategy(const QueuingStrategy& strategy);

    void dealWithRejection(ScriptValue error);
    void finishErroring();
    void finishInFlightClose();
    void finishInFlightCloseWithError(ScriptValue error);
    void finishInFlightWrite();
    void finishInFlightWriteWithError(ScriptValue error);
    bool hasOperationMarkedInFlight() const;
    void rejectCloseAndClosedPromiseIfNeeded();
    void updateBackpressure(bool backpressure);

    void controllerAdvanceQueueIfNeeded();
    void controllerClearAlgorithms();
    void controllerClose();
    bool controllerGetBackpressure() const;
    void controllerProcessClose();
    void controllerProcessWrite(ScriptValue chunk);

    bool queueIsEmpty() const;
    void dequeueValue();
    void resetQueue();

    Promise* resolvedPromise();
    void scheduleSinkSettlement(SinkOperation operation, bool rejected,
                                ScriptValue value);
    ScriptValue invokeSink(Optional<ScriptValue> callback, ScriptValue* argv,
                           size_t argc, Optional<ScriptValue>& exception);
    void observeSinkResult(SinkOperation operation, ScriptValue result,
                           Optional<ScriptValue> exception);
    void observeSinkPromise(SinkOperation operation, ScriptValue promise);
    void createSinkReactions();
    void sinkSettled(SinkOperation operation, bool rejected, ScriptValue value);
    template <bool rejected>
    static ScriptValue sinkReaction(ScriptExecutionState state, ScriptValue,
                                    size_t argc, ScriptValue* argv, bool);
    struct SinkSettlement;

    ExecutionContext* m_executionContext;
    WritableStreamDefaultController* m_controller;
    Optional<WritableStreamDefaultWriter*> m_writer;

    // The underlying sink and its algorithms; cleared once no longer callable.
    // A stream has either a script sink or a transform.
    Optional<ScriptObject> m_sink;
    Optional<TransformStream*> m_transform;
    Optional<ScriptValue> m_writeAlgorithm;
    Optional<ScriptValue> m_closeAlgorithm;
    Optional<ScriptValue> m_abortAlgorithm;
    Optional<ScriptValue> m_sizeAlgorithm;

    // Queued chunks from m_first on, each with the promise of the write that
    // queued it; the entry of the write in flight keeps its chunk but not its
    // promise. A close request is always the last entry, so it is a flag
    // rather than a sentinel value. m_sizes is filled only when the stream was
    // given a size algorithm; otherwise every chunk counts as 1.
    GCVector<ScriptValue> m_queue;
    GCVector<Promise*> m_writeRequests;
    GCAtomicVector<double> m_sizes;
    size_t m_first;
    double m_highWaterMark;
    double m_queueTotalSize;

    Optional<Promise*> m_inFlightWriteRequest;
    Optional<Promise*> m_inFlightCloseRequest;
    Optional<Promise*> m_closeRequest;
    Optional<Promise*> m_pendingAbortPromise;
    Optional<Promise*> m_abortingPromise;
    ScriptValue m_pendingAbortReason;
    ScriptValue m_storedError;
    Optional<ScriptValue> m_sinkFulfilled;
    Optional<ScriptValue> m_sinkRejected;

    SinkOperation m_observedOperation;
    State m_state;
    bool m_backpressure;
    bool m_started;
    bool m_closeQueued;
    bool m_hasChunkSizes;
    bool m_pendingAbortWasAlreadyErroring;
    // True while a promise returned by the sink is being observed.
    bool m_observingSink;
};
} // namespace Starfish

#endif
