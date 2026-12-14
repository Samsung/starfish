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

#ifndef __StarfishCSSParser__
#define __StarfishCSSParser__

#include "core/style/Style.h"
#include "core/style/MediaQuery.h"
#include "core/style/MediaQuerySet.h"
#include "core/util/RefPtr.h"
#include "core/util/GatherableString.h"

namespace Starfish {

template <typename CharType>
inline bool isDigit(CharType c)
{
    if (c >= '0' && c <= '9') {
        return true;
    }
    return false;
}

template <typename CharType>
inline bool isAlpha(CharType c)
{
    if (c >= 'a' && c <= 'z') {
        return true;
    }
    return false;
}

template <typename CharType>
inline bool isQuote(CharType c)
{
    if (c == '"' || c == '\'') {
        return true;
    }
    return false;
}

const char* unitTypeToString(UnitType type);

class CSSPropertyParser {
public:
    enum ParserOption ENSURE_ENUM_UNSIGNED {
        AllowNegative = 1 << 0,
        AllowPercent = 1 << 1,
        AllowAuto = 1 << 2,
        AllowWithoutUnit = 1 << 3,
        AllowNone = 1 << 4,
        AllowDot = 1 << 5,
        AllowUnderline = 1 << 6,
        AllowPlus = 1 << 7,
        AllowSharp = 1 << 8,
    };

    STARFISH_MAKE_STACK_ALLOCATED();
    CSSPropertyParser(char* value)
        : m_startPos(value)
        , m_endPos(value + strlen(value))
        , m_curPos(value)
    {
        m_parsedNumber = 0;
        m_parsedInt32 = 0;
    }

    CSSPropertyParser(char* value, size_t len)
        : m_startPos(value)
        , m_endPos(value + len)
        , m_curPos(value)
    {
        m_parsedNumber = 0;
        m_parsedInt32 = 0;
    }

    CSSPropertyParser(const CSSTokenValue& src)
        : m_startPos((char*)src.data())
        , m_endPos((char*)src.data() + src.length())
        , m_curPos((char*)src.data())
    {
        m_parsedNumber = 0;
        m_parsedInt32 = 0;
    }

    static bool isLengthUnit(String* str)
    {
        return isLengthUnitImpl(str);
    }

    static bool isLengthUnit(const CSSTokenValue& str)
    {
        return isLengthUnitImpl(&str);
    }

    template <typename T>
    static bool isLengthUnitImpl(T str)
    {
        size_t len = str->length();

        if (len == 1) {
            char32_t unit = str->operator[](0);
            return unit == 'q' || unit == 'Q';
        } else if (len == 2) {
            char32_t c0 = str->operator[](0);
            char32_t c1 = str->operator[](1);

            switch (c0) {
            case 'p':
                if (c1 == 'x') {
                    return true;
                }
                if (c1 == 't') {
                    return true;
                }
                if (c1 == 'c') {
                    return true;
                }
                break;
            case 'e':
                if (c1 == 'm') {
                    return true;
                }
                if (c1 == 'x') {
                    return true;
                }
                break;
            case 'i':
                if (c1 == 'n') {
                    return true;
                }
                break;
            case 'c':
                if (c1 == 'm') {
                    return true;
                }
                if (c1 == 'h') {
                    return true;
                }
                break;
            case 'm':
                if (c1 == 'm') {
                    return true;
                }
                break;
            case 'v':
                if (c1 == 'w') {
                    return true;
                }
                if (c1 == 'h') {
                    return true;
                }
                break;
            default:
                break;
            }
        } else if (len == 3) {
            char32_t c0 = str->operator[](0);
            char32_t c1 = str->operator[](1);
            char32_t c2 = str->operator[](2);

            switch (c0) {
            case 'd':
                if (c1 == 'v' && c2 == 'h') {
                    return true;
                }
                break;
            case 'r':
                if (c1 == 'e' && c2 == 'm') {
                    return true;
                }
                break;
            default:
                break;
            }
        } else if (len == 4) {
            char32_t c0 = str->operator[](0);
            char32_t c1 = str->operator[](1);
            char32_t c2 = str->operator[](2);
            char32_t c3 = str->operator[](3);

            switch (c0) {
            case 'v':
                if (c1 == 'm' && c2 == 'i' && c3 == 'n') {
                    return true;
                }
                if (c1 == 'm' && c2 == 'a' && c3 == 'x') {
                    return true;
                }
                break;
            default:
                break;
            }
        }
        return false;
    }

    static bool isAngleUnit(String* str)
    {
        return isAngleUnitImpl(str);
    }

    static bool isAngleUnit(const CSSTokenValue& str)
    {
        return isAngleUnitImpl(&str);
    }

    template <typename T>
    static bool isAngleUnitImpl(T str)
    {
        size_t len = str->length();
        if (len == 3) {
            char32_t c0 = str->operator[](0);
            char32_t c1 = str->operator[](1);
            char32_t c2 = str->operator[](2);
            if (c0 == 'd' && c1 == 'e' && c2 == 'g') {
                return true;
            } else if (c0 == 'r' && c1 == 'a' && c2 == 'd') {
                return true;
            }
        } else if (len == 4) {
            char32_t c0 = str->operator[](0);
            char32_t c1 = str->operator[](1);
            char32_t c2 = str->operator[](2);
            char32_t c3 = str->operator[](3);

            if (c0 == 'g' && c1 == 'r' && c2 == 'a' && c3 == 'd') {
                return true;
            } else if (c0 == 't' && c1 == 'u' && c2 == 'r' && c3 == 'n') {
                return true;
            }
        }
        return false;
    }

    static bool isTimeUnit(String* str)
    {
        return isTimeUnitImpl(str);
    }

    static bool isTimeUnit(const CSSTokenValue& str)
    {
        return isTimeUnitImpl(&str);
    }

    template <typename T>
    static bool isTimeUnitImpl(T str)
    {
        size_t len = str->length();
        if (len == 1) {
            char32_t c0 = str->charAt(0);
            if (c0 == 's') {
                return true;
            }
        } else if (len == 2) {
            char32_t c0 = str->charAt(0);
            char32_t c1 = str->charAt(1);

            if (c0 == 'm' && c1 == 's') {
                return true;
            }
        }
        return false;
    }

    static bool stringIsIdent(String* v);

    // https://drafts.csswg.org/cssom-1/#serialize-an-identifier
    static String* serializeIdent(String* ident);

    // Reads the names of a container-name value other than none.
    static bool parseContainerNames(String* value, GCVector<String*>& names);

    char* curPos() const
    {
        return m_curPos;
    }

    void swap(char* pos)
    {
        m_curPos = pos;
    }

    bool consumeNumber(bool* hasPoint)
    {
        float res = 0;
        bool sign = true; // +
        char* cur = m_curPos;
        if (*cur == '-') {
            sign = false;
            cur++;
        } else if (*cur == '+') {
            sign = true;
            cur++;
        }

        char* numberStart = cur;

        while (isDigit(*cur) && cur < m_endPos) {
            res = res * 10 + (*cur - '0');
            cur++;
        }

        // css-syntax-3 "consume a number": an exponent makes the type "number"
        // like a fraction does, so 1e3 is not an <integer>.
#define TRY_PARSE_SCIENTIFIC_NOTATION()                                        \
    if ((*cur == 'e' || *cur == 'E') && (cur + 1 < m_endPos) &&                \
        (isDigit(*(cur + 1)) || *(cur + 1) == '-' || *(cur + 1) == '+')) {     \
        *hasPoint = true;                                                      \
        char* numberEnd = cur + 1;                                             \
        while (                                                                \
            (isDigit(*numberEnd) || *numberEnd == '-' || *numberEnd == '+') && \
            numberEnd < m_endPos) {                                            \
            numberEnd++;                                                       \
        }                                                                      \
        size_t l = (size_t)numberEnd - (size_t)numberStart;                    \
        char* buf = ALLOCA(sizeof(char) * l + 1, char);                        \
        memcpy(buf, numberStart, l);                                           \
        buf[l] = 0;                                                            \
        double result;                                                         \
        m_curPos = numberEnd;                                                  \
        bool r = sscanf(buf, "%lf", &result) == 1;                             \
        m_parsedNumber = result;                                               \
        if (!sign) {                                                           \
            m_parsedNumber *= (-1);                                            \
        }                                                                      \
        return r;                                                              \
    }

        TRY_PARSE_SCIENTIFIC_NOTATION();

        // number can just start with '.' without '0'
        if (cur == m_curPos && *cur != '.') {
            return false;
        }

        if (*cur == '.' && cur < m_endPos) {
            *hasPoint = true;
            cur++;
            int pt = 10;
            while (isDigit(*cur) && cur < m_endPos) {
                res += (float)(*cur - '0') / pt;
                pt *= 10;
                cur++;
            }
            TRY_PARSE_SCIENTIFIC_NOTATION();
        }

#undef TRY_PARSE_SCIENTIFIC_NOTATION

        m_curPos = cur;
        if (!sign) {
            res *= (-1);
        }
        m_parsedNumber = res;
        return true;
    }

    bool consumeNumber()
    {
        bool t;
        return consumeNumber(&t);
    }

    float parsedNumber()
    {
        return m_parsedNumber;
    }

    bool consumeInt32()
    {
        int32_t res = 0;
        bool sign = true; // +
        char* cur = m_curPos;
        if (*cur == '-') {
            sign = false;
            cur++;
        } else if (*cur == '+') {
            sign = true;
            cur++;
        }

        while (isDigit(*cur) && cur < m_endPos) {
            res = res * 10 + (*cur - '0');
            cur++;
        }

        if (cur != m_endPos) {
            return false;
        }

        m_curPos = cur;
        if (!sign) {
            res *= (-1);
        }
        m_parsedInt32 = res;
        return true;
    }

    int32_t parsedInt32()
    {
        return m_parsedInt32;
    }

