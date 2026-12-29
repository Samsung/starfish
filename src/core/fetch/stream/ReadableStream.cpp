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

#include "StarfishConfig.h"
#include "core/dom/MessagePort.h"
#include "core/dom/MessageEvent.h"
#include "binding/ScriptBindingInstance.h"
#include "core/fetch/Body.h"
#include "core/fetch/stream/QueuingStrategy.h"
#include "core/fetch/stream/ReadableStream.h"
#include "core/dom/DOMException.h"
#include "core/dom/ExecutionContext.h"
#include "core/fetch/stream/ReadableStreamDefaultController.h"
#include "core/fetch/stream/ReadableStreamDefaultReader.h"
#include "core/fetch/stream/ReadableStreamBuffer.h"
#include "core/fetch/stream/TransformStream.h"

namespace Starfish {
namespace {
    enum StreamMessage : unsigned {
        Pull,
        Chunk,
        Close,
        Error,
        Cancel,
        CloneError
    };

    Optional<ScriptValue> sendStreamMessage(MessagePort* port,
                                            StreamMessage type,
                                            ScriptValue value)
    {
        struct Message {
            MessagePort* port;
            StreamMessage type;
            ScriptValue value;
        } message{ port, type, value };
        Optional<ScriptValue> exception;
        evaluateScript(
            port->scriptBindingInstance(),
            [](ScriptExecutionState state, void* data) -> ScriptValue {
                auto* message = static_cast<Message*>(data);
                ScriptValue fields[] = {
                    createScriptValue(static_cast<unsigned>(message->type)),
                    message->value,
                };
                try {
                    message->port->postMessage(
                        createScriptArray(state, fields, 2));
                } catch (DOMException* error) {
                    throwScriptException(message->port->scriptBindingInstance(),
                                         error->scriptValue());
                }
                return scriptUndefined();
            },
            &message, exception);
        return exception;
    }

    struct StreamEndpoint : public gc {
        ReadableStream* stream;
        MessagePort* port;
        bool sender;
        StreamEndpoint(ReadableStream* stream, MessagePort* port, bool sender)
            : stream(stream)
            , port(port)
            , sender(sender)
        {
        }
    };

    void startStreamPort(ReadableStream* stream, MessagePort* port, bool sender)
    {
        auto handler = createScriptFunction(
            port->scriptBindingInstance(), "",
            [](ScriptExecutionState state, ScriptValue, size_t,
               ScriptValue* argv, bool) -> ScriptValue {
                auto* endpoint =
                    static_cast<StreamEndpoint*>(scriptCalleeExtraData(state));
                auto* event =
                    static_cast<MessageEvent*>(toScriptWrappable(argv[0]));
                auto record = scriptValueAsObject(event->data());
                auto type = scriptValueAsNumber(
                    getScriptObjectOwnProperty(state, record, 0));
                auto value = getScriptObjectOwnProperty(state, record, 1);
                endpoint->stream->deliverTransferMessage(
                    endpoint->port, endpoint->sender, type, value);
                return scriptUndefined();
            },
            1, true, false);
        setScriptFunctionExtraData(handler,
                                   new StreamEndpoint(stream, port, sender));
        port->addEventListener(String::fromUTF8("message"),
                               EventListener::toEventListener(handler));
        port->start();
    }

    class TransferredStream final : public TransferedPlatformObjectData {
    public:
        explicit TransferredStream(MessagePort* port)
            : portData(static_cast<TransferedMessagePort*>(port->transfer()))
        {
            port->setDetached();
        }
        ScriptWrappable* createTransferReceivingInstance(
            ExecutionContext* context) const override
        {
            return new ReadableStream(context);
        }
#ifdef STARFISH_ENABLE_WORKER
        void prepareForWorkerTransfer(WorkerProxy* sender) override
        {
            portData->prepareForWorkerTransfer(sender);
        }
        void sendQueuedWorkerMessages() override
        {
            portData->sendQueuedWorkerMessages();
        }
#endif
        TransferedMessagePort* portData;
    };
} // namespace

struct ReadableStream::SourceState : public gc {
    // A stream has either a script source or a transform.
    Optional<ScriptObject> source;
    Optional<TransformStream*> transform;
    Optional<ScriptValue> pull;
    Optional<ScriptValue> cancel;
    Optional<ScriptValue> size;
    Optional<MessagePort*> port;
    GCVector<ScriptValue> chunks;
    GCAtomicVector<double> sizes;
    size_t first = 0;
    double highWaterMark = 1;
    double queueTotalSize = 0;
    bool started = false;
    bool pulling = false;
    bool pullAgain = false;
    bool closeRequested = false;

