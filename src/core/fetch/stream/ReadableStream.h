/*
 * Copyright (c) 2018-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishReadableStream__
#define __StarfishReadableStream__

#include "binding/ScriptWrappable.h"

#include "core/serialize/Serializer.h"

namespace Starfish {

class ReadableStreamDefaultController;
class Body;
class MessagePort;
struct QueuingStrategy;
class ReadRequest;
class TransformStream;
class ReadableStreamDefaultReader;
class ReadableStreamBuffer;
enum class BodyType;

struct PendingBodyPromise : public gc {
    Promise* promise;
    ExecutionContext* executionContext;
    BodyType type;
    PendingBodyPromise(Promise* p, ExecutionContext* ctx, BodyType t)
        : promise(p)
        , executionContext(ctx)
        , type(t)
    {
    }
};

class ReadableStream : public ScriptWrappable, public Transferable {
public:
    bool isTransferable() const override;
    Transferable* toTransferable() const override;
    TransferedData* transfer() override;
    void transferReceive(TransferedData*) override;
    enum State : uint8_t { Readable, Closed, Errored };

    ReadableStream(ExecutionContext* executionContext);
    ReadableStream(ExecutionContext* executionContext,
                   Optional<ScriptObject> underlyingSource,
                   ScriptValue options);
    // The readable side of |transform|, which supplies the source algorithms.
    ReadableStream(ExecutionContext* executionContext,
                   TransformStream* transform, const QueuingStrategy& strategy,
                   ScriptValue startPromise);

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(ReadableStream)

    ExecutionContext* executionContext()
    {
        return m_executionContext;
    }

    ReadableStreamDefaultReader* getReader(
        ScriptValue options = scriptUndefined());
    // The stream must be locked.
    ReadableStreamDefaultReader* reader()
    {
        return m_reader.value();
    }
    void setReader(Optional<ReadableStreamDefaultReader*> reader)
    {
        m_reader = reader;
    }

    ReadableStreamDefaultController* controller()
    {
        return m_controller;
    }

    ReadableStreamBuffer* streamBuffer()
    {
        return m_streamBuffer;
    }

    // The body whose bytes the first read takes, so that a stream nobody reads
    // holds no copy of them.
    DEFINE_GETTER_SETTER(Optional<Body*>, unreadBody, UnreadBody);

    bool hasScriptSource() const
    {
        return m_source.hasValue();
    }
    Optional<double> desiredSize() const;
    bool locked() const
    {
        return m_reader.hasValue();
    }
    // Acquires a reader on behalf of the engine.
    void lock();
    void releaseLock();
    bool isDisturbedOrLocked();
    Promise* cancel(ScriptValue reason = scriptUndefined());
    // https://streams.spec.whatwg.org/#readable-stream-cancel
    Promise* streamCancel(ScriptValue reason);
    ReadableStream* pipeThrough(ScriptValue transform,
                                ScriptValue options = scriptUndefined());
    Promise* pipeTo(ScriptValue destination,
                    ScriptValue options = scriptUndefined());
    void close();
    void appendBodyChunk(ScriptValue chunk);
    bool bodyComplete() const;
    void error(ScriptValue reason);
    ScriptValue storedError() const;
    void requestChunk(ReadRequest* request);
    // Returns the promise of the source's cancel algorithm, or undefined when
    // there is nothing to wait for.
    ScriptValue cancelSource(ScriptValue reason);
    bool enqueueScriptChunk(ScriptValue chunk);

    // https://streams.spec.whatwg.org/#rs-default-controller-abstract-ops
    // Enqueues into a stream that has a source; returns the exception to
    // throw, if any.
    Optional<ScriptValue> controllerEnqueue(ScriptValue chunk);
    bool controllerCanCloseOrEnqueue() const;
    bool controllerHasBackpressure() const;

    void deliverTransferMessage(MessagePort* port, bool sender, unsigned type,
                                ScriptValue value);
    void resolveData(Promise* promise, ExecutionContext* executionContext,
                     BodyType type);
    void addPendingBodyPromise(Promise* promise, ExecutionContext* context,
                               BodyType type);

    DEFINE_GETTER_SETTER(State, state, State);
    DEFINE_GETTER_SETTER(bool, disturbed, Disturbed);

protected:
private:
    ExecutionContext* m_executionContext;
    ReadableStreamDefaultController* m_controller;
    Optional<ReadableStreamDefaultReader*> m_reader;
    ReadableStreamBuffer* m_streamBuffer;
    GCVector<PendingBodyPromise*> m_pendingBodyPromises;
    struct SourceState;
    class TransferSender;
    void pullIfNeeded();
    bool controllerShouldCallPull() const;
    void observeSourceResult(ScriptValue result);
    void observeSourcePromise(ScriptValue promise);
    ScriptValue createSourceFulfilledCallback();
    ScriptValue createSourceRejectedCallback();
    void sourceFulfilled();
    Optional<SourceState*> m_source;
    Optional<Body*> m_unreadBody;
    Optional<ScriptValue> m_error;
    Optional<TransferSender*> m_transferSender;
    State m_state;
    bool m_disturbed;

    static inline void fillGCDescriptor(GC_word* desc)
    {
        GC_set_bit(desc,
                   GC_WORD_OFFSET(ReadableStream, m_object)); // ScriptWrappable
        GC_set_bit(desc, GC_WORD_OFFSET(ReadableStream, m_executionContext));
        GC_set_bit(desc, GC_WORD_OFFSET(ReadableStream, m_controller));
        GC_set_bit(desc, GC_WORD_OFFSET(ReadableStream, m_reader));
        GC_set_bit(desc, GC_WORD_OFFSET(ReadableStream, m_source));
        GC_set_bit(desc, GC_WORD_OFFSET(ReadableStream, m_unreadBody));
        GC_set_bit(desc, GC_WORD_OFFSET(ReadableStream, m_error));
        GC_set_bit(desc, GC_WORD_OFFSET(ReadableStream, m_transferSender));
        GC_set_bit(desc, GC_WORD_OFFSET(ReadableStream, m_streamBuffer));
        GC_set_bit(desc, GC_WORD_OFFSET(ReadableStream, m_pendingBodyPromises));
    }
};
} // namespace Starfish

#endif
