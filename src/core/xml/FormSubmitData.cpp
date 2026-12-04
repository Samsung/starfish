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
#include "core/xml/FormData.h"
#include "core/fileapi/File.h"
#include "core/util/RandomEngine.h"
#include "platform/loader/ResourceURL.h"

namespace Starfish {

// HTML converts isolated CR and LF to CRLF when serializing form entries.
// FormData's DOM getters still expose the original strings.
static String* normalizeFormLineBreaks(String* value)
{
    auto chars = value->bufferAccessData();
    StringBuilder result;
    size_t start = 0;
    for (size_t i = 0; i < chars.length; ++i) {
        char32_t c = chars.charAt(i);
        if (c == '\r' && i + 1 < chars.length && chars.charAt(i + 1) == '\n') {
            ++i;
        } else if (c == '\r' || c == '\n') {
            result.appendString(value->substring(start, i - start));
            result.appendString("\r\n");
            start = i + 1;
        }
    }
    if (start == 0) {
        return value;
    }
    result.appendString(value->substring(start, chars.length - start));
    return result.finalize();
}

static String* submissionValue(FormDataSetItem* entry)
{
    if (entry->m_type->equals("hidden") &&
        entry->m_name->equalsIgnoreCase("_charset_")) {
        return String::fromUTF8("UTF-8");
    }
    return entry->m_value;
}

String* FormSubmitData::encodeURLEncoded(
    const GCVector<FormDataSetItem*>& entries)
{
    StringBuilder result;
    for (size_t i = 0; i < entries.size(); ++i) {
        if (i) {
            result.appendChar('&');
        }
        auto* entry = entries[i];
        result.appendString(ResourceURL::createPercentEncodingString(
            normalizeFormLineBreaks(entry->m_name), true));
        result.appendChar('=');
        result.appendString(ResourceURL::createPercentEncodingString(
            normalizeFormLineBreaks(submissionValue(entry)), true));
    }
    return result.finalize();
}

static void appendDispositionParameter(std::string& body, String* value)
{
    for (char c : value->toUTF8NonGCString()) {
        switch (c) {
        case '\r':
            body += "%0D";
            break;
        case '\n':
            body += "%0A";
            break;
        case '"':
            body += "%22";
            break;
        default:
            body += c;
        }
    }
}

String* FormSubmitData::encodeMultipart(
    const GCVector<FormDataSetItem*>& entries, std::string& body)
{
    // HTML's multipart/form-data encoding algorithm requires a fresh boundary
    // with at least 95 bits of entropy. Each of the 32 hex digits carries four.
    static const char digits[] = "0123456789abcdef";
    std::string boundary = "----Starfish";
    auto& random = RandomEngine::instance().device();
    for (size_t i = 0; i < 4; ++i) {
        uint32_t bits = random();
        for (size_t j = 0; j < 8; ++j, bits >>= 4) {
            boundary += digits[bits & 15];
        }
    }
    for (auto* entry : entries) {
        body += "--" + boundary + "\r\nContent-Disposition: form-data; name=\"";
        appendDispositionParameter(body,
                                   normalizeFormLineBreaks(entry->m_name));
        if (entry->m_type->equals("file")) {
            body += "\"; filename=\"";
            appendDispositionParameter(body, entry->m_value);
            body += "\"\r\nContent-Type: ";
            auto file = entry->m_file;
            if (file && !file.value()->type()->isEmpty()) {
                body += file.value()->type()->toUTF8NonGCString();
            } else {
                body += "application/octet-stream";
            }
            body += "\r\n\r\n";
            if (file && file.value()->size()) {
                body.append(static_cast<const char*>(file.value()->data()),
                            file.value()->size());
            }
        } else {
            body += "\"\r\n\r\n";
            body += normalizeFormLineBreaks(submissionValue(entry))
                        ->toUTF8NonGCString();
        }
        body += "\r\n";
    }
    body += "--" + boundary + "--\r\n";
    return String::fromUTF8("multipart/form-data; boundary=")
        ->concat(String::fromUTF8(boundary.data(), boundary.size()));
}

} // namespace Starfish
