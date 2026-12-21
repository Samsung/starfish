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
#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#endif
#include "core/dom/ExecutionContext.h"
#include "core/util/TextConverter.h"
#include "platform/loader/ResourceURL.h"
#include "core/xml/FormData.h"

#define MAX_PORT_NUMBER 65535

namespace Starfish {

static void toHexAndAppend(StringBuilder& builder, char32_t ch)
{
    unsigned char dig1 = (ch & 0xF0) >> 4;
    unsigned char dig2 = (ch & 0x0F);

    char ch1 = (dig1 <= 9) ? dig1 + '0' : dig1 - 10 + 'A';
    char ch2 = (dig2 <= 9) ? dig2 + '0' : dig2 - 10 + 'A';

    builder.appendChar('%');
    builder.appendChar(ch1);
    builder.appendChar(ch2);
}

inline static bool isDecimalDigit(char32_t ch)
{
    return ('0' <= ch && ch <= '9');
}

inline static bool isHexadecimalDigit(char32_t ch)
{
    return isDecimalDigit(ch) || ('A' <= ch && ch <= 'F') ||
           ('a' <= ch && ch <= 'f');
}

static bool isFormUrlEncodingExceptional(char32_t c)
{
    return isASCIILower(c) || isASCIIUpper(c) || isASCIIDigit(c) ||
           (c == '*') || (c == '-') || (c == '.') || (c == '_');
}

static bool isURIReserved(char32_t c)
{
    // RFC 3986 section 2.2 Reserved Characters (January 2005)
    return (c == ':') || (c == '/') || (c == '?') || (c == '#') || (c == '[') ||
           (c == ']') || (c == '@') || (c == '!') || (c == '$') || (c == '&') ||
           (c == '\'') || (c == '(') || (c == ')') || (c == '*') ||
           (c == '+') || (c == ',') || (c == ';') || (c == '=');
}

static bool isURIUnreserved(char32_t c)
{
    // RFC 3986 section 2.3 Unreserved Characters (January 2005)
    return isASCIILower(c) || isASCIIUpper(c) || isASCIIDigit(c) ||
           (c == '-') || (c == '.') || (c == '_') || (c == '~');
}

String* ResourceURL::createPercentEncodingString(String* src, bool forForm)
{
    STARFISH_ASSERT(src != nullptr);
    StringBufferAccessData dat = src->bufferAccessData();

    bool needsEncoding = false;
    for (size_t i = 0; i < dat.length; i++) {
        char32_t ch32 = dat.charAt(i);
        bool urlEncoded = false;
        if (forForm) {
            if (ch32 == U' ') {
                needsEncoding = true;
                break;
            } else if (isFormUrlEncodingExceptional(ch32)) {
                urlEncoded = true;
            }
        } else {
            if (isURIReserved(ch32) || isURIUnreserved(ch32) || ch32 == U'%') {
                urlEncoded = true;
            } else {
                // needs encoding
            }
        }
        if (!urlEncoded) {
            needsEncoding = true;
            break;
        }
    }

    if (!needsEncoding) {
        return src;
    }

    // The form percent-encode set includes NUL, even at the end of a value.
    // https://url.spec.whatwg.org/#concept-urlencoded-serializer
    size_t length = dat.length;
    while (!forForm && length && dat.charAt(length - 1) == 0) {
        --length;
    }

    StringBuilder encoded;
    for (size_t i = 0; i < length; i++) {
        char32_t ch32 = dat.charAt(i);
        bool urlEncoded = false;
        if (forForm) {
            if (ch32 == U' ') {
                encoded.appendChar('+');
                urlEncoded = true;
            } else if (isFormUrlEncodingExceptional(ch32)) {
                encoded.appendChar(ch32);
                urlEncoded = true;
            }
        } else {
            if (isURIReserved(ch32) || isURIUnreserved(ch32) || ch32 == U'%') {
                encoded.appendChar(ch32);
                urlEncoded = true;
            }
        }

        if (!urlEncoded) {
            // https://tools.ietf.org/html/rfc3629#section-3
            if (ch32 <= 0x007F) {
                if (!forForm && ch32 == '\\') {
                    encoded.appendChar('/');
                } else {
                    toHexAndAppend(encoded, ch32);
                }
            } else if (0x0080 <= ch32 && ch32 <= 0x07FF) {
                toHexAndAppend(encoded, 0x00C0 + (ch32 & 0x07C0) / 0x0040);
                toHexAndAppend(encoded, 0x0080 + (ch32 & 0x003F));
            } else if (0x0800 <= ch32 && ch32 <= 0xFFFF) {
                toHexAndAppend(encoded, 0x00E0 + (ch32 & 0xF000) / 0x1000);
                toHexAndAppend(encoded, 0x0080 + (ch32 & 0x0FC0) / 0x0040);
                toHexAndAppend(encoded, 0x0080 + (ch32 & 0x003F));
            } else if (0x10000 <= ch32 && ch32 <= 0x10FFFF) {
                toHexAndAppend(encoded, 0x00F0 + (ch32 & 0x1C0000) / 0x40000);
                toHexAndAppend(encoded, 0x0080 + (ch32 & 0x3F000) / 0x1000);
                toHexAndAppend(encoded, 0x0080 + (ch32 & 0x0FC0) / 0x0040);
                toHexAndAppend(encoded, 0x0080 + (ch32 & 0x003F));
            } else {
                STARFISH_LOG_INFO(
                    "Got invalid unicode while convert to "
                    "PercentEncoding(URI Encoding). Ignore it");
            }
        }
    }
    return encoded.finalize();
}

static bool twoCharToHex(char32_t ch1, char32_t ch2, unsigned char* res)
{
    STARFISH_ASSERT(res != nullptr);
    if (!isHexadecimalDigit(ch1) || !isHexadecimalDigit(ch2)) {
        return false;
    }
    *res = (((ch1 & 0x10) ? (ch1 & 0xf) : ((ch1 & 0xf) + 9)) << 4) |
           ((ch2 & 0x10) ? (ch2 & 0xf) : ((ch2 & 0xf) + 9));
    return true;
}

// https://encoding.spec.whatwg.org/#utf-8-decode-without-bom, with the
// UTF-8 decoder in replacement error mode.
static String* decodeUTF8WithoutBOM(const std::string& bytes)
{
    StringBuilder out;
    char32_t codePoint = 0;
    unsigned needed = 0;
    unsigned seen = 0;
    unsigned char lower = 0x80;
    unsigned char upper = 0xBF;
    for (size_t i = 0; i < bytes.size(); i++) {
        unsigned char byte = bytes[i];
        if (!needed) {
            if (byte <= 0x7F) {
                out.appendChar((char32_t)byte);
            } else if (byte >= 0xC2 && byte <= 0xDF) {
                needed = 1;
                codePoint = byte & 0x1F;
            } else if (byte >= 0xE0 && byte <= 0xEF) {
                lower = byte == 0xE0 ? 0xA0 : 0x80;
                upper = byte == 0xED ? 0x9F : 0xBF;
                needed = 2;
                codePoint = byte & 0xF;
            } else if (byte >= 0xF0 && byte <= 0xF4) {
                lower = byte == 0xF0 ? 0x90 : 0x80;
                upper = byte == 0xF4 ? 0x8F : 0xBF;
                needed = 3;
                codePoint = byte & 0x7;
            } else {
                out.appendChar((char32_t)0xFFFD);
            }
            continue;
        }
        if (byte < lower || byte > upper) {
            // Not a continuation byte: emit U+FFFD and process it again.
            needed = seen = 0;
            lower = 0x80;
            upper = 0xBF;
            out.appendChar((char32_t)0xFFFD);
            i--;
            continue;
        }
        lower = 0x80;
        upper = 0xBF;
        codePoint = (codePoint << 6) | (byte & 0x3F);
        if (++seen == needed) {
            out.appendChar(codePoint);
            needed = seen = 0;
        }
    }
    if (needed) {
        out.appendChar((char32_t)0xFFFD);
    }
    return out.finalize();
}

// https://url.spec.whatwg.org/#percent-decode, then UTF-8 decode without BOM
// as the application/x-www-form-urlencoded parser does. fromForm also maps
// '+' to a space, before decoding as that parser orders it.
String* ResourceURL::createPercentDecodingString(const std::string& src,
                                                 bool fromForm)
{
    std::string bytes;
    bytes.reserve(src.size());
    for (size_t i = 0; i < src.size(); i++) {
        unsigned char byte = 0;
        if (src[i] == '%' && i + 2 < src.size() &&
            twoCharToHex((unsigned char)src[i + 1], (unsigned char)src[i + 2],
                         &byte)) {
            bytes.push_back(byte);
            i += 2;
        } else {
            bytes.push_back(fromForm && src[i] == '+' ? ' ' : src[i]);
        }
    }
    return decodeUTF8WithoutBOM(bytes);
}

ResourceURL::ResourceURL(String* url)
    : ResourceURL(url, String::emptyString)
{
    STARFISH_ASSERT(url != nullptr);
}

static size_t schemeDelimiter(String* input)
{
    if (input->isEmpty() || !isASCIIAlpha(input->charAt(0))) {
        return SIZE_MAX;
    }
    for (size_t i = 1; i < input->length(); ++i) {
        char32_t c = input->charAt(i);
        if (c == ':') {
            return i;
        }
        if (!isASCIIAlpha(c) && !isASCIIDigit(c) && c != '+' && c != '-' &&
            c != '.') {
            break;
        }
    }
    return SIZE_MAX;
}

static bool usesLegacyQueryEncoding(String* input, String* baseURL)
{
    // A relative reference inherits its base scheme. Only special schemes
    // other than ws and wss use the document encoding for their query.
    // https://url.spec.whatwg.org/#query-state
    String* schemeSource = schemeDelimiter(input) != SIZE_MAX ? input : baseURL;
    return schemeSource->startsWith("http:", false) ||
           schemeSource->startsWith("https:", false) ||
           schemeSource->startsWith("file:", false) ||
           schemeSource->startsWith("ftp:", false);
}

static String* encodeURLString(String* url, String* baseURL,
                               Optional<String*> documentEncoding)
{
    // Other legacy document encodings currently use the UTF-8 URL path.
    if (!documentEncoding) {
        return ResourceURL::createPercentEncodingString(url, false);
    }
    size_t query = url->find("?");
    size_t fragment = std::min(url->find("#"), url->length());
    if (query >= fragment) {
        return ResourceURL::createPercentEncodingString(url, false);
    }
    auto page = windowsCodePageForLabel(documentEncoding.value());
    if (!page || !usesLegacyQueryEncoding(url, baseURL)) {
        return ResourceURL::createPercentEncodingString(url, false);
    }

    StringBuilder result;
    result.appendString(ResourceURL::createPercentEncodingString(
        url->substring(0, query + 1), false));
    for (size_t i = query + 1; i < fragment; ++i) {
        char32_t scalar = url->charAt(i);
        if (scalar == '\t' || scalar == '\r' || scalar == '\n') {
            continue;
        }
        auto byte = encodeWindowsCodePoint(page.value(), scalar);
        if (!byte) {
            // The URL encoder emits a percent-encoded decimal character
            // reference for an unrepresentable scalar.
            // https://url.spec.whatwg.org/#string-percent-encode-after-encoding
            result.appendString("%26%23");
            result.appendString(String::fromInt(scalar));
            result.appendString("%3B");
        } else if (byte.value() <= 0x20 || byte.value() >= 0x7F ||
                   byte.value() == '"' || byte.value() == '#' ||
                   byte.value() == '<' || byte.value() == '>' ||
                   byte.value() == '\'') {
            toHexAndAppend(result, byte.value());
        } else {
            result.appendChar(static_cast<char>(byte.value()));
        }
    }
    if (fragment < url->length()) {
        result.appendString(ResourceURL::createPercentEncodingString(
            url->substring(fragment, url->length() - fragment), false));
    }
    return result.finalize();
}

ResourceURL::ResourceURL(String* url, String* baseURL)
    : ResourceURL(url, baseURL, {})
{
}

ResourceURL::ResourceURL(String* url, String* baseURL,
                         Optional<String*> documentEncoding)
    : m_baseURL(baseURL)
{
    STARFISH_ASSERT(url != nullptr);
    STARFISH_ASSERT(baseURL != nullptr);

    if (m_baseURL->isStringView()) {
        m_baseURL = String::fromStringView(m_baseURL);
    }

    // The basic URL parser strips leading and trailing C0 controls and space.
    // https://url.spec.whatwg.org/#concept-basic-url-parser
    size_t start = 0;
    size_t end = url->length();
    while (start < end && url->charAt(start) <= 0x20) {
        ++start;
    }
    while (end > start && url->charAt(end - 1) <= 0x20) {
        --end;
    }
    if (start || end != url->length()) {
        url = url->substring(start, end - start);
    }

    url = encodeURLString(url, baseURL, documentEncoding);
    m_string = url;

    if (m_string->isStringView()) {
        m_string = String::fromStringView(m_string);
    }

    m_protocolEnd = m_usernameStart = m_usernameEnd = m_passwordEnd =
        m_hostEnd = m_portEnd = m_pathEnd = m_searchEnd = m_hashEnd = 0;
    m_isValid = false;

    parseURLString(baseURL, url);
}

void* ResourceURL::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(ResourceURL));
    bool& typeInited = GCDescriptorCache<ResourceURL>::inited;
    GC_descr& descr = GCDescriptorCache<ResourceURL>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(ResourceURL)] = { 0 };
        fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(ResourceURL));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

