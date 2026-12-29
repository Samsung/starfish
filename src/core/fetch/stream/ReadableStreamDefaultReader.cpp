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
#include "binding/ScriptBindingInstance.h"
#include "core/dom/DOMException.h"
#include "core/dom/ExecutionContext.h"
#include "core/fetch/stream/ReadableStreamDefaultReader.h"
#include "core/fetch/stream/ReadableStreamDefaultController.h"
#include "core/fetch/stream/ReadableStream.h"

namespace Starfish {

DefaultReadRequest::DefaultReadRequest(Promise* promise)
    : m_promise(promise)
{
}

// The ReadableStreamReadResult dictionary converted to a JS object: its
// members are defined with CreateDataProperty, so setters on
// Object.prototype are not called.
// https://webidl.spec.whatwg.org/#js-dictionary
static ScriptValue createReadResult(ScriptBindingInstance* instance,
                                    ScriptValue chunk, bool done)
{
    ScriptObject result = createEmptyScriptObject(instance);
    defineScriptObjectDataProperty(
        instance, result, createScriptValue(String::createASCIIString("done")),
        createScriptValue(done));
    defineScriptObjectDataProperty(
        instance, result, createScriptValue(String::createASCIIString("value")),
        chunk);
    return createScriptValue(result);
}

void DefaultReadRequest::chunkSteps(ScriptBindingInstance* instance,
                                    ScriptValue chunk)
{
    m_promise->fulfill(createReadResult(instance, chunk, false));
}

void DefaultReadRequest::closeSteps(ScriptBindingInstance* instance,
                                    ScriptValue chunk)
{
    m_promise->fulfill(createReadResult(instance, chunk, true));
}

void DefaultReadRequest::errorSteps(ScriptBindingInstance* instance,
                                    ScriptValue error)
{
    m_promise->reject(error);
}

// https://streams.spec.whatwg.org/#set-up-readable-stream-default-reader
ReadableStreamDefaultReader::ReadableStreamDefaultReader(
    ExecutionContext* executionContext, ReadableStream* stream)
    : ScriptWrappable(this)
    , m_executionContext(executionContext)
    , m_closedPromise(new Promise(executionContext->scriptBindingInstance()))
{
    if (stream->locked()) {
        throw new DOMException(executionContext,
                               DOMException::Code::SCRIPT_TYPE_ERR);
    }
    m_stream = stream;
    stream->setReader(this);
    if (stream->state() == ReadableStream::State::Closed) {
        resolveClosedPromise();
    } else if (stream->state() == ReadableStream::State::Errored) {
        rejectClosedPromise(stream->storedError());
    }
}

ScriptBindingInstance* ReadableStreamDefaultReader::scriptBindingInstance()
{
    return m_executionContext->scriptBindingInstance();
}

static ScriptValue releasedError(ScriptBindingInstance* instance)
{
    return createScriptValue(scriptTypeError(
        instance, String::fromUTF8("The reader has been released")));
}

Promise* ReadableStreamDefaultReader::rejectedAsReleased()
{
    auto* promise = new Promise(scriptBindingInstance());
    promise->reject(releasedError(scriptBindingInstance()));
    return promise;
}

// https://streams.spec.whatwg.org/#default-reader-read
Promise* ReadableStreamDefaultReader::read()
{
    if (!m_stream) {
        return rejectedAsReleased();
    }
    auto* promise = new Promise(scriptBindingInstance());
    readDefaultReadRequest(new DefaultReadRequest(promise));
    return promise;
}

void ReadableStreamDefaultReader::readDefaultReadRequest(ReadRequest* request)
{
    // https://streams.spec.whatwg.org/#readable-stream-default-reader-read
    ReadableStream* stream = m_stream.value();
    stream->setDisturbed(true);

    ScriptBindingInstance* instance = scriptBindingInstance();
    if (stream->state() == ReadableStream::State::Closed) {
        request->closeSteps(instance, scriptUndefined());
    } else if (stream->state() == ReadableStream::State::Errored) {
        request->errorSteps(instance, stream->storedError());
    } else {
        stream->controller()->pull(request);
    }
}

void ReadableStreamDefaultReader::addDefaultReadRequest(ReadRequest* request)
{
    STARFISH_ASSERT(m_stream.value()->state() ==
                    ReadableStream::State::Readable);

    m_readRequests.push_back(request);
}

void ReadableStreamDefaultReader::fulfillReadRequest(ScriptValue chunk,
                                                     bool done)
{
    // https://streams.spec.whatwg.org/#readable-stream-fulfill-read-request

    if (m_readRequests.empty()) {
        return;
    }

    // Remove the request before running its steps, as the spec orders it:
    // resolving the promise reads "then" from the result object, which can
    // run page script that closes the stream or issues new reads, so the
    // list may change under us.
    ReadRequest* request = m_readRequests.front();
    m_readRequests.erase(m_readRequests.begin());

    if (done) {
        request->closeSteps(scriptBindingInstance(), chunk);
    } else {
        request->chunkSteps(scriptBindingInstance(), chunk);
    }
}

// https://streams.spec.whatwg.org/#generic-reader-cancel
Promise* ReadableStreamDefaultReader::cancel(ScriptValue reason)
{
    if (!m_stream) {
        return rejectedAsReleased();
    }
    return m_stream.value()->streamCancel(reason);
}

// https://streams.spec.whatwg.org/#abstract-opdef-readablestreamdefaultreaderrelease
void ReadableStreamDefaultReader::releaseLock()
{
    if (!m_stream) {
        return;
    }
    ReadableStream* stream = m_stream.value();
    stream->setReader(NullOption);
    m_stream = NullOption;
    if (stream->state() != ReadableStream::State::Readable) {
        // The closed promise has settled already, so it is replaced.
        m_closedPromise = new Promise(scriptBindingInstance());
    }
    rejectClosedPromise(releasedError(scriptBindingInstance()));
    // A read that is still pending must not take a chunk from the next reader.
    errorReadRequests(releasedError(scriptBindingInstance()));
}

void ReadableStreamDefaultReader::resolveClosedPromise()
{
    m_closedPromise->fulfill(scriptUndefined());
}

void ReadableStreamDefaultReader::rejectClosedPromise(ScriptValue error)
{
    m_closedPromise->markHandled();
    m_closedPromise->reject(error);
}

void ReadableStreamDefaultReader::errorReadRequests(ScriptValue reason)
{
    GCVector<ReadRequest*> requests;
    requests.swap(m_readRequests);
    for (auto* request : requests) {
        request->errorSteps(scriptBindingInstance(), reason);
    }
}

void ReadableStreamDefaultReader::runCloseStepsReadRequests()
{
    // Detach the list first: close steps can run page script that pushes new
    // reads, which would reallocate the vector we are iterating.
    GCVector<ReadRequest*> requests;
    requests.swap(m_readRequests);
    for (ReadRequest* request : requests) {
        request->closeSteps(scriptBindingInstance(), scriptUndefined());
    }
}

} // namespace Starfish