    void clearAlgorithms()
    {
        source = nullptr;
        transform = nullptr;
        pull = nullptr;
        cancel = nullptr;
        size = nullptr;
    }

    void resetQueue()
    {
        chunks.clear();
        sizes.clear();
        first = 0;
        queueTotalSize = 0;
    }
};

// The pipe to the cross-realm writable accepts one write before its peer
// asks for data. Keep that chunk in the sender's realm until demand arrives.
// https://streams.spec.whatwg.org/#rs-transfer
class ReadableStream::TransferSender final : public ReadRequest {
public:
    TransferSender(ReadableStream* stream, MessagePort* port)
        : m_stream(stream)
        , m_port(port)
    {
    }

    void readNext()
    {
        if (!m_finished) {
            m_stream->reader()->readDefaultReadRequest(this);
        }
    }

    void pull()
    {
        m_demand = true;
        flush();
    }

    void chunkSteps(ScriptBindingInstance*, ScriptValue value) override
    {
        m_chunk = value;
        flush();
    }

    void closeSteps(ScriptBindingInstance*, ScriptValue) override
    {
        if (!m_finished) {
            sendStreamMessage(m_port, Close, scriptUndefined());
            finish();
        }
    }

    void errorSteps(ScriptBindingInstance*, ScriptValue reason) override
    {
        if (!m_finished) {
            if (sendStreamMessage(m_port, Error, reason)) {
                sendStreamMessage(m_port, CloneError, scriptUndefined());
            }
            finish();
        }
    }

    void cancel(ScriptValue reason)
    {
        finish();
        cancelSource(reason);
    }

private:
    // The pipe reports the outcome to nobody, so its promise is marked
    // handled: https://streams.spec.whatwg.org/#rs-transfer
    void cancelSource(ScriptValue reason)
    {
        auto result = m_stream->cancelSource(reason);
        if (isUndefinedScriptValue(result)) {
            return;
        }
        auto* instance = m_stream->scriptBindingInstance();
        auto ignore = createScriptFunction(
            instance, "",
            [](ScriptExecutionState, ScriptValue, size_t, ScriptValue*,
               bool) -> ScriptValue { return scriptUndefined(); },
            1, true, false);
        thenScriptPromise(instance, result, scriptUndefined(), ignore);
    }

    void flush()
    {
        if (m_finished || !m_demand || !m_chunk) {
            return;
        }
        auto value = m_chunk.value();
        m_chunk = NullOption;
        m_demand = false;
        // A chunk getter can synchronously close the source. Its close must
        // follow this message even when serialization invokes user code.
        auto error = sendStreamMessage(m_port, Chunk, value);
        if (error) {
            errorSteps(m_stream->scriptBindingInstance(), error.value());
            cancelSource(error.value());
        } else {
            readNext();
        }
    }

    void finish()
    {
        m_finished = true;
        m_chunk = NullOption;
        m_stream->m_transferSender = NullOption;
        m_port->close();
        // Pipe shutdown releases the reader asynchronously, including when
        // the original stream was already closed at the time of transfer.
        enqueueMicrotask(
            m_stream->scriptBindingInstance(),
            [](void* data) {
                static_cast<ReadableStream*>(data)->releaseLock();
            },
            m_stream);
    }