void ResourceURL::fillGCDescriptor(GC_word* desc)
{
    STARFISH_ASSERT(desc != nullptr);

    GC_set_bit(desc, GC_WORD_OFFSET(ResourceURL, m_string));
    GC_set_bit(desc, GC_WORD_OFFSET(ResourceURL, m_urlString));
    GC_set_bit(desc, GC_WORD_OFFSET(ResourceURL, m_baseURL));
}

Optional<ResourceURL*> ResourceURL::parseModuleSpecifier(String* specifier,
                                                         String* base)
{
    const bool relative = specifier->startsWith("/") ||
                          specifier->startsWith("./") ||
                          specifier->startsWith("../");
    if (!relative && schemeDelimiter(specifier) == SIZE_MAX) {
        return nullptr;
    }
    auto* url = relative ? new ResourceURL(specifier, base)
                         : new ResourceURL(specifier);
    return url->isValid() ? Optional<ResourceURL*>(url) : nullptr;
}

bool ResourceURL::isValidURL(String* url)
{
    STARFISH_ASSERT(url != nullptr);

    // TODO: checking for the validity of a url requires a regexp check.
    // For the time being, we check for valid characters only. A blob: URL
    // has no "//" (https://w3c.github.io/FileAPI/#url).
    if (!(url->startsWith("http://", false) ||
          url->startsWith("https://", false) ||
          url->startsWith("file://", false) ||
          url->startsWith("blob:", false) || url->startsWith("data:", false) ||
          url->startsWith("about:", false) ||
          url->startsWith("javascript:", false) ||
          url->startsWith("ws://", false) ||
          url->startsWith("wss://", false))) {
        return false;
    }

    for (size_t i = 0; i < url->length(); i++) {
        if ('A' <= url->charAt(i) && url->charAt(i) <= 'Z') {
            continue;
        } else if ('a' <= url->charAt(i) && url->charAt(i) <= 'z') {
            continue;
        } else if ('0' <= url->charAt(i) && url->charAt(i) <= '9') {
            continue;
        }
        switch (url->charAt(i)) {
        case '-':
        case '.':
        case '_':
        case '~':
        case ':':
        case '/':
        case '?':
        case '#':
        case '[':
        case ']':
        case '@':
        case '!':
        case '$':
        case '&':
        case '\'':
        case '(':
        case ')':
        case '*':
        case '+':
        case ',':
        case ';':
        case '=':
        case '`':
        case '%':
            continue;
        default:
            return false;
        }
    }
    return true;
}