    // a-z | 0-9 | - | _ | %
    bool consumeString(uint32_t option)
    {
        bool allowNegative = option & AllowNegative;
        bool allowPercent = option & AllowPercent;
        bool allowUnderline = option & AllowUnderline;
        bool allowDot = option & AllowDot;
        bool allowPlus = option & AllowPlus;
        bool allowSharp = option & AllowSharp;

        int len = 0;
        for (char* cur = m_curPos; cur < m_endPos; cur++, len++) {
            if (isAlpha(*cur) || isDigit(*cur)) {
                continue;
            } else if (allowPercent && *cur == '%') {
                continue;
            } else if (allowPlus && *cur == '+') {
                continue;
            } else if (allowNegative && *cur == '-') {
                continue;
            } else if (allowUnderline && *cur == '_') {
                continue;
            } else if (allowDot && *cur == '.') {
                continue;
            } else if (allowSharp && *cur == '#') {
                continue;
            } else {
                break;
            }
        }
        m_parsedString = CSSTokenValue(m_curPos, len);
        m_curPos += len;
        return (len > 0) ? true : false;
    }

    bool consumeIfNext(char c)
    {
        if (*m_curPos == c) {
            m_curPos++;
            return true;
        }
        return false;
    }

    bool consumeWhitespaces()
    {
        while (String::isSpaceOrNewline(*m_curPos) && m_curPos < m_endPos) {
            m_curPos++;
        }
        return true;
    }

    bool consumeParenthesisBlock()
    {
        char* backup = m_curPos;
        if (!consumeIfNext('(')) {
            m_curPos = backup;
            return false;
        }
        int len = 0;
        char* start = m_curPos;
        int childBlock = 0;
        while ((*m_curPos != ')' || childBlock != 0) && m_curPos < m_endPos) {
            if (*m_curPos == ')') {
                STARFISH_ASSERT(childBlock > 0);
                childBlock--;
            } else if (*m_curPos == '(') {
                childBlock++;
            }
            m_curPos++;
            len++;
        }
        if (*m_curPos != ')') {
            m_curPos = backup;
            return false;
        }
        m_parsedString = CSSTokenValue(start, len);
        m_curPos++;
        return true;
    }

    bool consumeQuoteBlock()
    {
        char* backup = m_curPos;
        consumeIfNext('\\');
        char mark = '\0';
        if (*m_curPos == '"' || *m_curPos == '\'') {
            mark = *m_curPos;
            m_curPos++;
        }
        int len = 0;
        char* start = m_curPos;
        while (*m_curPos != mark && m_curPos < m_endPos) {
            m_curPos++;
            len++;
        }
        if (m_curPos == m_endPos) {
            m_curPos = backup;
            return false;
        }
        if ((*(m_curPos - 1) == '\\') && len > 0) {
            len--;
        }
        m_parsedString = CSSTokenValue(start, len);
        m_curPos++;
        return true;
    }

    bool consumeFunctionContent();
    static bool parseLocal(const CSSTokenValue& token, String** result);

    bool consumeContentStringAll()
    {
        if (isQuote(*m_curPos) && *m_curPos++ == (*--m_endPos)) {
            m_parsedString = CSSTokenValue(m_curPos, m_endPos - m_curPos);
            return true;
        } else {
            return false;
        }
    }

    bool consumeContentString()
    {
        char* backup = m_curPos;
        consumeWhitespaces();
        char openingQuote = *m_curPos;
        if (!consumeIfNext('"') && !consumeIfNext('\'')) {
            m_curPos = backup;
            return false;
        }
        char* start = m_curPos;
        while (m_curPos < m_endPos) {
            if (*m_curPos == '\\' && m_curPos + 1 < m_endPos) {
                m_curPos += 2;
                continue;
            }
            if (*m_curPos == openingQuote) {
                m_parsedString = CSSTokenValue(start, m_curPos - start);
                m_curPos++;
                return true;
            }
            m_curPos++;
        }
        m_curPos = backup;
        return false;
    }

    bool consumeAttr()
    {
        consumeWhitespaces();
        size_t len = 0;
        char* start = m_curPos;
        while (*m_curPos != ')' && m_curPos < m_endPos) {
            if (String::isASCIISpace(*m_curPos)) {
                consumeWhitespaces();
                if (*m_curPos != ')') {
                    return false;
                }
            } else {
                m_curPos++;
                len++;
            }
        }
        if (*m_curPos != ')') {
            return false;
        }
        m_parsedString = CSSTokenValue(start, len);
        m_curPos++;
        return true;
    }

    bool consumeParenthesis()
    {
        consumeWhitespaces();
        if (*m_curPos != '(') {
            return false;
        }

        size_t len = 0;
        char* start = m_curPos;
        for (char* cur = m_curPos; cur < m_endPos && *cur != ')';
             cur++, len++) {
        }

        if (*(m_curPos + len) != ')') {
            return false;
        }
        m_parsedString = CSSTokenValue(start, len + 1);
        m_curPos += len + 1;
        return true;
    }

    bool consumeLayerBlock()
    {
        consumeWhitespaces();
        char* start = m_curPos;
        size_t openParenthesis = 0;
        while (m_curPos < m_endPos) {
            if (*m_curPos == '(') {
                openParenthesis++;
            } else if (*m_curPos == ')' && openParenthesis) {
                openParenthesis--;
            } else if (*m_curPos == ',') {
                if (m_curPos <= start) {
                    return false;
                }
                if (!openParenthesis) {
                    m_parsedString = CSSTokenValue(start, m_curPos - start);
                    m_curPos++;
                    return true;
                }
            }
            m_curPos++;
        }
        if (m_curPos > start) {
            m_parsedString = CSSTokenValue(start, m_curPos - start);
            return true;
        }
        return false;
    }

    const CSSTokenValue& parsedString()
    {
        return m_parsedString;
    }

    String* parsedStringToGCString()
    {
        return String::fromUTF8(m_parsedString.data(), m_parsedString.size());
    }

    static String* unescapeString(const char* data, size_t length);

    const CSSTokenValue& parsedFunctionContent()
    {
        return m_parsedFunctionContent;
    }

    String* parsedFunctionContentToGCString()
    {
        return String::fromUTF8(m_parsedFunctionContent.data(),
                                m_parsedFunctionContent.size());
    }

    bool isEnd()
    {
        return (m_curPos == m_endPos);
    }

    static bool parseUrl(const char* token, size_t length,
                         CSSStyleValuePair* pair)
    {
        CSSPropertyParser parser((char*)token, length);
        if (parser.consumeString(0)) {
            const CSSTokenValue& name = parser.parsedString();
            if (name == "url" && parser.consumeIfNext('(')) {
                if (parser.consumeFunctionContent() && parser.isEnd()) {
                    pair->setUrlValue(parser.parsedFunctionContentToGCString());
                    return true;
                }
            }
        }
        return false;
    }

    static Optional<CSSTokenValue> parseFunctionBlock(const char* token,
                                                      const char* functionName)
    {
        CSSPropertyParser parser((char*)token);
        parser.consumeWhitespaces();
        uint32_t options = 0;
        options |= AllowNegative;
        options |= AllowUnderline;
        if (parser.consumeString(options)) {
            const CSSTokenValue& name = parser.parsedString();
            parser.consumeWhitespaces();
            if (name == functionName && parser.consumeParenthesisBlock()) {
                parser.consumeWhitespaces();
                if (parser.isEnd()) {
                    return parser.parsedString();
                }
            }
        }
        return Optional<CSSTokenValue>();
    }

    static Optional<CSSTokenValue> parseQuoteBlock(const char* token)
    {
        CSSPropertyParser parser((char*)token);
        parser.consumeWhitespaces();
        if (parser.consumeQuoteBlock()) {
            parser.consumeWhitespaces();
            if (parser.isEnd()) {
                return parser.parsedString();
            }
        }
        return Optional<CSSTokenValue>();
    }

    static bool parseLayers(const char* token, size_t length,
                            CSSTokenVector& layers)
    {
        CSSPropertyParser parser((char*)token, length);
        while (!parser.isEnd()) {
            if (!parser.consumeLayerBlock()) {
                return false;
            }
            CSSTokenValue layer(parser.parsedString().trim());
            if (!layer.length()) {
                return false;
            }
            layers.push_back(layer);
        }
        return !(length && token[length - 1] == ',') && layers.size();
    }

    static bool parseNumber(const char* token, size_t tokenLength,
                            uint32_t option, float* val)
    {
        bool allowNegative = option & AllowNegative;
        CSSPropertyParser parser((char*)token, tokenLength);
        if (parser.consumeNumber()) {
            float t = parser.parsedNumber();
            if (!allowNegative && t < 0) {
                return false;
            }
            *val = t;
            return parser.isEnd();
        }
        return false;
    }

    static bool parseInt32(const char* token, uint32_t option, int32_t& result)
    {
        bool allowNegative = option & AllowNegative;
        CSSPropertyParser parser((char*)token);
        if (parser.consumeInt32()) {
            int32_t t = parser.parsedInt32();
            if (!allowNegative && t < 0) {
                return false;
            }
            result = t;
            return parser.isEnd();
        }
        return false;
    }

    static bool parseInt32(const char* token, uint32_t option,
                           CSSStyleValuePair* pair)
    {
        int32_t result;
        if (!parseInt32(token, option, result)) {
            return false;
        }
        pair->setInt32Value(result);
        return true;
    }

    // <number-percentage>
    static bool parseNumberOrPercentage(const char* token, uint32_t option,
                                        CSSStyleValuePair* pair)
    {
        bool allowNegative = option & AllowNegative;
        CSSPropertyParser parser((char*)token);
        if (!parser.consumeNumber()) {
            return false;
        }
        float num = parser.parsedNumber();
        if (!allowNegative && num < 0) {
            return false;
        }
        if (parser.isEnd()) {
            pair->setNumberValue(num);
            return true;
        }
        if (parser.consumeIfNext('%') && parser.isEnd()) {
            pair->setPercentageValue(num / 100.f);
            return true;
        }
        return false;
    }

    static bool parseLength(const char* token, uint32_t option,
                            CSSStyleValuePair* pair)
    {
        bool allowWithoutUnit = option & AllowWithoutUnit;
        bool allowNegative = option & AllowNegative;
        bool allowPercent = option & AllowPercent;

        CSSPropertyParser parser((char*)token);
        if (!parser.consumeNumber()) {
            return false;
        }
        float num = parser.parsedNumber();
        if (!allowNegative && num < 0) {
            return false;
        }
        if (std::isinf(num)) {
            return false;
        }
        parser.consumeString(option & AllowPercent);
        const CSSTokenValue& str = parser.parsedString();
        if (allowWithoutUnit && str.length() == 0) {
            pair->setLengthValue(CSSLength(num));
            return parser.isEnd();
        } else if ((str.length() == 0 && num == 0) || isLengthUnit(str)) {
            pair->setLengthValue(CSSLength(str, num));
            return parser.isEnd();
        } else if (allowPercent && str == "%") {
            pair->setPercentageValue(num / 100.f);
            return parser.isEnd();
        }

        return false;
    }