    ReadableStream* m_stream;
    MessagePort* m_port;
    Optional<ScriptValue> m_chunk;
    bool m_demand = false;
    bool m_finished = false;
};

TransferedData* ReadableStream::transfer()
{
    if (locked()) {
        throw new DOMException(executionContext(),
                               DOMException::DATA_CLONE_ERR);
    }
    auto* local = new MessagePort(executionContext());
    auto* remote = new MessagePort(executionContext());
    MessagePort::entangle(local, remote);
    lock();
    auto* sender = new TransferSender(this, local);
    m_transferSender = sender;
    startStreamPort(this, local, true);
    auto* record = new TransferredStream(remote);
    // The pipe can already accept its first write. Registering a read now
    // lets a starting source satisfy both the pipe and its initial pull.
    sender->readNext();
    return record;
}

void ReadableStream::transferReceive(TransferedData* record)
{
    auto* port = new MessagePort(executionContext());
    port->transferReceive(static_cast<TransferredStream*>(record)->portData);
    m_source = new SourceState();
    m_source.value()->port = port;
    m_source.value()->highWaterMark = 0;
    m_source.value()->started = true;
    startStreamPort(this, port, false);
}

void ReadableStream::deliverTransferMessage(MessagePort* port, bool sender,
                                            unsigned type, ScriptValue value)
{
    if (sender) {
        if (!m_transferSender) {
            return;
        }
        if (type == Pull) {
            m_transferSender.value()->pull();
        } else if (type == Cancel) {
            m_transferSender.value()->cancel(value);
        }
    } else if (type == Chunk) {
        if (m_state == Readable) {
            m_source.value()->pulling = false;
            m_source.value()->pullAgain = false;
            controller()->enqueue(value);
        }
    } else if (type == Close || type == Error || type == CloneError) {
        if (type == Close) {
            close();
        } else if (type == CloneError) {
            error((new DOMException(executionContext(),
                                    DOMException::DATA_CLONE_ERR))
                      ->scriptValue());
        } else {
            error(value);
        }
        port->close();
        m_source.value()->port = NullOption;
    }
}

ScriptValue ReadableStream::storedError() const
{
    return m_error ? m_error.value() : scriptUndefined();
}

void ReadableStream::error(ScriptValue reason)
{
    if (m_state != Readable) {
        return;
    }
    m_state = Errored;
    m_error = reason;
    if (m_source) {
        m_source.value()->resetQueue();
        m_source.value()->clearAlgorithms();
    }
    if (m_transferSender) {
        m_transferSender.value()->errorSteps(scriptBindingInstance(), reason);
    }
    // ReadableStreamError marks the reader's closed promise handled, even
    // if script observes the error exclusively through a pending read.
    if (m_reader) {
        auto* reader = m_reader.value();
        reader->rejectClosedPromise(reason);
        reader->errorReadRequests(reason);
    }
    for (auto* item : m_pendingBodyPromises) {
        item->promise->reject(reason);
    }
    m_pendingBodyPromises.clear();
}

Optional<double> ReadableStream::desiredSize() const
{
    if (m_state == Errored) {
        return {};
    }
    if (m_state == Closed) {
        return 0.0;
    }
    return m_source ? m_source->highWaterMark - m_source->queueTotalSize : 1.0;
}

bool ReadableStream::enqueueScriptChunk(ScriptValue chunk)
{
    if (!m_source) {
        return false;
    }
    if (auto exception = controllerEnqueue(chunk)) {
        throwScriptException(scriptBindingInstance(), exception.value());
    }
    return true;
}

// https://streams.spec.whatwg.org/#readable-stream-default-controller-can-close-or-enqueue
bool ReadableStream::controllerCanCloseOrEnqueue() const
{
    return m_state == Readable &&
           !(m_source && m_source.value()->closeRequested);
}

// https://streams.spec.whatwg.org/#rs-default-controller-has-backpressure
bool ReadableStream::controllerHasBackpressure() const
{
    return !controllerShouldCallPull();
}

// https://streams.spec.whatwg.org/#readable-stream-default-controller-should-call-pull
bool ReadableStream::controllerShouldCallPull() const
{
    auto* source = m_source.value();
    return source->started && controllerCanCloseOrEnqueue() &&
           ((m_reader && m_reader.value()->hasReadRequests()) ||
            source->highWaterMark > source->queueTotalSize);
}

// https://streams.spec.whatwg.org/#readable-stream-default-controller-enqueue
Optional<ScriptValue> ReadableStream::controllerEnqueue(ScriptValue chunk)
{
    auto* source = m_source.value();
    if (!controllerCanCloseOrEnqueue()) {
        return createScriptValue(
            scriptTypeError(scriptBindingInstance(),
                            String::fromUTF8("Stream is not readable")));
    }
    if (m_reader && m_reader.value()->hasReadRequests()) {
        m_reader.value()->fulfillReadRequest(chunk, false);
    } else {
        double size = 1;
        if (source->size) {
            struct SizeCall {
                ScriptValue callback;
                ScriptValue chunk;
            } call{ source->size.value(), chunk };
            Optional<ScriptValue> exception;
            auto result = evaluateScript(
                scriptBindingInstance(),
                [](ScriptExecutionState state, void* data) -> ScriptValue {
                    auto* call = static_cast<SizeCall*>(data);
                    auto result =
                        callScriptFunction(state, call->callback, &call->chunk,
                                           1, scriptUndefined());
                    return createScriptValue(
                        scriptValueToNumber(state, result));
                },
                &call, exception);
            if (exception) {
                error(exception.value());
                return exception;
            }
            size = scriptValueAsDouble(result);
            if (!(size >= 0) || !std::isfinite(size)) {
                auto reason = createScriptValue(
                    scriptRangeError(scriptBindingInstance(),
                                     String::fromUTF8("Invalid chunk size")));
                error(reason);
                return reason;
            }
            source->sizes.push_back(size);
        }
        source->chunks.push_back(chunk);
        source->queueTotalSize += size;
    }
    pullIfNeeded();
    return {};
}

void ReadableStream::requestChunk(ReadRequest* request)
{
    auto* source = m_source.value();
    if (source->first == source->chunks.size()) {
        reader()->addDefaultReadRequest(request);
        pullIfNeeded();
        return;
    }
    size_t first = source->first++;
    auto* chunk = source->chunks[first];
    source->chunks[first] = nullptr;
    double size = source->size ? source->sizes[first] : 1;
    source->queueTotalSize = std::max(0.0, source->queueTotalSize - size);
    if (source->first == source->chunks.size()) {
        source->chunks.clear();
        source->sizes.clear();
        source->first = 0;
    } else if (source->first >= 32 &&
               source->first >= source->chunks.size() - source->first) {
        source->chunks.erase(source->chunks.begin(),
                             source->chunks.begin() + source->first);
        if (source->size) {
            source->sizes.erase(source->sizes.begin(),
                                source->sizes.begin() + source->first);
        }
        source->first = 0;
    }
    if (source->closeRequested && source->chunks.empty()) {
        close();
    } else {
        pullIfNeeded();
    }
    request->chunkSteps(scriptBindingInstance(), chunk);
}

void ReadableStream::pullIfNeeded()
{
    auto* source = m_source.value();
    if (!controllerShouldCallPull()) {
        return;
    }
    if (source->pulling) {
        source->pullAgain = true;
        return;
    }
    if (source->port) {
        source->pulling = true;
        sendStreamMessage(source->port.value(), Pull, scriptUndefined());
        return;
    }
    if (source->transform) {
        source->pulling = true;
        observeSourcePromise(source->transform.value()->sourcePull());
        return;
    }
    if (!source->pull) {
        return;
    }
    source->pulling = true;
    Optional<ScriptValue> exception;
    auto result = evaluateScript(
        scriptBindingInstance(),
        [](ScriptExecutionState state, void* data) -> ScriptValue {
            auto* stream = static_cast<ReadableStream*>(data);
            auto* source = stream->m_source.value();
            auto controller = stream->m_controller->scriptValue();
            return callScriptFunction(
                state, source->pull.value(), &controller, 1,
                createScriptValue(source->source.value()));
        },
        this, exception);
    if (exception) {
        error(exception.value());
    } else {
        observeSourceResult(result);
    }
}

void ReadableStream::sourceFulfilled()
{
    auto* source = m_source.value();
    if (source->started) {
        source->pulling = false;
        if (!source->pullAgain) {
            return;
        }
        source->pullAgain = false;
    }
    source->started = true;
    pullIfNeeded();
}

void ReadableStream::observeSourceResult(ScriptValue value)
{
    // start and pull may return thenables. Even a synchronous source is
    // observed in a promise reaction, after the constructor/enqueue returns.
    if (!isObjectScriptValue(value)) {
        enqueueMicrotask(
            scriptBindingInstance(),
            [](void* data) {
                static_cast<ReadableStream*>(data)->sourceFulfilled();
            },
            this);
        return;
    }
    Optional<ScriptValue> exception;
    observeScriptPromiseResolution(scriptBindingInstance(), value,
                                   createSourceFulfilledCallback(),
                                   createSourceRejectedCallback(), exception);
    if (exception) {
        error(exception.value());
    }
}

void ReadableStream::observeSourcePromise(ScriptValue promise)
{
    thenScriptPromise(scriptBindingInstance(), promise,
                      createSourceFulfilledCallback(),
                      createSourceRejectedCallback());
}

ScriptValue ReadableStream::createSourceFulfilledCallback()
{
    return createScriptCallback(
        "",
        [](ScriptExecutionState state, ScriptValue, size_t, ScriptValue*,
           bool) -> ScriptValue {
            static_cast<ReadableStream*>(scriptCalleeWrappable(state))
                ->sourceFulfilled();
            return scriptUndefined();
        },
        1);
}

ScriptValue ReadableStream::createSourceRejectedCallback()
{
    return createScriptCallback(
        "",
        [](ScriptExecutionState state, ScriptValue, size_t, ScriptValue* argv,
           bool) -> ScriptValue {
            static_cast<ReadableStream*>(scriptCalleeWrappable(state))
                ->error(argv[0]);
            return scriptUndefined();
        },
        1);
}

ScriptValue ReadableStream::cancelSource(ScriptValue reason)
{
    if (m_state != Readable) {
        return scriptUndefined();
    }
    if (m_source) {
        auto* source = m_source.value();
        source->resetQueue();
        if (source->port) {
            auto* port = source->port.value();
            if (sendStreamMessage(port, Cancel, reason)) {
                sendStreamMessage(port, Cancel, scriptUndefined());
            }
            port->close();
            source->port = NullOption;
        } else if (source->cancel) {
            auto callback = source->cancel.value();
            auto receiver = createScriptValue(source->source.value());
            close();
            return callScriptPromiseFunction(scriptBindingInstance(), callback,
                                             &reason, 1, receiver);
        } else if (source->transform) {
            auto* transform = source->transform.value();
            close();
            return transform->sourceCancel(reason);
        }
    }
    close();
    return scriptUndefined();
}

ReadableStream::ReadableStream(ExecutionContext* executionContext)
    : ScriptWrappable(this)
    , m_executionContext(executionContext)
    , m_controller(new ReadableStreamDefaultController(executionContext, this))
    , m_streamBuffer(new ReadableStreamBuffer())
    , m_state(State::Readable)
    , m_disturbed(false)
{
}

// https://streams.spec.whatwg.org/#create-readable-stream
ReadableStream::ReadableStream(ExecutionContext* executionContext,
                               TransformStream* transform,
                               const QueuingStrategy& strategy,
                               ScriptValue startPromise)
    : ReadableStream(executionContext)
{
    m_source = new SourceState();
    auto* source = m_source.value();
    source->transform = transform;
    source->highWaterMark = strategy.highWaterMark;
    source->size = strategy.size;
    observeSourceResult(startPromise);
}

ReadableStream::ReadableStream(ExecutionContext* executionContext,
                               Optional<ScriptObject> underlyingSource,
                               ScriptValue options)
    : ReadableStream(executionContext)
{
    m_source = new SourceState();
    auto* source = m_source.value();
    source->source = underlyingSource;
    struct SourceSetup {
        SourceState* source;
        ScriptValue options;
        ScriptValue controller;
    } setup{ source, options, m_controller->scriptValue() };
    Optional<ScriptValue> exception;
    auto result = evaluateScript(
        scriptBindingInstance(),
        [](ScriptExecutionState state, void* data) -> ScriptValue {
            auto* setup = static_cast<SourceSetup*>(data);
            auto* source = setup->source;
            QueuingStrategy strategy(source->highWaterMark);
            strategy.read(state, setup->options);
            Optional<ScriptValue> start;
            if (source->source) {
                auto* object = source->source.value();
                source->cancel = readStreamCallback(state, object, "cancel");
                source->pull = readStreamCallback(state, object, "pull");
                start = readStreamCallback(state, object, "start");
            }
            strategy.validateHighWaterMark(state);
            source->highWaterMark = strategy.highWaterMark;
            source->size = strategy.size;
            return start ? callScriptFunction(
                               state, start.value(), &setup->controller, 1,
                               createScriptValue(source->source.value()))
                         : scriptUndefined();
        },
        &setup, exception);
    if (exception) {
        throwScriptException(scriptBindingInstance(), exception.value());
    } else {
        observeSourceResult(result);
    }
}

void* ReadableStream::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(ReadableStream));
    bool& typeInited = GCDescriptorCache<ReadableStream>::inited;
    GC_descr& descr = GCDescriptorCache<ReadableStream>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(ReadableStream)] = { 0 };
        ReadableStream::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(ReadableStream));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

