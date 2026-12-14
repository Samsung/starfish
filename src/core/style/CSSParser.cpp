/*
 * Copyright (c) 2016-present Samsung Electronics Co., Ltd
 * (C) 1999-2003 Lars Knoll (knoll@kde.org)
 * Copyright (C) 2004, 2005, 2006, 2007, 2008, 2012 Apple Inc. All rights
 * reserved.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Library General Public License for more details.
 *
 * You should have received a copy of the GNU Library General Public License
 * along with this library; see the file COPYING.LIB.  If not, write to
 * the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301, USA.
 */
/* ***** BEGIN LICENSE BLOCK *****
 * Version: MPL 1.1/GPL 2.0/LGPL 2.1
 *
 * The contents of this file are subject to the Mozilla Public License Version
 * 1.1 (the "License"); you may not use this file except in compliance with
 * the License. You may obtain a copy of the License at
 * http://www.mozilla.org/MPL/
 *
 * Software distributed under the License is distributed on an "AS IS" basis,
 * WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License
 * for the specific language governing rights and limitations under the
 * License.
 *
 * The Original Code is mozilla.org code.
 *
 * The Initial Developer of the Original Code is
 * Netscape Communications Corporation.
 * Portions created by the Initial Developer are Copyright (C) 1998
 * the Initial Developer. All Rights Reserved.
 *
 * Contributor(s):
 *   emk <VYV03354@nifty.ne.jp>
 *   Daniel Glazman <glazman@netscape.com>
 *   L. David Baron <dbaron@dbaron.org>
 *   Boris Zbarsky <bzbarsky@mit.edu>
 *   Mats Palmgren <mats.palmgren@bredband.net>
 *   Christian Biesinger <cbiesinger@web.de>
 *   Jeff Walden <jwalden+code@mit.edu>
 *   Jonathon Jongsma <jonathon.jongsma@collabora.co.uk>, Collabora Ltd.
 *   Siraj Razick <siraj.razick@collabora.co.uk>, Collabora Ltd.
 *   Daniel Glazman <daniel.glazman@disruptive-innovations.com>
 *
 * Alternatively, the contents of this file may be used under the terms of
 * either of the GNU General Public License Version 2 or later (the "GPL"),
 * or the GNU Lesser General Public License Version 2.1 or later (the "LGPL"),
 * in which case the provisions of the GPL or the LGPL are applicable instead
 * of those above. If you wish to allow use of your version of this file only
 * under the terms of either the GPL or the LGPL, and not to allow others to
 * use your version of this file under the terms of the MPL, indicate your
 * decision by deleting the provisions above and replace them with the notice
 * and other provisions required by the GPL or the LGPL. If you do not delete
 * the provisions above, a recipient may use your version of this file under
 * the terms of any one of the MPL, the GPL or the LGPL.
 *
 * ***** END LICENSE BLOCK ***** */

#include "StarfishConfig.h"
#include "Starfish.h"
#include "core/dom/Element.h"
#include "core/dom/Document.h"
#include "core/page/Window.h"
#include "core/style/CSSParser.h"
#include "core/style/CSSStyleDeclaration.h"
#include "core/style/CSSStyleLookupTrie.h"
#include "core/style/CSSStyleSheet.h"
#include "core/style/StyleRule.h"

namespace Starfish {

constexpr char kCHARSET_RULE_MISSING_SEMICOLON[] =
    "Missing semicolon at the end of @charset rule";
constexpr char kCHARSET_RULE_CHARSET_IS_STRING[] =
    "The charset in the @charset rule should be a string";
constexpr char kCHARSET_RULE_MISSING_WS[] =
    "Missing mandatory whitespace after @charset";

constexpr unsigned char CSS_ESCAPE = '\\';

constexpr char IS_HEX_DIGIT = 1;
constexpr char START_IDENT = 2;
constexpr char IS_IDENT = 4;
constexpr char IS_WHITESPACE = 8;

constexpr char W = IS_WHITESPACE;
constexpr char I = IS_IDENT;
constexpr char S = START_IDENT;
constexpr char SI = IS_IDENT | START_IDENT;
constexpr char XI = IS_IDENT | IS_HEX_DIGIT;
constexpr char XSI = IS_IDENT | START_IDENT | IS_HEX_DIGIT;

size_t countLF(String* s)
{
    size_t cnt = 1;
    for (size_t i = 0; i < s->length(); i++) {
        if (s->charAt(i) == '\n') {
            cnt++;
        }
    }
    return cnt;
}

constexpr char kLexTable[] = {
    0,  0,   0,   0,   0,   0,   0,   0,  0,  W,  W,  0,  W,  W,  0,  0,
    0,  0,   0,   0,   0,   0,   0,   0,  0,  0,  0,  0,  0,  0,  0,  0,
    W,  0,   0,   0,   0,   0,   0,   0,  0,  0,  0,  0,  0,  I,  0,  0,
    XI, XI,  XI,  XI,  XI,  XI,  XI,  XI, XI, XI, 0,  0,  0,  0,  0,  0,
    0,  XSI, XSI, XSI, XSI, XSI, XSI, SI, SI, SI, SI, SI, SI, SI, SI, SI,
    SI, SI,  SI,  SI,  SI,  SI,  SI,  SI, SI, SI, SI, 0,  S,  0,  0,  SI,
    0,  XSI, XSI, XSI, XSI, XSI, XSI, SI, SI, SI, SI, SI, SI, SI, SI, SI,
    SI, SI,  SI,  SI,  SI,  SI,  SI,  SI, SI, SI, SI, 0,  0,  0,  0,  0,
    0,  0,   0,   0,   0,   0,   0,   0,  0,  0,  0,  0,  0,  0,  0,  0,
    0,  0,   0,   0,   0,   0,   0,   0,  0,  0,  0,  0,  0,  0,  0,  0,
    0,  SI,  SI,  SI,  SI,  SI,  SI,  SI, SI, SI, SI, SI, SI, SI, SI, SI,
    SI, SI,  SI,  SI,  SI,  SI,  SI,  SI, SI, SI, SI, SI, SI, SI, SI, SI,
    SI, SI,  SI,  SI,  SI,  SI,  SI,  SI, SI, SI, SI, SI, SI, SI, SI, SI,
    SI, SI,  SI,  SI,  SI,  SI,  SI,  SI, SI, SI, SI, SI, SI, SI, SI, SI,
    SI, SI,  SI,  SI,  SI,  SI,  SI,  SI, SI, SI, SI, SI, SI, SI, SI, SI,
    SI, SI,  SI,  SI,  SI,  SI,  SI,  SI, SI, SI, SI, SI, SI, SI, SI, SI
};
constexpr size_t kLexTableSize = sizeof kLexTable / sizeof(int);

const char* unitTypeToString(UnitType type)
{
    switch (type) {
    case UnitType::Number:
    case UnitType::Integer:
    case UnitType::UserUnits:
        return "";
    case UnitType::Percentage:
        return "%";
    case UnitType::Ems:
        return "em";
    case UnitType::Exs:
        return "ex";
    case UnitType::Rems:
        return "rem";
    case UnitType::Chs:
        return "ch";
    case UnitType::Pixels:
        return "px";
    case UnitType::Centimeters:
        return "cm";
    case UnitType::DotsPerPixel:
        return "dppx";
    case UnitType::DotsPerInch:
        return "dpi";
    case UnitType::DotsPerCentimeter:
        return "dpcm";
    case UnitType::Millimeters:
        return "mm";
    case UnitType::QuarterMillimeters:
        return "q";
    case UnitType::Inches:
        return "in";
    case UnitType::Points:
        return "pt";
    case UnitType::Picas:
        return "pc";
    case UnitType::Degrees:
        return "deg";
    case UnitType::Radians:
        return "rad";
    case UnitType::Gradians:
        return "grad";
    case UnitType::Milliseconds:
        return "ms";
    case UnitType::Seconds:
        return "s";
    case UnitType::Hertz:
        return "hz";
    case UnitType::Kilohertz:
        return "khz";
    case UnitType::Turns:
        return "turn";
    case UnitType::Fraction:
        return "fr";
    case UnitType::ViewportWidth:
        return "vw";
    case UnitType::ViewportHeight:
        return "vh";
    case UnitType::DynamicViewportHeight:
        return "dvh";
    case UnitType::ViewportMin:
        return "vmin";
    case UnitType::ViewportMax:
        return "vmax";
    case UnitType::UnknownType:
    case UnitType::ValueID:
    case UnitType::Calc:
    case UnitType::CalcPercentageWithNumber:
    case UnitType::CalcPercentageWithLength:
        break;
    };
    STARFISH_ASSERT_NOT_REACHED();
    return "";
}

bool CSSPropertyParser::consumeFunctionContent()
{
    auto isWhitespace = [](char c) {
        return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
    };
    auto skipWhitespace = [&]() {
        while (m_curPos < m_endPos && isWhitespace(*m_curPos)) {
            m_curPos++;
        }
    };
    auto appendCodePoint = [&](char32_t code) {
        char bytes[4];
        size_t length = utf32ToUtf8(code, bytes);
        m_parsedFunctionContent.append(bytes, length);
    };
    auto hexValue = [](unsigned char c) -> int {
        if (c >= '0' && c <= '9') {
            return c - '0';
        }
        if (c >= 'a' && c <= 'f') {
            return c - 'a' + 10;
        }
        if (c >= 'A' && c <= 'F') {
            return c - 'A' + 10;
        }
        return -1;
    };

    skipWhitespace();
    char quote = '\0';
    if (m_curPos < m_endPos && isQuote(*m_curPos)) {
        quote = *m_curPos++;
    }
    m_parsedFunctionContent.clear();
    // CSS Syntax distinguishes strings from unquoted URL tokens: only
    // strings allow literal parentheses and escaped newlines.
    // https://drafts.csswg.org/css-syntax/#consume-string-token
    // https://drafts.csswg.org/css-syntax/#consume-url-token
    while (m_curPos < m_endPos) {
        unsigned char c = *m_curPos++;
        if (quote != '\0') {
            if (c == quote) {
                skipWhitespace();
                return isEnd() || consumeIfNext(')');
            }
            if (c == '\n' || c == '\r' || c == '\f') {
                return false;
            }
        } else {
            if (c == ')') {
                return true;
            }
            if (isWhitespace(c)) {
                skipWhitespace();
                return isEnd() || consumeIfNext(')');
            }
            if (isQuote(c) || c == '(' || (c > 0 && c < 0x20) || c == 0x7f) {
                return false;
            }
        }
        if (c != '\\') {
            if (c == 0) {
                appendCodePoint(0xfffd);
            } else {
                m_parsedFunctionContent += c;
            }
            continue;
        }
        if (isEnd()) {
            // An escaped EOF is ignored in a string and becomes U+FFFD
            // in a URL token.
            if (quote == '\0') {
                appendCodePoint(0xfffd);
            }
            break;
        }
        c = *m_curPos++;
        if (c == '\n' || c == '\r' || c == '\f') {
            if (quote == '\0') {
                return false;
            }
            if (c == '\r' && m_curPos < m_endPos && *m_curPos == '\n') {
                m_curPos++;
            }
        } else if (hexValue(c) >= 0) {
            // https://drafts.csswg.org/css-syntax/#consume-escaped-code-point
            char32_t code = hexValue(c);
            for (size_t i = 1; i < 6 && m_curPos < m_endPos; i++) {
                int digit = hexValue(*m_curPos);
                if (digit < 0) {
                    break;
                }
                code = code * 16 + digit;
                m_curPos++;
            }
            if (m_curPos < m_endPos && isWhitespace(*m_curPos)) {
                char whitespace = *m_curPos++;
                if (whitespace == '\r' && m_curPos < m_endPos &&
                    *m_curPos == '\n') {
                    m_curPos++;
                }
            }
            if (code == 0 || (code >= 0xd800 && code <= 0xdfff) ||
                code > 0x10ffff) {
                code = 0xfffd;
            }
            appendCodePoint(code);
        } else if (c == 0) {
            appendCodePoint(0xfffd);
        } else {
            m_parsedFunctionContent += c;
        }
    }
    return true;
}

class CSSParser;

void* CSSToken::operator new(size_t size, CSSParser* parser)
{
    STARFISH_ASSERT(size == sizeof(CSSToken));
    if (!parser) {
        return GC_MALLOC(sizeof(CSSToken));
    }
    if (parser->m_initialTokenMemoryPoolSize) {
        parser->m_initialTokenMemoryPoolSize--;
        return parser
            ->m_initialTokenMemoryPool[parser->m_initialTokenMemoryPoolSize];
    } else if (parser->m_tokenMemoryPool.size() == 0) {
        auto ret = (CSSToken*)GC_MALLOC(sizeof(CSSToken));
        return ret;
    } else {
        auto ret = parser->m_tokenMemoryPool.back();
        parser->m_tokenMemoryPool.pop_back();
        return ret;
    }
}

CSSToken::~CSSToken()
{
    if (m_parser && m_parser->m_isPoolEnabled) {
        if (m_parser->m_initialTokenMemoryPoolSize <
            CSSTOKEN_POOL_INITIAL_SIZE) {
            m_parser->m_initialTokenMemoryPool
                [m_parser->m_initialTokenMemoryPoolSize++] = this;
            return;
        }
        m_parser->m_tokenMemoryPool.push_back(this);
    }
}

class CSSScanner : public gc {
public:
    CSSScanner(CSSParser* parser, String* str)
        : m_parser(parser)
        , m_string(str)
        , m_stringBufferData(str->bufferAccessData())
    {
        m_string = str;
        m_pos = 0;
    }

    size_t getCurrentPos()
    {
        return m_pos;
    }

    void setCurrentPos(size_t pos)
    {
        m_pos = pos;
    }

    String* sourceRange(size_t start, size_t end)
    {
        return m_string->substring(start, end - start);
    }

    String* getAlreadyScanned()
    {
        return m_string->substring(0, m_pos);
    }

    void preserveState()
    {
        m_preservedPos.push_back(m_pos);
    }

    void restoreState()
    {
        if (m_preservedPos.size()) {
            m_pos = m_preservedPos.back();
            m_preservedPos.pop_back();
        }
    }

    void forgetState()
    {
        if (m_preservedPos.size()) {
            m_preservedPos.pop_back();
        }
    }

    int read()
    {
        if (LIKELY(m_pos < m_stringBufferData.length)) {
            return m_stringBufferData.charAt(m_pos++);
        }
        return -1;
    }

    int peek(size_t offset = 0)
    {
        if (LIKELY(m_pos + offset < m_stringBufferData.length)) {
            return m_stringBufferData.charAt(m_pos + offset);
        }
        return -1;
    }

    bool isHexDigit(char32_t code)
    {
        return (LIKELY(code < 256) && (kLexTable[code] & IS_HEX_DIGIT) != 0);
    }

    bool isIdentStart(char32_t code)
    {
        return (UNLIKELY(code >= 256) || (kLexTable[code] & START_IDENT) != 0);
    }

    // https://drafts.csswg.org/css-syntax/#starts-with-a-valid-escape
    bool isValidEscape(char32_t aFirstChar, char32_t aSecondChar)
    {
        return aFirstChar == CSS_ESCAPE && aSecondChar != '\n' &&
               aSecondChar != '\r' && aSecondChar != '\f';
    }

    bool startsWithIdent(char32_t aFirstChar, char32_t aSecondChar)
    {
        if (aFirstChar == CSS_ESCAPE) {
            return isValidEscape(aFirstChar, aSecondChar);
        }
        return isIdentStart(aFirstChar) ||
               (aFirstChar == '-' && isIdentStart(aSecondChar)) ||
               (aFirstChar == '-' && aSecondChar == '-');
    }

    bool isIdent(char32_t code)
    {
        return (UNLIKELY(code >= 256) || (kLexTable[code] & IS_IDENT) != 0);
    }

    void pushback()
    {
        m_pos--;
    }

    /*
    // unused method
    CSSToken* nextHexValue()
    {
        int c = read();
        if (c == -1 || !isHexDigit((char32_t)c)) {
            return CSSToken::createNullToken();
        }
        String* s = String::createUTF32String((char32_t)c);
        c = read();
        while (c != -1 && isHexDigit((char32_t)c)) {
            s = s->concat(String::createUTF32String((char32_t)c));
            c = read();
        }
        if (c != -1)
            pushback();
        return new CSSToken(CSSToken::HEX_TYPE, s);
    }*/

    // returns char32_t code
    int gatherEscape()
    {
        int c = peek();
        if (c == -1) {
            // An escaped EOF is a parse error that yields U+FFFD.
            // https://drafts.csswg.org/css-syntax/#consume-escaped-code-point
            return 0xfffd;
        }
        if (isHexDigit((char32_t)c)) {
            int code = 0;
            size_t i;
            for (i = 0; i < 6; i++) {
                c = read();
                if (c == -1) {
                    break;
                }
                if (isDigit((char32_t)c)) {
                    code = code * 16 + (c - '0');
                } else if (isHexDigit((char32_t)c)) {
                    code = code * 16 + (towlower(c) - 'a' + 10);
                } else if (!isHexDigit((char32_t)c) &&
                           !isWhiteSpace((char32_t)c)) {
                    pushback();
                    break;
                } else {
                    break;
                }
            }
            if (i == 6) {
                c = peek();
                if (isWhiteSpace((char32_t)c))
                    read();
            }
            return code;
        }
        c = read();
        if (c != '\n') {
            return c;
        }
        return -1;
    }

    CSSTokenString gatherIdent(int c)
    {
        CSSTokenString builder;
        if (c == CSS_ESCAPE) {
            int code = gatherEscape();
            if (code != -1)
                builder.appendChar((char32_t)code);
        } else {
            builder.appendChar((char32_t)c);
        }
        c = read();
        while (c != -1 && (isIdent(c) || c == CSS_ESCAPE)) {
            if (c == CSS_ESCAPE) {
                // A backslash before a newline is not an escape; it ends
                // the ident and is left for the next token.
                if (!isValidEscape(c, peek())) {
                    break;
                }
                builder.appendChar((char32_t)gatherEscape());
            } else {
                builder.appendChar((char32_t)c);
            }
            c = read();
        }
        if (c != -1) {
            pushback();
        }
        return builder;
    }

    RefPtr<CSSToken> parseIdent(int c, bool preserveSource)
    {
        size_t start = m_pos - 1;
        CSSTokenString builder = gatherIdent(c);
        int nextChar = peek();
        if ((char32_t)nextChar == '(') {
            builder.appendChar((char32_t)read());
            builder.toLower();
            return CSSToken::createStringValueToken(
                m_parser, CSSToken::FUNCTION_TYPE, std::move(builder));
        }
        if (preserveSource) {
            builder.clear();
            for (size_t i = start; i < m_pos; i++) {
                builder.appendChar(m_stringBufferData.charAt(i));
            }
        }
        return CSSToken::createStringValueToken(m_parser, CSSToken::IDENT_TYPE,
                                                std::move(builder));
    }

    RefPtr<CSSToken> parseURL(int c)
    {
        // Preserve the URL source for CSSPropertyParser, which also parses
        // CSSOM setters. Decoding here would lose escaped delimiters and
        // decode literal backslashes twice.
        CSSTokenString builder;
        int quote = isQuote(c) ? c : 0;
        if (quote != 0) {
            builder.appendChar((char32_t)c);
            c = read();
        }
        while (c != -1) {
            if (quote == 0 && c == ')') {
                pushback();
                break;
            }
            builder.appendChar((char32_t)c);
            if (c == CSS_ESCAPE) {
                c = read();
                if (c == -1) {
                    break;
                }
                builder.appendChar((char32_t)c);
                if (c == '\r' && peek() == '\n') {
                    builder.appendChar((char32_t)read());
                }
            } else if (quote != 0 &&
                       (c == quote || c == '\n' || c == '\r' || c == '\f')) {
                break;
            }
            c = read();
        }
        return CSSToken::createStringValueToken(m_parser, CSSToken::STRING_TYPE,
                                                std::move(builder));
    }

    bool isDigit(char32_t c)
    {
        return (c >= '0') && (c <= '9');
    }

    RefPtr<CSSToken> parseComment(int c)
    {
        // StringBuilder s;
        // s.appendChar((char32_t)c);
        while ((c = read()) != -1) {
            // s.appendChar((char32_t)c);
            if (c == '*') {
                c = read();
                if (c == -1) {
                    break;
                }
                if (c == '/') {
                    // s.appendChar((char32_t)c);
                    break;
                }
                pushback();
            }
        }
        return CSSToken::createToken(m_parser, CSSToken::COMMENT_TYPE);
    }

    RefPtr<CSSToken> parseNumber(int c)
    {
        CSSTokenString s;
        s.appendChar((char32_t)c);
        bool foundDot = false;
        while ((c = read()) != -1) {
            if (c == '.') {
                if (foundDot) {
                    break;
                } else {
                    s.appendChar((char32_t)c);
                    foundDot = true;
                }
            } else if (isDigit(c)) {
                s.appendChar((char32_t)c);
            } else {
                break;
            }
        }

        if (c != -1 && startsWithIdent(c, peek())) { // DIMENSION
            CSSTokenString unit = gatherIdent(c);
            UnitType type;
            if (unit.hasASCIIContent()) {
                type = (UnitType)unit.peekASCIIBuffer(
                    [](const char* buf, size_t len, void* data) -> size_t {
                        return CSSStyleLookupTrie::lookupUnitType(buf, len);
                    },
                    nullptr);
            } else {
                type = UnitType::UnknownType;
            }
            float f = 0;
            s.peekASCIIBuffer(
                [](const char* buf, size_t len, void* data) -> size_t {
                    *((float*)data) = atof(buf);
                    return 0;
                },
                &f);
            bool hasN = unit.equals("n");
            s.appendOther(unit);
            return CSSToken::createNumberValueToken(
                m_parser, CSSToken::DIMENSION_TYPE, f, std::move(s), type,
                foundDot, hasN);
        } else if (c == '%') {
            float f = 0;
            s.peekASCIIBuffer(
                [](const char* buf, size_t len, void* data) -> size_t {
                    *((float*)data) = atof(buf);
                    return 0;
                },
                &f);
            s.appendChar('%');
            return CSSToken::createNumberValueToken(
                m_parser, CSSToken::PERCENTAGE_TYPE, f, std::move(s),
                UnitType::Percentage, foundDot, false);
        } else if (c != -1) {
            pushback();
        }

        float f = 0;
        s.peekASCIIBuffer(
            [](const char* buf, size_t len, void* data) -> size_t {
                *((float*)data) = atof(buf);
                return 0;
            },
            &f);
        return CSSToken::createNumberValueToken(
            m_parser, CSSToken::NUMBER_TYPE, f, std::move(s),
            UnitType::UnknownType, foundDot, false);
    }

    RefPtr<CSSToken> parseString(int aStop)
    {
        CSSTokenString s;
        s.appendChar((char32_t)aStop);
        int previousChar = aStop;
        int c;
        bool closed = false;
        while ((c = read()) != -1) {
            if (c == aStop && previousChar != CSS_ESCAPE) {
                s.appendChar((char32_t)c);
                closed = true;
                break;
            } else if (c == CSS_ESCAPE) {
                c = peek();
                if (c == -1) {
                    break;
                } else if (c == '\n' || c == '\r' || c == '\f') {
                    int d = c;
                    c = read();
                    // special for Opera that preserves \r\n...
                    if (d == '\r') {
                        c = peek();
                        if (c == '\n') {
                            c = read();
                        }
                    }
                } else {
                    s.appendChar((char32_t)gatherEscape());
                    c = peek();
                }
            } else if (c == '\n' || c == '\r' || c == '\f') {
                break;
            } else {
                s.appendChar((char32_t)c);
            }
            previousChar = c;
        }
        RefPtr<CSSToken> token = CSSToken::createStringValueToken(
            m_parser, CSSToken::STRING_TYPE, std::move(s));
        if (closed) {
            token->setClosedString();
        }
        return token;
    }