static String* removingDots(String* origPath)
{
    STARFISH_ASSERT(origPath != nullptr);

    StringBufferAccessData str = origPath->bufferAccessData();
    size_t pos = 0;
    size_t pathLen = str.length;
    bool removed = false;

    STARFISH_ASSERT(str[pos] == '/');

    pos++;

    while (pos < pathLen) {
        if (str[pos + 0] == '.' && str[pos - 1] == '/') {
            if (pos + 1 == pathLen || str[pos + 1] == '/') {
                removed = true;
                break;
            } else if (str[pos + 1] == '.' &&
                       (pos + 2 == pathLen || str[pos + 2] == '/')) {
                removed = true;
                break;
            }
        }
        pos++;
    }

    if (!removed) {
        return origPath;
    }

    {
        UTF8StringDataNonGCStd str = origPath->toUTF8NonGCString();
        UTF8StringDataNonGCStd dst = origPath->toUTF8NonGCString();
        size_t pos = 0;
        size_t dstPos = 0;
        size_t pathLen = str.length();

        STARFISH_ASSERT(str[pos] == '/');

        pos++;
        dstPos++;

        while (pos < pathLen) {
            if (str[pos + 0] == '.' && str[pos - 1] == '/') {
                if (pos + 1 == pathLen || str[pos + 1] == '/') {
                    pos += 2;
                    continue;
                } else if (str[pos + 1] == '.' &&
                           (pos + 2 == pathLen || str[pos + 2] == '/')) {
                    pos += 3;
                    if (dstPos > 1) {
                        dstPos--;
                    }
                    while (dstPos > 0 && dst[dstPos - 1] != '/') {
                        dstPos--;
                    }
                    continue;
                }
            }
            dst[dstPos] = str[pos];
            pos++;
            dstPos++;
        }

        return String::fromUTF8(dst.data(), dstPos);
    }
}

void ResourceURL::resolvePositions()
{
    size_t pos = m_urlString->find(":");
    if (pos == SIZE_MAX) {
        return;
    }

    m_protocolEnd = pos + 1;

    bool hierarchical = m_urlString->charAt(m_protocolEnd) == '/';
    bool hasSecondSlash =
        hierarchical && m_urlString->charAt(m_protocolEnd + 1) == '/';

    // username & password
    m_usernameStart = m_protocolEnd;
    if (hierarchical) {
        m_usernameStart++;
        if (hasSecondSlash) {
            m_usernameStart++;
            if (m_protocol != FILE_PROTOCOL) {
                while (m_urlString->charAt(m_usernameStart) == '/') {
                    m_usernameStart++;
                }
            }
        }
    }

    m_usernameEnd = m_passwordEnd = m_usernameStart;

    // host: the authority ends at the first "/", "?" or "#", so a "/" inside
    // the query or fragment does not start the path.
    pos = m_urlString->find("/", 1, m_usernameStart);
    size_t queryOrFragmentStart =
        std::min(m_urlString->find("?", 1, m_usernameStart),
                 m_urlString->find("#", 1, m_usernameStart));
    if (pos != SIZE_MAX && pos < queryOrFragmentStart) {
        m_hostEnd = m_portEnd = pos;

        size_t pos2 = m_urlString->find("?", 1, pos);
        // A "?" inside the fragment does not start a query.
        if (pos2 != SIZE_MAX && pos2 < m_urlString->find("#", 1, pos)) {
            m_pathEnd = pos2;
            size_t pos3 = m_urlString->find("#", 1, pos);
            if (pos3 != SIZE_MAX) {
                m_searchEnd = pos3;
                if (m_searchEnd < m_pathEnd) {
                    m_searchEnd = m_pathEnd;
                }
                m_hashEnd = m_urlString->length();
            } else {
                m_searchEnd = m_hashEnd = m_urlString->length();
            }
        } else {
            size_t pos3 = m_urlString->find("#", 1, pos);
            if (pos3 != SIZE_MAX) {
                m_pathEnd = m_searchEnd = pos3;
                m_hashEnd = m_urlString->length();
            } else {
                m_pathEnd = m_searchEnd = m_hashEnd = m_urlString->length();
            }
        }
    } else {
        size_t pos2 = m_urlString->find("?");
        // A "?" inside the fragment does not start a query.
        if (pos2 != SIZE_MAX && pos2 < m_urlString->find("#")) {
            m_hostEnd = m_portEnd = m_pathEnd = pos2;
            size_t pos3 = m_urlString->find("#", 1, pos2);
            if (pos3 != SIZE_MAX) {
                m_searchEnd = pos3;
                m_hashEnd = m_urlString->length();
            } else {
                m_searchEnd = m_hashEnd = m_urlString->length();
            }
        } else {
            size_t pos3 = m_urlString->find("#");
            if (pos3 != SIZE_MAX) {
                m_hostEnd = m_portEnd = m_pathEnd = m_searchEnd = pos3;
                m_hashEnd = m_urlString->length();
            } else {
                m_hostEnd = m_portEnd = m_pathEnd = m_searchEnd = m_hashEnd =
                    m_urlString->length();
            }
        }
    }

    // username & password & port. The host begins after the LAST '@' in the
    // authority, and the port ':' must be outside any IPv6 literal. Splitting
    // at the first '@'/':' let http://u@host:p@evil/ parse with hostname
    // "host", so a secure page bypassed the host-based mixed-content check
    // while libcurl connected to evil.
    // https://url.spec.whatwg.org/#authority-state
    size_t authorityEnd = m_hostEnd;
    // Where to look for the port ':', skipping a bracketed IPv6 literal.
    auto portSearchStart = [&](size_t hostStart) -> size_t {
        if (hostStart < authorityEnd && m_urlString->charAt(hostStart) == '[') {
            size_t rb = m_urlString->find("]", 1, hostStart);
            if (rb != SIZE_MAX && rb < authorityEnd) {
                return rb + 1;
            }
        }
        return hostStart;
    };
    pos = (authorityEnd > m_usernameStart)
              ? m_urlString->rfind("@", 1, authorityEnd - 1)
              : SIZE_MAX;
    if (pos != SIZE_MAX && m_usernameStart <= pos && pos < authorityEnd) {
        m_usernameEnd = m_passwordEnd = pos;

        // ':' for username/password separator, before the '@'
        pos = m_urlString->find(":", 1, m_usernameStart);
        if (pos != SIZE_MAX && pos < m_usernameEnd) {
            m_usernameEnd = pos;
        }
        // ':' for port, after the host (which starts past the last '@')
        pos = m_urlString->find(":", 1, portSearchStart(m_passwordEnd + 1));
        if (pos != SIZE_MAX && m_passwordEnd < pos && pos < m_hostEnd) {
            m_hostEnd = pos;
        }
    } else { // no username & password
        pos = m_urlString->find(":", 1, portSearchStart(m_passwordEnd));
        if (pos != SIZE_MAX && pos < m_hostEnd) {
            m_hostEnd = pos;
        }
    }

    if (!hierarchical || m_protocol == BLOB_PROTOCOL ||
        m_protocol == DATA_PROTOCOL) {
        m_usernameEnd = m_usernameStart;
        m_passwordEnd = m_usernameEnd;
        m_hostEnd = m_passwordEnd;
        m_portEnd = m_hostEnd;
    }

    STARFISH_ASSERT(m_protocolEnd);
    STARFISH_ASSERT(m_usernameStart);
    STARFISH_ASSERT(m_usernameEnd);
    STARFISH_ASSERT(m_passwordEnd);
    STARFISH_ASSERT(m_hostEnd);
    STARFISH_ASSERT(m_portEnd);
    STARFISH_ASSERT(m_pathEnd);
    STARFISH_ASSERT(m_searchEnd);
    STARFISH_ASSERT(m_hashEnd);
}