ScriptBindingInstance* ReadableStream::scriptBindingInstance()
{
    return executionContext()->scriptBindingInstance();
}

// https://streams.spec.whatwg.org/#rs-get-reader
ReadableStreamDefaultReader* ReadableStream::getReader(ScriptValue options)
{
    if (!isNullOrUndefinedScriptValue(options)) {
        Optional<ScriptValue> exception;
        evaluateScript(
            scriptBindingInstance(),
            [](ScriptExecutionState state, void* data) -> ScriptValue {
                auto options = static_cast<ScriptValue>(data);
                if (!isObjectScriptValue(options)) {
                    throwScriptTypeError(
                        state, createScriptASCIIString(
                                   "Expected ReadableStreamGetReaderOptions"));
                }
                auto mode = readStreamMember(
                    state, scriptValueAsObject(options), "mode");
                if (!isUndefinedScriptValue(mode)) {
                    // The only mode is "byob", which needs a byte stream.
                    toBrowserString(state, mode);
                    throwScriptTypeError(
                        state, createScriptASCIIString(
                                   "The mode of the reader is not supported"));
                }
                return scriptUndefined();
            },
            options, exception);
        if (exception) {
            throwScriptException(scriptBindingInstance(), exception.value());
        }
    }
    return new ReadableStreamDefaultReader(executionContext(), this);
}

