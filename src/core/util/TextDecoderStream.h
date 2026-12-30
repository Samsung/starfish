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

#ifndef __StarfishTextDecoderStream__
#define __StarfishTextDecoderStream__

#include "core/fetch/stream/GenericTransformStream.h"
#include "core/util/TextDecoderCommon.h"

namespace Starfish {

// https://encoding.spec.whatwg.org/#interface-textdecoderstream
class TextDecoderStream : public GenericTransformStream {
public:
    TextDecoderStream(ExecutionContext* executionContext, String* label,
                      TextDecoderOptions options = TextDecoderOptions());

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(TextDecoderStream)

    String* encoding() const
    {
        return m_decoder->encoding();
    }

    bool fatal() const
    {
        return m_decoder->fatal();
    }

    bool ignoreBOM() const
    {
        return m_decoder->ignoreBOM();
    }

    void transform(ScriptExecutionState state, ScriptValue chunk) override;
    void flush(ScriptExecutionState state) override;

private:
    void decodeAndEnqueue(ScriptExecutionState state, const uint8_t* data,
                          size_t length, bool flush);

    TextDecoderCommon* m_decoder;
};
} // namespace Starfish

#endif
