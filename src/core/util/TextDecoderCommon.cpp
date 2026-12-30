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
#include "Starfish.h"
#include "core/util/TextDecoderCommon.h"
#include "core/dom/DOMException.h"
#include "core/util/TextConverter.h"

namespace Starfish {

static void textDecoderCommonClear(void* obj, void* cd)
{
    static_cast<TextDecoderCommon*>(obj)->clearNativeResources();
}

void* TextDecoderCommon::operator new(size_t size)
{
    constexpr static GC_finalizer_closure data = { textDecoderCommonClear,
                                                   nullptr };
    return GC_finalized_malloc(size, &data);
}

void TextDecoderCommon::clearNativeResources()
{
    if (m_converter) {
        ucnv_close(m_converter);
        m_converter = nullptr;
    }
}

// The ICU converter for an encoding of the standard. ICU gives some of the
// names to a narrower encoding than the standard does.
static const char* converterName(const char* name)
{
    static constexpr struct {
        const char* name;
        const char* converter;
    } converters[] = {
        { "Big5", "Big5-HKSCS" },
        { "EUC-KR", "windows-949" },
        { "GBK", "gb18030" },
    };
    for (const auto& entry : converters) {
        if (!strcmp(name, entry.name)) {
            return entry.converter;
        }
    }
    return name;
}

// Leaves the error set, so that the conversion stops at malformed input. ICU's
// own replacement for it is U+001A in some encodings.
static void U_EXPORT2 stopAtMalformedInput(const void*,
                                           UConverterToUnicodeArgs*,
                                           const char*, int32_t,
                                           UConverterCallbackReason,
                                           UErrorCode*)
{
}

// https://encoding.spec.whatwg.org/#dom-textdecoder
TextDecoderCommon::TextDecoderCommon(ExecutionContext* executionContext,
                                     String* label, TextDecoderOptions options)
    : m_encoding(nullptr)
    , m_converter(nullptr)
    , m_name(nullptr)
    , m_fatal(options.fatal())
    , m_ignoreBOM(options.ignoreBOM())
    , m_unicode(false)
    , m_bomSeen(false)
{
    auto name = webEncodingName(label);
    if (!name || !strcmp(name.value(), "replacement")) {
        throw new DOMException(executionContext,
                               DOMException::Code::SCRIPT_RANGE_ERR,
                               "The encoding label is invalid");
    }
    m_name = name.value();
    m_encoding = String::fromUTF8(m_name, strlen(m_name))->toASCIILower();
    m_unicode = !strncmp(m_name, "UTF-", 4);
    if (isTableEncoding(m_name)) {
        return;
    }
    UErrorCode err = U_ZERO_ERROR;
    m_converter = ucnv_open(converterName(m_name), &err);
    if (U_SUCCESS(err)) {
        ucnv_setToUCallBack(m_converter, stopAtMalformedInput, nullptr, nullptr,
                            nullptr, &err);
    }
    if (U_FAILURE(err)) {
        clearNativeResources();
        throw new DOMException(executionContext,
                               DOMException::Code::SCRIPT_RANGE_ERR,
                               "The encoding is not supported");
    }
}

// https://encoding.spec.whatwg.org/#dom-textdecoder-decode
Optional<String*> TextDecoderCommon::decode(const uint8_t* data, size_t length,
                                            bool flush)
{
    UTF16StringDataNonGCStd decoded;
    bool succeeded = convert(data, length, flush, decoded);
    // https://encoding.spec.whatwg.org/#concept-td-serialize
    // Only the first character of the whole input can be a byte order mark.
    size_t start = 0;
    if (m_unicode && !m_ignoreBOM && !m_bomSeen && !decoded.empty()) {
        m_bomSeen = true;
        start = decoded[0] == 0xFEFF ? 1 : 0;
    }
    if (flush || !succeeded) {
        m_bomSeen = false;
    }
    if (!succeeded) {
        return {};
    }
    return String::fromUTF16(decoded.data() + start, decoded.size() - start);
}

bool TextDecoderCommon::convert(const uint8_t* data, size_t length, bool flush,
                                UTF16StringDataNonGCStd& decoded)
{
    if (!m_converter) {
        decodeTableEncoding(m_name, data, length, decoded);
        return true;
    }
    auto* input = reinterpret_cast<const char*>(data);
    auto* inputEnd = input + length;
    while (true) {
        UChar buffer[512];
        UChar* target = buffer;
        UErrorCode err = U_ZERO_ERROR;
        ucnv_toUnicode(m_converter, &target, buffer + 512, &input, inputEnd,
                       nullptr, flush, &err);
        decoded.append(buffer, target);
        if (U_SUCCESS(err)) {
            return true;
        }
        if (err == U_BUFFER_OVERFLOW_ERROR) {
            continue;
        }
        if (m_fatal) {
            break;
        }
        decoded.push_back(0xFFFD);
    }
    // Flushing nothing returns the converter to its initial state.
    UChar unused;
    UChar* target = &unused;
    input = inputEnd;
    UErrorCode err = U_ZERO_ERROR;
    ucnv_toUnicode(m_converter, &target, target + 1, &input, inputEnd, nullptr,
                   true, &err);
    return false;
}

} // namespace Starfish