    static bool parseTime(const char* token, uint32_t option,
                          CSSStyleValuePair* pair)
    {
        bool allowWithoutUnit = option & AllowWithoutUnit;
        bool allowNegative = option & AllowNegative;

        CSSPropertyParser parser((char*)token);
        if (!parser.consumeNumber()) {
            return false;
        }
        float num = parser.parsedNumber();
        if (!allowNegative && num < 0) {
            return false;
        }
        parser.consumeString(0);
        const CSSTokenValue& str = parser.parsedString();

        if (allowWithoutUnit && str.length() == 0) {
            pair->setTimeValue(CSSTime(num));
            return parser.isEnd();
        } else if (isTimeUnit(str)) {
            // css-values-4 #time: unlike <length>, a unitless zero is not
            // a <time>.
            pair->setTimeValue(CSSTime(str, num));
            return parser.isEnd();
        }

        return false;
    }

    static bool parseAngle(const char* token, uint32_t option,
                           CSSStyleValuePair* pair)
    {
        bool allowWithoutUnit = option & AllowWithoutUnit;
        bool allowNegative = option & AllowNegative;

        CSSPropertyParser parser((char*)token);
        if (!parser.consumeNumber()) {
            return false;
        }
        float num = parser.parsedNumber();
        if (!allowNegative && num < 0) {
            return false;
        }
        parser.consumeString(0);
        const CSSTokenValue& str = parser.parsedString();

        if (allowWithoutUnit && str.length() == 0) {
            pair->setAngleValue(CSSAngle(num));
            return parser.isEnd();
        } else if ((str.length() == 0 && num == 0) || isAngleUnit(str)) {
            pair->setAngleValue(CSSAngle(str, num));
            return parser.isEnd();
        }

        return false;
    }

    static const size_t kMaxColorFunctionNesting = 16;

    static size_t parenthesisDepth(const CSSTokenValue& s)
    {
        size_t depth = 0;
        size_t maxDepth = 0;
        for (size_t i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            if (c == '(') {
                depth++;
                if (depth > maxDepth) {
                    maxDepth = depth;
                }
            } else if (c == ')' && depth) {
                depth--;
            }
        }
        return maxDepth;
    }

    // Splits `s` on `delim` occurring outside parentheses, so a nested
    // function such as `color-mix(in srgb, red, blue)` stays in one piece.
    static void splitTopLevel(const CSSTokenValue& s, char delim,
                              std::vector<CSSTokenValue>& out)
    {
        size_t depth = 0;
        size_t start = 0;
        for (size_t i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            if (c == '(') {
                depth++;
            } else if (c == ')') {
                if (depth) {
                    depth--;
                }
            } else if (c == delim && depth == 0) {
                out.push_back(s.substring(start, i - start));
                start = i + 1;
            }
        }
        out.push_back(s.substring(start, s.length() - start));
    }

    // `name(args)` -> the ASCII-lowercased name and the argument text;
    // false when the token is not a single function.
    static bool splitFunction(const CSSTokenValue& s, std::string& name,
                              CSSTokenValue& args)
    {
        size_t open = s.indexOf('(');
        if (open == SIZE_MAX || open == 0 || s.charAt(s.length() - 1) != ')') {
            return false;
        }
        name = asciiLowercase(s.substring(0, open));
        args = s.substring(open + 1, s.length() - open - 2).trim();
        return true;
    }

    // Components of a color function: the legacy comma-separated form or
    // the modern space-separated form with an optional `/ <alpha>`
    // (css-color-4 #color-syntax). Mixing the two forms is invalid.
    static bool splitColorArgs(const CSSTokenValue& args,
                               std::vector<CSSTokenValue>& components,
                               bool* legacy, size_t* alphaIndex)
    {
        *alphaIndex = SIZE_MAX;
        std::vector<CSSTokenValue> parts;
        if (args.indexOf(',') != SIZE_MAX) {
            *legacy = true;
            splitTopLevel(args, ',', parts);
            for (size_t i = 0; i < parts.size(); i++) {
                CSSTokenValue part = parts[i].trim();
                if (part.length() == 0) {
                    return false;
                }
                components.push_back(part);
            }
            return true;
        }

        *legacy = false;
        std::vector<CSSTokenValue> slash;
        splitTopLevel(args, '/', slash);
        if (slash.size() > 2) {
            return false;
        }
        splitTopLevel(slash[0].trim(), ' ', parts);
        for (size_t i = 0; i < parts.size(); i++) {
            if (parts[i].length()) {
                components.push_back(parts[i]);
            }
        }
        if (slash.size() == 2) {
            CSSTokenValue alpha = slash[1].trim();
            if (alpha.length() == 0) {
                return false;
            }
            *alphaIndex = components.size();
            components.push_back(alpha);
        }
        return true;
    }

    // <number> per css-syntax-3, including an exponent
    static bool parseStrictNumber(const char* s, size_t n, double* value)
    {
        size_t i = 0;
        if (i < n && (s[i] == '+' || s[i] == '-')) {
            i++;
        }
        size_t digits = 0;
        while (i < n && s[i] >= '0' && s[i] <= '9') {
            i++;
            digits++;
        }
        if (i < n && s[i] == '.') {
            i++;
            size_t frac = 0;
            while (i < n && s[i] >= '0' && s[i] <= '9') {
                i++;
                frac++;
            }
            if (!frac) {
                return false;
            }
            digits += frac;
        }
        if (!digits) {
            return false;
        }
        if (i < n && (s[i] == 'e' || s[i] == 'E')) {
            size_t j = i + 1;
            if (j < n && (s[j] == '+' || s[j] == '-')) {
                j++;
            }
            size_t exp = 0;
            while (j < n && s[j] >= '0' && s[j] <= '9') {
                j++;
                exp++;
            }
            if (exp) {
                i = j;
            }
        }
        if (i != n) {
            return false;
        }
        *value = atof(std::string(s, n).c_str());
        return true;
    }

    // One argument of a color function (css-color-4 #color-syntax).
    struct ColorComponent {
        enum Kind { Number, Percent, Angle, None };
        Kind m_kind;
        double m_value; // number, percent (100 = 100%), or degrees
    };

    static bool parseColorComponent(const CSSTokenValue& s, bool allowAngle,
                                    ColorComponent* out)
    {
        if (s.equals("none")) {
            out->m_kind = ColorComponent::None;
            out->m_value = 0;
            return true;
        }
        size_t n = s.length();
        if (n >= 2 && s.charAt(n - 1) == '%') {
            if (!parseStrictNumber(s.data(), n - 1, &out->m_value)) {
                return false;
            }
            out->m_kind = ColorComponent::Percent;
            return true;
        }
        if (parseStrictNumber(s.data(), n, &out->m_value)) {
            out->m_kind =
                allowAngle ? ColorComponent::Angle : ColorComponent::Number;
            return true;
        }
        if (allowAngle) {
            CSSStyleValuePair p;
            p.setValueKind(CSSStyleValuePair::ValueKind::Angle);
            if (!parseAngle(s.data(), CSSPropertyParser::AllowNegative, &p)) {
                return false;
            }
            out->m_kind = ColorComponent::Angle;
            out->m_value = p.angleValue().toDegreeValue();
            return true;
        }
        return false;
    }

    // A component's value with `ref` standing for 100%; `none` is 0.
    static double componentValue(const ColorComponent& c, double ref)
    {
        switch (c.m_kind) {
        case ColorComponent::Percent:
            return c.m_value / 100 * ref;
        case ColorComponent::None:
            return 0;
        default:
            return c.m_value;
        }
    }

    // <alpha-value>: <number> | <percentage> | none, clamped to [0, 1]
    static bool parseAlphaComponent(const CSSTokenValue& s, double* alpha,
                                    bool* missing)
    {
        ColorComponent c;
        if (!parseColorComponent(s, false, &c)) {
            return false;
        }
        *missing = c.m_kind == ColorComponent::None;
        double v = componentValue(c, 1);
        *alpha = v < 0 ? 0 : (v > 1 ? 1 : v);
        return true;
    }

    static double clampTo(double v, double low, double high)
    {
        return v < low ? low : (v > high ? high : v);
    }

    // Components of rgb()/hsl()/hwb()/lab()/lch()/oklab()/oklch()/color():
    // three channels and an optional alpha. `hasSpaceIdent` takes the
    // leading color space of color().
    static bool parseFunctionComponents(const CSSTokenValue& args,
                                        int angleIndex, bool* legacy,
                                        ColorComponent components[3],
                                        double* alpha, bool* alphaMissing,
                                        std::string* spaceIdent)
    {
        std::vector<CSSTokenValue> v;
        size_t alphaIndex;
        if (!splitColorArgs(args, v, legacy, &alphaIndex)) {
            return false;
        }
        size_t first = 0;
        if (spaceIdent) {
            if (*legacy || v.size() < 1) {
                return false;
            }
            *spaceIdent = asciiLowercase(v[0]);
            first = 1;
        }
        size_t count = v.size() - first;
        if (count != 3 && count != 4) {
            return false;
        }
        // modern syntax: exactly three channels, alpha only after `/`
        if (!*legacy &&
            !(alphaIndex == SIZE_MAX ? count == 3 : alphaIndex == first + 3)) {
            return false;
        }
        for (int i = 0; i < 3; i++) {
            bool isHue = i == angleIndex;
            if (!parseColorComponent(v[first + i], isHue, &components[i])) {
                return false;
            }
            // a hue is <angle> | <number> | none
            if (isHue && components[i].m_kind == ColorComponent::Percent) {
                return false;
            }
            // `none` is modern syntax only
            if (*legacy && components[i].m_kind == ColorComponent::None) {
                return false;
            }
        }
        *alpha = 1;
        *alphaMissing = false;
        if (count == 4) {
            if (!parseAlphaComponent(v[first + 3], alpha, alphaMissing)) {
                return false;
            }
            if (*legacy && *alphaMissing) {
                return false;
            }
        }
        return true;
    }