    bool isWhiteSpace(char32_t c)
    {
        char32_t code = c;
        return code < 256 && (kLexTable[code] & IS_WHITESPACE) != 0;
    }

    bool eatWhiteSpace(int c)
    {
        bool solo = true;
        while ((c = read()) != -1) {
            if (!isWhiteSpace(c)) {
                break;
            }
            solo = false;
        }
        if (c != -1) {
            pushback();
        }
        return solo;
    }

    RefPtr<CSSToken> parseAtKeyword(int c)
    {
        auto s = gatherIdent(c);
        return CSSToken::createStringValueToken(m_parser, CSSToken::ATRULE_TYPE,
                                                std::move(s));
    }

    RefPtr<CSSToken> nextToken(bool isURL = false, bool preserveSource = false)
    {
        int c = read();
        if (c == -1) {
            return CSSToken::createNullToken(m_parser);
        }

        if (isURL && c != ')' && !isWhiteSpace(c)) {
            return parseURL(c);
        }

        if (c == '@') {
            int nextChar = read();
            if (nextChar != -1) {
                int followingChar = peek();
                pushback();
                if (startsWithIdent(nextChar, followingChar)) {
                    return parseAtKeyword(c);
                }
            }
        }

        // Peek rather than read() and pushback(): read() stays put at the
        // end of input, so a pushback there would re-read `<` forever.
        if (c == '<' && peek() == '!' && peek(1) == '-' && peek(2) == '-') {
            m_pos += 3;
            return CSSToken::createToken(m_parser, CSSToken::SGML_COMMENT_TYPE);
        }

        if (c == '-' && peek() == '-' && peek(1) == '>') {
            m_pos += 2;
            return CSSToken::createToken(m_parser, CSSToken::SGML_COMMENT_TYPE);
        }

        if (startsWithIdent(c, peek())) {
            return parseIdent(c, preserveSource);
        }

        if (c == '.' || c == '+' || c == '-') {
            int nextChar = peek();
            if (isDigit(nextChar)) {
                return parseNumber(c);
            } else if (nextChar == '.' && c != '.') {
                // int firstChar = read();
                read();
                int secondChar = peek();
                pushback();
                if (isDigit(secondChar)) {
                    return parseNumber(c);
                }
            }
        }
        if (isDigit(c)) {
            return parseNumber(c);
        }

        if (c == '\'' || c == '"') {
            return preserveSource ? parseURL(c) : parseString(c);
        }

        if (isWhiteSpace(c)) {
            eatWhiteSpace(c);
            return CSSToken::createCharValueToken(
                m_parser, CSSToken::WHITESPACE_TYPE, ' ');
        }

        if (c == '|' || c == '~' || c == '^' || c == '$' || c == '*') {
            int nextChar = read();
            if (nextChar == '=') {
                switch (c) {
                case '~':
                    return CSSToken::createToken(m_parser,
                                                 CSSToken::INCLUDES_TYPE);
                case '|':
                    return CSSToken::createToken(m_parser,
                                                 CSSToken::DASHMATCH_TYPE);
                case '^':
                    return CSSToken::createToken(m_parser,
                                                 CSSToken::BEGINSMATCH_TYPE);
                case '$':
                    return CSSToken::createToken(m_parser,
                                                 CSSToken::ENDSMATCH_TYPE);
                case '*':
                    return CSSToken::createToken(m_parser,
                                                 CSSToken::CONTAINSMATCH_TYPE);
                default:
                    break;
                }
            } else if (nextChar != -1) {
                pushback();
            }
        }

        if (c == '/' && peek() == '*') {
            return parseComment(c);
        }

        return CSSToken::createCharValueToken(m_parser, CSSToken::SYMBOL_TYPE,
                                              (char32_t)c);
    }

protected:
    CSSParser* m_parser;
    String* m_string;
    StringBufferAccessData m_stringBufferData;
    size_t m_pos;
    GCAtomicVector<size_t> m_preservedPos;
};

bool CSSPropertyParser::stringIsIdent(String* v)
{
    CSSScanner scanner(nullptr, v);
    RefPtr<CSSToken> token = scanner.nextToken();
    return token->isIdent();
}

String* CSSPropertyParser::serializeIdent(String* ident)
{
    StringBuilder builder;
    size_t length = ident->length();
    bool startsWithDash = length && ident->charAt(0) == '-';
    if (length == 1 && startsWithDash) {
        return String::fromUTF8("\\-");
    }
    for (size_t i = 0; i < length; i++) {
        char32_t c = ident->charAt(i);
        bool isStart = i == 0 || (i == 1 && startsWithDash);
        if (c == 0) {
            builder.appendChar((char32_t)0xfffd);
        } else if (c < 0x20 || c == 0x7f || (isStart && isASCIIDigit(c))) {
            char buffer[8];
            int size = snprintf(buffer, sizeof(buffer), "\\%x ", (unsigned)c);
            builder.appendString(buffer, size);
        } else {
            if (isASCII(c) && !isASCIIAlpha(c) && !isASCIIDigit(c) &&
                c != '-' && c != '_') {
                builder.appendChar('\\');
            }
            builder.appendChar(c);
        }
    }
    return builder.finalize();
}

// https://drafts.csswg.org/css-conditional-5/#container-name
static bool isContainerName(CSSToken* token)
{
    for (const char* reserved :
         { "none", "and", "or", "not", "default", "initial", "inherit", "unset",
           "revert", "revert-layer" }) {
        if (token->isIdent(reserved)) {
            return false;
        }
    }
    return token->isIdent();
}

// The prelude of an @container rule.
// https://drafts.csswg.org/css-conditional-5/#container-rule
class ContainerConditionParser {
public:
    ContainerConditionParser(Starfish* starfish, String* text)
        : m_starfish(starfish)
        , m_scanner(nullptr, text)
    {
        next();
    }

    // <container-condition>#
    bool parse(GCVector<ContainerCondition>& conditions)
    {
        while (parseCondition(conditions)) {
            if (m_token->isNull()) {
                return true;
            }
            if (!m_token->isSymbol(',')) {
                return false;
            }
            next();
        }
        return false;
    }

private:
    using Comparison = SizeContainerQuery::Comparison;

    // CSS sets no limit. A query nested deeper is an unknown one instead of
    // overflowing the stack.
    static const unsigned kMaxDepth = 64;

    // A query with its serialization, or nothing if the text is not one.
    struct Query {
        Optional<ContainerQuery*> query;
        String* text;
    };

    // Moves to the next token that is neither white space nor a comment.
    void next()
    {
        m_previousEnd = m_scanner.getCurrentPos();
        do {
            m_tokenStart = m_scanner.getCurrentPos();
            m_token = m_scanner.nextToken();
        } while (m_token->isWhiteSpace() || m_token->isComment());
    }

    void moveTo(size_t position)
    {
        m_scanner.setCurrentPos(position);
        next();
    }

    // [ <container-name>? <container-query>? ]!
    bool parseCondition(GCVector<ContainerCondition>& conditions)
    {
        ContainerCondition condition;
        bool hasName = isContainerName(m_token.get());
        if (hasName) {
            condition.name = m_token->value()->toAtomicString(m_starfish);
            next();
        }
        if (!hasName || !(m_token->isNull() || m_token->isSymbol(','))) {
            Query query = parseQuery(0);
            if (!query.query) {
                return false;
            }
            condition.query = query.query;
            condition.queryText = query.text;
        }
        conditions.push_back(condition);
        return true;
    }

    // not <query-in-parens> | <query-in-parens>
    //     [ [ and <query-in-parens> ]* | [ or <query-in-parens> ]* ]
    Query parseQuery(unsigned depth)
    {
        using Operator = CombinedContainerQuery::Operator;
        StringBuilder text;
        GCVector<ContainerQuery*> operands;
        bool isNegated = m_token->isIdent("not");
        if (isNegated) {
            text.appendString("not ");
            next();
        }
        Query query = parseQueryInParentheses(depth);
        bool isAnd = m_token->isIdent("and");
        const char* conjunction = isAnd ? "and" : "or";
        if (!isNegated && !m_token->isIdent(conjunction)) {
            return query;
        }
        while (query.query) {
            text.appendString(query.text);
            operands.push_back(query.query.value());
            if (isNegated || !m_token->isIdent(conjunction)) {
                Operator op = isNegated ? Operator::Not
                              : isAnd   ? Operator::And
                                        : Operator::Or;
                return { new CombinedContainerQuery(op, operands),
                         text.finalize() };
            }
            text.appendChar(' ');
            text.appendString(conjunction, strlen(conjunction));
            text.appendChar(' ');
            next();
            query = parseQueryInParentheses(depth);
        }
        return Query();
    }

    // ( <container-query> ) | ( <size-feature> ) | <general-enclosed>
    Query parseQueryInParentheses(unsigned depth)
    {
        bool isFunction = m_token->isFunction();
        if (!isFunction && !m_token->isSymbol('(')) {
            return Query();
        }
        size_t start = m_tokenStart;
        size_t contentStart = m_scanner.getCurrentPos();
        next();
        if (!isFunction && depth < kMaxDepth) {
            Query query = parseQuery(depth + 1);
            if (query.query && m_token->isSymbol(')')) {
                next();
                return { query.query, inParentheses(query.text) };
            }
            moveTo(contentStart);
            query = parseSizeFeature();
            if (query.query) {
                return query;
            }
            moveTo(contentStart);
        }
        if (!skipBlock()) {
            return Query();
        }
        return { new UnknownContainerQuery(),
                 m_scanner.sourceRange(start, m_previousEnd) };
    }

    // Moves past the parenthesis that closes a block. The content must be
    // an <any-value>.
    bool skipBlock()
    {
        std::vector<char> closers(1, ')');
        for (; !m_token->isNull(); next()) {
            if (m_token->isFunction() || m_token->isSymbol('(')) {
                closers.push_back(')');
            } else if (m_token->isSymbol('[')) {
                closers.push_back(']');
            } else if (m_token->isSymbol('{')) {
                closers.push_back('}');
            } else if (m_token->isSymbol(')') || m_token->isSymbol(']') ||
                       m_token->isSymbol('}')) {
                if (!m_token->isSymbol(closers.back())) {
                    return false;
                }
                closers.pop_back();
                if (closers.empty()) {
                    next();
                    return true;
                }
            }
        }
        return false;
    }

    // Moves past what separates or ends the parts of a feature.
    const char* parseSeparator()
    {
        for (const char* symbol : { ")", ":", "=", "<", ">" }) {
            if (!m_token->isSymbol(symbol[0])) {
                continue;
            }
            next();
            // https://drafts.csswg.org/mediaqueries-4/#mq-syntax
            // No white space is allowed between the two signs.
            if ((symbol[0] != '<' && symbol[0] != '>') ||
                !m_token->isSymbol('=') || m_tokenStart != m_previousEnd) {
                return symbol;
            }
            next();
            return symbol[0] == '<' ? "<=" : ">=";
        }
        return nullptr;
    }

    // <mf-plain> | <mf-boolean> | <mf-range>, past the closing parenthesis.
    // https://drafts.csswg.org/mediaqueries-4/#typedef-media-feature
    Query parseSizeFeature()
    {
        GCVector<String*> parts;
        std::vector<const char*> separators;
        do {
            size_t start = m_tokenStart;
            size_t end = start;
            const char* separator = nullptr;
            while (!(separator = parseSeparator())) {
                if (m_token->isNull()) {
                    return Query();
                }
                bool isBlock = m_token->isFunction() || m_token->isSymbol('(');
                next();
                if (isBlock && !skipBlock()) {
                    return Query();
                }
                end = m_previousEnd;
            }
            parts.push_back(m_scanner.sourceRange(start, end));
            separators.push_back(separator);
        } while (separators.back()[0] != ')');

        if (separators[0][0] == ':') {
            return parts.size() == 2 ? plainFeature(parts[0], parts[1])
                                     : Query();
        }
        return rangeFeature(parts, separators);
    }

    Query plainFeature(String* name, String* value)
    {
        Comparison comparison = Comparison::Equal;
        String* featureName = name;
        if (name->startsWith("min-", false)) {
            comparison = Comparison::GreaterOrEqual;
        } else if (name->startsWith("max-", false)) {
            comparison = Comparison::LessOrEqual;
        }
        if (comparison != Comparison::Equal) {
            featureName = name->substring(4, name->length() - 4);
        }
        Optional<SizeContainerQuery*> feature =
            SizeContainerQuery::create(featureName);
        if (!feature ||
            (comparison != Comparison::Equal && !feature->isRange())) {
            return Query();
        }
        Optional<String*> valueText = feature->compare(comparison, value);
        if (!valueText) {
            return Query();
        }
        StringBuilder text;
        text.appendString(name->toASCIILower());
        text.appendString(": ");
        text.appendString(valueText.value());
        return { feature.value(), inParentheses(text.finalize()) };
    }

    // The feature is on either side of one separator, or between two that
    // point the same way.
    Query rangeFeature(const GCVector<String*>& parts,
                       const std::vector<const char*>& separators)
    {
        size_t featureIndex = parts.size() == 3 ? 1 : 0;
        Optional<SizeContainerQuery*> feature =
            SizeContainerQuery::create(parts[featureIndex]);
        if (!feature && parts.size() == 2) {
            featureIndex = 1;
            feature = SizeContainerQuery::create(parts[1]);
        }
        if (!feature || parts.size() > 3 ||
            (parts.size() > 1 && !feature->isRange()) ||
            (parts.size() == 3 && (separators[0][0] == '=' ||
                                   separators[0][0] != separators[1][0]))) {
            return Query();
        }

        StringBuilder text;
        for (size_t i = 0; i < parts.size(); i++) {
            if (i) {
                text.appendChar(' ');
                text.appendString(separators[i - 1], strlen(separators[i - 1]));
                text.appendChar(' ');
            }
            if (i == featureIndex) {
                text.appendString(parts[i]->toASCIILower());
                continue;
            }
            bool isValueFirst = i < featureIndex;
            const char* separator = separators[isValueFirst ? i : i - 1];
            Optional<String*> valueText = feature->compare(
                comparisonOf(separator, isValueFirst), parts[i]);
            if (!valueText) {
                return Query();
            }
            text.appendString(valueText.value());
        }
        return { feature.value(), inParentheses(text.finalize()) };
    }

    static Comparison comparisonOf(const char* separator, bool isValueFirst)
    {
        if (separator[0] == '=') {
            return Comparison::Equal;
        }
        bool orEqual = separator[1] == '=';
        if ((separator[0] == '<') != isValueFirst) {
            return orEqual ? Comparison::LessOrEqual : Comparison::Less;
        }
        return orEqual ? Comparison::GreaterOrEqual : Comparison::Greater;
    }

    static String* inParentheses(String* text)
    {
        StringBuilder result;
        result.appendChar('(');
        result.appendString(text);
        result.appendChar(')');
        return result.finalize();
    }

