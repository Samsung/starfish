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

#ifndef __StarfishTextEncoderStream__
#define __StarfishTextEncoderStream__

#include "core/fetch/stream/GenericTransformStream.h"

namespace Starfish {

// https://encoding.spec.whatwg.org/#interface-textencoderstream
class TextEncoderStream : public GenericTransformStream {
public:
    explicit TextEncoderStream(ExecutionContext* executionContext);

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(TextEncoderStream)

    String* encoding() const;

    void transform(ScriptExecutionState state, ScriptValue chunk) override;
    void flush(ScriptExecutionState state) override;

private:
    // A high surrogate that ended the previous chunk, or 0. Its other half may
    // start the next one.
    char16_t m_leadingSurrogate;
};
} // namespace Starfish

#endif