    // A legacy sRGB color computes to 8-bit rgb(); one with `none`
    // components keeps them (as an ExtendedColor in `space`) because
    // color-mix() carries missing components over (css-color-4 #missing).
    static void setLegacyResult(CSSStyleValuePair* pair,
                                ColorInterpolation::Space space,
                                const double components[3],
                                const ColorComponent parsed[3], double alpha,
                                bool alphaMissing)
    {
        ExtendedColor c;
        c.m_space = space;
        c.m_c[0] = components[0];
        c.m_c[1] = components[1];
        c.m_c[2] = components[2];
        c.m_alpha = alpha;
        for (int i = 0; i < 3; i++) {
            if (parsed[i].m_kind == ColorComponent::None) {
                c.m_missing |= 1 << i;
            }
        }
        if (alphaMissing) {
            c.m_missing |= 1 << 3;
        }
        if (c.m_missing) {
            pair->setUnresolvedColorValue(UnresolvedColor::createExtended(c));
        } else {
            pair->setColorValue(
                ExtendedColor::toSrgb8(space, components, alpha));
        }
    }

    // rgb() | rgba(): css-color-4 #rgb-functions. The legacy comma form
    // requires the channels to agree on <number> vs <percentage>.
    static bool parseRgbFunction(const CSSTokenValue& args,
                                 CSSStyleValuePair* pair)
    {
        bool legacy;
        ColorComponent c[3];
        double alpha;
        bool alphaMissing;
        if (!parseFunctionComponents(args, -1, &legacy, c, &alpha,
                                     &alphaMissing, nullptr)) {
            return false;
        }
        if (legacy &&
            (c[1].m_kind != c[0].m_kind || c[2].m_kind != c[0].m_kind)) {
            return false;
        }
        double rgb[3];
        for (int i = 0; i < 3; i++) {
            rgb[i] = clampTo(componentValue(c[i], 255), 0, 255) / 255;
        }
        setLegacyResult(pair, ColorInterpolation::Srgb, rgb, c, alpha,
                        alphaMissing);
        return true;
    }

    // hsl() | hsla(): css-color-4 #the-hsl-notation
    static bool parseHslFunction(const CSSTokenValue& args,
                                 CSSStyleValuePair* pair)
    {
        bool legacy;
        ColorComponent c[3];
        double alpha;
        bool alphaMissing;
        if (!parseFunctionComponents(args, 0, &legacy, c, &alpha, &alphaMissing,
                                     nullptr)) {
            return false;
        }
        if (legacy && (c[1].m_kind != ColorComponent::Percent ||
                       c[2].m_kind != ColorComponent::Percent)) {
            return false;
        }
        double hsl[3] = { componentValue(c[0], 0),
                          clampTo(componentValue(c[1], 100), 0, 100),
                          clampTo(componentValue(c[2], 100), 0, 100) };
        setLegacyResult(pair, ColorInterpolation::Hsl, hsl, c, alpha,
                        alphaMissing);
        return true;
    }

    // hwb(): css-color-4 #the-hwb-notation
    static bool parseHwbFunction(const CSSTokenValue& args,
                                 CSSStyleValuePair* pair)
    {
        bool legacy;
        ColorComponent c[3];
        double alpha;
        bool alphaMissing;
        if (!parseFunctionComponents(args, 0, &legacy, c, &alpha, &alphaMissing,
                                     nullptr) ||
            legacy) {
            return false;
        }
        double hwb[3] = { componentValue(c[0], 0),
                          clampTo(componentValue(c[1], 100), 0, 100),
                          clampTo(componentValue(c[2], 100), 0, 100) };
        setLegacyResult(pair, ColorInterpolation::Hwb, hwb, c, alpha,
                        alphaMissing);
        return true;
    }

    // lab() | lch() | oklab() | oklch(): css-color-4 #specifying-lab-lch and
    // #specifying-oklab-oklch. Kept as an ExtendedColor so the computed
    // value serializes in the same form.
    static bool parseLabFamily(ColorInterpolation::Space space,
                               const CSSTokenValue& args,
                               CSSStyleValuePair* pair)
    {
        bool polar = space == ColorInterpolation::Lch ||
                     space == ColorInterpolation::Oklch;
        bool ok = space == ColorInterpolation::Oklab ||
                  space == ColorInterpolation::Oklch;
        bool legacy;
        ColorComponent c[3];
        double alpha;
        bool alphaMissing;
        if (!parseFunctionComponents(args, polar ? 2 : -1, &legacy, c, &alpha,
                                     &alphaMissing, nullptr) ||
            legacy) {
            return false;
        }
        double lRef = ok ? 1 : 100;
        double abRef = ok ? 0.4 : 125;
        double cRef = ok ? 0.4 : 150;
        ExtendedColor color;
        color.m_legacy = false;
        color.m_space = space;
        color.m_c[0] = clampTo(componentValue(c[0], lRef), 0, lRef);
        if (polar) {
            color.m_c[1] = std::max(0.0, componentValue(c[1], cRef));
            color.m_c[2] = componentValue(c[2], 0);
            color.m_c[2] =
                std::fmod(std::fmod(color.m_c[2], 360.0) + 360.0, 360.0);
        } else {
            color.m_c[1] = componentValue(c[1], abRef);
            color.m_c[2] = componentValue(c[2], abRef);
        }
        color.m_alpha = alpha;
        for (int i = 0; i < 3; i++) {
            if (c[i].m_kind == ColorComponent::None) {
                color.m_missing |= 1 << i;
            }
        }
        if (alphaMissing) {
            color.m_missing |= 1 << 3;
        }
        pair->setUnresolvedColorValue(UnresolvedColor::createExtended(color));
        return true;
    }

    // color(): css-color-4 #color-function
    static bool parseColorFunction(const CSSTokenValue& args,
                                   CSSStyleValuePair* pair)
    {
        bool legacy;
        ColorComponent c[3];
        double alpha;
        bool alphaMissing;
        std::string spaceIdent;
        if (!parseFunctionComponents(args, -1, &legacy, c, &alpha,
                                     &alphaMissing, &spaceIdent)) {
            return false;
        }
        ColorInterpolation::Space space;
        if (!ColorInterpolation::parseSpace(spaceIdent, &space)) {
            return false;
        }
        switch (space) {
        case ColorInterpolation::Srgb:
        case ColorInterpolation::SrgbLinear:
        case ColorInterpolation::DisplayP3:
        case ColorInterpolation::DisplayP3Linear:
        case ColorInterpolation::A98Rgb:
        case ColorInterpolation::ProphotoRgb:
        case ColorInterpolation::Rec2020:
        case ColorInterpolation::XyzD50:
        case ColorInterpolation::XyzD65:
            break;
        case ColorInterpolation::Xyz:
            space = ColorInterpolation::XyzD65;
            break;
        default:
            // hsl, hwb, lab, ... are not <predefined-rgb> / <xyz-space>
            return false;
        }
        ExtendedColor color;
        color.m_legacy = false;
        color.m_space = space;
        for (int i = 0; i < 3; i++) {
            color.m_c[i] = componentValue(c[i], 1);
            if (c[i].m_kind == ColorComponent::None) {
                color.m_missing |= 1 << i;
            }
        }
        color.m_alpha = alpha;
        if (alphaMissing) {
            color.m_missing |= 1 << 3;
        }
        pair->setUnresolvedColorValue(UnresolvedColor::createExtended(color));
        return true;
    }

    static bool parseHexColor(const CSSTokenValue& str, CSSStyleValuePair* pair)
    {
        const char* s = str.data();
        const unsigned len = str.length();

        if (!(len == 9 || len == 7 || len == 5 || len == 4)) {
            return false;
        }
        for (unsigned i = 1; i < len; i++) {
            if (!(s[i] >= '0' && s[i] <= '9') &&
                !(s[i] >= 'A' && s[i] <= 'F') &&
                !(s[i] >= 'a' && s[i] <= 'f')) {
                return false;
            }
        }

        unsigned int r, g, b, a;
        if (len == 9) {
            sscanf(s, "#%02x%02x%02x%02x", &r, &g, &b, &a);
            pair->setColorValue(Unit::Color(r, g, b, a));
        } else if (len == 7) {
            sscanf(s, "#%02x%02x%02x", &r, &g, &b);
            pair->setColorValue(Unit::Color(r, g, b, 255));
        } else if (len == 5) {
            sscanf(s, "#%01x%01x%01x%01x", &r, &g, &b, &a);
            pair->setColorValue(Unit::Color(r * 17, g * 17, b * 17, a * 17));
        } else {
            sscanf(s, "#%01x%01x%01x", &r, &g, &b);
            pair->setColorValue(Unit::Color(r * 17, g * 17, b * 17, 255));
        }
        return true;
    }

    // <color> other than a <named-color>: hex or a color
    // function dispatched by name.
    static bool parseNonNamedColor(const CSSTokenValue& str,
                                   CSSStyleValuePair* pair)
    {
        if (str.length() == 0) {
            return false;
        }
        if (str.charAt(0) == '#') {
            return parseHexColor(str, pair);
        }

        std::string name;
        CSSTokenValue args;
        if (!splitFunction(str, name, args)) {
            return false;
        }
        if (name == "rgb" || name == "rgba") {
            return parseRgbFunction(args, pair);
        }
        if (name == "hsl" || name == "hsla") {
            return parseHslFunction(args, pair);
        }
        if (name == "hwb") {
            return parseHwbFunction(args, pair);
        }
        if (name == "lab") {
            return parseLabFamily(ColorInterpolation::Lab, args, pair);
        }
        if (name == "lch") {
            return parseLabFamily(ColorInterpolation::Lch, args, pair);
        }
        if (name == "oklab") {
            return parseLabFamily(ColorInterpolation::Oklab, args, pair);
        }
        if (name == "oklch") {
            return parseLabFamily(ColorInterpolation::Oklch, args, pair);
        }
        if (name == "color") {
            return parseColorFunction(args, pair);
        }
        if (name == "light-dark" || name == "color-mix") {
            // Color functions nest recursively; web content is untrusted, so
            // bound the depth before recursing into the arguments.
            if (parenthesisDepth(args) >= kMaxColorFunctionNesting) {
                return false;
            }
            Optional<UnresolvedColor*> color = name == "light-dark"
                                                   ? parseLightDark(args)
                                                   : parseColorMix(args);
            if (!color) {
                return false;
            }
            pair->setUnresolvedColorValue(color.value());
            return true;
        }
        return false;
    }

