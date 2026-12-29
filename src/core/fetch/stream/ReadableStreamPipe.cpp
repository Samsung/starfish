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
#include "binding/ScriptEngineInstance.h"
#include "core/dom/AbortSignal.h"
#include "core/dom/ExecutionContext.h"
#include "core/fetch/stream/QueuingStrategy.h"
#include "core/fetch/stream/ReadRequest.h"
#include "core/fetch/stream/ReadableStream.h"
#include "core/fetch/stream/ReadableStreamDefaultReader.h"
#include "core/fetch/stream/ReadableStreamPipe.h"
#include "core/fetch/stream/WritableStream.h"
#include "core/fetch/stream/WritableStreamDefaultWriter.h"

namespace Starfish {

namespace {
    // The state of one pipe. It is allocated per pipeTo() call, so that
    // streams that are never piped carry none of it, and stays alive through
    // the reactions and the read request it has registered on the streams.
    class ReadableStreamPipe final : public ReadRequest {
    public:
        ReadableStreamPipe(ReadableStream* source, WritableStream* dest,
                           const StreamPipeOptions& options);

        Promise* start();

        void chunkSteps(ScriptBindingInstance* instance,
                        ScriptValue chunk) override;
        void closeSteps(ScriptBindingInstance*, ScriptValue) override
        {
            // Observed through the reader's closed promise.
        }
        void errorSteps(ScriptBindingInstance*, ScriptValue) override
        {
            // Observed through the reader's closed promise.
        }

    private:
        // What "shutdown with an action" performs before finalizing.
        enum class Action : uint8_t {
            None,
            AbortDestination,
            CancelSource,
            CloseDestination,
            // The abort algorithm: aborts the destination and cancels the
            // source, as far as the options allow.
            SignalAbort
        };

        class AbortSteps final : public AbortAlgorithm {
        public:
            explicit AbortSteps(ReadableStreamPipe* pipe)
                : m_pipe(pipe)
            {
            }
            void run(ScriptValue reason) override
            {
                m_pipe->shutdown(Action::SignalAbort, reason);
            }

        private:
            ReadableStreamPipe* m_pipe;
        };

        template <void (ReadableStreamPipe::*method)(ScriptValue)>
        static ScriptValue reaction(ScriptExecutionState state, ScriptValue,
                                    size_t argc, ScriptValue* argv, bool)
        {
            auto* pipe =
                static_cast<ReadableStreamPipe*>(scriptCalleeExtraData(state));
            ScriptValue argument = scriptUndefined();
            if (argc > 0) {
                argument = argv[0];
            }
            (pipe->*method)(argument);
            return scriptUndefined();
        }
        template <void (ReadableStreamPipe::*method)(ScriptValue)>
        ScriptValue bind()
        {
            auto function = createScriptFunction(
                m_instance, "", reaction<method>, 1, true, false);
            setScriptFunctionExtraData(function, this);
            return function;
        }
        ScriptValue ignore();
        ScriptValue then(ScriptValue promise, ScriptValue fulfilled,
                         ScriptValue rejected)
        {
            return thenScriptPromise(m_instance, promise, fulfilled, rejected);
        }

        void pipeStep();
        bool writeReadChunk();
        void destinationReady(ScriptValue);
        void sourceClosed(ScriptValue);
        void sourceErrored(ScriptValue error);
        void destinationErrored(ScriptValue error);

        void shutdown(Action action, Optional<ScriptValue> error);
        void waitForWritesToFinish();
        void writesSettled(ScriptValue);
        void performAction();
        ScriptValue performAbortActions();
        void abortActionFulfilled(ScriptValue);
        void abortActionRejected(ScriptValue error);
        void actionFulfilled(ScriptValue);
        void actionRejected(ScriptValue error);
        void finalize(Optional<ScriptValue> error);

