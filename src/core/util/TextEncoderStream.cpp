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
#include "core/util/TextEncoderStream.h"
#include "core/dom/ExecutionContext.h"

namespace Starfish {

TextEncoderStream::TextEncoderStream(ExecutionContext* executionContext)
    : GenericTransformStream(this, executionContext)
    , m_leadingSurrogate(0)
{
    setUp();
}

ScriptBindingInstance* TextEncoderStream::scriptBindingInstance()
{
    return m_executionContext->scriptBindingInstance();
}

String* TextEncoderStream::encoding() const
{
    return String::createASCIIString("utf-8");
}

static void appendUTF8(std::vector<char>& bytes, char32_t c)
{
    if (c < 0x80) {
        bytes.push_back(c);
        return;
    }
    if (c < 0x800) {
        bytes.push_back(0xC0 | c >> 6);
    } else {
        if (c < 0x10000) {
            bytes.push_back(0xE0 | c >> 12);
        } else {
            bytes.push_back(0xF0 | c >> 18);
            bytes.push_back(0x80 | (c >> 12 & 0x3F));
        }
        bytes.push_back(0x80 | (c >> 6 & 0x3F));
    }
    bytes.push_back(0x80 | (c & 0x3F));
}

// https://encoding.spec.whatwg.org/#encode-and-enqueue-a-chunk
void TextEncoderStream::transform(ScriptExecutionState state, ScriptValue chunk)
{
    auto units = scriptValueCodeUnits(state, chunk);
    std::vector<char> bytes;
    bytes.reserve(units.size());
    // https://encoding.spec.whatwg.org/#convert-code-unit-to-scalar-value
    for (char16_t unit : units) {
        if (m_leadingSurrogate) {
            char16_t lead = m_leadingSurrogate;
            m_leadingSurrogate = 0;
            if (U16_IS_TRAIL(unit)) {
                appendUTF8(bytes, U16_GET_SUPPLEMENTARY(lead, unit));
                continue;
            }
            appendUTF8(bytes, 0xFFFD);
        }
        if (U16_IS_LEAD(unit)) {
            m_leadingSurrogate = unit;
        } else {
            appendUTF8(bytes, U16_IS_TRAIL(unit) ? 0xFFFD : unit);
        }
    }
    if (!bytes.empty()) {
        enqueue(createScriptValue(createScriptUint8ArrayAdoptingVector(
            scriptBindingInstance(), std::move(bytes))));
    }
}

// https://encoding.spec.whatwg.org/#encode-and-flush
void TextEncoderStream::flush(ScriptExecutionState)
{
    if (!m_leadingSurrogate) {
        return;
    }
    m_leadingSurrogate = 0;
    std::vector<char> bytes;
    appendUTF8(bytes, 0xFFFD);
    enqueue(createScriptValue(createScriptUint8ArrayAdoptingVector(
        scriptBindingInstance(), std::move(bytes))));
}

} // namespace Starfish
