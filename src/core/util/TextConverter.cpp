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
#include "TextConverter.h"

namespace Starfish {

// https://encoding.spec.whatwg.org/#names-and-labels
Optional<const char*> webEncodingName(String* label)
{
    size_t start = 0;
    size_t end = label->length();
    auto whitespace = [](char32_t c) {
        return c == ' ' || c == '\t' || c == '\n' || c == '\f' || c == '\r';
    };
    while (start < end && whitespace(label->charAt(start))) {
        ++start;
    }
    while (end > start && whitespace(label->charAt(end - 1))) {
        --end;
    }
    if (end - start != label->length()) {
        label = label->substring(start, end - start);
    }
    if (label->isEmpty() || !label->containsOnlyASCIIChars()) {
        return {};
    }
    // Keep aliases in read-only storage without a pointer per label.
    static constexpr struct {
        const char* name;
        const char* aliases;
    } encodings[] = {
        { "UTF-8",
          "unicode-1-1-utf-8 unicode11utf8 unicode20utf8 utf8 "
          "x-unicode20utf8" },
        { "IBM866", "866 cp866 csibm866" },
        { "ISO-8859-2",
          "csisolatin2 iso-ir-101 iso8859-2 iso88592 iso_8859-2 "
          "iso_8859-2:1987 l2 latin2" },
        { "ISO-8859-3",
          "csisolatin3 iso-ir-109 iso8859-3 iso88593 iso_8859-3 "
          "iso_8859-3:1988 l3 latin3" },
        { "ISO-8859-4",
          "csisolatin4 iso-ir-110 iso8859-4 iso88594 iso_8859-4 "
          "iso_8859-4:1988 l4 latin4" },
        { "ISO-8859-5",
          "csisolatincyrillic cyrillic iso-ir-144 iso8859-5 iso88595 "
          "iso_8859-5 iso_8859-5:1988" },
        { "ISO-8859-6",
          "arabic asmo-708 csiso88596e csiso88596i csisolatinarabic ecma-114 "
          "iso-8859-6-e iso-8859-6-i iso-ir-127 iso8859-6 iso88596 iso_8859-6 "
          "iso_8859-6:1987" },
        { "ISO-8859-7",
          "csisolatingreek ecma-118 elot_928 greek greek8 iso-ir-126 iso8859-7 "
          "iso88597 iso_8859-7 iso_8859-7:1987 sun_eu_greek" },
        { "ISO-8859-8",
          "csiso88598e csisolatinhebrew hebrew iso-8859-8-e iso-ir-138 "
          "iso8859-8 iso88598 iso_8859-8 iso_8859-8:1988 visual" },
        { "ISO-8859-8-I", "csiso88598i logical" },
        { "ISO-8859-10",
          "csisolatin6 iso-ir-157 iso8859-10 iso885910 l6 latin6" },
        { "ISO-8859-13", "iso8859-13 iso885913" },
        { "ISO-8859-14", "iso8859-14 iso885914" },
        { "ISO-8859-15", "csisolatin9 iso8859-15 iso885915 iso_8859-15 l9" },
        { "ISO-8859-16", "" },
        { "KOI8-R", "cskoi8r koi koi8 koi8_r" },
        { "KOI8-U", "koi8-ru" },
        { "macintosh", "csmacintosh mac x-mac-roman" },
        { "windows-874", "dos-874 iso-8859-11 iso8859-11 iso885911 tis-620" },
        { "windows-1250", "cp1250 x-cp1250" },
        { "windows-1251", "cp1251 x-cp1251" },
        { "windows-1252",
          "ansi_x3.4-1968 ascii cp1252 cp819 csisolatin1 ibm819 iso-8859-1 "
          "iso-ir-100 iso8859-1 iso88591 iso_8859-1 iso_8859-1:1987 l1 latin1 "
          "us-ascii x-cp1252" },
        { "windows-1253", "cp1253 x-cp1253" },
        { "windows-1254",
          "cp1254 csisolatin5 iso-8859-9 iso-ir-148 iso8859-9 iso88599 "
          "iso_8859-9 iso_8859-9:1989 l5 latin5 x-cp1254" },
        { "windows-1255", "cp1255 x-cp1255" },
        { "windows-1256", "cp1256 x-cp1256" },
        { "windows-1257", "cp1257 x-cp1257" },
        { "windows-1258", "cp1258 x-cp1258" },
        { "x-mac-cyrillic", "x-mac-ukrainian" },
        { "GBK",
          "chinese csgb2312 csiso58gb231280 gb2312 gb_2312 gb_2312-80 "
          "iso-ir-58 x-gbk" },
        { "gb18030", "" },
        { "Big5", "big5-hkscs cn-big5 csbig5 x-x-big5" },
        { "EUC-JP", "cseucpkdfmtjapanese x-euc-jp" },
        { "ISO-2022-JP", "csiso2022jp" },
        { "Shift_JIS",
          "csshiftjis ms932 ms_kanji shift-jis sjis windows-31j x-sjis" },
        { "EUC-KR",
          "cseuckr csksc56011987 iso-ir-149 korean ks_c_5601-1987 "
          "ks_c_5601-1989 ksc5601 ksc_5601 windows-949" },
        { "replacement",
          "csiso2022kr hz-gb-2312 iso-2022-cn iso-2022-cn-ext iso-2022-kr" },
        { "UTF-16BE", "unicodefffe" },
        { "UTF-16LE",
          "csunicode iso-10646-ucs-2 ucs-2 unicode unicodefeff utf-16" },
        { "x-user-defined", "" },
    };
    for (const auto& encoding : encodings) {
        if (label->equalsIgnoreCase(encoding.name, strlen(encoding.name))) {
            return encoding.name;
        }
    }
    for (const auto& encoding : encodings) {
        const char* pos = encoding.aliases;
        while (*pos) {
            size_t length = strcspn(pos, " ");
            if (label->equalsIgnoreCase(pos, length)) {
                return encoding.name;
            }
            pos += length;
            if (*pos) {
                ++pos;
            }
        }
    }
    return {};
}

Optional<WindowsCodePage> windowsCodePageForLabel(String* label)
{
    if (label->equalsIgnoreCase("utf-8")) {
        return {};
    }
    if (label->equalsIgnoreCase("windows-1251")) {
        return WindowsCodePage::Windows1251;
    }
    if (label->equalsIgnoreCase("windows-1252")) {
        return WindowsCodePage::Windows1252;
    }
    auto name = webEncodingName(label);
    if (name && !strcmp(name.value(), "windows-1251")) {
        return WindowsCodePage::Windows1251;
    }
    if (name && !strcmp(name.value(), "windows-1252")) {
        return WindowsCodePage::Windows1252;
    }
    return {};
}

template <size_t N>
static Optional<uint8_t> extensionByte(const char16_t (&index)[N],
                                       char32_t scalar)
{
    auto it = std::find(std::begin(index), std::end(index), scalar);
    if (it == std::end(index)) {
        return {};
    }
    return static_cast<uint8_t>(0x80 + (it - index));
}

Optional<uint8_t> encodeWindowsCodePoint(WindowsCodePage page, char32_t scalar)
{
    if (scalar < 0x80) {
        return static_cast<uint8_t>(scalar);
    }
    // Windows-1251 maps the contiguous Cyrillic letters to bytes C0..FF.
    // https://encoding.spec.whatwg.org/index-windows-1251.txt
    if (page == WindowsCodePage::Windows1251) {
        if (scalar >= 0x0410 && scalar <= 0x044F) {
            return static_cast<uint8_t>(0xC0 + scalar - 0x0410);
        }
        static constexpr char16_t windows1251Extensions[] = {
            0x0402, 0x0403, 0x201A, 0x0453,
            0x201E, 0x2026, 0x2020, 0x2021, // 80-87
            0x20AC, 0x2030, 0x0409, 0x2039,
            0x040A, 0x040C, 0x040B, 0x040F, // 88-8F
            0x0452, 0x2018, 0x2019, 0x201C,
            0x201D, 0x2022, 0x2013, 0x2014, // 90-97
            0x0098, 0x2122, 0x0459, 0x203A,
            0x045A, 0x045C, 0x045B, 0x045F, // 98-9F
            0x00A0, 0x040E, 0x045E, 0x0408,
            0x00A4, 0x0490, 0x00A6, 0x00A7, // A0-A7
            0x0401, 0x00A9, 0x0404, 0x00AB,
            0x00AC, 0x00AD, 0x00AE, 0x0407, // A8-AF
            0x00B0, 0x00B1, 0x0406, 0x0456,
            0x0491, 0x00B5, 0x00B6, 0x00B7, // B0-B7
            0x0451, 0x2116, 0x0454, 0x00BB,
            0x0458, 0x0405, 0x0455, 0x0457, // B8-BF
        };
        return extensionByte(windows1251Extensions, scalar);
    }

    // https://encoding.spec.whatwg.org/index-windows-1252.txt
    if (scalar >= 0xA0 && scalar <= 0xFF) {
        return static_cast<uint8_t>(scalar);
    }
    static constexpr char16_t windows1252Extensions[] = {
        0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, // 80-87
        0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F, // 88-8F
        0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, // 90-97
        0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178, // 98-9F
    };
    return extensionByte(windows1252Extensions, scalar);
}

// Web IDL USVString converts unpaired surrogates to U+FFFD.
String* scalarValueString(String* input)
{
    auto chars = input->bufferAccessData();
    if (chars.bufferDataKind == StringBufferAccessData::ASCIIData) {
        return input;
    }
    StringBuilder builder;
    size_t start = 0;
    for (size_t i = 0; i < chars.length; ++i) {
        auto ch = chars.charAt(i);
        if (ch < 0xD800 || ch > 0xDFFF) {
            continue;
        }
        builder.appendSubString(input, start, i);
        auto next = i + 1 < chars.length ? chars.charAt(i + 1) : 0;
        if (U16_IS_LEAD(ch) && next >= 0xDC00 && next <= 0xDFFF) {
            builder.appendChar(
                static_cast<char32_t>(U16_GET_SUPPLEMENTARY(ch, next)));
            ++i;
        } else {
            builder.appendChar(U'\uFFFD');
        }
        start = i + 1;
    }
    if (!start) {
        return input;
    }
    builder.appendSubString(input, start, chars.length);
    return builder.finalize();
}

static void textConverterClear(void* obj, void* cd)
{
    TextConverter* self = reinterpret_cast<TextConverter*>(obj);
    self->clearNativeResources();
}

void* TextConverter::operator new(size_t size)
{
    constexpr static GC_finalizer_closure data = { textConverterClear,
                                                   nullptr };
    return GC_finalized_malloc(size, &data);
}

void TextConverter::clearNativeResources()
{
    if (m_converter) {
        ucnv_close(m_converter);
        m_converter = nullptr;
    }
}

TextConverter::TextConverter(String* charsetName)
    : m_converter(nullptr)
    , m_encoding(nullptr)
{
    openConverter(charsetName);
}

void TextConverter::openConverter(String* label, bool useCanonicalName)
{
    auto page = windowsCodePageForLabel(label);
    if (page) {
        label = page.value() == WindowsCodePage::Windows1251
                    ? String::createASCIIString("windows-1251")
                    : String::createASCIIString("windows-1252");
    }
    m_encoding = label;
    auto name = label->toUTF8NonGCString();
    UErrorCode err = U_ZERO_ERROR;
    m_converter = ucnv_open(name.data(), &err);
    if (U_FAILURE(err)) {
        STARFISH_LOG_ERROR("TextConverter: Unknown encoding: %s", name.data());
        m_converter = nullptr;
    } else if (useCanonicalName && !page) {
        auto webName = webEncodingName(label);
        const char* canonical =
            webName ? webName.value() : ucnv_getName(m_converter, &err);
        STARFISH_ASSERT(U_SUCCESS(err));
        m_encoding = String::fromUTF8(canonical, strlen(canonical));
    }
}

TextConverter::TextConverter(String* mimetype,
                             Optional<String*> preferredEncoding,
                             const char* bytes, size_t len)
    : m_converter(nullptr)
    , m_encoding(nullptr)
{
    size_t charset = mimetype->find("charset=");
    if (charset != SIZE_MAX) {
        charset += 8;
        size_t semi = mimetype->find(";", 1, charset);
        String* type;
        if (semi != SIZE_MAX) {
            type = mimetype->substring(charset, semi - charset);
        } else {
            type = mimetype->substring(charset, mimetype->length() - charset);
        }
        openConverter(type, true);
        if (m_converter) {
            return;
        }
    }

    if (!len) {
        openConverter(preferredEncoding ? preferredEncoding.value()
                                        : String::createASCIIString("UTF-8"));
        return;
    }
    UCharsetDetector* det;
    const UCharsetMatch** match;

    UErrorCode err = U_ZERO_ERROR;
    det = ucsdet_open(&err);
    STARFISH_ASSERT(!U_FAILURE(err));
    const int maxDetectBytes = 1024;
    ucsdet_setText(det, bytes, maxDetectBytes < len ? maxDetectBytes : len,
                   &err);
    STARFISH_ASSERT(!U_FAILURE(err));

    int confidence, num;

    match = ucsdet_detectAll(det, &num, &err);
    if (U_FAILURE(err) || !num) {
        ucsdet_close(det);
        openConverter(preferredEncoding ? preferredEncoding.value()
                                        : String::createASCIIString("UTF-8"));
        return;
    }

    const UCharsetMatch* m1 = ucsdet_detect(det, &err);
    STARFISH_ASSERT(!U_FAILURE(err));
    const char* bestCharset = ucsdet_getName(m1, &err);
    STARFISH_ASSERT(!U_FAILURE(err));

    /*
    #ifndef NDEBUG
        STARFISH_LOG_INFO("encoding detector verbose info start");
        for (int i = 0; i < num; i++) {
            const char* charset = nullptr;
            confidence = ucsdet_getConfidence(match[i], &err);
            charset = ucsdet_getName(match[i], &err);
            STARFISH_LOG_INFO("encoding detector verbose info.. %s[%d]",
                charset, confidence);
        }
        STARFISH_LOG_INFO("encoding detector verbose info end");
    #endif
    */
    for (int i = 0; i < num; i++) {
        const char* charset = nullptr;
        confidence = ucsdet_getConfidence(match[i], &err);
        STARFISH_ASSERT(!U_FAILURE(err));
        charset = ucsdet_getName(match[i], &err);
        STARFISH_ASSERT(!U_FAILURE(err));

        if (confidence == 100) {
            bestCharset = charset;
            break;
        }

        if (preferredEncoding &&
            ucnv_compareNames(
                charset, preferredEncoding->toUTF8NonGCString().data()) == 0) {
            bestCharset = charset;
            break;
        }

        if (confidence < 10) {
            continue;
        }
        STARFISH_ASSERT(!U_FAILURE(err));
    }

    openConverter(String::fromUTF8(bestCharset, strlen(bestCharset)));
    ucsdet_close(det);
}

bool isTableEncoding(const char* name)
{
    return !strcmp(name, "ISO-8859-16") || !strcmp(name, "x-user-defined");
}

void decodeTableEncoding(const char* name, const uint8_t* data, size_t length,
                         UTF16StringDataNonGCStd& decoded)
{
    STARFISH_ASSERT(isTableEncoding(name));
    bool latin10 = !strcmp(name, "ISO-8859-16");
    // https://encoding.spec.whatwg.org/index-iso-8859-16.txt
    static constexpr char16_t latin10Upper[] = {
        0x00A0, 0x0104, 0x0105, 0x0141, 0x20AC, 0x201E, 0x0160, 0x00A7, 0x0161,
        0x00A9, 0x0218, 0x00AB, 0x0179, 0x00AD, 0x017A, 0x017B, 0x00B0, 0x00B1,
        0x010C, 0x0142, 0x017D, 0x201D, 0x00B6, 0x00B7, 0x017E, 0x010D, 0x0219,
        0x00BB, 0x0152, 0x0153, 0x0178, 0x017C, 0x00C0, 0x00C1, 0x00C2, 0x0102,
        0x00C4, 0x0106, 0x00C6, 0x00C7, 0x00C8, 0x00C9, 0x00CA, 0x00CB, 0x00CC,
        0x00CD, 0x00CE, 0x00CF, 0x0110, 0x0143, 0x00D2, 0x00D3, 0x00D4, 0x0150,
        0x00D6, 0x015A, 0x0170, 0x00D9, 0x00DA, 0x00DB, 0x00DC, 0x0118, 0x021A,
        0x00DF, 0x00E0, 0x00E1, 0x00E2, 0x0103, 0x00E4, 0x0107, 0x00E6, 0x00E7,
        0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x00EC, 0x00ED, 0x00EE, 0x00EF, 0x0111,
        0x0144, 0x00F2, 0x00F3, 0x00F4, 0x0151, 0x00F6, 0x015B, 0x0171, 0x00F9,
        0x00FA, 0x00FB, 0x00FC, 0x0119, 0x021B, 0x00FF,
    };
    decoded.reserve(decoded.size() + length);
    for (size_t i = 0; i < length; ++i) {
        uint8_t byte = data[i];
        if (latin10 && byte >= 0xA0) {
            decoded.push_back(latin10Upper[byte - 0xA0]);
        } else if (!latin10 && byte >= 0x80) {
            decoded.push_back(0xF780 + byte - 0x80);
        } else {
            decoded.push_back(byte);
        }
    }
}

String* TextConverter::decode(String* encoding, const char* data, size_t length)
{
    if (!length) {
        return String::emptyString;
    }
    if (encoding->equals("replacement")) {
        return String::fromUTF16(u"\uFFFD", 1);
    }
    auto name = encoding->toUTF8NonGCString();
    if (isTableEncoding(name.data())) {
        UTF16StringDataNonGCStd decoded;
        decodeTableEncoding(name.data(), reinterpret_cast<const uint8_t*>(data),
                            length, decoded);
        return String::fromUTF16(decoded.data(), decoded.size());
    }

    TextConverter converter(encoding);
    return converter.convert(data, length, true);
}

String* TextConverter::convert(const char* bytes, size_t len,
                               bool isEndOfStream)
{
    if (m_converter != nullptr) {
        UErrorCode err;
        err = U_ZERO_ERROR;

        UChar displayName[32];
        char displayNameASCII[32];
        ucnv_getDisplayName(m_converter, "en-US", displayName, 32, &err);
        STARFISH_ASSERT(!U_FAILURE(err));
        for (size_t i = 0; i < 32; i++) {
            displayNameASCII[i] = displayName[i];
        }

        if (isEndOfStream &&
            ucnv_compareNames(displayNameASCII, "utf-8") == 0) {
            return String::fromUTF8(bytes, len);
        }
        STARFISH_ASSERT(!U_FAILURE(err));
        m_bufferToConvert.assign(&bytes[0], &bytes[len]);
        UTF32StringDataNonGCStd str;
        bool hasUTFChar = false;
        bool hasNonBMPChar = false;
        while (true) {
            UChar targetOrg[512];
            UChar* target = targetOrg;
            UChar* targetEnd = &target[512];
            const char* input = m_bufferToConvert.data();
            ucnv_toUnicode(m_converter, &target, targetEnd, &input,
                           input + m_bufferToConvert.size(), nullptr,
                           isEndOfStream, &err);

            size_t length = (size_t)target - (size_t)targetOrg;
            length /= sizeof(UChar);
            UChar* targetStart = targetOrg;
            for (size_t i = 0; i < length; /* U16_NEXT post-increments */) {
                char32_t c;
                U16_NEXT(targetStart, i, length, c);
                if (c > 127) {
                    hasUTFChar = true;
                }
                if (c > 0xffff) {
                    hasNonBMPChar = true;
                }
                str += c;
            }

            m_bufferToConvert.erase(
                m_bufferToConvert.begin(),
                m_bufferToConvert.begin() +
                    ((size_t)input - (size_t)m_bufferToConvert.data()));
            if (err != U_BUFFER_OVERFLOW_ERROR) {
                break;
            }
            err = U_ZERO_ERROR;
        }
        if (hasNonBMPChar) {
            return String::createUTF32String(str);
        }
        if (hasUTFChar) {
            return String::createBMPStringFromUTF32Source(str);
        }
        return String::createASCIIStringFromUTF32Source(str);
    }
    if (len != 0) {
        return String::fromUTF8(bytes, len);
    } else {
        return String::emptyString;
    }
}

} // namespace Starfish
