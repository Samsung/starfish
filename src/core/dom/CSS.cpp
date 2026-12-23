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
#include "core/dom/CSS.h"
#include "core/dom/Document.h"
#include "core/style/CSSStyleDeclaration.h"
#include "core/style/CSSParser.h"
#include "core/style/StyleRule.h"

namespace Starfish {
// Checks that |value| can stand as one declaration value and collects, in
// |closers|, what css-syntax-3 would close at the end of input: open
// blocks, functions, strings and a comment.
static bool closeDeclarationValue(String* value, StringBuilder& closers)
{
    std::vector<char> open;
    size_t length = value->length();
    for (size_t i = 0; i < length; i++) {
        char32_t c = value->charAt(i);
        if (c == '\\') {
            if (++i == length) {
                return false;
            }
        } else if (c == '/' && i + 1 < length && value->charAt(i + 1) == '*') {
            size_t end = i + 2;
            while (end + 1 < length && !(value->charAt(end) == '*' &&
                                         value->charAt(end + 1) == '/')) {
                end++;
            }
            if (end + 1 >= length) {
                closers.appendString("*/");
            }
            i = end + 1;
        } else if (c == '"' || c == '\'') {
            char32_t quote = c;
            for (i++; i < length && value->charAt(i) != quote; i++) {
                if (value->charAt(i) == '\\') {
                    i++;
                }
            }
            if (i >= length) {
                closers.appendChar(quote);
            }
        } else if (c == '(' || c == '[' || c == '{') {
            open.push_back(c == '(' ? ')' : c == '[' ? ']' : '}');
        } else if (c == ')' || c == ']' || c == '}') {
            if (open.empty() || open.back() != static_cast<char>(c)) {
                return false;
            }
            open.pop_back();
        } else if ((c == ';' || c == '!') && open.empty()) {
            // The value ends at a top-level semicolon, and !important is
            // not part of it.
            return false;
        }
    }
    while (!open.empty()) {
        closers.appendChar(open.back());
        open.pop_back();
    }
    return true;
}

bool CSS::supports(Document* document, String* property, String* value)
{
    // css-conditional-3 #dom-css-supports: the property name is matched as
    // given and the value is parsed on its own against its grammar.
    CSSStyleValuePair::KeyKind key = CSSStyleValuePair::KeyKind::Unknown;
    property->peekUTF8Buffer(
        [](const char* buffer, size_t length, void* data) -> size_t {
            *reinterpret_cast<CSSStyleValuePair::KeyKind*>(data) =
                lookupName(buffer, length);
            return 0;
        },
        &key);
    if (key == CSSStyleValuePair::KeyKind::Unknown) {
        return false;
    }

    // The declaration is checked as a parenthesized <supports-condition>.
    // A block the value leaves open is closed here, as the end of input
    // would close it; otherwise it swallows the closing parenthesis of
    // the condition.
    StringBuilder closers;
    if (!closeDeclarationValue(value, closers)) {
        return false;
    }
    StringBuilder builder;
    builder.appendChar('(');
    builder.appendString(property);
    builder.appendChar(':');
    builder.appendString(value);
    builder.appendString(closers.finalize());
    builder.appendChar(')');
    return CSSParser(document).parseSupportCondition(builder.finalize());
}

bool CSS::supports(Document* document, String* conditionText)
{
    if (CSSParser(document).parseSupportCondition(conditionText)) {
        return true;
    }

    // A bare declaration is a condition once it is in parentheses.
    // https://drafts.csswg.org/css-conditional-3/#dom-css-supports-conditiontext-conditiontext
    StringBuilder builder;
    builder.appendChar('(');
    builder.appendString(conditionText);
    builder.appendChar(')');
    return CSSParser(document).parseSupportCondition(builder.finalize());
}
} // namespace Starfish