void ReadableStream::lock()
{
    new ReadableStreamDefaultReader(executionContext(), this);
}

void ReadableStream::releaseLock()
{
    if (m_reader) {
        m_reader.value()->releaseLock();
    }
}

bool ReadableStream::isDisturbedOrLocked()
{
    return m_disturbed || locked();
}

Promise* ReadableStream::cancel(ScriptValue reason)
{
    if (locked()) {
        auto* promise = new Promise(scriptBindingInstance());
        promise->reject(createScriptValue(scriptTypeError(
            scriptBindingInstance(), String::fromUTF8("Stream is locked"))));
        return promise;
    }
    return streamCancel(reason);
}

Promise* ReadableStream::streamCancel(ScriptValue reason)
{
    setDisturbed(true);

    if (m_state == Errored) {
        auto* promise = new Promise(scriptBindingInstance());
        promise->reject(storedError());
        return promise;
    }

    auto result = cancelSource(reason);
    if (isUndefinedScriptValue(result)) {
        auto* promise = new Promise(scriptBindingInstance());
        promise->fulfill(scriptUndefined());
        return promise;
    }
    // Settles with the source's cancel algorithm, but without its value.
    auto discardValue = createScriptFunction(
        scriptBindingInstance(), "",
        [](ScriptExecutionState, ScriptValue, size_t, ScriptValue*,
           bool) -> ScriptValue { return scriptUndefined(); },
        1, true, false);
    return new Promise(scriptBindingInstance(),
                       thenScriptPromise(scriptBindingInstance(), result,
                                         discardValue, scriptUndefined()));
}