        ScriptBindingInstance* m_instance;
        ReadableStream* m_source;
        WritableStream* m_dest;
        WritableStreamDefaultWriter* m_writer;
        Promise* m_promise;
        Optional<AbortSignal*> m_signal;
        Optional<AbortSteps*> m_abortSteps;
        // A chunk that has been read and is about to be written.
        Optional<ScriptValue> m_readChunk;
        // Settles, never rejecting, once the last chunk written has been.
        Optional<ScriptValue> m_currentWrite;
        Optional<ScriptValue> m_awaitedWrite;
        // What the pipe's promise is rejected with, unless the action fails.
        Optional<ScriptValue> m_error;
        // Settles with the actions of the abort algorithm.
        Optional<Promise*> m_abortActions;
        Optional<ScriptValue> m_readyReaction;
        Optional<ScriptValue> m_ignore;
        size_t m_pendingAbortActions;
        Action m_action;
        bool m_preventAbort;
        bool m_preventCancel;
        bool m_preventClose;
        bool m_shuttingDown;
    };

    ReadableStreamPipe::ReadableStreamPipe(ReadableStream* source,
                                           WritableStream* dest,
                                           const StreamPipeOptions& options)
        : m_instance(source->scriptBindingInstance())
        , m_source(source)
        , m_dest(dest)
        , m_writer(nullptr)
        , m_promise(new Promise(m_instance))
        , m_signal(options.signal)
        , m_pendingAbortActions(0)
        , m_action(Action::None)
        , m_preventAbort(options.preventAbort)
        , m_preventCancel(options.preventCancel)
        , m_preventClose(options.preventClose)
        , m_shuttingDown(false)
    {
    }

    ScriptValue ReadableStreamPipe::ignore()
    {
        if (!m_ignore) {
            m_ignore = createScriptFunction(
                m_instance, "",
                [](ScriptExecutionState, ScriptValue, size_t, ScriptValue*,
                   bool) -> ScriptValue { return scriptUndefined(); },
                1, true, false);
        }
        return m_ignore.value();
    }

    Promise* ReadableStreamPipe::start()
    {
        m_source->lock();
        m_writer = new WritableStreamDefaultWriter(m_source->executionContext(),
                                                   m_dest);
        m_source->setDisturbed(true);

        if (m_signal) {
            auto* signal = m_signal.value();
            if (signal->aborted()) {
                shutdown(Action::SignalAbort, signal->reason());
                return m_promise;
            }
            m_abortSteps = new AbortSteps(this);
            signal->addAlgorithm(m_abortSteps.value());
        }

        // Errors must be propagated forward.
        if (m_source->state() == ReadableStream::Errored) {
            sourceErrored(m_source->storedError());
        }
        // Errors must be propagated backward.
        if (m_dest->state() == WritableStream::Errored) {
            destinationErrored(m_dest->storedError());
        } else {
            then(m_writer->closed()->scriptValue(), ignore(),
                 bind<&ReadableStreamPipe::destinationErrored>());
        }
        // Closing must be propagated forward.
        if (m_source->state() == ReadableStream::Closed) {
            sourceClosed(scriptUndefined());
        } else if (m_source->state() == ReadableStream::Readable) {
            then(m_source->reader()->closed()->scriptValue(),
                 bind<&ReadableStreamPipe::sourceClosed>(),
                 bind<&ReadableStreamPipe::sourceErrored>());
        }
        // Closing must be propagated backward.
        if (m_dest->closeQueuedOrInFlight() ||
            m_dest->state() == WritableStream::Closed) {
            destinationErrored(createScriptValue(scriptTypeError(
                m_instance,
                String::fromUTF8("The destination stream closed before all "
                                 "data could be piped to it"))));
        }

        pipeStep();
        return m_promise;
    }

    // Backpressure must be enforced: a chunk is read only once the
    // destination wants one.
    void ReadableStreamPipe::pipeStep()
    {
        if (m_shuttingDown) {
            return;
        }
        if (!m_readyReaction) {
            m_readyReaction = bind<&ReadableStreamPipe::destinationReady>();
        }
        // A rejected ready promise means the destination is erroring, which
        // its closed promise reports.
        then(m_writer->ready()->scriptValue(), m_readyReaction.value(),
             ignore());
    }