    Starfish* m_starfish;
    CSSScanner m_scanner;
    RefPtr<CSSToken> m_token;
    size_t m_tokenStart;
    // Where the token before the current one ended.
    size_t m_previousEnd;
};

bool CSSPropertyParser::parseContainerNames(String* value,
                                            GCVector<String*>& names)
{
    CSSScanner scanner(nullptr, value);
    for (RefPtr<CSSToken> token = scanner.nextToken(); token->isNotNull();
         token = scanner.nextToken()) {
        if (token->isWhiteSpace()) {
            continue;
        }
        if (!isContainerName(token.get())) {
            return false;
        }
        names.push_back(token->value()->toString());
    }
    return names.size() > 0;
}

bool CSSPropertyParser::parseLocal(const CSSTokenValue& token, String** result)
{
    if (token.length() < 7 || !token.startsWith("local(") ||
        token.back() != ')') {
        return false;
    }

    CSSPropertyParser parser(const_cast<char*>(token.data()) + 6,
                             token.length() - 7);
    parser.consumeWhitespaces();
    if (parser.isEnd()) {
        return false;
    }
    if (isQuote(*parser.m_curPos)) {
        if (!parser.consumeFunctionContent() || !parser.isEnd()) {
            return false;
        }
        *result = parser.parsedFunctionContentToGCString();
        return true;
    }

    // Unquoted local names are identifiers joined by single spaces;
    // whitespace decoded inside an identifier remains part of its name.
    // https://drafts.csswg.org/css-fonts-4/#src-desc
    CSSScanner scanner(nullptr,
                       String::fromUTF8(token.data() + 6, token.length() - 7));
    StringBuilder name;
    size_t identifiers = 0;
    for (RefPtr<CSSToken> part = scanner.nextToken(); part->isNotNull();
         part = scanner.nextToken()) {
        if (part->isWhiteSpace() || part->isComment()) {
            continue;
        }
        if (!part->isIdent()) {
            return false;
        }
        if (identifiers++) {
            name.appendChar(' ');
        }
        const auto& value = *part->value();
        for (size_t i = 0; i < value.length(); i++) {
            char32_t c = value.charAt(i);
            if (!c || (c >= 0xd800 && c <= 0xdfff) || c > 0x10ffff) {
                c = 0xfffd;
            }
            name.appendChar(c);
        }
    }
    if (!identifiers) {
        return false;
    }
    *result = name.finalize();
    return true;
}

CSSParser::CSSParser(Node* origin)
    : m_preserveWS(false)
    , m_preserveComments(false)
    , m_origin(origin)
    , m_executionContext(origin->executionContext())
    , m_styleSheet(nullptr)
    , m_scanner(nullptr)
    , m_error(nullptr)
    , m_state()
    , m_parserType(MediaQuerySetParser)
    , m_querySet(nullptr)
    , m_blockLevel(0)
{
    STARFISH_ASSERT(origin);
    init();
}

CSSParser::CSSParser(ExecutionContext* executionContext)
    : m_preserveWS(false)
    , m_preserveComments(false)
    , m_origin(nullptr)
    , m_executionContext(executionContext)
    , m_styleSheet(nullptr)
    , m_scanner(nullptr)
    , m_error(nullptr)
    , m_state()
    , m_parserType(MediaQuerySetParser)
    , m_querySet(nullptr)
    , m_blockLevel(0)
{
    STARFISH_ASSERT(executionContext);
    init();
}

void CSSParser::init()
{
    m_error = String::emptyString;
    m_failedParsing = false;
    m_lastCompoundAddedImplicitDefaultNamespace = false;
    m_nestingDepth = 0;
    m_blockNestingDepth = 0;
    m_nestedSelectorItems = 0;
    m_nestingStandIns.clear();

    m_initialTokenMemoryPoolSize = CSSTOKEN_POOL_INITIAL_SIZE;
    CSSToken* ptr = (CSSToken*)m_tokenInnerPool;
    for (size_t i = 0; i < CSSTOKEN_POOL_INITIAL_SIZE; i++) {
        ptr[i].m_parser = this;
        m_initialTokenMemoryPool[i] = &ptr[i];
    }
    m_isPoolEnabled = true;
}

Document* CSSParser::document()
{
    STARFISH_ASSERT(m_executionContext);
    return m_executionContext->document();
}

Starfish* CSSParser::starfish()
{
    STARFISH_ASSERT(m_executionContext);
    return m_executionContext->starfish();
}

RefPtr<CSSToken> CSSParser::getToken(bool aSkipWS, bool aSkipComment,
                                     bool isURL, bool preserveSource)
{
    if (m_lookAhead) {
        m_token = m_lookAhead;
        m_lookAhead = nullptr;
        return m_token;
    }

    m_token = m_scanner->nextToken(isURL, preserveSource);
    while (m_token && ((aSkipWS && m_token->isWhiteSpace()) ||
                       (aSkipComment && m_token->isComment()))) {
        m_token = m_scanner->nextToken(isURL, preserveSource);
    }
    return m_token;
}

RefPtr<CSSToken> CSSParser::currentToken()
{
    return m_token;
}

RefPtr<CSSToken> CSSParser::lookAhead(bool aSkipWS, bool aSkipComment)
{
    RefPtr<CSSToken> preservedToken = m_token;
    RefPtr<CSSToken> preservedLookAhead = m_lookAhead;
    m_scanner->preserveState();
    RefPtr<CSSToken> token = getToken(aSkipWS, aSkipComment);
    m_scanner->restoreState();
    m_token = preservedToken;
    m_lookAhead = preservedLookAhead;

    return token;
}

void CSSParser::ungetToken()
{
    m_lookAhead = m_token;
}

void CSSParser::preserveState()
{
    m_preservedTokens.push_back(currentToken());
    m_scanner->preserveState();
}

void CSSParser::restoreState()
{
    if (m_preservedTokens.size()) {
        m_scanner->restoreState();
        m_token = m_preservedTokens.back();
        m_preservedTokens.pop_back();
    }
}

void CSSParser::forgetState()
{
    if (m_preservedTokens.size()) {
        m_scanner->forgetState();
        m_preservedTokens.pop_back();
    }
}

void CSSParser::parseSelector(GCVector<CSSSelectorList*>& list,
                              bool& validSelector)
{
    m_failedParsing = false;
    validSelector = parseComplexSelectorList(list);
    if (!validSelector) {
        list.clear();
    }
}

CSSSelectorListItem::RelationType CSSParser::parseCombinator()
{
    CSSSelectorListItem::RelationType fallbackResult =
        CSSSelectorListItem::RelationType::SubSelector;

    RefPtr<CSSToken> token = currentToken();
    while (token->isWhiteSpace()) {
        token = getToken(true, true);
        fallbackResult = CSSSelectorListItem::RelationType::Descendant;
    }

    if (token->isSymbol('+')) {
        token = getToken(true, true);
        return CSSSelectorListItem::RelationType::AdjacentSibling;
    } else if (token->isSymbol('~')) {
        token = getToken(true, true);
        return CSSSelectorListItem::RelationType::GeneralSibling;
    } else if (token->isSymbol('>')) {
        token = getToken(true, true);
        return CSSSelectorListItem::RelationType::Child;
    } else {
        return fallbackResult;
    }
}

Optional<AtomicString> CSSParser::determineNamespace(
    const CSSTokenString& prefix)
{
    if (!prefix.length()) {
        return AtomicString::emptyAtomicString();
    }
    if (prefix.equals("*")) {
        return starfish()->staticStrings()->m_asterisk;
    }
    if (!m_styleSheet) {
        // A named prefix needs a stylesheet with a matching @namespace rule.
        return {};
    }
    return m_styleSheet->namespaceURIFromPrefix(
        prefix.toAtomicString(starfish()));
}

CSSSelector* CSSParser::getPseudoSelector()
{
    int colons = 1;

    RefPtr<CSSToken> token = getToken(false, true);
    if (token->isSymbol(':')) {
        token = getToken(false, true);
        colons++;
    }

    if (!token->isIdent() && !token->isFunction()) {
        return nullptr;
    }

    if (token->isIdent() && token->value()->indexOf('(') != SIZE_MAX) {
        return nullptr;
    }

    auto type = colons == 1 ? CSSSelector::Type::PseudoClass
                            : CSSSelector::Type::PseudoElement;
    CSSPseudoSelector* selector = new CSSPseudoSelector(type);

    selector->updatePseudoType(starfish(),
                               token->value()->toAttrAtomicString(starfish()),
                               token->isFunction());

    if (m_insideHas && (selector->type() == CSSSelector::PseudoElement ||
                        selector->pseudoType() == CSSSelector::PseudoHas)) {
        return nullptr;
    }

    if (token->isIdent()) {
        if (selector->pseudoType() == CSSSelector::PseudoNone) {
            return nullptr;
        }
        token = getToken(false, true);
        return selector;
    }

    if (selector->pseudoType() == CSSSelector::PseudoNone) {
        return nullptr;
    }

    size_t argumentStart = m_scanner->getCurrentPos();
    getToken(true, true);

    switch (selector->pseudoType()) {
    case CSSSelector::PseudoHas: {
        // Selectors 4 §4.5: a non-forgiving relative-selector-list. Nested
        // :has() and pseudo-elements are invalid even inside logical pseudos,
        // whose own forgiving-list rules still apply.
        m_insideHas = true;
        bool valid = parseComplexSelectorList(selector->selectorArguments(),
                                              false, true);
        m_insideHas = false;
        if (!valid || !currentToken()->isSymbol(')')) {
            return nullptr;
        }
        getToken(false, true);
        return selector;
    }
    case CSSSelector::PseudoNot: {
        // :not() takes a <complex-selector-list> (non-forgiving: any invalid
        // branch drops the whole rule, unlike :is()/:where()). Each branch's
        // subject compound is exempt from the default-namespace rule (see
        // stripImplicitDefaultNamespaceFromSubject()).
        if (!parseComplexSelectorList(selector->selectorArguments(), true)) {
            return nullptr;
        }

        if (selectorArgumentsContainPseudoElement(
                selector->selectorArguments())) {
            return nullptr;
        }

        RefPtr<CSSToken> closeToken = currentToken();
        if (!closeToken->isSymbol(')')) {
            return nullptr;
        }
        getToken(false, true);

        return selector;
    }
    case CSSSelector::PseudoHostFunction: {
        // :host() takes a single <compound-selector> (no combinators, no
        // comma list) per css-scoping; pseudo-elements are not allowed.
        CSSSelectorList* branch = new (GC) CSSSelectorList();
        parseCompoundSelector(branch);

        if (branch->size() == 0) {
            return nullptr;
        }

        for (size_t i = 0; i < branch->size(); i++) {
            if (branch->at(i).m_selector->type() ==
                CSSSelector::PseudoElement) {
                return nullptr;
            }
        }

        selector->addSelectorArgument(branch);

        RefPtr<CSSToken> closeToken = currentToken();
        if (!closeToken->isSymbol(')')) {
            return nullptr;
        }
        getToken(false, true);

        return selector;
    }
    case CSSSelector::PseudoSlotted: {
        // ::slotted() takes a single <compound-selector> (no combinators, no
        // comma list) per css-scoping, same argument shape as :host() —
        // pseudo-elements are not allowed inside it.
        CSSSelectorList* branch = new (GC) CSSSelectorList();
        parseCompoundSelector(branch);

        if (branch->size() == 0) {
            return nullptr;
        }

        for (size_t i = 0; i < branch->size(); i++) {
            if (branch->at(i).m_selector->type() ==
                CSSSelector::PseudoElement) {
                return nullptr;
            }
        }

        selector->addSelectorArgument(branch);

        RefPtr<CSSToken> closeToken = currentToken();
        if (!closeToken->isSymbol(')')) {
            return nullptr;
        }
        getToken(false, true);

        return selector;
    }
    case CSSSelector::PseudoIs:
    case CSSSelector::PseudoWhere: {
        // Invalid branches in :is() and :where() never match.
        parseForgivingSelectorList(selector->selectorArguments(),
                                   argumentStart);

        RefPtr<CSSToken> closeToken = currentToken();
        if (!closeToken->isSymbol(')')) {
            return nullptr;
        }
        getToken(false, true);

        return selector;
    }
    case CSSSelector::PseudoDir:
    case CSSSelector::PseudoLang: {
        RefPtr<CSSToken> token = currentToken();
        if (!token->isIdent()) {
            return nullptr;
        }

        selector->setArgument(token->value()->toString());
        token = getToken(true, true);
        if (!token->isSymbol(')')) {
            return nullptr;
        }
        getToken(false, true);

        return selector;
    }
    case CSSSelector::PseudoNthChild:
    case CSSSelector::PseudoNthLastChild:
    case CSSSelector::PseudoNthOfType:
    case CSSSelector::PseudoNthLastOfType: {
        std::pair<int, int> ab;

        if (!getANPlusB(ab)) {
            return nullptr;
        }
        token = getToken(true, true);
        // selectors-4: :nth-child() and :nth-last-child() take an optional
        // "of <complex-real-selector-list>".
        if ((selector->pseudoType() == CSSSelector::PseudoNthChild ||
             selector->pseudoType() == CSSSelector::PseudoNthLastChild) &&
            token->isIdent() && token->value()->equalsIgnoreCase("of")) {
            getToken(true, true);
            if (!parseComplexSelectorList(selector->selectorArguments()) ||
                selectorArgumentsContainPseudoElement(
                    selector->selectorArguments())) {
                return nullptr;
            }
            token = currentToken();
        }
        if (!token->isSymbol(')')) {
            return nullptr;
        }
        getToken(false, true);

        selector->setNth(ab.first, ab.second);

        return selector;
    }
    default:
        break;
    }

    return nullptr;
}

bool CSSParser::getANPlusB(std::pair<int, int>& result)
{
    RefPtr<CSSToken> token = currentToken();

    // in case of only number
    if (token->isNumber() && !token->hasSourceOfNumberValueDot()) {
        result = std::make_pair(0, (int)token->numericValue());
        return true;
    }

    // in case of string (odd and even)
    if (token->isIdent()) {
        if (token->value()->equalsIgnoreCase("odd")) {
            result = std::make_pair(2, 1);
            return true;
        }
        if (token->value()->equalsIgnoreCase("even")) {
            result = std::make_pair(2, 0);
            return true;
        }
    }

    String* nString = String::emptyString;

    // in case of 'an + b'
    if (token->isSymbol('+') && lookAhead(false, true)->isIdent()) { // +n
        result.first = 1;
        nString = getToken(false, true)->value()->toString();
    } else if (token->isDimension() &&
               !token->hasSourceOfNumberValueDot()) { // an+b
        result.first = token->numericValue();
        auto* value = token->value();
        size_t pos =
            (value->charAt(0) == '+' || value->charAt(0) == '-') ? 1 : 0;
        while (pos < value->length() && value->charAt(pos) >= '0' &&
               value->charAt(pos) <= '9') {
            ++pos;
        }
        nString = value->toString()->substring(pos, value->length() - pos);
    } else if (token->isIdent()) {              // -n or n
        if (token->value()->charAt(0) == '-') { // -n
            result.first = -1;
            nString = token->value()->toString()->substring(
                1, token->value()->length() - 1);
        } else { // n
            result.first = 1;
            nString = token->value()->toString();
        }
    }

    while (lookAhead(false, true)->isWhiteSpace()) {
        token = getToken(false, true);
    }

    if (nString->equals(String::emptyString) ||
        nString->toASCIILower()->charAt(0) != 'n') {
        return false;
    }
    if (nString->length() > 1 && nString->charAt(1) != '-') {
        return false;
    }
    if (nString->length() > 2) {
        for (size_t i = 2; i < nString->length(); ++i) {
            if (nString->charAt(i) < '0' || nString->charAt(i) > '9') {
                return false;
            }
        }
        result.second =
            String::parseInt(nString->substring(1, nString->length() - 1));
        return true;
    }

    NumericSign sign = nString->length() == 1 ? NoSign : MinusSign;
    if (sign == NoSign && lookAhead(false, true)->isSymbol() &&
        !lookAhead(false, true)->isSymbol(')')) {
        token = getToken(true, true);
        if (token->isSymbol('+')) {
            sign = PlusSign;
            RefPtr<CSSToken> ahead = lookAhead(false, true);
            if (ahead->hasStringValue() && (ahead->value()->charAt(0) == '+' ||
                                            ahead->value()->charAt(0) == '-')) {
                return false;
            }
        } else if (token->isSymbol('-')) {
            RefPtr<CSSToken> ahead = lookAhead(false, true);
            if (ahead->hasStringValue() && (ahead->value()->charAt(0) == '+' ||
                                            ahead->value()->charAt(0) == '-')) {
                return false;
            }
            sign = MinusSign;
        } else {
            return false;
        }
        while (lookAhead(false, true)->isWhiteSpace()) {
            token = getToken(false, true);
        }
    }

    if (sign == NoSign && !lookAhead(false, true)->isNumber()) {
        result.second = 0;
        return true;
    }

    RefPtr<CSSToken> b = getToken(false, true);
    if (!b->isNumber() || b->hasSourceOfNumberValueDot()) {
        return false;
    }
    // CSS Syntax §6: B has exactly one sign, either a separate delimiter
    // (including the minus in "n-") or part of the integer token.
    auto* value = b->value();
    bool signedInteger = value->charAt(0) == '+' || value->charAt(0) == '-';
    if (signedInteger == (sign != NoSign)) {
        return false;
    }
    result.second = b->numericValue();
    if (sign == MinusSign) {
        result.second = -result.second;
    }
    return true;
}

CSSSelector::Type CSSParser::getAttributeMatch(RefPtr<CSSToken> token)
{
    if (token->isIncludes()) {
        return CSSSelector::AttributeList;
    } else if (token->isDashmatch()) {
        return CSSSelector::AttributeHyphen;
    } else if (token->isBeginsmatch()) {
        return CSSSelector::AttributeBegin;
    } else if (token->isEndsmatch()) {
        return CSSSelector::AttributeEnd;
    } else if (token->isContainsmatch()) {
        return CSSSelector::AttributeContain;
    } else if (token->isSymbol('=')) {
        return CSSSelector::AttributeExact;
    } else {
        m_failedParsing = true;
        return CSSSelector::AttributeExact;
    }
}

CSSSelector::AttributeMatchType CSSParser::getAttributeFlags()
{
    if (!lookAhead(true, true)->isIdent()) {
        return CSSSelector::CaseSensitive;
    }
    RefPtr<CSSToken> flag = getToken(true, true);
    if (flag->hasStringValue() && flag->value()->equalsIgnoreCase("i")) {
        return CSSSelector::CaseInsensitive;
    }
    m_failedParsing = true;
    return CSSSelector::CaseSensitive;
}

String* CSSParser::getStringWithoutQuotationMarks(const CSSTokenString& value)
{
    size_t curPos = 0;
    size_t endPos = curPos + value.length();

    while (curPos < endPos && String::isSpaceOrNewline(value.charAt(curPos))) {
        curPos++;
    }

    size_t len = 0;
    char32_t mark = '\0';
    if (value.charAt(curPos) == '\\') {
        curPos++;
    }
    if (value.charAt(curPos) == '"' || value.charAt(curPos) == '\'') {
        mark = value.charAt(curPos);
        curPos++;
    }
    size_t start = curPos;
    while (curPos < endPos && value.charAt(curPos) != mark) {
        curPos++;
        len++;
    }
    if (mark != '\0' && mark == value.charAt(curPos)) {
        if (value.charAt(curPos - 1) == '\\') {
            len--;
        }
        curPos++;
        while (curPos < endPos &&
               String::isSpaceOrNewline(value.charAt(curPos))) {
            curPos++;
        }
    }

    struct Sender {
        size_t start, len;
    } s;
    s.start = start;
    s.len = len;
    if (value.hasASCIIContent()) {
        return (String*)value.peekASCIIBuffer(
            [](const char* buf, size_t len, void* data) -> size_t {
                Sender* sender = (Sender*)data;
                return (size_t) new StringDataASCII(buf + sender->start,
                                                    sender->len);
            },
            &s);
    } else if (value.hasBMPContent()) {
        return (String*)value.peekBMPBuffer(
            [](const char16_t* buf, size_t len, void* data) -> size_t {
                Sender* sender = (Sender*)data;
                return (size_t) new StringDataBMP(buf + sender->start,
                                                  sender->len);
            },
            &s);
    } else {
        return (String*)value.peekUTF32Buffer(
            [](const char32_t* buf, size_t len, void* data) -> size_t {
                Sender* sender = (Sender*)data;
                return (size_t) new StringDataUTF32(buf + sender->start,
                                                    sender->len);
            },
            &s);
    }
}

CSSSelector* CSSParser::getAttributeSelector()
{
    RefPtr<CSSToken> token = getToken(true, true);

    CSSTokenString attributeName;
    bool hasPrefix = false;
    CSSTokenString prefix;
    if (!parseName(attributeName, hasPrefix, prefix)) {
        return nullptr;
    }
    if (hasPrefix) {
        // Namespaced attribute selectors ([ns|attr]) are out of scope --
        // treat as a hard parse failure (getSimpleSelector() promotes this
        // to m_failedParsing since it already consumed the '[' sigil), same
        // severity as any other malformed attribute selector, rather than
        // silently matching as if unnamespaced.
        return nullptr;
    }

    while (currentToken()->isWhiteSpace()) {
        getToken(false, true);
    }

    QualifiedName attrQualifiedName =
        QualifiedName(AtomicString::emptyAtomicString(),
                      attributeName.toAttrAtomicString(starfish()));

    if (currentToken()->isSymbol(']')) {
        getToken(false, false);
        return new CSSAttributeSelector(
            CSSSelector::Type::AttributeSet, attrQualifiedName,
            String::emptyString,
            CSSSelector::AttributeMatchType::CaseSensitive);
    }

    auto type = getAttributeMatch(currentToken());

    RefPtr<CSSToken> attributeValue = getToken(true, true);
    if (!attributeValue->isIdent() && !attributeValue->isString()) {
        return nullptr;
    }

    CSSSelector::AttributeMatchType flag = getAttributeFlags();

    token = getToken(true, false);
    getToken(false, false);

    if (!token->isSymbol(']')) {
        return nullptr;
    }

    return new CSSAttributeSelector(
        type, attrQualifiedName,
        getStringWithoutQuotationMarks(*attributeValue->value()), flag);
}

CSSSelector* CSSParser::getClassSelector()
{
    RefPtr<CSSToken> token = getToken(false, true);
    if (!token->isIdent()) {
        return nullptr;
    }

    CSSSelector* selector =
        getSelector({ CSSSelector::Type::Class, CSSSelector::PseudoNone,
                      CSSSelector::CaseInsensitive,
                      token->value()->toAtomicString(starfish()) });
    getToken(false, true);

    return selector;
}

CSSSelector* CSSParser::getIdSelector()
{
    RefPtr<CSSToken> token = getToken(false, true);
    if (!token->isIdent()) {
        return nullptr;
    }

    CSSSelector* selector =
        getSelector({ CSSSelector::Type::Id, CSSSelector::PseudoNone,
                      CSSSelector::CaseInsensitive,
                      token->value()->toAtomicString(starfish()) });
    getToken(false, true);

    return selector;
}

CSSSelector* CSSParser::getSimpleSelector()
{
    RefPtr<CSSToken> token = currentToken();
    CSSSelector* selector = nullptr;
    if (token->isSymbol('#')) {
        selector = getIdSelector();
    } else if (token->isSymbol('.')) {
        selector = getClassSelector();
    } else if (token->isSymbol('[')) {
        selector = getAttributeSelector();
    } else if (token->isSymbol(':')) {
        if (m_nestingDepth < kMaxNestingDepth) {
            m_nestingDepth++;
            selector = getPseudoSelector();
            m_nestingDepth--;
        }
    } else if (token->isSymbol('&')) {
        selector = getNestingSelector();
    } else {
        return nullptr;
    }

    if (!selector) {
        m_failedParsing = true;
    }

    return selector;
}

// CSS Nesting: the nesting selector &. Inside a nested style rule it marks
// where the parent rule's selector is spliced in (see
// combineNestedSelectorBranch()); at the top level it is :scope, per
// https://drafts.csswg.org/css-nesting-1/#nesting-selector.
CSSSelector* CSSParser::getNestingSelector()
{
    getToken(false, true); // consume '&'
    CSSPseudoSelector* selector =
        new CSSPseudoSelector(CSSSelector::Type::PseudoClass);
    if (m_nestingSelectorContexts.size() == 0) {
        // Top-level & refers to no parent rule: it acts as :scope.
        selector->updatePseudoType(
            starfish(), starfish()->staticStrings()->m_scopeSelector, false);
    } else {
        selector->updatePseudoType(
            starfish(), starfish()->staticStrings()->m_nestingSelector, false);
    }
    return selector;
}

bool CSSParser::isNestingSelectorItem(CSSSelector* selector)
{
    return selector->type() == CSSSelector::Type::PseudoClass &&
           selector->asCSSPseudoSelector()->pseudoType() ==
               CSSSelector::PseudoNesting;
}

// The items a match of the branch may visit: a shared :is() stand-in (see
// nestingContextFor()) counts its arguments' items, so it costs the nesting
// budget what the spliced list would have.
uint64_t CSSParser::nestingMatchWeight(CSSSelectorList* branch)
{
    uint64_t weight = 0;
    for (const CSSSelectorListItem& item : *branch) {
        CSSSelector* selector = item.m_selector;
        if (m_nestingStandIns.count(selector)) {
            for (CSSSelectorList* argument :
                 selector->asCSSPseudoSelector()->selectorArguments()) {
                weight += argument->size();
            }
        } else {
            weight++;
        }
    }
    return weight;
}

// css-nesting-1: & is :is(<parent selector list>). Splicing each parent
// branch in is equivalent while all branches share one specificity, and
// keeps the subject compound's rule buckets; past a few items, or with mixed
// specificities, one shared :is() stands in for the list, so a nested rule
// costs its own selector and specificity follows the most specific branch.
// https://drafts.csswg.org/css-nesting-1/#nest-selector
// shortcut: a list holding a stand-in, a pseudo-element or a :host-family
// selector is spliced, so stand-ins never nest (matching would turn
// exponential in depth), a pseudo-element branch, which & cannot represent,
// keeps matching nothing instead of adding its specificity, and :host keeps
// its shadow-scope routing, which looks at top-level items only; such a list
// keeps the spliced specificities. Upgrade with memoized :is() matching.
GCVector<CSSSelectorList*>* CSSParser::nestingContextFor(
    GCVector<CSSSelectorList*>* branches)
{
    const size_t kMaxSplicedParentItems = 32;
    size_t items = 0;
    bool sameSpecificity = true;
    for (CSSSelectorList* branch : *branches) {
        for (const CSSSelectorListItem& item : *branch) {
            if (m_nestingStandIns.count(item.m_selector) ||
                item.m_selector->type() == CSSSelector::Type::PseudoElement ||
                item.m_selector->isPseudoClassHostFamilySelector()) {
                return branches;
            }
        }
        items += branch->size();
        sameSpecificity = sameSpecificity && branch->specificity() ==
                                                 (*branches)[0]->specificity();
    }
    if (items <= kMaxSplicedParentItems && sameSpecificity) {
        return branches;
    }
    CSSPseudoSelector* is =
        new CSSPseudoSelector(CSSSelector::Type::PseudoClass);
    is->updatePseudoType(starfish(), starfish()->staticStrings()->m_isSelector,
                         true);
    for (CSSSelectorList* branch : *branches) {
        // A copy: the parent rule moves its own lists into its StyleRules.
        is->selectorArguments().push_back(new (GC) CSSSelectorList(*branch));
    }
    m_nestingStandIns.insert(is);
    CSSSelectorList* standIn = new (GC) CSSSelectorList();
    standIn->push_back(CSSSelectorListItem(is));
    GCVector<CSSSelectorList*>* context = new (GC) GCVector<CSSSelectorList*>();
    context->push_back(standIn);
    return context;
}

// Splices one nested selector branch into one parent branch. The selector
// list layout produced by parseComplexSelector() is a flat item list running
// from the subject compound to the leftmost compound, where item i's
// relation is the combinator between item i's compound and item i+1's
// compound (SubSelector = same compound).
//
// For an & item at [s..e] (its compound; the compound's boundary relation is
// carried by item e), the parent branch's items are spliced in:
//  - & alone in its compound: the parent branch's item list takes over the
//    compound's boundary relation (on the parent's last item).
//  - & sharing its compound with other simple selectors: the parent branch's
//    subject compound merges into that compound, the parent branch's further
//    compounds follow the merged one (the parent's subject boundary relation
//    moves to the merged compound's boundary item), and the merged
//    compound's original boundary relation moves to the parent branch's last
//    item.
CSSSelectorList* CSSParser::combineNestedSelectorBranch(
    CSSSelectorList* parentBranch, CSSSelectorList* nestedBranch)
{
    CSSSelectorList* out = new (GC) CSSSelectorList();
    size_t nestedSize = nestedBranch->size();
    size_t parentSize = parentBranch->size();

    bool hasNesting = false;
    for (size_t j = 0; j < nestedSize; j++) {
        if (isNestingSelectorItem((*nestedBranch)[j].m_selector)) {
            hasNesting = true;
            break;
        }
    }
    if (!hasNesting) {
        // A nested branch without & has an implicit &: its selector is a
        // descendant of the parent branch's subject.
        for (size_t i = 0; i < nestedSize; i++) {
            CSSSelectorListItem item = nestedBranch->at(i);
            if (i == nestedSize - 1) {
                item.m_relation = CSSSelectorListItem::Descendant;
            }
            out->push_back(item);
        }
        for (size_t j = 0; j < parentSize; j++) {
            out->push_back(parentBranch->at(j));
        }
        return out;
    }

    size_t i = 0;
    while (i < nestedSize) {
        CSSSelectorListItem item = nestedBranch->at(i);
        if (!isNestingSelectorItem(item.m_selector)) {
            out->push_back(item);
            i++;
            continue;
        }

        // The compound containing &: [s..e], with its boundary relation on
        // item e (SubSelector only links items within one compound).
        size_t s = i;
        while (s > 0 && (*nestedBranch)[s - 1].m_relation ==
                            CSSSelectorListItem::SubSelector) {
            s--;
        }
        size_t e = i;
        while (e + 1 < nestedSize && (*nestedBranch)[e].m_relation ==
                                         CSSSelectorListItem::SubSelector) {
            e++;
        }
        CSSSelectorListItem::RelationType boundary =
            (*nestedBranch)[e].m_relation;

        // Parent branch subject compound: items [0..subjectEnd].
        size_t subjectEnd = 0;
        while (subjectEnd + 1 < parentSize &&
               (*parentBranch)[subjectEnd].m_relation ==
                   CSSSelectorListItem::SubSelector) {
            subjectEnd++;
        }
        CSSSelectorListItem::RelationType subjectBoundary =
            (*parentBranch)[subjectEnd].m_relation;

        bool mergedCompound = i < e;
        CSSSelectorListItem p0 = parentBranch->at(0);
        if (mergedCompound) {
            // The parent's subject compound merges into the &-compound.
            p0.m_relation = CSSSelectorListItem::SubSelector;
        } else if (parentSize == 1) {
            // A single-item parent branch simply takes over the boundary.
            p0.m_relation = boundary;
        }
        out->push_back(p0);
        // The rest of the parent's subject compound; its boundary relation
        // is absorbed (or moved below) by the merge.
        for (size_t j = 1; j <= subjectEnd; j++) {
            CSSSelectorListItem pj = parentBranch->at(j);
            pj.m_relation = CSSSelectorListItem::SubSelector;
            out->push_back(pj);
        }
        // The &-compound's remaining simple selectors follow the parent's
        // subject inside the merged compound.
        for (size_t j = i + 1; j <= e; j++) {
            CSSSelectorListItem nj = nestedBranch->at(j);
            if (mergedCompound && parentSize > subjectEnd + 1 && j == e) {
                // The parent branch has further compounds: the parent
                // subject's boundary relation moves onto the merged
                // compound's boundary item.
                nj.m_relation = subjectBoundary;
            }
            out->push_back(nj);
        }
        // The parent branch's remaining compounds, carrying the &-compound's
        // original boundary relation on their last item.
        if (!mergedCompound) {
            for (size_t j = subjectEnd + 1; j < parentSize; j++) {
                out->push_back(parentBranch->at(j));
            }
            if (parentSize > 1) {
                (*out)[out->size() - 1].m_relation = boundary;
            }
        } else {
            for (size_t j = subjectEnd + 1; j < parentSize; j++) {
                out->push_back(parentBranch->at(j));
            }
            (*out)[out->size() - 1].m_relation = boundary;
        }

        i = e + 1;
    }
    return out;
}

bool CSSParser::parseName(CSSTokenString& name, bool& hasPrefix,
                          CSSTokenString& prefix)
{
    hasPrefix = false;

    RefPtr<CSSToken> firstToken = currentToken();
    if (firstToken->isIdent()) {
        name = *firstToken->value();
        getToken(false, true);
    } else if (firstToken->isSymbol('*')) {
        name.appendChar('*');
        getToken(false, true);
    } else if (firstToken->isSymbol('|')) {
        // Bare `|name` form -- no prefix text before the separator; don't
        // consume it here, the check below does.
    } else {
        return false;
    }

    if (!currentToken()->isSymbol('|')) {
        // No namespace separator followed -- `name` above is already the
        // final (unqualified) name.
        return true;
    }

    // What was parsed above was actually the prefix (empty for the bare
    // `|name` form), not the final name.
    hasPrefix = true;
    prefix = name;
    name.clear();

    getToken(false, true); // A namespace separator must adjoin its local name.
    RefPtr<CSSToken> nameToken = currentToken();
    if (nameToken->isIdent()) {
        name = *nameToken->value();
        getToken(false, true);
    } else if (nameToken->isSymbol('*')) {
        name.appendChar('*');
        getToken(false, true);
    } else {
        m_failedParsing = true;
        return false;
    }

    return true;
}

// Selectors permit only specific pseudo-element chains: ::slotted() may be
// followed by a tree-abiding pseudo-element (css-shadow-1), and ::before /
// ::after may carry ::marker (css-lists-3). Anything else after a
// pseudo-element invalidates the selector. User-action pseudo-classes after a
// pseudo-element (`::before:hover`, Selectors 4) are valid per spec too but
// are not supported yet, so they keep failing here.
static bool mayFollowPseudoElement(CSSSelector::PseudoType preceding,
                                   CSSSelector* follower)
{
    if (preceding == CSSSelector::PseudoSlotted) {
        return follower->isTreeAbidingPseudoElement();
    }
    if (preceding == CSSSelector::PseudoBefore ||
        preceding == CSSSelector::PseudoAfter) {
        return follower->type() == CSSSelector::PseudoElement &&
               follower->asCSSPseudoSelector()->pseudoType() ==
                   CSSSelector::PseudoMarker;
    }
    return false;
}

void CSSParser::parseCompoundSelector(CSSSelectorList* selectorList)
{
    CSSSelector* compoundSelector;

    CSSTokenString elementName;
    bool hasPrefix = false;
    CSSTokenString prefix;
    CSSSelector::PseudoType compoundPseudoElement = CSSSelector::PseudoNone;
    if (!parseName(elementName, hasPrefix, prefix)) {
        compoundSelector = getSimpleSelector();

        if (!compoundSelector) {
            return;
        }
        if (compoundSelector->type() == CSSSelector::PseudoElement) {
            compoundPseudoElement =
                compoundSelector->asCSSPseudoSelector()->pseudoType();
        }

        selectorList->push_back(CSSSelectorListItem(compoundSelector));
    }

    bool foundPseudoClassHost = false;
    while (CSSSelector* simpleSelector = getSimpleSelector()) {
        if (compoundPseudoElement != CSSSelector::PseudoNone &&
            !mayFollowPseudoElement(compoundPseudoElement, simpleSelector)) {
            m_failedParsing = true;
            return;
        }
        if (simpleSelector->isPseudoClassHostFamilySelector()) {
            foundPseudoClassHost = true;
        }
        if (simpleSelector->type() == CSSSelector::PseudoElement) {
            compoundPseudoElement =
                simpleSelector->asCSSPseudoSelector()->pseudoType();
        }
        selectorList->push_back(CSSSelectorListItem(simpleSelector));
    }

    if (selectorList->size() > 0) {
        selectorList->back().m_relation = CSSSelectorListItem::None;
    }

    if (elementName.length()) {
        // An explicit type/universal token -- never the implicit-
        // default-namespace case stripImplicitDefaultNamespaceFromSubject()
        // exempts, even when this token's own namespace happens to come
        // from the ambient default (a bare `*`/`div` with no `|` prefix but
        // an in-scope @namespace still counts as "explicit" per spec
        // wording).
        m_lastCompoundAddedImplicitDefaultNamespace = false;

        bool isStar = elementName.equals("*");

        // Resolve an explicit prefix (svg|div, *|div, |div) or fall back to
        // an in-scope default namespace (@namespace "uri"; div{}) -- see
        // CSSNamespacedTagSelector (Style.h) for the nsURI convention ("*" =
        // any namespace, empty = no namespace).
        Optional<AtomicString> nsURI;
        bool explicitNamespace = false;
        if (hasPrefix) {
            nsURI = determineNamespace(prefix);
            if (!nsURI) {
                // Undeclared prefix -- invalid selector, drop the whole rule
                // (this is what issue #5041 is about: a selector like
                // `:not(foo|div)` with an undeclared `foo` must invalidate
                // the rule, not degenerate into a compound that can never
                // match anything while still parsing "successfully").
                m_failedParsing = true;
                return;
            }
            explicitNamespace = true;
        } else if (m_styleSheet) {
            nsURI = m_styleSheet->defaultNamespaceURI();
        }

        // CSSOM omits the wildcard namespace prefix when an unprefixed
        // selector already matches every namespace.
        if (explicitNamespace && prefix.equals("*") &&
            (!m_styleSheet || !m_styleSheet->defaultNamespaceURI())) {
            nsURI = Optional<AtomicString>();
        }

        if (isStar && !nsURI.hasValue() && selectorList->size() > 0 &&
            !foundPseudoClassHost) {
            // Note: foundPseudoClassHost
            // We suppress the creation of universal selectors in most cases.
            // but in the case of Pseudo class host, the two types must be
            // strictly distinguished.
            // For example: :host{}, *:host
            // A namespace-constrained universal (explicit prefix or default
            // namespace) is never suppressed this way -- unlike a bare `*`,
            // it adds a real matching constraint that can't be folded away.
            return;
        }

        auto rt = selectorList->size() == 0 ? CSSSelectorListItem::None
                                            : CSSSelectorListItem::SubSelector;
        CSSSelector* selector;
        if (nsURI.hasValue()) {
            // Preserve original identifier case so non-HTML (e.g. SVG camelCase
            // tags like feFlood) and XML type selectors match case-sensitively
            // per Selectors 4 § 3.3 / HTML § 4.16.3. Keep the ASCII-lowercased
            // form only when the parsed name contains uppercase letters.
            AtomicString localName =
                isStar ? starfish()->staticStrings()->m_asterisk
                       : elementName.toAtomicString(starfish());
            AtomicString lowercasedLocalName =
                isStar ? localName : elementName.toAttrAtomicString(starfish());
            QualifiedName qname =
                explicitNamespace
                    ? QualifiedName(prefix.toAttrAtomicString(starfish()),
                                    nsURI.getValue(), localName)
                    : QualifiedName(nsURI.getValue(), localName);
            selector = new CSSNamespacedTagSelector(
                qname, lowercasedLocalName != localName ? lowercasedLocalName
                                                        : AtomicString());
        } else if (isStar) {
            selector = getSelector({ CSSSelector::Type::Universal,
                                     CSSSelector::PseudoNone,
                                     CSSSelector::CaseInsensitive,
                                     starfish()->staticStrings()->m_asterisk });
        } else {
            AtomicString tagText = elementName.toAtomicString(starfish());
            AtomicString lowercasedText =
                elementName.toAttrAtomicString(starfish());
            if (lowercasedText != tagText) {
                selector =
                    new CSSCaseInsensitiveTagSelector(tagText, lowercasedText);
            } else {
                selector = getSelector(
                    { CSSSelector::Type::Tag, CSSSelector::PseudoNone,
                      CSSSelector::CaseInsensitive, tagText });
            }
        }

        selectorList->insert(selectorList->begin(),
                             CSSSelectorListItem(selector));
        selectorList->front().m_relation = rt;
    } else {
        // No explicit type/universal selector in this compound (e.g. `.foo`,
        // `:hover`) -- Selectors-4's default-namespace rule still implicitly
        // restricts the compound's subject to the default namespace, same
        // as it would for a bare type selector. If this compound turns out
        // to be the subject of a :is()/:where()/:not() branch,
        // stripImplicitDefaultNamespaceFromSubject() undoes it afterward
        // (spec exception) -- it needs to know, for exactly this compound,
        // whether that implicit selector got inserted, so reset on every
        // path through here, not just when one actually is.
        m_lastCompoundAddedImplicitDefaultNamespace = false;

        if (m_styleSheet) {
            Optional<AtomicString> defaultNS =
                m_styleSheet->defaultNamespaceURI();
            if (defaultNS.hasValue()) {
                QualifiedName qname(defaultNS.getValue(),
                                    starfish()->staticStrings()->m_asterisk);
                CSSSelector* selector = new CSSNamespacedTagSelector(qname);
                selectorList->insert(selectorList->begin(),
                                     CSSSelectorListItem(selector));
                selectorList->front().m_relation =
                    CSSSelectorListItem::SubSelector;
                m_lastCompoundAddedImplicitDefaultNamespace = true;
            }
        }
    }
}

// Selectors-4 (issue #5041) exempts the compound representing the
// *subject* of a :is()/:where()/:not() branch from the default-namespace
// rule, unless that compound has its own explicit type/universal
// selector. parseCompoundSelector() always applies the general rule
// first (matching a bare type selector's behavior), so this undoes it
// specifically for the subject once the whole branch has parsed -- see
// StyleResolver::matchSelector() for why the subject always ends up at
// index 0: each compound is merged at the FRONT of the growing selector
// list as parsing walks left-to-right, so the last (rightmost/subject)
// compound parsed occupies the lowest indices.
void CSSParser::stripImplicitDefaultNamespaceFromSubject(
    CSSSelectorList* selectorList)
{
    // The flag is a raw parser member, not scoped per-branch like
    // m_failedParsing -- a branch that failed to parse anything (size 0)
    // can still leave a stale `true` behind from an earlier, unrelated
    // compound, so this checks size defensively rather than asserting it.
    // Whenever the flag legitimately applies, the implicit selector was
    // inserted ahead of at least one other simple selector in the same
    // compound (see parseCompoundSelector()), so size is at least 2 and the
    // subject still has a real selector left at the new index 0 after
    // removing it -- its relation is untouched and already correct.
    if (!m_lastCompoundAddedImplicitDefaultNamespace ||
        selectorList->size() <= 1) {
        return;
    }
    selectorList->erase((size_t)0);
}

enum CompoundSelectorFlags {
    HasPseudoElementForRightmostCompound = 1 << 0,
    HasContentPseudoElement = 1 << 1
};

unsigned CSSParser::extractCompoundFlags(CSSSelector* simpleSelector)
{
    if (simpleSelector->type() != CSSSelector::PseudoElement) {
        return 0;
    }
    return HasPseudoElementForRightmostCompound;
}

void CSSParser::parseComplexSelector(CSSSelectorList* selectorList,
                                     bool relative)
{
    RefPtr<CSSToken> token = currentToken();
    while (token->isSGMLComment() || token->isWhiteSpace()) {
        token = getToken(false, true);
    }

    auto leading = CSSSelectorListItem::Descendant;
    if (relative && (token->isSymbol('>') || token->isSymbol('+') ||
                     token->isSymbol('~'))) {
        leading = parseCombinator();
    }

    parseCompoundSelector(selectorList);

    unsigned selectorSize = selectorList->size();
    if (selectorSize == 0) {
        return;
    }

    if (relative) {
        // The last item normally ends the selector. For a relative branch it
        // records the combinator connecting its leftmost compound to the
        // anchor.
        selectorList->back().m_relation = leading;
    }

    unsigned previousCompoundFlags = 0;
    for (size_t i = 0; i < selectorSize; i++) {
        previousCompoundFlags |=
            extractCompoundFlags((*selectorList)[i].m_selector);
        if (previousCompoundFlags) {
            break;
        }
    }

    if (m_failedParsing) {
        return;
    }

    while (CSSSelectorListItem::RelationType combinator = parseCombinator()) {
        CSSSelectorList secondSelectorList;

        parseCompoundSelector(&secondSelectorList);

        if (secondSelectorList.size() == 0) {
            if (combinator == CSSSelectorListItem::Child ||
                combinator == CSSSelectorListItem::AdjacentSibling ||
                combinator == CSSSelectorListItem::GeneralSibling) {
                m_failedParsing = true;
            }
            return;
        }

        if (previousCompoundFlags & HasPseudoElementForRightmostCompound) {
            m_failedParsing = true;
        }

        if (m_failedParsing) {
            return;
        }

        unsigned i = 0;
        CSSSelector* end = secondSelectorList[i].m_selector;
        unsigned compoundFlags = extractCompoundFlags(end);
        selectorSize = secondSelectorList.size();

        while (++i < selectorSize) {
            end = secondSelectorList[i].m_selector;
            compoundFlags |= extractCompoundFlags(end);
        }

        secondSelectorList.back().m_relation = combinator;

        if (previousCompoundFlags & HasContentPseudoElement) {
            secondSelectorList.back().m_relationIsAffectedByPseudoContent =
                true;
        }
        previousCompoundFlags = compoundFlags;
        selectorList->insert(selectorList->begin(), secondSelectorList.begin(),
                             secondSelectorList.end());
    }
}

bool CSSParser::parseComplexSelectorList(
    GCVector<CSSSelectorList*>& listOfSelectorList,
    bool stripSubjectDefaultNamespace, bool relative)
{
    CSSSelectorList* selectorList = new (GC) CSSSelectorList();
    parseComplexSelector(selectorList, relative);
    if (stripSubjectDefaultNamespace) {
        stripImplicitDefaultNamespaceFromSubject(selectorList);
    }

    if (selectorList->size() == 0) {
        return false;
    }

    listOfSelectorList.push_back(selectorList);

    RefPtr<CSSToken> token = currentToken();
    while (token->isNotNull() && token->isSymbol(',')) {
        do {
            token = getToken(false, true);
        } while (token->isSGMLComment() || token->isWhiteSpace());

        CSSSelectorList* nextSelectorList = new (GC) CSSSelectorList();
        parseComplexSelector(nextSelectorList, relative);
        if (stripSubjectDefaultNamespace) {
            stripImplicitDefaultNamespaceFromSubject(nextSelectorList);
        }
        if (nextSelectorList->size() == 0) {
            return false;
        }

        listOfSelectorList.push_back(nextSelectorList);
        token = currentToken();
    }

    if (m_failedParsing) {
        return false;
    }

    return true;
}

bool CSSParser::selectorArgumentsContainPseudoElement(
    const GCVector<CSSSelectorList*>& args)
{
    for (size_t i = 0; i < args.size(); i++) {
        CSSSelectorList* branch = args[i];
        for (size_t j = 0; j < branch->size(); j++) {
            if (branch->at(j).m_selector->type() ==
                CSSSelector::PseudoElement) {
                return true;
            }
        }
    }
    return false;
}

// In a forgiving list each branch is parsed independently. An invalid
// branch remains available to CSSOM and selector() feature queries.
void CSSParser::parseForgivingSelectorList(GCVector<CSSSelectorList*>& list,
                                           size_t branchStart)
{
    while (true) {
        preserveState();
        bool savedFailedParsing = m_failedParsing;
        m_failedParsing = false;

        CSSSelectorList* branch = new (GC) CSSSelectorList();
        parseComplexSelector(branch);
        // :is()/:where() branches get the same subject-compound exemption
        // as :not()'s -- see stripImplicitDefaultNamespaceFromSubject().
        stripImplicitDefaultNamespaceFromSubject(branch);

        bool branchIsValid =
            branch->size() > 0 && !m_failedParsing &&
            (currentToken()->isSymbol(',') || currentToken()->isSymbol(')'));
        if (branchIsValid) {
            for (size_t j = 0; j < branch->size(); j++) {
                if (branch->at(j).m_selector->type() ==
                    CSSSelector::PseudoElement) {
                    branchIsValid = false;
                    break;
                }
            }
        }

        m_failedParsing = savedFailedParsing;

        if (branchIsValid) {
            forgetState();
            list.push_back(branch);
        } else {
            restoreState();
            RefPtr<CSSToken> token = currentToken();
            while (token->isNotNull() && !token->isSymbol(',') &&
                   !token->isSymbol(')')) {
                if (token->isFunction() || token->isSymbol('(') ||
                    token->isSymbol('[') || token->isSymbol('{')) {
                    consumeComponentValue(token);
                } else {
                    token = getToken(false, true);
                }
            }
            // CSSOM preserves the original text of an invalid selector in a
            // forgiving list. It never matches and contributes no specificity.
            size_t end = m_scanner->getCurrentPos();
            if (token->isNotNull()) {
                --end; // Exclude the comma or closing parenthesis.
            }
            auto* raw = m_scanner->sourceRange(branchStart, end)->trim();
            auto* invalid = new CSSSelector(
                CSSSelector::UnKnown,
                AtomicString::createAtomicString(starfish(), raw));
            branch->clear();
            branch->push_back(CSSSelectorListItem(invalid));
            branch->back().m_relation = CSSSelectorListItem::None;
            list.push_back(branch);
        }

        RefPtr<CSSToken> token = currentToken();
        if (token->isNotNull() && token->isSymbol(',')) {
            branchStart = m_scanner->getCurrentPos();
            getToken(false, true);
            continue;
        }
        break;
    }
}

CSSTokenString CSSParser::parseDefaultPropertyValue(RefPtr<CSSToken> token,
                                                    bool preserveSource)
{
    GCVector<RefPtr<CSSToken>> willBeConcat;
    GCVector<RefPtr<CSSToken>> blocks;
    // bool foundPriority = false;
    bool isURLFunc = false;
    int urlTokens = 0;
    while (token->isNotNull()) {
        if ((token->isSymbol(';') || token->isSymbol('}') ||
             token->isSymbol('!')) &&
            !blocks.size()) {
            if (token->isSymbol('}') && willBeConcat.size() > 0) {
                ungetToken();
            }
            break;
        }
        if (token->isSymbol('{') || token->isSymbol('(') ||
            token->isSymbol('[') || token->isFunction()) {
            if (token->isFunction() && token->value()->equals("url(")) {
                blocks.push_back(token);
                isURLFunc = true;
            } else {
                if (token->isFunction()) {
                    blocks.push_back(CSSToken::createCharValueToken(
                        this, CSSToken::SYMBOL_TYPE, '('));
                } else {
                    blocks.push_back(token);
                }
            }
        } else if (token->isSymbol('}') || token->isSymbol(')') ||
                   token->isSymbol(']')) {
            if (blocks.size()) {
                RefPtr<CSSToken> ontop = blocks.back();
                if ((token->isSymbol('}') && ontop->isSymbol('{')) ||
                    (token->isSymbol(')') && ontop->isSymbol('(')) ||
                    (token->isSymbol(']') && ontop->isSymbol('['))) {
                    blocks.pop_back();
                } else if (token->isSymbol(')') &&
                           ontop->value()->equalsIgnoreCase("url(")) {
                    blocks.pop_back();
                    if (urlTokens > 2) {
                        return CSSTokenString();
                    }
                    isURLFunc = false;
                    urlTokens = 0;
                } else {
                    return CSSTokenString();
                }
            } else {
                return combineAndTrimTokenValues(willBeConcat, preserveSource);
            }
        }

        willBeConcat.push_back(token);
        if (isURLFunc) {
            token = getToken(true, false, true);
            urlTokens++;
        } else {
            token = getToken(false, false, false, preserveSource);
        }
    }
    /*
    if (values.length && valueText) {
        this.forgetState();
        aDecl.push(this._createJscsspDeclarationFromValuesArray(descriptor,
                   values, valueText));
        return valueText;
    }*/
    if (willBeConcat.size() > 0) {
        forgetState();
    }
    return combineAndTrimTokenValues(willBeConcat, preserveSource);
}

// Decodes the escapes inside the contents of a CSS string. Style sheet
// values reach the property parsers with quotes and backslashes still
// escaped, and CSSOM setters pass the author's source text.
// https://drafts.csswg.org/css-syntax/#consume-string-token
// https://drafts.csswg.org/css-syntax/#consume-escaped-code-point
String* CSSPropertyParser::unescapeString(const char* data, size_t length)
{
    if (!memchr(data, '\\', length)) {
        return String::fromUTF8(data, length);
    }
    auto isHex = [](char c) { return isxdigit((unsigned char)c) != 0; };
    std::string out;
    out.reserve(length);
    for (size_t i = 0; i < length; i++) {
        if (data[i] != '\\') {
            out += data[i];
            continue;
        }
        if (++i == length) {
            break;
        }
        char c = data[i];
        if (c == '\n' || c == '\f') {
            continue;
        }
        if (c == '\r') {
            if (i + 1 < length && data[i + 1] == '\n') {
                i++;
            }
            continue;
        }
        if (!isHex(c)) {
            out += c;
            continue;
        }
        size_t start = i;
        while (i < length && i - start < 6 && isHex(data[i])) {
            i++;
        }
        char32_t code =
            strtoul(std::string(data + start, i - start).c_str(), nullptr, 16);
        // One whitespace after a hex escape belongs to the escape.
        if (i + 1 < length && data[i] == '\r' && data[i + 1] == '\n') {
            i++;
        } else if (i == length || !memchr(" \t\n\r\f", data[i], 5)) {
            i--;
        }
        if (!code || (code >= 0xd800 && code <= 0xdfff) || code > 0x10ffff) {
            code = 0xfffd;
        }
        char buf[4];
        out.append(buf, utf32ToUtf8(code, buf));
    }
    return String::fromUTF8(out.data(), out.size());
}

// Remove comments from both sides of a tokenList & Concat
CSSTokenString CSSParser::combineAndTrimTokenValues(
    const GCVector<RefPtr<CSSToken>>& list, bool preserveSource)
{
    CSSTokenString result;
    for (RefPtr<CSSToken> item : list) {
        if (preserveSource && item->isComment()) {
            // Keep adjacent identifiers separate when reconstructing src.
            result.appendChar(' ');
        }
        if (item->hasStringValue()) {
            auto s = item->value();
            // The value is parsed again as source text, so a quote or
            // backslash decoded from an escape must be escaped again to
            // stay inside the string.
            // https://drafts.csswg.org/css-syntax/#consume-string-token
            bool reescape = item->isString() && item->isClosedString();
            for (size_t i = 0; i < s->length(); i++) {
                char32_t c = s->charAt(i);
                if (reescape && i > 0 && i + 1 < s->length() &&
                    (c == s->charAt(0) || c == '\\')) {
                    result.appendChar('\\');
                }
                result.appendChar(c);
            }
        }
    }
    return result;
}

CSSParser::ParseResult CSSParser::parseDeclaration(
    RefPtr<CSSToken> aToken, CSSStyleDeclaration* declaration,
    bool allowSrcProperty)
{
    preserveState();
    GCVector<RefPtr<CSSToken>> blocks;
    if (aToken->isIdent()) {
        RefPtr<CSSToken> token = getToken(true, true);
        if (token->isSymbol(':')) {
            // src is parsed again by CSSPropertyParser. Preserve its source
            // so decoded quotes and backslashes cannot become CSS syntax.
            // https://drafts.csswg.org/css-syntax/#consume-string-token
            // The identifiers of container-name are read again as well.
            bool preserveSource =
                (allowSrcProperty && aToken->isIdent("src")) ||
                aToken->isIdent("container-name") ||
                aToken->isIdent("container");
            token = getToken(true, true, false, preserveSource);
            CSSTokenString value =
                parseDefaultPropertyValue(token, preserveSource);
            token = currentToken();
            if (value.length()) { // no error above
                bool priority = false;
                if (token->isSymbol('!')) {
                    token = getToken(true, true);
                    if (token->isIdent("important")) {
                        priority = true;
                        token = getToken(true, true);
                        if (token->isSymbol(';') || token->isSymbol('}') ||
                            token->type() == CSSToken::NULL_TYPE) {
                            if (token->isSymbol('}')) {
                                ungetToken();
                            }
                        } else {
                            forgetState();
                            return ParseResult::Consumed;
                        }
                    } else {
                        forgetState();
                        return ParseResult::Consumed;
                    }
                }

                if (!aToken->value()->hasASCIIContent()) {
                    auto s = aToken->value()->toString()->toUTF8NonGCString();
                    STARFISH_LOG_ERROR("CSSParser: Unsupported property: %s",
                                       s.data());
                } else if (allowSrcProperty &&
                           aToken->value()->equalsIgnoreCase("unicode-range")) {
                    // A @font-face descriptor only, not a property, so it
                    // stays out of the property name lookup.
                    value.peekUTF8Buffer(
                        [](const char* buf, size_t len, void* data) -> size_t {
                            ((CSSStyleDeclaration*)data)
                                ->setUnicodeRange(buf, len, false);
                            return 0;
                        },
                        declaration);
                } else {
                    declaration->setProperty(aToken->value(), &value, priority,
                                             allowSrcProperty);
                }
                forgetState();
                return ParseResult::Consumed;
            }
        }
    } else if (aToken->isComment()) {
        /*
        if (this.mPreserveComments) {
            this.forgetState();
            var comment = new jscsspComment();
            comment.parsedCssText = aToken.value;
            aDecl.push(comment);
        }
        return aToken.value;
        */
        forgetState();
        return ParseResult::Consumed;
    }

    // we have an error here, let's skip it
    restoreState();
    blocks.clear();
    RefPtr<CSSToken> token = aToken;
    bool isURLFunc = false;

    while (token->isNotNull()) {
        if (token->isSymbol(';') && blocks.size() == 0) {
            break;
        } else if (token->isSymbol('}') && blocks.size() == 0) {
            ungetToken();
            break;
        } else if (token->isSymbol('{') || token->isSymbol('(') ||
                   token->isSymbol('[') || token->isFunction()) {
            if (token->isFunction() &&
                token->value()->equalsIgnoreCase("url(")) {
                blocks.push_back(token);
                isURLFunc = true;
            } else {
                if (token->isFunction()) {
                    blocks.push_back(CSSToken::createCharValueToken(
                        this, CSSToken::SYMBOL_TYPE, '('));
                } else {
                    blocks.push_back(token);
                }
            }
        } else if (token->isSymbol('}') || token->isSymbol(')') ||
                   token->isSymbol(']')) {
            if (blocks.size()) {
                RefPtr<CSSToken> ontop = blocks.back();
                if ((token->isSymbol('}') && ontop->isSymbol('{')) ||
                    (token->isSymbol(')') && ontop->isSymbol('(')) ||
                    (token->isSymbol(']') && ontop->isSymbol('['))) {
                    blocks.pop_back();
                } else if (token->isSymbol(')') &&
                           ontop->value()->equalsIgnoreCase("url(")) {
                    blocks.pop_back();
                    isURLFunc = false;
                }
            }
        }
        if (isURLFunc) {
            token = getToken(true, false, true);
            if (token->isString()) {
                String* tokenStr = token->value()->toString();
                if (tokenStr->startsWith(String::fromUTF8("'")) ||
                    tokenStr->startsWith(String::fromUTF8("\""))) {
                    // https://drafts.csswg.org/css-values-3/#urls
                    return ParseResult::ErrorFounded;
                }
            }
        } else {
            token = getToken(false, false);
        }
    }
    return ParseResult::Consumed;
}

bool CSSParser::currentTokenStartsNestedRule()
{
    RefPtr<CSSToken> token = currentToken();
    if (token->isSymbol('&') || token->isSymbol('.') || token->isSymbol('#') ||
        token->isSymbol('[') || token->isSymbol(':') || token->isSymbol('*') ||
        token->isSymbol('|')) {
        return true;
    }
    // A bare ident can be a property name or the start of a nested rule with
    // an implicit & (type selectors are allowed since css-nesting-1 moved to
    // real syntax parsing). Skip the try-parse for the common
    // `property :` shape.
    if (!token->isIdent()) {
        return false;
    }
    preserveState();
    getToken(true, true);
    RefPtr<CSSToken> next = currentToken();
    restoreState();
    return !next->isSymbol(':');
}

// The flattened rules must keep declarations on either side of a nested
// rule in source order (CSS Nesting, "nested declarations rule").
CSSParser::ParseResult CSSParser::parseNestedRuleAfterDeclarations(
    GCVector<StyleRuleBase*>& rules, CSSStyleDeclaration*& declarations,
    const GCVector<CSSSelectorList*>& parentSelectors, bool first)
{
    size_t nestedStart = rules.size();
    ParseResult result = parseNestedStyleRule(rules);
    if (result == ParseResult::Consumed && (first || declarations->length())) {
        size_t parentStart = rules.size();
        for (auto* selector : parentSelectors) {
            rules.push_back(
                new StyleRule(CSSSelectorList(*selector), declarations));
        }
        std::rotate(rules.begin() + nestedStart, rules.begin() + parentStart,
                    rules.end());
        declarations = new CSSStyleDeclaration(document());
    }
    return result;
}

// Parses a style rule nested inside another style rule's block:
// https://drafts.csswg.org/css-nesting-1/#defining-nested-rule. The nested
// selectors are desugared against the enclosing rule's selectors into plain
// combined selectors, so the result lands in the same rules list as
// top-level rules.
CSSParser::ParseResult CSSParser::parseNestedStyleRule(
    GCVector<StyleRuleBase*>& rules)
{
    STARFISH_ASSERT(m_nestingSelectorContexts.size() > 0);
    // Same bound as parseRules(): too deep a nested rule is not parsed as
    // one, so the caller skips it as a declaration instead of recursing.
    if (m_nestingSelectorContexts.size() >= kMaxBlockNestingDepth) {
        return ParseResult::Failed;
    }
    preserveState();
    m_failedParsing = false;

    GCVector<CSSSelectorList*> nestedList;
    bool validSelector = false;
    parseSelector(nestedList, validSelector);

    if (!validSelector || nestedList.size() == 0 || m_failedParsing ||
        !currentToken()->isSymbol('{')) {
        restoreState();
        m_failedParsing = false;
        return ParseResult::Failed;
    }
    getToken(true, false); // consume '{'

    // Desugar every nested branch against every parent branch. That is the
    // product of the two lists, with a parent copy per &, so it can grow
    // exponentially with depth. css-nesting-1 sets no limit; as an
    // implementation limit, a rule whose match would visit more items, or
    // whose selectors would take the sheet past its total, is invalid.
    const uint64_t maxCombinedItems = 16384;
    const uint64_t maxSheetNestedItems = 1 << 20;
    uint64_t combinedWeight = 0;
    uint64_t combinedItems = 0;
    GCVector<CSSSelectorList*>* parentBranches =
        nestingContextFor(m_nestingSelectorContexts.back());
    m_nestingSelectorContexts.back() = parentBranches;
    GCVector<CSSSelectorList*>* combined =
        new (GC) GCVector<CSSSelectorList*>();
    for (size_t i = 0; i < nestedList.size(); i++) {
        CSSSelectorList* nestedBranch = nestedList[i];
        size_t nestingCount = 0;
        for (size_t k = 0; k < nestedBranch->size(); k++) {
            if (isNestingSelectorItem((*nestedBranch)[k].m_selector)) {
                nestingCount++;
            }
        }
        for (size_t j = 0; j < parentBranches->size(); j++) {
            // Upper bound of the branch combineNestedSelectorBranch builds.
            uint64_t parentCopies = std::max<uint64_t>(nestingCount, 1);
            combinedItems += nestedBranch->size() +
                             parentCopies * (*parentBranches)[j]->size();
            combinedWeight +=
                nestedBranch->size() +
                parentCopies * nestingMatchWeight((*parentBranches)[j]);
            if (combinedWeight > maxCombinedItems ||
                m_nestedSelectorItems + combinedItems > maxSheetNestedItems) {
                restoreState();
                m_failedParsing = false;
                return ParseResult::Failed;
            }
            CSSSelectorList* branch =
                combineNestedSelectorBranch((*parentBranches)[j], nestedBranch);
            if (branch->size() > 0) {
                combined->push_back(branch);
            }
        }
    }
    if (combined->size() == 0) {
        restoreState();
        m_failedParsing = false;
        return ParseResult::Failed;
    }
    m_nestedSelectorItems += combinedItems;

    // Inner nested rules desugar against this rule's combined selectors.
    m_nestingSelectorContexts.push_back(combined);
    size_t firstRule = rules.size();

    CSSStyleDeclaration* declarations = new CSSStyleDeclaration(document());
    while (true) {
        RefPtr<CSSToken> token = currentToken();
        if (!token->isNotNull() || token->isSymbol('}')) {
            break;
        }
        if (currentTokenStartsNestedRule()) {
            ParseResult nested = parseNestedRuleAfterDeclarations(
                rules, declarations, *combined, rules.size() == firstRule);
            if (nested == ParseResult::Consumed) {
                // parseNestedStyleRule consumed the closing brace; the
                // current token is already the one after it.
                continue;
            }
            if (nested == ParseResult::ErrorFounded) {
                break;
            }
            // Failed: it was a declaration after all (or garbage); fall
            // through to parseDeclaration, which skips it to ; or }.
        }
        if (parseDeclaration(token, declarations) ==
            ParseResult::ErrorFounded) {
            break;
        }
        getToken(true, false);
    }

    m_nestingSelectorContexts.pop_back();

    // The end of input closes the block too (css-syntax-3 "consume a
    // block's contents"), as it does for the enclosing top-level rule.
    RefPtr<CSSToken> token = currentToken();
    if (token->isNotNull() && !token->isSymbol('}')) {
        restoreState();
        m_failedParsing = false;
        return ParseResult::Failed;
    }
    getToken(true, false); // consume '}'

    if (rules.size() == firstRule || declarations->length()) {
        for (auto* selector : *combined) {
            rules.push_back(new StyleRule(std::move(*selector), declarations));
        }
    }
    forgetState();
    return ParseResult::Consumed;
}

CSSParser::ParseResult CSSParser::parseStyleDeclarations(
    CSSStyleDeclaration*& declarations, bool& valid, bool& invalidDeclaration,
    bool hasSelector, bool validSelector, bool isQueryingSelector,
    GCVector<StyleRuleBase*>* nestedRules)
{
    STARFISH_ASSERT(declarations != nullptr);
    size_t firstRule = nestedRules ? nestedRules->size() : 0;
    auto* parentSelectors =
        nestedRules ? m_nestingSelectorContexts.back() : nullptr;
    if (hasSelector) {
        RefPtr<CSSToken> token = currentToken();
        if (token->isSymbol('{')) {
            RefPtr<CSSToken> token = getToken(true, false);
            while (true) {
                if (!token->isNotNull() || token->isSymbol('}')) {
                    valid = true;
                    break;
                } else {
                    if (nestedRules && currentTokenStartsNestedRule()) {
                        ParseResult nested = parseNestedRuleAfterDeclarations(
                            *nestedRules, declarations, *parentSelectors,
                            nestedRules->size() == firstRule);
                        if (nested == ParseResult::Consumed) {
                            // parseNestedStyleRule consumed the closing
                            // brace; the current token is already the one
                            // after it.
                            token = currentToken();
                            continue;
                        }
                        if (nested == ParseResult::ErrorFounded) {
                            valid = true;
                            invalidDeclaration = true;
                            break;
                        }
                        // Failed: not a nested rule after all; fall through
                        // to parseDeclaration.
                    }
                    if (parseDeclaration(token, declarations) ==
                        ParseResult::ErrorFounded) {
                        valid = true;
                        invalidDeclaration = true;
                        break;
                    }
                }
                token = getToken(true, false);
            }
        } else if (isQueryingSelector) {
            valid = true;
        }
    } else if (!validSelector) {
        if (isQueryingSelector) {
            forgetState();
            return ParseResult::Failed;
        } else {
            // selector is invalid so the whole rule is invalid with it
            RefPtr<CSSToken> token = getToken(true, true);
            while (!token->isSymbol('{') && token->isNotNull()) {
                token = getToken(true, false);
            }
            if (token->isSymbol('{')) {
                token = getToken(true, false);
            }
            while (true) {
                if (!token->isNotNull() || token->isSymbol('}')) {
                    forgetState();
                    return ParseResult::Failed;
                } else {
                    parseDeclaration(token, declarations);
                }
                token = getToken(true, false);
            }
        }
    }

    return ParseResult::Consumed;
}

CSSParser::ParseResult CSSParser::parseStyleRule(
    RefPtr<CSSToken> aToken, GCVector<StyleRuleBase*>& rules,
    AllowedRulesType allowedRules, GCVector<CSSSelectorList*>* sList,
    bool isQueryingSelector)
{
    if (allowedRules > RegularRules) {
        return ParseResult::Failed;
    }

    preserveState();
    // first let's see if we have a selector here...
    bool validSelector = true;

    GCVector<CSSSelectorList*> list;
    parseSelector(list, validSelector);

    bool valid = false;
    bool invalidDeclaration = false;

    CSSStyleDeclaration* declarations = new CSSStyleDeclaration(document());

    // While this rule's block is parsed, its selectors are the parent
    // context for nested rules (see parseNestedStyleRule()). The selector
    // above was parsed with an empty stack, so a top-level & became :scope.
    GCVector<CSSSelectorList*>* nestingContext = nullptr;
    if (!isQueryingSelector) {
        nestingContext = new (GC) GCVector<CSSSelectorList*>();
        for (size_t i = 0; i < list.size(); i++) {
            nestingContext->push_back(list[i]);
        }
        m_nestingSelectorContexts.push_back(nestingContext);
    }

    size_t firstRule = rules.size();
    CSSParser::ParseResult ret = parseStyleDeclarations(
        declarations, valid, invalidDeclaration, list.size() > 0, validSelector,
        isQueryingSelector, !isQueryingSelector ? &rules : nullptr);
    if (nestingContext) {
        m_nestingSelectorContexts.pop_back();
    }
    if (ret != CSSParser::ParseResult::Consumed) {
        return ret;
    }

    if (isQueryingSelector) {
        if (!getToken(true, false)->isNull()) {
            sList->clear();
            return ParseResult::Failed;
        }
    }

    if (valid) {
        if (isQueryingSelector) {
            sList->assign(list.begin(), list.end());
        } else if (rules.size() == firstRule || declarations->length()) {
            unsigned size = list.size();
            for (unsigned i = 0; i < size; ++i) {
                rules.push_back(
                    new StyleRule(std::move(*list[i]), declarations));
            }
        }
        forgetState();
        return invalidDeclaration ? ParseResult::ErrorFounded
                                  : ParseResult::Consumed;
    }
    restoreState();
    addUnknownAtRule();

    return ParseResult::Failed;
}

void CSSParser::addUnknownAtRule()
{
    GCVector<RefPtr<CSSToken>> blocks;
    RefPtr<CSSToken> token = getToken(true, false);
    while (token->isNotNull()) {
        if (token->isSymbol(';') && !blocks.size()) {
            break;
        } else if (token->isSymbol('{') || token->isSymbol('(') ||
                   token->isSymbol('[') || token->isFunction()) {
            if (token->isFunction()) {
                blocks.push_back(CSSToken::createCharValueToken(
                    this, CSSToken::SYMBOL_TYPE, '('));
            } else {
                blocks.push_back(token);
            }
        } else if (token->isSymbol('}') || token->isSymbol(')') ||
                   token->isSymbol(']')) {
            if (blocks.size()) {
                RefPtr<CSSToken> ontop = blocks.back();
                if ((token->isSymbol('}') && ontop->isSymbol('{')) ||
                    (token->isSymbol(')') && ontop->isSymbol('(')) ||
                    (token->isSymbol(']') && ontop->isSymbol('['))) {
                    blocks.pop_back();
                    if (!blocks.size() && token->isSymbol('}')) {
                        break;
                    }
                }
            }
        }
        token = getToken(false, false);
    }
}

void CSSParser::reportError(const char* aMsg)
{
    STARFISH_ASSERT(aMsg != nullptr);
    m_error = String::createASCIIString(aMsg, strlen(aMsg));
}

static CSSParser::AllowedRulesType computeNewAllowedRules(
    CSSParser::AllowedRulesType allowedRules, StyleRuleBase* rule)
{
    if (!rule || allowedRules == CSSParser::KeyframeRules ||
        allowedRules == CSSParser::NoRules) {
        return allowedRules;
    }
    STARFISH_ASSERT(allowedRules <= CSSParser::RegularRules);
    if (rule->isLayerStatementRule() &&
        allowedRules == CSSParser::AllowCharsetRules) {
        // https://drafts.csswg.org/css-cascade-5/#layer-empty
        // It does not end the @import rules unless it comes after one.
        return allowedRules;
    }
    if (rule->isCharsetRule() || rule->isImportRule()) {
        return CSSParser::AllowImportRules;
    }
    if (rule->isNamespaceRule()) {
        return CSSParser::AllowNamespaceRules;
    }
    return CSSParser::RegularRules;
}

bool CSSParser::parseCharsetRule(GCVector<StyleRuleBase*>& rules)
{
    RefPtr<CSSToken> token = getToken(false, false);
    StringBuilder s;
    if (token->isAtRule("@charset") &&
        token->value()->equals("@charset")) { // lowercase check
        s.appendString(token->value()->toString());
        token = getToken(false, false);
        s.appendString(token->value()->toString());
        if (token->isWhiteSpace(' ')) {
            token = getToken(false, false);
            s.appendString(token->value()->toString());
            if (token->isString()) {
                // String* encoding = token->m_value;
                token = getToken(false, false);
                s.appendString(token->value()->toString());
                if (token->isSymbol(';')) {
                    // var rule = new jscsspCharsetRule();
                    // rule.encoding = encoding;
                    // rule.parsedCssText = s;
                    // rule.parentStyleSheet = aSheet;
                    // aSheet.cssRules.push(rule);
                    return true;
                } else {
                    reportError(kCHARSET_RULE_MISSING_SEMICOLON);
                }
            } else {
                reportError(kCHARSET_RULE_CHARSET_IS_STRING);
            }
        } else {
            reportError(kCHARSET_RULE_MISSING_WS);
        }
    }

    addUnknownAtRule();
    return false;
}

RefPtr<CSSToken> CSSParser::makeToken(String* str)
{
    m_lookAhead = nullptr;
    m_token = nullptr;
    m_preserveWS = false;
    m_preserveComments = false;
    m_scanner = new CSSScanner(this, str);

    return getToken(false, false);
}

void CSSParser::consumeComponentValue(RefPtr<CSSToken>& token)
{
    unsigned nestingLevel = 0;

    do {
        if (token->isFunction() || token->isSymbol('{') ||
            token->isSymbol('(') || token->isSymbol('[')) {
            nestingLevel++;
        } else if (token->isSymbol('}') || token->isSymbol(')') ||
                   token->isSymbol(']')) {
            nestingLevel--;
        }
        token = getToken(false, true);
    } while (nestingLevel && token->isNotNull());
}

StyleRuleMedia* CSSParser::parseMediaRule(bool isInsertedByUser)
{
    preserveState();
    RefPtr<CSSToken> token = getToken(true, true);

    while (token->isNotNull() && !token->isSymbol('{') &&
           !token->isSymbol(';')) {
        consumeComponentValue(token);
    }

    if (token->isSymbol(';')) {
        ungetToken();
        forgetState();
        return nullptr;
    }
    restoreState();

    preserveState();
    token = getToken(true, true);

    bool hasMediaRule = false;
    MediaQuerySet* mediaQuerySet;
    if (token->isNotNull()) {
        mediaQuerySet = parseMediaQuery();
        hasMediaRule = true;
    } else {
        forgetState();
        return nullptr;
    }

    token = currentToken();
    if (token->isSymbol('}') || token->isSymbol(';')) {
        forgetState();
        return nullptr;
    }

    GCVector<StyleRuleBase*> rootRule;
    if (token->isSymbol('{') && hasMediaRule) {
        parseRules(token, rootRule, RuleListType::RegularRuleList,
                   isInsertedByUser);
        forgetState();
        return new StyleRuleMedia(mediaQuerySet, rootRule);
    }

    forgetState();
    return nullptr;
}

StyleRuleImport* CSSParser::parseImportRule()
{
    preserveState();

    RefPtr<CSSToken> token = getToken(true, true);

    while (token->isNotNull() && !token->isSymbol('{') &&
           !token->isSymbol(';')) {
        consumeComponentValue(token);
    }

    if (!token->isSymbol(';')) {
        ungetToken();
        forgetState();
        return nullptr;
    }

    restoreState();

    Optional<String*> url = parseURLString();
    if (!url.hasValue()) {
        return nullptr;
    }

    getToken(true, false);
    Optional<CascadeLayerName*> layerName = parseImportLayer();
    MediaQuerySet* mediaQuery = parseMediaQuery();
    return new StyleRuleImport(url.getValue(), layerName, mediaQuery);
}

Optional<CascadeLayerName*> CSSParser::parseImportLayer()
{
    RefPtr<CSSToken> token = currentToken();
    if (token->isIdent("layer")) {
        getToken(true, true);
        return new CascadeLayerName();
    }
    if (!token->isFunction("layer(")) {
        return NullOption;
    }

    preserveState();
    token = getToken(true, true);
    CascadeLayerName* name = new CascadeLayerName();
    if (parseLayerName(token, *name)) {
        if (token->isWhiteSpace()) {
            token = getToken(true, true);
        }
        if (token->isSymbol(')')) {
            forgetState();
            getToken(true, true);
            return name;
        }
    }
    // An invalid layer() is a <general-enclosed> media query.
    restoreState();
    return NullOption;
}

static bool isFontRelatedKey(CSSStyleValuePair::KeyKind key)
{
    if ((key >= CSSStyleValuePair::KeyKind::FontSize &&
         key <= CSSStyleValuePair::KeyKind::FontKerning) ||
        key == CSSStyleValuePair::KeyKind::FontFamily ||
        key == CSSStyleValuePair::KeyKind::Src ||
        key == CSSStyleValuePair::KeyKind::UnicodeRange) {
        return true;
    }
    return false;
}

// An @font-face block consists of descriptors only (css-fonts-4 §4), so what
// parsed as an ordinary or a custom property has no place in it.
static void removeNonFontFaceDescriptors(CSSStyleDeclaration* decl)
{
    if (decl->cssCustomValues()) {
        decl->cssCustomValues()->clear();
    }
    for (size_t i = 0; i < decl->cssValues().size(); i++) {
        auto keyKind = decl->cssValues()[i].keyKind();
        if (!isFontRelatedKey(keyKind)) {
            decl->removeCSSValuePair(keyKind);
            i--;
        }
    }
}

StyleRuleFontFace* CSSParser::parseFontFaceRule()
{
    preserveState();

    CSSStyleDeclaration* decl = new CSSStyleDeclaration(document());

    RefPtr<CSSToken> token = getToken(true, false);
    bool valid = false;
    if (token->isSymbol('{')) {
        RefPtr<CSSToken> token = getToken(true, false);
        while (true) {
            if (!token->isNotNull()) {
                valid = true;
                break;
            }
            if (token->isSymbol('}')) {
                valid = true;
                break;
            } else {
                parseDeclaration(token, decl, true);
            }
            token = getToken(true, false);
        }
    }

    if (valid) {
        forgetState();

        removeNonFontFaceDescriptors(decl);

        if (decl->hasCSSValuePair(CSSStyleValuePair::KeyKind::FontFamily)) {
            return new StyleRuleFontFace(decl);
        } else if (decl->hasCSSValuePair(
                       CSSStyleValuePair::KeyKind::FontSize) ||
                   decl->hasCSSValuePair(
                       CSSStyleValuePair::KeyKind::FontWeight) ||
                   decl->hasCSSValuePair(
                       CSSStyleValuePair::KeyKind::FontStyle) ||
                   decl->hasCSSValuePair(
                       CSSStyleValuePair::KeyKind::FontKerning) ||
                   decl->hasCSSValuePair(CSSStyleValuePair::KeyKind::Src)) {
            return new StyleRuleFontFace(new CSSStyleDeclaration(document()));
        } else {
            return nullptr;
        }
    }

    restoreState();
    addUnknownAtRule();

    return nullptr;
}

StyleRuleSupports* CSSParser::parseSupportsRule()
{
    // https://drafts.csswg.org/css-conditional-3/#at-supports
    preserveState();

    String* conditionText = String::emptyString;
    {
        preserveState();
        StringBuilder b;
        RefPtr<CSSToken> token;
        while ((token = getToken(false, true))->isNotNull()) {
            if (token->isSymbol('{') || token->isSymbol('}')) {
                break;
            }
            b.appendString(token->value()->toString());
        }
        conditionText = b.finalize()->trim();
        restoreState();
    }

    m_supportOperandStack.clear();
    m_supportOperatorStack.clear();

    if (currentToken()->isAtRule("@supports")) {
        getToken(true, true);
    }

    if (!parseSupportsCondition()) {
        restoreState();
        return nullptr;
    }

    GCVector<StyleRuleBase*> rules;
    if (!parseGroupRuleBody(rules)) {
        restoreState();
        return nullptr;
    }

    doLogicOperation();
    bool isSupported = m_supportOperandStack.back();
    StyleRuleSupports* supportsRule =
        new StyleRuleSupports(conditionText, isSupported, rules);

    forgetState();
    return supportsRule;
}

bool CSSParser::parseSupportsCondition()
{
    preserveState();

    if (parseSupportsNegation()) {
        forgetState();
        return true;
    }

    if (!parseSupportsConditionInParen()) {
        restoreState();
        return false;
    }

    // Looking for optional ( and | or )
    String* conjoiner = currentToken()->value()->toString()->toLower();
    if (conjoiner->equals("and") || conjoiner->equals("or")) {
        bool ok = false;
        preserveState();

        while (!currentToken()->isNull() && currentToken()->hasStringValue()) {
            if (!currentToken()->value()->toString()->equalsIgnoreCase(
                    conjoiner)) {
                ok = false;
                break;
            }

            getToken(true, true);
            if (!parseSupportsConditionInParen()) {
                ok = false;
                break;
            } else {
                ok = true;
                if (conjoiner->equals("and")) {
                    m_supportOperatorStack.push_back(And);
                } else {
                    m_supportOperatorStack.push_back(Or);
                }
            }
        }

        if (ok) {
            forgetState(); // matching preserveState() for this optional
                           // ( and | or )
            forgetState(); // matching preserveState() in this function
            return true;
        } else {
            restoreState(); // matching preserveState() for this optional
                            // ( and | or )
            restoreState(); // matching preserveState() in this function
            return false;
        }
    }

    forgetState();
    return true;
}

bool CSSParser::parseGroupRuleBody(GCVector<StyleRuleBase*>& rules)
{
    preserveState();

    RefPtr<CSSToken> token = currentToken();
    if (token->isSymbol('{')) {
        parseRules(token, rules, RuleListType::RegularRuleList);
        forgetState();
        return true;
    }

    restoreState();
    return false;
}

bool CSSParser::parseSupportsNegation()
{
    preserveState();

    RefPtr<CSSToken> token = currentToken();
    if (!token->value()->toString()->equalsIgnoreCase("not")) {
        restoreState();
        return false;
    }

    m_supportOperandStack.push_back(Paren);
    getToken(true, true);
    if (!parseSupportsConditionInParen()) {
        restoreState();
        return false;
    }

    doLogicOperation();
    TruthOp last = m_supportOperandStack.back();
    if (last == True) {
        m_supportOperandStack.back() = False;
    } else {
        m_supportOperandStack.back() = True;
    }

    forgetState();
    return true;
}

bool CSSParser::doLogicOperation()
{
    TruthOp result = False;
    while (m_supportOperatorStack.size() > 0) {
        LogicOp op = m_supportOperatorStack.back();
        m_supportOperatorStack.pop_back();

        if (m_supportOperandStack.size() < 2) {
            return false;
        }

        TruthOp rightOperand = m_supportOperandStack.back();
        m_supportOperandStack.pop_back();
        TruthOp leftOperand = m_supportOperandStack.back();
        m_supportOperandStack.pop_back();

        if (op == And) {
            result = (TruthOp)(leftOperand && rightOperand);
        } else {
            result = (TruthOp)(leftOperand || rightOperand);
        }

        if (!m_supportOperandStack.empty() &&
            m_supportOperandStack.back() == Paren) {
            m_supportOperandStack.pop_back();
            m_supportOperandStack.push_back(result);
            break;
        } else {
            m_supportOperandStack.push_back(result);
        }
    }

    return true;
}

static bool containsInvalidSelector(const CSSSelectorList& branch)
{
    for (const auto& item : branch) {
        auto* selector = item.m_selector;
        if (selector->type() == CSSSelector::UnKnown) {
            return true;
        }
        if (selector->type() == CSSSelector::PseudoClass ||
            selector->type() == CSSSelector::PseudoElement) {
            for (auto* argument :
                 selector->asCSSPseudoSelector()->selectorArguments()) {
                if (containsInvalidSelector(*argument)) {
                    return true;
                }
            }
        }
    }
    return false;
}

bool CSSParser::parseSupportsConditionInParen()
{
    preserveState();
    auto token = currentToken();
    if (token->isFunction() &&
        token->value()->toString()->equalsIgnoreCase("selector(")) {
        // CSS Conditional 4 requires support for every part of a single
        // complex selector, including branches in forgiving selector lists.
        getToken(true, true);
        bool savedFailure = m_failedParsing;
        m_failedParsing = false;
        CSSSelectorList branch;
        parseComplexSelector(&branch);
        bool supported = !m_failedParsing && branch.size() &&
                         currentToken()->isSymbol(')') &&
                         !containsInvalidSelector(branch);
        m_failedParsing = savedFailure;
        restoreState();
        consumeComponentValue(token);
        if (token->isWhiteSpace()) {
            getToken(true, true);
        }
        m_supportOperandStack.push_back(supported ? True : False);
        return true;
    }

    if (parseSupportsConditionInParenSub()) {
        forgetState();
        return true;
    }

    if (parseSupportsDeclarationCondition()) {
        forgetState();
        return true;
    }

    if (parseGeneralEnclosed()) {
        forgetState();
        return true;
    }

    restoreState();
    return false;
}

bool CSSParser::parseSupportsConditionInParenSub()
{
    preserveState();

    if (currentToken()->isSymbol('(') && m_nestingDepth < kMaxNestingDepth) {
        getToken(true, true);
    } else {
        restoreState();
        return false;
    }

    m_nestingDepth++;
    bool isCondition = parseSupportsCondition();
    m_nestingDepth--;
    if (!isCondition) {
        restoreState();
        return false;
    }

    if (currentToken()->isSymbol(')')) {
        getToken(true, true);
    } else {
        restoreState();
        return false;
    }

    forgetState();
    return true;
}

bool CSSParser::parseSupportsDeclarationCondition()
{
    preserveState();

    if (currentToken()->isSymbol('(')) {
        getToken(true, true);
    } else {
        restoreState();
        return false;
    }

    if (!currentToken()->isIdent()) {
        restoreState();
        return false;
    }

    // Terms (that are part of the support grammar) cannot be CSS keys
    RefPtr<CSSToken> key = currentToken();
    if (key->isSymbol('(') ||
        key->value()->toString()->equalsIgnoreCase("not")) {
        restoreState();
        return false;
    }

    {
        preserveState();
        RefPtr<CSSToken> sep = getToken(true, true);
        if (!sep->isSymbol(':')) {
            restoreState(); // for looking at ':' token
            restoreState(); // for terminating this function
            return false;
        }
        restoreState();
    }

    CSSStyleDeclaration* decl = new CSSStyleDeclaration(document());
    parseDeclaration(key, decl);

    if (decl->cssText()->equals(String::emptyString)) {
        m_supportOperandStack.push_back(False);
    } else {
        m_supportOperandStack.push_back(True);
    }

    if (currentToken()->isSymbol(')')) {
        getToken(true, true);
    } else {
        restoreState();
        return false;
    }

    forgetState();
    return true;
}

bool CSSParser::parseGeneralEnclosed()
{
    preserveState();
    restoreState();
    return false;
}

// css-counter-styles-3 <counter-style-name>: a <custom-ident> other than
// "none"; predefined names are ASCII-lowercased on parse.
static Optional<String*> parseCounterStyleName(RefPtr<CSSToken>& token)
{
    if (!token->isIdent() || token->isIdent("none") ||
        token->isIdent("initial") || token->isIdent("inherit") ||
        token->isIdent("unset") || token->isIdent("revert") ||
        token->isIdent("revert-layer") || token->isIdent("default")) {
        return NullOption;
    }
    return CounterStyle::canonicalName(token->value()->toString());
}

// <symbol> = <string> | <image> | <custom-ident>; images are not supported.
static Optional<String*> parseCounterSymbol(RefPtr<CSSToken>& token)
{
    if (token->isString()) {
        String* value = token->value()->toString();
        return value->substring(1, value->length() - 2);
    }
    if (!token->isIdent() || token->isIdent("initial") ||
        token->isIdent("inherit") || token->isIdent("unset") ||
        token->isIdent("revert") || token->isIdent("revert-layer") ||
        token->isIdent("default")) {
        return NullOption;
    }
    return token->value()->toString();
}

typedef GCVector<RefPtr<CSSToken>> CounterTokens;

// A calc() operand: a number, or a length in px. Counter-style descriptors
// have no element, so font-relative lengths use the initial 16px font size.
struct CounterCalcValue {
    double m_value;
    bool m_isLength;
};

static Optional<CounterCalcValue> parseCounterCalcSum(CounterTokens& v,
                                                      size_t& i);

static Optional<CounterCalcValue> parseCounterCalcTerm(CounterTokens& v,
                                                       size_t& i)
{
    if (i >= v.size()) {
        return NullOption;
    }
    RefPtr<CSSToken> token = v[i++];
    if (token->isNumber()) {
        return CounterCalcValue{ token->numericValue(), false };
    }
    if (token->isDimension()) {
        double px;
        switch (token->unitType()) {
        case UnitType::Pixels:
            px = 1;
            break;
        case UnitType::Ems:
        case UnitType::Rems:
            px = 16;
            break;
        case UnitType::Inches:
            px = 96;
            break;
        case UnitType::Centimeters:
            px = 96 / 2.54;
            break;
        case UnitType::Millimeters:
            px = 96 / 25.4;
            break;
        case UnitType::Points:
            px = 96.0 / 72;
            break;
        case UnitType::Picas:
            px = 16;
            break;
        default:
            return NullOption;
        }
        return CounterCalcValue{ token->numericValue() * px, true };
    }
    bool isSign = token->isFunction("sign(");
    if (!isSign && !token->isFunction("calc(") && !token->isSymbol('(')) {
        return NullOption;
    }
    Optional<CounterCalcValue> inner = parseCounterCalcSum(v, i);
    if (!inner || i >= v.size() || !v[i++]->isSymbol(')')) {
        return NullOption;
    }
    if (isSign) {
        double x = inner.value().m_value;
        return CounterCalcValue{ (double)((x > 0) - (x < 0)), false };
    }
    return inner;
}

static Optional<CounterCalcValue> parseCounterCalcProduct(CounterTokens& v,
                                                          size_t& i)
{
    Optional<CounterCalcValue> left = parseCounterCalcTerm(v, i);
    while (left && i < v.size() &&
           (v[i]->isSymbol('*') || v[i]->isSymbol('/'))) {
        bool multiply = v[i++]->isSymbol('*');
        Optional<CounterCalcValue> right = parseCounterCalcTerm(v, i);
        if (!right || right.value().m_isLength ||
            (left.value().m_isLength && multiply && right.value().m_isLength)) {
            return NullOption;
        }
        if (!multiply && !right.value().m_value) {
            return NullOption;
        }
        left = CounterCalcValue{
            multiply ? left.value().m_value * right.value().m_value
                     : left.value().m_value / right.value().m_value,
            left.value().m_isLength
        };
    }
    return left;
}

static Optional<CounterCalcValue> parseCounterCalcSum(CounterTokens& v,
                                                      size_t& i)
{
    Optional<CounterCalcValue> left = parseCounterCalcProduct(v, i);
    while (left && i < v.size() &&
           (v[i]->isSymbol('+') || v[i]->isSymbol('-'))) {
        bool add = v[i++]->isSymbol('+');
        Optional<CounterCalcValue> right = parseCounterCalcProduct(v, i);
        if (!right || right.value().m_isLength != left.value().m_isLength) {
            return NullOption;
        }
        left.value().m_value +=
            add ? right.value().m_value : -right.value().m_value;
    }
    return left;
}

static bool startsCounterInteger(RefPtr<CSSToken>& token)
{
    return token->isNumber() || token->isFunction("calc(") ||
           token->isFunction("sign(");
}

// <integer [minimum,inf]>, possibly as a calc()/sign() expression, starting
// at v[i]. css-values-4 10.12: a literal below |minimum| is invalid, but a
// math function result outside the range is clamped to it.
static Optional<int32_t> parseCounterInteger(CounterTokens& v, size_t& i,
                                             int32_t minimum = INT32_MIN)
{
    if (i >= v.size()) {
        return NullOption;
    }
    if (v[i]->isNumber()) {
        RefPtr<CSSToken> token = v[i++];
        if (token->hasSourceOfNumberValueDot() ||
            token->numericValue() != std::floor(token->numericValue())) {
            return NullOption;
        }
    } else if (!startsCounterInteger(v[i])) {
        return NullOption;
    } else {
        Optional<CounterCalcValue> value = parseCounterCalcTerm(v, i);
        if (!value || value.value().m_isLength) {
            return NullOption;
        }
        // calc() resolving to <integer> rounds to the nearest integer.
        return (int32_t)std::max(
            std::min(std::round(value.value().m_value), (double)INT32_MAX),
            (double)minimum);
    }
    double value =
        std::max(std::min((double)v[i - 1]->numericValue(), (double)INT32_MAX),
                 (double)INT32_MIN);
    if (value < minimum) {
        return NullOption;
    }
    return (int32_t)value;
}

// Splits |v| at top-level commas.
static GCVector<CounterTokens> splitCounterDescriptorList(CounterTokens& v)
{
    GCVector<CounterTokens> list;
    list.emplace_back();
    unsigned depth = 0;
    for (size_t i = 0; i < v.size(); i++) {
        if (v[i]->isFunction() || v[i]->isSymbol('(')) {
            depth++;
        } else if (depth && v[i]->isSymbol(')')) {
            depth--;
        }
        if (!depth && v[i]->isSymbol(',')) {
            list.emplace_back();
        } else {
            list.back().push_back(v[i]);
        }
    }
    return list;
}

// "<integer> && <symbol>" in either order, filling the whole of |v|.
static bool parseCounterIntegerAndSymbol(CounterTokens& v, int32_t& integer,
                                         String*& symbol, int32_t minimum)
{
    size_t i = 0;
    bool integerFirst = v.size() && startsCounterInteger(v[0]);
    Optional<int32_t> parsedInteger;
    Optional<String*> parsedSymbol;
    if (integerFirst) {
        parsedInteger = parseCounterInteger(v, i, minimum);
    }
    if (i < v.size()) {
        parsedSymbol = parseCounterSymbol(v[i++]);
    }
    if (!integerFirst) {
        parsedInteger = parseCounterInteger(v, i, minimum);
    }
    if (!parsedInteger || !parsedSymbol || i != v.size()) {
        return false;
    }
    integer = parsedInteger.value();
    symbol = parsedSymbol.value();
    return true;
}

// Applies one descriptor; an invalid value leaves the rule unchanged.
static void parseCounterStyleDescriptor(StyleRuleCounterStyle* rule,
                                        String* name, CounterTokens& v)
{
    CounterStyle* style = rule->descriptors();
    if (!v.size()) {
        return;
    }
    if (name->equalsIgnoreCase("system")) {
        RefPtr<CSSToken>& first = v[0];
        if (v.size() == 1 && first->isIdent("cyclic")) {
            style->setSystem(CounterStyle::CyclicSystem);
        } else if (v.size() == 1 && first->isIdent("numeric")) {
            style->setSystem(CounterStyle::NumericSystem);
        } else if (v.size() == 1 && first->isIdent("alphabetic")) {
            style->setSystem(CounterStyle::AlphabeticSystem);
        } else if (v.size() == 1 && first->isIdent("symbolic")) {
            style->setSystem(CounterStyle::SymbolicSystem);
        } else if (v.size() == 1 && first->isIdent("additive")) {
            style->setSystem(CounterStyle::AdditiveSystem);
        } else if (first->isIdent("fixed")) {
            size_t i = 1;
            Optional<int32_t> start = 1;
            if (v.size() > 1) {
                start = parseCounterInteger(v, i);
            }
            if (!start || i != v.size()) {
                return;
            }
            style->setSystem(CounterStyle::FixedSystem);
            style->setFirstSymbolValue(start.value());
        } else if (first->isIdent("extends") && v.size() == 2) {
            Optional<String*> extended = parseCounterStyleName(v[1]);
            if (extended) {
                rule->setExtendsName(extended);
            }
            return;
        } else {
            return;
        }
        rule->setExtendsName(NullOption);
    } else if (name->equalsIgnoreCase("symbols")) {
        GCVector<String*> symbols;
        for (size_t i = 0; i < v.size(); i++) {
            Optional<String*> symbol = parseCounterSymbol(v[i]);
            if (!symbol) {
                return;
            }
            symbols.push_back(symbol.value());
        }
        style->setSymbols(symbols);
        rule->setSpecified(StyleRuleCounterStyle::SymbolsDescriptor);
    } else if (name->equalsIgnoreCase("additive-symbols")) {
        GCVector<CounterStyle::AdditiveTuple> tuples;
        GCVector<CounterTokens> list = splitCounterDescriptorList(v);
        for (size_t i = 0; i < list.size(); i++) {
            int32_t weight;
            String* symbol;
            // Weights must be non-negative and strictly descending.
            if (!parseCounterIntegerAndSymbol(list[i], weight, symbol, 0) ||
                (tuples.size() && (uint32_t)weight >= tuples.back().m_weight)) {
                return;
            }
            tuples.emplace_back(weight, symbol);
        }
        style->setAdditiveSymbols(tuples);
        rule->setSpecified(StyleRuleCounterStyle::SymbolsDescriptor);
    } else if (name->equalsIgnoreCase("negative")) {
        if (v.size() > 2) {
            return;
        }
        Optional<String*> prefix = parseCounterSymbol(v[0]);
        Optional<String*> suffix = String::emptyString;
        if (v.size() == 2) {
            suffix = parseCounterSymbol(v[1]);
        }
        if (!prefix || !suffix) {
            return;
        }
        style->setNegativePrefix(prefix.value());
        style->setNegativeSuffix(suffix.value());
        rule->setSpecified(StyleRuleCounterStyle::NegativeDescriptor);
    } else if (name->equalsIgnoreCase("prefix") ||
               name->equalsIgnoreCase("suffix")) {
        Optional<String*> symbol = parseCounterSymbol(v[0]);
        if (v.size() != 1 || !symbol) {
            return;
        }
        if (name->equalsIgnoreCase("prefix")) {
            style->setPrefix(symbol.value());
            rule->setSpecified(StyleRuleCounterStyle::PrefixDescriptor);
        } else {
            style->setSuffix(symbol.value());
            rule->setSpecified(StyleRuleCounterStyle::SuffixDescriptor);
        }
    } else if (name->equalsIgnoreCase("range")) {
        std::vector<std::pair<int32_t, int32_t>> ranges;
        if (v.size() != 1 || !v[0]->isIdent("auto")) {
            GCVector<CounterTokens> list = splitCounterDescriptorList(v);
            for (size_t i = 0; i < list.size(); i++) {
                Optional<int32_t> bounds[2];
                size_t k = 0;
                for (size_t j = 0; j < 2; j++) {
                    if (k < list[i].size() && list[i][k]->isIdent("infinite")) {
                        k++;
                        bounds[j] =
                            j ? int32_t(
                                    CounterStyle::kPositiveInfiniteRangeValue)
                              : int32_t(
                                    CounterStyle::kNegativeInfiniteRangeValue);
                    } else {
                        bounds[j] = parseCounterInteger(list[i], k);
                    }
                }
                if (!bounds[0] || !bounds[1] || k != list[i].size() ||
                    bounds[0].value() > bounds[1].value()) {
                    return;
                }
                ranges.emplace_back(bounds[0].value(), bounds[1].value());
            }
        }
        style->clearRanges();
        for (auto& range : ranges) {
            style->addRange(range.first, range.second);
        }
        rule->setSpecified(StyleRuleCounterStyle::RangeDescriptor);
    } else if (name->equalsIgnoreCase("pad")) {
        int32_t width;
        String* symbol;
        if (!parseCounterIntegerAndSymbol(v, width, symbol, 0)) {
            return;
        }
        style->setPadWidth(width);
        style->setPadSymbol(symbol);
        rule->setSpecified(StyleRuleCounterStyle::PadDescriptor);
    } else if (name->equalsIgnoreCase("fallback")) {
        Optional<String*> fallback = parseCounterStyleName(v[0]);
        if (v.size() == 1 && fallback) {
            rule->setFallbackName(fallback.value());
        }
    }
}

Optional<CounterStyle*> CSSParser::parseSymbolsFunction(String* text)
{
    // https://drafts.csswg.org/css-counter-styles-3/#symbols-function
    if (!makeToken(text)->isFunction("symbols(")) {
        return NullOption;
    }
    RefPtr<CSSToken> token = getToken(true, true);
    CounterStyle::System system = CounterStyle::SymbolicSystem;
    if (token->isIdent("cyclic")) {
        system = CounterStyle::CyclicSystem;
    } else if (token->isIdent("numeric")) {
        system = CounterStyle::NumericSystem;
    } else if (token->isIdent("alphabetic")) {
        system = CounterStyle::AlphabeticSystem;
    } else if (token->isIdent("fixed")) {
        system = CounterStyle::FixedSystem;
    } else if (!token->isIdent("symbolic")) {
        ungetToken();
    }
    token = getToken(true, true);
    GCVector<String*> symbols;
    // Only <string> symbols; <image> is not supported.
    while (token->isString()) {
        symbols.push_back(parseCounterSymbol(token).value());
        token = getToken(true, true);
    }
    size_t minimum = system == CounterStyle::NumericSystem ||
                             system == CounterStyle::AlphabeticSystem
                         ? 2
                         : 1;
    if (!token->isSymbol(')') || getToken(true, true)->isNotNull() ||
        symbols.size() < minimum) {
        return NullOption;
    }
    CounterStyle* style = new CounterStyle(text, system);
    style->setSymbols(symbols);
    style->setSuffix(String::spaceString);
    return style;
}

StyleRuleCounterStyle* CSSParser::parseCounterStyleRule(String* text)
{
    makeToken(text);
    return parseCounterStyleRule();
}

StyleRuleCounterStyle* CSSParser::parseCounterStyleRule()
{
    // https://drafts.csswg.org/css-counter-styles-3/#the-counter-style-rule
    preserveState();
    RefPtr<CSSToken> token = getToken(true, true);
    Optional<String*> name = parseCounterStyleName(token);
    // The non-overridable styles cannot be redefined.
    if (!name || name->equals("decimal") || name->equals("disc") ||
        name->equals("circle") || name->equals("square") ||
        name->equals("disclosure-open") || name->equals("disclosure-closed") ||
        !getToken(true, true)->isSymbol('{')) {
        restoreState();
        return nullptr;
    }

    StyleRuleCounterStyle* rule = new StyleRuleCounterStyle(name.value());
    CounterTokens value;
    token = getToken(true, true);
    while (token->isNotNull() && !token->isSymbol('}')) {
        Optional<String*> descriptor;
        if (token->isIdent()) {
            descriptor = token->value()->toString();
            token = getToken(true, true);
        }
        bool hasColon = token->isSymbol(':');
        if (hasColon) {
            token = getToken(true, true);
        }
        value.clear();
        unsigned depth = 0;
        while (token->isNotNull()) {
            if (!depth && (token->isSymbol(';') || token->isSymbol('}'))) {
                break;
            }
            if (token->isFunction() || token->isSymbol('(') ||
                token->isSymbol('[') || token->isSymbol('{')) {
                depth++;
            } else if (depth && (token->isSymbol(')') || token->isSymbol(']') ||
                                 token->isSymbol('}'))) {
                depth--;
            }
            value.push_back(token);
            token = getToken(true, true);
        }
        if (descriptor && hasColon) {
            parseCounterStyleDescriptor(rule, descriptor.value(), value);
        }
        if (token->isSymbol(';')) {
            token = getToken(true, true);
        }
    }

    if (!rule->definesCounterStyle()) {
        // Still a valid rule, but it has no effect; let the caller skip it.
        restoreState();
        return nullptr;
    }
    forgetState();
    return rule;
}

// https://drafts.css-houdini.org/css-properties-values-api/#at-property-rule
// An invalid rule is left unconsumed so the caller skips it whole.
StyleRuleProperty* CSSParser::parsePropertyRule()
{
    preserveState();
    RefPtr<CSSToken> token = getToken(true, false);
    if (!token->isIdent() || token->value()->length() < 3 ||
        token->value()->charAt(0) != '-' || token->value()->charAt(1) != '-') {
        restoreState();
        return nullptr;
    }
    AtomicString name = token->value()->toAtomicString(starfish());

    token = getToken(true, false);
    if (!token->isSymbol('{')) {
        restoreState();
        return nullptr;
    }

    Optional<String*> syntax;
    Optional<bool> inherits;
    Optional<String*> initialValue;
    token = getToken(true, false);
    while (token->isNotNull() && !token->isSymbol('}')) {
        if (token->isSymbol(';')) {
            token = getToken(true, false);
            continue;
        }
        if (!token->isIdent()) {
            restoreState();
            return nullptr;
        }
        RefPtr<CSSToken> descriptor = token;
        token = getToken(true, true);
        if (!token->isSymbol(':')) {
            restoreState();
            return nullptr;
        }
        token = getToken(true, true);
        if (descriptor->isIdent("syntax")) {
            // The descriptor is a <string>; its content is the syntax. The
            // token still carries its quotes.
            String* value = token->value()->toString();
            size_t length = value->length();
            if (!token->isString() || length < 2) {
                restoreState();
                return nullptr;
            }
            syntax = value->substring(1, length - 2)->trim();
            token = getToken(true, true);
        } else if (descriptor->isIdent("inherits")) {
            if (!token->isIdent("true") && !token->isIdent("false")) {
                restoreState();
                return nullptr;
            }
            inherits = token->isIdent("true");
            token = getToken(true, true);
        } else {
            CSSTokenString value = parseDefaultPropertyValue(token, true);
            token = currentToken();
            if (descriptor->isIdent("initial-value")) {
                initialValue = value.toString()->trim();
            }
        }
        if (token->isSymbol('}')) {
            break;
        }
        if (!token->isSymbol(';')) {
            restoreState();
            return nullptr;
        }
        token = getToken(true, false);
    }

    // syntax and inherits are required; so is initial-value unless the
    // syntax is the universal one.
    if (!token->isSymbol('}') || !syntax || !inherits ||
        syntax.value()->isEmpty() ||
        (!initialValue && !syntax.value()->equals("*"))) {
        restoreState();
        return nullptr;
    }
    forgetState();
    return new StyleRuleProperty(name, syntax.value(), inherits.value(),
                                 initialValue);
}

// https://drafts.csswg.org/css-cascade-5/#at-ruledef-layer
StyleRuleBase* CSSParser::parseLayerRule()
{
    preserveState();
    RefPtr<CSSToken> token = getToken(true, true);

    GCVector<CascadeLayerName> names;
    bool hasNextName = !token->isSymbol('{');
    while (hasNextName) {
        CascadeLayerName name;
        if (!parseLayerName(token, name)) {
            restoreState();
            return nullptr;
        }
        names.push_back(name);
        if (token->isWhiteSpace()) {
            token = getToken(true, true);
        }
        hasNextName = token->isSymbol(',');
        if (hasNextName) {
            token = getToken(true, true);
        }
    }

    if (token->isSymbol('{') && names.size() <= 1) {
        GCVector<StyleRuleBase*> rules;
        parseRules(token, rules, RuleListType::RegularRuleList);
        forgetState();
        return new StyleRuleLayerBlock(
            names.empty() ? CascadeLayerName() : names[0], rules);
    }
    if (names.size() && (token->isSymbol(';') || token->isNull())) {
        forgetState();
        return new StyleRuleLayerStatement(names);
    }
    restoreState();
    return nullptr;
}

// https://drafts.csswg.org/css-conditional-5/#container-rule
StyleRuleContainer* CSSParser::parseContainerRule()
{
    preserveState();
    size_t start = m_scanner->getCurrentPos();
    RefPtr<CSSToken> token = getToken(true, true);
    while (token->isNotNull() && !token->isSymbol('{') &&
           !token->isSymbol(';') && !token->isSymbol('}') &&
           !token->isSymbol(')') && !token->isSymbol(']')) {
        consumeComponentValue(token);
    }

    GCVector<ContainerCondition> conditions;
    if (!token->isSymbol('{') ||
        !ContainerConditionParser(
             starfish(),
             m_scanner->sourceRange(start, m_scanner->getCurrentPos() - 1))
             .parse(conditions)) {
        restoreState();
        return nullptr;
    }
    GCVector<StyleRuleBase*> rules;
    parseRules(token, rules, RuleListType::RegularRuleList);
    forgetState();
    return new StyleRuleContainer(conditions, rules);
}

// <layer-name> = <ident> [ '.' <ident> ]*
bool CSSParser::parseLayerName(RefPtr<CSSToken>& token, CascadeLayerName& name)
{
    while (true) {
        // https://drafts.csswg.org/css-cascade-5/#typedef-layer-name
        // The CSS-wide keywords are reserved.
        if (!token->isIdent() || token->isIdent("initial") ||
            token->isIdent("inherit") || token->isIdent("unset") ||
            token->isIdent("revert") || token->isIdent("revert-layer")) {
            return false;
        }
        name.push_back(token->value()->toAtomicString(starfish()));
        token = getToken(false, true);
        if (!token->isSymbol('.')) {
            return true;
        }
        token = getToken(false, true);
    }
}

StyleRuleNamespace* CSSParser::parseNamespaceRule()
{
    preserveState();
    RefPtr<CSSToken> token = getToken(true, true);

    while (token->isNotNull() && !token->isSymbol('{') &&
           !token->isSymbol(';')) {
        consumeComponentValue(token);
    }

    if (!token->isSymbol(';')) {
        ungetToken();
        forgetState();
        return nullptr;
    }
    restoreState();

    preserveState();
    token = getToken(true, true);

    String* prefix = String::emptyString;
    if (token->isIdent()) {
        prefix = token->value()->toString();
    } else {
        ungetToken();
    }

    Optional<String*> namespaceURI = parseURLString();
    if (!namespaceURI.hasValue()) {
        ungetToken();
        forgetState();
        return nullptr;
    }

    token = currentToken();
    while (token->isNotNull() && !token->isSymbol(';')) {
        token = getToken(true, true);
    }

    forgetState();

    // Registered immediately (not deferred to CSSStyleSheet::addRule()) so
    // the map is already populated while parsing the selectors that follow
    // this rule in the same parseRules() pass. No-op if this parse has no
    // owning sheet (querySelector/matches/CSS.supports -- see
    // CSSParser::setStyleSheet()).
    if (m_styleSheet) {
        m_styleSheet->registerNamespace(
            AtomicString::createAtomicString(starfish(), prefix),
            AtomicString::createAtomicString(starfish(),
                                             namespaceURI.getValue()));
    }

    return new StyleRuleNamespace(namespaceURI.getValue(), prefix);
}

bool CSSParser::parseKeyframeSelectorList(RefPtr<CSSToken>& token,
                                          GCAtomicVector<double>& selectorList)
{
    while (token->isNotNull() && !token->isSymbol('{')) {
        if (token->isPercentage() && token->numericValue() >= 0 &&
            token->numericValue() <= 100) {
            selectorList.push_back(token->numericValue() / 100);
        } else if (token->isIdent()) {
            if (token->value()->toString()->equalsIgnoreCase("from")) {
                selectorList.push_back(0);
            } else if (token->value()->toString()->equalsIgnoreCase("to")) {
                selectorList.push_back(1);
            }
        } else {
            return false; // parse error
        }
        token = getToken(true, true);

        if (token->isSymbol(',')) {
            token = getToken(true, true);
        }
    }

    return true;
}

CSSParser::ParseResult CSSParser::parseKeyframeStyleRule(
    RefPtr<CSSToken>& token, GCVector<StyleRuleBase*>& rootRule,
    AllowedRulesType allowedRules)
{
    preserveState();
    GCAtomicVector<double> selectorList;
    if (!parseKeyframeSelectorList(token, selectorList)) {
        return CSSParser::ParseResult::Failed;
    }

    bool valid = false;
    bool invalidDeclaration = false;

    CSSStyleDeclaration* declarations = new CSSStyleDeclaration(document());
    CSSParser::ParseResult ret = parseStyleDeclarations(
        declarations, valid, invalidDeclaration, true, true, false);

    if (valid) {
        rootRule.push_back(new StyleRuleKeyframe(selectorList, declarations));
        forgetState();
        return invalidDeclaration ? ParseResult::ErrorFounded
                                  : ParseResult::Consumed;
    }

    return CSSParser::ParseResult::Failed;
}

StyleRuleKeyframes* CSSParser::parseKeyframesRule()
{
    // TODO: Parse @keyframes CSS at-rule.
    // https://drafts.csswg.org/css-animations/#keyframes
    preserveState();
    RefPtr<CSSToken> token = getToken(true, true);

    String* keyframesName = String::emptyString;
    if (token->isIdent()) {
        keyframesName = token->value()->toString();
    } else {
        ungetToken();
        forgetState();
        return nullptr;
    }
    token = getToken(true, true);

    GCVector<StyleRuleBase*> rules;
    if (token->isSymbol('{')) {
        parseRules(token, rules, RuleListType::KeyframesRuleList);
        forgetState();

        // Convert to use the type strictly.
        GCVector<StyleRuleKeyframe*> keyframeRules;
        keyframeRules.reserve(rules.size());
        for (auto* rule : rules) {
            STARFISH_ASSERT(rule->isKeyframeRule());
            keyframeRules.push_back(reinterpret_cast<StyleRuleKeyframe*>(rule));
        }
        return new StyleRuleKeyframes(keyframesName, keyframeRules);
    }

    forgetState();
    return nullptr;
}

Optional<String*> CSSParser::parseURLString()
{
    RefPtr<CSSToken> token = getToken(true, true);

    CSSTokenString urlSource;
    if (token->isString()) {
        // A bare string has already had its escapes decoded by CSSScanner.
        // It is a URL value, not source text to parse a second time.
        String* value = token->value()->toString();
        size_t length = value->length();
        if (length < 2 || value->charAt(0) != value->charAt(length - 1)) {
            return NullOption;
        }
        return value->substring(1, length - 2);
    } else if (token->isFunction() && token->value()->equals("url(")) {
        urlSource = *token->value();
        token = getToken(true, false, true);
        while (token->isNotNull() && !token->isSymbol(')')) {
            urlSource.appendOther(*(token->value()));
            token = getToken(true, false, true);
        }
        urlSource.appendOther(*(token->value()));
    } else {
        return nullptr;
    }

    Optional<String*> ret;
    urlSource.peekUTF8Buffer(
        [](const char* str, size_t len, void* data) -> size_t {
            auto* ret = static_cast<Optional<String*>*>(data);
            CSSStyleValuePair value;
            if (CSSPropertyParser::parseUrl(str, len, &value)) {
                *ret = value.urlStringValue();
            }
            return 0;
        },
        &ret);
    return ret;
}

void CSSParser::parseStyleSheet(String* sourceString, CSSStyleSheet* target)
{
    // Set before parseRules() below so @namespace rules register into the
    // right sheet as they're parsed, not just after the fact via addRule().
    m_styleSheet = target;

    // @charset can only appear at first char of the stylesheet
    RefPtr<CSSToken> token = makeToken(sourceString);
    if (!token->isNotNull()) {
        return;
    }

    GCVector<StyleRuleBase*> rules;
    if (token->isAtRule("@charset")) {
        ungetToken();
        parseCharsetRule(rules);
        token = getToken(false, false);
    }
    parseRules(token, rules, RuleListType::TopLevelRuleList);

    for (size_t i = 0; i < rules.size(); ++i) {
        target->addRule(rules[i]);
    }
}

bool CSSParser::parseSupportCondition(String* str)
{
    // https://drafts.csswg.org/css-conditional-3/#the-css-interface
    RefPtr<CSSToken> token = makeToken(str);
    preserveState();

    if (!token->isNotNull()) {
        return false;
    }
    ungetToken();

    String* conditionText = String::emptyString;
    {
        preserveState();
        StringBuilder b;
        RefPtr<CSSToken> token;
        while ((token = getToken(false, true))->isNotNull()) {
            if (token->isSymbol('{') || token->isSymbol('}')) {
                break;
            }
            b.appendString(token->value()->toString());
        }
        conditionText = b.finalize()->trim();
        restoreState();
    }

    m_supportOperandStack.clear();
    m_supportOperatorStack.clear();

    if (!parseSupportsCondition() || currentToken()->isNotNull()) {
        restoreState();
        return false;
    }

    doLogicOperation();
    bool isSupported = m_supportOperandStack.back();

    forgetState();
    return isSupported;
}

void CSSParser::parseRules(RefPtr<CSSToken> token,
                           GCVector<StyleRuleBase*>& rootRule,
                           RuleListType ruleListType, bool isInsertedByUser)
{
    AllowedRulesType allowedRules = AllowedRulesType::RegularRules;
    switch (ruleListType) {
    case TopLevelRuleList:
        allowedRules = AllowCharsetRules;
        break;
    case RegularRuleList:
        allowedRules = RegularRules;
        break;
    case KeyframesRuleList:
        allowedRules = KeyframeRules;
        break;
    default:
        STARFISH_ASSERT_NOT_REACHED();
    }

    m_blockNestingDepth++;
    // Past the limit, nested block rules are skipped like unknown at-rules
    // instead of recursing, so hostile nesting cannot overflow the stack.
    const bool allowNestedBlocks = m_blockNestingDepth < kMaxBlockNestingDepth;
    unsigned nestingLevel = 0;
    while (true) {
        if (!token->isNotNull()) {
            break;
        }

        if (token->isSymbol('{')) {
            nestingLevel++;
            token = getToken(false, true);
            continue;
        } else if (token->isSymbol('}')) {
            if (--nestingLevel == 0) {
                break;
            }
        }

        if (token->isWhiteSpace()) {
        } else if (token->isComment()) {
        } else if (token->isAtRule()) {
            StyleRuleBase* rule = nullptr;

            if (ruleListType == KeyframesRuleList) {
                // css-animations-1: a @keyframes block holds only keyframe
                // rules, so every at-rule in it is dropped as invalid.
            } else if (allowedRules <= AllowImportRules &&
                       token->isAtRule("@import")) {
                rule = parseImportRule();
            } else if (!allowNestedBlocks && (token->isAtRule("@media") ||
                                              token->isAtRule("@supports") ||
                                              token->isAtRule("@layer") ||
                                              token->isAtRule("@container"))) {
                // Dropped as invalid; addUnknownAtRule() below skips it.
            } else if (token->isAtRule("@media")) {
                rule = parseMediaRule(isInsertedByUser);
                if (isInsertedByUser && lookAhead(true, false)->isSymbol(';')) {
                    rule = nullptr;
                }
            } else if (token->isAtRule("@font-face")) {
                rule = parseFontFaceRule();
            } else if (token->isAtRule("@supports")) {
                rule = parseSupportsRule();
            } else if (token->isAtRule("@counter-style")) {
                rule = parseCounterStyleRule();
            } else if (allowedRules <= AllowNamespaceRules &&
                       token->isAtRule("@namespace")) {
                // https://drafts.csswg.org/css-namespaces/#syntax -- must
                // come after any @charset/@import but before any other rule.
                // Mirrors the @import guard above; an @namespace found too
                // late (e.g. nested inside @media, or after a style rule)
                // falls through to addUnknownAtRule() below and is dropped,
                // matching CSS's forgiving-parsing model.
                rule = parseNamespaceRule();
            } else if (token->isAtRule("@keyframes")) {
                rule = parseKeyframesRule();
            } else if (token->isAtRule("@property")) {
                rule = parsePropertyRule();
            } else if (token->isAtRule("@layer")) {
                rule = parseLayerRule();
            } else if (token->isAtRule("@container")) {
                rule = parseContainerRule();
            }

            if (rule) {
                allowedRules = computeNewAllowedRules(allowedRules, rule);
                rootRule.push_back(rule);
            } else {
                addUnknownAtRule();
            }
        } else {
            // plain style rules or keyframes rule.
            GCVector<StyleRuleBase*> rules;

            CSSParser::ParseResult res = ParseResult::Failed;
            if (allowedRules <= RegularRules) {
                res =
                    parseStyleRule(token, rules, allowedRules, nullptr, false);
            } else if (allowedRules == KeyframeRules) {
                res = parseKeyframeStyleRule(token, rules, allowedRules);
            }

            if (res != ParseResult::Failed) {
                allowedRules = computeNewAllowedRules(allowedRules, rules[0]);
                rootRule.insert(rootRule.end(), rules.begin(), rules.end());
                if (res == ParseResult::ErrorFounded) {
                    // If quoted <string> 'url()' contains an error, we do not
                    // need to process the contents of the remaining stylesheet.
                    break;
                }
            }
        }

        token = getToken(false, false);
    }
    m_blockNestingDepth--;
}

void CSSParser::parseStyleDeclaration(String* str,
                                      CSSStyleDeclaration* declarations)
{
    parseDeclarationList(str, declarations, false);
}

// CSSOM re-parses an @font-face block in its own rule's context: the src
// descriptor is taken and, as for sheet text, only descriptors stay.
void CSSParser::parseFontFaceDeclaration(String* str,
                                         CSSStyleDeclaration* declarations)
{
    parseDeclarationList(str, declarations, true);
    removeNonFontFaceDescriptors(declarations);
}

void CSSParser::parseDeclarationList(String* str,
                                     CSSStyleDeclaration* declarations,
                                     bool allowSrcProperty)
{
    m_lookAhead = nullptr;
    m_token = nullptr;
    m_preserveWS = false;
    m_preserveComments = false;
    m_scanner = new CSSScanner(this, str);
    RefPtr<CSSToken> token = getToken(true, false);
    bool valid = false;
    while (true) {
        if (!token->isNotNull()) {
            valid = true;
            break;
        }
        parseDeclaration(token, declarations, allowSrcProperty);
        token = getToken(true, false);
    }
}

bool CSSParser::isBlockStart(RefPtr<CSSToken> token) const
{
    if ((token->isSymbol('{') || token->isSymbol('(') || token->isSymbol('[') ||
         token->isFunction())) {
        return true;
    }
    return false;
}

bool CSSParser::isBlockEnd(RefPtr<CSSToken> token) const
{
    if ((token->isSymbol('}') || token->isSymbol(')') ||
         token->isSymbol(']'))) {
        return true;
    }
    return false;
}

const CSSParser::State CSSParser::ReadRestrictor = &CSSParser::readRestrictor;
const CSSParser::State CSSParser::ReadMediaNot = &CSSParser::readMediaNot;
const CSSParser::State CSSParser::ReadMediaType = &CSSParser::readMediaType;
const CSSParser::State CSSParser::ReadAnd = &CSSParser::readAnd;
const CSSParser::State CSSParser::ReadFeatureStart =
    &CSSParser::readFeatureStart;
const CSSParser::State CSSParser::ReadFeature = &CSSParser::readFeature;
const CSSParser::State CSSParser::ReadFeatureColon =
    &CSSParser::readFeatureColon;
const CSSParser::State CSSParser::ReadFeatureValue =
    &CSSParser::readFeatureValue;
const CSSParser::State CSSParser::ReadFeatureEnd = &CSSParser::readFeatureEnd;
const CSSParser::State CSSParser::SkipUntilComma = &CSSParser::skipUntilComma;
const CSSParser::State CSSParser::SkipUntilBlockEnd =
    &CSSParser::skipUntilBlockEnd;
const CSSParser::State CSSParser::Done = &CSSParser::done;

void CSSParser::initParseMediaQuery(MediaQueryParserType parserType)
{
    m_parserType = parserType;
    m_blockLevel = 0;
    m_querySet = MediaQuerySet::create(m_executionContext);
    if (parserType == MediaQuerySetParser)
        m_state = &CSSParser::readRestrictor;
    else // MediaConditionParser
        m_state = &CSSParser::readMediaNot;
}

void CSSParser::handleBlocks(RefPtr<CSSToken> token)
{
    if (isBlockStart(token)) {
        if (!token->isSymbol('(') || m_blockLevel) {
            m_state = SkipUntilBlockEnd;
        }
    }
}

void CSSParser::handleToken(RefPtr<CSSToken> token)
{
    if (isBlockStart(token)) {
        ++m_blockLevel;
    } else if (isBlockEnd(token) && m_blockLevel) {
        // An unmatched ")", "]" or "}" is just a token of an invalid query.
        --m_blockLevel;
    }
}

void CSSParser::processToken(RefPtr<CSSToken> token)
{
    handleBlocks(token);
    handleToken(token);
    // Call the function that handles current state
    if (!token->isWhiteSpace()) {
        ((this)->*(m_state))(token);
    }
}

MediaQuerySet* CSSParser::parseMediaQuery()
{
    initParseMediaQuery(MediaQuerySetParser);

    RefPtr<CSSToken> token = currentToken();
    // An at-rule prelude ends at a top-level "{" or ";", which is left for the
    // caller. https://drafts.csswg.org/css-syntax-3/#consume-at-rule
    while (token->isNotNull() &&
           !((token->isSymbol('{') || token->isSymbol(';')) && !m_blockLevel) &&
           m_state != Done) {
        processToken(token);
        token = getToken(false, true);
    }
    processToken(CSSToken::createNullToken(this));

    if (m_state != ReadAnd && m_state != ReadRestrictor && m_state != Done &&
        m_state != ReadMediaNot) {
        m_querySet->addMediaQuery(MediaQuery::createNotAll());
    } else if (m_mediaQueryData.currentMediaQueryChanged()) {
        m_querySet->addMediaQuery(m_mediaQueryData.mediaQuery());
    }

    return m_querySet;
}

void CSSParser::setStateAndRestrict(State state,
                                    MediaQuery::RestrictorType restrictor)
{
    m_mediaQueryData.setRestrictor(restrictor);
    m_state = state;
}

// State machine member functions start here
void CSSParser::readRestrictor(RefPtr<CSSToken> token)
{
    readMediaType(token);
}

void CSSParser::readMediaNot(RefPtr<CSSToken> token)
{
    if (token->isIdent() && token->value()->equalsIgnoreCase("not"))
        setStateAndRestrict(ReadFeatureStart, MediaQuery::Not);
    else
        readFeatureStart(token);
}

static bool isRestrictorOrLogicalOperator(RefPtr<CSSToken> token)
{
    STARFISH_ASSERT(token->isIdent());
    CSSTokenString* val = token->value();
    return val->equalsIgnoreCase("not") || val->equalsIgnoreCase("and") ||
           val->equalsIgnoreCase("or") || val->equalsIgnoreCase("only");
}

void CSSParser::readMediaType(RefPtr<CSSToken> token)
{
    if (token->isSymbol('(')) {
        if (m_mediaQueryData.restrictor() != MediaQuery::None)
            m_state = SkipUntilComma;
        else
            m_state = ReadFeature;
    } else if (token->isIdent()) {
        if (m_state == ReadRestrictor &&
            token->value()->equalsIgnoreCase("not")) {
            setStateAndRestrict(ReadMediaType, MediaQuery::Not);
        } else if (m_state == ReadRestrictor &&
                   token->value()->equalsIgnoreCase("only")) {
            setStateAndRestrict(ReadMediaType, MediaQuery::Only);
        } else if (m_mediaQueryData.restrictor() != MediaQuery::None &&
                   isRestrictorOrLogicalOperator(token)) {
            m_state = SkipUntilComma;
        } else {
            m_mediaQueryData.setMediaType(token->value()->toString());
            m_state = ReadAnd;
        }
    } else if ((token->isSymbol('}') || token->isSymbol(';') ||
                token->isNull()) &&
               (!m_querySet->queryVector().size() ||
                m_state != ReadRestrictor)) {
        m_state = Done;
    } else {
        m_state = SkipUntilComma;
        if (token->isSymbol(','))
            skipUntilComma(token);
    }
}

void CSSParser::readAnd(RefPtr<CSSToken> token)
{
    if (token->isIdent() && token->value()->equalsIgnoreCase("and")) {
        m_state = ReadFeatureStart;
    } else if (token->isSymbol(',') && m_parserType != MediaConditionParser) {
        m_querySet->addMediaQuery(m_mediaQueryData.mediaQuery());
        m_state = ReadRestrictor;
    } else if (token->isSymbol('}') || token->isSymbol(';') ||
               token->isNull()) {
        m_state = Done;
    } else {
        m_state = SkipUntilComma;
    }
}

void CSSParser::readFeatureStart(RefPtr<CSSToken> token)
{
    if (token->isSymbol('(')) {
        m_state = ReadFeature;
    } else {
        m_state = SkipUntilComma;
    }
}

void CSSParser::readFeature(RefPtr<CSSToken> token)
{
    if (token->isIdent()) {
        if (false) {
        }
#define SET_MEDIA_FEATURES(name, mediaFeatureName, ...)                     \
    else if (token->value()->equalsIgnoreCase(mediaFeatureName))            \
    {                                                                       \
        m_mediaQueryData.setMediaFeature(MediaFeature::MediaFeature##name); \
    }
        ENUM_MEDIA_FEATURES(SET_MEDIA_FEATURES)
#undef SET_MEDIA_FEATURES
        m_state = ReadFeatureColon;
    } else {
        m_state = SkipUntilComma;
    }
}

void CSSParser::readFeatureColon(RefPtr<CSSToken> token)
{
    if (token->isSymbol(':')) {
        m_state = ReadFeatureValue;
    } else if (token->isSymbol(')') || token->isSymbol('}') ||
               token->isSymbol(';') || token->isNull()) {
        readFeatureEnd(token);
    } else {
        m_state = SkipUntilBlockEnd;
    }
}

void CSSParser::readFeatureValue(RefPtr<CSSToken> token)
{
    if (token->isDimension() && token->unitType() == UnitType::UnknownType) {
        m_state = SkipUntilComma;
    } else {
        if (m_mediaQueryData.tryAddParserToken(token)) {
            m_state = ReadFeatureEnd;
        } else {
            m_state = SkipUntilBlockEnd;
        }
    }
}

void CSSParser::readFeatureEnd(RefPtr<CSSToken> token)
{
    if (token->isSymbol(')') || token->isSymbol('}') || token->isSymbol(';') ||
        token->isNull()) {
        if (m_mediaQueryData.addExpression()) {
            m_state = ReadAnd;
        } else {
            m_state = SkipUntilComma;
        }
    } else if (token->isSymbol('/')) {
        m_mediaQueryData.tryAddParserToken(token);
        m_state = ReadFeatureValue;
    } else {
        m_state = SkipUntilBlockEnd;
    }
}

void CSSParser::skipUntilComma(RefPtr<CSSToken> token)
{
    if ((token->isSymbol(',')) || token->isSymbol('}') ||
        token->isSymbol(';') || token->isNull()) {
        m_state = ReadRestrictor;
        m_mediaQueryData.clear();
        m_querySet->addMediaQuery(MediaQuery::createNotAll());
    }
}

void CSSParser::skipUntilBlockEnd(RefPtr<CSSToken> token)
{
    if (isBlockEnd(token) || token->isSymbol(';')) {
        m_state = SkipUntilComma;
    }
}

void CSSParser::done(RefPtr<CSSToken> token)
{
}

CSSSelector* CSSParser::getSelector(const CSSSelectorPoolKey& key)
{
    auto iter = m_selectorPool.find(key);
    if (iter != m_selectorPool.end()) {
        STARFISH_ASSERT(iter->second->hasImmutableData());
        return iter->second;
    }

    CSSSelector* selector = new (PointerFreeGC) CSSSelector(
        key.m_type, key.m_selectorText, key.m_pseudotype, key.m_attributeMatch);
    m_selectorPool.insert(std::make_pair(key, selector));
    STARFISH_ASSERT(selector->hasImmutableData());
    return selector;
}

MediaQueryData::MediaQueryData()
    : m_restrictor(MediaQuery::None)
    , m_mediaType(String::createASCIIString("all"))
    , m_mediaFeature(MediaFeature::MediaFeatureNone)
    , m_mediaTypeSet(false)
{
}

void MediaQueryData::clear()
{
    m_restrictor = MediaQuery::None;
    m_mediaType = String::createASCIIString("all");
    m_mediaTypeSet = false;
    m_mediaFeature = MediaFeature::MediaFeatureNone;
    m_valueList.clear();
    m_expressions.clear();
}

bool MediaQueryData::tryAddParserToken(RefPtr<CSSToken> token)
{
    if (token->isNumber() || token->isPercentage() || token->isDimension() ||
        token->isSymbol() || token->isIdent()) {
        m_valueList.push_back(token);
        return true;
    }

    return false;
}

void MediaQueryData::setMediaType(String* mediaType)
{
    m_mediaType = mediaType;
    m_mediaTypeSet = true;
}

MediaQuery* MediaQueryData::mediaQuery()
{
    MediaQuery* mediaQuery =
        MediaQuery::create(m_restrictor, m_mediaType, std::move(m_expressions));
    clear();
    return mediaQuery;
}

bool MediaQueryData::addExpression()
{
    MediaQueryExp* expression =
        MediaQueryExp::createIfValid(m_mediaFeature, m_valueList);
    bool isValid = !!expression;
    m_expressions.push_back(expression);
    m_valueList.clear();
    return isValid;
}

static inline bool featureWithoutValue(MediaFeature mediaFeature)
{
    // Media features that are prefixed by min/max cannot be used without a
    // value.
    return mediaFeature == MediaFeature::MediaFeatureMonochrome ||
           mediaFeature == MediaFeature::MediaFeatureColor ||
           mediaFeature == MediaFeature::MediaFeatureColorIndex ||
           mediaFeature == MediaFeature::MediaFeatureGrid ||
           mediaFeature == MediaFeature::MediaFeatureHeight ||
           mediaFeature == MediaFeature::MediaFeatureWidth ||
           mediaFeature == MediaFeature::MediaFeatureDeviceHeight ||
           mediaFeature == MediaFeature::MediaFeatureDeviceWidth ||
           mediaFeature == MediaFeature::MediaFeatureOrientation ||
           mediaFeature == MediaFeature::MediaFeatureAspectRatio ||
           mediaFeature == MediaFeature::MediaFeatureDeviceAspectRatio ||
           mediaFeature == MediaFeature::MediaFeatureResolution ||
           mediaFeature == MediaFeature::MediaFeatureScan ||
           mediaFeature == MediaFeature::MediaFeatureHover ||
           mediaFeature == MediaFeature::MediaFeatureAnyHover ||
           mediaFeature == MediaFeature::MediaFeaturePointer ||
           mediaFeature == MediaFeature::MediaFeatureAnyPointer ||
           mediaFeature == MediaFeature::MediaFeatureScripting ||
           mediaFeature == MediaFeature::MediaFeatureUpdate ||
           mediaFeature == MediaFeature::MediaFeatureOverflowBlock ||
           mediaFeature == MediaFeature::MediaFeatureOverflowInline ||
           mediaFeature == MediaFeature::MediaFeatureDisplayMode ||
           mediaFeature == MediaFeature::MediaFeaturePrefersColorScheme ||
           mediaFeature == MediaFeature::MediaFeaturePrefersReducedMotion;
}

static inline bool featureWithValidIdent(MediaFeature mediaFeature,
                                         const String* ident)
{
    switch (mediaFeature) {
    case MediaFeature::MediaFeatureOrientation:
        return ident->equalsIgnoreCase("portrait") ||
               ident->equalsIgnoreCase("landscape");
    case MediaFeature::MediaFeatureScan:
        return ident->equalsIgnoreCase("interlace") ||
               ident->equalsIgnoreCase("progressive");
    case MediaFeature::MediaFeatureHover:
    case MediaFeature::MediaFeatureAnyHover:
        return ident->equalsIgnoreCase("none") ||
               ident->equalsIgnoreCase("hover");
    case MediaFeature::MediaFeaturePointer:
    case MediaFeature::MediaFeatureAnyPointer:
        return ident->equalsIgnoreCase("none") ||
               ident->equalsIgnoreCase("coarse") ||
               ident->equalsIgnoreCase("fine");
    case MediaFeature::MediaFeatureScripting:
        return ident->equalsIgnoreCase("none") ||
               ident->equalsIgnoreCase("initial-only") ||
               ident->equalsIgnoreCase("enabled");
    case MediaFeature::MediaFeatureUpdate:
        return ident->equalsIgnoreCase("none") ||
               ident->equalsIgnoreCase("slow") ||
               ident->equalsIgnoreCase("fast");
    case MediaFeature::MediaFeatureOverflowBlock:
        return ident->equalsIgnoreCase("none") ||
               ident->equalsIgnoreCase("scroll") ||
               ident->equalsIgnoreCase("optional-paged") ||
               ident->equalsIgnoreCase("paged");
    case MediaFeature::MediaFeatureOverflowInline:
        return ident->equalsIgnoreCase("none") ||
               ident->equalsIgnoreCase("scroll");
    case MediaFeature::MediaFeatureDisplayMode:
        return ident->equalsIgnoreCase("fullscreen") ||
               ident->equalsIgnoreCase("standalone") ||
               ident->equalsIgnoreCase("minimal-ui") ||
               ident->equalsIgnoreCase("browser");
    case MediaFeature::MediaFeaturePrefersColorScheme:
        return ident->equalsIgnoreCase("light") ||
               ident->equalsIgnoreCase("dark");
    case MediaFeature::MediaFeaturePrefersReducedMotion:
        return ident->equalsIgnoreCase("no-preference") ||
               ident->equalsIgnoreCase("reduce");
    default:
        return false;
    }
}

static inline bool featureWithValidPositiveLength(MediaFeature mediaFeature,
                                                  RefPtr<CSSToken> token)
{
    if (!token->isLength() ||
        (token->isNumber() && token->numericValue() == 0) ||
        token->numericValue() < 0) {
        return false;
    }

    return mediaFeature == MediaFeature::MediaFeatureHeight ||
           mediaFeature == MediaFeature::MediaFeatureMaxHeight ||
           mediaFeature == MediaFeature::MediaFeatureMinHeight ||
           mediaFeature == MediaFeature::MediaFeatureWidth ||
           mediaFeature == MediaFeature::MediaFeatureMaxWidth ||
           mediaFeature == MediaFeature::MediaFeatureMinWidth ||
           mediaFeature == MediaFeature::MediaFeatureDeviceHeight ||
           mediaFeature == MediaFeature::MediaFeatureMaxDeviceHeight ||
           mediaFeature == MediaFeature::MediaFeatureMinDeviceHeight ||
           mediaFeature == MediaFeature::MediaFeatureDeviceWidth ||
           mediaFeature == MediaFeature::MediaFeatureMinDeviceWidth ||
           mediaFeature == MediaFeature::MediaFeatureMaxDeviceWidth;
}

static inline bool featureWithValidDensity(MediaFeature mediaFeature,
                                           RefPtr<CSSToken> token)
{
    if (token->unitType() != UnitType::DotsPerPixel &&
        token->unitType() != UnitType::DotsPerInch &&
        token->unitType() != UnitType::DotsPerCentimeter) {
        return false;
    }

    return mediaFeature == MediaFeature::MediaFeatureResolution ||
           mediaFeature == MediaFeature::MediaFeatureMinResolution ||
           mediaFeature == MediaFeature::MediaFeatureMaxResolution;
}

static inline bool featureWithPositiveInteger(MediaFeature mediaFeature,
                                              RefPtr<CSSToken> token)
{
    if (token->value()->toString()->contains(".") ||
        token->numericValue() < 0) {
        return false;
    }

    return mediaFeature == MediaFeature::MediaFeatureColor ||
           mediaFeature == MediaFeature::MediaFeatureMaxColor ||
           mediaFeature == MediaFeature::MediaFeatureMinColor ||
           mediaFeature == MediaFeature::MediaFeatureColorIndex ||
           mediaFeature == MediaFeature::MediaFeatureMaxColorIndex ||
           mediaFeature == MediaFeature::MediaFeatureMinColorIndex ||
           mediaFeature == MediaFeature::MediaFeatureMonochrome ||
           mediaFeature == MediaFeature::MediaFeatureMaxMonochrome ||
           mediaFeature == MediaFeature::MediaFeatureMinMonochrome;
}

static inline bool featureWithZeroOrOne(MediaFeature mediaFeature,
                                        RefPtr<CSSToken> token)
{
    if (token->value()->toString()->contains(".") ||
        !(token->numericValue() == 1 || token->numericValue() == 0)) {
        return false;
    }

    return mediaFeature == MediaFeature::MediaFeatureGrid;
}

static inline bool featureWithAspectRatio(MediaFeature mediaFeature)
{
    return mediaFeature == MediaFeature::MediaFeatureAspectRatio ||
           mediaFeature == MediaFeature::MediaFeatureDeviceAspectRatio ||
           mediaFeature == MediaFeature::MediaFeatureMinAspectRatio ||
           mediaFeature == MediaFeature::MediaFeatureMaxAspectRatio ||
           mediaFeature == MediaFeature::MediaFeatureMinDeviceAspectRatio ||
           mediaFeature == MediaFeature::MediaFeatureMaxDeviceAspectRatio;
}

MediaQueryExp::MediaQueryExp(MediaQueryExp& other)
    : m_mediaFeature(other.mediaFeature())
    , m_expValue(other.expValue())
{
}

MediaQueryExp::MediaQueryExp(MediaFeature mediaFeature,
                             MediaQueryExpValue expValue)
    : m_mediaFeature(mediaFeature)
    , m_expValue(expValue)
{
}

MediaQueryExp* MediaQueryExp::createIfValid(
    MediaFeature mediaFeature, const GCVector<RefPtr<CSSToken>>& tokenList)
{
    MediaQueryExpValue expValue;

    // Create value for media query expression that must have 1 or more values.
    if (tokenList.size() == 0 && featureWithoutValue(mediaFeature)) {
        // Valid, creates a MediaQueryExp with an 'invalid' MediaQueryExpValue
    } else if (tokenList.size() == 1) {
        RefPtr<CSSToken> token = tokenList.front();

        if (token->isIdent()) {
            String* ident = token->value()->toString();
            if (!featureWithValidIdent(mediaFeature, ident)) {
                return nullptr;
            }
            expValue.id = ident;
            expValue.unit = UnitType::ValueID;
            expValue.isID = true;
        } else if (token->isNumber() || token->isPercentage() ||
                   token->isDimension()) {
            // Check for numeric token types since it is only safe for these
            // types to call numericValue.
            if (featureWithValidDensity(mediaFeature, token) ||
                featureWithValidPositiveLength(mediaFeature, token)) {
                // Media features that must have non-negative <density>, ie.
                // dppx, dpi or dpcm,
                // or Media features that must have non-negative <length> or
                // number value.
                expValue.value = token->numericValue();
                expValue.unit = token->unitType();
                expValue.isValue = true;
            } else if (featureWithPositiveInteger(mediaFeature, token) ||
                       featureWithZeroOrOne(mediaFeature, token)) {
                // Media features that must have non-negative integer value,
                // or media features that must have non-negative number value,
                // or media features that must have (0|1) value.
                expValue.value = token->numericValue();
                expValue.unit = UnitType::Number;
                expValue.isValue = true;
            } else {
                return nullptr;
            }
        } else {
            return nullptr;
        }
    } else if (tokenList.size() == 3 && featureWithAspectRatio(mediaFeature)) {
        // <ratio> is supposed to allow whitespace around the '/'
        // Applicable to device-aspect-ratio and aspect-ratio.
        RefPtr<CSSToken> numerator = tokenList[0];
        RefPtr<CSSToken> delimiter = tokenList[1];
        RefPtr<CSSToken> denominator = tokenList[2];
        if (!delimiter->isSymbol('/')) {
            return nullptr;
        }
        if (!numerator->isNumber() || numerator->numericValue() <= 0 ||
            numerator->hasSourceOfNumberValueDot()) {
            return nullptr;
        }
        if (!denominator->isNumber() || denominator->numericValue() <= 0 ||
            denominator->hasSourceOfNumberValueDot()) {
            return nullptr;
        }

        expValue.numerator = (unsigned)numerator->numericValue();
        expValue.denominator = (unsigned)denominator->numericValue();
        expValue.isRatio = true;
    } else {
        return nullptr;
    }

    return new MediaQueryExp(mediaFeature, expValue);
}

bool MediaQueryExp::isViewportDependent() const
{
    return m_mediaFeature >= MediaFeatureViewportDependentStart &&
           m_mediaFeature <= MediaFeatureViewportDependentEnd;
}

bool MediaQueryExp::isDeviceDependent() const
{
    return m_mediaFeature >= MediaFeatureDeviceDependentStart &&
           m_mediaFeature <= MediaFeatureDeviceDependentEnd;
}

String* MediaQueryExp::serialize() const
{
    StringBuilder result;
    result.appendChar('(');
    switch (m_mediaFeature) {
#define SERIALIZE_MEDIA_FEATURE(name, mediaFeatureName, ...) \
    case MediaFeature##name:                                 \
        result.appendString(mediaFeatureName);               \
        break;
        ENUM_MEDIA_FEATURES(SERIALIZE_MEDIA_FEATURE)
#undef SERIALIZE_MEDIA_FEATURE
    default:
        break;
    }
    if (m_expValue.isValid()) {
        result.appendString(": ");
        result.appendString(m_expValue.cssText());
    }
    result.appendChar(')');

    return result.finalize();
}

String* MediaQueryExpValue::cssText() const
{
    StringBuilder output;
    if (isValue) {
        output.appendString(String::fromFloat(value));
        const char* s = unitTypeToString(unit);
        STARFISH_ASSERT(s != nullptr);
        output.appendString(s, strlen(s));
    } else if (isRatio) {
        output.appendString(String::fromFloat(numerator));
        output.appendChar('/');
        output.appendString(String::fromFloat(denominator));
    } else if (isID) {
        output.appendString(id);
    }

    return output.finalize();
}
} // namespace Starfish