void ResourceURL::parseURLString(String* baseURL, String* url)
{
    STARFISH_ASSERT(baseURL != nullptr);
    STARFISH_ASSERT(url != nullptr);

    m_isValid = true;

    bool isBaseUrlValid = true;
    auto delimiter = schemeDelimiter(url);
    bool isAbsolute = delimiter != SIZE_MAX;

    if (isAbsolute) {
        auto* scheme = url->substring(0, delimiter + 1)->toASCIILower();
        auto* rest =
            url->substring(delimiter + 1, url->length() - delimiter - 1);
        bool network = scheme->equals("http:") || scheme->equals("https:") ||
                       scheme->equals("ftp:") || scheme->equals("ws:") ||
                       scheme->equals("wss:");
        if (network && !rest->startsWith("//") &&
            baseURL->startsWith(scheme, false)) {
            // https://url.spec.whatwg.org/#special-relative-or-authority-state
            url = rest;
            isAbsolute = false;
        } else if (network) {
            size_t authority = 0;
            while (authority < rest->length() &&
                   rest->charAt(authority) == '/') {
                ++authority;
            }
            url = scheme->concat(String::createASCIIString("//"))
                      ->concat(rest->substring(authority,
                                               rest->length() - authority));
        } else if (scheme->equals("file:") && !rest->startsWith("//") &&
                   baseURL->isEmpty()) {
            auto* slashes = rest->startsWith("/")
                                ? String::createASCIIString("//")
                                : String::createASCIIString("///");
            url = scheme->concat(slashes)->concat(rest);
        } else {
            url = scheme->concat(rest);
        }
    }
    // An input with a scheme ignores the base, and a fragment-only input is
    // the one relative input an opaque-path base (data:, about:, blob:, ...)
    // accepts. https://url.spec.whatwg.org/#no-scheme-state
    bool needsHierarchicalBase = !isAbsolute && !url->startsWith("#");

    if (baseURL->equals(String::emptyString)) {
        if (!isAbsolute) {
            url = String::createASCIIString("about:blank");
            isAbsolute = true;
        }
        STARFISH_ASSERT(isAbsolute);
    } else {
        // if the given baseURL isn't a special scheme it can't be a base url.
        if (!baseURL->startsWith("file:", false) &&
            !baseURL->startsWith("http:", false) &&
            !baseURL->startsWith("https:", false)) {
            isBaseUrlValid = false;
        }
    }

    if (url->startsWith("//")) {
        isAbsolute = true;
        STARFISH_ASSERT(baseURL->length());
        size_t idx = baseURL->indexOf(':');
        url = baseURL->substring(0, idx + 1)->concat(url);
    }

    if (url->startsWith("/")) {
        isAbsolute = true;
        if (baseURL->startsWith("file://", false)) {
            url = String::createASCIIString("file://")->concat(url);
        } else if (isBaseUrlValid) {
            size_t pos = baseURL->find("://");
            STARFISH_ASSERT(pos != SIZE_MAX);
            size_t authorityStart = pos + 3;
            // A root-relative URL keeps only the base authority (URL spec).
            size_t authorityEnd =
                std::min({ baseURL->find("/", 1, authorityStart),
                           baseURL->find("?", 1, authorityStart),
                           baseURL->find("#", 1, authorityStart) });
            if (authorityEnd != SIZE_MAX) {
                baseURL = baseURL->substring(0, authorityEnd);
            }
            url = baseURL->concat(url);
        }
    }

    if (!isAbsolute) {
        // The base's query and fragment are not part of its path.
        // https://url.spec.whatwg.org/#relative-state
        size_t hashPos = baseURL->find("#");
        String* baseWithoutFragment =
            hashPos == SIZE_MAX ? baseURL : baseURL->substring(0, hashPos);
        if (url->startsWith("#")) {
            url = baseWithoutFragment->concat(url);
        } else if (isBaseUrlValid) {
            STARFISH_ASSERT(baseURL->contains("://"));
            size_t queryPos = baseWithoutFragment->find("?");
            String* basePath =
                queryPos == SIZE_MAX
                    ? baseWithoutFragment
                    : baseWithoutFragment->substring(0, queryPos);
            if (url->isEmpty()) {
                url = baseWithoutFragment;
            } else if (url->startsWith("?")) {
                url = basePath->concat(url);
            } else {
                if (url->startsWith("./")) {
                    url = url->substring(2, url->length() - 2);
                }
                size_t authorityStart = basePath->find("://") + 3;
                if (basePath->find("/", 1, authorityStart) != SIZE_MAX) {
                    basePath =
                        basePath->substring(0, basePath->lastIndexOf('/'));
                }
                // Dot segments are removed from the path below.
                url = basePath->concat(String::createASCIIString("/"))
                          ->concat(url);
            }
        }
    }

    m_urlString = url;
    if (m_urlString->isStringView()) {
        m_urlString = String::fromStringView(m_urlString);
    }

    m_baseURL = baseURL;

    // protocol
    if (m_urlString->startsWith("file:", false)) {
        m_protocol = FILE_PROTOCOL;
    } else if (m_urlString->startsWith("https:", false)) {
        m_protocol = HTTPS_PROTOCOL;
    } else if (m_urlString->startsWith("http:", false)) {
        m_protocol = HTTP_PROTOCOL;
    } else if (m_urlString->startsWith("blob:", false)) {
        m_protocol = BLOB_PROTOCOL;
    } else if (m_urlString->startsWith("data:", false)) {
        m_protocol = DATA_PROTOCOL;
    } else if (m_urlString->startsWith("about:", false)) {
        m_protocol = ABOUT_PROTOCOL;
    } else if (m_urlString->startsWith("javascript:", false)) {
        m_protocol = JAVASCRIPT_PROTOCOL;
    } else if (m_urlString->startsWith("wss:", false)) {
        m_protocol = WSS_PROTOCOL;
    } else if (m_urlString->startsWith("ws:", false)) {
        m_protocol = WS_PROTOCOL;
    } else {
        m_protocol = UNKNOWN;
    }

    resolvePositions();

    // The URL Standard stores a lowercase scheme and ASCII domain for
    // network URLs. Fold only those components so credentials and path data
    // retain their original spelling. https://url.spec.whatwg.org/#host-parsing
    if (isHTTPFamilyURL() || isWSURL() || isWSSURL() ||
        m_urlString->startsWith("ftp:")) {
        size_t hostStart = m_passwordEnd == m_usernameStart ? m_passwordEnd
                                                            : m_passwordEnd + 1;
        auto* host = hostname();
        auto* normalized = host;
        if (host->startsWith("[") && host->endsWith("]")) {
            struct in6_addr address;
            auto text =
                host->substring(1, host->length() - 2)->toUTF8NonGCString();
            m_isValid = inet_pton(AF_INET6, text.c_str(), &address) == 1;
        } else {
            if (host->contains("%")) {
                normalized = createPercentDecodingString(
                    host->toUTF8NonGCString(), false);
            }
            m_isValid = !normalized->isEmpty();
            for (size_t i = 0; i < normalized->length(); ++i) {
                auto c = normalized->charAt(i);
                if (c <= 0x20 || c == 0x7F || c == '#' || c == '%' ||
                    c == '/' || c == ':' || c == '<' || c == '>' || c == '?' ||
                    c == '@' || c == '[' || c == 0x5C || c == ']' || c == '^' ||
                    c == '|') {
                    m_isValid = false;
                    break;
                }
            }
        }
        if (!m_isValid) {
            return;
        }

        normalized = normalized->toASCIILower();
        bool emptyPath = m_pathEnd == m_portEnd;
        if (!normalized->equals(host) || emptyPath) {
            StringBuilder builder;
            builder.appendSubString(m_urlString, 0, hostStart);
            builder.appendString(normalized);
            builder.appendSubString(m_urlString, m_hostEnd, m_portEnd);
            if (emptyPath) {
                builder.appendChar('/');
            }
            builder.appendSubString(m_urlString, m_portEnd,
                                    m_urlString->length());
            m_urlString = builder.finalize();
            resolvePositions();
        }
    }

    // shortcut: data: and blob: keep "." and ".." segments, since
    // resolvePositions() gives them no path; upgrade when it does.
    if (m_protocol != BLOB_PROTOCOL && m_protocol != DATA_PROTOCOL &&
        m_urlString->charAt(m_protocolEnd) == '/') {
        String* origPath = pathname();
        String* newPath = removingDots(origPath);
        if (newPath != origPath) {
            // setPathname() returns a new ResourceURL, so rewrite this one in
            // place; otherwise trailing "." / ".." segments survive parsing.
            StringBuilder sb;
            sb.appendSubString(m_urlString, 0, m_portEnd);
            sb.appendString(newPath);
            sb.appendSubString(m_urlString, m_pathEnd, m_urlString->length());
            m_urlString = sb.finalize();
            resolvePositions();
        }
    }

    // TODO: need to check validity for other components (protocol, host,
    // etc)
    if (needsHierarchicalBase && !isBaseUrlValid) {
        m_isValid = false;
        return;
    }
    if (m_hostEnd == m_portEnd) {
        return;
    }
    m_isValid = isValidPort();
    if (!m_isValid || isFileURL() ||
        m_urlString->charAt(m_protocolEnd) != '/') {
        // A Windows drive letter in a file URL can look like a host with an
        // empty port. Keep its colon for the platform file loader.
        return;
    }

    // The URL parser stores a numeric port. An empty port or the scheme's
    // default port is absent, including when serializing an origin.
    // https://url.spec.whatwg.org/#port-state
    size_t firstDigit = m_hostEnd + 1;
    while (firstDigit + 1 < m_portEnd &&
           m_urlString->charAt(firstDigit) == '0') {
        ++firstDigit;
    }
    String* digits = m_urlString->substring(firstDigit, m_portEnd - firstDigit);
    bool omit =
        digits->isEmpty() || isDefaultPortForProtocol(digits, protocol());
    if (!omit && firstDigit == m_hostEnd + 1) {
        return;
    }

    StringBuilder builder;
    builder.appendSubString(m_urlString, 0, m_hostEnd);
    if (!omit) {
        builder.appendChar(':');
        builder.appendString(digits);
    }
    builder.appendSubString(m_urlString, m_portEnd, m_urlString->length());
    m_urlString = builder.finalize();
    resolvePositions();
}