    void ReadableStreamPipe::destinationReady(ScriptValue)
    {
        // Shutdown must stop activity: no read is started after it began.
        if (m_shuttingDown) {
            return;
        }
        m_source->reader()->readDefaultReadRequest(this);
    }

    void ReadableStreamPipe::chunkSteps(ScriptBindingInstance*,
                                        ScriptValue chunk)
    {
        // The source may be enqueuing this chunk right now, and its
        // enqueue() must not run the destination's write algorithm.
        m_readChunk = chunk;
        // The chunk may also come from the engine, outside of any script.
        MicroTaskExecutionManager manager(m_instance->engineInstance());
        enqueueMicrotask(
            m_instance,
            [](void* data) {
                auto* pipe = static_cast<ReadableStreamPipe*>(data);
                if (pipe->writeReadChunk()) {
                    pipe->pipeStep();
                }
            },
            this);
    }

    bool ReadableStreamPipe::writeReadChunk()
    {
        if (!m_readChunk) {
            return false;
        }
        ScriptValue chunk = m_readChunk.value();
        m_readChunk = NullOption;
        // The outcome of a write is reported by the destination's closed
        // promise.
        m_currentWrite = then(m_writer->write(chunk)->scriptValue(),
                              scriptUndefined(), ignore());
        return true;
    }

    void ReadableStreamPipe::sourceClosed(ScriptValue)
    {
        shutdown(m_preventClose ? Action::None : Action::CloseDestination, {});
    }

    void ReadableStreamPipe::sourceErrored(ScriptValue error)
    {
        shutdown(m_preventAbort ? Action::None : Action::AbortDestination,
                 error);
    }

    void ReadableStreamPipe::destinationErrored(ScriptValue error)
    {
        shutdown(m_preventCancel ? Action::None : Action::CancelSource, error);
    }

    // https://streams.spec.whatwg.org/#rs-pipeTo-shutdown-with-action
    // https://streams.spec.whatwg.org/#rs-pipeTo-shutdown
    void ReadableStreamPipe::shutdown(Action action,
                                      Optional<ScriptValue> error)
    {
        if (m_shuttingDown) {
            return;
        }
        m_shuttingDown = true;
        m_action = action;
        m_error = error;
        if (m_dest->state() == WritableStream::Writable &&
            !m_dest->closeQueuedOrInFlight()) {
            // A chunk that has been read but not yet written is written
            // before waiting.
            writeReadChunk();
            waitForWritesToFinish();
        } else {
            m_readChunk = NullOption;
            performAction();
        }
    }

    // Also when nothing was written this takes a promise reaction, so that
    // the action never runs within the call that caused the shutdown.
    void ReadableStreamPipe::waitForWritesToFinish()
    {
        if (!m_currentWrite) {
            auto* promise = new Promise(m_instance);
            promise->fulfill(scriptUndefined());
            m_currentWrite = promise->scriptValue();
        }
        m_awaitedWrite = m_currentWrite;
        then(m_currentWrite.value(), bind<&ReadableStreamPipe::writesSettled>(),
             ignore());
    }

    void ReadableStreamPipe::writesSettled(ScriptValue)
    {
        // A chunk that arrived for a pending read meanwhile is written too.
        writeReadChunk();
        if (m_awaitedWrite.value() != m_currentWrite.value()) {
            waitForWritesToFinish();
            return;
        }
        performAction();
    }

    void ReadableStreamPipe::performAction()
    {
        ScriptValue result;
        switch (m_action) {
        case Action::None:
            finalize(m_error);
            return;
        case Action::AbortDestination:
            result = m_dest->streamAbort(m_error.value())->scriptValue();
            break;
        case Action::CancelSource:
            result = m_source->reader()->cancel(m_error.value())->scriptValue();
            break;
        case Action::CloseDestination:
            result = m_writer->closeWithErrorPropagation()->scriptValue();
            break;
        case Action::SignalAbort:
            result = performAbortActions();
            break;
        }
        then(result, bind<&ReadableStreamPipe::actionFulfilled>(),
             bind<&ReadableStreamPipe::actionRejected>());
    }

