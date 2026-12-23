/*
 * Copyright (c) 2016-present Samsung Electronics Co., Ltd
 * Copyright (C) 1999-2003 Lars Knoll (knoll@kde.org)
 *               1999 Waldo Bastian (bastian@kde.org)
 *               2001 Andreas Schlapbach (schlpbch@iam.unibe.ch)
 *               2001-2003 Dirk Mueller (mueller@kde.org)
 * Copyright (C) 2002, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
 * reserved.
 * Copyright (C) 2008 David Smith (catfish.man@gmail.com)
 * Copyright (C) 2010 Google Inc. All rights reserved.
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

#include <SkMatrix.h>
#include <bitset>

#include "StarfishConfig.h"

#include "core/style/Style.h"
#include "core/style/StyleUtil.h"

#include "Starfish.h"
#include "core/animation/AnimationTask.h"
#include "core/animation/AnimationExecutor.h"
#include "core/animation/CubicBezier.h"
#include "core/animation/Steps.h"
#include "core/dom/Document.h"
#include "core/dom/Element.h"
#include "core/style/FontFaceSet.h"
#include "core/dom/HTMLDocument.h"
#include "core/dom/HTMLElement.h"
#include "core/dom/HTMLHtmlElement.h"
#include "core/dom/HTMLIFrameElement.h"
#include "core/dom/HTMLLinkElement.h"
#include "core/dom/HTMLStyleElement.h"
#include "core/dom/HTMLInputElement.h"
#include "core/dom/HTMLOptionElement.h"
#include "core/dom/HTMLSlotElement.h"
#include "core/dom/Text.h"
#include "core/dom/Traverse.h"
#include "core/dom/ShadowRoot.h"
#include "core/dom/svg/SVGSVGElement.h"
#include "core/dom/svg/SVGUseElement.h"
#include "core/layout/Frame.h"
#include "core/layout/FrameTreeBuilder.h"
#include "core/layout/FrameBlockBox.h"
#include "core/layout/FrameText.h"
#include "core/layout/StackingContext.h"
#include "core/page/BrowsingContext.h"
#include "core/page/Window.h"
#include "core/page/WebView.h"
#include "core/style/AncestorSelectorFilter.h"
#include "core/style/CalcData.h"
#include "core/style/ClipPathShape.h"
#include "core/style/ComputedStyle.h"
#include "core/style/CSSCounterFunction.h"
#include "core/style/CSSGradientValue.h"
#include "core/style/CSSParser.h"
#include "core/style/CSSProperty.h"
#include "core/style/CSSStyleDeclaration.h"
#include "core/style/CSSStyleLookupTrie.h"
#include "core/style/CSSStyleSheet.h"
#include "core/style/FontFaceSrcData.h"
#include "core/style/FilterFunctions.h"
#include "core/style/FlexBasisData.h"
#include "core/style/MediaQueryEvaluator.h"
#include "core/style/MediaQueryResult.h"
#include "core/style/MediaValues.h"
#include "core/style/NamedColors.h"
#include "core/style/RectData.h"
#include "core/style/StrokeLineCap.h"
#include "core/style/StrokeLineJoin.h"
#include "core/style/Style.h"
#include "core/style/StyleRule.h"
#include "core/style/ShadowData.h"
#include "core/style/WillChangeData.h"
#include "core/style/CSSVariableSyntaxTreeBuilder.h"
#include "platform/loader/ResourceLoader.h"
#include "core/style/LengthUtil.h"

namespace Starfish {

static bool compareCString(const char* keyword, const char* value)
{
    return (strlen(keyword) == strlen(value) &&
            (memcmp(value, keyword, strlen(keyword))) == 0);
}

static bool parseGridTemplateRowsAndColumns(const CSSTokenVector& tokens,
                                            GCVector<GridTrackSize*>* v,
                                            uint8_t option, bool allowRepeat,
                                            bool allowFlexible,
                                            bool allowLineNames);

static bool needsToFindVarFunction(const CSSTokenValue& token, int startPos,
                                   int* varFunctionStartPos,
                                   int* varFunctionEndPos)
{
    int start = 0, end = 0;
    start = token.find("var(", startPos);
    end = token.find(")", start);
    if (start >= 0 && end > 0) {
        *varFunctionStartPos = start;
        *varFunctionEndPos = end;
        return true;
    }
    return false;
}

// Whether |value| is exactly one calc(), not a list that starts with one.
static bool isSingleCalcFunction(const CSSTokenValue& value)
{
    if (value.find("calc(") != 0) {
        return false;
    }
    size_t i = 0;
    int depth = 0;
    for (; i < value.size(); i++) {
        if (value[i] == '(') {
            depth++;
        } else if (value[i] == ')' && --depth == 0) {
            break;
        }
    }
    if (i == value.size()) {
        return false;
    }
    for (i++; i < value.size(); i++) {
        if (!String::isSpaceOrNewline(value[i])) {
            return false;
        }
    }
    return true;
}

static bool hasValidVarFunction(const CSSTokenValue& token)
{
    // we can give pass nullptr into CSSVariableSyntaxTreeBuilder
    // because, we don't need variables of this builder
    // we just want to know that the syntax is correct

    bool result = false;
    int start = 0, end = 0;
    CSSVariableSyntaxTreeBuilder variablesSyntaxBuilder(nullptr);
    while (needsToFindVarFunction(token, start, &start, &end)) {
        if (start == 0) {
            variablesSyntaxBuilder.build(token.data(), token.size());
        } else {
            const CSSTokenValue& nextToken =
                token.substring(start, end - start + 1);
            variablesSyntaxBuilder.reset();
            variablesSyntaxBuilder.build(nextToken.data(), nextToken.size());
        }
        if (!variablesSyntaxBuilder.isValid()) {
            return false;
        } else {
            result = true;
        }
        start = end + 1;
    }
    return result;
}

bool CSSStyleValuePair::updateValueForAttributeBasic(
    Document* document, CSSStyleValuePair::KeyKind keyKind,
    const CSSTokenVector& tokens)
{
    // Use macros to prevent missing attribute basic.
    switch (keyKind) {
#define UPDATE_VALUE(name, ...)            \
    case CSSStyleValuePair::KeyKind::name: \
        return updateValue##name(document, tokens);
        FOR_EACH_STYLE_ATTRIBUTE_BASIC(UPDATE_VALUE)
#undef UPDATE_VALUE
    default:
        STARFISH_LOG_WARN("keykind is not attribute basic.");
        return false;
    }
    return false;
}

bool CSSStyleValuePair::updateValueVarReferences(const CSSTokenVector& tokens)
{
    for (unsigned int i = 0; i < tokens.size(); i++) {
        const CSSTokenValue& token = tokens[i];
        if (hasValidVarFunction(token)) {
            m_valueKind = CSSStyleValuePair::ValueKind::VarFunctionValueKind;
            return true;
        }
    }

    return false;
}

bool CSSStyleValuePair::updateValueCommon(const CSSTokenVector& tokens)
{
    // NOTE: set common value (e.g. initial, inherit, "")
    if (tokens.size() != 1) {
        return false;
    }
    const char* value = tokens[0].data();

    if (compareCString("inherit", value)) {
        m_valueKind = CSSStyleValuePair::ValueKind::Inherit;
    } else if (compareCString("initial", value)) {
        m_valueKind = CSSStyleValuePair::ValueKind::Initial;
    } else if (compareCString("unset", value)) {
        m_valueKind = CSSStyleValuePair::ValueKind::Unset;
    } else if (tokens[0].equals("revert")) {
        m_valueKind = CSSStyleValuePair::ValueKind::Revert;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueUnitTransitionProperty(
    const CSSTokenValue& value)
{
    CSSStyleValuePair::KeyKind kind =
        CSSStyleLookupTrie::lookupCSSStyle(value.data(), value.length());
    if (CSSPropertyHelper::isAnimatableProperty(kind)) {
        setCSSPropertyNameValue(kind);
        return true;
    }
    if (kind != CSSStyleValuePair::Unknown ||
        CSSPropertyParser::stringIsIdent(
            String::fromUTF8(value.data(), value.length()))) {
        // NOTE Accept non-property or non-animatable ident as `Unknown`
        setCSSPropertyNameValue(CSSStyleValuePair::Unknown);
        return true;
    }
    return false;
}

typedef VectorWithInlineStorage<32, char, std::allocator<char>> Token;
typedef VectorWithInlineStorage<4, Token, std::allocator<Token>> TokenVector;

static void tokenize(TokenVector& tokens, const char* data, size_t length)
{
    Token str;
    bool inParenthesis = false;
    size_t numberOfnesting = 0;
    bool inQuotes = false;
    bool isWhiteSpaceState = false;
    for (size_t i = 0; i < length; i++) {
        if (data[i] == '(' && !inQuotes) {
            inParenthesis = true;
            numberOfnesting++;
        } else if (data[i] == ')' && !inQuotes) {
            if (numberOfnesting) {
                numberOfnesting--;
            }
        } else if (data[i] == '"' || data[i] == '\'') {
            inQuotes = !inQuotes;
        }

        if (isWhiteSpaceState && String::isSpaceOrNewline(data[i])) {
            continue;
        }

        isWhiteSpaceState = false;
        str.push_back(data[i]);
        if ((inParenthesis || inQuotes) && String::isSpaceOrNewline(data[i])) {
            str[str.size() - 1] = ' ';
            isWhiteSpaceState = true;
            continue;
        }
        bool hasSepChar = false;
        if (!inParenthesis) {
            hasSepChar = data[i] == ',';
        }

        if ((!inParenthesis && !inQuotes &&
             (String::isSpaceOrNewline(data[i]) || hasSepChar)) ||
            (data[i] == '(' && hasSepChar) || (data[i] == ')' && hasSepChar)) {
            str.pop_back();
            bool onlyWhiteSpace = true;
            for (size_t i = 0; i < str.size(); i++) {
                if (!String::isASCIISpace(str[i])) {
                    onlyWhiteSpace = false;
                }
            }

            if (!onlyWhiteSpace && !numberOfnesting) {
                tokens.push_back(Token(std::move(str)));
            }
            isWhiteSpaceState = true;
            if (hasSepChar && !numberOfnesting) {
                Token n;
                n.push_back(data[i]);
                tokens.push_back(std::move(n));
            }
        } else if (((inParenthesis && !numberOfnesting) && data[i] == ')') ||
                   i == length - 1) {
            if (str.size() != 0) {
                // The end of input closes an open function or block.
                for (; numberOfnesting; numberOfnesting--) {
                    str.push_back(')');
                }
                tokens.push_back(std::move(str));
            }
            inParenthesis = false;
            isWhiteSpaceState = true;
        }
    }
}

CSSTokenValue StyleResolver::resolveVarReferencedValue(
    Node* node, const CSSStyleValuePair& cssValuePair)
{
    OptionalUTF8String utf8String =
        cssValuePair.varFunctionValue()->toOptionalUTF8String();
    size_t startIndex = 0;
    size_t size = utf8String.m_bufferSize;
    CSSTokenValue header;
    if (cssValuePair.temporaryValueKind() ==
        CSSStyleValuePair::ValueKind::CalcValueKind) {
        // A single "<name>(...)" (calc, min, max or clamp) has its arguments
        // resolved alone and put back into the same function; the end of the
        // value closes it if it is still open (css-syntax-3
        // #consume-function). Anything else is substituted as is.
        const char* buffer = utf8String.m_buffer;
        const char* open = static_cast<const char*>(memchr(buffer, '(', size));
        if (open) {
            size_t begin = open + 1 - buffer;
            size_t end = begin;
            for (size_t depth = 1; end < size; end++) {
                if (buffer[end] == '(') {
                    depth++;
                } else if (buffer[end] == ')' && !--depth) {
                    break;
                }
            }
            size_t rest = end < size ? end + 1 : size;
            while (rest < size && String::isSpaceOrNewline(buffer[rest])) {
                rest++;
            }
            if (rest == size) {
                header.assign(buffer, begin);
                startIndex = begin;
                size = end - begin;
            }
        }
    }
    // we should keep reference of utf8String.m_buffer
    // for bdwgc find the pointer of `utf8String.m_buffer`
    volatile const char* forceKeepPointer = utf8String.m_buffer;
    utf8String.m_buffer = utf8String.m_buffer + startIndex;
    utf8String.m_bufferSize = size;
    CSSTokenValue newCssValue = resolveVarReferencedValue(
        node, utf8String, cssCustomValues(),
        CSSStyleValuePair::isLogicalInsetLonghand(cssValuePair.keyKind()));

    if (!header.empty()) {
        newCssValue = header + newCssValue + ")";
    }
    return newCssValue;
}

static bool hasEmptyVariableFallback(const char* varFunction, size_t size)
{
    size_t end = size - 1;
    while (end && String::isSpaceOrNewline(varFunction[end - 1])) {
        --end;
    }
    return end && varFunction[end - 1] == ',';
}

CSSTokenValue StyleResolver::resolveVarReferencedValue(
    Node* node, OptionalUTF8String utf8String,
    Optional<const MutablePropertyValueList*> cssCustomValues,
    bool rejectMissingVariables)
{
    CSSTokenValue newCssValue;
    TokenVector cssValueTokens;
    tokenize(cssValueTokens, utf8String.m_buffer, utf8String.m_bufferSize);

    bool substituted = false;
    for (size_t i = 0; i < cssValueTokens.size(); ++i) {
        CSSVariableSyntaxTreeBuilder variablesSyntaxBuilder(node->starfish());
        variablesSyntaxBuilder.build(cssValueTokens[i].data(),
                                     cssValueTokens[i].size());
        if (variablesSyntaxBuilder.isValid()) {
            substituted = true;
            bool missing = false;
            auto styleValue = variablesSyntaxBuilder.generateStyle(
                node, cssCustomValues, &missing);
            if (rejectMissingVariables && missing &&
                !hasEmptyVariableFallback(cssValueTokens[i].data(),
                                          cssValueTokens[i].size())) {
                return {};
            }
            TokenVector tempCssValueTokens;
            tokenize(tempCssValueTokens, styleValue.data(),
                     styleValue.length());

            for (size_t j = 0; j < tempCssValueTokens.size(); ++j) {
                newCssValue.append(tempCssValueTokens[j].data(),
                                   tempCssValueTokens[j].data() +
                                       tempCssValueTokens[j].size());
                newCssValue.append(" ");
            }
        } else {
            bool isSuccess = false;
            std::string newCssValueCandidate;
            {
                int start = 0, end = 0, previous_end = 0;
                CSSTokenValue currentToken(cssValueTokens[i].data(),
                                           cssValueTokens[i].size());
                while (
                    needsToFindVarFunction(currentToken, start, &start, &end)) {
                    if (newCssValueCandidate.length() == 0) {
                        newCssValueCandidate.append(
                            currentToken.substring(0, start));
                    } else if (start != 0 && previous_end + 1 != start) {
                        newCssValueCandidate.append(currentToken.substring(
                            previous_end + 1, start - previous_end - 1));
                    }
                    const CSSTokenValue& nextToken =
                        currentToken.substring(start, end - start + 1);
                    variablesSyntaxBuilder.reset();
                    variablesSyntaxBuilder.build(nextToken.data(),
                                                 nextToken.size());
                    if (variablesSyntaxBuilder.isValid()) {
                        bool missing = false;
                        auto styleValue = variablesSyntaxBuilder.generateStyle(
                            node, cssCustomValues, &missing);
                        if (rejectMissingVariables && missing &&
                            !hasEmptyVariableFallback(nextToken.data(),
                                                      nextToken.size())) {
                            return {};
                        }
                        TokenVector tempCssValueTokens;
                        tokenize(tempCssValueTokens, styleValue.data(),
                                 styleValue.length());

                        for (size_t j = 0; j < tempCssValueTokens.size(); ++j) {
                            newCssValueCandidate.append(
                                tempCssValueTokens[j].data(),
                                tempCssValueTokens[j].data() +
                                    tempCssValueTokens[j].size());
                            newCssValueCandidate.append(" ");
                        }
                        if (newCssValue.size() + newCssValueCandidate.size() >
                            kMaxVarSubstitutionLength) {
                            return CSSTokenValue();
                        }
                        substituted = true;
                        isSuccess = true;
                    } else {
                        isSuccess = false;
                        break;
                    }
                    start = end + 1;
                    previous_end = end;
                }
                newCssValueCandidate.append(currentToken.substring(
                    start, currentToken.length() - start + 1));
            }
            if (isSuccess) {
                newCssValue.append(newCssValueCandidate);
            } else {
                newCssValue.append(cssValueTokens[i].data(),
                                   cssValueTokens[i].data() +
                                       cssValueTokens[i].size());
                newCssValue.append(" ");
            }
        }
        // Each var() may expand to several, so substitution can grow
        // exponentially (css-variables-1 #long-variables). A value without
        // var() is only the authored text, so it is never cut off.
        if (substituted && newCssValue.size() > kMaxVarSubstitutionLength) {
            return CSSTokenValue();
        }
    }

    return newCssValue.trim();
}

void StyleResolver::clearCssCustomValues()
{
    m_cssCustomValues = Optional<MutablePropertyValueList*>();
}

Optional<const MutablePropertyValueList*> StyleResolver::cssCustomValues()
{
    if (m_cssCustomValues.hasValue()) {
        return Optional<const MutablePropertyValueList*>(
            m_cssCustomValues.value());
    }
    return Optional<const MutablePropertyValueList*>();
}

CSSStyleDeclaration* StyleResolver::parseResolvedVarValue(
    CSSStyleValuePair::KeyKind keyKind, bool isImportant,
    const CSSTokenValue& text)
{
    // FNV-1a over the text, then the property and importance folded in.
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < text.size(); i++) {
        hash = (hash ^ (unsigned char)text[i]) * 16777619u;
    }
    hash = (hash ^ (uint32_t)keyKind) * 16777619u;
    hash = (hash ^ (uint32_t)isImportant) * 16777619u;

    GCVector<ResolvedVarDeclaration>& bucket = m_resolvedVarDeclarations[hash];
    for (const ResolvedVarDeclaration& entry : bucket) {
        if (entry.keyKind == keyKind && entry.isImportant == isImportant &&
            entry.length == text.size() &&
            memcmp(entry.text, text.data(), text.size()) == 0) {
            return entry.declaration;
        }
    }

    CSSStyleDeclaration* declaration = new CSSStyleDeclaration(document());
    declaration->setPropertyInternal(keyKind, text.c_str(), text.size(),
                                     isImportant);

    // Script that animates a custom property can produce an unbounded set of
    // substituted texts; start over rather than keep every one of them. An
    // entry keeps a copy of its text, and distinct long substitutions (up to
    // kMaxVarSubstitutionLength each) would pin GBs, so bound the bytes too.
    const size_t maxEntries = 1024;
    const size_t maxTextBytes = 1 << 20;
    if (m_resolvedVarDeclarationCount >= maxEntries ||
        m_resolvedVarDeclarationTextBytes + text.size() > maxTextBytes) {
        m_resolvedVarDeclarations.clear();
        m_resolvedVarDeclarationCount = 0;
        m_resolvedVarDeclarationTextBytes = 0;
    }
    char* copy = (char*)GC_MALLOC_ATOMIC(text.size() + 1);
    memcpy(copy, text.data(), text.size());
    copy[text.size()] = 0;
    m_resolvedVarDeclarations[hash].push_back(ResolvedVarDeclaration{
        copy, text.size(), keyKind, isImportant, declaration });
    m_resolvedVarDeclarationCount++;
    m_resolvedVarDeclarationTextBytes += text.size();
    return declaration;
}

CSSStyleDeclaration* StyleResolver::resolveVarValue(
    Element* element, const CSSStyleValuePair& cssValuePair,
    CSSStyleValuePair::KeyKind keyKind, bool isImportant)
{
    // A var() whose substitution is again a var() takes another pass. The
    // direct self-reference guard in generateStyle does not see a mutual
    // cycle (--a: var(--b); --b: var(--a)), which would pass forever; it is
    // invalid at computed-value time, i.e. unset.
    // https://drafts.csswg.org/css-variables-1/#cycles
    using Key = CSSStyleValuePair::KeyKind;
    CSSStyleValuePair varPair = cssValuePair;
    VarCycleDetector cycle;
    CSSStyleDeclaration* declaration;
    while (true) {
        auto newCssValue = resolveVarReferencedValue(element, varPair);
        const auto shorthand = varPair.pendingInsetShorthand();
        const auto parseKey = shorthand == Key::Unknown ? keyKind : shorthand;
        declaration = parseResolvedVarValue(parseKey, isImportant, newCssValue);
        const GCAtomicVector<CSSStyleValuePair>& values =
            declaration->cssValues();
        if (!values.size() &&
            CSSStyleValuePair::isLogicalInsetLonghand(keyKind)) {
            // Invalid substitution makes the winning declaration act as 'unset'
            // at computed-value time (CSS Variables 1).
            return parseResolvedVarValue(parseKey, isImportant,
                                         CSSTokenValue("unset"));
        }
        if (!values.size() || !values[0].hasUnresolvedVarReference() ||
            (values.size() != 1 && shorthand == Key::Unknown)) {
            break;
        }
        if (cycle.isCycle(newCssValue)) {
            return parseResolvedVarValue(parseKey, isImportant,
                                         CSSTokenValue("unset"));
        }
        varPair = values[0];
        if (varPair.pendingInsetShorthand() == Key::Unknown &&
            isSingleCalcFunction(newCssValue)) {
            varPair.setTemporaryValueKind(
                CSSStyleValuePair::ValueKind::CalcValueKind);
        }
        keyKind = varPair.keyKind();
        isImportant = varPair.flagImportant();
    }
    const GCAtomicVector<CSSStyleValuePair>& cssValues =
        declaration->cssValues();
#ifndef NDEBUG
    // The resolution above only inspects the top-level pair, so an unresolved
    // var() nested in a ValueList/ValuePair silently escapes and is later read
    // through the union as if it were a parsed value. Report it here instead
    // of at the crash site. (transform keeps its var() references under
    // TransformFunctionsKind and resolves them while applying, so it is not
    // reachable from this walk.)
    std::function<void(const CSSStyleValuePair&)> assertResolved =
        [&assertResolved](const CSSStyleValuePair& pair) {
            STARFISH_ASSERT(!pair.hasUnresolvedVarReference());
            if (pair.valueKind() ==
                CSSStyleValuePair::ValueKind::ValueListKind) {
                ValueList* list = pair.multiValue();
                for (unsigned int i = 0; i < list->size(); i++) {
                    assertResolved(list->at(i));
                }
            } else if (pair.valueKind() ==
                       CSSStyleValuePair::ValueKind::ValuePairKind) {
                ValuePair* valuePair = pair.pairValue();
                assertResolved(valuePair->first());
                assertResolved(valuePair->second());
            }
        };
    for (auto& pair : cssValues) {
        assertResolved(pair);
    }
#endif
    return declaration;
}

bool CSSStyleValuePair::updateValueUnitColor(const CSSTokenValue& token)
{
    return CSSPropertyParser::parseColor(token, this);
}

bool CSSStyleValuePair::updateValueUnitResolvedColor(const CSSTokenValue& token)
{
    if (!updateValueUnitColor(token)) {
        return false;
    }
    if (m_valueKind == CSSStyleValuePair::ValueKind::UnresolvedColorValueKind) {
        // a color-mix() of plain colors has a value already
        if (!m_value.m_unresolvedColor->isConstant()) {
            return false;
        }
        setColorValue(m_value.m_unresolvedColor->resolve(Unit::Color(), false));
    }
    return true;
}

Optional<Unit::Color> CSSStyleValuePair::parseUsedColor(
    String* str, const std::function<Unit::Color()>& currentColor)
{
    CSSTokenValue token(str->toUTF8NonGCString());
    // Its keywords, currentColor among them, are ASCII case-insensitive.
    std::transform(token.begin(), token.end(), token.begin(),
                   toASCIILower<char>);
    CSSStyleValuePair pair;
    if (!pair.updateValueUnitResolvedColor(token)) {
        return Optional<Unit::Color>();
    }
    if (pair.valueKind() == ValueKind::ColorValueKind) {
        return pair.colorValue();
    }
    STARFISH_ASSERT(pair.valueKind() == ValueKind::NamedColorValueKind);
    if (pair.namedColorValue() == NamedColor::currentColor) {
        return currentColor();
    }
    return NamedColor::namedColorToColor(pair.namedColorValue());
}

bool CSSStyleValuePair::updateValueUnitBorderColor(const CSSTokenValue& token)
{
    return updateValueUnitColor(token);
}

bool CSSStyleValuePair::updateValueUnitMargin(const CSSTokenValue& value)
{
    return updateValueUnitLengthOrCalc(value,
                                       CSSPropertyParser::AllowNegative |
                                           CSSPropertyParser::AllowPercent |
                                           CSSPropertyParser::AllowAuto);
}

bool CSSStyleValuePair::updateValueUnitInset(const CSSTokenValue& value)
{
    return updateValueUnitLengthOrCalc(value,
                                       CSSPropertyParser::AllowNegative |
                                           CSSPropertyParser::AllowPercent |
                                           CSSPropertyParser::AllowAuto);
}

bool CSSStyleValuePair::updateValueUnitPadding(const CSSTokenValue& value)
{
    return updateValueUnitLengthOrCalc(CSSTokenValue(value),
                                       CSSPropertyParser::AllowPercent);
}

bool CSSStyleValuePair::updateValueColor(Document* document,
                                         const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitColor(tokens[0]);
}

bool CSSStyleValuePair::updateValueBackgroundColor(Document* document,
                                                   const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    return updateValueColor(document, tokens);
}

bool CSSStyleValuePair::updateValueCaretColor(Document* document,
                                              const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::ColorValueKind;
    if (value.equals("auto")) {
        CSSTokenValue token("currentcolor");
        return CSSPropertyParser::parseNamedColor(token, this);
    } else if (value.equals("transparent")) {
        m_value.m_color = Unit::Color(0, 0, 0, 0);
        return true;
    } else {
        return updateValueColor(document, tokens);
    }

    return false;
}

#define UPDATE_VALUE_BORDER_COLOR(POS, ...)                \
    bool CSSStyleValuePair::updateValueBorder##POS##Color( \
        Document* document, const CSSTokenVector& tokens)  \
    {                                                      \
        return updateValueColor(document, tokens);         \
    }
GEN_FOURSIDE(UPDATE_VALUE_BORDER_COLOR)
#undef UPDATE_VALUE_BORDER_COLOR

bool CSSStyleValuePair::updateValueBorderBlockStartColor(
    Document* document, const CSSTokenVector& tokens)
{
    return updateValueColor(document, tokens);
}

bool CSSStyleValuePair::updateValueBorderBlockEndColor(
    Document* document, const CSSTokenVector& tokens)
{
    return updateValueColor(document, tokens);
}

bool CSSStyleValuePair::updateValueBorderInlineStartColor(
    Document* document, const CSSTokenVector& tokens)
{
    return updateValueColor(document, tokens);
}

bool CSSStyleValuePair::updateValueBorderInlineEndColor(
    Document* document, const CSSTokenVector& tokens)
{
    return updateValueColor(document, tokens);
}

bool CSSStyleValuePair::updateValueUnitBorderStyle(const CSSTokenValue& value)
{
    m_valueKind = CSSStyleValuePair::ValueKind::BorderStyleValueKind;
    if (value.equals("none")) {
        m_value.m_borderStyle = BorderStyleValue::NoneBorderStyleValue;
    } else if (value.equals("hidden")) {
        m_value.m_borderStyle = BorderStyleValue::HiddenBorderStyleValue;
    } else if (value.equals("solid")) {
        m_value.m_borderStyle = BorderStyleValue::SolidBorderStyleValue;
    } else if (value.equals("dashed")) {
        m_value.m_borderStyle = BorderStyleValue::DashedBorderStyleValue;
    } else if (value.equals("inset")) {
        m_value.m_borderStyle = BorderStyleValue::InsetBorderStyleValue;
    } else if (value.equals("outset")) {
        m_value.m_borderStyle = BorderStyleValue::OutsetBorderStyleValue;
    } else if (value.equals("dotted")) {
        m_value.m_borderStyle = BorderStyleValue::DottedBorderStyleValue;
    } else if (value.equals("double")) {
        m_value.m_borderStyle = BorderStyleValue::DoubleBorderStyleValue;
    } else if (value.equals("groove")) {
        m_value.m_borderStyle = BorderStyleValue::GrooveBorderStyleValue;
    } else if (value.equals("ridge")) {
        m_value.m_borderStyle = BorderStyleValue::RidgeBorderStyleValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueUnitOutlineStyle(const CSSTokenValue& value)
{
    // css-ui-4 #outline-style: auto | <outline-line-style>, where the line
    // styles are those of border-style without `hidden`.
    if (value.equals("auto")) {
        m_valueKind = CSSStyleValuePair::ValueKind::BorderStyleValueKind;
        m_value.m_borderStyle = BorderStyleValue::AutoBorderStyleValue;
        return true;
    }
    return !value.equals("hidden") && updateValueUnitBorderStyle(value);
}

#define UPDATE_VALUE_BORDER_STYLE(POS, ...)                \
    bool CSSStyleValuePair::updateValueBorder##POS##Style( \
        Document* document, const CSSTokenVector& tokens)  \
    {                                                      \
        if (tokens.size() != 1) {                          \
            return false;                                  \
        }                                                  \
        return updateValueUnitBorderStyle(tokens[0]);      \
    }
GEN_FOURSIDE(UPDATE_VALUE_BORDER_STYLE)
#undef UPDATE_VALUE_BORDER_STYLE

bool CSSStyleValuePair::updateValueBorderBlockStartStyle(
    Document* document, const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitBorderStyle(tokens[0]);
}

bool CSSStyleValuePair::updateValueBorderBlockEndStyle(
    Document* document, const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitBorderStyle(tokens[0]);
}

bool CSSStyleValuePair::updateValueBorderInlineStartStyle(
    Document* document, const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitBorderStyle(tokens[0]);
}

bool CSSStyleValuePair::updateValueBorderInlineEndStyle(
    Document* document, const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitBorderStyle(tokens[0]);
}

bool CSSStyleValuePair::updateValueBorderRadius(const CSSTokenVector& tokens)
{
    size_t len = tokens.size();
    if (len < 1 || len > 2) {
        return false;
    }
    ValueList* list = new ValueList(Separator::SpaceSeparator);

    for (size_t i = 0; i < tokens.size(); i++) {
        const CSSTokenValue& t = tokens[i];
        const char* value = t.data();
        CSSStyleValuePair pair;
        if (compareCString("inherit", value)) {
            pair.setValueKind(CSSStyleValuePair::ValueKind::Inherit);
        } else if (compareCString("initial", value)) {
            pair.setValueKind(CSSStyleValuePair::ValueKind::Initial);
        } else {
            auto ret = pair.updateValueUnitLengthOrCalc(
                t, CSSPropertyParser::AllowPercent);
            if (!ret) {
                return false;
            }
            if (pair.hasUnresolvedVarReference()) {
                // A calc() containing a var() parses with resolution deferred
                // (VarFunctionValueKind holding the original String*). Storing
                // it inside this ValueList would let toLengthValue() later read
                // that String* as a CalcData*. Fail here so the caller falls
                // back to the var-resolution path, which reparses the value
                // into a real CalcData once the var() is substituted.
                return false;
            }
        }
        list->push_back(pair);
    }

    setValueList(list);
    return true;
}

bool CSSStyleValuePair::updateValueBorderTopLeftRadius(
    Document* document, const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    return updateValueBorderRadius(tokens);
}

bool CSSStyleValuePair::updateValueBorderTopRightRadius(
    Document* document, const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    return updateValueBorderRadius(tokens);
}

bool CSSStyleValuePair::updateValueBorderBottomLeftRadius(
    Document* document, const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    return updateValueBorderRadius(tokens);
}

bool CSSStyleValuePair::updateValueBorderBottomRightRadius(
    Document* document, const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    return updateValueBorderRadius(tokens);
}

bool CSSStyleValuePair::updateValueDirection(Document* document,
                                             const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::DirectionValueKind;
    if (value.equals("ltr")) {
        m_value.m_direction = DirectionValue::LtrDirectionValue;
    } else if (value.equals("rtl")) {
        m_value.m_direction = DirectionValue::RtlDirectionValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueUnitWhiteSpaceCollapse(
    const CSSTokenValue& token)
{
    // https://drafts.csswg.org/css-text-4/#white-space-collapse-property
    // `preserve-spaces` and `break-spaces` are not supported: the inline
    // layout has no notion of preserved-but-collapsible spaces, and a
    // rejected declaration is better than one that silently behaves as
    // `preserve`.
    if (token.equals("collapse")) {
        setValue(WhiteSpaceCollapseValue::CollapseWhiteSpaceCollapseValue);
    } else if (token.equals("preserve")) {
        setValue(WhiteSpaceCollapseValue::PreserveWhiteSpaceCollapseValue);
    } else if (token.equals("preserve-breaks")) {
        setValue(
            WhiteSpaceCollapseValue::PreserveBreaksWhiteSpaceCollapseValue);
    } else {
        return false;
    }
    m_valueKind = CSSStyleValuePair::ValueKind::WhiteSpaceCollapseValueKind;
    return true;
}

bool CSSStyleValuePair::updateValueUnitTextWrapMode(const CSSTokenValue& token)
{
    // https://drafts.csswg.org/css-text-4/#text-wrap-mode
    if (token.equals("wrap")) {
        setValue(TextWrapModeValue::WrapTextWrapModeValue);
    } else if (token.equals("nowrap")) {
        setValue(TextWrapModeValue::NoWrapTextWrapModeValue);
    } else {
        return false;
    }
    m_valueKind = CSSStyleValuePair::ValueKind::TextWrapModeValueKind;
    return true;
}

bool CSSStyleValuePair::updateValueUnitTextWrapStyle(const CSSTokenValue& token)
{
    // https://drafts.csswg.org/css-text-4/#text-wrap-style
    if (token.equals("auto")) {
        setValue(TextWrapStyleValue::AutoTextWrapStyleValue);
    } else if (token.equals("balance")) {
        setValue(TextWrapStyleValue::BalanceTextWrapStyleValue);
    } else if (token.equals("stable")) {
        setValue(TextWrapStyleValue::StableTextWrapStyleValue);
    } else if (token.equals("pretty")) {
        setValue(TextWrapStyleValue::PrettyTextWrapStyleValue);
    } else if (token.equals("avoid-orphans")) {
        setValue(TextWrapStyleValue::AvoidOrphansTextWrapStyleValue);
    } else {
        return false;
    }
    m_valueKind = CSSStyleValuePair::ValueKind::TextWrapStyleValueKind;
    return true;
}

bool CSSStyleValuePair::updateValueWhiteSpaceCollapse(
    Document* document, const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);
    return tokens.size() == 1 && updateValueUnitWhiteSpaceCollapse(tokens[0]);
}

bool CSSStyleValuePair::updateValueTextWrapMode(Document* document,
                                                const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);
    return tokens.size() == 1 && updateValueUnitTextWrapMode(tokens[0]);
}

bool CSSStyleValuePair::updateValueTextWrapStyle(Document* document,
                                                 const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);
    return tokens.size() == 1 && updateValueUnitTextWrapStyle(tokens[0]);
}

bool CSSStyleValuePair::updateValueAspectRatio(Document* document,
                                               const CSSTokenVector& tokens)
{
    // https://drafts.csswg.org/css-sizing-4/#aspect-ratio
    // auto || <ratio>, where <ratio> = <number [0,inf]> [ / <number [0,inf]> ]?
    // Values are split on white space only, so "16/9", "16 /9" and "16/ 9"
    // arrive with the solidus glued to a number. Math functions are not
    // accepted as ratio numbers.
    std::vector<std::string> parts;
    for (size_t t = 0; t < tokens.size(); t++) {
        const CSSTokenValue& token = tokens[t];
        if (token.find('(') != std::string::npos) {
            return false;
        }
        size_t start = 0;
        for (size_t i = 0; i <= token.length(); i++) {
            if (i == token.length() || token[i] == '/') {
                if (i > start) {
                    parts.emplace_back(token.data() + start, i - start);
                }
                if (i < token.length()) {
                    parts.emplace_back("/");
                }
                start = i + 1;
            }
        }
    }

    bool hasAuto = false;
    size_t begin = 0;
    size_t end = parts.size();
    if (end && parts[0] == "auto") {
        hasAuto = true;
        begin++;
    } else if (end && parts[end - 1] == "auto") {
        hasAuto = true;
        end--;
    }

    size_t count = end - begin;
    if (count == 0) {
        if (!hasAuto) {
            return false;
        }
        m_valueKind = CSSStyleValuePair::ValueKind::Auto;
        return true;
    }
    if (count != 1 && count != 3) {
        return false;
    }

    float width;
    float height = 1;
    if (!CSSPropertyParser::parseNumber(parts[begin].data(),
                                        parts[begin].length(), 0, &width)) {
        return false;
    }
    if (count == 3 &&
        (parts[begin + 1] != "/" ||
         !CSSPropertyParser::parseNumber(
             parts[begin + 2].data(), parts[begin + 2].length(), 0, &height))) {
        return false;
    }

    setAspectRatioValue(AspectRatioData(width, height), hasAuto);
    return true;
}

bool CSSStyleValuePair::updateValueObjectFit(Document* document,
                                             const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::ObjectFitValueKind;
    if (value.equals("fill")) {
        m_value.m_objectFit = ObjectFitValue::FillObjectFitValue;
    } else if (value.equals("contain")) {
        m_value.m_objectFit = ObjectFitValue::ContainObjectFitValue;
    } else if (value.equals("cover")) {
        m_value.m_objectFit = ObjectFitValue::CoverObjectFitValue;
    } else if (value.equals("none")) {
        m_value.m_objectFit = ObjectFitValue::NoneObjectFitValue;
    } else if (value.equals("scale-down")) {
        m_value.m_objectFit = ObjectFitValue::ScaledownObjectFitValue;
    } else {
        return false;
    }
    return true;
}

static bool isPositionValue(const CSSTokenVector& tokens, unsigned int idx,
                            bool& isXAxis, bool& isYAxis,
                            CSSStyleValuePair& result)
{
    if (tokens.size() <= idx) {
        return false;
    }
    const CSSTokenValue& value = tokens[idx];
    result.setValueKind(CSSStyleValuePair::ValueKind::SideValueKind);
    if (value.equals("left")) {
        if (isXAxis) {
            return false;
        }
        result.setValue(SideValue::LeftSideValue);
        isXAxis = true;
    } else if (value.equals("right")) {
        if (isXAxis) {
            return false;
        }
        result.setValue(SideValue::RightSideValue);
        isXAxis = true;
    } else if (value.equals("center")) {
        result.setValue(SideValue::CenterSideValue);
    } else if (value.equals("top")) {
        if (isYAxis) {
            return false;
        }
        result.setValue(SideValue::TopSideValue);
        isYAxis = true;
    } else if (value.equals("bottom")) {
        if (isYAxis) {
            return false;
        }
        result.setValue(SideValue::BottomSideValue);
        isYAxis = true;
    } else {
        uint8_t option =
            CSSPropertyParser::AllowPercent | CSSPropertyParser::AllowNegative;
        return result.updateValueUnitLengthOrCalc(value, option);
    }
    return true;
}

static bool isSideTokenValue(const CSSTokenValue& value)
{
    return value.equals("left") || value.equals("right") ||
           value.equals("center") || value.equals("top") ||
           value.equals("bottom");
}

static bool isVerticalValue(const CSSStyleValuePair& value)
{
    if (!value.isSideValueKind()) {
        return false;
    }
    return value.sideValue() == SideValue::TopSideValue ||
           value.sideValue() == SideValue::BottomSideValue;
}

static bool isCenterValue(const CSSStyleValuePair& value)
{
    if (!value.isSideValueKind()) {
        return false;
    }
    return value.sideValue() == SideValue::CenterSideValue;
}

static bool isHorizontalValue(const CSSStyleValuePair& value)
{
    if (!value.isSideValueKind()) {
        return false;
    }
    return value.sideValue() == SideValue::LeftSideValue ||
           value.sideValue() == SideValue::RightSideValue;
}

static bool updatePositionValue(const CSSStyleValuePair& value,
                                CSSStyleValuePair& xPair,
                                CSSStyleValuePair& yPair)
{
    bool isYValue = isVerticalValue(value);
    xPair = value;
    yPair.setValueKind(CSSStyleValuePair::ValueKind::SideValueKind);
    yPair.setValue(SideValue::CenterSideValue);
    if (isYValue) {
        std::swap(xPair, yPair);
    }
    return true;
}

static bool updatePositionValue(const CSSStyleValuePair& value1,
                                const CSSStyleValuePair& value2,
                                CSSStyleValuePair& xPair,
                                CSSStyleValuePair& yPair)
{
    bool isXY = isHorizontalValue(value1) || isVerticalValue(value2) ||
                !value1.isSideValueKind() || !value2.isSideValueKind();
    bool isYX = isVerticalValue(value1) || isHorizontalValue(value2);

    if (isXY && isYX) {
        return false;
    }
    xPair = value1;
    yPair = value2;
    if (isYX) {
        std::swap(xPair, yPair);
    }
    return true;
}

static bool updatePositionValue(const GCVector<CSSStyleValuePair>& values,
                                CSSStyleValuePair& xPair,
                                CSSStyleValuePair& yPair)
{
    CSSStyleValuePair center;
    for (unsigned int i = 0; i < values.size(); i++) {
        CSSStyleValuePair current = values[i];

        if (current.valueKind() == CSSStyleValuePair::ValueKind::None) {
            break;
        }

        if (!current.isSideValueKind()) {
            return false;
        }

        if (isCenterValue(current)) {
            if (center.isSideValueKind()) {
                return false;
            }
            center = current;
            continue;
        }

        CSSStyleValuePair result;
        if (i + 1 < values.size() &&
            values[i + 1].valueKind() != CSSStyleValuePair::ValueKind::None &&
            !values[i + 1].isSideValueKind()) {
            CSSStyleValuePair second = values[++i];
            if (second.hasUnresolvedVarReference()) {
                // Fail so the caller falls back to the var-resolution path,
                // which reparses the value once the var() is substituted.
                return false;
            }
            ValuePair* pair = new ValuePair(current, second);
            result.setValuePair(pair);
        } else {
            result = current;
        }

        if (isHorizontalValue(current)) {
            if (xPair.valueKind() != CSSStyleValuePair::ValueKind::None) {
                return false;
            }
            xPair = result;
        } else {
            STARFISH_ASSERT(isVerticalValue(current));
            if (yPair.valueKind() != CSSStyleValuePair::ValueKind::None) {
                return false;
            }
            yPair = result;
        }
    }

    if (center.isSideValueKind()) {
        if (xPair.valueKind() != CSSStyleValuePair::ValueKind::None &&
            yPair.valueKind() != CSSStyleValuePair::ValueKind::None) {
            return false;
        }
        if (xPair.valueKind() == CSSStyleValuePair::ValueKind::None) {
            xPair.setValueKind(CSSStyleValuePair::ValueKind::SideValueKind);
            xPair.setValue(SideValue::CenterSideValue);
        } else {
            yPair.setValueKind(CSSStyleValuePair::ValueKind::SideValueKind);
            yPair.setValue(SideValue::CenterSideValue);
        }
    }

    return true;
}

bool CSSStyleValuePair::updateValueObjectPosition(Document* document,
                                                  const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    CSSStyleValuePair xPair;
    CSSStyleValuePair yPair;

    if (updateValueObjectPosition(tokens, xPair, yPair)) {
        m_valueKind = CSSStyleValuePair::ValueKind::ValueListKind;
        m_value.m_multiValue = new ValueList(Separator::SpaceSeparator);
        m_value.m_multiValue->push_back(xPair);
        m_value.m_multiValue->push_back(yPair);
        return true;
    }
    return false;
}

bool CSSStyleValuePair::updateValueObjectPosition(const CSSTokenVector& tokens,
                                                  CSSStyleValuePair& xPair,
                                                  CSSStyleValuePair& yPair)
{
    if (tokens.size() > 4) {
        return false;
    }

    bool isXAxis = false;
    bool isYAxis = false;

    CSSStyleValuePair value1;
    bool ret = isPositionValue(tokens, 0, isXAxis, isYAxis, value1);
    if (!ret) {
        return false;
    }

    CSSStyleValuePair value2;
    ret = isPositionValue(tokens, 1, isXAxis, isYAxis, value2);
    if (!ret) {
        return updatePositionValue(value1, xPair, yPair);
    }

    CSSStyleValuePair value3;
    ret = false;
    if (value1.isSideValueKind() &&
        ((value2.isSideValueKind()) != isSideTokenValue(tokens[2])) &&
        (!isCenterValue(value2.isSideValueKind() ? value2 : value1))) {
        ret = isPositionValue(tokens, 2, isXAxis, isYAxis, value3);
    }

    if (!ret) {
        if (isYAxis && !value2.isSideValueKind()) {
            return updatePositionValue(value1, xPair, yPair);
        }
        return updatePositionValue(value1, value2, xPair, yPair);
    }

    CSSStyleValuePair value4;
    ret = false;
    if (value3.isSideValueKind() && !isCenterValue(value3) &&
        !isSideTokenValue(tokens[3])) {
        ret = isPositionValue(tokens, 3, isXAxis, isYAxis, value4);
    }

    if (!ret) {
        if (tokens.size() < 3) {
            if (isYAxis && !value2.isSideValueKind()) {
                return updatePositionValue(value1, xPair, yPair);
            }
            return updatePositionValue(value1, value2, xPair, yPair);
        }
    }

    CSSStyleValuePair value5;
    GCVector<CSSStyleValuePair> values;
    values.push_back(value1);
    values.push_back(value2);
    values.push_back(value3);
    values.push_back(value4);

    return updatePositionValue(values, xPair, yPair);
}

bool CSSStyleValuePair::updateValueWordSpacing(Document* document,
                                               const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (tokens.size() != 1) {
        return false;
    }

    return updateValueUnitWordSpacing(tokens[0]);
}

bool CSSStyleValuePair::updateValueUnitWordSpacing(const CSSTokenValue& value)
{
    // normal | <length-percentage>
    if (value.equals("normal")) {
        m_valueKind = CSSStyleValuePair::ValueKind::Normal;
        return true;
    } else {
        return updateValueUnitLengthOrCalc(value,
                                           CSSPropertyParser::AllowNegative |
                                               CSSPropertyParser::AllowPercent);
    }
}

bool CSSStyleValuePair::updateValueUnitImageValue(const CSSTokenValue& value)
{
    // https://drafts.csswg.org/css-images-3/#typedef-image
    // <<image> = <url> | <gradient>
    return updateValueUnitUrlOrNone(value) || updateValueUnitGradient(value);
}

bool CSSStyleValuePair::updateValueLetterSpacing(Document* document,
                                                 const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (tokens.size() != 1) {
        return false;
    }

    // normal | <length-percentage>
    const CSSTokenValue& value = tokens[0];
    if (value.equals("normal")) {
        m_valueKind = CSSStyleValuePair::ValueKind::Normal;
        return true;
    } else {
        return updateValueUnitLengthOrCalc(value,
                                           CSSPropertyParser::AllowNegative |
                                               CSSPropertyParser::AllowPercent);
    }
}

bool CSSStyleValuePair::updateValueDisplay(Document* document,
                                           const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::DisplayValueKind;
    if (value.equals("block")) {
        m_value.m_display = DisplayValue::BlockDisplayValue;
    } else if (value.equals("inline")) {
        m_value.m_display = DisplayValue::InlineDisplayValue;
    } else if (value.equals("inline-list-item")) {
        m_value.m_display = DisplayValue::InlineListItemDisplayValue;
    } else if (value.equals("list-item")) {
        m_value.m_display = DisplayValue::ListItemDisplayValue;
    } else if (value.equals("inline-block")) {
        m_value.m_display = DisplayValue::InlineBlockDisplayValue;
    } else if (value.equals("table")) {
        m_value.m_display = DisplayValue::TableDisplayValue;
    } else if (value.equals("inline-table")) {
        m_value.m_display = DisplayValue::InlineTableDisplayValue;
    } else if (value.equals("table-row-group")) {
        m_value.m_display = DisplayValue::TableRowGroupDisplayValue;
    } else if (value.equals("table-header-group")) {
        m_value.m_display = DisplayValue::TableHeaderGroupDisplayValue;
    } else if (value.equals("table-footer-group")) {
        m_value.m_display = DisplayValue::TableFooterGroupDisplayValue;
    } else if (value.equals("table-row")) {
        m_value.m_display = DisplayValue::TableRowDisplayValue;
    } else if (value.equals("table-column-group")) {
        m_value.m_display = DisplayValue::TableColumnGroupDisplayValue;
    } else if (value.equals("table-column")) {
        m_value.m_display = DisplayValue::TableColumnDisplayValue;
    } else if (value.equals("table-cell")) {
        m_value.m_display = DisplayValue::TableCellDisplayValue;
    } else if (value.equals("table-caption")) {
        m_value.m_display = DisplayValue::TableCaptionDisplayValue;
    } else if (value.equals("flex")) {
        m_value.m_display = DisplayValue::FlexDisplayValue;
    } else if (value.equals("inline-flex")) {
        m_value.m_display = DisplayValue::InlineFlexDisplayValue;
#if defined(STARFISH_ENABLE_CSS_WEBKIT_FLEX_PREFIX)
    } else if (value.equals("-webkit-flex")) {
        m_value.m_display = DisplayValue::FlexDisplayValue;
    } else if (value.equals("-webkit-inline-flex")) {
        m_value.m_display = DisplayValue::InlineFlexDisplayValue;
#endif
#if defined(STARFISH_ENABLE_CSS_WEBKIT_BOX_PREFIX)
    } else if (value.equals("-webkit-box")) {
        m_value.m_display = DisplayValue::BoxDisplayValue;
    } else if (value.equals("-webkit-inline-box")) {
        m_value.m_display = DisplayValue::InlineBoxDisplayValue;
#endif
    } else if (value.equals("grid")) {
        m_value.m_display = DisplayValue::GridDisplayValue;
    } else if (value.equals("inline-grid")) {
        m_value.m_display = DisplayValue::InlineGridDisplayValue;
    } else if (value.equals("contents")) {
        m_value.m_display = DisplayValue::ContentsDisplayValue;
    } else if (value.equals("flow-root")) {
        m_value.m_display = DisplayValue::FlowRootDisplayValue;
    } else if (value.equals("none")) {
        m_value.m_display = DisplayValue::NoneDisplayValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueAll(Document* document,
                                       const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    // initial | inherit | unset | revert
    if (tokens.size() != 1) {
        return false;
    }

    // TODO: 'revert' value is added in CSS Level 4
    // Currently, this property value is not supported by Chrome, so we will
    // support this value in the future.

    return false;
}

bool CSSStyleValuePair::updateValuePointerEvents(Document* document,
                                                 const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::PointerEventsValueKind;
    if (value.equals("none")) {
        m_value.m_pointerEventsValue =
            PointerEventsValue::PointerEventsNoneValue;
    } else if (value.equals("auto")) {
        m_value.m_pointerEventsValue =
            PointerEventsValue::PointerEventsAutoValue;
    } else if (value.equals("visiblepainted")) {
        m_value.m_pointerEventsValue =
            PointerEventsValue::PointerEventsVisiblePaintedValue;
    } else if (value.equals("visiblefill")) {
        m_value.m_pointerEventsValue =
            PointerEventsValue::PointerEventsVisibleFillValue;
    } else if (value.equals("visiblestroke")) {
        m_value.m_pointerEventsValue =
            PointerEventsValue::PointerEventsVisibleStrokeValue;
    } else if (value.equals("visible")) {
        m_value.m_pointerEventsValue =
            PointerEventsValue::PointerEventsVisibleValue;
    } else if (value.equals("painted")) {
        m_value.m_pointerEventsValue =
            PointerEventsValue::PointerEventsPaintedValue;
    } else if (value.equals("fill")) {
        m_value.m_pointerEventsValue =
            PointerEventsValue::PointerEventsFillValue;
    } else if (value.equals("stroke")) {
        m_value.m_pointerEventsValue =
            PointerEventsValue::PointerEventsStrokeValue;
    } else if (value.equals("all")) {
        m_value.m_pointerEventsValue =
            PointerEventsValue::PointerEventsAllValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueMixBlendMode(Document* document,
                                                const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::BlendModeValueKind;
    for (int i = 0; i < CanvasBlend::sizeOfBlendModeNames; ++i) {
        if (value.equals(CanvasBlend::blendModeNames[i])) {
            auto bm = static_cast<BlendMode>(i);
            m_value.m_blendMode = bm;
            return true;
        }
    }
    return false;
}

bool CSSStyleValuePair::updateValueFloat(Document* document,
                                         const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::FloatValueKind;
    if (value.equals("none")) {
        m_value.m_float = FloatValue::NoneFloatValue;
    } else if (value.equals("left")) {
        m_value.m_float = FloatValue::LeftFloatValue;
    } else if (value.equals("right")) {
        m_value.m_float = FloatValue::RightFloatValue;
    } else if (value.equals("inline-start")) {
        // https://drafts.csswg.org/css-logical-1/#float-clear
        m_value.m_float = FloatValue::InlineStartFloatValue;
    } else if (value.equals("inline-end")) {
        m_value.m_float = FloatValue::InlineEndFloatValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueClear(Document* document,
                                         const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::ClearValueKind;
    if (value.equals("none")) {
        m_value.m_clear = ClearValue::NoneClearValue;
    } else if (value.equals("left")) {
        m_value.m_clear = ClearValue::LeftClearValue;
    } else if (value.equals("right")) {
        m_value.m_clear = ClearValue::RightClearValue;
    } else if (value.equals("both")) {
        m_value.m_clear = ClearValue::BothClearValue;
    } else if (value.equals("inline-start")) {
        // https://drafts.csswg.org/css-logical-1/#float-clear
        m_value.m_clear = ClearValue::InlineStartClearValue;
    } else if (value.equals("inline-end")) {
        m_value.m_clear = ClearValue::InlineEndClearValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueFontStyle(Document* document,
                                             const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (tokens.size() != 1) {
        return false;
    }

    return updateValueUnitFontStyle(tokens[0]);
}

bool CSSStyleValuePair::updateValueFontKerning(Document* document,
                                               const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::FontKerningValueKind;
    if (value.equals("auto")) {
        m_value.m_fontKerning = FontKerningValue::FontKerningAutoValue;
    } else if (value.equals("normal")) {
        m_value.m_fontKerning = FontKerningValue::FontKerningNormalValue;
    } else if (value.equals("none")) {
        m_value.m_fontKerning = FontKerningValue::FontKerningNoneValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueUnitFontStyle(const CSSTokenValue& value)
{
    m_valueKind = CSSStyleValuePair::ValueKind::FontStyleValueKind;
    if (value.equals("normal")) {
        m_value.m_fontStyle = FontStyleValue::NormalFontStyleValue;
    } else if (value.equals("italic")) {
        m_value.m_fontStyle = FontStyleValue::ItalicFontStyleValue;
    } else if (value.equals("oblique")) {
        m_value.m_fontStyle = FontStyleValue::ObliqueFontStyleValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueUnitRepeatStyle(const CSSTokenValue& value)
{
    m_valueKind = CSSStyleValuePair::ValueKind::RepeatStyleValueKind;
    if (value.equals("no-repeat")) {
        m_value.m_repeatStyle = RepeatStyleValue::NoRepeatRepeatValue;
    } else if (value.equals("repeat")) {
        m_value.m_repeatStyle = RepeatStyleValue::RepeatRepeatValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueBackgroundRepeatX(
    Document* document, const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitRepeatStyle(tokens[0]);
}

bool CSSStyleValuePair::updateValueBackgroundRepeatY(
    Document* document, const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitRepeatStyle(tokens[0]);
}

bool CSSStyleValuePair::updateValueUnitUrlOrNone(const CSSTokenValue& value)
{
    if (value.equals("none")) {
        m_valueKind = CSSStyleValuePair::ValueKind::None;
    } else {
        return CSSPropertyParser::parseUrl(value.data(), value.length(), this);
    }

    return true;
}

bool CSSStyleValuePair::updateValueUnitGradient(const CSSTokenValue& value)
{
    auto ss = value.trim();
    CSSPropertyParser parser((char*)ss.data(), ss.length());
    parser.consumeString(CSSPropertyParser::AllowNegative);

    const CSSTokenValue& type = parser.parsedString();
    CSSGradientValue* gradient;
    bool isConic = false;
    // Reads one value token, including a function such as calc(...).
    auto consumeArgument = [&parser](uint32_t option) -> CSSTokenValue {
        parser.consumeString(option);
        CSSTokenValue value = parser.parsedString();
        if (*parser.curPos() == '(' && parser.consumeParenthesisBlock()) {
            value += "(" + parser.parsedString() + ")";
        }
        return value;
    };
    // <angle> or a calc() resolving to one, in degrees.
    auto parseAngle = [](const CSSTokenValue& token, CSSAngle& out) -> bool {
        CSSStyleValuePair angle;
        if (!angle.updateValueUnitAngleOrCalc(
                token, CSSPropertyParser::AllowNegative |
                           CSSPropertyParser::AllowDot)) {
            return false;
        }
        if (angle.valueKind() == CSSStyleValuePair::ValueKind::Angle) {
            out = angle.angleValue();
            return true;
        }
        if (angle.valueKind() == CSSStyleValuePair::ValueKind::CalcValueKind) {
            out = CSSAngle(CSSAngle::DEG,
                           angle.calcValue()->angleValue().toDegreeValue());
            return true;
        }
        return false;
    };
    if (type == "linear-gradient" && parser.consumeIfNext('(')) {
        // linear-gradient() = linear-gradient(
        //   [ <angle> | to <side-or-corner> ]?
        //   <color-stop-list>
        // )

        CSSLinearGradientValue* linearGradientValue =
            new CSSLinearGradientValue();

        CSSAngle angle;
        CSSStyleValuePair s;
        parser.consumeWhitespaces();
        if (*(parser.curPos()) == 't' || *(parser.curPos()) == '-' ||
            isDigit(*(parser.curPos()))) {
            if (!parser.consumeString(CSSPropertyParser::AllowNegative |
                                      CSSPropertyParser::AllowDot)) {
                return false;
            }
            const CSSTokenValue& str = parser.parsedString();
            if (str == "to") {
                CSSStyleValuePair leftOrRight;
                CSSStyleValuePair topOrBottom;
                uint8_t sideOrConer = 0;
                while (parser.consumeWhitespaces() &&
                       *(parser.curPos()) != ',') {
                    parser.consumeString(0);
                    const CSSTokenValue& ps = parser.parsedString();
                    if (topOrBottom.valueKind() !=
                            CSSStyleValuePair::ValueKind::SideValueKind &&
                        ps == "top") {
                        topOrBottom.setValueKind(
                            CSSStyleValuePair::ValueKind::SideValueKind);
                        topOrBottom.setValue(SideValue::TopSideValue);
                    } else if (leftOrRight.valueKind() !=
                                   CSSStyleValuePair::ValueKind::
                                       SideValueKind &&
                               ps == "right") {
                        leftOrRight.setValueKind(
                            CSSStyleValuePair::ValueKind::SideValueKind);
                        leftOrRight.setValue(SideValue::RightSideValue);
                    } else if (topOrBottom.valueKind() !=
                                   CSSStyleValuePair::ValueKind::
                                       SideValueKind &&
                               ps == "bottom") {
                        topOrBottom.setValueKind(
                            CSSStyleValuePair::ValueKind::SideValueKind);
                        topOrBottom.setValue(SideValue::BottomSideValue);
                    } else if (leftOrRight.valueKind() !=
                                   CSSStyleValuePair::ValueKind::
                                       SideValueKind &&
                               ps == "left") {
                        leftOrRight.setValueKind(
                            CSSStyleValuePair::ValueKind::SideValueKind);
                        leftOrRight.setValue(SideValue::LeftSideValue);
                    } else {
                        return false;
                    }
                }

                if (leftOrRight.valueKind() ==
                    CSSStyleValuePair::ValueKind::SideValueKind) {
                    linearGradientValue->setLeftOrRight(leftOrRight);
                }
                if (topOrBottom.valueKind() ==
                    CSSStyleValuePair::ValueKind::SideValueKind) {
                    linearGradientValue->setTopOrBottom(topOrBottom);
                }
                parser.consumeIfNext(',');
            } else if (parser.parseAngle(str.c_str(),
                                         CSSPropertyParser::AllowNegative |
                                             CSSPropertyParser::AllowDot,
                                         &s)) {
                angle = s.angleValue();
                linearGradientValue->setAngle(angle);
                parser.consumeIfNext(',');
            }
        }
        gradient = linearGradientValue;
    } else if (type == "radial-gradient" && parser.consumeIfNext('(')) {
        // <radial-gradient> = radial-gradient(
        //   [ [ <shape> || <size> ] [ at <position> ]? , |
        //     at <position>,
        //   ]?
        //   <color-stop> [ , <color-stop> ]+
        // )
        CSSRadialGradientValue* radialGradientValue =
            new CSSRadialGradientValue();
        parser.consumeWhitespaces();
        if (isDigit(*(parser.curPos())) || *(parser.curPos()) == 'a' ||
            *(parser.curPos()) == 'c' || *(parser.curPos()) == 'f' ||
            *(parser.curPos()) == 'e') {
            RadialGradientShape shape = RadialGradientShape::None;
            CSSRadialGradientSize size;
            CSSStyleValuePair firstRadius;
            CSSStyleValuePair secondRadius;
            CSSStyleValuePair positionX;
            CSSStyleValuePair positionY;
            CSSTokenVector tokens;
            bool inPositionStr = false;
            while (parser.consumeWhitespaces() && *(parser.curPos()) != ',') {
                // A size or position may be a calc() (css-images-3 <size>,
                // css-values-4 <position>), read whole as one argument.
                const CSSTokenValue value =
                    consumeArgument(CSSPropertyParser::AllowNegative |
                                    CSSPropertyParser::AllowPercent |
                                    CSSPropertyParser::AllowDot);
                // A var() inside is not a value yet: reject it so the whole
                // declaration takes the substitution path and is parsed again.
                if (value.empty() || value.find("var(") != std::string::npos) {
                    return false;
                }
                CSSStyleValuePair temp;
                if (!inPositionStr && value == "circle") {
                    if (shape != RadialGradientShape::None) {
                        return false;
                    }
                    shape = RadialGradientShape::Circle;
                } else if (!inPositionStr && value == "ellipse") {
                    if (shape != RadialGradientShape::None) {
                        return false;
                    }
                    shape = RadialGradientShape::Elipse;
                } else if (!inPositionStr && (value == "closest-side" ||
                                              value == "farthest-side" ||
                                              value == "closest-corner" ||
                                              value == "farthest-corner")) {
                    if (size.hasValue()) {
                        return false;
                    }
                    if (value == "closest-side") {
                        size.setKeyword(RadialGradientSizeKeyword::ClosetSide);
                    } else if (value == "farthest-side") {
                        size.setKeyword(
                            RadialGradientSizeKeyword::FarthestSide);
                    } else if (value == "closest-corner") {
                        size.setKeyword(
                            RadialGradientSizeKeyword::ClosetCorner);
                    } else {
                        size.setKeyword(
                            RadialGradientSizeKeyword::FarthestCorner);
                    }
                } else if (!inPositionStr &&
                           temp.updateValueUnitLengthOrCalc(
                               value, CSSPropertyParser::AllowPercent)) {
                    if (size.hasKeyword() || size.hasSecondRadius()) {
                        return false;
                    }
                    if (!size.hasFirstRadius()) {
                        size.setFirstRadius(temp);
                    } else {
                        size.setSecondRadius(temp);
                    }
                } else if (inPositionStr || value == "at") {
                    if (!inPositionStr) {
                        inPositionStr = true;
                    } else {
                        tokens.push_back(value);
                    }
                } else {
                    return false;
                }
            }

            if ((shape == RadialGradientShape::Circle &&
                 size.hasSecondRadius()) ||
                (tokens.size() > 4)) {
                return false;
            }

            if (shape != RadialGradientShape::None) {
                radialGradientValue->setShape(shape);
            }
            if (size.hasValue()) {
                radialGradientValue->setSize(size);
            }
            if (inPositionStr) {
                if (CSSStyleDeclaration::parseUnitPositionShorthand(
                        tokens, CSSStyleValuePair::BackgroundPosition,
                        &positionX, &positionY, false)) {
                    radialGradientValue->setPositionX(positionX);
                    radialGradientValue->setPositionY(positionY);
                } else {
                    return false;
                }
            }
        }
        gradient = radialGradientValue;
    } else if ((type == "conic-gradient" ||
                type == "repeating-conic-gradient") &&
               parser.consumeIfNext('(')) {
        // <conic-gradient> = conic-gradient(
        //   [ [ from <angle> ]? [ at <position> ]? ]? ,
        //   <angular-color-stop-list>
        // )
        CSSConicGradientValue* conicGradientValue =
            new CSSConicGradientValue(type == "repeating-conic-gradient");
        isConic = true;
        parser.consumeWhitespaces();
        char* stopsStart = parser.curPos();
        parser.consumeString(0);
        bool hasPrelude = false;
        if (parser.parsedString() == "from") {
            hasPrelude = true;
            parser.consumeWhitespaces();
            CSSAngle angle;
            if (!parseAngle(consumeArgument(CSSPropertyParser::AllowNegative |
                                            CSSPropertyParser::AllowDot),
                            angle)) {
                return false;
            }
            conicGradientValue->setAngle(angle);
            parser.consumeWhitespaces();
            stopsStart = parser.curPos();
            parser.consumeString(0);
        }
        if (parser.parsedString() == "at") {
            hasPrelude = true;
            CSSTokenVector tokens;
            while (parser.consumeWhitespaces() && *(parser.curPos()) != ',') {
                if (!parser.consumeString(CSSPropertyParser::AllowNegative |
                                          CSSPropertyParser::AllowPercent |
                                          CSSPropertyParser::AllowDot)) {
                    return false;
                }
                tokens.push_back(parser.parsedString());
            }
            CSSStyleValuePair positionX;
            CSSStyleValuePair positionY;
            if (tokens.size() > 4 ||
                !CSSStyleDeclaration::parseUnitPositionShorthand(
                    tokens, CSSStyleValuePair::BackgroundPosition, &positionX,
                    &positionY, false)) {
                return false;
            }
            conicGradientValue->setPositionX(positionX);
            conicGradientValue->setPositionY(positionY);
        } else {
            parser.swap(stopsStart);
        }
        if (hasPrelude) {
            parser.consumeWhitespaces();
            if (!parser.consumeIfNext(',')) {
                return false;
            }
        }
        gradient = conicGradientValue;
    } else {
        return false;
    }

    uint32_t offsetOption = CSSPropertyParser::AllowNegative |
                            CSSPropertyParser::AllowPercent |
                            CSSPropertyParser::AllowDot;
    auto parseStopOffset = [&](CSSStyleValuePair& out) -> bool {
        CSSTokenValue value = consumeArgument(offsetOption);
        CSSAngle angle;
        if (isConic && parseAngle(value, angle)) {
            out.setValueKind(CSSStyleValuePair::ValueKind::Angle);
            out.setValue(angle);
            return true;
        }
        if (!out.updateValueUnitLengthOrCalc(value, offsetOption)) {
            return false;
        }
        // Conic positions are <angle-percentage>; only a zero length passes.
        return !isConic ||
               out.valueKind() != CSSStyleValuePair::ValueKind::Length ||
               out.toLengthValue().isZero();
    };

    // Parse color-stops
    while (parser.consumeWhitespaces() && *(parser.curPos()) != ')') {
        CSSColorStop* cs = new CSSColorStop();

        while (parser.consumeWhitespaces() && *(parser.curPos()) != ',' &&
               *(parser.curPos()) != ')') {
            CSSStyleValuePair color;
            CSSStyleValuePair length;
            // AllowNegative: hyphenated function names (color-mix, light-dark)
            parser.consumeString(CSSPropertyParser::AllowSharp |
                                 CSSPropertyParser::AllowNegative);
            String* ps = parser.parsedStringToGCString();
            if (*parser.curPos() == '(') {
                parser.consumeParenthesis();
                ps = ps->concat(parser.parsedStringToGCString());
            }

            CSSTokenValue value(ps->toUTF8NonGCString().data());
            if (!color.updateValueUnitResolvedColor(value)) {
                return false;
            }

            cs->setColor(color);
            parser.consumeWhitespaces();
            if (*(parser.curPos()) != ',' && *(parser.curPos()) != ')') {
                if (!parseStopOffset(length)) {
                    return false;
                }
                cs->setOffset(length);
                parser.consumeWhitespaces();
                if (*(parser.curPos()) != ',' && *(parser.curPos()) != ')') {
                    // A stop with two positions is two stops of one color.
                    CSSStyleValuePair second;
                    if (!parseStopOffset(second)) {
                        return false;
                    }
                    gradient->cssColorStopList().push_back(cs);
                    cs = new CSSColorStop();
                    cs->setColor(color);
                    cs->setOffset(second);
                }
            }
            gradient->cssColorStopList().push_back(cs);
        }
        parser.consumeIfNext(',');
    }
    if (gradient->cssColorStopList().size() < 2) {
        return false;
    }

    m_value.m_gradientValue = gradient;
    m_valueKind = CSSStyleValuePair::ValueKind::GradientValueKind;
    return true;
}

bool CSSStyleValuePair::updateValueBackgroundImage(const CSSTokenVector& tokens,
                                                   bool allowComma)
{
    bool shouldBeComma = false;
    ValueList* values = new ValueList(Separator::CommaSeparator);
    for (unsigned int i = 0; i < tokens.size(); i++) {
        const CSSTokenValue& value = tokens[i];
        if (value.equals(",")) {
            if (!allowComma || !shouldBeComma) {
                return false;
            }
            shouldBeComma = false;
            continue;
        }
        CSSStyleValuePair ret;
        if (shouldBeComma || !ret.updateValueUnitImageValue(value)) {
            return false;
        }
        shouldBeComma = true;
        values->push_back(ret);
    }
    m_valueKind = CSSStyleValuePair::ValueKind::ValueListKind;
    m_value.m_multiValue = values;
    return shouldBeComma;
}

bool CSSStyleValuePair::updateValueBackgroundImage(Document* document,
                                                   const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    return updateValueBackgroundImage(tokens, true);
}

bool CSSStyleValuePair::updateValueCursor(Document* document,
                                          const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    // Keyword-only subset of <'cursor'>: url() image cursors are not
    // supported (the engine never draws a cursor). The value still needs to
    // be tracked because a `pointer` cursor is what drives the tap-sound
    // (link effect) feedback on Tizen, matching the reference webview.
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::CursorValueKind;
    if (value.equals("auto")) {
        m_value.m_cursorValue = CursorValue::CursorAutoValue;
    } else if (value.equals("default")) {
        m_value.m_cursorValue = CursorValue::CursorDefaultValue;
    } else if (value.equals("pointer")) {
        m_value.m_cursorValue = CursorValue::CursorPointerValue;
    } else if (value.equals("none")) {
        m_value.m_cursorValue = CursorValue::CursorNoneValue;
    } else if (value.equals("context-menu") || value.equals("help") ||
               value.equals("progress") || value.equals("wait") ||
               value.equals("cell") || value.equals("crosshair") ||
               value.equals("text") || value.equals("vertical-text") ||
               value.equals("alias") || value.equals("copy") ||
               value.equals("move") || value.equals("no-drop") ||
               value.equals("not-allowed") || value.equals("grab") ||
               value.equals("grabbing") || value.equals("e-resize") ||
               value.equals("n-resize") || value.equals("ne-resize") ||
               value.equals("nw-resize") || value.equals("s-resize") ||
               value.equals("se-resize") || value.equals("sw-resize") ||
               value.equals("w-resize") || value.equals("ew-resize") ||
               value.equals("ns-resize") || value.equals("nesw-resize") ||
               value.equals("nwse-resize") || value.equals("col-resize") ||
               value.equals("row-resize") || value.equals("all-scroll") ||
               value.equals("zoom-in") || value.equals("zoom-out") ||
               value.equals("-webkit-grab") ||
               value.equals("-webkit-grabbing") || value.equals("-moz-grab") ||
               value.equals("-moz-grabbing") ||
               value.equals("-webkit-zoom-in") ||
               value.equals("-webkit-zoom-out")) {
        m_value.m_cursorValue = CursorValue::CursorOtherValue;
    } else {
        return false;
    }
    return true;
}

// <custom-ident> shape check: an ident-token that is not a CSS-wide keyword
// (those are rejected by the caller). Escapes are not handled -- the
// tokenizer does not unescape either, so an escaped ident never round-trips
// anyway.
static bool isPlainIdent(const CSSTokenValue& token)
{
    if (token.empty()) {
        return false;
    }
    for (size_t i = 0; i < token.size(); i++) {
        unsigned char c = token[i];
        bool identChar = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                         c == '_' || c == '-' || c >= 0x80 ||
                         (i > 0 && c >= '0' && c <= '9');
        if (!identChar) {
            return false;
        }
    }
    // `-<digit>` and `--` alone are not idents
    if (token[0] == '-' &&
        (token.size() == 1 || (token[1] >= '0' && token[1] <= '9'))) {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueColorScheme(Document* document,
                                               const CSSTokenVector& tokens)
{
    // https://drafts.csswg.org/css-color-adjust-1/#color-scheme-prop
    //   normal | [ light | dark | <custom-ident> ]+ && only?
    // The ident list is kept as its canonical serialization (author order,
    // `only` last) rather than as flags: unknown idents must round-trip
    // through getComputedStyle, and whether the list names light/dark is
    // derived from it again when it lands on ComputedStyle.
    if (tokens.size() == 0) {
        return false;
    }
    if (tokens.size() == 1 && tokens[0].equals("normal")) {
        setKeywordValue(String::fromUTF8("normal"));
        return true;
    }

    StringBuilder builder;
    bool seenOnly = false;
    size_t identCount = 0;
    for (size_t i = 0; i < tokens.size(); i++) {
        const CSSTokenValue& token = tokens[i];
        if (token.equals("only")) {
            // `only` may appear once, either first or last
            if (seenOnly || (i != 0 && i != tokens.size() - 1)) {
                return false;
            }
            seenOnly = true;
            continue;
        }
        if (token.equals("normal") || token.equals("default") ||
            token.equals("inherit") || token.equals("initial") ||
            token.equals("unset") || token.equals("revert") ||
            token.equals("revert-layer") || !isPlainIdent(token)) {
            return false;
        }
        if (identCount++) {
            builder.appendChar(' ');
        }
        builder.appendString(token.data(), token.size());
    }
    if (identCount == 0) {
        return false;
    }
    if (seenOnly) {
        builder.appendString(" only");
    }
    setKeywordValue(builder.finalize());
    return true;
}

// The <counter-style> argument that closes counter()/counters(): a name, or a
// symbols() function kept as its source text.
static Optional<AtomicString> parseCounterStyleArgument(
    Document* document, CSSPropertyParser& parser, const CSSTokenValue& s)
{
    size_t start = parser.curPos() - s.data();
    if (s.substring(start, 8) == "symbols(") {
        CSSTokenValue text = s.substring(start, s.length() - 1 - start).trim();
        String* function = String::fromUTF8(text.data(), text.length());
        if (s.back() != ')' ||
            !CSSParser(document).parseSymbolsFunction(function)) {
            return NullOption;
        }
        return AtomicString::createAtomicString(document->starfish(), function);
    }
    parser.consumeString(CSSPropertyParser::AllowNegative |
                         CSSPropertyParser::AllowUnderline);
    String* style = parser.parsedStringToGCString();
    if (!CSSPropertyParser::stringIsIdent(style)) {
        return NullOption;
    }
    parser.consumeWhitespaces();
    if (!parser.consumeIfNext(')') || !parser.isEnd()) {
        return NullOption;
    }
    return AtomicString::createAtomicString(document->starfish(), style);
}

static bool parseCounter(Document* document, const CSSTokenValue& s,
                         CSSStyleValuePair* pair)
{
    STARFISH_ASSERT(pair != nullptr);

    auto ss = s.trim();
    CSSPropertyParser parser((char*)ss.data(), ss.length());
    parser.consumeString(0);
    if (!(parser.parsedString() == "counter")) {
        return false;
    }
    if (!parser.consumeIfNext('(')) {
        return false;
    }
    // Argument: name
    parser.consumeWhitespaces();
    parser.consumeString(CSSPropertyParser::AllowNegative |
                         CSSPropertyParser::AllowUnderline);
    String* name = parser.parsedStringToGCString();
    if (!CSSPropertyParser::stringIsIdent(name)) {
        return false;
    }
    AtomicString aname =
        AtomicString::createAtomicString(document->starfish(), name);
    parser.consumeWhitespaces();
    if (parser.consumeIfNext(')') && parser.isEnd()) {
        pair->setCounterFunctionValue(new CSSCounterFunction(aname));
        return true;
    }
    // Argument: style
    if (!parser.consumeIfNext(',')) {
        return false;
    }
    parser.consumeWhitespaces();
    Optional<AtomicString> astyle =
        parseCounterStyleArgument(document, parser, ss);
    if (!astyle) {
        return false;
    }
    auto value = new CSSCounterFunction(aname);
    value->setStyle(astyle.value());
    pair->setCounterFunctionValue(value);
    return true;
}

static bool parseCounters(Document* document, const CSSTokenValue& s,
                          CSSStyleValuePair* pair)
{
    STARFISH_ASSERT(pair != nullptr);

    auto ss = s.trim();
    CSSPropertyParser parser((char*)ss.data(), ss.length());
    parser.consumeString(0);
    if (!(parser.parsedString() == "counters")) {
        return false;
    }
    if (!parser.consumeIfNext('(')) {
        return false;
    }
    // Argument: name
    parser.consumeWhitespaces();
    parser.consumeString(CSSPropertyParser::AllowNegative |
                         CSSPropertyParser::AllowUnderline);
    String* name = parser.parsedStringToGCString();
    if (!CSSPropertyParser::stringIsIdent(name)) {
        return false;
    }
    AtomicString aname =
        AtomicString::createAtomicString(document->starfish(), name);
    parser.consumeWhitespaces();
    // Argument: separator
    if (!parser.consumeIfNext(',')) {
        return false;
    }
    if (!parser.consumeContentString()) {
        return false;
    }
    String* separator = CSSPropertyParser::unescapeString(
        parser.parsedString().data(), parser.parsedString().size());
    parser.consumeWhitespaces();
    if (parser.consumeIfNext(')') && parser.isEnd()) {
        auto value = new CSSCounterFunction(aname);
        value->setSeparator(separator);
        pair->setCounterFunctionValue(value);
        return true;
    }
    // Argument: style
    if (!parser.consumeIfNext(',')) {
        return false;
    }
    parser.consumeWhitespaces();
    Optional<AtomicString> astyle =
        parseCounterStyleArgument(document, parser, ss);
    if (!astyle) {
        return false;
    }
    auto value = new CSSCounterFunction(aname);
    value->setSeparator(separator);
    value->setStyle(astyle.value());
    pair->setCounterFunctionValue(value);
    return true;
}

bool CSSStyleValuePair::updateValueContent(Document* document,
                                           const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    ValueList* values = new ValueList(Separator::SpaceSeparator);
    for (unsigned int i = 0; i < tokens.size(); i++) {
        const CSSTokenValue& value = tokens[i];
        CSSStyleValuePair ret;
        if (!ret.updateValueUnitUrlOrNone(value)) {
            CSSPropertyParser parser((char*)tokens[i].data());
            if (value.equals("normal")) {
                ret.m_valueKind = CSSStyleValuePair::ValueKind::Normal;
            } else if (value.equals("open-quote")) {
                ret.setQuoteValue(QuoteValue::OpenQuoteValue);
            } else if (value.equals("close-quote")) {
                ret.setQuoteValue(QuoteValue::CloseQuoteValue);
            } else if (value.equals("no-open-quote")) {
                ret.setQuoteValue(QuoteValue::NoOpenQuoteValue);
            } else if (value.equals("no-close-quote")) {
                ret.setQuoteValue(QuoteValue::NoCloseQuoteValue);
            } else if (parser.parseContentString(
                           value.data(), value.length(),
                           &(ret.m_value.m_stringValue))) {
                ret.m_valueKind = CSSStyleValuePair::ValueKind::StringValueKind;
            } else if (parser.parseAttr(value.data(), value.length(),
                                        &(ret.m_value.m_stringValue))) {
                ret.m_valueKind = CSSStyleValuePair::ValueKind::Attr;
            } else if (!parseCounter(document, value, &ret) &&
                       !parseCounters(document, value, &ret)) {
                // TODO: Consider various value types of the 'content' property.
                // https://www.w3.org/TR/CSS2/generate.html#content
                STARFISH_UNIMPLEMENTED();
                return false;
            }
        }
        values->push_back(ret);
    }

    m_valueKind = CSSStyleValuePair::ValueKind::ValueListKind;
    m_value.m_multiValue = values;
    return true;
}

bool CSSStyleValuePair::updateValueBorderImageRepeat(
    Document* document, const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    return updateValueUnitBorderImageRepeat(tokens);
}

bool CSSStyleValuePair::updateValueUnitBorderImageRepeat(
    const CSSTokenVector& tokens)
{
    size_t len = tokens.size();
    if (len < 1 || len > 2) {
        return false;
    }
    ValueList* values = new ValueList(Separator::SpaceSeparator);
    for (size_t i = 0; i < tokens.size(); i++) {
        const CSSTokenValue& value = tokens[i];
        CSSStyleValuePair pair;
        if (value.equals("stretch")) {
            pair.setBorderImageRepeatValue(
                BorderImageRepeatValue::StretchValue);
        } else if (value.equals("repeat")) {
            pair.setBorderImageRepeatValue(BorderImageRepeatValue::RepeatValue);
        } else if (value.equals("round")) {
            pair.setBorderImageRepeatValue(BorderImageRepeatValue::RoundValue);
        } else if (value.equals("space")) {
            pair.setBorderImageRepeatValue(BorderImageRepeatValue::SpaceValue);
        } else {
            STARFISH_UNSUPPORTED("css property: border-image-repeat with %s",
                                 value.data());
            return false;
        }
        values->push_back(pair);
    }

    // The second keyword defaults to the first, so an equal pair serializes
    // as one keyword.
    if (values->size() == 2 && (*values)[0].borderImageRepeatValue() ==
                                   (*values)[1].borderImageRepeatValue()) {
        values->pop_back();
    }

    setValueList(values);

    return true;
}

bool CSSStyleValuePair::updateValueBorderImageSource(
    Document* document, const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (tokens.size() != 1) {
        return false;
    }

    return updateValueUnitBorderImageSource(tokens[0]);
}

bool CSSStyleValuePair::updateValueUnitBorderImageSource(
    const CSSTokenValue& value)
{
    if (updateValueUnitUrlOrNone(value) || updateValueUnitGradient(value)) {
        return true;
    }
    return false;
}

bool CSSStyleValuePair::updateValueUnitBorderWidth(const CSSTokenValue& value)
{
    m_valueKind = CSSStyleValuePair::ValueKind::BorderWidthValueKind;
    if (value.equals("thick")) {
        m_value.m_borderWidth = BorderWidthValue::ThickBorderWidthValue;
    } else if (value.equals("thin")) {
        m_valueKind = CSSStyleValuePair::ValueKind::BorderWidthValueKind;
        m_value.m_borderWidth = BorderWidthValue::ThinBorderWidthValue;
    } else if (value.equals("medium")) {
        m_valueKind = CSSStyleValuePair::ValueKind::BorderWidthValueKind;
        m_value.m_borderWidth = BorderWidthValue::MediumBorderWidthValue;
    } else if (updateValueUnitLength(value, 0)) {
        return true;
    } else {
        // Math functions may go negative; the computed value is clamped.
        // https://www.w3.org/TR/css-values-4/#calc-range
        return updateValueUnitCalc(
            value, CSSStyleValuePair::CalcParserOption::LengthParser,
            CSSPropertyParser::ParserOption::AllowNegative);
    }
    return true;
}

#define UPDATE_VALUE_BORDER_WIDTH(POS, ...)                \
    bool CSSStyleValuePair::updateValueBorder##POS##Width( \
        Document* document, const CSSTokenVector& tokens)  \
    {                                                      \
        if (tokens.size() != 1) {                          \
            return false;                                  \
        }                                                  \
        return updateValueUnitBorderWidth(tokens[0]);      \
    }
GEN_FOURSIDE(UPDATE_VALUE_BORDER_WIDTH)
#undef UPDATE_VALUE_BORDER_WIDTH

bool CSSStyleValuePair::updateValueBorderBlockStartWidth(
    Document* document, const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitBorderWidth(tokens[0]);
}

bool CSSStyleValuePair::updateValueBorderBlockEndWidth(
    Document* document, const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitBorderWidth(tokens[0]);
}

bool CSSStyleValuePair::updateValueBorderInlineStartWidth(
    Document* document, const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitBorderWidth(tokens[0]);
}

bool CSSStyleValuePair::updateValueBorderInlineEndWidth(
    Document* document, const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitBorderWidth(tokens[0]);
}

bool CSSStyleValuePair::updateValueNumber(const CSSTokenVector& tokens,
                                          uint8_t option)
{
    if (tokens.size() != 1) {
        return false;
    }

    return updateValueUnitNumber(tokens[0], option);
}

bool CSSStyleValuePair::updateValueUnitNumber(const CSSTokenValue& token,
                                              uint8_t option)
{
    float f;
    m_valueKind = CSSStyleValuePair::ValueKind::Number;
    if (CSSPropertyParser::parseNumber(token.data(), token.length(), option,
                                       &f)) {
        m_value.m_floatValue = f;
        return true;
    }
    return false;
}

// Every "(" in a calculation recurses into parseCalc(). css-values-4 sets
// no nesting limit (WPT calc-parenthesis-stack.html expects at least 32),
// so past this depth the value fails to parse instead of overflowing the
// native stack.
static const unsigned kMaxCalcNestingDepth = 64;

static bool parseCalc(CSSPropertyParser& parser, CalcData* data,
                      bool isLenParser, bool isAngleParser, bool isTimeParser,
                      bool isLineheightParser, bool isNumberParser,
                      uint8_t parserOption, unsigned depth = 0)
{
    if (depth > kMaxCalcNestingDepth) {
        return false;
    }
    STARFISH_ASSERT(data != nullptr);

    // Range checking applies to the top-level result only, so the values
    // inside may be negative (css-values-4 #calc-range).
    parserOption |= CSSPropertyParser::AllowNegative;
    bool isPlus = true;
    size_t currentArgc = 1;
    // start default arguments start position
    data->addArgumentsStartPostion(0);
    while (true) {
        CalcTerm* term = new CalcTerm();
        bool isMul = false;
        bool unitParsed = false;
        // TODO : The type checking of unit needs to be reconsidered.
        // https://www.w3.org/TR/css-values-3/#calc-type-checking
        while (!parser.isEnd()) {
            parser.consumeWhitespaces();

            CSSStyleValuePair ret;
            char* pos = parser.curPos();
            parser.consumeString(CSSPropertyParser::AllowDot |
                                 CSSPropertyParser::AllowPlus |
                                 CSSPropertyParser::AllowNegative |
                                 CSSPropertyParser::AllowPercent);

            auto str = parser.parsedString();
            // CSS Values 4 #calc-type-checking: a unitless operand is a
            // number even where a bare zero could be a length or angle.
            const bool hasUnitSuffix = !str.empty() && isASCIIAlpha(str.back());
            const bool hasPercentSuffix = !str.empty() && str.back() == '%';
            CalcValue val;
            if (parser.consumeIfNext('(')) {
                CalcData* newData = new CalcData(str);
                bool negate = !isPlus;
                if (parseCalc(parser, newData, isLenParser, isAngleParser,
                              isTimeParser, isLineheightParser, isNumberParser,
                              parserOption, depth + 1)) {
                    GCVector<CalcTerm*>& nestedTerms = newData->terms();
                    if (newData->type() == CalcData::Type::kCalc &&
                        nestedTerms.size() == 1 &&
                        (*nestedTerms.begin())->values().size() == 1) {
                        // A nested calc() that folded to a single bare value
                        // (e.g. a simplified min()/max()) joins the parent
                        // summation directly instead of staying parenthesized.
                        CalcValue nested =
                            *(*nestedTerms.begin())->values().begin();
                        if (negate) {
                            if (nested.type().isNumber()) {
                                nested =
                                    CalcValue(-nested.numberValue(), false);
                            } else if (nested.type().isPercentage()) {
                                nested =
                                    CalcValue(-nested.percentageValue(), true);
                            } else if (nested.type().isLength()) {
                                CSSLength length = nested.lengthValue();
                                nested = CalcValue(
                                    CSSLength(length.kind(), -length.value()));
                            } else if (nested.type().isAngle()) {
                                CSSAngle angle = nested.angleValue();
                                nested = CalcValue(
                                    CSSAngle(angle.kind(), -angle.value()));
                            } else if (nested.type().isTime()) {
                                CSSTime time = nested.timeValue();
                                nested = CalcValue(
                                    CSSTime(time.kind(), -time.value()));
                            }
                            isPlus = true;
                        }
                        val = nested;
                    } else {
                        if (negate) {
                            newData->setSign(false);
                            isPlus = true;
                        }
                        val.setType(CalcValueType::ValueKind::kCalcData);
                        val.setValue(newData);
                    }
                } else {
                    return false;
                }
            } else if (isLenParser && (hasUnitSuffix || hasPercentSuffix) &&
                       ret.updateValueUnitLength(CSSTokenValue(str),
                                                 parserOption)) {
                if (unitParsed) {
                    return false;
                }
                unitParsed = true;
                if (isPlus) {
                    if (ret.valueKind() ==
                        CSSStyleValuePair::ValueKind::Percentage) {
                        val.setType(CalcValueType::ValueKind::kPercentage);
                        val.setValue(ret.percentageValue());
                    } else {
                        val.setType(CalcValueType::ValueKind::kLength);
                        val.setValue(ret.cssLengthValue());
                    }
                } else {
                    if (ret.valueKind() ==
                        CSSStyleValuePair::ValueKind::Percentage) {
                        val.setType(CalcValueType::ValueKind::kPercentage);
                        val.setValue(-1 * ret.percentageValue());
                    } else {
                        val.setType(CalcValueType::ValueKind::kLength);
                        val.setValue(-1 * ret.cssLengthValue());
                    }
                    isPlus = true;
                }
            } else if (isTimeParser && hasUnitSuffix &&
                       ret.updateValueUnitTime(CSSTokenValue(str),
                                               parserOption)) {
                if (unitParsed) {
                    return false;
                }
                unitParsed = true;
                val.setType(CalcValueType::ValueKind::kTime);
                if (isPlus) {
                    val.setValue(ret.timeValue());
                } else {
                    val.setValue(-1 * ret.timeValue());
                    isPlus = true;
                }
            } else if (isAngleParser && hasUnitSuffix &&
                       ret.updateValueUnitAngle(CSSTokenValue(str),
                                                parserOption)) {
                if (unitParsed) {
                    return false;
                }
                unitParsed = true;
                val.setType(CalcValueType::ValueKind::kAngle);
                if (isPlus) {
                    val.setValue(ret.angleValue());
                } else {
                    val.setValue(-1 * ret.angleValue());
                    isPlus = true;
                }
            } else if (isLineheightParser &&
                       ret.updateValueUnitLineHeight(CSSTokenValue(str))) {
                if (unitParsed) {
                    parser.swap(pos);
                    if (parser.consumeNumber()) {
                        float num = parser.parsedNumber();
                        val.setType(CalcValueType::ValueKind::kNumber);
                        if (isPlus) {
                            val.setValue(num);
                        } else {
                            val.setValue(-1 * num);
                            isPlus = true;
                        }
                    } else {
                        return false;
                    }
                }

                if (isPlus) {
                    if (ret.valueKind() ==
                        CSSStyleValuePair::ValueKind::Percentage) {
                        val.setType(CalcValueType::ValueKind::kPercentage);
                        val.setValue(ret.percentageValue());
                        unitParsed = true;
                    } else if (ret.valueKind() ==
                               CSSStyleValuePair::ValueKind::Number) {
                        val.setType(CalcValueType::ValueKind::kNumber);
                        val.setValue(ret.numberValue());
                    } else {
                        val.setType(CalcValueType::ValueKind::kLength);
                        val.setValue(ret.cssLengthValue());
                        unitParsed = true;
                    }
                } else {
                    if (ret.valueKind() ==
                        CSSStyleValuePair::ValueKind::Percentage) {
                        val.setType(CalcValueType::ValueKind::kPercentage);
                        val.setValue(-1 * ret.percentageValue());
                        unitParsed = true;
                    } else if (ret.valueKind() ==
                               CSSStyleValuePair::ValueKind::Number) {
                        val.setType(CalcValueType::ValueKind::kNumber);
                        val.setValue(-1 * ret.numberValue());
                    } else {
                        val.setType(CalcValueType::ValueKind::kLength);
                        val.setValue(-1 * ret.cssLengthValue());
                        unitParsed = true;
                    }
                    isPlus = true;
                }
            } else {
                parser.swap(pos);
                if (parser.consumeNumber()) {
                    float num = parser.parsedNumber();
                    val.setType(CalcValueType::ValueKind::kNumber);
                    if (isPlus) {
                        val.setValue(num);
                    } else {
                        val.setValue(-1 * num);
                        isPlus = true;
                    }
                } else {
                    return false;
                }
            }

            if (term->hasValue()) {
                term->appendValue(isMul, val);
            } else {
                term->appendValue(val);
            }

            parser.consumeWhitespaces();

            if (parser.consumeIfNext('*')) {
                isMul = true;
            } else if (parser.consumeIfNext('/')) {
                isMul = false;
            } else {
                break;
            }
        }

        term->combineNumberFactors();
        data->appendTerm(term);

        parser.consumeWhitespaces();

        if (parser.consumeIfNext('+')) {
            isPlus = true;
        } else if (parser.consumeIfNext('-')) {
            isPlus = false;
        } else if (data->type() != CalcData::Type::kCalc &&
                   parser.consumeIfNext(',')) {
            isPlus = true;
            currentArgc++;
            // min()/max() take any number of arguments (css-values-4
            // #comp-func); clamp() takes three.
            if (data->type() == CalcData::Type::kClamp &&
                currentArgc > data->requiredArguemntsCount()) {
                return false;
            }
            data->addArgumentsStartPostion(data->terms().size());
        } else if (parser.consumeIfNext(')')) {
            // clamp() takes exactly three arguments (css-values-4
            // #funcdef-clamp); fewer makes the whole declaration invalid.
            if (data->type() == CalcData::Type::kClamp &&
                currentArgc != data->requiredArguemntsCount()) {
                return false;
            }
            break;
        } else {
            // CSS Values 4 requires an operator or an argument separator.
            return false;
        }

        if (parser.isEnd()) {
            return false;
        }
    }

    // css-values-4 type checking: a summation mixing incompatible types
    // (e.g. <number> - <length>) is invalid at parse time.
    CalcValueType summedType = data->calcValueType();
    if (summedType.isInvalid() || summedType.isNone()) {
        return false;
    }

    // css-values-4 "Simplification": min()/max() whose arguments are all
    // comparable absolute values fold to the compared value at parse time.
    data->foldComparableArguments();
    return true;
}

bool CSSStyleValuePair::updateValueUnitCalc(const CSSTokenValue& token,
                                            uint8_t calcParserOption,
                                            uint8_t parserOption)
{
    const bool allowsNumberResult = calcParserOption == LengthOrNumberParser;
    const bool isLenParser =
        calcParserOption == LengthParser || allowsNumberResult;
    bool isAngleParser =
        (calcParserOption == CSSStyleValuePair::CalcParserOption::AngleParser);
    bool isTimeParser =
        (calcParserOption == CSSStyleValuePair::CalcParserOption::TimeParser);
    bool isLineheightParser =
        (calcParserOption ==
         CSSStyleValuePair::CalcParserOption::LineheightParser);
    bool isNumberParser =
        (calcParserOption == CSSStyleValuePair::CalcParserOption::NumberParser);

    CSSPropertyParser parser((char*)token.data());

    parser.consumeString(0);
    const char* calcHeader = "calc";
    CSSTokenValue name = parser.parsedString();
    if (name == calcHeader || name == "max" || name == "min" ||
        name == "clamp") {
        if (!parser.consumeIfNext('(')) {
            return false;
        }
        // "calc(", "min(", "max(" or "clamp(".
        size_t headerSize = parser.curPos() - token.data();

        CalcData* data = new CalcData(name);
        bool result =
            parseCalc(parser, data, isLenParser, isAngleParser, isTimeParser,
                      isLineheightParser, isNumberParser, parserOption);
        if (result && parser.isEnd()) {
            if (isLenParser || isTimeParser || isAngleParser) {
                CalcValueType type = data->calcValueType();
                if ((isLenParser && !type.isLength() &&
                     !(type.isNumber() && allowsNumberResult) &&
                     !(type.isPercentage() &&
                       (parserOption & CSSPropertyParser::AllowPercent))) ||
                    (isTimeParser && !type.isTime()) ||
                    (isAngleParser && !type.isAngle())) {
                    return false;
                }
            }
            if (!(parserOption & CSSPropertyParser::AllowNegative)) {
                data->setNonNegative();
            }
            m_valueKind = CSSStyleValuePair::ValueKind::CalcValueKind;
            m_value = data;
            return true;
        }

        // The arguments alone are checked for var() references, without the
        // function header and the closing ")".
        if (token.size() <= headerSize || token.back() != ')') {
            return false;
        }
        CSSTokenVector tokens;
        CSSStyleDeclaration::tokenizeCSSValue(tokens,
                                              token.c_str() + headerSize,
                                              token.size() - (headerSize + 1));
        if (updateValueVarReferences(tokens)) {
            m_valueKind = CSSStyleValuePair::ValueKind::VarFunctionValueKind;
            m_temporaryValueKind = CSSStyleValuePair::ValueKind::CalcValueKind;
            m_value = String::fromUTF8(token.c_str(), token.size());
            return true;
        }
    }

    return false;
}

bool CSSStyleValuePair::updateValueUnitLength(const CSSTokenValue& token,
                                              uint8_t option)
{
    bool allowAuto = (option & CSSPropertyParser::ParserOption::AllowAuto);
    bool allowNone = (option & CSSPropertyParser::ParserOption::AllowNone);

    if (allowAuto) {
        if (token.equals("auto")) {
            m_valueKind = CSSStyleValuePair::ValueKind::Auto;
            return true;
        }
    }

    if (allowNone) {
        if (token.equals("none")) {
            m_valueKind = CSSStyleValuePair::ValueKind::None;
            return true;
        }
    }

    return CSSPropertyParser::parseLength(token.data(), option, this);
}

bool CSSStyleValuePair::updateValueUnitLengthOrCalc(
    const CSSTokenValue& token, uint8_t option,
    CalcParserOption calcParserOption)
{
    if (updateValueUnitLength(token, option)) {
        return true;
    } else {
        option = option & ~CSSPropertyParser::ParserOption::AllowAuto;
        option = option & ~CSSPropertyParser::ParserOption::AllowNone;
        option = option & ~CSSPropertyParser::ParserOption::AllowWithoutUnit;

        return updateValueUnitCalc(token, calcParserOption, option);
    }
}

bool CSSStyleValuePair::updateValueLength(const CSSTokenVector& tokens,
                                          uint8_t option)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitLengthOrCalc(tokens[0], option);
}

bool CSSStyleValuePair::updateValueUnitTime(const CSSTokenValue& token,
                                            uint8_t option)
{
    return CSSPropertyParser::parseTime(token.data(), option, this);
}

bool CSSStyleValuePair::updateValueUnitTimeOrCalc(const CSSTokenValue& token,
                                                  uint8_t option)
{
    if (updateValueUnitTime(token, option)) {
        return true;
    } else {
        return updateValueUnitCalc(
            token, CSSStyleValuePair::CalcParserOption::TimeParser, option);
    }
}

bool CSSStyleValuePair::updateValueTime(const CSSTokenVector& tokens,
                                        uint8_t option)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitTimeOrCalc(tokens[0], option);
}

bool CSSStyleValuePair::updateValueUnitAngle(const CSSTokenValue& token,
                                             uint8_t option)
{
    return CSSPropertyParser::parseAngle(token.data(), option, this);
}

bool CSSStyleValuePair::updateValueUnitAngleOrCalc(const CSSTokenValue& token,
                                                   uint8_t option)
{
    if (updateValueUnitAngle(token, option)) {
        return true;
    } else {
        return updateValueUnitCalc(
            token, CSSStyleValuePair::CalcParserOption::AngleParser, option);
    }
}

bool CSSStyleValuePair::updateValueAngle(const CSSTokenVector& tokens,
                                         uint8_t option)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitAngleOrCalc(tokens[0], option);
}

bool CSSStyleValuePair::updateValueBorderImageOutset(
    Document* document, const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    return updateValueUnitBorderImageOutset(tokens);
}

bool CSSStyleValuePair::updateValueUnitBorderImageOutset(
    const CSSTokenVector& tokens)
{
    // [ <length> | <number>]{1,4}
    size_t size = tokens.size();
    if (size < 1 || size > 4) {
        return false;
    }

    m_valueKind = CSSStyleValuePair::ValueKind::ValueListKind;
    ValueList* values = new ValueList(Separator::SpaceSeparator);

    float result = 0.f;
    for (unsigned int i = 0; i < size; i++) {
        CSSTokenValue value = tokens[i];
        if (CSSPropertyParser::parseNumber(value.data(), value.length(), 0,
                                           &result)) {
            values->push_back(CSSStyleValuePair(
                CSSStyleValuePair::ValueKind::Number, (float)result));
        } else {
            CSSStyleValuePair ret;
            if (!ret.updateValueUnitLengthOrCalc(value, 0,
                                                 LengthOrNumberParser)) {
                return false;
            }
            values->push_back(ret);
        }
    }
    m_value.m_multiValue = values;

    return true;
}

bool CSSStyleValuePair::updateValueBorderImageWidth(
    Document* document, const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    return updateValueUnitBorderImageWidth(tokens);
}
bool CSSStyleValuePair::updateValueUnitBorderImageWidth(
    const CSSTokenVector& tokens)
{
    // [ <length-percentage> | <number> | auto ]{1,4}
    size_t size = tokens.size();
    if (size < 1 || size > 4) {
        return false;
    }

    m_valueKind = CSSStyleValuePair::ValueKind::ValueListKind;
    ValueList* values = new ValueList(Separator::SpaceSeparator);

    float result = 0.f;
    for (unsigned int i = 0; i < size; i++) {
        CSSTokenValue value = tokens[i];
        if (CSSPropertyParser::parseNumber(value.data(), value.length(), 0,
                                           &result)) {
            values->push_back(CSSStyleValuePair(
                CSSStyleValuePair::ValueKind::Number, (float)result));
        } else {
            CSSStyleValuePair ret;
            if (!ret.updateValueUnitLengthOrCalc(
                    value,
                    CSSPropertyParser::AllowPercent |
                        CSSPropertyParser::AllowAuto,
                    LengthOrNumberParser)) {
                return false;
            }
            values->push_back(ret);
        }
    }
    m_value.m_multiValue = values;

    return true;
}

bool CSSStyleValuePair::updateValueUnitPositionX(const CSSTokenValue& value)
{
    m_valueKind = CSSStyleValuePair::ValueKind::SideValueKind;
    if (value.equals("left")) {
        m_value.m_side = SideValue::LeftSideValue;
    } else if (value.equals("right")) {
        m_value.m_side = SideValue::RightSideValue;
    } else if (value.equals("center")) {
        m_value.m_side = SideValue::CenterSideValue;
    } else if (updateValueUnitLengthOrCalc(
                   value, CSSPropertyParser::AllowNegative |
                              CSSPropertyParser::AllowPercent)) {
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueUnitPositionY(const CSSTokenValue& value)
{
    m_valueKind = CSSStyleValuePair::ValueKind::SideValueKind;
    if (value.equals("top")) {
        m_value.m_side = SideValue::TopSideValue;
    } else if (value.equals("bottom")) {
        m_value.m_side = SideValue::BottomSideValue;
    } else if (value.equals("center")) {
        m_value.m_side = SideValue::CenterSideValue;
    } else if (updateValueUnitLengthOrCalc(
                   value, CSSPropertyParser::AllowNegative |
                              CSSPropertyParser::AllowPercent)) {
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueBackgroundPositionX(
    Document* document, const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitPositionX(tokens[0]);
}

bool CSSStyleValuePair::updateValueBackgroundPositionY(
    Document* document, const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitPositionY(tokens[0]);
}

bool CSSStyleValuePair::updateValueUnitBackgroundAttachment(
    const CSSTokenValue& value)
{
    m_valueKind = CSSStyleValuePair::ValueKind::BackgroundAttachmentValueKind;
    if (value.equals("scroll")) {
        m_value.m_backgroundAttachment =
            BackgroundAttachmentValue::ScrollBackgroundAttachmentValue;
    } else if (value.equals("fixed")) {
        m_value.m_backgroundAttachment =
            BackgroundAttachmentValue::FixedBackgroundAttachmentValue;
    } else if (value.equals("local")) {
        m_value.m_backgroundAttachment =
            BackgroundAttachmentValue::LocalBackgroundAttachmentValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueBackgroundAttachment(
    Document* document, const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    return updateValueBackgroundAttachment(tokens, true);
}

bool CSSStyleValuePair::updateValueBackgroundAttachment(
    const CSSTokenVector& tokens, bool allowComma)
{
    size_t len = 0;
    m_valueKind = CSSStyleValuePair::ValueKind::ValueListKind;
    setValueList(new ValueList(Separator::CommaSeparator));

    for (unsigned int i = 0; i < tokens.size(); i++) {
        const CSSTokenValue& value = tokens[i];
        if (value.equals(",")) {
            if (!allowComma || i == 0 || i == tokens.size() - 1)
                return false;
        } else if (i == tokens.size() - 1) {
            len++;
            i++;
        } else {
            len++;
            continue;
        }

        CSSStyleValuePair ret;
        if (len == 1) {
            if (!ret.updateValueUnitBackgroundAttachment(tokens[i - 1])) {
                return false;
            }
        } else {
            return false;
        }
        len = 0;
        multiValue()->push_back(ret);
    }

    return true;
}

bool CSSStyleValuePair::updateValueUnitBox(const CSSTokenValue& value,
                                           bool allowText)
{
    m_valueKind = CSSStyleValuePair::ValueKind::BoxValueKind;
    if (value.equals("border-box")) {
        m_value.m_box = BoxValue::BorderBoxBoxValue;
    } else if (value.equals("padding-box")) {
        m_value.m_box = BoxValue::PaddingBoxBoxValue;
    } else if (value.equals("content-box")) {
        m_value.m_box = BoxValue::ContentBoxBoxValue;
    } else if (allowText && value.equals("text")) {
        m_value.m_box = BoxValue::TextBoxValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueBackgroundClip(Document* document,
                                                  const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    return updateValueBox(tokens, true, true);
}

bool CSSStyleValuePair::updateValueBackgroundOrigin(
    Document* document, const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    return updateValueBox(tokens, true, false);
}

bool CSSStyleValuePair::updateValueBox(const CSSTokenVector& tokens,
                                       bool allowComma, bool allowText)
{
    size_t len = 0;
    m_valueKind = CSSStyleValuePair::ValueKind::ValueListKind;
    setValueList(new ValueList(Separator::CommaSeparator));

    for (unsigned int i = 0; i < tokens.size(); i++) {
        const CSSTokenValue& value = tokens[i];
        if (value.equals(",")) {
            if (!allowComma || i == 0 || i == tokens.size() - 1)
                return false;
        } else if (i == tokens.size() - 1) {
            len++;
            i++;
        } else {
            len++;
            continue;
        }
        CSSStyleValuePair ret;
        if (len == 1) {
            if (!ret.updateValueUnitBox(tokens[i - 1], allowText)) {
                return false;
            }
        } else {
            return false;
        }
        len = 0;
        multiValue()->push_back(ret);
    }

    return true;
}

bool CSSStyleValuePair::updateValueBackgroundSize(Document* document,
                                                  const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    return updateValueBackgroundSize(tokens, true);
}

bool CSSStyleValuePair::updateValueBackgroundSize(const CSSTokenVector& tokens,
                                                  bool allowComma)
{
    // [<bg-size> = [ <length-percentage [0,∞]> | auto ]{1,2} | cover | contain.
    size_t len = 0;
    m_valueKind = CSSStyleValuePair::ValueKind::ValueListKind;
    setValueList(new ValueList(Separator::CommaSeparator));

    for (unsigned int i = 0; i < tokens.size(); i++) {
        const CSSTokenValue& value = tokens[i];
        if (value.equals(",")) {
            if (!allowComma || i == 0 || i == tokens.size() - 1)
                return false;
        } else if (i == tokens.size() - 1) {
            len++;
            i++;
        } else {
            len++;
            continue;
        }

        uint8_t option =
            CSSPropertyParser::AllowPercent | CSSPropertyParser::AllowAuto;
        CSSStyleValuePair ret;
        if (len == 1) {
            if (value.equals("cover")) {
                ret.setBackgroundSizeValue(
                    BackgroundSizeValue::CoverBackgroundSizeValue);
            } else if (value.equals("contain")) {
                ret.setBackgroundSizeValue(
                    BackgroundSizeValue::ContainBackgroundSizeValue);
            } else {
                ret.setValueList(new ValueList(Separator::SpaceSeparator));
                CSSStyleValuePair r;
                if (!r.updateValueUnitLengthOrCalc(tokens[i - 1], option)) {
                    return false;
                }
                ret.multiValue()->push_back(r);
                // css-backgrounds-3: a single value leaves the height
                // `auto`, and it serializes with it unless both are auto.
                if (r.valueKind() != CSSStyleValuePair::ValueKind::Auto) {
                    CSSStyleValuePair autoValue;
                    autoValue.setValueKind(CSSStyleValuePair::ValueKind::Auto);
                    ret.multiValue()->push_back(autoValue);
                }
            }
        } else if (len == 2) {
            ret.setValueList(new ValueList(Separator::SpaceSeparator));
            CSSStyleValuePair r1, r2;
            if (!r1.updateValueUnitLengthOrCalc(tokens[i - 2], option) ||
                !r2.updateValueUnitLengthOrCalc(tokens[i - 1], option)) {
                return false;
            }
            ret.multiValue()->push_back(r1);
            // `auto auto` is the same value as `auto`.
            if (r1.valueKind() != CSSStyleValuePair::ValueKind::Auto ||
                r2.valueKind() != CSSStyleValuePair::ValueKind::Auto) {
                ret.multiValue()->push_back(r2);
            }
        } else {
            return false;
        }
        len = 0;
        multiValue()->push_back(ret);
    }

    return true;
}

bool CSSStyleValuePair::updateValueBorderImageSlice(
    Document* document, const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    return updateValueUnitBorderImageSlice(tokens);
}

bool CSSStyleValuePair::updateValueUnitBorderImageSlice(
    const CSSTokenVector& tokens)
{
    // [<number> | <percentage>]{1,4} && fill?
    size_t size = tokens.size();
    if (size < 1 || size > 5) {
        return false;
    }

    // `fill` may come before or after the numbers; it serializes last.
    CSSStyleValuePair fill;
    bool isFill = false;
    size_t first = 0;
    if (tokens[size - 1].equals("fill")) {
        isFill = true;
        size--;
    } else if (tokens[0].equals("fill")) {
        isFill = true;
        first = 1;
    }
    if (isFill) {
        fill.setKeywordValue(String::fromUTF8("fill"));
    }
    if (size - first < 1 || size - first > 4) {
        return false;
    }

    m_valueKind = CSSStyleValuePair::ValueKind::ValueListKind;
    ValueList* values = new ValueList(Separator::SpaceSeparator);

    float result = 0.f;
    for (size_t i = first; i < size; i++) {
        CSSTokenValue value = tokens[i];
        if (value.equals("fill")) {
            return false;
        } else if (CSSPropertyParser::parseNumber(value.data(), value.length(),
                                                  0, &result)) {
            values->push_back(CSSStyleValuePair(
                CSSStyleValuePair::ValueKind::Number, (float)result));
        } else {
            CSSStyleValuePair ret;
            if (!ret.updateValueUnitLengthOrCalc(
                    value, CSSPropertyParser::AllowPercent)) {
                return false;
            }
            if (ret.valueKind() != CSSStyleValuePair::ValueKind::Percentage) {
                return false;
            }
            values->push_back(ret);
        }
    }

    if (isFill) {
        values->push_back(fill);
    }

    m_value.m_multiValue = values;

    return true;
}

bool CSSStyleValuePair::updateValueFontSize(Document* document,
                                            const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitFontSize(tokens[0]);
}

bool CSSStyleValuePair::updateValueUnitFontSize(const CSSTokenValue& value)
{
    // absolute-size | relative-size | length | percentage | inherit // initial
    // value -> medium
    //        O      |       O       |   O    |    O       |    O
    m_valueKind = CSSStyleValuePair::ValueKind::FontSizeValueKind;
    if (value.equals("xx-small")) {
        m_value.m_fontSize = FontSizeValue::XXSmallFontSizeValue;
    } else if (value.equals("x-small")) {
        m_value.m_fontSize = FontSizeValue::XSmallFontSizeValue;
    } else if (value.equals("small")) {
        m_value.m_fontSize = FontSizeValue::SmallFontSizeValue;
    } else if (value.equals("medium")) {
        m_value.m_fontSize = FontSizeValue::MediumFontSizeValue;
    } else if (value.equals("large")) {
        m_value.m_fontSize = FontSizeValue::LargeFontSizeValue;
    } else if (value.equals("x-large")) {
        m_value.m_fontSize = FontSizeValue::XLargeFontSizeValue;
    } else if (value.equals("xx-large")) {
        m_value.m_fontSize = FontSizeValue::XXLargeFontSizeValue;
    } else if (value.equals("xxx-large") || value.equals("-webkit-xxx-large")) {
        m_value.m_fontSize = FontSizeValue::XXXLargeFontSizeValue;
    } else if (value.equals("larger")) {
        m_value.m_fontSize = FontSizeValue::LargerFontSizeValue;
    } else if (value.equals("smaller")) {
        m_value.m_fontSize = FontSizeValue::SmallerFontSizeValue;
    } else {
        return updateValueUnitLengthOrCalc(value,
                                           CSSPropertyParser::AllowPercent);
    }
    return true;
}

bool CSSStyleValuePair::updateValueLineHeight(Document* document,
                                              const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitLineHeight(tokens[0]);
}

bool CSSStyleValuePair::updateValueLineClamp(Document* document,
                                             const CSSTokenVector& tokens)
{
    // https://www.w3.org/TR/css-overflow-3/#propdef-line-clamp
    // TODO : When the above specifications are confirmed, please complete the
    // implementation of line-clamp.
    // none | <integer [1,∞]>
    if (tokens.size() != 1) {
        return false;
    }
    if (tokens[0].equals("none")) {
        m_valueKind = CSSStyleValuePair::ValueKind::None;
        return true;
    }
    // Digits only, so a fraction or an exponent is not an <integer>. A value
    // past the representable range is clamped, not wrapped.
    const CSSTokenValue& token = tokens[0];
    size_t pos = token.length() && token[0] == '+' ? 1 : 0;
    if (pos == token.length()) {
        return false;
    }
    int64_t lines = 0;
    for (; pos < token.length(); pos++) {
        if (!isdigit(static_cast<unsigned char>(token[pos]))) {
            return false;
        }
        lines = std::min<int64_t>(lines * 10 + (token[pos] - '0'), int64_t(1)
                                                                       << 30);
    }
    if (lines < 1) {
        return false;
    }
    m_valueKind = CSSStyleValuePair::ValueKind::Number;
    m_value.m_floatValue = lines;
    return true;
}

bool CSSStyleValuePair::updateValueUnitLineHeight(const CSSTokenValue& value)
{
    // <normal> | number | length | percentage | inherit
    float result = 0.f;
    if (value.equals("normal")) {
        m_valueKind = CSSStyleValuePair::ValueKind::Normal;
        return true;
    } else if (CSSPropertyParser::parseNumber(value.data(), value.length(), 0,
                                              &result)) {
        m_valueKind = CSSStyleValuePair::ValueKind::Number;
        m_value.m_floatValue = result;
        return true;
    } else {
        uint8_t option = CSSPropertyParser::AllowPercent;
        if (updateValueUnitLength(value, option)) {
            return true;
        } else {
            option = option | CSSPropertyParser::ParserOption::AllowWithoutUnit;
            return updateValueUnitCalc(
                value, CSSStyleValuePair::CalcParserOption::LineheightParser,
                option);
        }
    }
}

bool CSSStyleValuePair::updateValueUnitGap(const CSSTokenValue& value)
{
    if (value.equals("normal")) {
        m_valueKind = CSSStyleValuePair::ValueKind::Normal;
        return true;
    }
    return updateValueUnitLengthOrCalc(CSSTokenValue(value),
                                       CSSPropertyParser::AllowPercent);
}

#define UPDATE_VALUE_PADDING(POS, ...)                                     \
    bool CSSStyleValuePair::updateValuePadding##POS(                       \
        Document* document, const CSSTokenVector& tokens)                  \
    {                                                                      \
        return updateValueLength(tokens, CSSPropertyParser::AllowPercent); \
    }
GEN_FOURSIDE(UPDATE_VALUE_PADDING)
#undef UPDATE_VALUE_PADDING

bool CSSStyleValuePair::updateValuePaddingBlockStart(
    Document* document, const CSSTokenVector& tokens)
{
    return updateValueLength(tokens, CSSPropertyParser::AllowPercent);
}

bool CSSStyleValuePair::updateValuePaddingBlockEnd(Document* document,
                                                   const CSSTokenVector& tokens)
{
    return updateValueLength(tokens, CSSPropertyParser::AllowPercent);
}

bool CSSStyleValuePair::updateValuePaddingInlineEnd(
    Document* document, const CSSTokenVector& tokens)
{
    return updateValueLength(tokens, CSSPropertyParser::AllowPercent);
}

bool CSSStyleValuePair::updateValuePaddingInlineStart(
    Document* document, const CSSTokenVector& tokens)
{
    return updateValueLength(tokens, CSSPropertyParser::AllowPercent);
}

#define UPDATE_VALUE_SIDE(POS, ...)                                            \
    bool CSSStyleValuePair::updateValue##POS(Document* document,               \
                                             const CSSTokenVector& tokens)     \
    {                                                                          \
        return updateValueLength(tokens, CSSPropertyParser::AllowNegative |    \
                                             CSSPropertyParser::AllowPercent | \
                                             CSSPropertyParser::AllowAuto);    \
    }
GEN_FOURSIDE(UPDATE_VALUE_SIDE)
UPDATE_VALUE_SIDE(InsetBlockStart)
UPDATE_VALUE_SIDE(InsetBlockEnd)
UPDATE_VALUE_SIDE(InsetInlineStart)
UPDATE_VALUE_SIDE(InsetInlineEnd)
#undef UPDATE_VALUE_SIDE

#define UPDATE_VALUE_MARGIN(POS, ...)                                          \
    bool CSSStyleValuePair::updateValueMargin##POS(                            \
        Document* document, const CSSTokenVector& tokens)                      \
    {                                                                          \
        return updateValueLength(tokens, CSSPropertyParser::AllowNegative |    \
                                             CSSPropertyParser::AllowPercent | \
                                             CSSPropertyParser::AllowAuto);    \
    }
GEN_FOURSIDE(UPDATE_VALUE_MARGIN)
#undef UPDATE_VALUE_MARGIN

bool CSSStyleValuePair::updateValueMarginBlockStart(
    Document* document, const CSSTokenVector& tokens)
{
    return updateValueLength(tokens, CSSPropertyParser::AllowNegative |
                                         CSSPropertyParser::AllowPercent |
                                         CSSPropertyParser::AllowAuto);
}

bool CSSStyleValuePair::updateValueMarginBlockEnd(Document* document,
                                                  const CSSTokenVector& tokens)
{
    return updateValueLength(tokens, CSSPropertyParser::AllowNegative |
                                         CSSPropertyParser::AllowPercent |
                                         CSSPropertyParser::AllowAuto);
}

bool CSSStyleValuePair::updateValueMarginInlineEnd(Document* document,
                                                   const CSSTokenVector& tokens)
{
    return updateValueLength(tokens, CSSPropertyParser::AllowNegative |
                                         CSSPropertyParser::AllowPercent |
                                         CSSPropertyParser::AllowAuto);
}

bool CSSStyleValuePair::updateValueMarginInlineStart(
    Document* document, const CSSTokenVector& tokens)
{
    return updateValueLength(tokens, CSSPropertyParser::AllowNegative |
                                         CSSPropertyParser::AllowPercent |
                                         CSSPropertyParser::AllowAuto);
}

bool CSSStyleValuePair::updateValueWidthHeightKeyword(
    const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitWidthHeightKeyword(tokens[0]);
}

bool CSSStyleValuePair::updateValueUnitWidthHeightKeyword(
    const CSSTokenValue& value)
{
    if (value.equals("available")) {
        m_value.m_widthHeightKeywordValue =
            WidthHeightKeywordValue::AvailableValue;
    } else if (value.equals("min-content")) {
        m_value.m_widthHeightKeywordValue =
            WidthHeightKeywordValue::MinContentValue;
    } else if (value.equals("max-content")) {
        m_value.m_widthHeightKeywordValue =
            WidthHeightKeywordValue::MaxContentValue;
    } else if (value.equals("fit-content")) {
        m_value.m_widthHeightKeywordValue =
            WidthHeightKeywordValue::FitContentValue;
    } else {
        return false;
    }
    m_valueKind = CSSStyleValuePair::ValueKind::WidthHeightKeywordValueKind;
    return true;
}

bool CSSStyleValuePair::updateValueWidth(Document* document,
                                         const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    uint8_t options =
        CSSPropertyParser::AllowPercent | CSSPropertyParser::AllowAuto;
    if (document->inQuirksMode()) {
        options |= CSSPropertyParser::AllowWithoutUnit;
    }
    return updateValueWidthHeightKeyword(tokens) ||
           updateValueLength(tokens, options);
}

bool CSSStyleValuePair::updateValueMaxWidth(Document* document,
                                            const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    return updateValueWidthHeightKeyword(tokens) ||
           updateValueLength(tokens, CSSPropertyParser::AllowPercent |
                                         CSSPropertyParser::AllowNone);
}

bool CSSStyleValuePair::updateValueMinWidth(Document* document,
                                            const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    return updateValueWidthHeightKeyword(tokens) ||
           updateValueLength(tokens, CSSPropertyParser::AllowPercent |
                                         CSSPropertyParser::AllowAuto);
}

// css-logical-1 #dimension-properties: with 'writing-mode' unsupported the
// block axis is vertical (horizontal-tb), so the logical sizing properties
// resolve to their physical counterparts.
bool CSSStyleValuePair::updateValueInlineSize(Document* document,
                                              const CSSTokenVector& tokens)
{
    return updateValueWidth(document, tokens);
}

bool CSSStyleValuePair::updateValueBlockSize(Document* document,
                                             const CSSTokenVector& tokens)
{
    return updateValueHeight(document, tokens);
}

bool CSSStyleValuePair::updateValueMinInlineSize(Document* document,
                                                 const CSSTokenVector& tokens)
{
    return updateValueMinWidth(document, tokens);
}

bool CSSStyleValuePair::updateValueMinBlockSize(Document* document,
                                                const CSSTokenVector& tokens)
{
    return updateValueMinHeight(document, tokens);
}

bool CSSStyleValuePair::updateValueMaxInlineSize(Document* document,
                                                 const CSSTokenVector& tokens)
{
    return updateValueMaxWidth(document, tokens);
}

bool CSSStyleValuePair::updateValueMaxBlockSize(Document* document,
                                                const CSSTokenVector& tokens)
{
    return updateValueMaxHeight(document, tokens);
}

bool CSSStyleValuePair::updateValueHeight(Document* document,
                                          const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    uint8_t options =
        CSSPropertyParser::AllowPercent | CSSPropertyParser::AllowAuto;
    if (document->inQuirksMode()) {
        options |= CSSPropertyParser::AllowWithoutUnit;
    }
    return updateValueWidthHeightKeyword(tokens) ||
           updateValueLength(tokens, options);
}

bool CSSStyleValuePair::updateValueMaxHeight(Document* document,
                                             const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    return updateValueWidthHeightKeyword(tokens) ||
           updateValueLength(tokens, CSSPropertyParser::AllowPercent |
                                         CSSPropertyParser::AllowNone);
}

bool CSSStyleValuePair::updateValueMinHeight(Document* document,
                                             const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    return updateValueWidthHeightKeyword(tokens) ||
           updateValueLength(tokens, CSSPropertyParser::AllowPercent |
                                         CSSPropertyParser::AllowAuto);
}

bool CSSStyleValuePair::updateValueVerticalAlign(Document* document,
                                                 const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    if (value.equals("baseline")) {
        m_valueKind = CSSStyleValuePair::ValueKind::VerticalAlignValueKind;
        m_value.m_verticalAlign = VerticalAlignValue::BaselineVAlignValue;
    } else if (value.equals("sub")) {
        m_valueKind = CSSStyleValuePair::ValueKind::VerticalAlignValueKind;
        m_value.m_verticalAlign = VerticalAlignValue::SubVAlignValue;
    } else if (value.equals("super")) {
        m_valueKind = CSSStyleValuePair::ValueKind::VerticalAlignValueKind;
        m_value.m_verticalAlign = VerticalAlignValue::SuperVAlignValue;
    } else if (value.equals("top")) {
        m_valueKind = CSSStyleValuePair::ValueKind::VerticalAlignValueKind;
        m_value.m_verticalAlign = VerticalAlignValue::TopVAlignValue;
    } else if (value.equals("text-top")) {
        m_valueKind = CSSStyleValuePair::ValueKind::VerticalAlignValueKind;
        m_value.m_verticalAlign = VerticalAlignValue::TextTopVAlignValue;
    } else if (value.equals("middle")) {
        m_valueKind = CSSStyleValuePair::ValueKind::VerticalAlignValueKind;
        m_value.m_verticalAlign = VerticalAlignValue::MiddleVAlignValue;
    } else if (value.equals("bottom")) {
        m_valueKind = CSSStyleValuePair::ValueKind::VerticalAlignValueKind;
        m_value.m_verticalAlign = VerticalAlignValue::BottomVAlignValue;
    } else if (value.equals("text-bottom")) {
        m_valueKind = CSSStyleValuePair::ValueKind::VerticalAlignValueKind;
        m_value.m_verticalAlign = VerticalAlignValue::TextBottomVAlignValue;
    } else {
        return updateValueUnitLengthOrCalc(value,
                                           CSSPropertyParser::AllowNegative |
                                               CSSPropertyParser::AllowPercent);
    }
    return true;
}

// <top>, <right>, <bottom> and <left> are each <length> | auto
// (css-masking-1 #clip-property).
static bool parseRectFunctionPart(const CSSTokenValue& s, Length* ret)
{
    auto ss = s.trim();
    if (ss.equals("auto")) {
        *ret = Length();
        return true;
    }
    CSSPropertyParser parser((char*)ss.data(), ss.length());

    bool hasPoint = false;
    parser.consumeWhitespaces();
    if (!parser.consumeNumber(&hasPoint)) {
        // Not a plain length: a math function that resolves to a length.
        CSSStyleValuePair calc;
        // A var() inside is not a calculation yet: reject it here so the
        // whole value takes the substitution path and is parsed again.
        if (!calc.updateValueUnitCalc(
                ss, CSSStyleValuePair::CalcParserOption::LengthParser,
                CSSPropertyParser::AllowNegative) ||
            calc.hasUnresolvedVarReference() ||
            !calc.calcValue()->calcValueType().isLength()) {
            return false;
        }
        *ret = Length(calc.calcValue());
        return true;
    }

    float number = parser.parsedNumber();

    parser.consumeString(CSSPropertyParser::AllowWithoutUnit);

    String* str = parser.parsedStringToGCString();

    // Percentages are not lengths here, so nothing may follow the unit.
    if (!parser.isEnd() ||
        (str->length() != 0 && !CSSPropertyParser::isLengthUnit(str))) {
        return false;
    }

    *ret = CSSLength(str, number).toLength();
    return true;
}

bool CSSStyleValuePair::updateValueClip(Document* document,
                                        const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    // https://www.w3.org/TR/css-masking-1/#clip-property
    if (tokens.size() != 1)
        return false;

    CSSTokenValue str = tokens[0];

    if (str.equals("auto")) {
        m_valueKind = CSSStyleValuePair::ValueKind::Auto;
    } else {
        // rect
        bool maybeRect = str.startsWith("rect(");

        if (!maybeRect)
            return false;

        size_t s1 = str.indexOf('(');
        size_t s2 = str.length() - 1;

        if (s1 == SIZE_MAX || str[s2] != ')' || s1 >= s2) {
            return false;
        }

        CSSTokenValue sub = str.substring(s1 + 1, s2 - s1 - 1);

        // Split outside nested parentheses, so that an edge may be a math
        // function with its own commas and spaces.
        auto splitTopLevel = [&sub](char separator,
                                    std::vector<CSSTokenValue>& parts) {
            int depth = 0;
            size_t start = 0;
            for (size_t i = 0; i < sub.length(); i++) {
                char c = sub[i];
                if (c == '(') {
                    depth++;
                } else if (c == ')') {
                    depth--;
                } else if (c == separator && depth == 0) {
                    if (separator != ' ' || i > start) {
                        parts.push_back(sub.substring(start, i - start));
                    }
                    start = i + 1;
                }
            }
            if (separator != ' ' || sub.length() > start) {
                parts.push_back(sub.substring(start, sub.length() - start));
            }
        };

        std::vector<CSSTokenValue> v;
        splitTopLevel(',', v);

        size_t size = v.size();

        // The edges are separated either by commas or, in the legacy
        // syntax, by spaces; the two are not mixed.
        if (size == 1) {
            v.clear();
            splitTopLevel(' ', v);
            size = v.size();
        }
        if (size != 4) {
            return false;
        }

        ::Starfish::Length edges[4];
        for (size_t i = 0; i < size; i++) {
            if (!parseRectFunctionPart(v[i], &edges[i])) {
                return false;
            }
        }

        setClipData(new RectData(edges[0], edges[1], edges[2], edges[3]));
    }

    return true;
}

bool CSSStyleValuePair::updateValueClipPath(Document* document,
                                            const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);
    if (tokens.size() == 1 && CSSPropertyParser::parseUrl(
                                  tokens[0].data(), tokens[0].length(), this)) {
        return true;
    }
    if (tokens.size() == 1 && tokens[0].equals("none")) {
        setValueKind(ValueKind::None);
        return true;
    }
    ClipPathShape* shape = ClipPathShape::parse(tokens);
    if (!shape) {
        return false;
    }
    setClipPathShape(shape);
    return true;
}

static bool parseMinMax(CSSTokenValue& token, GridLength& min, GridLength& max)
{
    CSSPropertyParser parser(const_cast<char*>(token.c_str()), token.length());
    parser.consumeString(0);
    parser.consumeIfNext('(');

    bool hasPoint = false;
    if (!parser.consumeNumber(&hasPoint)) {
        return false;
    }

    float number = parser.parsedNumber();
    parser.consumeString(CSSPropertyParser::AllowWithoutUnit |
                         CSSPropertyParser::AllowPercent);
    const auto& str1 = parser.parsedString();
    if (str1.length() != 0 && (!CSSPropertyParser::isLengthUnit(str1) &&
                               !(str1 == "fr") && !(str1 == "%"))) {
        return false;
    }

    // TODO : Add the GridLine, GridArea and Repeat
    // Create GridTrack and push back into vector.
    if (str1 == "fr") {
        return false;
    } else if (CSSPropertyParser::isLengthUnit(str1)) {
        min = CSSLength(str1, number).toLength();
    } else {
        if (number == 0) {
            min = CSSLength("px", 0).toLength();
        } else {
            return false;
        }
    }

    parser.consumeWhitespaces();
    if (!parser.consumeIfNext(',')) {
        return false;
    }
    parser.consumeWhitespaces();

    hasPoint = false;
    if (!parser.consumeNumber(&hasPoint)) {
        return false;
    }

    number = parser.parsedNumber();
    parser.consumeString(CSSPropertyParser::AllowWithoutUnit |
                         CSSPropertyParser::AllowPercent);
    const auto& str2 = parser.parsedString();
    if (str2.length() != 0 && (!CSSPropertyParser::isLengthUnit(str2) &&
                               !(str2 == "fr") && !(str2 == "%"))) {
        return false;
    }

    // TODO : Add the GridLine, GridArea and Repeat
    // Create GridTrack and push back into vector.
    if (str2 == "fr") {
        max = number;
    } else if (CSSPropertyParser::isLengthUnit(str2)) {
        max = CSSLength(str2, number).toLength();
    } else {
        if (number == 0) {
            max = CSSLength("px", 0).toLength();
        } else {
            return false;
        }
    }

    parser.consumeWhitespaces();
    if (!parser.consumeIfNext(')')) {
        return false;
    }

    return true;
}

static bool parseRepeat(CSSTokenValue& str, GCVector<GridTrackSize*>* v)
{
    // https://drafts.csswg.org/css-grid/#track-sizing
    Optional<CSSTokenValue> repeat =
        CSSPropertyParser::parseFunctionBlock((char*)str.data(), "repeat");
    if (!repeat.hasValue()) {
        return false;
    }

    CSSTokenValue trimmed = repeat.getValue().trim();
    if (trimmed.startsWith("a")) {
        std::vector<CSSTokenValue> tokenValues;
        auto pos = trimmed.find(",");
        if (pos == std::string::npos) {
            return false;
        }
        auto repeatType = trimmed.substring(0, pos);
        auto repeatData =
            trimmed.substring(pos + 1, trimmed.length() - pos - 1);

        AutoRepeatType autoRepeatType;
        if (repeatType == "auto-fit") {
            autoRepeatType = AutoRepeatType::kAutoFit;
        } else if (repeatType == "auto-fill") {
            autoRepeatType = AutoRepeatType::kAutoFill;
        } else {
            return false;
        }

        CSSTokenVector tokens;
        CSSStyleDeclaration::tokenizeCSSValue(tokens, repeatData.c_str(),
                                              repeatData.length());
        GCVector<GridTrackSize*> gridTrackSizes;
        if (!parseGridTemplateRowsAndColumns(
                tokens, &gridTrackSizes,
                CSSPropertyParser::AllowNegative |
                    CSSPropertyParser::AllowPercent,
                false, false, false)) {
            return false;
        }
        GridTrackSizeAutoRepeat* autoRepeat =
            new GridTrackSizeAutoRepeat(gridTrackSizes, autoRepeatType);
        v->push_back(autoRepeat);
        return true;
    } else {
        CSSPropertyParser parser((char*)trimmed.data());
        uint32_t count = 0;
        bool hasPoint = false;
        if (parser.consumeNumber(&hasPoint)) {
            // The count is an <integer [1,∞]>; clamp before converting.
            if (hasPoint || parser.parsedNumber() < 1) {
                return false;
            }
            count =
                std::min<float>(parser.parsedNumber(), kGridMaxRepeatTracks);

            parser.consumeWhitespaces();
            if (parser.consumeIfNext(',')) {
                CSSTokenValue value = CSSTokenValue(
                    parser.m_curPos, parser.m_endPos - parser.m_curPos);
                const char* data = value.data();
                size_t len = std::strlen(data);

                CSSTokenVector tokens;
                CSSStyleDeclaration::tokenizeCSSValue(tokens, data, len);
                GCVector<GridTrackSize*> gridTrackSizes;
                if (!parseGridTemplateRowsAndColumns(
                        tokens, &gridTrackSizes,
                        CSSPropertyParser::AllowNegative |
                            CSSPropertyParser::AllowPercent |
                            CSSPropertyParser::AllowAuto,
                        false, true, true)) {
                    return false;
                }
                GridTrackSizeFixedRepeat* fixedRepeat =
                    new GridTrackSizeFixedRepeat(gridTrackSizes, count);
                v->push_back(fixedRepeat);
                return true;
            }
        }
    }
    return false;
}

// A <custom-ident> usable as a grid line name.
static bool isValidGridLineName(const CSSTokenValue& name)
{
    if (!name.length() || (name[0] >= '0' && name[0] <= '9') ||
        (name[0] == '-' && name.length() > 1 && name[1] >= '0' &&
         name[1] <= '9')) {
        return false;
    }
    for (size_t i = 0; i < name.length(); i++) {
        char c = name[i];
        if (!(isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' ||
              static_cast<unsigned char>(c) >= 0x80)) {
            return false;
        }
    }
    String* str = String::fromUTF8(name.data(), name.length());
    for (const char* reserved : { "span", "auto", "initial", "inherit", "unset",
                                  "revert", "revert-layer", "default" }) {
        if (str->equalsIgnoreCase(reserved, strlen(reserved))) {
            return false;
        }
    }
    return true;
}

static bool parseGridTemplateRowsAndColumns(const CSSTokenVector& tokens,
                                            GCVector<GridTrackSize*>* v,
                                            uint8_t option, bool allowRepeat,
                                            bool allowFlexible,
                                            bool allowLineNames)
{
    STARFISH_ASSERT(v != nullptr);
    // [ <line-names>? <track-size> ]+ <line-names>?: two <line-names> are
    // never adjacent, and there is at least one track.
    bool afterLineNames = false;
    bool hasTrack = false;
    for (size_t i = 0; i < tokens.size(); i++) {
        // Trim token.
        CSSTokenValue token = tokens[i].trim();

        if (token.length() && token[0] == '[') {
            if (!allowLineNames || afterLineNames) {
                return false;
            }
            // The tokenizer splits "[a b]" at the white space.
            GCVector<String*> names;
            token = token.substring(1, token.length() - 1);
            while (true) {
                bool last = token.length() && token[token.length() - 1] == ']';
                CSSTokenValue name =
                    last ? token.substring(0, token.length() - 1) : token;
                if (name.length()) {
                    if (!isValidGridLineName(name)) {
                        return false;
                    }
                    names.push_back(
                        String::fromUTF8(name.data(), name.length()));
                }
                if (last) {
                    break;
                }
                if (++i == tokens.size()) {
                    return false;
                }
                token = tokens[i].trim();
            }
            // An empty [] names nothing and does not serialize.
            if (names.size()) {
                v->push_back(new GridTrackSizeLineNames(names));
            }
            afterLineNames = true;
            continue;
        }
        afterLineNames = false;
        hasTrack = true;

        // Try to parse length, calc, auto.
        CSSStyleValuePair legnthOrCalc;
        if (legnthOrCalc.updateValueUnitLengthOrCalc(token, option)) {
            // Currently, 'var' is not supported in 'grid-template-rows'. ex)
            // "grid-template-rows : 1fr calc(var(--center-card-width) +
            // var(--center-pad)*2) 1fr " This is a temporary soluation to
            // prevent crashes.
            if (legnthOrCalc.valueKind() ==
                CSSStyleValuePair::ValueKind::VarFunctionValueKind) {
                return false;
            }
            Optional<Length> maybeLength = LengthUtil::convertValueToLength(
                legnthOrCalc.valueKind(), legnthOrCalc.value());
            if (!maybeLength.hasValue()) {
                return false;
            }
            v->push_back(new GridTrackSizeLength(maybeLength.value()));
        } else if (token == "min-content") {
            // Try to parse keyword: min-content.
            v->push_back(new GridTrackSizeMinContent());
        } else if (token == "max-content") {
            // Try to parse keyword: max-content.
            v->push_back(new GridTrackSizeMaxContent());
        } else if (token.startsWith("minmax(") &&
                   token[token.length() - 1] == ')') {
            // Try to minmax().
            GridLength min, max;
            if (!parseMinMax(token, min, max)) {
                return false;
            }
            v->push_back(new GridTrackSizeMinMax(min, max));
        } else if (allowFlexible && token.startsWith("fit-content(") &&
                   token[token.length() - 1] == ')') {
            // Not in repeat(auto-fill | auto-fit, ...), whose tracks must
            // have a fixed size (the only caller without allowFlexible).
            // fit-content( <length-percentage [0,∞]> )
            CSSTokenValue limit =
                token.substring(12, token.length() - 13).trim();
            CSSStyleValuePair limitValue;
            if (!limitValue.updateValueUnitLengthOrCalc(
                    limit, CSSPropertyParser::AllowPercent)) {
                return false;
            }
            Optional<Length> maybeLength = LengthUtil::convertValueToLength(
                limitValue.valueKind(), limitValue.value());
            if (!maybeLength.hasValue()) {
                return false;
            }
            v->push_back(new GridTrackSizeFitContent(maybeLength.value()));
        } else if (allowRepeat && token.startsWith("repeat(") &&
                   token[token.length() - 1] == ')') {
            // repeat().
            if (!parseRepeat(token, v)) {
                return false;
            }
        } else if (allowFlexible) {
            // fr.
            CSSPropertyParser parser(const_cast<char*>(token.c_str()),
                                     token.length());
            bool hasPoint = false;
            if (!parser.consumeNumber(&hasPoint)) {
                return false;
            }
            float number = parser.parsedNumber();

            parser.consumeString(0);
            const auto& unit = parser.parsedString();
            if (unit != "fr") {
                return false;
            }
            v->push_back(new GridTrackSizeLength(GridLength(number)));
        } else {
            return false;
        }
    }

    return hasTrack;
}

bool CSSStyleValuePair::updateValueGridTemplateColumns(
    Document* document, const CSSTokenVector& tokens)
{
    // https://drafts.csswg.org/css-grid/#track-sizing
    // none | <track-list> | <auto-track-list> | subgrid <line-name-list>?
    STARFISH_ASSERT(document != nullptr);
    if (!tokens.size()) {
        return false;
    }

    if (tokens.size() == 1 && tokens[0].equals("none")) {
        m_valueKind = CSSStyleValuePair::ValueKind::None;
        return true;
    }

    GCVector<GridTrackSize*>* v = new GCVector<GridTrackSize*>();
    ValueList* v1 = new ValueList(Separator::SpaceSeparator);
    if (!parseGridTemplateRowsAndColumns(tokens, v,
                                         CSSPropertyParser::AllowNegative |
                                             CSSPropertyParser::AllowPercent |
                                             CSSPropertyParser::AllowAuto,
                                         true, true, true)) {
        return false;
    }
    setGridTemplateUnits(v);

    return true;
}

bool CSSStyleValuePair::updateValueGridTemplateRows(
    Document* document, const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (!tokens.size())
        return false;

    if (tokens.size() == 1 && tokens[0].equals("none")) {
        m_valueKind = CSSStyleValuePair::ValueKind::None;
        return true;
    }

    GCVector<GridTrackSize*>* v = new GCVector<GridTrackSize*>();

    if (!parseGridTemplateRowsAndColumns(tokens, v,
                                         CSSPropertyParser::AllowNegative |
                                             CSSPropertyParser::AllowPercent |
                                             CSSPropertyParser::AllowAuto,
                                         true, true, true)) {
        return false;
    }

    setGridTemplateUnits(v);

    return true;
}

// <track-size>+, shared by grid-auto-columns and grid-auto-rows.
static GCVector<GridTrackSize*>* parseGridAutoTrackSizes(
    const CSSTokenVector& tokens)
{
    GCVector<GridTrackSize*>* v = new GCVector<GridTrackSize*>();
    if (!tokens.size() ||
        !parseGridTemplateRowsAndColumns(tokens, v,
                                         CSSPropertyParser::AllowPercent |
                                             CSSPropertyParser::AllowAuto,
                                         false, true, false)) {
        return nullptr;
    }
    return v;
}

bool CSSStyleValuePair::updateValueGridAutoColumns(Document* document,
                                                   const CSSTokenVector& tokens)
{
    GCVector<GridTrackSize*>* v = parseGridAutoTrackSizes(tokens);
    if (!v) {
        return false;
    }
    setGridTemplateUnits(v);
    return true;
}

bool CSSStyleValuePair::updateValueGridAutoRows(Document* document,
                                                const CSSTokenVector& tokens)
{
    GCVector<GridTrackSize*>* v = parseGridAutoTrackSizes(tokens);
    if (!v) {
        return false;
    }
    setGridTemplateUnits(v);
    return true;
}

bool CSSStyleValuePair::updateValueGridAutoFlow(Document* document,
                                                const CSSTokenVector& tokens)
{
    // [ row | column ] || dense
    bool hasDirection = false, column = false, dense = false;
    for (size_t i = 0; i < tokens.size(); i++) {
        const CSSTokenValue& token = tokens[i];
        if (!hasDirection && (token.equals("row") || token.equals("column"))) {
            hasDirection = true;
            column = token.equals("column");
        } else if (!dense && token.equals("dense")) {
            dense = true;
        } else {
            return false;
        }
    }
    if (!tokens.size()) {
        return false;
    }
    // Serialize in the shortest canonical form, as CSSOM requires.
    const char* value = column ? (dense ? "column dense" : "column")
                               : (dense ? "dense" : "row");
    setKeywordValue(String::fromUTF8(value, strlen(value)));
    return true;
}

static bool isValidForGridStartEnd(const CSSTokenVector& tokens)
{
    // Grammar = auto | <custom-ident> | [ <integer> && <custom-ident>?] |
    //           [ span && [ <integer> || <custom-ident>] ]
    if (!tokens.size()) {
        return false;
    }

    if (tokens[0].equals("auto")) {
        return true;
    }

    if (tokens.size() >= 2 && tokens[0].equals("span")) {
        auto ss = tokens[1].trim();
        CSSPropertyParser parser((char*)ss.data(), ss.length());
        parser.consumeWhitespaces();

        bool hasPoint = false;
        if (parser.consumeNumber(&hasPoint)) {
            if (hasPoint) {
                return false;
            }
            return true;
        } else if (parser.consumeString(CSSPropertyParser::AllowWithoutUnit)) {
            return true;
        } else {
            return false;
        }
    } else {
        auto ss = tokens[0].trim();
        CSSPropertyParser parser((char*)ss.data(), ss.length());
        parser.consumeWhitespaces();

        bool hasPoint = false;
        if (parser.consumeNumber(&hasPoint)) {
            if (hasPoint) {
                return false;
            }

            if (tokens.size() >= 2) {
                for (size_t i = 1; i < tokens.size(); i++) {
                    auto str = tokens[i].trim();
                    CSSPropertyParser sub((char*)str.data(), str.length());
                    sub.consumeWhitespaces();
                    if (!sub.consumeString(
                            CSSPropertyParser::AllowWithoutUnit)) {
                        return false;
                    }
                }
                return true;
            } else {
                return true;
            }
        } else if (parser.consumeString(CSSPropertyParser::AllowWithoutUnit)) {
            return true;
        }
    }

    return false;
}

bool CSSStyleValuePair::updateValueGridRowStart(Document* document,
                                                const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (!tokens.size()) {
        return false;
    }

    bool result = isValidForGridStartEnd(tokens);

    if (result) {
        std::string str;
        for (size_t i = 0; i < tokens.size(); i++) {
            const auto& token = tokens[i];
            str += token;
            if (i != tokens.size() - 1) {
                str += " ";
            }
        }
        setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
        setStringValue(String::createASCIIString(str.c_str(), str.size()));
    }

    return result;
}

bool CSSStyleValuePair::updateValueGridRowEnd(Document* document,
                                              const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (!tokens.size()) {
        return false;
    }

    bool result = isValidForGridStartEnd(tokens);

    if (result) {
        std::string str;
        for (size_t i = 0; i < tokens.size(); i++) {
            const auto& token = tokens[i];
            str += token;
            if (i != tokens.size() - 1) {
                str += " ";
            }
        }
        setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
        setStringValue(String::createASCIIString(str.c_str(), str.size()));
    }

    return result;
}

bool CSSStyleValuePair::updateValueGridColumnStart(Document* document,
                                                   const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (!tokens.size()) {
        return false;
    }

    bool result = isValidForGridStartEnd(tokens);

    if (result) {
        std::string str;
        for (size_t i = 0; i < tokens.size(); i++) {
            const auto& token = tokens[i];
            str += token;
            if (i != tokens.size() - 1) {
                str += " ";
            }
        }
        setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
        setStringValue(String::createASCIIString(str.c_str(), str.size()));
    }

    return result;
}

bool CSSStyleValuePair::updateValueGridColumnEnd(Document* document,
                                                 const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (!tokens.size()) {
        return false;
    }

    bool result = isValidForGridStartEnd(tokens);

    if (result) {
        std::string str;
        for (size_t i = 0; i < tokens.size(); i++) {
            const auto& token = tokens[i];
            str += token;
            if (i != tokens.size() - 1) {
                str += " ";
            }
        }
        setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
        setStringValue(String::createASCIIString(str.c_str(), str.size()));
    }

    return result;
}

bool CSSStyleValuePair::updateValueGridArea(Document* document,
                                            const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (!tokens.size()) {
        return false;
    }

    std::string str;
    for (size_t i = 0; i < tokens.size(); i++) {
        auto ss = tokens[i];
        ss.trim();
        str += (ss + " ");
    }

    std::istringstream is(str);
    std::string part;

    std::vector<CSSTokenValue> parts;
    while (getline(is, part, '/')) {
        CSSTokenValue s(part.c_str());
        s = s.trim();
        parts.push_back(s);
    }

    bool result = true;
    setValueKind(CSSStyleValuePair::ValueKind::ValueListKind);
    setValueList(new ValueList(Separator::SlashSeparator));
    CSSStyleValuePair rs;
    CSSStyleValuePair cs;
    CSSStyleValuePair re;
    CSSStyleValuePair ce;
    // First : row start, Second : column start
    // Third : row end, Fourth : column end
    if (parts.size() == 1) {
        if (parts[0].equals("auto")) {
            rs.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
            rs.setStringValue(String::createASCIIString("auto"));
            multiValue()->emplace_back(rs.valueKind(), rs.value());
            cs.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
            cs.setStringValue(String::createASCIIString("auto"));
            multiValue()->emplace_back(cs.valueKind(), cs.value());
            re.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
            re.setStringValue(String::createASCIIString("auto"));
            multiValue()->emplace_back(re.valueKind(), re.value());
            ce.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
            ce.setStringValue(String::createASCIIString("auto"));
            multiValue()->emplace_back(ce.valueKind(), ce.value());
        } else {
            CSSTokenVector list;
            list.push_back(parts[0]);
            result = isValidForGridStartEnd(list);
            float x;
            if (CSSPropertyParser::parseNumber(parts[0].c_str(),
                                               parts[0].length(), 0, &x)) {
                if (result == true) {
                    rs.setValueKind(
                        CSSStyleValuePair::ValueKind::StringValueKind);
                    rs.setStringValue(String::createASCIIString(
                        parts[0].c_str(), parts[0].size()));
                    multiValue()->emplace_back(rs.valueKind(), rs.value());
                    cs.setValueKind(
                        CSSStyleValuePair::ValueKind::StringValueKind);
                    cs.setStringValue(String::createASCIIString("auto"));
                    multiValue()->emplace_back(cs.valueKind(), cs.value());
                    re.setValueKind(
                        CSSStyleValuePair::ValueKind::StringValueKind);
                    re.setStringValue(String::createASCIIString("auto"));
                    multiValue()->emplace_back(re.valueKind(), re.value());
                    ce.setValueKind(
                        CSSStyleValuePair::ValueKind::StringValueKind);
                    ce.setStringValue(String::createASCIIString("auto"));
                    multiValue()->emplace_back(ce.valueKind(), ce.value());
                }
            } else {
                if (result == true) {
                    rs.setValueKind(
                        CSSStyleValuePair::ValueKind::StringValueKind);
                    rs.setStringValue(String::createASCIIString(
                        parts[0].c_str(), parts[0].size()));
                    multiValue()->emplace_back(rs.valueKind(), rs.value());
                    cs.setValueKind(
                        CSSStyleValuePair::ValueKind::StringValueKind);
                    cs.setStringValue(String::createASCIIString(
                        parts[0].c_str(), parts[0].size()));
                    multiValue()->emplace_back(cs.valueKind(), cs.value());
                    re.setValueKind(
                        CSSStyleValuePair::ValueKind::StringValueKind);
                    re.setStringValue(String::createASCIIString(
                        parts[0].c_str(), parts[0].size()));
                    multiValue()->emplace_back(re.valueKind(), re.value());
                    ce.setValueKind(
                        CSSStyleValuePair::ValueKind::StringValueKind);
                    ce.setStringValue(String::createASCIIString(
                        parts[0].c_str(), parts[0].size()));
                    multiValue()->emplace_back(ce.valueKind(), ce.value());
                }
            }
        }
    } else if (parts.size() == 2) {
        CSSTokenVector list1, list2;
        list1.push_back(parts[0]);
        list2.push_back(parts[1]);
        result = isValidForGridStartEnd(list1);
        result = isValidForGridStartEnd(list2) & result;
        if (result == true) {
            rs.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
            rs.setStringValue(
                String::createASCIIString(parts[0].c_str(), parts[0].size()));
            multiValue()->emplace_back(rs.valueKind(), rs.value());
            cs.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
            cs.setStringValue(
                String::createASCIIString(parts[1].c_str(), parts[1].size()));
            multiValue()->emplace_back(cs.valueKind(), cs.value());
            re.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
            re.setStringValue(String::createASCIIString("auto"));
            multiValue()->emplace_back(re.valueKind(), re.value());
            ce.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
            ce.setStringValue(String::createASCIIString("auto"));
            multiValue()->emplace_back(ce.valueKind(), ce.value());
        }
    } else if (parts.size() == 3) {
        CSSTokenVector list1, list2, list3;
        list1.push_back(parts[0]);
        list2.push_back(parts[1]);
        list3.push_back(parts[2]);
        result = isValidForGridStartEnd(list1);
        result = isValidForGridStartEnd(list2) & result;
        result = isValidForGridStartEnd(list3) & result;

        if (result == true) {
            rs.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
            rs.setStringValue(
                String::createASCIIString(parts[0].c_str(), parts[0].size()));
            multiValue()->emplace_back(rs.valueKind(), rs.value());
            cs.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
            cs.setStringValue(
                String::createASCIIString(parts[1].c_str(), parts[1].size()));
            multiValue()->emplace_back(cs.valueKind(), cs.value());
            re.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
            re.setStringValue(
                String::createASCIIString(parts[2].c_str(), parts[2].size()));
            multiValue()->emplace_back(re.valueKind(), re.value());
            ce.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
            ce.setStringValue(String::createASCIIString("auto"));
            multiValue()->emplace_back(ce.valueKind(), ce.value());
        }
    } else if (parts.size() == 4) {
        CSSTokenVector list1, list2, list3, list4;
        list1.push_back(parts[0]);
        list2.push_back(parts[1]);
        list3.push_back(parts[2]);
        list4.push_back(parts[3]);
        result = isValidForGridStartEnd(list1);
        result = isValidForGridStartEnd(list2) & result;
        result = isValidForGridStartEnd(list3) & result;
        result = isValidForGridStartEnd(list4) & result;

        if (result == true) {
            rs.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
            rs.setStringValue(
                String::createASCIIString(parts[0].c_str(), parts[0].size()));
            multiValue()->emplace_back(rs.valueKind(), rs.value());
            cs.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
            cs.setStringValue(
                String::createASCIIString(parts[1].c_str(), parts[1].size()));
            multiValue()->emplace_back(cs.valueKind(), cs.value());
            re.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
            re.setStringValue(
                String::createASCIIString(parts[2].c_str(), parts[2].size()));
            multiValue()->emplace_back(re.valueKind(), re.value());
            ce.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
            ce.setStringValue(
                String::createASCIIString(parts[3].c_str(), parts[3].size()));
            multiValue()->emplace_back(ce.valueKind(), ce.value());
        }
    } else {
        result = false;
    }

    return result;
}

bool CSSStyleValuePair::updateValueGridRow(Document* document,
                                           const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (!tokens.size()) {
        return false;
    }

    std::string str;
    for (size_t i = 0; i < tokens.size(); i++) {
        const auto& ss = tokens[i];
        str += (ss + " ");
    }

    std::istringstream is(str);
    std::string part;

    std::vector<CSSTokenValue> parts;
    while (getline(is, part, '/')) {
        CSSTokenValue s(part.c_str());
        s = s.trim();
        parts.push_back(s);
    }

    bool result = true;
    setValueKind(CSSStyleValuePair::ValueKind::ValueListKind);
    setValueList(new ValueList(Separator::SlashSeparator));
    CSSStyleValuePair rs;
    CSSStyleValuePair re;

    if (parts.size() == 1) {
        if (parts[0].equals("auto")) {
            rs.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
            rs.setStringValue(String::createASCIIString("auto"));
            multiValue()->emplace_back(rs.valueKind(), rs.value());
            re.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
            re.setStringValue(String::createASCIIString("auto"));
            multiValue()->emplace_back(re.valueKind(), re.value());
        } else {
            CSSTokenVector list;
            list.push_back(parts[0]);
            result = isValidForGridStartEnd(list);
            if (result == true) {
                rs.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
                rs.setStringValue(String::createASCIIString(parts[0].c_str(),
                                                            parts[0].size()));
                multiValue()->emplace_back(rs.valueKind(), rs.value());
                re.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
                re.setStringValue(String::createASCIIString("auto"));
                multiValue()->emplace_back(re.valueKind(), re.value());
            }
        }
    } else if (parts.size() == 2) {
        CSSTokenVector list1, list2;
        list1.push_back(parts[0]);
        list2.push_back(parts[1]);
        result = isValidForGridStartEnd(list1);
        result = isValidForGridStartEnd(list2) & result;
        if (result == true) {
            rs.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
            rs.setStringValue(
                String::createASCIIString(parts[0].c_str(), parts[0].size()));
            multiValue()->emplace_back(rs.valueKind(), rs.value());
            re.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
            re.setStringValue(
                String::createASCIIString(parts[1].c_str(), parts[1].size()));
            multiValue()->emplace_back(re.valueKind(), re.value());
        }
    }

    return result;
}

bool CSSStyleValuePair::updateValueGridColumn(Document* document,
                                              const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (!tokens.size()) {
        return false;
    }

    std::string str;
    for (size_t i = 0; i < tokens.size(); i++) {
        const auto& ss = tokens[i];
        str += (ss + " ");
    }

    std::istringstream is(str);
    std::string part;

    std::vector<CSSTokenValue> parts;
    while (getline(is, part, '/')) {
        CSSTokenValue s(part.c_str());
        s = s.trim();
        parts.push_back(s);
    }

    bool result = true;
    setValueKind(CSSStyleValuePair::ValueKind::ValueListKind);
    setValueList(new ValueList(Separator::SlashSeparator));
    CSSStyleValuePair cs;
    CSSStyleValuePair ce;

    if (parts.size() == 1) {
        if (parts[0].equals("auto")) {
            cs.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
            cs.setStringValue(String::createASCIIString("auto"));
            multiValue()->emplace_back(cs.valueKind(), cs.value());
            ce.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
            ce.setStringValue(String::createASCIIString("auto"));
            multiValue()->emplace_back(ce.valueKind(), ce.value());
        } else {
            CSSTokenVector list;
            list.push_back(parts[0]);
            result = isValidForGridStartEnd(list);
            if (result == true) {
                cs.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
                cs.setStringValue(String::createASCIIString(parts[0].c_str(),
                                                            parts[0].size()));
                multiValue()->emplace_back(cs.valueKind(), cs.value());
                ce.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
                ce.setStringValue(String::createASCIIString(parts[0].c_str(),
                                                            parts[0].size()));
                multiValue()->emplace_back(ce.valueKind(), ce.value());
            }
        }
    } else if (parts.size() == 2) {
        CSSTokenVector list1, list2;
        list1.push_back(parts[0]);
        list2.push_back(parts[1]);
        result = isValidForGridStartEnd(list1);
        result = isValidForGridStartEnd(list2) & result;
        if (result == true) {
            cs.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
            cs.setStringValue(
                String::createASCIIString(parts[0].c_str(), parts[0].size()));
            multiValue()->emplace_back(cs.valueKind(), cs.value());
            ce.setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
            ce.setStringValue(
                String::createASCIIString(parts[1].c_str(), parts[1].size()));
            multiValue()->emplace_back(ce.valueKind(), ce.value());
        }
    }

    return result;
}

bool CSSStyleValuePair::updateValueGridTemplateAreas(
    Document* document, const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (!tokens.size()) {
        return false;
    }

    if (tokens.size() == 1 && tokens[0].equals("none")) {
        m_valueKind = CSSStyleValuePair::ValueKind::None;
        return true;
    }

    size_t count = 0;
    size_t columnCount = 0;
    String* nullCellName = String::createASCIIString(".");
    std::unordered_multimap<std::string, GridAreaData> collector;
    std::unordered_set<std::string> areaSet;
    NamedGridAreaDataMap* namedGridAreaMap = new NamedGridAreaDataMap();

    for (size_t row = 0; row < tokens.size(); row++) {
        auto ss = tokens[row];
        ss.trim();
        CSSPropertyParser parser((char*)ss.data(), ss.length());
        if (!parser.consumeContentString()) {
            return false;
        }
        const auto& cells = parser.parsedString();
        auto isNameCodePoint = [](unsigned char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                   (c >= '0' && c <= '9') || c == '-' || c == '_' || c >= 0x80;
        };
        // CSS Grid tokenizes runs of names and dots independently, even
        // without whitespace between them.
        size_t col = 0;
        for (size_t i = 0; i < cells.length();) {
            const auto c = cells[i];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f') {
                i++;
                continue;
            }
            const size_t start = i;
            const bool isNullCell = c == '.';
            if (isNullCell) {
                do {
                    i++;
                } while (i < cells.length() && cells[i] == '.');
            } else if (isNameCodePoint(c)) {
                do {
                    i++;
                } while (i < cells.length() && isNameCodePoint(cells[i]));
            } else {
                return false;
            }

            GridAreaData area;
            area.columnStart = ++col;
            area.columnEnd = area.columnStart + 1;
            area.rowStart = row + 1;
            area.rowEnd = area.rowStart + 1;
            if (isNullCell) {
                namedGridAreaMap->insertNamedGridAreaData(nullCellName, area);
            } else {
                std::string name(cells.data() + start, i - start);
                collector.insert(std::make_pair(name, area));
                areaSet.insert(std::move(name));
            }
        }
        if (col == 0 || (row > 0 && col != columnCount)) {
            return false;
        }
        columnCount = col;
    }

    // Check the validation of 'grid-template-areas'.
    // eg. this is a valid case.
    // "head head"
    // "nav  nav"
    // "foot foot"
    // but this is a invalid case.
    // "head nav"
    // "nav  nav"
    // "foot foot"
    for (const std::string& name : areaSet) {
        std::vector<GridAreaData> stack;
        for (auto it = collector.find(name); it != collector.end(); it++) {
            if (name.compare(it->first)) {
                break;
            }

            if (!stack.size()) {
                stack.push_back(it->second);
            } else {
                bool merge = false;
                GridAreaData target = it->second;
                for (size_t i = 0; i < stack.size(); i++) {
                    GridAreaData* area = &stack[i];
                    std::set<size_t> set;
                    if (area->columnStart == target.columnStart &&
                        area->columnEnd == target.columnEnd) {
                        set.insert(area->rowStart);
                        set.insert(area->rowEnd);
                        set.insert(target.rowStart);
                        set.insert(target.rowEnd);

                        if (set.size() != 3) {
                            continue;
                        }

                        std::vector<size_t> orderedTracks;
                        for (auto it = set.begin(); it != set.end(); ++it) {
                            orderedTracks.push_back(*it);
                        }

                        size_t previous = orderedTracks[0];

                        for (size_t i = 1; i < orderedTracks.size(); i++) {
                            if ((orderedTracks[i] - previous) != 1) {
                                continue;
                            }
                            previous = orderedTracks[i];
                        }

                        area->rowStart = orderedTracks[0];
                        area->rowEnd = orderedTracks[2];
                        merge = true;
                        break;
                    } else if (area->rowStart == target.rowStart &&
                               area->rowEnd == target.rowEnd) {
                        set.insert(area->columnStart);
                        set.insert(area->columnEnd);
                        set.insert(target.columnStart);
                        set.insert(target.columnEnd);
                        if (set.size() != 3) {
                            continue;
                        }

                        std::vector<size_t> orderedTracks;
                        for (auto it = set.begin(); it != set.end(); ++it) {
                            orderedTracks.push_back(*it);
                        }

                        size_t previous = orderedTracks[0];

                        for (size_t i = 1; i < orderedTracks.size(); i++) {
                            if ((orderedTracks[i] - previous) != 1) {
                                continue;
                            }
                            previous = orderedTracks[i];
                        }

                        area->columnStart = orderedTracks[0];
                        area->columnEnd = orderedTracks[2];
                        merge = true;
                        break;
                    }
                }

                if (!merge) {
                    stack.push_back(it->second);
                }
            }
        }

        if (stack.size() != 1) {
            while (stack.size() != 1) {
                GridAreaData target = stack.back();
                stack.pop_back();
                bool merge = false;
                for (size_t i = 0; i < stack.size(); i++) {
                    GridAreaData* area = &stack[i];
                    std::set<size_t> set;
                    if (area->columnStart == target.columnStart &&
                        area->columnEnd == target.columnEnd) {
                        set.insert(area->rowStart);
                        set.insert(area->rowEnd);
                        set.insert(target.rowStart);
                        set.insert(target.rowEnd);

                        if (set.size() != 3) {
                            continue;
                        }

                        std::vector<size_t> orderedTracks;
                        for (auto it = set.begin(); it != set.end(); ++it) {
                            orderedTracks.push_back(*it);
                        }

                        size_t previous = orderedTracks[0];

                        for (size_t i = 1; i < orderedTracks.size(); i++) {
                            if ((orderedTracks[i] - previous) != 1) {
                                continue;
                            }
                            previous = orderedTracks[i];
                        }

                        area->rowStart = orderedTracks[0];
                        area->rowEnd = orderedTracks[2];
                        merge = true;
                        break;
                    } else if (area->rowStart == target.rowStart &&
                               area->rowEnd == target.rowEnd) {
                        set.insert(area->columnStart);
                        set.insert(area->columnEnd);
                        set.insert(target.columnStart);
                        set.insert(target.columnEnd);
                        if (set.size() != 3) {
                            continue;
                        }

                        std::vector<size_t> orderedTracks;
                        for (auto it = set.begin(); it != set.end(); ++it) {
                            orderedTracks.push_back(*it);
                        }

                        size_t previous = orderedTracks[0];

                        for (size_t i = 1; i < orderedTracks.size(); i++) {
                            if ((orderedTracks[i] - previous) != 1) {
                                continue;
                            }
                            previous = orderedTracks[i];
                        }

                        area->columnStart = orderedTracks[0];
                        area->columnEnd = orderedTracks[2];
                        merge = true;
                        break;
                    }
                }

                if (merge) {
                    namedGridAreaMap->insertNamedGridAreaData(
                        String::createASCIIString(name.c_str(), name.length()),
                        stack.back());
                } else {
                    return false;
                }
            }
        } else {
            namedGridAreaMap->insertNamedGridAreaData(
                String::createASCIIString(name.c_str(), name.length()),
                stack.back());
        }
    }

    setGridTemplateAreas(namedGridAreaMap);

    return true;
}

bool CSSStyleValuePair::updateValueTransformOrigin(Document* document,
                                                   const CSSTokenVector& tokens)
{
    return updateValueTransformOrigin(tokens, false);
}

bool CSSStyleValuePair::updateValueTransform(Document* document,
                                             const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    return updateValueTransform(tokens, false);
}

bool CSSStyleValuePair::updateValueTranslate(Document* document,
                                             const CSSTokenVector& tokens)
{
    if (tokens.size() == 1 && tokens[0].equals("none")) {
        setValueKind(None);
        return true;
    }

    // <length-percentage> [ <length-percentage> <length>? ]?
    if (!tokens.size() || tokens.size() > 3) {
        return false;
    }
    CSSStyleValuePair offsets[3];
    for (size_t i = 0; i < 3; i++) {
        uint8_t option = CSSPropertyParser::AllowNegative;
        if (i < 2) {
            option |= CSSPropertyParser::AllowPercent;
        }
        if (i >= tokens.size()) {
            offsets[i].setLengthValue(CSSLength(0));
        } else if (!offsets[i].updateValueUnitLengthOrCalc(tokens[i], option) ||
                   offsets[i].valueKind() == VarFunctionValueKind) {
            return false;
        }
    }
    setTranslateValue(offsets[0], offsets[1], offsets[2]);
    return true;
}

static bool parseNumberOrCalc(const CSSTokenValue& token, float& number)
{
    CSSStyleValuePair value;
    if (value.updateValueUnitNumber(token, CSSPropertyParser::AllowNegative)) {
        number = value.numberValue();
        return true;
    }
    if (value.updateValueUnitCalc(token, CSSStyleValuePair::NumberParser,
                                  CSSPropertyParser::AllowNegative) &&
        value.valueKind() == CSSStyleValuePair::CalcValueKind) {
        number = value.calcValue()->numberValue();
        return true;
    }
    return false;
}

// A zero without a unit is not an <angle> (css-values-4 #angles).
static bool parseAngleWithUnit(const CSSTokenValue& token,
                               CSSStyleValuePair& angle)
{
    float number;
    return !parseNumberOrCalc(token, number) &&
           angle.updateValueUnitAngleOrCalc(token,
                                            CSSPropertyParser::AllowNegative) &&
           angle.valueKind() != CSSStyleValuePair::VarFunctionValueKind;
}

bool CSSStyleValuePair::updateValueRotate(Document* document,
                                          const CSSTokenVector& tokens)
{
    if (tokens.size() == 1 && tokens[0].equals("none")) {
        setValueKind(None);
        return true;
    }

    // <angle> | [ x | y | z | <number>{3} ] && <angle>
    const size_t size = tokens.size();
    if (size != 1 && size != 2 && size != 4) {
        return false;
    }
    CSSStyleValuePair angle;
    size_t axisStart = 0;
    if (!parseAngleWithUnit(tokens[size - 1], angle)) {
        if (!parseAngleWithUnit(tokens[0], angle)) {
            return false;
        }
        axisStart = 1;
    }

    float axis[3] = { 0, 0, 1 };
    if (size == 2) {
        const CSSTokenValue& name = tokens[axisStart];
        axis[0] = name.equals("x");
        axis[1] = name.equals("y");
        axis[2] = name.equals("z");
        if (!axis[0] && !axis[1] && !axis[2]) {
            return false;
        }
    } else if (size == 4) {
        for (size_t i = 0; i < 3; i++) {
            if (!parseNumberOrCalc(tokens[axisStart + i], axis[i])) {
                return false;
            }
        }
    }
    setRotateValue(axis[0], axis[1], axis[2], angle);
    return true;
}

bool CSSStyleValuePair::updateValueScale(Document* document,
                                         const CSSTokenVector& tokens)
{
    if (tokens.size() == 1 && tokens[0].equals("none")) {
        setValueKind(None);
        return true;
    }

    // [ <number> | <percentage> ]{1,3}
    if (!tokens.size() || tokens.size() > 3) {
        return false;
    }
    CSSStyleValuePair factors[3];
    for (size_t i = 0; i < tokens.size(); i++) {
        const uint8_t option =
            CSSPropertyParser::AllowNegative | CSSPropertyParser::AllowPercent;
        CSSStyleValuePair& factor = factors[i];
        if (CSSPropertyParser::parseNumberOrPercentage(tokens[i].data(), option,
                                                       &factor)) {
            if (factor.valueKind() == Percentage) {
                factor.setNumberValue(factor.percentageValue());
            }
        } else if (!factor.updateValueUnitCalc(tokens[i], LengthOrNumberParser,
                                               option) ||
                   factor.valueKind() != CalcValueKind ||
                   factor.calcValue()->calcValueType().isLength()) {
            return false;
        }
    }
    if (tokens.size() < 2) {
        factors[1] = factors[0];
    }
    if (tokens.size() < 3) {
        factors[2].setNumberValue(1);
    }
    setScaleValue(factors[0], factors[1], factors[2]);
    return true;
}

bool CSSStyleValuePair::updateValueOpacity(Document* document,
                                           const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (updateValueNumber(tokens, CSSPropertyParser::AllowNegative)) {
        return true;
    }
    if (tokens.size() != 1) {
        return false;
    }
    // <number> accepts calc(): a number-typed calc entry (css-values-4
    // §5.6); unit-carrying terms are rejected by the type check.
    return updateValueUnitCalc(
        tokens[0], CSSStyleValuePair::CalcParserOption::NumberParser,
        CSSPropertyParser::AllowNegative);
}

bool CSSStyleValuePair::updateValueFontWeight(Document* document,
                                              const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitFontWeight(tokens[0]);
}

bool CSSStyleValuePair::updateValueUnitFontWeight(const CSSTokenValue& value)
{
    m_valueKind = CSSStyleValuePair::ValueKind::FontWeightValueKind;

    // <normal> | bold | bolder | lighter | 100 | 200 | 300 | 400 | 500 | 600 |
    // 700 | 800 | 900 | inherit // initial -> normal
    if (value.equals("normal")) {
        m_value.m_fontWeight = FontWeightValue::NormalFontWeightValue;
    } else if (value.equals("bold")) {
        m_value.m_fontWeight = FontWeightValue::BoldFontWeightValue;
    } else if (value.equals("bolder")) {
        m_value.m_fontWeight = FontWeightValue::BolderFontWeightValue;
    } else if (value.equals("lighter")) {
        m_value.m_fontWeight = FontWeightValue::LighterFontWeightValue;
    } else if (value.equals("100")) {
        m_value.m_fontWeight = FontWeightValue::OneHundredFontWeightValue;
    } else if (value.equals("200")) {
        m_value.m_fontWeight = FontWeightValue::TwoHundredsFontWeightValue;
    } else if (value.equals("300")) {
        m_value.m_fontWeight = FontWeightValue::ThreeHundredsFontWeightValue;
    } else if (value.equals("400")) {
        m_value.m_fontWeight = FontWeightValue::FourHundredsFontWeightValue;
    } else if (value.equals("500")) {
        m_value.m_fontWeight = FontWeightValue::FiveHundredsFontWeightValue;
    } else if (value.equals("600")) {
        m_value.m_fontWeight = FontWeightValue::SixHundredsFontWeightValue;
    } else if (value.equals("700")) {
        m_value.m_fontWeight = FontWeightValue::SevenHundredsFontWeightValue;
    } else if (value.equals("800")) {
        m_value.m_fontWeight = FontWeightValue::EightHundredsFontWeightValue;
    } else if (value.equals("900")) {
        m_value.m_fontWeight = FontWeightValue::NineHundredsFontWeightValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueFontFamily(const CSSTokenVector& tokens)
{
    if (tokens.size() == 1) {
        const std::string& str = tokens[0];
        if (str[0] == '\'' && str.length() > 2 && str.back() == '\'') {
            setKeywordValue(String::fromUTF8(str.data() + 1, str.length() - 2));
        } else if (str[0] == '"' && str.length() > 2 && str.back() == '"') {
            setKeywordValue(String::fromUTF8(str.data() + 1, str.length() - 2));
        } else {
            setKeywordValue(String::fromUTF8(str.data(), str.length()));
        }
        return true;
    }
    ValueList* val =
        new ValueList(Separator::CommaSeparatorAppendQuoteWhenMeetWhiteSpace);
    bool seenComma = false;
    for (size_t i = 0; i < tokens.size(); i++) {
        if (tokens[i] == ",") {
            if (seenComma) {
                return false;
            }
            seenComma = true;
        } else {
            const std::string& str = tokens[i];
            if (str[0] == '\'' && str.length() > 2 && str.back() == '\'') {
                val->emplace_back(
                    ValueKind::KeywordValueKind,
                    String::fromUTF8(str.data() + 1, str.length() - 2));
            } else if (str[0] == '"' && str.length() > 2 && str.back() == '"') {
                val->emplace_back(
                    ValueKind::KeywordValueKind,
                    String::fromUTF8(str.data() + 1, str.length() - 2));
            } else {
                val->emplace_back(ValueKind::KeywordValueKind,
                                  String::fromUTF8(str.data(), str.length()));
            }
            seenComma = false;
        }
    }
    if (seenComma)
        return false;

    setValueList(val);
    return true;
}

bool CSSStyleValuePair::updateValueUnitWordWrap(const CSSTokenValue& value)
{
    m_valueKind = CSSStyleValuePair::ValueKind::WordWrapValueKind;

    if (value.equals("normal")) {
        m_value.m_wordWrap = WordWrapValue::NormalWordWrapValue;
    } else if (value.equals("break-word")) {
        m_value.m_wordWrap = WordWrapValue::BreakWordWordWrapValue;
    } else if (value.equals("anywhere")) {
        // https://drafts.csswg.org/css-text-4/#valdef-overflow-wrap-anywhere
        m_value.m_wordWrap = WordWrapValue::AnywhereWordWrapValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueOverflowWrap(Document* document,
                                                const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (tokens.size() != 1) {
        return false;
    }

    return updateValueUnitWordWrap(tokens[0]);
}

bool CSSStyleValuePair::updateValueOverflowX(Document* document,
                                             const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (tokens.size() != 1) {
        return false;
    }

    return updateValueUnitOverflowX(tokens[0]);
}

bool CSSStyleValuePair::updateValueUnitOverflowX(const CSSTokenValue& value)
{
    m_valueKind = CSSStyleValuePair::ValueKind::OverflowValueKind;

    if (value.equals("visible")) {
        m_value.m_overflow = OverflowValue::VisibleOverflow;
    } else if (value.equals("clip")) {
        m_value.m_overflow = OverflowValue::ClipOverflow;
    } else if (value.equals("hidden")) {
        m_value.m_overflow = OverflowValue::HiddenOverflow;
    } else if (value.equals("auto")) {
        m_value.m_overflow = OverflowValue::AutoOverflow;
    } else if (value.equals("scroll")) {
        m_value.m_overflow = OverflowValue::ScrollOverflow;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueOverflowY(Document* document,
                                             const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (tokens.size() != 1) {
        return false;
    }

    return updateValueUnitOverflowY(tokens[0]);
}

bool CSSStyleValuePair::updateValueUnitOverflowY(const CSSTokenValue& value)
{
    m_valueKind = CSSStyleValuePair::ValueKind::OverflowValueKind;

    if (value.equals("visible")) {
        m_value.m_overflow = OverflowValue::VisibleOverflow;
    } else if (value.equals("clip")) {
        m_value.m_overflow = OverflowValue::ClipOverflow;
    } else if (value.equals("hidden")) {
        m_value.m_overflow = OverflowValue::HiddenOverflow;
    } else if (value.equals("auto")) {
        m_value.m_overflow = OverflowValue::AutoOverflow;
    } else if (value.equals("scroll")) {
        m_value.m_overflow = OverflowValue::ScrollOverflow;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValuePosition(Document* document,
                                            const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    // <static> | relative | absolute | inherit
    m_valueKind = CSSStyleValuePair::ValueKind::PositionValueKind;

    if (value.equals("static")) {
        m_value.m_position = PositionValue::StaticPositionValue;
    } else if (value.equals("relative")) {
        m_value.m_position = PositionValue::RelativePositionValue;
    } else if (value.equals("absolute")) {
        m_value.m_position = PositionValue::AbsolutePositionValue;
    } else if (value.equals("fixed")) {
        m_value.m_position = PositionValue::FixedPositionValue;
    } else if (value.equals("sticky") || value.equals("-webkit-sticky")) {
        // -webkit-sticky: the only spelling older WebKit understood, still
        // accepted by WebKit and Blink as an alias of sticky.
        m_value.m_position = PositionValue::StickyPositionValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueShadow(const CSSTokenVector& tokens,
                                          bool boxShadow)
{
    if (tokens.size() < 1) {
        return false;
    }
    if (tokens.size() == 1) {
        const CSSTokenValue& t = tokens[0];
        const char* value = t.data();
        if (compareCString("none", value)) {
            m_valueKind = CSSStyleValuePair::ValueKind::None;
        } else {
            return false;
        }
        return true;
    } else {
        m_valueKind = CSSStyleValuePair::ValueKind::ValueListKind;

        setValueList(new ValueList(Separator::CommaSeparator));
        uint8_t option = CSSPropertyParser::AllowNegative;

        // Value : none | <shadow>#
        // <shadow> = <color>? && <length>{2,4} && inset?
        // 1st <length> =  horizontal offset
        // 2nd <lennth> =  vertical offset
        // 3rd <length> =  blur radius
        // 4th <length> = spread distance

        size_t lengthSizeLimit = 0;
        size_t shadowSizeLimit = 0;
        if (boxShadow) {
            lengthSizeLimit = 4;
            shadowSizeLimit = lengthSizeLimit + 2;
        } else {
            lengthSizeLimit = 3;
            shadowSizeLimit = lengthSizeLimit + 1;
        }

        bool isValid = false;
        for (size_t i = 0; i < tokens.size();) {
            if (tokens[i].equals(",")) {
                i++;
                isValid = false;
                continue;
            }

            bool hasInset = false;
            bool hasColor = false;
            bool didParseLength = false;

            CSSStyleValuePair shadow;
            shadow.setValueList(new ValueList(Separator::SpaceSeparator));

            size_t j = i;
            size_t currentShadowSize = 0;

            while ((j < tokens.size() && !tokens[j].equals(",")) &&
                   currentShadowSize < shadowSizeLimit) {
                CSSStyleValuePair temp;

                if (temp.updateValueUnitLengthOrCalc(tokens[j], option)) {
                    if (didParseLength) {
                        return false;
                    }
                    didParseLength = true;
                    CSSStyleValuePair lengths;
                    lengths.setValueList(
                        new ValueList(Separator::SpaceSeparator));

                    CSSStyleValuePair length;
                    size_t len2 = 1;
                    for (;
                         (j < tokens.size()) && (len2 <= lengthSizeLimit) &&
                         length.updateValueUnitLengthOrCalc(tokens[j], option);
                         j++, len2++) {
                        if (length.hasUnresolvedVarReference()) {
                            // A calc() containing a var() parses with
                            // resolution deferred (VarFunctionValueKind
                            // holding the original String*), which
                            // ShadowData::setLengths() would read as a
                            // CalcData*. Fail so the caller falls back to the
                            // var-resolution path, which reparses the value
                            // once the var() is substituted.
                            return false;
                        }
                        // Shadows accept <length>, including math functions,
                        // but not percentages or unitless calc() results.
                        // https://www.w3.org/TR/css-backgrounds-3/#the-box-shadow
                        if (length.valueKind() == CalcValueKind &&
                            !length.calcValue()->calcValueType().isLength()) {
                            return false;
                        }
                        if (len2 == 3 && length.valueKind() == Length &&
                            length.cssLengthValue().value() < 0) {
                            return false;
                        }
                        lengths.multiValue()->push_back(length);
                        currentShadowSize++;
                    }

                    if (lengths.multiValue()->size() < 2) {
                        return false;
                    }

                    shadow.multiValue()->push_back(lengths);

                } else if (temp.updateValueUnitResolvedColor(tokens[j])) {
                    // color
                    if (hasColor) {
                        return false;
                    }
                    shadow.multiValue()->push_back(temp);
                    hasColor = true;
                    currentShadowSize++;
                    j++;

                } else if (tokens[j].equals("inset")) {
                    if (hasInset == true || boxShadow == false) {
                        return false;
                    }
                    temp.setKeywordValue(
                        String::fromUTF8(tokens[j].data(), tokens[j].size()));
                    shadow.multiValue()->push_back(temp);
                    hasInset = true;
                    currentShadowSize++;
                    j++;
                } else {
                    return false;
                }
            }

            if (!didParseLength) {
                return false;
            }

            // Serialize in the canonical order whatever order was written:
            // color, lengths, then `inset`.
            ValueList* parts = shadow.multiValue();
            std::stable_sort(
                parts->begin(), parts->end(),
                [](const CSSStyleValuePair& a, const CSSStyleValuePair& b) {
                    auto rank = [](const CSSStyleValuePair& v) {
                        switch (v.valueKind()) {
                        case ValueKind::ValueListKind:
                            return 1;
                        case ValueKind::KeywordValueKind:
                            return 2;
                        default:
                            return 0;
                        }
                    };
                    return rank(a) < rank(b);
                });

            multiValue()->push_back(shadow);
            isValid = true;
            i = j;
        }
        return isValid;
    }
    return false;
}

bool CSSStyleValuePair::updateValueTextShadow(Document* document,
                                              const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    // none | [ <offset-x> <offset-y> <blur-radius>? && <color>? ]#
    // initial : none
    return updateValueShadow(tokens, false);
}

bool CSSStyleValuePair::updateValueBoxShadow(Document* document,
                                             const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    //  none | [inset? && [ <offset-x> <offset-y> <blur-radius>?
    //  <spread-radius>? <color>? ] ]#
    // initial : none
    return updateValueShadow(tokens, true);
}

bool CSSStyleValuePair::updateValueTextDecorationLine(
    Document* document, const CSSTokenVector& tokens)
{
    if (tokens.size() < 1) {
        return false;
    }

    m_valueKind = CSSStyleValuePair::ValueListKind;
    m_value.m_multiValue = new ValueList(Separator::SpaceSeparator);
    std::set<TextDecorationLineValue> set;
    for (size_t i = 0; i < tokens.size(); i++) {
        const CSSTokenValue& value = tokens[i];
        TextDecorationLineValue v;

        if (value.equals("none")) {
            v = TextDecorationLineValue::NoneTextDecorationLineValue;
        } else if (value.equals("underline")) {
            v = TextDecorationLineValue::UnderlineTextDecorationLineValue;
        } else if (value.equals("line-through")) {
            v = TextDecorationLineValue::LineThroughTextDecorationLineValue;
        } else if (value.equals("overline")) {
            v = TextDecorationLineValue::OverlineTextDecorationLineValue;
            return false; // unsupported yet
        } else if (value.equals("blink")) {
            v = TextDecorationLineValue::BlinkTextDecorationLineValue;
            return false; // unsupported yet
        } else {
            return false;
        }

        if (set.find(v) == set.end()) {
            CSSStyleValuePair p;
            p.setTextDecorationLineValue(v);
            m_value.m_multiValue->push_back(p);
            set.insert(v);
        } else {
            return false; // invalid when duplicate inputs are given
        }
    }
    // `none` stands alone.
    if (tokens.size() > 1 &&
        set.count(TextDecorationLineValue::NoneTextDecorationLineValue)) {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueTextDecorationColor(
    Document* document, const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::ColorValueKind;

    if (value.equals("currentcolor")) {
        return CSSPropertyParser::parseNamedColor(value, this);
    } else if (value.equals("transparent")) {
        m_value.m_color = Unit::Color(0, 0, 0, 0);
        return true;
    } else {
        return updateValueColor(document, tokens);
    }
    return false;
}

bool CSSStyleValuePair::updateValueTextDecorationStyle(
    Document* document, const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::TextDecorationStyleValueKind;

    if (value.equals("solid")) {
        m_value.m_textDecorationStyle =
            TextDecorationStyleValue::SolidTextDecorationStyleValue;
    } else if (value.equals("double")) {
        m_value.m_textDecorationStyle =
            TextDecorationStyleValue::DoubleTextDecorationStyleValue;
        return false; // unsupported yet
    } else if (value.equals("dotted")) {
        m_value.m_textDecorationStyle =
            TextDecorationStyleValue::DottedTextDecorationStyleValue;
        return false; // unsupported yet
    } else if (value.equals("dashed")) {
        m_value.m_textDecorationStyle =
            TextDecorationStyleValue::DashedTextDecorationStyleValue;
        return false; // unsupported yet
    } else if (value.equals("wavy")) {
        m_value.m_textDecorationStyle =
            TextDecorationStyleValue::WavyTextDecorationStyleValue;
        return false; // unsupported yet
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueTextUnderlinePosition(
    Document* document, const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::TextUnderlinePositionValueKind;

    if (value.equals("auto")) {
        m_value.m_textUnderlinePosition =
            TextUnderlinePositionValue::AutoTextUnderlinePositionValue;
    } else if (value.equals("under")) {
        m_value.m_textUnderlinePosition =
            TextUnderlinePositionValue::UnderTextUnderlinePositionValue;
        return false; // unsupported yet
    } else if (value.equals("left")) {
        m_value.m_textUnderlinePosition =
            TextUnderlinePositionValue::LeftTextUnderlinePositionValue;
        return false; // unsupported yet
    } else if (value.equals("right")) {
        m_value.m_textUnderlinePosition =
            TextUnderlinePositionValue::RightTextUnderlinePositionValue;
        return false; // unsupported yet
    } else {
        return false;
    }

    return true;
}

bool CSSStyleValuePair::updateValueContentVisibility(
    Document* document, const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::ContentVisibilityValueKind;

    if (value.equals("visible")) {
        m_value.m_contentVisibility =
            ContentVisibilityValue::VisibleContentVisibilityValue;
    } else if (value.equals("auto")) {
        m_value.m_contentVisibility =
            ContentVisibilityValue::AutoContentVisibilityValue;
    } else if (value.equals("hidden")) {
        m_value.m_contentVisibility =
            ContentVisibilityValue::HiddenContentVisibilityValue;
    } else {
        return false;
    }

    return true;
}

bool CSSStyleValuePair::updateValueResize(Document* document,
                                          const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::ResizeValueKind;

    if (value.equals("none")) {
        m_value.m_resize = ResizeValue::NoneResizeValue;
    } else if (value.equals("both")) {
        m_value.m_resize = ResizeValue::BothResizeValue;
        return false; // unsupported yet
    } else if (value.equals("horizontal")) {
        m_value.m_resize = ResizeValue::HorizontalResizeValue;
        return false; // unsupported yet
    } else if (value.equals("vertical")) {
        m_value.m_resize = ResizeValue::VerticalResizeValue;
        return false; // unsupported yet
    } else if (value.equals("block")) {
        m_value.m_resize = ResizeValue::BlockResizeValue;
        return false; // unsupported yet
    } else if (value.equals("inline")) {
        m_value.m_resize = ResizeValue::InlineResizeValue;
        return false; // unsupported yet
    } else {
        return false;
    }

    return true;
}

bool CSSStyleValuePair::updateValueTextAlign(Document* document,
                                             const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    if (value.equals("start")) {
        m_valueKind = CSSStyleValuePair::ValueKind::TextAlignValueKind;
        m_value.m_textAlign = TextAlignValue::StartTextAlignValue;
    } else if (value.equals("end")) {
        m_valueKind = CSSStyleValuePair::ValueKind::TextAlignValueKind;
        m_value.m_textAlign = TextAlignValue::EndTextAlignValue;
    } else if (value.equals("left")) {
        m_valueKind = CSSStyleValuePair::ValueKind::TextAlignValueKind;
        m_value.m_textAlign = TextAlignValue::LeftTextAlignValue;
    } else if (value.equals("center")) {
        m_valueKind = CSSStyleValuePair::ValueKind::TextAlignValueKind;
        m_value.m_textAlign = TextAlignValue::CenterTextAlignValue;
    } else if (value.equals("right")) {
        m_valueKind = CSSStyleValuePair::ValueKind::TextAlignValueKind;
        m_value.m_textAlign = TextAlignValue::RightTextAlignValue;
    } else if (value.equals("-webkit-center") || value.equals("-moz-center")) {
        m_valueKind = CSSStyleValuePair::ValueKind::TextAlignValueKind;
        m_value.m_textAlign = TextAlignValue::WebKitCenterTextAlignValue;
    } else if (value.equals("-internal-center")) {
        m_valueKind = CSSStyleValuePair::ValueKind::TextAlignValueKind;
        m_value.m_textAlign = TextAlignValue::InternalCenterTextAlignValue;
    } else if (value.equals("justify")) {
        m_valueKind = CSSStyleValuePair::ValueKind::TextAlignValueKind;
        m_value.m_textAlign = TextAlignValue::JustifyTextAlignValue;
    } else if (value.equals("justify-all")) {
        m_valueKind = CSSStyleValuePair::ValueKind::TextAlignValueKind;
        m_value.m_textAlign = TextAlignValue::JustifyAllTextAlignValue;
    } else if (value.equals("match-parent")) {
        m_valueKind = CSSStyleValuePair::ValueKind::TextAlignValueKind;
        m_value.m_textAlign = TextAlignValue::MatchParentTextAlignValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueTextAlignLast(Document* document,
                                                 const CSSTokenVector& tokens)
{
    // https://drafts.csswg.org/css-text-3/#text-align-last-property
    if (tokens.size() != 1) {
        return false;
    }

    static const struct {
        const char* name;
        TextAlignLastValue value;
    } keywords[] = {
        { "auto", AutoTextAlignLastValue },
        { "start", StartTextAlignLastValue },
        { "end", EndTextAlignLastValue },
        { "left", LeftTextAlignLastValue },
        { "right", RightTextAlignLastValue },
        { "center", CenterTextAlignLastValue },
        { "justify", JustifyTextAlignLastValue },
        { "match-parent", MatchParentTextAlignLastValue },
    };
    for (const auto& keyword : keywords) {
        if (tokens[0].equals(keyword.name)) {
            m_valueKind = CSSStyleValuePair::ValueKind::TextAlignLastValueKind;
            m_value.m_textAlignLast = keyword.value;
            return true;
        }
    }
    return false;
}

bool CSSStyleValuePair::updateValueTextJustify(Document* document,
                                               const CSSTokenVector& tokens)
{
    // https://drafts.csswg.org/css-text-3/#text-justify-property
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::TextJustifyValueKind;
    if (value.equals("auto")) {
        m_value.m_textJustify = AutoTextJustifyValue;
    } else if (value.equals("none")) {
        m_value.m_textJustify = NoneTextJustifyValue;
    } else if (value.equals("inter-word")) {
        m_value.m_textJustify = InterWordTextJustifyValue;
    } else if (value.equals("inter-character") || value.equals("distribute")) {
        // `distribute` is a legacy value computing to `inter-character`.
        m_value.m_textJustify = InterCharacterTextJustifyValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueTextTransform(Document* document,
                                                 const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    if (value.equals("none")) {
        m_valueKind = CSSStyleValuePair::ValueKind::TextTransformValueKind;
        m_value.m_textTransform = TextTransformValue::NoneTextTransformValue;
    } else if (value.equals("capitalize")) {
        m_valueKind = CSSStyleValuePair::ValueKind::TextTransformValueKind;
        m_value.m_textTransform =
            TextTransformValue::CapitalizeTextTransformValue;
    } else if (value.equals("uppercase")) {
        m_valueKind = CSSStyleValuePair::ValueKind::TextTransformValueKind;
        m_value.m_textTransform =
            TextTransformValue::UppercaseTextTransformValue;
    } else if (value.equals("lowercase")) {
        m_valueKind = CSSStyleValuePair::ValueKind::TextTransformValueKind;
        m_value.m_textTransform =
            TextTransformValue::LowercaseTextTransformValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueTextOverflow(Document* document,
                                                const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    CSSPropertyParser parser(value);
    m_valueKind = CSSStyleValuePair::ValueKind::TextOverflowValueKind;

    String* stringValue = String::emptyString;
    if (value.equals("clip")) {
        m_value.m_textOverflowData =
            new TextOverflowData(TextOverflowValue::TextOverflowClipValue);
    } else if (value.equals("ellipsis")) {
        m_value.m_textOverflowData =
            new TextOverflowData(TextOverflowValue::TextOverflowEllipsisValue);
    } else if (parser.parseContentString(value.data(), value.length(),
                                         &(stringValue))) {
        m_value.m_textOverflowData = new TextOverflowData(stringValue);
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueTextIndent(Document* document,
                                              const CSSTokenVector& tokens)
{
    return updateValueLength(tokens, CSSPropertyParser::AllowNegative |
                                         CSSPropertyParser::AllowPercent);
}

bool CSSStyleValuePair::updateValueUnicodeBidi(Document* document,
                                               const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    if (value.equals("normal")) {
        m_value.m_unicodeBidi = UnicodeBidiValue::NormalUnicodeBidiValue;
        m_valueKind = CSSStyleValuePair::ValueKind::UnicodeBidiValueKind;
    } else if (value.equals("embed")) {
        m_value.m_unicodeBidi = UnicodeBidiValue::EmbedUnicodeBidiValue;
        m_valueKind = CSSStyleValuePair::ValueKind::UnicodeBidiValueKind;
    } else if (value.equals("isolate")) {
        m_value.m_unicodeBidi = UnicodeBidiValue::IsolateUnicodeBidiValue;
        m_valueKind = CSSStyleValuePair::ValueKind::UnicodeBidiValueKind;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueVisibility(Document* document,
                                              const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    m_valueKind = CSSStyleValuePair::ValueKind::VisibilityValueKind;
    const CSSTokenValue& value = tokens[0];
    if (value.equals("visible")) {
        m_value.m_visibility = VisibilityValue::VisibleVisibilityValue;
    } else if (value.equals("hidden")) {
        m_value.m_visibility = VisibilityValue::HiddenVisibilityValue;
    } else if (value.equals("collapse")) {
        m_value.m_visibility = VisibilityValue::CollapseVisibilityValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueImageRendering(Document* document,
                                                  const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    m_valueKind = CSSStyleValuePair::ValueKind::ImageRenderingValueKind;
    const CSSTokenValue& value = tokens[0];
    if (value.equals("auto")) {
        m_value.m_imageRendering = ImageRenderingValue::ImageRenderingAutoValue;
    } else if (value.equals("crisp-edges")) {
        m_value.m_imageRendering =
            ImageRenderingValue::ImageRenderingCrispEdgesValue;
    } else if (value.equals("pixelated")) {
        m_value.m_imageRendering =
            ImageRenderingValue::ImageRenderingPixelatedValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueZIndex(Document* document,
                                          const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const char* value = tokens[0].data();
    int32_t val = 0;
    if (compareCString("auto", value)) {
        m_valueKind = CSSStyleValuePair::ValueKind::Auto;
    } else if (CSSPropertyParser::parseInt32(
                   value, CSSPropertyParser::AllowNegative, this)) {
        return true;
    } else {
        // <integer> accepts a number-typed math function (css-values-4
        // #calc-type-checking); unit-carrying terms fail the type check.
        return updateValueUnitCalc(
            tokens[0], CSSStyleValuePair::CalcParserOption::NumberParser,
            CSSPropertyParser::AllowNegative);
    }

    return true;
}

bool CSSStyleValuePair::updateValueBorderCollapse(Document* document,
                                                  const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::BorderCollapseValueKind;
    if (value.equals("separate")) {
        m_value.m_borderCollapse =
            BorderCollapseValue::SeparateBorderCollapseValue;
    } else if (value.equals("collapse")) {
        m_value.m_borderCollapse =
            BorderCollapseValue::CollapseBorderCollapseValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueBorderSpacing(Document* document,
                                                 const CSSTokenVector& tokens)
{
    // <length> <length>? | inherit,
    // Initial : 0, Percentages: N/A, lengths may not be negative.
    if (tokens.size() == 1) {
        return updateValueUnitLengthOrCalc(tokens[0], 0);
    } else if (tokens.size() == 2) {
        const CSSTokenValue& first = tokens[0];
        const CSSTokenValue& second = tokens[1];
        // Each value keeps its own kind: a length or a calc().
        CSSStyleValuePair horizontal, vertical;
        // A var() inside a calc() is left to whole-value substitution.
        if (horizontal.updateValueUnitLengthOrCalc(first, 0) &&
            vertical.updateValueUnitLengthOrCalc(second, 0) &&
            !horizontal.hasUnresolvedVarReference() &&
            !vertical.hasUnresolvedVarReference()) {
            m_valueKind = CSSStyleValuePair::ValueKind::ValueListKind;
            m_value.m_multiValue = new ValueList(Separator::SpaceSeparator);
            m_value.m_multiValue->push_back(horizontal);
            m_value.m_multiValue->push_back(vertical);
            return true;
        }
    }
    return false;
}

bool CSSStyleValuePair::updateValueCaptionSide(Document* document,
                                               const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::CaptionSideValueKind;
    if (value.equals("top")) {
        m_value.m_captionSide = CaptionSideValue::TopCaptionSideValue;
    } else if (value.equals("bottom")) {
        m_value.m_captionSide = CaptionSideValue::BottomCaptionSideValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueEmptyCells(Document* document,
                                              const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::EmptyCellsValueKind;
    if (value.equals("show")) {
        m_value.m_emptyCells = EmptyCellsValue::ShowEmptyCellsValue;
    } else if (value.equals("hide")) {
        m_value.m_emptyCells = EmptyCellsValue::HideEmptyCellsValue;
    } else {
        return false;
    }
    return true;
}

// CSS Overflow 5: none | before | after. The editor's draft adds the
// tentative "tabs" switch (`after tabs`), which opts the generated group
// into the carousel tab semantics; it is accepted here and stored as the
// plain before/after value until the tab semantics land.
bool CSSStyleValuePair::updateValueScrollMarkerGroup(
    Document* document, const CSSTokenVector& tokens)
{
    if (tokens.size() == 0 || tokens.size() > 2) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::ScrollMarkerGroupValueKind;
    if (value.equals("none")) {
        if (tokens.size() == 2) {
            return false;
        }
        m_value.m_scrollMarkerGroup =
            ScrollMarkerGroupValue::NoneScrollMarkerGroupValue;
    } else if (value.equals("before")) {
        m_value.m_scrollMarkerGroup =
            ScrollMarkerGroupValue::BeforeScrollMarkerGroupValue;
    } else if (value.equals("after")) {
        m_value.m_scrollMarkerGroup =
            ScrollMarkerGroupValue::AfterScrollMarkerGroupValue;
    } else {
        return false;
    }
    if (tokens.size() == 2) {
        if (!tokens[1].equals("tabs")) {
            return false;
        }
    }
    return true;
}

bool CSSStyleValuePair::updateValueTableLayout(Document* document,
                                               const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::TableLayoutValueKind;
    if (value.equals("auto")) {
        m_value.m_tableLayout = TableLayoutValue::AutoTableLayoutValue;
    } else if (value.equals("fixed")) {
        m_value.m_tableLayout = TableLayoutValue::FixedTableLayoutValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueBoxSizing(Document* document,
                                             const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::BoxSizingValueKind;
    if (value.equals("content-box")) {
        m_value.m_boxSizing = BoxSizingValue::ContentBoxBoxSizingValue;
    } else if (value.equals("border-box")) {
        m_value.m_boxSizing = BoxSizingValue::BorderBoxBoxSizingValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueUnitFlexDirection(const CSSTokenValue& value)
{
    m_valueKind = CSSStyleValuePair::ValueKind::FlexDirectionValueKind;
    if (value.equals("row")) {
        m_value.m_flexDirection = FlexDirectionValue::RowFlexDirectionValue;
    } else if (value.equals("row-reverse")) {
        m_value.m_flexDirection =
            FlexDirectionValue::RowReverseFlexDirectionValue;
    } else if (value.equals("column")) {
        m_value.m_flexDirection = FlexDirectionValue::ColumnFlexDirectionValue;
    } else if (value.equals("column-reverse")) {
        m_value.m_flexDirection =
            FlexDirectionValue::ColumnReverseFlexDirectionValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueFlexDirection(Document* document,
                                                 const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    return updateValueUnitFlexDirection(value);
}

bool CSSStyleValuePair::updateValueBoxOrient(Document* document,
                                             const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    if (value.equals("horizontal")) {
        m_value.m_boxOrient = BoxOrientValue::HorizontalBoxOrientValue;
    } else if (value.equals("vertical")) {
        m_value.m_boxOrient = BoxOrientValue::VerticalBoxOrientValue;
    } else {
        return false;
    }

    m_valueKind = CSSStyleValuePair::ValueKind::BoxOrientValueKind;
    return true;
}

bool CSSStyleValuePair::updateValueUnitFlexWrap(const CSSTokenValue& value)
{
    m_valueKind = CSSStyleValuePair::ValueKind::FlexWrapValueKind;
    if (value.equals("nowrap")) {
        m_value.m_flexWrap = FlexWrapValue::NoWrapFlexWrapValue;
    } else if (value.equals("wrap")) {
        m_value.m_flexWrap = FlexWrapValue::WrapFlexWrapValue;
    } else if (value.equals("wrap-reverse")) {
        m_value.m_flexWrap = FlexWrapValue::WrapReverseFlexWrapValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueFlexWrap(Document* document,
                                            const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    return updateValueUnitFlexWrap(value);
}

bool CSSStyleValuePair::updateValueOrder(Document* document,
                                         const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const char* token = tokens[0].data();
    return CSSPropertyParser::parseInt32(
        token, CSSPropertyParser::AllowNegative, this);
}

bool CSSStyleValuePair::updateValueJustifyContent(Document* document,
                                                  const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::JustifyContentValueKind;
    if (value.equals("normal")) {
        m_value.m_justifyContent =
            JustifyContentValue::NormalJustifyContentValue;
    } else if (value.equals("flex-start")) {
        m_value.m_justifyContent =
            JustifyContentValue::FlexStartJustifyContentValue;
    } else if (value.equals("flex-end")) {
        m_value.m_justifyContent =
            JustifyContentValue::FlexEndJustifyContentValue;
    } else if (value.equals("start")) {
        m_value.m_justifyContent =
            JustifyContentValue::StartJustifyContentValue;
    } else if (value.equals("center")) {
        m_value.m_justifyContent =
            JustifyContentValue::CenterJustifyContentValue;
    } else if (value.equals("end")) {
        m_value.m_justifyContent = JustifyContentValue::EndJustifyContentValue;
    } else if (value.equals("space-between")) {
        m_value.m_justifyContent =
            JustifyContentValue::SpaceBetweenJustifyContentValue;
    } else if (value.equals("space-around")) {
        m_value.m_justifyContent =
            JustifyContentValue::SpaceAroundJustifyContentValue;
    } else if (value.equals("stretch")) {
        m_value.m_justifyContent =
            JustifyContentValue::StretchJustifyContentValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueUnitAlignItem(const CSSTokenValue& value)
{
    m_valueKind = CSSStyleValuePair::ValueKind::AlignItemValueKind;
    if (value.equals("flex-start")) {
        m_value.m_alignItem = AlignItemValue::FlexStartAlignItemValue;
    } else if (value.equals("flex-end")) {
        m_value.m_alignItem = AlignItemValue::FlexEndAlignItemValue;
    } else if (value.equals("start")) {
        m_value.m_alignItem = AlignItemValue::StartAlignItemValue;
    } else if (value.equals("center")) {
        m_value.m_alignItem = AlignItemValue::CenterAlignItemValue;
    } else if (value.equals("end")) {
        m_value.m_alignItem = AlignItemValue::EndAlignItemValue;
    } else if (value.equals("baseline")) {
        m_value.m_alignItem = AlignItemValue::BaselineAlignItemValue;
    } else if (value.equals("stretch")) {
        m_value.m_alignItem = AlignItemValue::StretchAlignItemValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueAlignItems(Document* document,
                                              const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    return updateValueUnitAlignItem(value);
}

bool CSSStyleValuePair::updateValueAlignSelf(Document* document,
                                             const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    if (value.equals("auto")) {
        m_valueKind = CSSStyleValuePair::ValueKind::Auto;
        return true;
    }
    return updateValueAlignItems(document, tokens);
}

bool CSSStyleValuePair::updateValueJustifyItems(Document* document,
                                                const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    if (value.equals("normal") || value.equals("legacy")) {
        // In a grid container 'normal' behaves as 'stretch'; 'legacy' with no
        // following keyword computes to 'normal'.
        // https://www.w3.org/TR/css-align-3/#propdef-justify-items
        m_valueKind = CSSStyleValuePair::ValueKind::AlignItemValueKind;
        m_value.m_alignItem = AlignItemValue::StretchAlignItemValue;
        return true;
    }
    return updateValueUnitAlignItem(value);
}

bool CSSStyleValuePair::updateValueJustifySelf(Document* document,
                                               const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    if (value.equals("auto")) {
        m_valueKind = CSSStyleValuePair::ValueKind::Auto;
        return true;
    }
    // `legacy` belongs to justify-items only.
    if (value.equals("legacy")) {
        return false;
    }
    return updateValueJustifyItems(document, tokens);
}

bool CSSStyleValuePair::updateValueAlignContent(Document* document,
                                                const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::AlignContentValueKind;
    if (value.equals("flex-start")) {
        m_value.m_alignContent = AlignContentValue::FlexStartAlignContentValue;
    } else if (value.equals("flex-end")) {
        m_value.m_alignContent = AlignContentValue::FlexEndAlignContentValue;
    } else if (value.equals("center")) {
        m_value.m_alignContent = AlignContentValue::CenterAlignContentValue;
    } else if (value.equals("space-between")) {
        m_value.m_alignContent =
            AlignContentValue::SpaceBetweenAlignContentValue;
    } else if (value.equals("space-around")) {
        m_value.m_alignContent =
            AlignContentValue::SpaceAroundAlignContentValue;
    } else if (value.equals("stretch")) {
        m_value.m_alignContent = AlignContentValue::StretchAlignContentValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueFlexGrow(Document* document,
                                            const CSSTokenVector& tokens)
{
    return updateValueNumber(tokens, 0);
}

bool CSSStyleValuePair::updateValueUnitFlexGrow(const CSSTokenValue& value)
{
    return updateValueUnitNumber(value, 0);
}

bool CSSStyleValuePair::updateValueFlexShrink(Document* document,
                                              const CSSTokenVector& tokens)
{
    return updateValueNumber(tokens, 0);
}

bool CSSStyleValuePair::updateValueUnitFlexShrink(const CSSTokenValue& value)
{
    return updateValueUnitNumber(value, 0);
}

bool CSSStyleValuePair::updateValueFlexBasis(Document* document,
                                             const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    return updateValueUnitFlexBasis(value);
}

bool CSSStyleValuePair::updateValueUnitFlexBasis(const CSSTokenValue& value)
{
    if (value.equals("content")) {
        m_valueKind = CSSStyleValuePair::ValueKind::FlexBasisValueKind;
        m_value.m_flexBasis = FlexBasisValue::ContentFlexBasisValue;
    } else if (value.equals("auto")) {
        m_valueKind = CSSStyleValuePair::ValueKind::FlexBasisValueKind;
        m_value.m_flexBasis = FlexBasisValue::AutoFlexBasisValue;
    } else {
        return updateValueUnitLengthOrCalc(value,
                                           CSSPropertyParser::AllowPercent |
                                               CSSPropertyParser::AllowAuto);
    }
    return true;
}

static CSSTransformFunction::Kind transformFunctionKind(
    const CSSTokenValue& name)
{
    if (name == "matrix") {
        return CSSTransformFunction::Kind::Matrix;
    } else if (name == "matrix3d") {
        return CSSTransformFunction::Kind::Matrix3D;
    } else if (name == "translate") {
        return CSSTransformFunction::Kind::Translate;
    } else if (name == "translate3d") {
        return CSSTransformFunction::Kind::Translate3D;
    } else if (name == "translatex") {
        return CSSTransformFunction::Kind::TranslateX;
    } else if (name == "translatey") {
        return CSSTransformFunction::Kind::TranslateY;
    } else if (name == "translatez") {
        return CSSTransformFunction::Kind::TranslateZ;
    } else if (name == "scale") {
        return CSSTransformFunction::Kind::Scale;
    } else if (name == "scale3d") {
        return CSSTransformFunction::Kind::Scale3D;
    } else if (name == "scalex") {
        return CSSTransformFunction::Kind::ScaleX;
    } else if (name == "scaley") {
        return CSSTransformFunction::Kind::ScaleY;
    } else if (name == "scalez") {
        return CSSTransformFunction::Kind::ScaleZ;
    } else if (name == "rotate") {
        return CSSTransformFunction::Kind::Rotate;
    } else if (name == "rotatez") {
        return CSSTransformFunction::Kind::RotateZ;
    } else if (name == "rotate3d") {
        return CSSTransformFunction::Kind::Rotate3D;
    } else if (name == "skew") {
        return CSSTransformFunction::Kind::Skew;
    } else if (name == "skewx") {
        return CSSTransformFunction::Kind::SkewX;
    } else if (name == "skewy") {
        return CSSTransformFunction::Kind::SkewY;
    } else if (name == "perspective") {
        return CSSTransformFunction::Kind::Perspective;
    } else {
        return CSSTransformFunction::Kind::None;
    }
}

bool CSSStyleValuePair::updateTransformUnit(CSSTransformFunction::Kind fkind,
                                            TransformUnit units[16],
                                            int& minArgCnt, int& maxArgCnt)
{
    // https://drafts.csswg.org/css-transforms/#two-d-transform-functions
    // https://drafts.csswg.org/css-transforms-2/#three-d-transform-functions
    switch (fkind) {
    case CSSTransformFunction::Kind::Matrix:
        units[0] = units[1] = units[2] = units[3] = units[4] = units[5] =
            TransformUnit::Number;
        minArgCnt = maxArgCnt = 6;
        break;
    case CSSTransformFunction::Kind::Matrix3D:
        units[0] = units[1] = units[2] = units[3] = units[4] = units[5] =
            units[6] = units[7] = units[8] = units[9] = units[10] = units[11] =
                units[12] = units[13] = units[14] = units[15] =
                    TransformUnit::Number;
        minArgCnt = maxArgCnt = 16;
        break;
    case CSSTransformFunction::Kind::Translate:
        maxArgCnt = 2;
        units[0] = units[1] = TransformUnit::TranslationValue;
        break;
    case CSSTransformFunction::Kind::Translate3D:
        units[0] = units[1] = TransformUnit::TranslationValue;
        units[2] = TransformUnit::Length;
        maxArgCnt = 3;
        break;
    case CSSTransformFunction::Kind::TranslateX:
    case CSSTransformFunction::Kind::TranslateY:
        units[0] = TransformUnit::TranslationValue;
        break;
    case CSSTransformFunction::Kind::TranslateZ:
        units[0] = TransformUnit::Length;
        break;
    case CSSTransformFunction::Kind::Scale:
        units[0] = units[1] = TransformUnit::Number;
        maxArgCnt = 2;
        break;
    case CSSTransformFunction::Kind::Scale3D:
        units[0] = units[1] = units[2] = TransformUnit::Number;
        maxArgCnt = 3;
        break;
    case CSSTransformFunction::Kind::ScaleX:
    case CSSTransformFunction::Kind::ScaleY:
    case CSSTransformFunction::Kind::ScaleZ:
        units[0] = TransformUnit::Number;
        break;
    case CSSTransformFunction::Kind::Rotate:
        units[0] = TransformUnit::Angle;
        units[1] = units[2] = TransformUnit::Length;
        maxArgCnt = 3;
        break;
    case CSSTransformFunction::Kind::RotateZ:
        units[0] = TransformUnit::Angle;
        minArgCnt = maxArgCnt = 1;
        break;
    case CSSTransformFunction::Kind::Rotate3D:
        units[0] = units[1] = units[2] = TransformUnit::Number;
        units[3] = TransformUnit::Angle;
        minArgCnt = maxArgCnt = 4;
        break;
    case CSSTransformFunction::Kind::Skew:
        units[0] = units[1] = TransformUnit::Angle;
        maxArgCnt = 2;
        break;
    case CSSTransformFunction::Kind::SkewX:
    case CSSTransformFunction::Kind::SkewY:
        units[0] = TransformUnit::Angle;
        break;
    case CSSTransformFunction::Kind::Perspective:
        units[0] = TransformUnit::Number;
        break;
    case CSSTransformFunction::Kind::None:
        return false;
    }
    return true;
}

bool CSSStyleValuePair::addTransformValueToList(
    const CSSTokenVector& transformValueTokens,
    CSSTokenVector& transformValueList)
{
    for (size_t i = 0; i < transformValueTokens.size(); i++) {
        const CSSTokenValue& value = transformValueTokens[i];
        if (value.equals(",")) {
            if (i == 0 || i == transformValueTokens.size() - 1) {
                return false;
            }
        } else {
            transformValueList.push_back(value);
        }
    }
    return true;
}

bool CSSStyleValuePair::updateValueTransformFunction(
    const CSSTokenValue& transformValue, CSSTransformFunction::Kind fkind,
    bool canIgnoreUnit, ValueList* values)
{
    TransformUnit units[16] = {
        TransformUnit::Number,
    };
    int minArgCnt = 1, maxArgCnt = 1;
    if (!updateTransformUnit(fkind, units, minArgCnt, maxArgCnt)) {
        return false;
    }

    CSSTokenVector transformValueTokens;
    CSSStyleDeclaration::tokenizeCSSValue(transformValueTokens,
                                          transformValue.data(),
                                          transformValue.size(), ",", 1);

    CSSTokenVector transformValueList;
    if (!addTransformValueToList(transformValueTokens, transformValueList)) {
        return false;
    }

    uint8_t option = canIgnoreUnit ? CSSPropertyParser::AllowWithoutUnit : 0;
    int valueListSize = (int)transformValueList.size();
    int idx = 0;
    for (; idx < maxArgCnt && idx < valueListSize; idx++) {
        TransformUnit unit = units[idx];
        CSSStyleValuePair ret;

        if (hasValidVarFunction(transformValueList[idx])) {
            ret.setValueKind(
                CSSStyleValuePair::ValueKind::VarFunctionValueKind);
            if (transformValueList[idx].startsWith("calc(")) {
                ret.setTemporaryValueKind(ValueKind::CalcValueKind);
            }

            ret.setValue(String::fromUTF8(transformValueList[idx].data(),
                                          transformValueList[idx].size()));

            values->emplace_back(ret);
        } else if (unit == TransformUnit::Number &&
                   ret.updateValueUnitNumber(
                       transformValueList[idx].trim(),
                       CSSPropertyParser::AllowNegative)) {
            values->emplace_back(ret);
        } else if (!canIgnoreUnit && unit == TransformUnit::Number &&
                   (fkind == CSSTransformFunction::Kind::Scale ||
                    fkind == CSSTransformFunction::Kind::ScaleX ||
                    fkind == CSSTransformFunction::Kind::ScaleY) &&
                   ret.updateValueUnitCalc(transformValueList[idx].trim(),
                                           NumberParser,
                                           CSSPropertyParser::AllowNegative)) {
            // CSS Values 4 accepts math functions in number positions.
            // The legacy SVG attribute grammar only takes number literals
            // (CSS Transforms 1 #svg-syntax).
            values->emplace_back(ret);
        } else if (unit == TransformUnit::Angle &&
                   ret.updateValueUnitAngleOrCalc(
                       transformValueList[idx].trim(),
                       option | CSSPropertyParser::AllowNegative)) {
            values->emplace_back(ret);
        } else if (unit == TransformUnit::Length &&
                   ret.updateValueUnitLengthOrCalc(
                       transformValueList[idx].trim(),
                       option | CSSPropertyParser::AllowNegative)) {
            values->emplace_back(ret);
        } else if (unit == TransformUnit::TranslationValue &&
                   ret.updateValueUnitLengthOrCalc(
                       transformValueList[idx].trim(),
                       option | CSSPropertyParser::AllowNegative |
                           CSSPropertyParser::AllowPercent)) {
            values->emplace_back(ret);
        } else {
            return false;
        }
    }
    if (idx < minArgCnt) {
        return false;
    }

    return true;
}

bool CSSStyleValuePair::updateValueTransform(const CSSTokenVector& tokens,
                                             bool canIgnoreUnit, Separator sep)
{
    if (tokens.size() == 1 && tokens[0].equals("none")) {
        m_valueKind = CSSStyleValuePair::ValueKind::None;
        return true;
    } else {
        m_valueKind = CSSStyleValuePair::ValueKind::TransformFunctions;
        m_value.m_transforms = new CSSTransformFunctions();

        for (unsigned i = 0; i < tokens.size(); i++) {
            CSSPropertyParser parser((char*)tokens[i].data(),
                                     tokens[i].length());

            CSSTokenValue name;
            if (parser.consumeString(0)) {
                name = parser.parsedString();
                if (parser.consumeIfNext('X')) {
                    name += 'x';
                } else if (parser.consumeIfNext('Y')) {
                    name += (char)'y';
                } else if (parser.consumeIfNext('Z')) {
                    name += (char)'z';
                }
            } else {
                return false;
            }

            parser.consumeWhitespaces();
            parser.consumeParenthesisBlock();
            parser.consumeWhitespaces();
            if (!parser.isEnd()) {
                return false;
            }

            Optional<CSSTokenValue> transformValue = parser.parsedString();
            if (!transformValue) {
                return false;
            }

            CSSTransformFunction::Kind fkind = transformFunctionKind(name);
            if (fkind == CSSTransformFunction::Kind::None) {
                return false;
            }

            ValueList* values = new ValueList(sep);
            if (!updateValueTransformFunction(transformValue.getValue(), fkind,
                                              canIgnoreUnit, values)) {
                return false;
            }
            m_value.m_transforms->emplace_back(fkind, values);
        }
    }

    return true;
}

bool CSSStyleValuePair::updateValueTransformOrigin(const CSSTokenVector& tokens,
                                                   bool canIgnoreUnit)
{
    //  [ left | center | right | top | bottom | <percentage> | <length> ] |
    //  [ left | center | right | <percentage> | <length> ]
    //  [ top | center | bottom | <percentage> | <length> ] <length>? |
    //  [ center | [ left | right ] ] && [ center | [ top | bottom ] ] <length>?

    if (tokens.size() != 1 && tokens.size() != 2 && tokens.size() != 3) {
        return false;
    }

    if (tokens.size() >= 2) {
        const CSSTokenValue& f = tokens[0];
        const CSSTokenValue& s = tokens[1];
        if ((f.equals("left") && s.equals("right")) ||
            (f.equals("right") && s.equals("left")) ||
            (f.equals("top") && s.equals("bottom")) ||
            (f.equals("bottom") && s.equals("top")))
            return false;
    }

    m_valueKind = CSSStyleValuePair::ValueKind::ValueListKind;
    ValueList* values = new ValueList(Separator::SpaceSeparator);

    CSSStyleValuePair xPair(CSSStyleValuePair::ValueKind::SideValueKind,
                            SideValue::CenterSideValue);
    CSSStyleValuePair yPair(CSSStyleValuePair::ValueKind::SideValueKind,
                            SideValue::CenterSideValue);
    CSSStyleValuePair zPair(CSSStyleValuePair::ValueKind::Length, CSSLength(0));

    uint8_t option =
        CSSPropertyParser::AllowPercent | CSSPropertyParser::AllowNegative;
    if (canIgnoreUnit) {
        option |= CSSPropertyParser::AllowWithoutUnit;
    }
    for (unsigned int i = 0; i < std::min(tokens.size(), (size_t)2); i++) {
        const CSSTokenValue& value = tokens[i];
        if (value.equals("left")) {
            xPair.setValue(SideValue::LeftSideValue);
        } else if (value.equals("right")) {
            xPair.setValue(SideValue::RightSideValue);
        } else if (value.equals("center")) {
        } else if (value.equals("top")) {
            yPair.setValue(SideValue::TopSideValue);
        } else if (value.equals("bottom")) {
            yPair.setValue(SideValue::BottomSideValue);
        } else {
            // A <length-percentage> takes its axis from its position, so the
            // other component cannot be a keyword of that same axis.
            if (tokens.size() >= 2) {
                if (i == 0) {
                    if (tokens[1].equals("left") || tokens[1].equals("right")) {
                        return false;
                    }
                } else {
                    if (tokens[0].equals("top") || tokens[0].equals("bottom")) {
                        return false;
                    }
                }
            }

            CSSStyleValuePair ret;
            if (!ret.updateValueUnitLengthOrCalc(value, option)) {
                return false;
            }
            (i == 0 ? xPair : yPair) = ret;
        }
    }

    if (tokens.size() == 3) {
        const CSSTokenValue& s = tokens[2];
        if (!zPair.updateValueUnitLengthOrCalc(s, option)) {
            return false;
        }
        if (zPair.valueKind() == CSSStyleValuePair::ValueKind::Percentage) {
            return false;
        }
    }

    // Always stored as x, y, z, which is the order they are applied in.
    values->push_back(xPair);
    values->push_back(yPair);
    values->push_back(zPair);

    m_value.m_multiValue = values;
    return true;
}

bool CSSStyleValuePair::updateValueFill(Document* document,
                                        const CSSTokenVector& tokens)
{
    if (tokens.size() == 1) {
        const CSSTokenValue& value = tokens[0];
        if (value.equals("none")) {
            m_valueKind = CSSStyleValuePair::ValueKind::None;
            return true;
        }
    }

    if (CSSPropertyParser::parseUrl(tokens[0].data(), tokens[0].length(),
                                    this)) {
        return true;
    } else {
        return updateValueUnitColor(tokens[0]);
    }
}

bool CSSStyleValuePair::updateValueFillOpacity(Document* document,
                                               const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    return updateValueOpacity(document, tokens);
}

bool CSSStyleValuePair::updateValueStopColor(Document* document,
                                             const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);
    if (tokens.size() != 1) {
        return false;
    }

    return updateValueUnitResolvedColor(tokens[0]);
}

bool CSSStyleValuePair::updateValueStopOpacity(Document* document,
                                               const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);
    return updateValueNumber(tokens, CSSPropertyParser::AllowPercent);
}

bool CSSStyleValuePair::updateValueStrokeOpacity(Document* document,
                                                 const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    return updateValueOpacity(document, tokens);
}

bool CSSStyleValuePair::updateValueFillRule(Document* document,
                                            const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::FillRuleValueKind;
    if (value.equals("nonzero")) {
        m_value = FillRuleValue::FillRuleNonZero;
    } else if (value.equals("evenodd")) {
        m_value = FillRuleValue::FillRuleEvenOdd;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueStroke(Document* document,
                                          const CSSTokenVector& tokens)
{
    if (tokens.size() == 1) {
        const CSSTokenValue& value = tokens[0];
        if (value.equals("none")) {
            m_valueKind = CSSStyleValuePair::ValueKind::None;
            return true;
        }
    }
    if (CSSPropertyParser::parseUrl(tokens[0].data(), tokens[0].length(),
                                    this)) {
        return true;
    } else {
        return updateValueUnitColor(tokens[0]);
    }
}

bool CSSStyleValuePair::updateValueStrokeWidth(Document* document,
                                               const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitLengthOrCalc(
        tokens[0],
        CSSPropertyParser::ParserOption::AllowPercent |
            CSSPropertyParser::ParserOption::AllowWithoutUnit,
        LengthOrNumberParser);
}

bool CSSStyleValuePair::updateValueStrokeLineCap(Document* document,
                                                 const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    StringDataOnStackASCII ascii(value.data(), value.length());
    ::Starfish::StrokeLineCap e;
    bool result = stringToStrokeLineCap(&ascii, e);
    if (result) {
        setStrokeLineCapValue(e);
        return true;
    }
    return false;
}

bool CSSStyleValuePair::updateValueStrokeLineJoin(Document* document,
                                                  const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    StringDataOnStackASCII ascii(value.data(), value.length());
    ::Starfish::StrokeLineJoin e;
    bool result = stringToStrokeLineJoin(&ascii, e);
    if (result) {
        setStrokeLineJoinValue(e);
        return true;
    }
    return false;
}

bool CSSStyleValuePair::updateValueStrokeMiterLimit(
    Document* document, const CSSTokenVector& tokens)
{
    return updateValueNumber(tokens, CSSPropertyParser::AllowNone);
}

bool CSSStyleValuePair::updateValueStrokeDasharray(Document* document,
                                                   const CSSTokenVector& tokens)
{
    size_t size = tokens.size();
    if (size < 1) {
        return false;
    }

    m_valueKind = CSSStyleValuePair::ValueKind::ValueListKind;
    ValueList* values = new ValueList(Separator::SpaceSeparator);

    float result = 0.f;
    for (unsigned int i = 0; i < size; i++) {
        CSSTokenValue value = tokens[i];
        if (CSSPropertyParser::parseNumber(value.data(), value.length(), 0,
                                           &result)) {
            values->push_back(CSSStyleValuePair(
                CSSStyleValuePair::ValueKind::Number, (float)result));
        } else {
            return false;
        }
    }
    m_value.m_multiValue = values;
    return true;
}

bool CSSStyleValuePair::updateValueStrokeDashoffset(
    Document* document, const CSSTokenVector& tokens)
{
    // SVG 2 stroke-dashoffset: negative offsets are valid and shift dashes
    // forward along the path.
    return updateValueNumber(tokens, CSSPropertyParser::AllowNone |
                                         CSSPropertyParser::AllowNegative);
}

bool CSSStyleValuePair::updateValueX(Document* document,
                                     const CSSTokenVector& tokens)
{
    return updateValueLength(tokens, CSSPropertyParser::AllowWithoutUnit |
                                         CSSPropertyParser::AllowPercent |
                                         CSSPropertyParser::AllowNegative);
}

bool CSSStyleValuePair::updateValueY(Document* document,
                                     const CSSTokenVector& tokens)
{
    return updateValueLength(tokens, CSSPropertyParser::AllowWithoutUnit |
                                         CSSPropertyParser::AllowPercent |
                                         CSSPropertyParser::AllowNegative);
}

bool CSSStyleValuePair::updateValueX1(Document* document,
                                      const CSSTokenVector& tokens)
{
    return updateValueLength(tokens, CSSPropertyParser::AllowPercent |
                                         CSSPropertyParser::AllowNegative);
}

bool CSSStyleValuePair::updateValueY1(Document* document,
                                      const CSSTokenVector& tokens)
{
    return updateValueLength(tokens, CSSPropertyParser::AllowPercent |
                                         CSSPropertyParser::AllowNegative);
}

bool CSSStyleValuePair::updateValueX2(Document* document,
                                      const CSSTokenVector& tokens)
{
    return updateValueLength(tokens, CSSPropertyParser::AllowPercent |
                                         CSSPropertyParser::AllowNegative);
}

bool CSSStyleValuePair::updateValueY2(Document* document,
                                      const CSSTokenVector& tokens)
{
    return updateValueLength(tokens, CSSPropertyParser::AllowPercent |
                                         CSSPropertyParser::AllowNegative);
}

bool CSSStyleValuePair::updateValueR(Document* document,
                                     const CSSTokenVector& tokens)
{
    return updateValueLength(tokens, CSSPropertyParser::AllowPercent);
}

bool CSSStyleValuePair::updateValueRX(Document* document,
                                      const CSSTokenVector& tokens)
{
    return updateValueLength(tokens, CSSPropertyParser::AllowWithoutUnit |
                                         CSSPropertyParser::AllowPercent);
}

bool CSSStyleValuePair::updateValueRY(Document* document,
                                      const CSSTokenVector& tokens)
{
    return updateValueLength(tokens, CSSPropertyParser::AllowWithoutUnit |
                                         CSSPropertyParser::AllowPercent);
}

bool CSSStyleValuePair::updateValueCX(Document* document,
                                      const CSSTokenVector& tokens)
{
    return updateValueLength(tokens, CSSPropertyParser::AllowWithoutUnit |
                                         CSSPropertyParser::AllowPercent |
                                         CSSPropertyParser::AllowNegative);
}

bool CSSStyleValuePair::updateValueCY(Document* document,
                                      const CSSTokenVector& tokens)
{
    return updateValueLength(tokens, CSSPropertyParser::AllowWithoutUnit |
                                         CSSPropertyParser::AllowPercent |
                                         CSSPropertyParser::AllowNegative);
}

bool CSSStyleValuePair::updateValueFX(Document* document,
                                      const CSSTokenVector& tokens)
{
    return updateValueLength(tokens, CSSPropertyParser::AllowPercent |
                                         CSSPropertyParser::AllowNegative);
}

bool CSSStyleValuePair::updateValueFY(Document* document,
                                      const CSSTokenVector& tokens)
{
    return updateValueLength(tokens, CSSPropertyParser::AllowPercent |
                                         CSSPropertyParser::AllowNegative);
}

bool CSSStyleValuePair::updateValueFR(Document* document,
                                      const CSSTokenVector& tokens)
{
    return updateValueLength(tokens, CSSPropertyParser::AllowPercent);
}

bool CSSStyleValuePair::updateValueOutlineColor(Document* document,
                                                const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitColor(tokens[0]);
}

bool CSSStyleValuePair::updateValueOutlineWidth(Document* document,
                                                const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitBorderWidth(tokens[0]);
}

bool CSSStyleValuePair::updateValueOutlineStyle(Document* document,
                                                const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitOutlineStyle(tokens[0]);
}

bool CSSStyleValuePair::updateValueOutlineOffset(Document* document,
                                                 const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitLengthOrCalc(
        tokens[0], CSSPropertyParser::ParserOption::AllowNegative);
}

static bool isUnicodeRangeHexDigit(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
           (c >= 'A' && c <= 'F');
}

static bool parseUnicodeRange(const std::string& text, char32_t& start,
                              char32_t& end)
{
    // css-syntax-3 <urange>: U+ followed by 1-6 hex digits, optionally ending
    // in '?' wildcards, or two hex values joined by '-'.
    if (text.size() < 3 || (text[0] != 'u' && text[0] != 'U') ||
        text[1] != '+') {
        return false;
    }
    size_t i = 2;
    std::string first;
    while (i < text.size() && isUnicodeRangeHexDigit(text[i])) {
        first += text[i++];
    }
    size_t wildcards = 0;
    while (i < text.size() && text[i] == '?') {
        wildcards++;
        i++;
    }
    if (first.size() + wildcards == 0 || first.size() + wildcards > 6) {
        return false;
    }
    if (wildcards) {
        if (i != text.size()) {
            return false;
        }
        start = std::stoul((first.empty() ? "0" : first) +
                               std::string(wildcards, '0'),
                           nullptr, 16);
        end = std::stoul((first.empty() ? "0" : first) +
                             std::string(wildcards, 'F'),
                         nullptr, 16);
    } else {
        start = end = std::stoul(first, nullptr, 16);
        if (i < text.size()) {
            if (text[i++] != '-') {
                return false;
            }
            std::string second;
            while (i < text.size() && isUnicodeRangeHexDigit(text[i])) {
                second += text[i++];
            }
            if (second.empty() || second.size() > 6 || i != text.size()) {
                return false;
            }
            end = std::stoul(second, nullptr, 16);
        }
    }
    return start <= end && end <= 0x10FFFF;
}

UnicodeRangeList* UnicodeRangeList::parse(const char* data, size_t length)
{
    UnicodeRangeList* list = new UnicodeRangeList();
    size_t pieceStart = 0;
    for (size_t i = 0; i <= length; i++) {
        if (i == length || data[i] == ',') {
            size_t begin = pieceStart, end = i;
            while (begin < end && String::isASCIISpace(data[begin])) {
                begin++;
            }
            while (end > begin && String::isASCIISpace(data[end - 1])) {
                end--;
            }
            char32_t first, last;
            if (!parseUnicodeRange(std::string(data + begin, end - begin),
                                   first, last)) {
                return nullptr;
            }
            list->push_back(std::make_pair(first, last));
            pieceStart = i + 1;
        }
    }
    return list;
}

bool CSSStyleValuePair::updateValueUnicodeRange(const CSSTokenVector& tokens)
{
    std::string text;
    for (size_t i = 0; i < tokens.size(); i++) {
        if (tokens[i] == ",") {
            text += ", ";
        } else {
            text.append(tokens[i].data(), tokens[i].length());
        }
    }
    UnicodeRangeList* list = UnicodeRangeList::parse(text.data(), text.size());
    if (!list) {
        return false;
    }
    // Serialize in the canonical form, e.g. u+4?? becomes U+400-4FF.
    std::string canonical;
    char buffer[32];
    for (const auto& range : *list) {
        if (range.first == range.second) {
            snprintf(buffer, sizeof(buffer), "U+%X", (unsigned)range.first);
        } else {
            snprintf(buffer, sizeof(buffer), "U+%X-%X", (unsigned)range.first,
                     (unsigned)range.second);
        }
        canonical += (canonical.empty() ? "" : ", ") + std::string(buffer);
    }
    setKeyKind(KeyKind::UnicodeRange);
    setKeywordValue(String::fromUTF8(canonical.data(), canonical.size()));
    return true;
}

bool CSSStyleValuePair::updateValueSrc(const CSSTokenVector& tokens)
{
    FontFaceSrcData* src = new FontFaceSrcData;
    int mode = 0;
    // 0 -> expect url,local function
    // 1 -> expect format or comma
    // 2 -> expect comma

    FontFaceSrcData::LoadFrom loadFrom = FontFaceSrcData::LoadFrom::Local;
    FontFaceSrcData::Format format = FontFaceSrcData::Format::Unknown;
    String* srcStr = String::emptyString;

    for (size_t i = 0; i < tokens.size(); i++) {
        const auto& token = tokens[i];
        if (mode == 0) {
            if (token.startsWith("url(")) {
                CSSStyleValuePair url;
                if (!CSSPropertyParser::parseUrl(token.data(), token.length(),
                                                 &url)) {
                    return false;
                }
                loadFrom = FontFaceSrcData::URL;
                srcStr = url.urlStringValue();
            } else if (token.startsWith("local(")) {
                loadFrom = FontFaceSrcData::Local;
                if (!CSSPropertyParser::parseLocal(token, &srcStr)) {
                    return false;
                }
            } else {
                return false;
            }
            mode = 1;

            if (i == tokens.size() - 1) {
                src->m_data.push_back(std::make_tuple(
                    srcStr, loadFrom, FontFaceSrcData::NotSpecified));
            }
        } else if (mode == 1) {
            if (token == ",") {
                src->m_data.push_back(std::make_tuple(
                    srcStr, loadFrom, FontFaceSrcData::NotSpecified));
                mode = 0;
                continue;
            } else if (!token.startsWith("format(")) {
                return false;
            }
            CSSPropertyParser parser(const_cast<char*>(token.data()) + 7,
                                     token.length() - 7);
            if (!parser.consumeFunctionContent() || !parser.isEnd()) {
                return false;
            }
            CSSTokenValue s = parser.parsedFunctionContent();
            std::transform(s.begin(), s.end(), s.begin(), tolower);

            if (s == "truetype" || s == "truetype-variations") {
                format = FontFaceSrcData::Format::TrueType;
            } else if (s == "woff2" || s == "woff2-variations") {
                format = FontFaceSrcData::Format::WOFF2;
            } else if (s == "woff" || s == "woff-variations") {
                format = FontFaceSrcData::Format::WOFF;
            } else if (s == "opentype" || s == "opentype-variations") {
                format = FontFaceSrcData::Format::OpenType;
            } else if (s == "embedded-opentype") {
                format = FontFaceSrcData::Format::EmbeddedOpenType;
            } else if (s == "svg") {
                format = FontFaceSrcData::Format::SVG;
            } else {
                format = FontFaceSrcData::Format::Unknown;
            }

            if (i == tokens.size() - 1) {
                src->m_data.push_back(
                    std::make_tuple(srcStr, loadFrom, format));
            }
            mode = 2;
        } else if (mode == 2) {
            if (token == ",") {
                src->m_data.push_back(
                    std::make_tuple(srcStr, loadFrom, format));
                mode = 0;
            } else {
                return false;
            }
        }
    }

    if (!src->data().size()) {
        return false;
    }

    setKeyKind(KeyKind::Src);
    setFontFaceSrcData(src);

    return true;
}

bool CSSStyleValuePair::updateValueMaskType(Document* document,
                                            const CSSTokenVector& tokens)
{
    return updateValueMaskType(tokens, true);
}

bool CSSStyleValuePair::updateValueMaskType(const CSSTokenVector& tokens,
                                            bool allowComma)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::MaskTypeValueKind;
    if (value.equals("luminance")) {
        m_value = MaskTypeValue::LuminanceMaskTypeValue;
    } else if (value.equals("alpha")) {
        m_value = MaskTypeValue::AlphaMaskTypeValue;
    } else {
        return false;
    }
    return true;
}

// A comma-separated list of single-token items, each parsed by |parseUnit|.
static bool updateValueSingleTokenList(
    CSSStyleValuePair* pair, const CSSTokenVector& tokens,
    bool (CSSStyleValuePair::*parseUnit)(const CSSTokenValue&))
{
    if (tokens.size() % 2 == 0) {
        return false;
    }
    pair->setValueList(new ValueList(Separator::CommaSeparator));
    for (size_t i = 0; i < tokens.size(); i += 2) {
        if (i > 0 && !tokens[i - 1].equals(",")) {
            return false;
        }
        CSSStyleValuePair item;
        if (!(item.*parseUnit)(tokens[i])) {
            return false;
        }
        pair->multiValue()->push_back(item);
    }
    return true;
}

bool CSSStyleValuePair::updateValueUnitMaskClip(const CSSTokenValue& value)
{
    // <geometry-box> | no-clip
    if (updateValueUnitBox(value, false)) {
        return true;
    }
    // The mask is painted only within the border box, so no-clip has the
    // same result as border-box here. An element with a CSS layout box
    // also computes the SVG boxes to border-box.
    if (value.equals("no-clip") || value.equals("fill-box") ||
        value.equals("stroke-box") || value.equals("view-box")) {
        setBoxValue(BoxValue::BorderBoxBoxValue);
        return true;
    }
    return false;
}

bool CSSStyleValuePair::updateValueUnitMaskComposite(const CSSTokenValue& value)
{
    // <compositing-operator> = add | subtract | intersect | exclude
    if (value.equals("add")) {
        setCompositingOperatorValue(AddCompositingOperatorValue);
    } else if (value.equals("subtract")) {
        setCompositingOperatorValue(SubtractCompositingOperatorValue);
    } else if (value.equals("intersect")) {
        setCompositingOperatorValue(IntersectCompositingOperatorValue);
    } else if (value.equals("exclude")) {
        setCompositingOperatorValue(ExcludeCompositingOperatorValue);
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueMaskClip(Document* document,
                                            const CSSTokenVector& tokens)
{
    return updateValueSingleTokenList(
        this, tokens, &CSSStyleValuePair::updateValueUnitMaskClip);
}

bool CSSStyleValuePair::updateValueMaskComposite(Document* document,
                                                 const CSSTokenVector& tokens)
{
    return updateValueSingleTokenList(
        this, tokens, &CSSStyleValuePair::updateValueUnitMaskComposite);
}

bool CSSStyleValuePair::updateValueMaskImage(Document* document,
                                             const CSSTokenVector& tokens)
{
    return updateValueMaskImage(tokens, true);
}

bool CSSStyleValuePair::updateValueMaskImage(const CSSTokenVector& tokens,
                                             bool allowComma)
{
    // <mask-reference>#
    // <mask-reference> = none | <image> | <mask-source>
    // <mask-source> = <url>
    bool shouldBeComma = false;
    ValueList* values = new ValueList(Separator::CommaSeparator);
    for (unsigned int i = 0; i < tokens.size(); i++) {
        const CSSTokenValue& value = tokens[i];
        if (value.equals(",")) {
            if (!allowComma || !shouldBeComma) {
                return false;
            }
            shouldBeComma = false;
            continue;
        }
        CSSStyleValuePair pair;
        if (shouldBeComma || !pair.updateValueUnitImageValue(value)) {
            return false;
        }
        shouldBeComma = true;
        values->push_back(pair);
    }
    m_valueKind = CSSStyleValuePair::ValueKind::ValueListKind;
    m_value.m_multiValue = values;
    return shouldBeComma;
}

bool CSSStyleValuePair::updateValueUnitFourSidedShorthandProperty(
    CSSStyleValuePair::KeyKind keyKind, const CSSTokenValue& token)
{
    switch (keyKind) {
    case CSSStyleValuePair::KeyKind::BorderColor:
        return updateValueUnitBorderColor(token);
    case CSSStyleValuePair::KeyKind::BorderStyle:
        return updateValueUnitBorderStyle(token);
    case CSSStyleValuePair::KeyKind::BorderWidth:
        return updateValueUnitBorderWidth(token);
    case CSSStyleValuePair::KeyKind::Inset:
        return updateValueUnitInset(token);
    case CSSStyleValuePair::KeyKind::Margin:
        return updateValueUnitMargin(token);
    case CSSStyleValuePair::KeyKind::Padding:
        return updateValueUnitPadding(token);
    default:
        STARFISH_LOG_ERROR("keyKind is wrong.");
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        return false;
    }
}

bool CSSStyleValuePair::updateValueMaskSize(Document* document,
                                            const CSSTokenVector& tokens)
{
    return updateValueBackgroundSize(tokens, true);
}

bool CSSStyleValuePair::updateValueMaskPositionX(Document* document,
                                                 const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitPositionX(tokens[0]);
}

bool CSSStyleValuePair::updateValueMaskPositionY(Document* document,
                                                 const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitPositionY(tokens[0]);
}

bool CSSStyleValuePair::updateValueMaskRepeatX(Document* document,
                                               const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitRepeatStyle(tokens[0]);
}

bool CSSStyleValuePair::updateValueMaskRepeatY(Document* document,
                                               const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitRepeatStyle(tokens[0]);
}

bool CSSStyleValuePair::updateValueUnitListStyleType(Document* document,
                                                     const CSSTokenValue& value)
{
    STARFISH_ASSERT(document != nullptr);

    String* parsed = String::emptyString;
    if (value.equals("none")) {
        setValueKind(CSSStyleValuePair::None);
    } else if (CSSPropertyParser::parseContentString(value.data(),
                                                     value.length(), &parsed)) {
        setValueKind(CSSStyleValuePair::StringValueKind);
        setValue(parsed);
    } else {
        String* customIdent = String::fromUTF8(value.data(), value.length());
        // A symbols() style is kept as its source text, which no
        // <counter-style-name> can collide with.
        if (!CSSPropertyParser::stringIsIdent(customIdent) &&
            !(value.startsWith("symbols(") &&
              CSSParser(document).parseSymbolsFunction(customIdent))) {
            return false;
        }
        AtomicString aCustomIdent =
            AtomicString::createAtomicString(document->starfish(), customIdent);
        setAtomicStringValue(aCustomIdent);
    }
    return true;
}

bool CSSStyleValuePair::updateValueUnitListStylePosition(
    const CSSTokenValue& value)
{
    setValueKind(CSSStyleValuePair::ListStylePositionValueKind);
    if (value.equals("inside")) {
        setValue(ListStylePositionValue::ListStylePositionInside);
        return true;
    }
    if (value.equals("outside")) {
        setValue(ListStylePositionValue::ListStylePositionOutside);
        return true;
    }
    return false;
}

bool CSSStyleValuePair::updateValueUnitListStyleImage(
    const CSSTokenValue& value)
{
    if (value.equals("none")) {
        setValueKind(CSSStyleValuePair::None);
        return true;
    }
    return CSSPropertyParser::parseUrl(value.data(), value.length(), this);
}

bool CSSStyleValuePair::updateValueListStyleType(Document* document,
                                                 const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitListStyleType(document, tokens[0]);
}

bool CSSStyleValuePair::updateValueListStylePosition(
    Document* document, const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitListStylePosition(tokens[0]);
}

bool CSSStyleValuePair::updateValueListStyleImage(Document* document,
                                                  const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitListStyleImage(tokens[0]);
}

static bool parseCounterPairList(Document* document,
                                 const CSSTokenVector& tokens,
                                 int32_t defaultValue, CSSStyleValuePair* pair)
{
    STARFISH_ASSERT(document != nullptr);

    size_t size = tokens.size();
    if (size == 1 && tokens[0].equals("none")) {
        pair->setValueKind(CSSStyleValuePair::None);
        return true;
    }
    // NOTE Use temp containers to prevent making unnecessary AtomicStrings
    GCVector<String*> tempIdent;
    GCAtomicVector<int32_t> tempInt;
    bool nameTurn = true;
    for (size_t i = 0; i < size; i++, nameTurn = !nameTurn) {
        const CSSTokenValue& token = tokens[i];
        if (nameTurn) {
            String* ident = String::emptyString;
            if (CSSPropertyParser::parseCustomIdent(token.data(),
                                                    token.length(), &ident) &&
                !ident->equals("none")) {
                tempIdent.push_back(ident);
            } else {
                return false;
            }
        } else {
            int32_t number;
            if (CSSPropertyParser::parseInt32(
                    token.data(), CSSPropertyParser::AllowNegative, number)) {
                tempInt.push_back(number);
            } else {
                tempInt.push_back(defaultValue);
                i--;
            }
        }
    }
    size = tempIdent.size();
    size_t intSize = tempInt.size();
    ValueList* list = new ValueList(Separator::SpaceSeparator);
    for (size_t i = 0; i < size; i++) {
        list->emplace_back(CSSStyleValuePair::AtomicStringValueKind,
                           AtomicString::createAtomicString(
                               document->starfish(), tempIdent[i]));
        if (i < intSize) {
            list->emplace_back(CSSStyleValuePair::Int32, tempInt[i]);
        } else {
            list->emplace_back(CSSStyleValuePair::Int32, defaultValue);
        }
    }
    pair->setValueList(list);
    return true;
}

bool CSSStyleValuePair::updateValueCounterReset(Document* document,
                                                const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    return parseCounterPairList(document, tokens, 0, this);
}

bool CSSStyleValuePair::updateValueCounterIncrement(
    Document* document, const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    return parseCounterPairList(document, tokens, 1, this);
}

bool CSSStyleValuePair::updateValueUserSelect(Document* document,
                                              const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    if (value.equals("auto")) {
        m_valueKind = CSSStyleValuePair::ValueKind::Auto;
        return true;
    }

    m_valueKind = CSSStyleValuePair::ValueKind::UserSelectValueKind;
    if (value.equals("none")) {
        m_value.m_userSelect = UserSelectValue::NoneUserSelectValue;
    } else if (value.equals("text")) {
        // TODO: enable the comment below when supporting this value
        // m_value.m_userSelect = UserSelectValue::TextUserSelectValue;
        return false;
    } else if (value.equals("contain")) {
        // TODO: enable the comment below when supporting this value
        // m_value.m_userSelect = UserSelectValue::ContainUserSelectValue;
        return false;
    } else if (value.equals("all")) {
        // TODO: enable the comment below when supporting this value
        // m_value.m_userSelect = UserSelectValue::AllUserSelectValue;
        return false;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueHyphens(Document* document,
                                           const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    if (value.equals("auto")) {
        m_valueKind = CSSStyleValuePair::ValueKind::Auto;
        return true;
    }

    m_valueKind = CSSStyleValuePair::ValueKind::HyphensValueKind;
    if (value.equals("none")) {
        m_value.m_hyphens = HyphensValue::NoneHyphensValue;
    } else if (value.equals("manual")) {
        // TODO: enable the comment below when supporting this value
        // m_value.m_hyphens = HyphensValue::ManualHyphensValue;
        return false;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueLineBreak(Document* document,
                                             const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::LineBreakValueKind;
    if (value.equals("auto")) {
        m_value.m_lineBreak = LineBreakValue::AutoLineBreakValue;
    } else if (value.equals("loose")) {
        m_value.m_lineBreak = LineBreakValue::LooseLineBreakValue;
    } else if (value.equals("normal")) {
        m_value.m_lineBreak = LineBreakValue::NormalLineBreakValue;
    } else if (value.equals("strict")) {
        m_value.m_lineBreak = LineBreakValue::StrictLineBreakValue;
    } else if (value.equals("anywhere")) {
        m_value.m_lineBreak = LineBreakValue::AnywhereLineBreakValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueWordBreak(Document* document,
                                             const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::WordBreakValueKind;
    if (value.equals("normal")) {
        m_value.m_wordBreak = WordBreakValue::NormalWordBreakValue;
    } else if (value.equals("break-all")) {
        m_value.m_wordBreak = WordBreakValue::BreakAllWordBreakValue;
    } else if (value.equals("keep-all")) {
        m_value.m_wordBreak = WordBreakValue::KeepAllWordBreakValue;
    } else if (value.equals("break-word")) {
        m_value.m_wordBreak = WordBreakValue::BreakWordWordBreakValue;
        return false; // unsupported yet
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueAppearance(Document* document,
                                              const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    m_valueKind = CSSStyleValuePair::ValueKind::AppearanceValueKind;
    if (value.equals("auto")) {
        m_value.m_appearance = AppearanceValue::AutoAppearanceValue;
    } else if (value.equals("none")) {
        m_value.m_appearance = AppearanceValue::NoneAppearanceValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueWillChange(Document* document,
                                              const CSSTokenVector& tokens)
{
    STARFISH_ASSERT(document != nullptr);

    size_t size = tokens.size();
    if (size % 2 == 0) {
        // Including comma seperators, size of tokens has to be odd number
        return false;
    }
    if (size == 1 && tokens[0].equals("auto")) {
        setValueKind(Auto);
        return true;
    }
    auto list = new ValueList(Separator::CommaSeparator);
    for (size_t i = 0; i < size; i++) {
        if (i % 2 != 0) {
            if (!tokens[i].equals(",")) {
                return false;
            }
            continue;
        }
        if (tokens[i].equals("auto") || tokens[i].equals("initial") ||
            tokens[i].equals("inherit") || tokens[i].equals("unset") ||
            tokens[i].equals("will-change")) {
            return false;
        }
        String* item = String::fromUTF8(tokens[i].data(), tokens[i].length());
        if (!CSSPropertyParser::stringIsIdent(item)) {
            return false;
        }
        list->emplace_back(
            AtomicStringValueKind,
            AtomicString::createAtomicString(document->starfish(), item));
    }
    setValueList(list);
    return true;
}

bool CSSStyleValuePair::updateValueContainerType(Document* document,
                                                 const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    if (tokens[0].equals("normal")) {
        m_value.m_containerType = NormalContainerTypeValue;
    } else if (tokens[0].equals("size")) {
        m_value.m_containerType = SizeContainerTypeValue;
    } else if (tokens[0].equals("inline-size")) {
        m_value.m_containerType = InlineSizeContainerTypeValue;
    } else {
        return false;
    }
    m_valueKind = ContainerTypeValueKind;
    return true;
}

bool CSSStyleValuePair::updateValueContainerName(Document* document,
                                                 const CSSTokenVector& tokens)
{
    // The tokens keep the case of the names.
    if (tokens.size() == 1) {
        CSSTokenVector keyword = tokens;
        std::transform(keyword[0].begin(), keyword[0].end(), keyword[0].begin(),
                       tolower);
        if (updateValueCommon(keyword)) {
            return true;
        }
        if (keyword[0].equals("none")) {
            setValueKind(None);
            return true;
        }
    }

    // White space may have split a token inside an escape.
    StringBuilder source;
    for (size_t i = 0; i < tokens.size(); i++) {
        if (i) {
            source.appendChar(' ');
        }
        source.appendString(
            String::fromUTF8(tokens[i].data(), tokens[i].length()));
    }
    GCVector<String*> names;
    if (!CSSPropertyParser::parseContainerNames(source.finalize(), names)) {
        return false;
    }
    ValueList* list = new ValueList(Separator::SpaceSeparator);
    for (String* name : names) {
        list->emplace_back(
            CustomIdentValueKind,
            AtomicString::createAtomicString(document->starfish(), name));
    }
    setValueList(list);
    return true;
}

bool CSSStyleValuePair::updateValueBoxDecorationBreak(
    Document* document, const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    const CSSTokenValue& value = tokens[0];
    if (value.equals("clone")) {
        setBoxDecorationBreakValue(CloneBoxDecorationBreakValue);
        return true;
    } else if (value.equals("slice")) {
        setBoxDecorationBreakValue(SliceBoxDecorationBreakValue);
        return true;
    }
    return false;
}

bool CSSStyleValuePair::updateValueColumnCount(Document* document,
                                               const CSSTokenVector& tokens)
{
    // auto | <integer [1,inf]>
    if (tokens.size() != 1) {
        return false;
    }
    if (tokens[0].equals("auto")) {
        m_valueKind = CSSStyleValuePair::ValueKind::Auto;
        return true;
    }
    int32_t count;
    if (CSSPropertyParser::parseInt32(
            tokens[0].data(), CSSPropertyParser::AllowNegative, count)) {
        // The parsed value wraps: an integer beyond the supported range is
        // valid and clamped instead (css-values-4 #numeric-ranges).
        const char* digit = tokens[0].data();
        bool negative = *digit == '-';
        if (*digit == '-' || *digit == '+') {
            digit++;
        }
        int64_t value = 0;
        for (; *digit >= '0' && *digit <= '9'; digit++) {
            value = std::min<int64_t>(value * 10 + (*digit - '0'),
                                      std::numeric_limits<int32_t>::max());
        }
        if (negative || value < 1) {
            return false;
        }
        setInt32Value(value);
        return true;
    }
    // A math function is clamped to the range at computed-value time.
    return updateValueUnitCalc(
        tokens[0], CSSStyleValuePair::CalcParserOption::NumberParser,
        CSSPropertyParser::AllowNegative);
}

bool CSSStyleValuePair::updateValueColumnWidth(Document* document,
                                               const CSSTokenVector& tokens)
{
    // auto | <length [0,inf]>
    if (tokens.size() != 1) {
        return false;
    }
    if (tokens[0].equals("auto")) {
        m_valueKind = CSSStyleValuePair::ValueKind::Auto;
        return true;
    }
    if (updateValueUnitLength(tokens[0], 0)) {
        return true;
    }
    return updateValueUnitCalc(
        tokens[0], CSSStyleValuePair::CalcParserOption::LengthParser,
        CSSPropertyParser::AllowNegative);
}

bool CSSStyleValuePair::updateValueColumnRuleColor(Document* document,
                                                   const CSSTokenVector& tokens)
{
    return tokens.size() == 1 && updateValueUnitColor(tokens[0]);
}

bool CSSStyleValuePair::updateValueColumnRuleStyle(Document* document,
                                                   const CSSTokenVector& tokens)
{
    return tokens.size() == 1 && updateValueUnitBorderStyle(tokens[0]);
}

bool CSSStyleValuePair::updateValueColumnRuleWidth(Document* document,
                                                   const CSSTokenVector& tokens)
{
    return tokens.size() == 1 && updateValueUnitBorderWidth(tokens[0]);
}

bool CSSStyleValuePair::updateValueColumnSpan(Document* document,
                                              const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    m_valueKind = CSSStyleValuePair::ValueKind::ColumnSpanValueKind;
    if (tokens[0].equals("none")) {
        m_value.m_columnSpan = NoneColumnSpanValue;
    } else if (tokens[0].equals("all")) {
        m_value.m_columnSpan = AllColumnSpanValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueColumnFill(Document* document,
                                              const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    m_valueKind = CSSStyleValuePair::ValueKind::ColumnFillValueKind;
    if (tokens[0].equals("balance")) {
        m_value.m_columnFill = BalanceColumnFillValue;
    } else if (tokens[0].equals("auto")) {
        m_value.m_columnFill = AutoColumnFillValue;
    } else if (tokens[0].equals("balance-all")) {
        m_value.m_columnFill = BalanceAllColumnFillValue;
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueBreakBefore(Document* document,
                                               const CSSTokenVector& tokens)
{
    return tokens.size() == 1 && updateValueUnitBreak(tokens[0], false);
}

bool CSSStyleValuePair::updateValueBreakAfter(Document* document,
                                              const CSSTokenVector& tokens)
{
    return tokens.size() == 1 && updateValueUnitBreak(tokens[0], false);
}

bool CSSStyleValuePair::updateValueBreakInside(Document* document,
                                               const CSSTokenVector& tokens)
{
    return tokens.size() == 1 && updateValueUnitBreak(tokens[0], true);
}

bool CSSStyleValuePair::updateValueRowGap(Document* document,
                                          const CSSTokenVector& tokens)
{
    // normal | <length-percentage [0,∞]>
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    if (value.equals("normal")) {
        m_valueKind = CSSStyleValuePair::ValueKind::Normal;
        return true;
    }

    return updateValueUnitLengthOrCalc(value, CSSPropertyParser::AllowPercent);
}

// css-overflow-3: <visual-box> || <length [0,inf]>. Kept as its shortest
// serialization: padding-box and a 0px beside another box are dropped,
// and the rest is ordered [box, length].
bool CSSStyleValuePair::updateValueOverflowClipMargin(
    Document* document, const CSSTokenVector& tokens)
{
    if (tokens.size() == 0 || tokens.size() > 2) {
        return false;
    }

    CSSStyleValuePair box, length;
    bool hasBox = false, hasLength = false;
    for (size_t i = 0; i < tokens.size(); i++) {
        const CSSTokenValue& token = tokens[i];
        if (!hasBox &&
            (token.equals("content-box") || token.equals("padding-box") ||
             token.equals("border-box"))) {
            box.setBoxValue(token.equals("content-box")  ? ContentBoxBoxValue
                            : token.equals("border-box") ? BorderBoxBoxValue
                                                         : PaddingBoxBoxValue);
            hasBox = true;
        } else if (!hasLength && length.updateValueUnitLengthOrCalc(token, 0)) {
            hasLength = true;
        } else {
            return false;
        }
    }

    if (hasBox && box.boxValue() == PaddingBoxBoxValue) {
        hasBox = false;
    }
    if (hasBox && hasLength && length.valueKind() == ValueKind::Length &&
        length.lengthValue().isFixed() && !length.lengthValue().fixed()) {
        hasLength = false;
    }
    if (!hasBox && !hasLength) {
        length.setLengthValue(CSSLength(0));
        hasLength = true;
    }

    if (hasBox && hasLength) {
        ValueList* list = new ValueList(Separator::SpaceSeparator);
        list->push_back(box);
        list->push_back(length);
        setValueList(list);
    } else {
        const CSSStyleValuePair& value = hasBox ? box : length;
        m_valueKind = value.m_valueKind;
        m_value = value.m_value;
    }
    return true;
}

bool CSSStyleValuePair::updateValueColumnGap(Document* document,
                                             const CSSTokenVector& tokens)
{
    // normal | <length-percentage [0,∞]>
    if (tokens.size() != 1) {
        return false;
    }

    const CSSTokenValue& value = tokens[0];
    if (value.equals("normal")) {
        m_valueKind = CSSStyleValuePair::ValueKind::Normal;
        return true;
    }

    return updateValueUnitLengthOrCalc(value, CSSPropertyParser::AllowPercent);
}

static bool parseCubicBezierFunction(const CSSTokenValue& value,
                                     CSSStyleValuePair* result)
{
    STARFISH_ASSERT(result != nullptr);

    Optional<CSSTokenValue> mayBezier =
        CSSPropertyParser::parseFunctionBlock(value.data(), "cubic-bezier");
    if (!mayBezier.hasValue()) {
        return false;
    }
    std::vector<CSSTokenValue> tokens;
    mayBezier.getValue().split(',', tokens);
    if (tokens.size() != 4) {
        return false;
    }
    float x1, y1, x2, y2;
    auto trimmed = tokens[0].trim();
    if (!CSSPropertyParser::parseNumber(trimmed.data(), trimmed.length(),
                                        CSSPropertyParser::AllowNegative,
                                        &x1)) {
        return false;
    }
    trimmed = tokens[1].trim();
    if (!CSSPropertyParser::parseNumber(trimmed.data(), trimmed.length(),
                                        CSSPropertyParser::AllowNegative,
                                        &y1)) {
        return false;
    }
    trimmed = tokens[2].trim();
    if (!CSSPropertyParser::parseNumber(trimmed.data(), trimmed.length(),
                                        CSSPropertyParser::AllowNegative,
                                        &x2)) {
        return false;
    }
    trimmed = tokens[3].trim();
    if (!CSSPropertyParser::parseNumber(trimmed.data(), trimmed.length(),
                                        CSSPropertyParser::AllowNegative,
                                        &y2)) {
        return false;
    }
    if (x1 < 0 || x1 > 1 || x2 < 0 || x2 > 1) {
        return false;
    }
    result->setTimingFunctionPointerValue(new CubicBezier(x1, y1, x2, y2));
    return true;
}

static bool parseStepsFunction(const CSSTokenValue& value,
                               CSSStyleValuePair* result)
{
    STARFISH_ASSERT(result != nullptr);

    Optional<CSSTokenValue> maySteps =
        CSSPropertyParser::parseFunctionBlock(value.data(), "steps");
    if (!maySteps.hasValue()) {
        return false;
    }
    const CSSTokenValue& stepsContent = maySteps.getValue();
    CSSTokenVector args;
    if (!CSSPropertyParser::parseLayers(stepsContent.data(),
                                        stepsContent.length(), args)) {
        return false;
    }
    size_t size = args.size();
    if (size < 1 || size > 2) {
        return false;
    }
    int32_t number;
    Steps::StepPosition position = Steps::StepPosition::END;
    if (!CSSPropertyParser::parseInt32(args[0].data(), 0, number) ||
        number <= 0) {
        return false;
    }
    if (size == 2) {
        if (args[1] == "start") {
            position = Steps::StepPosition::START;
        } else if (args[1] == "jump-start") {
            position = Steps::StepPosition::JUMP_START;
        } else if (args[1] != "end" && args[1] != "jump-end") {
            return false;
        }
    }
    result->setTimingFunctionPointerValue(Steps::createSteps(number, position));
    return true;
}

bool CSSStyleValuePair::updateValueUnitTransitionTimingFunction(
    const CSSTokenValue& value)
{
    if (value.equals("ease") == true) {
        setTimingFunctionValue(TimingFunctionEaseValue);
    } else if (value.equals("linear") == true) {
        setTimingFunctionValue(TimingFunctionLinearValue);
    } else if (value.equals("ease-in") == true) {
        setTimingFunctionValue(TimingFunctionEaseInValue);
    } else if (value.equals("ease-out") == true) {
        setTimingFunctionValue(TimingFunctionEaseOutValue);
    } else if (value.equals("ease-in-out") == true) {
        setTimingFunctionValue(TimingFunctionEaseInOutValue);
    } else if (value.equals("step-start") == true) {
        setTimingFunctionValue(TimingFunctionStepStartValue);
    } else if (value.equals("step-end") == true) {
        setTimingFunctionValue(TimingFunctionStepEndValue);
    } else if (parseCubicBezierFunction(value, this) == false &&
               parseStepsFunction(value, this) == false) {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueLayerTransitionProperty(
    const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    const CSSTokenValue& value = tokens[0];
    return updateValueUnitTransitionProperty(value);
}

bool CSSStyleValuePair::updateValueLayerTransitionDuration(
    const CSSTokenVector& tokens)
{
    return updateValueTime(tokens, 0);
}

bool CSSStyleValuePair::updateValueLayerTransitionTimingFunction(
    const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitTransitionTimingFunction(tokens[0]);
}

bool CSSStyleValuePair::updateValueLayerTransitionDelay(
    const CSSTokenVector& tokens)
{
    // css-transitions-1 #transition-delay-property: a negative delay starts
    // the transition part-way through.
    return updateValueTime(tokens, CSSPropertyParser::AllowNegative);
}

bool CSSStyleValuePair::updateValueUnitAnimationTimingFunction(
    const CSSTokenValue& value)
{
    if (value.equals("ease") == true) {
        setTimingFunctionValue(TimingFunctionEaseValue);
    } else if (value.equals("linear") == true) {
        setTimingFunctionValue(TimingFunctionLinearValue);
    } else if (value.equals("ease-in") == true) {
        setTimingFunctionValue(TimingFunctionEaseInValue);
    } else if (value.equals("ease-out") == true) {
        setTimingFunctionValue(TimingFunctionEaseOutValue);
    } else if (value.equals("ease-in-out") == true) {
        setTimingFunctionValue(TimingFunctionEaseInOutValue);
    } else if (value.equals("step-start") == true) {
        setTimingFunctionValue(TimingFunctionStepStartValue);
    } else if (value.equals("step-end") == true) {
        setTimingFunctionValue(TimingFunctionStepEndValue);
    } else if (parseCubicBezierFunction(value, this) == false &&
               parseStepsFunction(value, this) == false) {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueUnitAnimationPlayState(
    const CSSTokenValue& value)
{
    if (value.equals("running") == true) {
        setAnimationPlayStateValue(AnimationPlayStateValue::Running);
    } else if (value.equals("paused") == true) {
        setAnimationPlayStateValue(AnimationPlayStateValue::Paused);
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueUnitAnimationFillMode(
    const CSSTokenValue& value)
{
    if (value.equals("none") == true) {
        setAnimationFillModeValue(AnimationFillModeValue::None);
    } else if (value.equals("forwards") == true) {
        setAnimationFillModeValue(AnimationFillModeValue::Forwards);
    } else if (value.equals("backwards") == true) {
        setAnimationFillModeValue(AnimationFillModeValue::Backwards);
    } else if (value.equals("both") == true) {
        setAnimationFillModeValue(AnimationFillModeValue::Both);
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueLayerAnimationName(
    const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitAnimationName(tokens[0]);
}

bool CSSStyleValuePair::updateValueUnitAnimationName(const CSSTokenValue& value)
{
    if (CSSPropertyParser::stringIsIdent(
            String::fromUTF8(value.data(), value.length())) == false) {
        return false;
    }
    setValueKind(CSSStyleValuePair::ValueKind::StringValueKind);
    setStringValue(String::fromUTF8(value.data(), value.size()));
    return true;
}

bool CSSStyleValuePair::updateValueLayerAnimationDuration(
    const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueTime(tokens, 0);
}

bool CSSStyleValuePair::updateValueLayerAnimationTimingFunction(
    const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitAnimationTimingFunction(tokens[0]);
}

bool CSSStyleValuePair::updateValueLayerAnimationDelay(
    const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueTime(tokens, CSSPropertyParser::AllowNegative);
}

bool CSSStyleValuePair::updateValueLayerAnimationIterationCount(
    const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitAnimationIterationCount(tokens[0]);
}

bool CSSStyleValuePair::updateValueUnitAnimationIterationCount(
    const CSSTokenValue& value)
{
    if (value.equals("infinite")) {
        // Kept as a keyword so that it serializes as written.
        setKeywordValue(String::fromUTF8("infinite"));
    } else {
        float f;
        if (CSSPropertyParser::parseNumber(value.data(), value.length(), 0,
                                           &f) == true) {
            m_valueKind = CSSStyleValuePair::ValueKind::Number;
            m_value.m_floatValue = f;
        } else {
            return false;
        }
    }
    return true;
}

bool CSSStyleValuePair::updateValueLayerAnimationDirection(
    const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitAnimationDirection(tokens[0]);
}

bool CSSStyleValuePair::updateValueUnitAnimationDirection(
    const CSSTokenValue& value)
{
    if (value.equals("normal") == true) {
        setAnimationDirectionValue(AnimationDirectionValue::Normal);
    } else if (value.equals("reverse") == true) {
        setAnimationDirectionValue(AnimationDirectionValue::Reverse);
    } else if (value.equals("alternate") == true) {
        setAnimationDirectionValue(AnimationDirectionValue::Alternate);
    } else if (value.equals("alternate-reverse") == true) {
        setAnimationDirectionValue(AnimationDirectionValue::AlternateReverse);
    } else {
        return false;
    }
    return true;
}

bool CSSStyleValuePair::updateValueLayerAnimationPlayState(
    const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitAnimationPlayState(tokens[0]);
}

bool CSSStyleValuePair::updateValueLayerAnimationFillMode(
    const CSSTokenVector& tokens)
{
    if (tokens.size() != 1) {
        return false;
    }
    return updateValueUnitAnimationFillMode(tokens[0]);
}

bool CSSStyleValuePair::updateValueUnitFilterFunction(
    const CSSTokenValue& token)
{
    CSSFilterFunction* result = CSSFilterFunction::parse(token);
    if (result) {
        setFilterFunctionValue(result);
        return true;
    }
    return false;
}

bool CSSStyleValuePair::updateValueFilter(Document* document,
                                          const CSSTokenVector& tokens)
{
    if (!tokens.size()) {
        return false;
    }

    if (tokens.size() == 1 && tokens[0].equals("none")) {
        setValueKind(ValueKind::None);
        return true;
    }

    ValueList* list = new ValueList(Separator::SpaceSeparator);
    for (size_t i = 0; i < tokens.size(); i++) {
        CSSStyleValuePair item;
        if (item.updateValueUnitFilterFunction(tokens[i])) {
            list->push_back(item);
        } else {
            return false;
        }
    }
    setValueList(list);
    return true;
}

} // namespace Starfish