void ReadableStream::close()
{
    if (m_state != Readable) {
        return;
    }
    if (m_source && m_source.value()->first < m_source.value()->chunks.size()) {
        m_source.value()->closeRequested = true;
        // A queued chunk remains readable until consumed.
        for (auto* item : m_pendingBodyPromises) {
            resolveData(item->promise, item->executionContext, item->type);
        }
        m_pendingBodyPromises.clear();
        return;
    }
    if (m_source) {
        m_source.value()->clearAlgorithms();
    }
    m_state = ReadableStream::State::Closed;

    if (m_reader) {
        auto* reader = m_reader.value();
        reader->resolveClosedPromise();
        reader->runCloseStepsReadRequests();
    }

    for (size_t i = 0; i < m_pendingBodyPromises.size(); i++) {
        auto item = m_pendingBodyPromises[i];
        resolveData(item->promise, item->executionContext, item->type);
    }
    m_pendingBodyPromises.clear();
}

class BodyReadRequest final : public ReadRequest {
public:
    BodyReadRequest(ReadableStream* stream, Promise* promise,
                    ExecutionContext* context, BodyType type)
        : m_stream(stream)
        , m_promise(promise)
        , m_context(context)
        , m_type(type)
    {
    }
    void chunkSteps(ScriptBindingInstance* instance, ScriptValue chunk) override
    {
        m_stream->appendBodyChunk(chunk);
        enqueueMicrotask(
            instance,
            [](void* data) {
                auto* request = static_cast<BodyReadRequest*>(data);
                request->m_stream->reader()->readDefaultReadRequest(request);
            },
            this);
    }
    void closeSteps(ScriptBindingInstance*, ScriptValue) override
    {
        m_stream->resolveData(m_promise, m_context, m_type);
    }
    void errorSteps(ScriptBindingInstance*, ScriptValue reason) override
    {
        m_promise->reject(reason);
    }

private:
    ReadableStream* m_stream;
    Promise* m_promise;
    ExecutionContext* m_context;
    BodyType m_type;
};