bool ResourceURL::isValidPort()
{
    unsigned portNumber = 0;
    for (size_t i = m_hostEnd + 1; i < m_portEnd; ++i) {
        auto digit = m_urlString->charAt(i);
        if (!String::isASCIIDigit(digit)) {
            return false;
        }
        portNumber = portNumber * 10 + (digit - '0');
        if (portNumber > MAX_PORT_NUMBER) {
            return false;
        }
    }
    return true;
}

String* ResourceURL::mergeDocumentURIWithURIString(
    ExecutionContext* executionContext, String* url)
{
    STARFISH_ASSERT(executionContext != nullptr);
    STARFISH_ASSERT(url != nullptr);

    ResourceURL u(url, executionContext->baseURL()->baseURI());
    String* ret = u.href();
    return ret;
}

String* ResourceURL::mergeDocumentURIWithURIString(String* documentURI,
                                                   String* url)
{
    STARFISH_ASSERT(documentURI != nullptr);
    STARFISH_ASSERT(url != nullptr);

    ResourceURL u(url, documentURI);
    String* ret = u.href();
    return ret;
}

String* ResourceURL::baseURI() const
{
    if (m_protocol == Protocol::DATA_PROTOCOL ||
        m_protocol == Protocol::JAVASCRIPT_PROTOCOL ||
        m_protocol == Protocol::ABOUT_PROTOCOL) {
        return String::emptyString;
    }

    size_t pos = m_urlString->find("://");
    if (pos == SIZE_MAX) {
        // A URL with an opaque path, such as blob:null/<uuid> created by an
        // opaque origin, has no directory for relative URLs to resolve
        // against. https://url.spec.whatwg.org/#url-opaque-path
        return String::emptyString;
    }
    size_t pos2 = m_urlString->find("/", 1, pos + 3);
    if (pos2 != SIZE_MAX) {
        return m_urlString->substring(0, m_urlString->rfind("/", 1, m_pathEnd) +
                                             1);
    } else {
        return m_urlString;
    }
}