    // Returns a promise for all of the abort algorithm's actions: fulfilled
    // once each is, rejected as soon as one is.
    ScriptValue ReadableStreamPipe::performAbortActions()
    {
        ScriptValue error = m_error.value();
        auto* all = new Promise(m_instance);
        m_abortActions = all;
        GCVector<Promise*> actions;
        if (!m_preventAbort && m_dest->state() == WritableStream::Writable) {
            actions.push_back(m_dest->streamAbort(error));
        }
        if (!m_preventCancel && m_source->state() == ReadableStream::Readable) {
            actions.push_back(m_source->reader()->cancel(error));
        }
        m_pendingAbortActions = actions.size();
        if (actions.empty()) {
            m_abortActions = NullOption;
            all->fulfill(scriptUndefined());
        }
        for (auto* action : actions) {
            then(action->scriptValue(),
                 bind<&ReadableStreamPipe::abortActionFulfilled>(),
                 bind<&ReadableStreamPipe::abortActionRejected>());
        }
        return all->scriptValue();
    }

    void ReadableStreamPipe::abortActionFulfilled(ScriptValue)
    {
        if (m_abortActions && --m_pendingAbortActions == 0) {
            auto* all = m_abortActions.value();
            m_abortActions = NullOption;
            all->fulfill(scriptUndefined());
        }
    }

    void ReadableStreamPipe::abortActionRejected(ScriptValue error)
    {
        if (m_abortActions) {
            auto* all = m_abortActions.value();
            m_abortActions = NullOption;
            all->reject(error);
        }
    }

    void ReadableStreamPipe::actionFulfilled(ScriptValue)
    {
        finalize(m_error);
    }

    void ReadableStreamPipe::actionRejected(ScriptValue error)
    {
        finalize(error);
    }

    // https://streams.spec.whatwg.org/#rs-pipeTo-finalize
    void ReadableStreamPipe::finalize(Optional<ScriptValue> error)
    {
        m_writer->releaseLock();
        // Releasing the reader errors its read requests. This pipe's own is
        // the only one, and dropping it leaves a later chunk in the queue
        // for the next reader.
        m_source->reader()->errorReadRequests(createScriptValue(scriptTypeError(
            m_instance, String::fromUTF8("The reader has been released"))));
        m_source->releaseLock();
        if (m_abortSteps) {
            m_signal.value()->removeAlgorithm(m_abortSteps.value());
            m_abortSteps = NullOption;
        }
        if (error) {
            m_promise->reject(error.value());
        } else {
            m_promise->fulfill(scriptUndefined());
        }
    }

    template <bool (ScriptWrappable::*isInterface)() const>
    ScriptWrappable* toInterface(ScriptExecutionState state, ScriptValue value,
                                 ScriptString message)
    {
        Optional<ScriptWrappable*> wrappable = toScriptWrappable(value);
        if (!wrappable || !(wrappable.value()->*isInterface)()) {
            throwScriptTypeError(state, message);
        }
        return wrappable.value();
    }

    struct PipeArguments {
        ScriptBindingInstance* instance;
        ScriptValue target;
        ScriptValue options;
        // Whether |target| is a ReadableWritablePair or the destination.
        bool isPair;
        Optional<ReadableStream*> readable;
        WritableStream* destination;
        StreamPipeOptions pipeOptions;
    };

