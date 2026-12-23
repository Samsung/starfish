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

#include "core/style/ContainerQuery.h"
#include "core/style/CSSParser.h"
#include "core/style/LengthUtil.h"

namespace Starfish {

bool QueryContainerMetrics::operator==(const QueryContainerMetrics& other) const
{
    return width == other.width && height == other.height &&
           fontSize == other.fontSize && rootFontSize == other.rootFontSize &&
           viewportWidth == other.viewportWidth &&
           viewportHeight == other.viewportHeight;
}

static QueryResult toQueryResult(bool value)
{
    return value ? QueryResult::True : QueryResult::False;
}

template <typename T>
static bool compares(const T& feature, SizeContainerQuery::Comparison op,
                     const T& value)
{
    switch (op) {
    case SizeContainerQuery::Comparison::Less:
        return feature < value;
    case SizeContainerQuery::Comparison::LessOrEqual:
        return feature <= value;
    case SizeContainerQuery::Comparison::Equal:
        return feature == value;
    case SizeContainerQuery::Comparison::GreaterOrEqual:
        return feature >= value;
    case SizeContainerQuery::Comparison::Greater:
        return feature > value;
    }
    STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    return false;
}

bool CombinedContainerQuery::canQuery(ContainerTypeValue type) const
{
    for (ContainerQuery* operand : m_operands) {
        if (!operand->canQuery(type)) {
            return false;
        }
    }
    return true;
}

QueryResult CombinedContainerQuery::evaluate(
    const QueryContainerMetrics& container) const
{
    if (m_operator == Operator::Not) {
        QueryResult result = m_operands[0]->evaluate(container);
        return result == QueryResult::Unknown
                   ? result
                   : toQueryResult(result == QueryResult::False);
    }

    // The result of one operand that decides on its own.
    const QueryResult decisive =
        m_operator == Operator::And ? QueryResult::False : QueryResult::True;
    bool isUnknown = false;
    for (ContainerQuery* operand : m_operands) {
        QueryResult result = operand->evaluate(container);
        if (result == decisive) {
            return result;
        }
        isUnknown |= result == QueryResult::Unknown;
    }
    return isUnknown ? QueryResult::Unknown
                     : toQueryResult(m_operator == Operator::And);
}

// With horizontal writing mode, the inline axis is the width.
static bool containsWidth(ContainerTypeValue type)
{
    return type != ContainerTypeValue::NormalContainerTypeValue;
}

static bool containsHeight(ContainerTypeValue type)
{
    return type == ContainerTypeValue::SizeContainerTypeValue;
}

Optional<SizeContainerQuery*> SizeContainerQuery::create(String* name)
{
    if (name->equalsIgnoreCase("width") ||
        name->equalsIgnoreCase("inline-size")) {
        return new LengthContainerQuery(true);
    }
    if (name->equalsIgnoreCase("height") ||
        name->equalsIgnoreCase("block-size")) {
        return new LengthContainerQuery(false);
    }
    if (name->equalsIgnoreCase("aspect-ratio")) {
        return new AspectRatioContainerQuery();
    }
    if (name->equalsIgnoreCase("orientation")) {
        return new OrientationContainerQuery();
    }
    return nullptr;
}

// In lower case with single spaces. No value of a size feature is case
// sensitive.
static String* serializeValue(String* value)
{
    StringBuilder text;
    bool isSpace = false;
    for (size_t i = 0; i < value->length(); i++) {
        char32_t c = value->charAt(i);
        if (String::isSpaceOrNewline(c)) {
            isSpace = true;
            continue;
        }
        if (isSpace) {
            text.appendChar(' ');
            isSpace = false;
        }
        text.appendChar(toASCIILower(c));
    }
    return text.finalize();
}

Optional<String*> LengthContainerQuery::compare(Comparison comparison,
                                                String* value)
{
    String* text = serializeValue(value);
    CSSStyleValuePair pair;
    if (!pair.updateValueUnitLengthOrCalc(
            CSSTokenValue(text->toUTF8NonGCString()),
            CSSPropertyParser::ParserOption::AllowNegative)) {
        return NullOption;
    }
    Optional<Length> length = LengthUtil::convertValueToLength(pair);
    if (!length || length.value().hasPercent() ||
        (length.value().isCalc() && !length.value().isCalcAndLengthOfType())) {
        return NullOption;
    }
    m_comparisons.push_back({ comparison, length.value() });
    return text;
}

bool LengthContainerQuery::canQuery(ContainerTypeValue type) const
{
    return m_isWidth ? containsWidth(type) : containsHeight(type);
}

QueryResult LengthContainerQuery::evaluate(
    const QueryContainerMetrics& container) const
{
    const Optional<LayoutUnit>& size =
        m_isWidth ? container.width : container.height;
    if (!size) {
        return QueryResult::Unknown;
    }
    if (m_comparisons.empty()) {
        return toQueryResult(size.value() != 0);
    }
    for (const LengthComparison& c : m_comparisons) {
        Length length = c.length;
        length.changeToFixedIfNeeded(
            Length(Length::Fixed, container.fontSize),
            Length(Length::Fixed, container.rootFontSize), Optional<Font*>(),
            container.viewportWidth, container.viewportHeight,
            Optional<ComputedStyle*>());
        if (!length.isFixed()) {
            return QueryResult::Unknown;
        }
        if (!compares(size.value(), c.comparison, LayoutUnit(length.fixed()))) {
            return QueryResult::False;
        }
    }
    return QueryResult::True;
}

// <ratio> = <number [0,inf]> [ / <number [0,inf]> ]?
Optional<String*> AspectRatioContainerQuery::compare(Comparison comparison,
                                                     String* value)
{
    float numbers[2] = { 0, 1 };
    size_t slash = value->indexOf('/');
    bool hasSlash = slash != SIZE_MAX;
    StringBuilder text;
    for (unsigned i = 0; i < (hasSlash ? 2 : 1); i++) {
        size_t start = i ? slash + 1 : 0;
        size_t end = i || !hasSlash ? value->length() : slash;
        String* number = value->substring(start, end - start)->trim();
        auto characters = number->toUTF8NonGCString();
        if (!CSSPropertyParser::parseNumber(
                characters.data(), characters.length(), 0, &numbers[i])) {
            return NullOption;
        }
        if (i) {
            text.appendString(" / ");
        }
        text.appendString(number);
    }
    m_comparisons.push_back({ comparison, numbers[0], numbers[1] });
    return text.finalize();
}

bool AspectRatioContainerQuery::canQuery(ContainerTypeValue type) const
{
    return containsHeight(type);
}

QueryResult AspectRatioContainerQuery::evaluate(
    const QueryContainerMetrics& container) const
{
    if (!container.width || !container.height) {
        return QueryResult::Unknown;
    }
    double width = container.width.value().toFloat();
    double height = container.height.value().toFloat();
    if (m_comparisons.empty()) {
        return toQueryResult(width != 0);
    }
    for (const RatioComparison& c : m_comparisons) {
        // width / height against c.width / c.height, which may divide by 0.
        if (!compares(width * c.height, c.comparison, height * c.width)) {
            return QueryResult::False;
        }
    }
    return QueryResult::True;
}

Optional<String*> OrientationContainerQuery::compare(Comparison comparison,
                                                     String* value)
{
    if (!value->equalsIgnoreCase("portrait") &&
        !value->equalsIgnoreCase("landscape")) {
        return NullOption;
    }
    m_isPortrait = value->equalsIgnoreCase("portrait");
    return value->toASCIILower();
}

bool OrientationContainerQuery::canQuery(ContainerTypeValue type) const
{
    return containsHeight(type);
}

QueryResult OrientationContainerQuery::evaluate(
    const QueryContainerMetrics& container) const
{
    if (!container.width || !container.height) {
        return QueryResult::Unknown;
    }
    bool isPortrait = container.height.value() >= container.width.value();
    return toQueryResult(!m_isPortrait || m_isPortrait.value() == isPortrait);
}

String* ContainerCondition::nameText() const
{
    return CSSPropertyParser::serializeIdent(name.string());
}

String* ContainerCondition::text() const
{
    StringBuilder text;
    text.appendString(nameText());
    if (!name.isEmptyAtomicString() && query) {
        text.appendChar(' ');
    }
    text.appendString(queryText);
    return text.finalize();
}

} // namespace Starfish
