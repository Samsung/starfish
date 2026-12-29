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
#include "core/fetch/Body.h"
#include "core/fetch/stream/ReadableStream.h"
#include "core/fetch/stream/ReadableStreamDefaultController.h"
#include "core/fetch/stream/ReadableStreamDefaultReader.h"
#include "core/fetch/stream/ReadableStreamBuffer.h"
#include "core/dom/ExecutionContext.h"

namespace Starfish {

ReadableStreamDefaultController::ReadableStreamDefaultController(
    ExecutionContext* executionContext)
    : ScriptWrappable(this)
    , m_scriptBindingInstance(executionContext->scriptBindingInstance())
    , m_stream(new ReadableStream(executionContext))
    , m_mimeType(String::emptyString)
{
    // This constructor cannot be used directly.
    throw new DOMException(executionContext,
                           DOMException::Code::SCRIPT_TYPE_ERR);
}

ReadableStreamDefaultController::ReadableStreamDefaultController(
    ExecutionContext* executionContext, ReadableStream* stream)
    : ScriptWrappable(this)
    , m_scriptBindingInstance(executionContext->scriptBindingInstance())
    , m_stream(stream)
    , m_mimeType(String::emptyString)
{
}

ScriptBindingInstance* ReadableStreamDefaultController::scriptBindingInstance()
{
    return m_scriptBindingInstance;
}

Optional<double> ReadableStreamDefaultController::desiredSize()
{
    return m_stream->desiredSize();
}

void ReadableStreamDefaultController::enqueue(ScriptValue chunk)
{
    if (m_stream->enqueueScriptChunk(chunk)) {
        return;
    }
    m_stream->appendBodyChunk(chunk);
    if (m_stream->locked()) {
        m_stream->reader()->fulfillReadRequest(chunk, false);
    }
}

void ReadableStreamDefaultController::close()
{
    m_stream->close();
}

void ReadableStreamDefaultController::error(ScriptValue reason)
{
    if (m_stream->state() != ReadableStream::State::Readable) {
        return;
    }

    m_stream->streamBuffer()->clear();

    m_stream->error(reason);
}

void ReadableStreamDefaultController::pull(ReadRequest* request)
{
    // https://streams.spec.whatwg.org/#rs-default-controller-private-pull

    if (m_stream->hasScriptSource()) {
        m_stream->requestChunk(request);
        return;
    }

    if (auto body = m_stream->unreadBody()) {
        m_stream->setUnreadBody(NullOption);
        body.value()->fillStream();
    }

    ReadableStreamBuffer* streamBuffer = m_stream->streamBuffer();

    if (!streamBuffer->empty()) {
        ScriptValue chunk = streamBuffer->dequeueValue(scriptBindingInstance());

        // Fetch supplies the complete native buffer before exposing the body.
        // Pull algorithms and deferred closure are handled by requestChunk()
        // for streams backed by a JavaScript source.
        if (streamBuffer->empty()) {
            streamBuffer->clear();
            m_stream->close();
        }
        request->chunkSteps(scriptBindingInstance(), chunk);
    } else {
        // The buffer has the whole body already, so nothing more will come.
        m_stream->close();
        request->closeSteps(scriptBindingInstance(), scriptUndefined());
    }
}

} // namespace Starfish