String* ResourceURL::serialize(bool excludeFragment)
{
    StringBuilder builder;
    // Let output be url’s scheme and U+003A (:) concatenated.
    String* protocolStr = protocol();
    builder.appendString(protocolStr);
    String* hostStr = host();
    if (!hostStr->isEmpty()) {
        // If url’s host is non-null:
        builder.appendString("//");
        // TODO: If url includes credentials, then:
        // Append url’s host, serialized, to output. If url’s port is non-null,
        // append U+003A (:) followed by url’s port, serialized, to output.
        builder.appendString(host());
    } else {
        // Otherwise, if url’s host is null and url’s scheme is "file", append
        // "//" to output.
        if (protocolStr->equals("file:")) {
            builder.appendString("//");
        }
    }
    // TODO : If url’s cannot-be-a-base-URL flag is set, append url’s path[0] to
    // output.
    // Otherwise, then for each string in url’s path, append U+002F (/) followed
    // by the string to output.
    String* pathStr = pathname();
    builder.appendString(pathStr);
    // If url’s query is non-null, append U+003F (?), followed by url’s query,
    // to output.
    String* searchStr = search();
    if (!searchStr->isEmpty()) {
        builder.appendString(searchStr);
    }
    // If the exclude fragment flag is unset and url’s fragment is non-null,
    // append U+0023 (#), followed by url’s fragment, to output.
    if (!excludeFragment) {
        String* fragmentStr = hash();
        if (!fragmentStr->isEmpty()) {
            builder.appendString(fragmentStr);
        }
    }
    return builder.finalize();
}

String* ResourceURL::urlStringWithoutSearchPart() const
{
    size_t idx = m_urlString->lastIndexOf('?');
    if (idx != SIZE_MAX) {
        return m_urlString->substring(0, idx);
    } else {
        return m_urlString;
    }
}

String* ResourceURL::getUrlPathString() const
{
    size_t search = m_urlString->indexOf('?');
    size_t hash = m_urlString->indexOf('#');
    size_t min = search > hash ? hash : search;

    if (min != SIZE_MAX) {
        return m_urlString->substring(0, min);
    } else {
        return m_urlString;
    }
}

String* ResourceURL::origin()
{
    if (m_protocol == FILE_PROTOCOL) {
        return m_urlString->substring(0, 7)->toASCIILower(); // "file://"
    }

    if (m_protocol == BLOB_PROTOCOL) {
        String* inner =
            m_urlString->substring(5, m_urlString->length() - 5); // "blob:"
        ResourceURL* innerURL = new ResourceURL(inner);
        if (innerURL->isHTTPFamilyURL()) {
            return innerURL->origin();
        }
    }

    if (m_protocol >= HTTP_PROTOCOL && m_protocol <= HTTPS_PROTOCOL) {
        if (!hostname()->isEmpty()) {
            return protocol()->concat("//")->concat(host());
        } else {
            return String::createASCIIString("null");
        }
    } else if (m_protocol >= WS_PROTOCOL && m_protocol <= WSS_PROTOCOL) {
        if (!hostname()->isEmpty()) {
            // A ws/wss URL has a tuple origin like any other special scheme,
            // so it serializes with the scheme, same as the http branch above.
            return protocol()->concat("//")->concat(host());
        } else {
            return String::createASCIIString("null");
        }
    } else if (m_protocol == UNKNOWN) {
        if (!protocol()->isEmpty()) {
            return protocol()->concat("//");
        } else if (m_baseURL) {
            return (new ResourceURL(m_baseURL))->origin();
        }
    }
    return String::createASCIIString("null");
}

String* ResourceURL::href()
{
    return m_urlString;
}

ResourceURL* ResourceURL::setHref(String* newHref)
{
    STARFISH_ASSERT(newHref != nullptr);
    return new ResourceURL(newHref);
}

String* ResourceURL::protocol()
{
    return m_urlString->substring(0, m_protocolEnd)->toASCIILower();
}

ResourceURL* ResourceURL::setProtocol(String* newProtocol)
{
    STARFISH_ASSERT(newProtocol != nullptr);
    STARFISH_ASSERT(newProtocol->length());
    size_t start = (*newProtocol)[newProtocol->length() - 1] == ':'
                       ? m_protocolEnd
                       : m_protocolEnd - 1;
    return new ResourceURL(newProtocol->concat(
        m_urlString->substring(start, m_urlString->length() - start)));
}

String* ResourceURL::username()
{
    return m_urlString->substring(m_usernameStart,
                                  m_usernameEnd - m_usernameStart);
}

// https://url.spec.whatwg.org/#userinfo-percent-encode-set
static String* percentEncodeUserinfo(String* value)
{
    static const char kHex[] = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : value->toUTF8NonGCString()) {
        if (c <= 0x20 || c >= 0x7F || strchr("\"#<>?^`{}/:;=@[\\]|", c)) {
            out += '%';
            out += kHex[c >> 4];
            out += kHex[c & 0xF];
        } else {
            out += c;
        }
    }
    return String::fromUTF8(out.data(), out.size());
}

ResourceURL* ResourceURL::setUsername(String* newUsername)
{
    STARFISH_ASSERT(newUsername != nullptr);
    return withCredentials(percentEncodeUserinfo(newUsername), password());
}

String* ResourceURL::password()
{
    if (m_passwordEnd != m_usernameEnd) {
        return m_urlString->substring(m_usernameEnd + 1,
                                      m_passwordEnd - m_usernameEnd - 1);
    } else {
        return String::emptyString;
    }
}

ResourceURL* ResourceURL::setPassword(String* newPassword)
{
    STARFISH_ASSERT(newPassword != nullptr);
    return withCredentials(username(), percentEncodeUserinfo(newPassword));
}

// The serializer writes "username[:password]@" only when one of them is not
// empty, and the password only when it is not empty.
// https://url.spec.whatwg.org/#concept-url-serializer
ResourceURL* ResourceURL::withCredentials(String* newUsername,
                                          String* newPassword)
{
    if (m_protocol < HTTP_PROTOCOL || m_protocol > HTTPS_PROTOCOL) {
        return new ResourceURL(m_urlString);
    }
    size_t hostStart = m_passwordEnd;
    if (hostStart < m_urlString->length() &&
        m_urlString->charAt(hostStart) == '@') {
        hostStart++;
    }
    StringBuilder builder;
    builder.appendString(m_urlString->substring(0, m_usernameStart));
    if (!newUsername->isEmpty() || !newPassword->isEmpty()) {
        builder.appendString(newUsername);
        if (!newPassword->isEmpty()) {
            builder.appendChar(':');
            builder.appendString(newPassword);
        }
        builder.appendChar('@');
    }
    builder.appendString(
        m_urlString->substring(hostStart, m_urlString->length() - hostStart));
    return new ResourceURL(builder.finalize());
}

String* ResourceURL::host()
{
    String* port = ResourceURL::port();
    String* hostname = ResourceURL::hostname();
    if (port != String::emptyString) {
        return hostname->concat(":")->concat(port);
    } else {
        return hostname;
    }
}

