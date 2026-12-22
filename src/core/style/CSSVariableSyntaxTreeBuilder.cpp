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
#include "core/dom/Element.h"
#include "core/style/CSSVariableSyntaxTreeBuilder.h"
#include "core/style/CSSStyleDeclaration.h"
#include "core/dom/Document.h"
#include "core/style/StyleRule.h"

namespace Starfish {

static std::pair<const char*, size_t> trim(const char* src, size_t length)
{
    if (length) {
        size_t first = 0;
        size_t last = length - 1;

        for (size_t i = 0; i < length; i++) {
            if (!String::isSpaceOrNewline(src[i])) {
                first = i;
                break;
            }
        }

        do {
            if (!String::isSpaceOrNewline(src[last])) {
                break;
            }
        } while (last--);

        src = src + first;
        length = last - first + 1;
    }

    return std::make_pair(src, length);
}

void CSSVariableSyntaxTreeBuilder::build(const char* src, size_t length)
{
    bool pos = length >= 4 && src[0] == 'v' && src[1] == 'a' && src[2] == 'r' &&
               src[3] == '(';
    if (!pos) {
        m_valid = false;
        return;
    }

    size_t cursor = 0;
    int parenthesisCount = 0;
    size_t start = 0, end = 0;
    while (cursor < length) {
        if (cursor + 4 < length && src[cursor] == 'v' &&
            src[cursor + 1] == 'a' && src[cursor + 2] == 'r' &&
            src[cursor + 3] == '(') {
            if (!parenthesisCount) {
                // Store a start block position.
                start = cursor;
            }
            parenthesisCount++;
            cursor += 4;
        } else if (src[cursor] == '(') {
            parenthesisCount++;
            cursor++;
        } else if (src[cursor] == ')') {
            parenthesisCount--;

            if (parenthesisCount < 0) {
                m_valid = false;
                break;
            }

            if (!parenthesisCount) {
                // Make a block.
                end = cursor;
                VariableContainer variableContainer(start, end);
                m_variableContainers.push_back(variableContainer);
            }

            cursor++;
        } else {
            cursor++;
        }
    }

    if (!m_valid)
        return;

    if (!m_variableContainers.size()) {
        m_valid = false;
        return;
    }

    for (size_t i = 0; i < m_variableContainers.size(); i++) {
        VariableContainer* container = &m_variableContainers[i];
        size_t start = container->m_start;
        size_t end = container->m_end;
        buildVariable(container, &src[start], end - start + 1);
    }
}

void CSSVariableSyntaxTreeBuilder::buildVariable(VariableContainer* container,
                                                 const char* str, size_t length)
{
    // var( <custom-property-name> [, <declaration-value> ]? )
    // https://drafts.csswg.org/css-variables-1/#using-variables
    // The fallback is everything after the first top-level comma. It may hold
    // commas and further var() references, so it is kept as written; the
    // callers substitute what is left of it in another pass.
    const size_t nameStart = 4;
    if (length < nameStart || memcmp(str, "var(", nameStart)) {
        m_valid = false;
        return;
    }

    Optional<size_t> comma;
    Optional<size_t> close;
    size_t depth = 0;
    for (size_t i = nameStart; i < length; i++) {
        if (str[i] == '(') {
            depth++;
        } else if (str[i] == ')') {
            if (!depth) {
                close = i;
                break;
            }
            depth--;
        } else if (str[i] == ',' && !depth && !comma) {
            comma = i;
        }
    }
    if (!close) {
        m_valid = false;
        return;
    }

    size_t nameEnd = comma ? comma.value() : close.value();
    auto name = trim(str + nameStart, nameEnd - nameStart);
    if (!name.second || (name.second >= 4 && !memcmp(name.first, "var(", 4))) {
        m_valid = false;
        return;
    }
    if (!m_starfish) {
        // Only the syntax is being checked.
        return;
    }

    container->m_name = AtomicString::createAtomicString(
        m_starfish.value(), name.first, name.second);
    if (comma) {
        auto fallback =
            trim(str + comma.value() + 1, close.value() - comma.value() - 1);
        if (fallback.second) {
            // Only the name is looked up; the fallback is plain text and
            // stays out of the atom table.
            container->m_fallback =
                String::fromUTF8(fallback.first, fallback.second);
        }
    }
}

static void appendString(CSSVariableSyntaxTreeBuilder::StyleString& str,
                         String* src)
{
    auto n = src->toOptionalUTF8String();
    for (size_t i = 0; i < n.m_bufferSize; i++) {
        str.push_back(n.m_buffer[i]);
    }
}

CSSVariableSyntaxTreeBuilder::StyleString
CSSVariableSyntaxTreeBuilder::generateStyle(
    Node* node, Optional<const MutablePropertyValueList*> cssCustomValues,
    bool* missing)
{
    StyleString ret;
    bool substituted = false;
    for (size_t i = 0; i < m_variableContainers.size(); i++) {
        VariableContainer* container = &m_variableContainers[i];
        bool found = false;
        StyleString findValue;

        // css-properties-values-api: a registered property that does not
        // inherit is the element's own value or its initial value, never an
        // ancestor's.
        Optional<StyleRuleProperty*> registration =
            node->document()->styleResolver().registeredProperty(
                container->m_name);
        auto currentNode = node;
        Optional<const MutablePropertyValueList*> currentCustomValues =
            cssCustomValues;
        while (currentNode && !found) {
            if (currentCustomValues) {
                for (size_t k = 0; k < currentCustomValues->values().size();
                     k++) {
                    MutablePropertyValue customProperty =
                        currentCustomValues->values()[k];
                    if (customProperty.name() == container->m_name &&
                        // Prevent recursive behavior when resolving a
                        // variable. This is a temporary solution and should
                        // be removed.
                        !customProperty.value()->contains(
                            customProperty.name().string())) {
                        appendString(findValue, customProperty.value());
                        found = true;
                    }
                }
            }

            if (registration && !registration.value()->inherits()) {
                break;
            }
            currentNode = currentNode->renderingParentElement();
            if (currentNode && currentNode->style()) {
                auto cp = currentNode->style()->customProperty();
                if (cp) {
                    currentCustomValues = cp.value();
                } else {
                    currentCustomValues = nullptr;
                }
            }
        }
        if (!found && registration && registration.value()->initialValue()) {
            appendString(findValue,
                         registration.value()->initialValue().value());
            found = true;
        }
        if (!found && container->m_fallback) {
            appendString(findValue, container->m_fallback.value());
        }

        substituted |= found || findValue.length() > 0;
        if (findValue.length() > 0) {
            // FIXME : To support the full style with variableContainers
            // such as 'rgb(100, var(--foo1), var(--foo2))'.
            // Before that, we should solve a issue(#1132).
            ret = std::move(findValue);
            break;
        }
    }

    if (missing) {
        *missing = !substituted;
    }
    return ret;
}

void CSSVariableSyntaxTreeBuilder::dump()
{
    for (size_t i = 0; i < m_variableContainers.size(); i++) {
        VariableContainer* container = &m_variableContainers[i];
        printf("[var] [name : %s] [fallback : %s]\n",
               container->m_name.string()->toUTF8NonGCString().c_str(),
               container->m_fallback
                   ? container->m_fallback.value()->toUTF8NonGCString().c_str()
                   : "");
    }
}
} // namespace Starfish