    static std::string asciiLowercase(const CSSTokenValue& s)
    {
        std::string r(s.data(), s.length());
        for (size_t i = 0; i < r.length(); i++) {
            r[i] = tolower(r[i]);
        }
        return r;
    }

    static void splitWords(const CSSTokenValue& s,
                           std::vector<CSSTokenValue>& words)
    {
        std::vector<CSSTokenValue> parts;
        splitTopLevel(s.trim(), ' ', parts);
        for (size_t i = 0; i < parts.size(); i++) {
            if (parts[i].length()) {
                words.push_back(parts[i]);
            }
        }
    }

    // <percentage [0,100]> of a color-mix() argument
    static bool parseMixPercent(const CSSTokenValue& s, double* percent)
    {
        // <number> per css-syntax-3: [+-]? digits [. digits]? | [+-]? . digits
        size_t n = s.length();
        if (n < 2 || s.charAt(n - 1) != '%') {
            return false;
        }
        size_t i = 0;
        if (s.charAt(0) == '+' || s.charAt(0) == '-') {
            i++;
        }
        size_t intDigits = 0, fracDigits = 0;
        bool dot = false;
        for (; i < n - 1; i++) {
            char c = s.charAt(i);
            if (c >= '0' && c <= '9') {
                (dot ? fracDigits : intDigits)++;
            } else if (c == '.' && !dot) {
                dot = true;
            } else {
                return false;
            }
        }
        if (intDigits + fracDigits == 0 || (dot && fracDigits == 0)) {
            return false;
        }
        double value = atof(std::string(s.data(), n - 1).c_str());
        if (value < 0 || value > 100) {
            return false;
        }
        *percent = value;
        return true;
    }

    // [ <color> && <percentage>? ]; `percent` is -1 when omitted
    static Optional<UnresolvedColor*> parseColorMixArgument(
        const CSSTokenValue& part, double* percent)
    {
        std::vector<CSSTokenValue> words;
        splitWords(part, words);
        *percent = -1;
        if (words.size() == 1) {
            return parseColorTree(words[0]);
        }
        if (words.size() == 2) {
            if (parseMixPercent(words[1], percent)) {
                return parseColorTree(words[0]);
            }
            if (parseMixPercent(words[0], percent)) {
                return parseColorTree(words[1]);
            }
        }
        return Optional<UnresolvedColor*>();
    }

    // color-mix(<color-interpolation-method>, <color> <p>?, <color> <p>?):
    // css-color-5 #color-mix
    static Optional<UnresolvedColor*> parseColorMix(const CSSTokenValue& args)
    {
        std::vector<CSSTokenValue> parts;
        splitTopLevel(args, ',', parts);
        if (parts.size() != 3) {
            return Optional<UnresolvedColor*>();
        }

        // in <color-space> [ <hue-interpolation-method> hue ]?
        std::vector<CSSTokenValue> words;
        splitWords(parts[0], words);
        if ((words.size() != 2 && words.size() != 4) ||
            asciiLowercase(words[0]) != "in") {
            return Optional<UnresolvedColor*>();
        }
        ColorInterpolation::Space space;
        if (!ColorInterpolation::parseSpace(asciiLowercase(words[1]), &space)) {
            return Optional<UnresolvedColor*>();
        }
        ColorInterpolation::HueMethod hue = ColorInterpolation::Shorter;
        if (words.size() == 4) {
            if (!ColorInterpolation::isPolar(space) ||
                !ColorInterpolation::parseHueMethod(asciiLowercase(words[2]),
                                                    &hue) ||
                asciiLowercase(words[3]) != "hue") {
                return Optional<UnresolvedColor*>();
            }
        }

        double p1, p2;
        Optional<UnresolvedColor*> first = parseColorMixArgument(parts[1], &p1);
        if (!first) {
            return Optional<UnresolvedColor*>();
        }
        Optional<UnresolvedColor*> second =
            parseColorMixArgument(parts[2], &p2);
        if (!second) {
            return Optional<UnresolvedColor*>();
        }
        // both percentages zero is invalid (css-color-5
        // #color-mix-percent-norm)
        if (p1 == 0 && p2 == 0) {
            return Optional<UnresolvedColor*>();
        }
        return UnresolvedColor::createColorMix(space, hue, first.value(), p1,
                                               second.value(), p2);
    }

    // A <color> nested in a color function, as an UnresolvedColor leaf or
    // subtree.
    static Optional<UnresolvedColor*> parseColorTree(const CSSTokenValue& str)
    {
        CSSStyleValuePair p;
        if (!parseColor(str, &p)) {
            return Optional<UnresolvedColor*>();
        }
        switch (p.valueKind()) {
        case CSSStyleValuePair::ValueKind::ColorValueKind: {
            // rebuilt from channels so an hsl() argument serializes as rgb()
            Unit::Color c = p.colorValue();
            return UnresolvedColor::createLiteral(
                Unit::Color(c.r(), c.g(), c.b(), c.a()));
        }
        case CSSStyleValuePair::ValueKind::NamedColorValueKind:
            if (p.namedColorValue() ==
                NamedColor::NamedColorValue::currentColor) {
                return UnresolvedColor::currentColor();
            }
            return UnresolvedColor::createNamed(p.namedColorValue());
        case CSSStyleValuePair::ValueKind::UnresolvedColorValueKind:
            return p.unresolvedColorValue();
        default:
            return Optional<UnresolvedColor*>();
        }
    }

    // light-dark(<color>, <color>): css-color-5 #light-dark
    static Optional<UnresolvedColor*> parseLightDark(const CSSTokenValue& args)
    {
        std::vector<CSSTokenValue> v;
        splitTopLevel(args, ',', v);
        if (v.size() != 2) {
            return Optional<UnresolvedColor*>();
        }
        Optional<UnresolvedColor*> light = parseColorTree(v[0].trim());
        if (!light) {
            return Optional<UnresolvedColor*>();
        }
        Optional<UnresolvedColor*> dark = parseColorTree(v[1].trim());
        if (!dark) {
            return Optional<UnresolvedColor*>();
        }
        return UnresolvedColor::createLightDark(light.value(), dark.value());
    }

    // Any <color>, named or not.
    static bool parseColor(const CSSTokenValue& str, CSSStyleValuePair* pair)
    {
        if (parseNonNamedColor(str, pair)) {
            return true;
        }
        return parseNamedColor(str, pair);
    }

    static bool parseNamedColor(const CSSTokenValue& str,
                                CSSStyleValuePair* pair)
    {
        if (str.equals("currentcolor")) {
            pair->setNamedColorValue(NamedColor::NamedColorValue::currentColor);
            return true;
        }
        NamedColor::NamedColorValue ret;
        if (NamedColor::parseNamedColor(str.data(), str.length(), ret)) {
            pair->setNamedColorValue(ret);
            return true;
        }

        return false;
    }

    static bool parseContentString(const char* str, size_t len, String** ret)
    {
        CSSPropertyParser parser((char*)str, len);
        if (parser.consumeContentStringAll()) {
            const CSSTokenValue& contents = parser.parsedString();
            *ret = unescapeString(contents.data(), contents.size());
            return true;
        }
        return false;
    }

    static bool parseAttr(const char* str, size_t len, String** ret)
    {
        CSSPropertyParser parser((char*)str, len);
        if (parser.consumeString(0)) {
            const CSSTokenValue& name = parser.parsedString();
            if (name == "attr" && parser.consumeIfNext('(')) {
                if (parser.consumeAttr() && parser.isEnd()) {
                    *ret = parser.parsedStringToGCString();
                    return true;
                }
            }
        }
        return false;
    }

    static bool parseCustomIdent(const char* str, size_t len, String** ret)
    {
        String* ident = String::fromUTF8(str, len);
        if (stringIsIdent(ident)) {
            *ret = ident;
            return true;
        }
        return false;
    }

    char* m_startPos;
    char* m_endPos;
    char* m_curPos;

    float m_parsedNumber;
    int32_t m_parsedInt32;
    CSSTokenValue m_parsedString;
    CSSTokenValue m_parsedFunctionContent;
};

class CSSParser;

#ifndef CSSTOKENSTRING_BUILTIN_BUFFER_SIZE
#define CSSTOKENSTRING_BUILTIN_BUFFER_SIZE 24
#endif

typedef GatherableString<CSSTOKENSTRING_BUILTIN_BUFFER_SIZE> CSSTokenString;

class CSSToken : public RefCounted<CSSToken>, public gc {
    friend class CSSParser;

    CSSToken(CSSParser* parser, char type)
    {
        m_parser = parser;
        m_type = type;
        m_unitType = UnitType::UnknownType;
        m_hasCharValue = false;
        m_hasNumberValue = false;
        m_hasStringValue = false;
        m_hasAlphabetNInUnit = false;
        m_hasSourceOfNumberValueDot = false;
        m_isClosedString = false;
    }

    CSSToken(CSSParser* parser, char type, CSSTokenString&& value)
        : m_stringValue(std::move(value))
    {
        m_parser = parser;
        m_type = type;
        m_unitType = UnitType::UnknownType;
        m_hasCharValue = false;
        m_hasNumberValue = false;
        m_hasStringValue = true;
        m_hasAlphabetNInUnit = false;
        m_hasSourceOfNumberValueDot = false;
        m_isClosedString = false;
    }

    CSSToken(CSSParser* parser, char type, char32_t value)
    {
        m_parser = parser;
        m_type = type;
        m_charValue = value;
        m_unitType = UnitType::UnknownType;
        m_stringValue.appendChar(value);
        m_hasStringValue = true;
        m_hasCharValue = true;
        m_hasNumberValue = false;
        m_hasAlphabetNInUnit = false;
        m_hasSourceOfNumberValueDot = false;
        m_isClosedString = false;
    }

    CSSToken(CSSParser* parser, char type, float number, CSSTokenString&& value,
             UnitType u, bool hasSourceOfNumberValueDot,
             bool hasAlphabetNInUnit)
        : m_stringValue(std::move(value))
    {
        m_parser = parser;
        m_type = type;
        m_numericValue = number;
        m_unitType = u;
        m_hasStringValue = true;
        m_hasCharValue = false;
        m_hasNumberValue = true;
        m_hasAlphabetNInUnit = hasAlphabetNInUnit;
        m_hasSourceOfNumberValueDot = hasSourceOfNumberValueDot;
        m_isClosedString = false;
    }

public:
    void* operator new(size_t size, CSSParser* parser);
    inline void operator delete(void* obj)
    {
    }
    inline void operator delete(void*, void*)
    {
    }
    ~CSSToken();