ResourceURL* ResourceURL::setHost(String* newHost)
{
    STARFISH_ASSERT(newHost != nullptr);

    if (newHost->isEmpty()) {
        return this;
    }
    size_t start =
        (m_passwordEnd == m_usernameStart) ? m_passwordEnd : m_passwordEnd + 1;
    StringBuilder builder;
    builder.appendString(m_urlString->substring(0, start));
    builder.appendString(newHost);
    size_t restPartStart =
        newHost->find(":") == SIZE_MAX ? m_hostEnd : m_portEnd;
    builder.appendString(m_urlString->substring(
        restPartStart, m_urlString->length() - restPartStart));
    return new ResourceURL(builder.finalize());
}

String* ResourceURL::hostname()
{
    size_t start =
        (m_passwordEnd == m_usernameStart) ? m_passwordEnd : m_passwordEnd + 1;
    return m_urlString->substring(start, m_hostEnd - start);
}

ResourceURL* ResourceURL::setHostname(String* newHostname)
{
    STARFISH_ASSERT(newHostname != nullptr);

    if (newHostname->isEmpty() || newHostname->find(":") != SIZE_MAX) {
        return this;
    }

    size_t start =
        (m_passwordEnd == m_usernameStart) ? m_passwordEnd : m_passwordEnd + 1;
    StringBuilder builder;
    builder.appendString(m_urlString->substring(0, start));
    builder.appendString(newHostname);
    size_t restPartStart = m_hostEnd != m_portEnd ? m_hostEnd : m_portEnd;
    builder.appendString(m_urlString->substring(
        restPartStart, m_urlString->length() - restPartStart));
    return new ResourceURL(builder.finalize());
}

String* ResourceURL::port()
{
    if (m_hostEnd != m_portEnd) {
        return m_urlString->substring(m_hostEnd + 1, m_portEnd - m_hostEnd - 1);
    } else {
        return String::emptyString;
    }
}

ResourceURL* ResourceURL::setPort(String* newPort)
{
    STARFISH_ASSERT(newPort != nullptr);

    if (m_protocol >= HTTP_PROTOCOL && m_protocol <= HTTPS_PROTOCOL) {
        StringBuilder builder;
        builder.appendString(m_urlString->substring(0, m_hostEnd));

        if (newPort->length()) {
            uint16_t port = String::parseInt(newPort);
            builder.appendChar(':');
            builder.appendString(String::fromInt(port));
        }

        builder.appendString(m_urlString->substring(
            m_portEnd, m_urlString->length() - m_portEnd));
        return new ResourceURL(builder.finalize());
    } else {
        return new ResourceURL(m_urlString);
    }
}

String* ResourceURL::pathname()
{
    if (m_portEnd != m_pathEnd) {
        return m_urlString->substring(m_portEnd, m_pathEnd - m_portEnd);
    } else {
        return String::createASCIIString("/");
    }
}

ResourceURL* ResourceURL::setPathname(String* newPath, bool needRemovingDots)
{
    STARFISH_ASSERT(newPath != nullptr);

    StringBuilder builder;
    builder.appendString(m_urlString->substring(0, m_portEnd));
    if (!newPath->length() || newPath->charAt(0) != '/') {
        newPath = String::createASCIIString("/")->concat(newPath);
    }
    if (needRemovingDots) {
        newPath = removingDots(newPath);
    }
    builder.appendString(newPath);
    return new ResourceURL(builder.finalize());
}

String* ResourceURL::search()
{
    if (m_pathEnd != m_searchEnd) {
        return m_urlString->substring(m_pathEnd, m_searchEnd - m_pathEnd);
    } else {
        return String::emptyString;
    }
}

ResourceURL* ResourceURL::setSearch(String* newSearch)
{
    STARFISH_ASSERT(newSearch != nullptr);

    StringBuilder builder;
    builder.appendString(m_urlString->substring(0, m_pathEnd));
    if (newSearch->length() && newSearch->charAt(0) != '?') {
        builder.appendChar('?');
    }
    builder.appendString(newSearch);
    builder.appendString(m_urlString->substring(
        m_searchEnd, m_urlString->length() - m_searchEnd));
    return new ResourceURL(builder.finalize());
}

String* ResourceURL::hash()
{
    if (m_searchEnd != m_hashEnd) {
        return m_urlString->substring(m_searchEnd, m_hashEnd - m_searchEnd);
    } else {
        return String::emptyString;
    }
}

StringView ResourceURL::lookupFragmentId()
{
    if (m_searchEnd == m_hashEnd) {
        return StringView();
    }

    size_t start = m_searchEnd;
    size_t len = m_hashEnd - m_searchEnd;

    if (m_urlString->charAt(start) == '#') {
        start++;
        len--;
    }

    if (len && m_urlString->charAt(start + len - 1) == ')') {
        len--;
    }

    return StringView(m_urlString, start, len + start);
}

String* ResourceURL::getFragmentIdValue()
{
    size_t start = 0, end = 0;
    String* hashStr = hash();
    if (hashStr->isStringView()) {
        end = hashStr->length();
        if (hashStr->startsWith("#", false)) {
            start = 1;
            end--;
        }
        if (hashStr->endsWith(")", false)) {
            end--;
        }
        return hashStr->substring(start, end);
    }
    return String::emptyString;
}

ResourceURL* ResourceURL::setHash(String* newHash)
{
    STARFISH_ASSERT(newHash != nullptr);

    StringBuilder builder;
    builder.appendString(m_urlString->substring(0, m_searchEnd));
    if (newHash->length() && newHash->charAt(0) != '#') {
        builder.appendChar('#');
    }
    builder.appendString(newHash);
    return new ResourceURL(builder.finalize());
}

bool ResourceURL::isDefaultPortForProtocol(String* port, String* protocol)
{
    STARFISH_ASSERT(port != nullptr);
    STARFISH_ASSERT(protocol != nullptr);

    if (protocol->isEmpty() || port->isEmpty()) {
        return false;
    }

    if (protocol->equalsIgnoreCase("http:") ||
        protocol->equalsIgnoreCase("ws:")) {
        return port->equals("80");
    } else if (protocol->equalsIgnoreCase("https:") ||
               protocol->equalsIgnoreCase("wss:")) {
        return port->equals("443");
    } else if (protocol->equalsIgnoreCase("ftp:")) {
        return port->equals("21");
    }

    return false;
}

DocumentURL::DocumentURL(String* url)
    : DocumentURL(url, nullptr)
{
}

DocumentURL::DocumentURL(String* url, NULLABLE FormSubmitData* formSubmitData)
    : ResourceURL(url)
    , m_formSubmitData(formSubmitData)
{
    STARFISH_ASSERT(url != nullptr);
}

DocumentURL::DocumentURL(ResourceURL* url)
    : DocumentURL(url, nullptr)
{
}

DocumentURL::DocumentURL(ResourceURL* url,
                         NULLABLE FormSubmitData* formSubmitData)
    : ResourceURL(*url)
    , m_formSubmitData(formSubmitData)
{
    STARFISH_ASSERT(url != nullptr);
}

void* DocumentURL::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(DocumentURL));
    bool& typeInited = GCDescriptorCache<DocumentURL>::inited;
    GC_descr& descr = GCDescriptorCache<DocumentURL>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(DocumentURL)] = { 0 };
        ResourceURL::fillGCDescriptor(desc);
        GC_set_bit(desc, GC_WORD_OFFSET(DocumentURL, m_formSubmitData));
        descr = GC_make_descriptor(desc, GC_WORD_LEN(DocumentURL));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

