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
#include "core/util/TextDecoderStream.h"
#include "core/dom/ExecutionContext.h"

namespace Starfish {

TextDecoderStream::TextDecoderStream(ExecutionContext* executionContext,
                                     String* label, TextDecoderOptions options)
    : GenericTransformStream(this, executionContext)
    , m_decoder(new TextDecoderCommon(executionContext, label, options))
{
    setUp();
}

ScriptBindingInstance* TextDecoderStream::scriptBindingInstance()
{
    return m_executionContext->scriptBindingInstance();
}

// https://encoding.spec.whatwg.org/#decode-and-enqueue-a-chunk
void TextDecoderStream::transform(ScriptExecutionState state, ScriptValue chunk)
{
    auto bytes = scriptBufferSourceBytes(chunk);
    if (!bytes) {
        throwScriptTypeError(
            state, createScriptASCIIString("The chunk is not a BufferSource"));
        return;
    }
    decodeAndEnqueue(state, bytes.value().first, bytes.value().second, false);
}

// https://encoding.spec.whatwg.org/#flush-and-enqueue
void TextDecoderStream::flush(ScriptExecutionState state)
{
    decodeAndEnqueue(state, nullptr, 0, true);
}

void TextDecoderStream::decodeAndEnqueue(ScriptExecutionState state,
                                         const uint8_t* data, size_t length,
                                         bool flush)
{
    auto decoded = m_decoder->decode(data, length, flush);
    if (!decoded) {
        throwScriptTypeError(
            state, createScriptASCIIString("The encoded data is not valid"));
        return;
    }
    if (decoded.value()->length()) {
        enqueue(createScriptValue(decoded.value()));
    }
}

} // namespace Starfish