    static RefPtr<CSSToken> createNullToken(CSSParser* parser)
    {
        return adoptRef(new (parser) CSSToken(parser, CSSToken::NULL_TYPE));
    }

    static RefPtr<CSSToken> createToken(CSSParser* parser, char type)
    {
        return adoptRef(new (parser) CSSToken(parser, type));
    }

    static RefPtr<CSSToken> createStringValueToken(CSSParser* parser, char type,
                                                   CSSTokenString&& value)
    {
        return adoptRef(new (parser) CSSToken(parser, type, std::move(value)));
    }

    static RefPtr<CSSToken> createCharValueToken(CSSParser* parser, char type,
                                                 char32_t ch)
    {
        return adoptRef(new (parser) CSSToken(parser, type, ch));
    }

    static RefPtr<CSSToken> createNumberValueToken(
        CSSParser* parser, char type, float number, CSSTokenString&& source,
        UnitType u, bool hasSourceOfNumberValueDot, bool hasAlphabetNInUnit)
    {
        return adoptRef(new (parser) CSSToken(
            parser, type, number, std::move(source), u,
            hasSourceOfNumberValueDot, hasAlphabetNInUnit));
    }

    bool isNotNull()
    {
        return m_type;
    }

    bool isOfType(char aType, char32_t aValue)
    {
        return (m_type == aType && (!aValue || charValue() == aValue));
    }

    bool isOfType(char aType, const char* aValue)
    {
        return (m_type == aType &&
                (!aValue || value()->equalsIgnoreCase(aValue)));
    }

    bool isOfType(char aType)
    {
        return m_type == aType;
    }

    bool isNull()
    {
        return isOfType(CSSToken::NULL_TYPE);
    }

    bool isWhiteSpace(char32_t w = 0)
    {
        return isOfType(CSSToken::WHITESPACE_TYPE, w);
    }

    bool isString()
    {
        return isOfType(CSSToken::STRING_TYPE);
    }

    // A string token ended by its own quote. Its escapes are decoded, so a
    // quote or backslash inside it came from an escape.
    bool isClosedString()
    {
        return m_isClosedString;
    }

    void setClosedString()
    {
        m_isClosedString = true;
    }

    bool isComment()
    {
        return isOfType(CSSToken::COMMENT_TYPE);
    }

    bool isSGMLComment()
    {
        return isOfType(CSSToken::SGML_COMMENT_TYPE);
    }

    bool isNumber()
    {
        return isOfType(CSSToken::NUMBER_TYPE);
    }

    bool hasStringValue()
    {
        return m_hasStringValue;
    }

    bool hasSourceOfNumberValueDot()
    {
        return m_hasSourceOfNumberValueDot;
    }

    bool hasAlphabetNInUnit()
    {
        return m_hasAlphabetNInUnit;
    }

    bool isIdent()
    {
        return isOfType(CSSToken::IDENT_TYPE);
    }

    bool isIdent(char c)
    {
        char s[2] = { c, '\0' };
        return isOfType(CSSToken::IDENT_TYPE) && value()->equals(s);
    }

    bool isIdent(const char* s)
    {
        return isOfType(CSSToken::IDENT_TYPE) && value()->equalsIgnoreCase(s);
    }

    bool isFunction(const char* f = nullptr)
    {
        return isOfType(CSSToken::FUNCTION_TYPE, f);
    }

    bool isAtRule(const char* f = nullptr)
    {
        return isOfType(CSSToken::ATRULE_TYPE, f);
    }

    bool isIncludes()
    {
        return isOfType(CSSToken::INCLUDES_TYPE);
    }

    bool isDashmatch()
    {
        return isOfType(CSSToken::DASHMATCH_TYPE);
    }

    bool isBeginsmatch()
    {
        return isOfType(CSSToken::BEGINSMATCH_TYPE);
    }

    bool isEndsmatch()
    {
        return isOfType(CSSToken::ENDSMATCH_TYPE);
    }

    bool isContainsmatch()
    {
        return isOfType(CSSToken::CONTAINSMATCH_TYPE);
    }

    bool isSymbol(char32_t c = 0)
    {
        return isOfType(CSSToken::SYMBOL_TYPE, c);
    }

    bool isDimension()
    {
        return isOfType(CSSToken::DIMENSION_TYPE);
    }

    bool isPercentage()
    {
        return isOfType(CSSToken::PERCENTAGE_TYPE);
    }

    bool isHex()
    {
        return isOfType(CSSToken::HEX_TYPE);
    }

    bool isDimensionOfUnit(UnitType aUnit)
    {
        return (isDimension() && m_unitType == aUnit);
    }

    bool isLength()
    {
        STARFISH_ASSERT(m_hasNumberValue);
        switch (m_unitType) {
        case UnitType::Centimeters:
        case UnitType::Millimeters:
        case UnitType::QuarterMillimeters:
        case UnitType::Inches:
        case UnitType::Picas:
        case UnitType::Pixels:
        case UnitType::Ems:
        case UnitType::Exs:
        case UnitType::Points:
        case UnitType::Rems:
            return true;
        default:
            return false;
        }
    }

    bool isAngle()
    {
        STARFISH_ASSERT(m_hasNumberValue);
        switch (m_unitType) {
        case UnitType::Degrees:
        case UnitType::Radians:
        case UnitType::Gradians:
            return true;
        default:
            return false;
        }
    }

    char type()
    {
        return m_type;
    }

    CSSTokenString* value()
    {
        return &m_stringValue;
    }

    float numericValue()
    {
        STARFISH_ASSERT(m_hasNumberValue);
        return m_numericValue;
    }

    char32_t charValue()
    {
        STARFISH_ASSERT(m_hasCharValue);
        return m_charValue;
    }

    UnitType unitType()
    {
        STARFISH_ASSERT(m_hasNumberValue);
        return m_unitType;
    }

    static const char NULL_TYPE = 0;
    static const char WHITESPACE_TYPE = 1;
    static const char STRING_TYPE = 2;
    static const char COMMENT_TYPE = 3;
    static const char NUMBER_TYPE = 4;
    static const char IDENT_TYPE = 5;
    static const char FUNCTION_TYPE = 6;
    static const char ATRULE_TYPE = 7;
    static const char INCLUDES_TYPE = 8;
    static const char DASHMATCH_TYPE = 9;
    static const char BEGINSMATCH_TYPE = 10;
    static const char ENDSMATCH_TYPE = 11;
    static const char CONTAINSMATCH_TYPE = 12;
    static const char SYMBOL_TYPE = 13;
    static const char DIMENSION_TYPE = 14;
    static const char PERCENTAGE_TYPE = 15;
    static const char HEX_TYPE = 16;
    static const char SGML_COMMENT_TYPE = 17;

protected:
    unsigned char m_type : 8;
    UnitType m_unitType : 8;
    bool m_hasNumberValue : 1;
    bool m_hasCharValue : 1;
    bool m_hasStringValue : 1;
    bool m_hasSourceOfNumberValueDot : 1;
    bool m_hasAlphabetNInUnit : 1;
    bool m_isClosedString : 1;

    CSSParser* m_parser;
    CSSTokenString m_stringValue;
    union {
        float m_numericValue;
        char32_t m_charValue;
    };
};

#define ENUM_MEDIA_FEATURES(F)                                               \
    F(AspectRatio, "aspect-ratio", aspectRatio, NoPrefix)                    \
    F(MaxAspectRatio, "max-aspect-ratio", aspectRatio, MaxPrefix)            \
    F(MinAspectRatio, "min-aspect-ratio", aspectRatio, MinPrefix)            \
    F(Height, "height", height, NoPrefix)                                    \
    F(MaxHeight, "max-height", height, MaxPrefix)                            \
    F(MinHeight, "min-height", height, MinPrefix)                            \
    F(Orientation, "orientation", orientation, NoPrefix)                     \
    F(Resolution, "resolution", resolution, NoPrefix)                        \
    F(MaxResolution, "max-resolution", resolution, MaxPrefix)                \
    F(MinResolution, "min-resolution", resolution, MinPrefix)                \
    F(Width, "width", width, NoPrefix)                                       \
    F(MaxWidth, "max-width", width, MaxPrefix)                               \
    F(MinWidth, "min-width", width, MinPrefix)                               \
    F(DeviceAspectRatio, "device-aspect-ratio", deviceAspectRatio, NoPrefix) \
    F(MaxDeviceAspectRatio, "max-device-aspect-ratio", deviceAspectRatio,    \
      MaxPrefix)                                                             \
    F(MinDeviceAspectRatio, "min-device-aspect-ratio", deviceAspectRatio,    \
      MinPrefix)                                                             \
    F(DeviceHeight, "device-height", deviceHeight, NoPrefix)                 \
    F(MaxDeviceHeight, "max-device-height", deviceHeight, MaxPrefix)         \
    F(MinDeviceHeight, "min-device-height", deviceHeight, MinPrefix)         \
    F(DeviceWidth, "device-width", deviceWidth, NoPrefix)                    \
    F(MaxDeviceWidth, "max-device-width", deviceWidth, MaxPrefix)            \
    F(MinDeviceWidth, "min-device-width", deviceWidth, MinPrefix)            \
    F(AnyHover, "any-hover", hover, NoPrefix)                                \
    F(AnyPointer, "any-pointer", pointer, NoPrefix)                          \
    F(Color, "color", color, NoPrefix)                                       \
    F(DisplayMode, "display-mode", displayMode, NoPrefix)                    \
    F(MaxColor, "max-color", color, MaxPrefix)                               \
    F(MinColor, "min-color", color, MinPrefix)                               \
    F(ColorIndex, "color-index", colorIndex, NoPrefix)                       \
    F(MaxColorIndex, "max-color-index", colorIndex, MaxPrefix)               \
    F(MinColorIndex, "min-color-index", colorIndex, MinPrefix)               \
    F(Grid, "grid", grid, NoPrefix)                                          \
    F(Hover, "hover", hover, NoPrefix)                                       \
    F(Monochrome, "monochrome", monochrome, NoPrefix)                        \
    F(MaxMonochrome, "max-monochrome", monochrome, MaxPrefix)                \
    F(MinMonochrome, "min-monochrome", monochrome, MinPrefix)                \
    F(OverflowBlock, "overflow-block", overflowBlock, NoPrefix)              \
    F(OverflowInline, "overflow-inline", overflowInline, NoPrefix)           \
    F(Pointer, "pointer", pointer, NoPrefix)                                 \
    F(Scan, "scan", scan, NoPrefix)                                          \
    F(Scripting, "scripting", scripting, NoPrefix)                           \
    F(Update, "update", update, NoPrefix)                                    \
    F(PrefersColorScheme, "prefers-color-scheme", prefersColorScheme,        \
      NoPrefix)                                                              \
    F(PrefersReducedMotion, "prefers-reduced-motion", prefersReducedMotion,  \
      NoPrefix)

enum MediaFeature {
    MediaFeatureNone,
#define ADD_MEDIA_FEATURE(name, ...) MediaFeature##name,
    ENUM_MEDIA_FEATURES(ADD_MEDIA_FEATURE)
#undef ADD_MEDIA_FEATURE
        MediaFeatureViewportDependentStart = MediaFeatureAspectRatio,
    MediaFeatureViewportDependentEnd = MediaFeatureMinWidth,
    MediaFeatureDeviceDependentStart = MediaFeatureDeviceAspectRatio,
    MediaFeatureDeviceDependentEnd = MediaFeatureMinDeviceWidth
};

class CSSScanner;
class MediaQueryExp;

class MediaQueryData {
private:
    MediaQuery::RestrictorType m_restrictor;
    String* m_mediaType;
    GCVector<MediaQueryExp*> m_expressions;
    MediaFeature m_mediaFeature;
    GCVector<RefPtr<CSSToken>> m_valueList;
    bool m_mediaTypeSet;

public:
    MediaQueryData();
    void clear();
    bool addExpression();
    bool tryAddParserToken(RefPtr<CSSToken>);
    void setMediaType(String*);
    MediaQuery* mediaQuery();