void ReadableStream::addPendingBodyPromise(Promise* promise,
                                           ExecutionContext* context,
                                           BodyType type)
{
    if (m_source) {
        reader()->readDefaultReadRequest(
            new BodyReadRequest(this, promise, context, type));
    } else {
        m_pendingBodyPromises.push_back(
            new PendingBodyPromise(promise, context, type));
    }
}

void ReadableStream::appendBodyChunk(ScriptValue chunk)
{
    if (auto bytes = scriptBufferSourceBytes(chunk)) {
        streamBuffer()->push(reinterpret_cast<const char*>(bytes.value().first),
                             bytes.value().second);
    } else if (isStringScriptValue(chunk)) {
        String* browserString = toBrowserString(scriptBindingInstance(), chunk);
        auto str = browserString->toUTF8NonGCString();
        streamBuffer()->push(str.data(), str.length());
    }
}

bool ReadableStream::bodyComplete() const
{
    return m_state == Closed || (m_source && m_source.value()->closeRequested);
}

void ReadableStream::resolveData(Promise* promise,
                                 ExecutionContext* executionContext,
                                 BodyType type)
{
    if (m_source) {
        auto* source = m_source.value();
        for (size_t i = source->first; i < source->chunks.size(); ++i) {
            appendBodyChunk(source->chunks[i]);
        }
        source->resetQueue();
    }
    if (m_streamBuffer->size() > 0) {
        m_streamBuffer->resolveWithType(promise, executionContext, type);
        m_streamBuffer->clear();
    } else {
        if (type == BodyType::ArrayBuffer) {
            auto scriptArrayBuffer = createScriptArrayBuffer(
                executionContext->scriptBindingInstance(), calloc(1, 1), 0);
            promise->fulfill(createScriptValue(scriptArrayBuffer));
        } else {
            promise->fulfill(createScriptValue(String::emptyString));
        }
    }
}
} // namespace Starfish