    // Converts the arguments of pipeThrough() and pipeTo() as Web IDL does,
    // one argument after the other, each dictionary member as it is read.
    Optional<ScriptValue> readPipeArguments(PipeArguments& arguments)
    {
        Optional<ScriptValue> exception;
        evaluateScript(
            arguments.instance,
            [](ScriptExecutionState state, void* data) -> ScriptValue {
                auto* arguments = static_cast<PipeArguments*>(data);
                ScriptValue destination = arguments->target;
                if (arguments->isPair) {
                    // https://streams.spec.whatwg.org/#dictdef-readablewritablepair
                    if (!isObjectScriptValue(arguments->target)) {
                        throwScriptTypeError(
                            state, createScriptASCIIString(
                                       "Expected a ReadableWritablePair"));
                    }
                    auto* pair = scriptValueAsObject(arguments->target);
                    arguments->readable = static_cast<ReadableStream*>(
                        toInterface<&ScriptWrappable::isReadableStream>(
                            state, readStreamMember(state, pair, "readable"),
                            createScriptASCIIString(
                                "readable is not a ReadableStream")));
                    destination = readStreamMember(state, pair, "writable");
                }
                arguments->destination = static_cast<WritableStream*>(
                    toInterface<&ScriptWrappable::isWritableStream>(
                        state, destination,
                        createScriptASCIIString(
                            "Expected a WritableStream to pipe to")));
                arguments->pipeOptions.read(state, arguments->options);
                return scriptUndefined();
            },
            &arguments, exception);
        return exception;
    }
} // namespace

void StreamPipeOptions::read(ScriptExecutionState state, ScriptValue options)
{
    if (isNullOrUndefinedScriptValue(options)) {
        return;
    }
    if (!isObjectScriptValue(options)) {
        throwScriptTypeError(
            state, createScriptASCIIString("Expected StreamPipeOptions"));
    }
    auto* object = scriptValueAsObject(options);
    preventAbort = scriptValueToBoolean(
        state, readStreamMember(state, object, "preventAbort"));
    preventCancel = scriptValueToBoolean(
        state, readStreamMember(state, object, "preventCancel"));
    preventClose = scriptValueToBoolean(
        state, readStreamMember(state, object, "preventClose"));
    auto member = readStreamMember(state, object, "signal");
    if (!isUndefinedScriptValue(member)) {
        signal = static_cast<AbortSignal*>(
            toInterface<&ScriptWrappable::isAbortSignal>(
                state, member,
                createScriptASCIIString("signal is not an AbortSignal")));
    }
}

Promise* readableStreamPipeTo(ReadableStream* source, WritableStream* dest,
                              const StreamPipeOptions& options)
{
    return (new ReadableStreamPipe(source, dest, options))->start();
}

// https://streams.spec.whatwg.org/#rs-pipe-through
ReadableStream* ReadableStream::pipeThrough(ScriptValue transform,
                                            ScriptValue options)
{
    auto* instance = scriptBindingInstance();
    PipeArguments arguments{
        instance, transform, options, true, {}, nullptr, {}
    };
    if (auto exception = readPipeArguments(arguments)) {
        throwScriptException(instance, exception.value());
    }
    if (locked()) {
        throwScriptException(
            instance, createScriptValue(scriptTypeError(
                          instance, String::fromUTF8("The stream is locked"))));
    }
    if (arguments.destination->locked()) {
        throwScriptException(
            instance,
            createScriptValue(scriptTypeError(
                instance, String::fromUTF8("The writable stream is locked"))));
    }
    auto* promise = readableStreamPipeTo(this, arguments.destination,
                                         arguments.pipeOptions);
    // The caller only gets the readable side, so a failure of the pipe is
    // not an unhandled rejection: both sides report it.
    promise->then(
        scriptUndefined(),
        createScriptFunction(
            instance, "",
            [](ScriptExecutionState, ScriptValue, size_t, ScriptValue*,
               bool) -> ScriptValue { return scriptUndefined(); },
            1, true, false));
    return arguments.readable.value();
}

// https://streams.spec.whatwg.org/#rs-pipe-to
Promise* ReadableStream::pipeTo(ScriptValue destination, ScriptValue options)
{
    auto* instance = scriptBindingInstance();
    PipeArguments arguments{ instance, destination, options, false,
                             {},       nullptr,     {} };
    Optional<ScriptValue> error = readPipeArguments(arguments);
    if (!error && locked()) {
        error = createScriptValue(scriptTypeError(
            instance, String::fromUTF8("The stream is locked")));
    }
    if (!error && arguments.destination->locked()) {
        error = createScriptValue(scriptTypeError(
            instance, String::fromUTF8("The destination stream is locked")));
    }
    if (error) {
        auto* promise = new Promise(instance);
        promise->reject(error.value());
        return promise;
    }
    return readableStreamPipeTo(this, arguments.destination,
                                arguments.pipeOptions);
}

} // namespace Starfish