    inline bool currentMediaQueryChanged() const
    {
        return (m_restrictor != MediaQuery::None || m_mediaTypeSet ||
                m_expressions.size() > 0);
    }

    inline MediaQuery::RestrictorType restrictor()
    {
        return m_restrictor;
    }
    inline void setRestrictor(MediaQuery::RestrictorType restrictor)
    {
        m_restrictor = restrictor;
    }
    inline void setMediaFeature(MediaFeature mediaFeature)
    {
        m_mediaFeature = mediaFeature;
    }
};

class StyleRuleMedia;
class StyleRuleImport;
class StyleRuleFontFace;
class StyleRuleSupports;
class StyleRuleCounterStyle;
class CounterStyle;
class StyleRuleNamespace;
class StyleRuleKeyframes;

#ifndef CSSTOKEN_POOL_INITIAL_SIZE
#define CSSTOKEN_POOL_INITIAL_SIZE 24
#endif

struct CSSSelectorPoolKey {
    CSSSelector::Type m_type : 4;
    CSSSelector::PseudoType m_pseudotype : 7;
    CSSSelector::AttributeMatchType m_attributeMatch : 1;
    AtomicString m_selectorText;
};

} // namespace Starfish

namespace std {
template <>
struct hash<Starfish::CSSSelectorPoolKey> {
    size_t operator()(Starfish::CSSSelectorPoolKey const& x) const
    {
        return reinterpret_cast<size_t>(x.m_selectorText.string());
    }
};

template <>
struct equal_to<Starfish::CSSSelectorPoolKey> {
    bool operator()(Starfish::CSSSelectorPoolKey const& a,
                    Starfish::CSSSelectorPoolKey const& b) const
    {
        return memcmp(&a, &b, sizeof(Starfish::CSSSelectorPoolKey)) == 0;
    }
};

} // namespace std

namespace Starfish {

using CSSSelectorPool = GCUnorderedMap<CSSSelectorPoolKey, CSSSelector*>;

class Node;

class CSSParser : public gc {
    STARFISH_MAKE_STACK_ALLOCATED();
    friend class CSSToken;

public:
    enum NumericSign {
        NoSign,
        PlusSign,
        MinusSign,
    };

    enum LogicOp {
        And,
        Or,
        Not,
    };

    enum TruthOp {
        False = 0,
        True = 1,
        Paren = 3,
    };

    enum AllowedRulesType {
        // As per css-syntax, css-cascade and css-namespaces, @charset rules
        // must come first, followed by @import then @namespace.
        // AllowImportRules actually means we allow @import and any rules they
        // may follow it, i.e. @namespace rules and regular rules.
        // AllowCharsetRules and AllowNamespaceRules behave similarly.
        AllowCharsetRules,
        AllowImportRules,
        AllowNamespaceRules,
        RegularRules,
        KeyframeRules,
        ApplyRules, // For @apply inside style rules
        NoRules,    // For parsing at-rules inside declaration lists
    };

    enum RuleListType { TopLevelRuleList, RegularRuleList, KeyframesRuleList };

    enum ParseResult { Consumed, ErrorFounded, Failed };

    CSSParser(Node* origin);
    CSSParser(ExecutionContext* executionContext);
    inline ~CSSParser()
    {
        m_isPoolEnabled = false;
    }

    Starfish* starfish();

    // The CSSStyleSheet this parser's output namespace declarations
    // (@namespace) get registered into, and prefixes get resolved against.
    // Neither constructor can supply this: `Node* origin` is the owning
    // <style>/<link> element, not the sheet itself, and `ExecutionContext*`
    // is document-wide (a document can hold many sheets). Left null for
    // parsing contexts that have no single owning sheet (querySelector,
    // Element.matches, CSS.supports) -- see call sites in CSSStyleSheet.cpp /
    // CSSStyleRule.cpp for where this is set.
    void setStyleSheet(CSSStyleSheet* sheet)
    {
        m_styleSheet = sheet;
    }

    void parseStyleSheet(String* sourceString, CSSStyleSheet* target);
    bool parseSupportCondition(String* str);
    void parseRules(RefPtr<CSSToken> token, GCVector<StyleRuleBase*>& rootRule,
                    RuleListType ruleListType, bool isInsertedByUser = false);
    void parseStyleDeclaration(String* str, CSSStyleDeclaration* declaration);
    void parseFontFaceDeclaration(String* str,
                                  CSSStyleDeclaration* declaration);
    ParseResult parseStyleDeclarations(
        CSSStyleDeclaration*& declarations, bool& valid,
        bool& invalidDeclaration, bool hasSelector, bool validSelector,
        bool isQueryingSelector,
        GCVector<StyleRuleBase*>* nestedRules = nullptr);
    ParseResult parseStyleRule(RefPtr<CSSToken> aToken,
                               GCVector<StyleRuleBase*>& rules,
                               AllowedRulesType allowedRules,
                               GCVector<CSSSelectorList*>* sList,
                               bool isQueryingSelector = false);
    RefPtr<CSSToken> makeToken(String* str);
    StyleRuleMedia* parseMediaRule(bool isInsertedByUser);
    MediaQuerySet* parseMediaQuery();
    StyleRuleImport* parseImportRule();
    StyleRuleFontFace* parseFontFaceRule();
    StyleRuleSupports* parseSupportsRule();
    StyleRuleCounterStyle* parseCounterStyleRule();
    StyleRuleProperty* parsePropertyRule();
    StyleRuleBase* parseLayerRule();
    StyleRuleContainer* parseContainerRule();
    // Reads a <layer-name>; |token| becomes the token after it.
    bool parseLayerName(RefPtr<CSSToken>& token, CascadeLayerName& name);
    // Reads the layer keyword or function of an @import rule, if any.
    Optional<CascadeLayerName*> parseImportLayer();
    // The anonymous counter style of a symbols() function in |text|.
    Optional<CounterStyle*> parseSymbolsFunction(String* text);
    // Parses |text| holding a single @counter-style rule.
    StyleRuleCounterStyle* parseCounterStyleRule(String* text);
    StyleRuleNamespace* parseNamespaceRule();
    ParseResult parseKeyframeStyleRule(RefPtr<CSSToken>& token,
                                       GCVector<StyleRuleBase*>& rootRule,
                                       AllowedRulesType allowedRules);
    StyleRuleKeyframes* parseKeyframesRule();
    Optional<String*> parseURLString();
    void consumeComponentValue(RefPtr<CSSToken>& token);
    bool parseKeyframeSelectorList(RefPtr<CSSToken>& token,
                                   GCAtomicVector<double>& selectorList);
    void parseSelector(GCVector<CSSSelectorList*>& list, bool& validSelector);

    // CSS Nesting (https://drafts.csswg.org/css-nesting-1/): style rules
    // nested inside a style rule. Nested selectors are desugared at parse
    // time into plain top-level-equivalent selectors, so neither the rule
    // storage nor the style resolver needs nesting awareness.
    // currentTokenStartsNestedRule() is a cheap pre-filter before the
    // try-parse in parseNestedStyleRule(); it never skips a declaration
    // that cannot start a qualified rule.
    bool currentTokenStartsNestedRule();
    ParseResult parseNestedStyleRule(GCVector<StyleRuleBase*>& rules);
    ParseResult parseNestedRuleAfterDeclarations(
        GCVector<StyleRuleBase*>& rules, CSSStyleDeclaration*& declarations,
        const GCVector<CSSSelectorList*>& parentSelectors, bool first);
    CSSSelector* getNestingSelector();
    static bool isNestingSelectorItem(CSSSelector* selector);
    // Splices one nested selector branch into one parent branch: every &
    // item is replaced by the parent branch's item list, and a nested branch
    // without & implicitly becomes a descendant of the parent branch.
    static CSSSelectorList* combineNestedSelectorBranch(
        CSSSelectorList* parentBranch, CSSSelectorList* nestedBranch);
    GCVector<CSSSelectorList*>* nestingContextFor(
        GCVector<CSSSelectorList*>* branches);
    uint64_t nestingMatchWeight(CSSSelectorList* branch);

    bool parseSupportsCondition(); // for supports rule

private:
    RefPtr<CSSToken> getToken(bool aSkipWS, bool aSkipComment,
                              bool isURL = false, bool preserveSource = false);
    RefPtr<CSSToken> currentToken();
    void ungetToken();
    void preserveState();
    void restoreState();
    void forgetState();
    RefPtr<CSSToken> lookAhead(bool aSkipWS, bool aSkipComment);

