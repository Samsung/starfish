/*
 * Copyright (c) 2021-present Samsung Electronics Co., Ltd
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
#include "Starfish.h"
#include "core/util/TextDecoder.h"
#include "core/dom/ExecutionContext.h"
#include "core/dom/DOMException.h"

namespace Starfish {

TextDecoder::TextDecoder(ExecutionContext* executionContext, String* label)
    : TextDecoder(executionContext, label, TextDecoderOptions())
{
}

TextDecoder::TextDecoder(ExecutionContext* executionContext, String* label,
                         TextDecoderOptions options)
    : ScriptWrappable(this)
    , m_executionContext(executionContext)
    , m_decoder(new TextDecoderCommon(executionContext, label, options))
{
}

ScriptBindingInstance* TextDecoder::scriptBindingInstance()
{
    return m_executionContext->scriptBindingInstance();
}

String* TextDecoder::decode(Optional<ArrayBufferViewOrArrayBuffer> input,
                            Optional<TextDecodeOptions> options)
{
    TextDecodeOptions o =
        options.hasValue() ? options.value() : TextDecodeOptions();
    // An explicit undefined before the options is a missing input too; the
    // binding passes it as an empty union.
    if (!input || input.value().isNoneValue()) {
        return decode(nullptr, 0, o);
    }

    if (input.value().isArrayBufferViewValue()) {
        ScriptArrayBufferView unwrap = input.value().getArrayBufferViewValue();
        return decode(arrayBufferViewRawData(unwrap),
                      arrayBufferViewByteSize(unwrap), o);
    } else {
        STARFISH_ASSERT(input.value().isArrayBufferValue());
        ScriptArrayBuffer unwrap = input.value().getArrayBufferValue();
        return decode(arrayBufferRawData(unwrap), arrayBufferByteSize(unwrap),
                      o);
    }
}

String* TextDecoder::decode(const uint8_t* data, size_t length,
                            TextDecodeOptions options)
{
    auto decoded = m_decoder->decode(data, length, !options.stream());
    if (!decoded) {
        throw new DOMException(m_executionContext,
                               DOMException::Code::SCRIPT_TYPE_ERR,
                               "failed to decode buffer");
    }
    return decoded.value();
}

} // namespace Starfish
