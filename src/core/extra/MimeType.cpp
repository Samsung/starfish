/*
 * Copyright (c) 2016-present Samsung Electronics Co., Ltd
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
#include "MimeType.h"

namespace Starfish {

MimeType::MimeType()
    : m_type(String::emptyString)
    , m_subtype(String::emptyString)
    , m_parameter(String::emptyString)

{
}

bool MimeType::isValid()
{
    return ((type()->length() > 0) && (subtype()->length() > 0));
}

bool MimeType::hasParameter()
{
    return (parameter()->length() > 0);
}

// https://mimesniff.spec.whatwg.org/#parse-a-mime-type
Optional<String*> MimeType::charset()
{
    if (!hasParameter()) {
        return {};
    }
    const auto params = m_parameter->toUTF8NonGCString();
    size_t pos = 0;
    while (pos < params.size()) {
        pos = params.find_first_not_of("; \t\r\n", pos);
        if (pos == std::string::npos) {
            break;
        }
        const size_t name = pos;
        pos = params.find_first_of("=;", pos);
        if (pos == std::string::npos) {
            break;
        }
        if (params[pos] == ';') {
            continue;
        }
        // parseFromString has already ASCII-lowercased the parameter names.
        bool isCharset =
            pos - name == 7 && params.compare(name, 7, "charset") == 0;
        ++pos;
        if (pos < params.size() && params[pos] == '"') {
            ++pos;
            std::string value;
            while (pos < params.size()) {
                char ch = params[pos++];
                if (ch == '"') {
                    break;
                }
                if (ch == '\\' && pos < params.size()) {
                    ch = params[pos++];
                }
                if (isCharset) {
                    value.push_back(ch);
                }
            }
            if (isCharset) {
                return String::fromUTF8(value.data(), value.size());
            }
            pos = params.find(';', pos);
        } else {
            const size_t start = pos;
            pos = params.find(';', pos);
            size_t end = pos == std::string::npos ? params.size() : pos;
            if (end > start) {
                end = params.find_last_not_of(" \r\n\t", end - 1) + 1;
            }
            if (isCharset && end > start) {
                return String::fromUTF8(params.data() + start, end - start);
            }
        }
    }
    return {};
}

void MimeType::clear()
{
    m_type = String::emptyString;
    m_subtype = String::emptyString;
    m_parameter = String::emptyString;
}

String* MimeType::string()
{
    String* result = stringWithoutParameter();
    if (result != String::emptyString && hasParameter()) {
        result->concat(String::createASCIIString(";"))->concat(parameter());
    }
    return result;
}

String* MimeType::stringWithoutParameter()
{
    if (isValid()) {
        String* result =
            m_type->concat(String::createASCIIString("/"))->concat(m_subtype);
        return result;
    }
    return String::emptyString;
}

bool MimeType::isXMLMIMEType(String* str)
{
    MimeType mimeType = parseFromString(str);
    if (!mimeType.isValid()) {
        return false;
    }
    // https://mimesniff.spec.whatwg.org/#xml-mime-type
    if (mimeType.subtype()->endsWith("+xml")) {
        return true;
    }
    String* essence = mimeType.stringWithoutParameter();
    return essence->equals("text/xml") || essence->equals("application/xml");
}

bool MimeType::isJavaScriptMIMEType(String* str)
{
    MimeType mimeType = parseFromString(str);
    if (!mimeType.isValid()) {
        return false;
    }
    static const char* const essences[] = { "application/ecmascript",
                                            "application/javascript",
                                            "application/x-ecmascript",
                                            "application/x-javascript",
                                            "text/ecmascript",
                                            "text/javascript",
                                            "text/javascript1.0",
                                            "text/javascript1.1",
                                            "text/javascript1.2",
                                            "text/javascript1.3",
                                            "text/javascript1.4",
                                            "text/javascript1.5",
                                            "text/jscript",
                                            "text/livescript",
                                            "text/x-ecmascript",
                                            "text/x-javascript" };
    String* essence = mimeType.stringWithoutParameter();
    for (const char* candidate : essences) {
        if (essence->equalsIgnoreCase(candidate, strlen(candidate))) {
            return true;
        }
    }
    return false;
}

MimeType MimeType::parseFromString(String* str)
{
    MimeType invalid, result;

    // Parsing a MIME type
    // https://mimesniff.spec.whatwg.org/#parse-a-mime-type
    if (str->length() < 1) {
        return invalid;
    }

    String* seq1 = str->toLower()->trim();
    size_t size1 = seq1->length();
    size_t s1 = seq1->indexOf('/');

    // Check "type" part
    if (size1 < 1 || s1 == SIZE_MAX || !(s1 > 0 && s1 < size1 - 1)) {
        return invalid;
    }
    for (size_t p = 0; p < s1; p++) {
        if ((int)(seq1->charAt(p)) > 127) {
            return invalid;
        }
    }
    result.setType(seq1->substring(0, s1));

    // Check "subType" part
    // TODO
    String* seq2 = seq1->substring(s1 + 1, size1 - s1 - 1);
    String* seq3 = String::emptyString;
    size_t size2 = seq2->length();
    size_t s2 = seq2->indexOf(';');
    if (s2 == SIZE_MAX) {
        s2 = size2;
    } else {
        seq3 = seq2->substring(s2 + 1, size2 - s2 - 1);
    }
    for (size_t p = 0; p < s2; p++) {
        if ((int)(seq2->charAt(p)) > 127) {
            return invalid;
        }
        if (String::isSpaceOrNewline(seq2->charAt(p))) {
            s2 = p;
            break;
        }
    }
    result.setSubtype(seq2->substring(0, s2));

    // Check "parameter" part
    // TODO
    size_t size3 = seq3->length();
    for (size_t p = 0; p < size3; p++) {
        if ((int)(seq3->charAt(p)) > 127) {
            return invalid;
        }
    }
    result.setParameter(seq3);
    return result;
}
} // namespace Starfish