ReferrerURL::ReferrerURL(String* referrer)
    : ResourceURL(referrer)
    , m_policy(ReferrerPolicy::NoReferrer)
{
}

ReferrerURL::ReferrerURL(String* referrer, String* policy)
    : ReferrerURL(referrer)
{
    STARFISH_ASSERT(policy != nullptr);

    if (isHTTPFamilyURL() || isAboutURL()) {
        m_policy = ReferrerURL::policyFromString(policy);
    }
}

ReferrerURL::ReferrerURL(String* referrer, ReferrerPolicy policy)
    : ResourceURL(referrer)
    , m_policy(policy)
{
}

ReferrerURL::ReferrerURL(ResourceURL* referrer)
    : ResourceURL(*referrer)
    , m_policy(ReferrerPolicy::NoReferrer)
{
    STARFISH_ASSERT(referrer != nullptr);
}

ReferrerURL::ReferrerURL(ResourceURL* referrer, String* policy)
    : ReferrerURL(referrer)
{
    STARFISH_ASSERT(policy != nullptr);

    if (isHTTPFamilyURL() || isAboutURL()) {
        m_policy = ReferrerURL::policyFromString(policy);
    }
}

ReferrerURL::ReferrerURL(ResourceURL* referrer, ReferrerPolicy policy)
    : ResourceURL(*referrer)
    , m_policy(policy)
{
    STARFISH_ASSERT(referrer != nullptr);
}

void* ReferrerURL::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(ReferrerURL));
    bool& typeInited = GCDescriptorCache<ReferrerURL>::inited;
    GC_descr& descr = GCDescriptorCache<ReferrerURL>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(ReferrerURL)] = { 0 };
        ResourceURL::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(ReferrerURL));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

String* ReferrerURL::originForReferrer()
{
    return origin()->concat("/");
}

String* ReferrerURL::referrerString(ResourceURL* url)
{
    STARFISH_ASSERT(url != nullptr);
    STARFISH_ASSERT(url->isHTTPFamilyURL());

    if (!isHTTPFamilyURL() || hostname()->isEmpty()) {
        return String::emptyString;
    }

    // serialize(true) is the stripped URL: no credentials, no fragment.
    // https://w3c.github.io/webappsec-referrer-policy/#strip-url
    switch (m_policy) {
    case ReferrerPolicy::NoReferrer:
        return String::emptyString;
    case ReferrerPolicy::NoReferrerWhenDowngrade:
        if (protocolKind() == HTTPS_PROTOCOL &&
            url->protocolKind() == HTTP_PROTOCOL) {
            return String::emptyString;
        }
        return serialize(true);
    case ReferrerPolicy::Origin:
        return originForReferrer();
    case ReferrerPolicy::OriginWhenCrossOrigin:
        if (origin()->equalsIgnoreCase(url->origin())) {
            return serialize(true);
        }
        return originForReferrer();
    case ReferrerPolicy::SameOrigin:
        if (origin()->equalsIgnoreCase(url->origin())) {
            return serialize(true);
        }
        return String::emptyString;
    case ReferrerPolicy::StrictOrigin:
        if (protocolKind() == HTTPS_PROTOCOL) {
            if (url->protocolKind() == HTTPS_PROTOCOL) {
                return originForReferrer();
            } else {
                return String::emptyString;
            }
        }
        return originForReferrer();
    // The default policy is strict-origin-when-cross-origin.
    // https://w3c.github.io/webappsec-referrer-policy/#default-referrer-policy
    case ReferrerPolicy::Empty:
    case ReferrerPolicy::StrictOriginWhenCrossOrigin:
        if (origin()->equalsIgnoreCase(url->origin())) {
            return serialize(true);
        } else if (protocolKind() == HTTPS_PROTOCOL &&
                   url->protocolKind() == HTTP_PROTOCOL) {
            return String::emptyString;
        }
        return originForReferrer();
    case ReferrerPolicy::UnsafeUrl:
        return serialize(true);
    default:
        STARFISH_ASSERT_NOT_REACHED();
    }

    return nullptr;
}

String* ReferrerURL::referrerPolicyString()
{
    switch (m_policy) {
    case ReferrerPolicy::NoReferrer:
        return String::createASCIIString("no-referrer");
    case ReferrerPolicy::NoReferrerWhenDowngrade:
        return String::createASCIIString("no-referrer-when-downgrade");
    case ReferrerPolicy::Origin:
        return String::createASCIIString("origin");
    case ReferrerPolicy::OriginWhenCrossOrigin:
        return String::createASCIIString("origin-when-cross-origin");
    case ReferrerPolicy::SameOrigin:
        return String::createASCIIString("same-origin");
    case ReferrerPolicy::StrictOrigin:
        return String::createASCIIString("strict-origin");
    case ReferrerPolicy::StrictOriginWhenCrossOrigin:
        return String::createASCIIString("strict-origin-when-cross-origin");
    case ReferrerPolicy::UnsafeUrl:
        return String::createASCIIString("unsafe-url");
    case ReferrerPolicy::Empty:
        return String::createASCIIString("");
    default:
        break;
    }
    return String::createASCIIString("");
}

ReferrerPolicy ReferrerURL::policy()
{
    return m_policy;
}

void ReferrerURL::SetPolicy(ReferrerPolicy policy)
{
    m_policy = policy;
}

bool ReferrerURL::isValidPolicy(NULLABLE String* policy)
{
    if (policy->equalsIgnoreCase("no-referrer") ||
        policy->equalsIgnoreCase("no-referrer-when-downgrade") ||
        policy->equalsIgnoreCase("origin") ||
        policy->equalsIgnoreCase("origin-when-cross-origin") ||
        policy->equalsIgnoreCase("same-origin") ||
        policy->equalsIgnoreCase("strict-origin") ||
        policy->equalsIgnoreCase("strict-origin-when-cross-origin") ||
        policy->equalsIgnoreCase("unsafe-url")) {
        return true;
    }
    return false;
}

ReferrerPolicy ReferrerURL::policyFromString(String* policy)
{
    STARFISH_ASSERT(policy != nullptr);

    if (policy->equalsIgnoreCase("no-referrer")) {
        return ReferrerPolicy::NoReferrer;
    } else if (policy->isEmpty()) {
        return ReferrerPolicy::Empty;
    } else if (policy->equalsIgnoreCase("no-referrer-when-downgrade")) {
        return ReferrerPolicy::NoReferrerWhenDowngrade;
    } else if (policy->equalsIgnoreCase("origin")) {
        return ReferrerPolicy::Origin;
    } else if (policy->equalsIgnoreCase("origin-when-cross-origin")) {
        return ReferrerPolicy::OriginWhenCrossOrigin;
    } else if (policy->equalsIgnoreCase("same-origin")) {
        return ReferrerPolicy::SameOrigin;
    } else if (policy->equalsIgnoreCase("strict-origin")) {
        return ReferrerPolicy::StrictOrigin;
    } else if (policy->equalsIgnoreCase("strict-origin-when-cross-origin")) {
        return ReferrerPolicy::StrictOriginWhenCrossOrigin;
    } else if (policy->equalsIgnoreCase("unsafe-url")) {
        return ReferrerPolicy::UnsafeUrl;
    }
    // An unknown token leaves the policy as the empty string (the default).
    return ReferrerPolicy::Empty;
}
} // namespace Starfish