    // `stripSubjectDefaultNamespace`: Selectors-4's default-namespace rule
    // exempts the *subject* (rightmost) compound of each :is()/:where()/
    // :not() branch, unless that compound has its own explicit type/
    // universal selector -- see stripImplicitDefaultNamespaceFromSubject().
    // Callers outside those pseudo-class arguments (top-level rule
    // selectors) must NOT set this.
    bool parseComplexSelectorList(GCVector<CSSSelectorList*>& sList,
                                  bool stripSubjectDefaultNamespace = false,
                                  bool relative = false);
    void parseForgivingSelectorList(GCVector<CSSSelectorList*>& list,
                                    size_t branchStart);
    void parseComplexSelector(CSSSelectorList* selectorList,
                              bool relative = false);
    void parseCompoundSelector(CSSSelectorList* selectorList);
    // Removes a compound's leading implicit default-namespace universal
    // selector (added by parseCompoundSelector()) if it turns out to be the
    // subject of a :is()/:where()/:not() branch -- a no-op if the compound
    // has an explicit type/universal selector of its own, or no implicit
    // one was added.
    void stripImplicitDefaultNamespaceFromSubject(
        CSSSelectorList* selectorList);
    CSSSelectorListItem::RelationType parseCombinator();
    // Parses a type-selector or universal-selector name, one of:
    // `name`, `*`, `prefix|name`, `*|name`, `|name` (explicit no-namespace),
    // `prefix|*`, `*|*`. `hasPrefix`/`prefix` report whether a `|` separator
    // was present and the (possibly empty, possibly `*`) text before it --
    // `prefix` is untouched when `hasPrefix` comes back false.
    bool parseName(CSSTokenString& name, bool& hasPrefix,
                   CSSTokenString& prefix);
    CSSSelector* getSimpleSelector();
    CSSSelector* getIdSelector();
    CSSSelector* getClassSelector();
    CSSSelector* getAttributeSelector();
    CSSSelector* getPseudoSelector();
    Optional<AtomicString> determineNamespace(const CSSTokenString& prefix);
    void prependTypeSelectorIfNeeded(String* namespacePrefix,
                                     String* elementName,
                                     CSSSelector* compoundSelector);
    unsigned extractCompoundFlags(CSSSelector* simpleSelector);
    bool selectorArgumentsContainPseudoElement(
        const GCVector<CSSSelectorList*>& args);
    bool getANPlusB(std::pair<int, int>& result);
    CSSSelector::Type getAttributeMatch(RefPtr<CSSToken> token);
    CSSSelector::AttributeMatchType getAttributeFlags();
    String* getStringWithoutQuotationMarks(const CSSTokenString& value);

    CSSTokenString parseDefaultPropertyValue(RefPtr<CSSToken> token,
                                             bool preserveSource = false);
    ParseResult parseDeclaration(RefPtr<CSSToken> aToken,
                                 CSSStyleDeclaration* declaration,
                                 bool allowSrcProperty = false);
    void parseDeclarationList(String* str, CSSStyleDeclaration* declaration,
                              bool allowSrcProperty);
    void addUnknownAtRule();
    void reportError(const char* aMsg);
    bool parseCharsetRule(GCVector<StyleRuleBase*>& rules);
    static CSSTokenString combineAndTrimTokenValues(
        const GCVector<RefPtr<CSSToken>>& list, bool preserveSource);
    bool isBlockStart(RefPtr<CSSToken> token) const;
    bool isBlockEnd(RefPtr<CSSToken> token) const;

    bool m_preserveWS;
    bool m_preserveComments;
    Node* m_origin;
    ExecutionContext* m_executionContext;
    Optional<CSSStyleSheet*> m_styleSheet;
    GCVector<RefPtr<CSSToken>> m_preservedTokens;

    Document* document();
    CSSScanner* m_scanner;
    RefPtr<CSSToken> m_lookAhead;
    RefPtr<CSSToken> m_token;
    String* m_error;
    bool m_failedParsing;
    bool m_insideHas = false;
    // Set by parseCompoundSelector() when the compound it just parsed got an
    // implicit default-namespace universal selector prepended (no explicit
    // type/universal selector of its own) -- see
    // stripImplicitDefaultNamespaceFromSubject().
    bool m_lastCompoundAddedImplicitDefaultNamespace;
    // Functional pseudo-classes and @supports conditions nest recursively.
    // Selectors and css-conditional set no depth limit, but web content is
    // untrusted: past this depth the selector or condition is invalid
    // instead of overflowing the native stack.
    static const unsigned kMaxNestingDepth = 32;
    unsigned m_nestingDepth;

    // CSS Nesting: stack of the parent style rule's selector branches while
    // a style rule's block is being parsed. The top entry is the innermost
    // enclosing rule; an empty stack means a top-level rule, where & is
    // :scope (see getNestingSelector()).
    GCVector<GCVector<CSSSelectorList*>*> m_nestingSelectorContexts;
    // Selector items all nested rules of this parse have desugared to, so
    // sibling rules under a large parent list cannot multiply without bound.
    uint64_t m_nestedSelectorItems;
    // The :is() selectors nestingContextFor() made to stand in for large
    // parent lists in this parse (author-written ones are not in it).
    GCUnorderedSet<CSSSelector*> m_nestingStandIns;

    // Media Query
    enum MediaQueryParserType {
        MediaQuerySetParser,
        MediaConditionParser,
    };

    void initParseMediaQuery(MediaQueryParserType parserType);

    void processToken(RefPtr<CSSToken> token);

    void readRestrictor(RefPtr<CSSToken>);
    void readMediaNot(RefPtr<CSSToken>);
    void readMediaType(RefPtr<CSSToken>);
    void readAnd(RefPtr<CSSToken>);
    void readFeatureStart(RefPtr<CSSToken>);
    void readFeature(RefPtr<CSSToken>);
    void readFeatureColon(RefPtr<CSSToken>);
    void readFeatureValue(RefPtr<CSSToken>);
    void readFeatureEnd(RefPtr<CSSToken>);
    void skipUntilComma(RefPtr<CSSToken>);
    void skipUntilBlockEnd(RefPtr<CSSToken>);
    void done(RefPtr<CSSToken>);

    using State = void (CSSParser::*)(RefPtr<CSSToken>);

    void setStateAndRestrict(State, MediaQuery::RestrictorType);
    void handleBlocks(RefPtr<CSSToken> token);
    void handleToken(RefPtr<CSSToken> token);

    State m_state;
    MediaQueryParserType m_parserType;
    MediaQueryData m_mediaQueryData;
    MediaQuerySet* m_querySet;

    const static State ReadRestrictor;
    const static State ReadMediaNot;
    const static State ReadMediaType;
    const static State ReadAnd;
    const static State ReadFeatureStart;
    const static State ReadFeature;
    const static State ReadFeatureColon;
    const static State ReadFeatureValue;
    const static State ReadFeatureEnd;
    const static State SkipUntilComma;
    const static State SkipUntilBlockEnd;
    const static State Done;

    // Token memory pool variables
    bool m_isPoolEnabled;
    CSSToken* m_initialTokenMemoryPool[CSSTOKEN_POOL_INITIAL_SIZE];
    size_t m_initialTokenMemoryPoolSize;
    GCVector<CSSToken*> m_tokenMemoryPool;
    char m_tokenInnerPool[CSSTOKEN_POOL_INITIAL_SIZE * sizeof(CSSToken)];
    unsigned m_blockLevel;
    // Bounds parseRules() recursion through nested @media/@supports blocks
    // and parseNestedStyleRule() recursion. CSS sets no limit; past it the
    // nested rule is dropped as invalid instead of overflowing the stack.
    unsigned m_blockNestingDepth;
    static const unsigned kMaxBlockNestingDepth = 256;

    // for supports rule
    bool parseSupportsNegation();
    bool parseSupportsConnectives(String* conjoiner);
    bool parseGroupRuleBody(GCVector<StyleRuleBase*>& rules);
    bool parseSupportsConditionInParen();
    bool parseSupportsConditionInParenSub();
    bool parseSupportsDeclarationCondition();
    bool parseGeneralEnclosed();
    bool doLogicOperation();
    GCVector<TruthOp> m_supportOperandStack;
    GCVector<LogicOp> m_supportOperatorStack;

    CSSSelector* getSelector(const CSSSelectorPoolKey& key);
    CSSSelector* setSelectorRelationIsAffectedByPseudoContent(
        CSSSelector* selector);
    CSSSelectorPool m_selectorPool;

    void init();
};

struct MediaQueryExpValue {
    String* id;
    double value;
    UnitType unit;
    unsigned numerator;
    unsigned denominator;

    bool isID;
    bool isValue;
    bool isRatio;

    MediaQueryExpValue()
        : id(String::emptyString)
        , value(0)
        , unit(UnitType::UnknownType)
        , numerator(0)
        , denominator(1)
        , isID(false)
        , isValue(false)
        , isRatio(false)
    {
    }

    bool isValid() const
    {
        return (isID || isValue || isRatio);
    }
    String* cssText() const;
    bool equals(const MediaQueryExpValue& expValue) const
    {
        if (isID) {
            return (id->equals(expValue.id));
        }
        if (isValue) {
            return (value == expValue.value);
        }
        if (isRatio) {
            return (numerator == expValue.numerator &&
                    denominator == expValue.denominator);
        }
        return !expValue.isValid();
    }
};

class MediaQueryExp : public gc {
public:
    static MediaQueryExp* createIfValid(MediaFeature mediaFeature,
                                        const GCVector<RefPtr<CSSToken>>&);
    ~MediaQueryExp();

    MediaFeature mediaFeature()
    {
        return m_mediaFeature;
    }

    MediaQueryExpValue expValue()
    {
        return m_expValue;
    }

    bool operator==(const MediaQueryExp& other) const;

    bool isViewportDependent() const;

    bool isDeviceDependent() const;

    MediaQueryExp(MediaQueryExp& other);

    String* serialize() const;

protected:
    MediaQueryExp(MediaFeature mediaFeature, MediaQueryExpValue expValue);

    MediaFeature m_mediaFeature;
    MediaQueryExpValue m_expValue;
};
} // namespace Starfish

#endif
