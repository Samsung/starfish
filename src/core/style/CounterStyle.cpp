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
#include "core/dom/Document.h"
#include "core/modules/threading/Thread.h"
#include "core/style/CounterStyle.h"
#include "core/style/CSSParser.h"
#include "core/style/StyleRule.h"

namespace Starfish {

bool CounterStyle::exceedBound(int32_t pos) const
{
    if (!m_ranges.size()) {
        return getDefaultRange().exceed(pos);
    }
    size_t size = m_ranges.size();
    for (size_t i = 0; i < size; i++) {
        if (!m_ranges[i].exceed(pos)) {
            return false;
        }
    }
    return true;
}

Optional<String*> CounterStyle::getCyclicSymbol(int32_t pos) const
{
    STARFISH_ASSERT(m_symbols.size());
    if (exceedBound(pos)) {
        return Optional<String*>();
    }
    size_t size = m_symbols.size();
    if (size == 1) {
        return m_symbols[0];
    }
    // Signed arithmetic: values below 1 cycle backwards.
    int32_t count = (int32_t)size;
    int32_t index = (pos - 1) % count;
    if (index < 0) {
        index += count;
    }
    return m_symbols[index];
}

Optional<String*> CounterStyle::getFixedSymbol(int32_t pos) const
{
    STARFISH_ASSERT(m_symbols.size());
    int32_t start = m_firstSymbolValue;
    // NOTE This is safe becase symbols.size() can not exceed kMaxRangeValue
    int32_t size = (int32_t)m_symbols.size();
    if (pos < start || pos >= start + size || exceedBound(pos)) {
        return Optional<String*>();
    }
    return m_symbols[pos - start];
}

Optional<String*> CounterStyle::getSymbolicSymbol(int32_t pos) const
{
    STARFISH_ASSERT(m_symbols.size());
    if (exceedBound(pos) || pos == 0) {
        // NOTE In symbolic system, index 0 does not match any symbol
        return Optional<String*>();
    }
    size_t size = m_symbols.size();
    STARFISH_ASSERT(pos != 0);
    size_t positivePos = pos < 0 ? -pos - 1 : pos - 1;
    // The symbol repeats once per pass through the list.
    size_t repeat = positivePos / size + 1;
    if (repeat > kMaxSymbolRepetitions) {
        return Optional<String*>();
    }
    String* symbol = m_symbols[positivePos % size];
    StringBuilder stringBuilder;
    while (repeat--) {
        stringBuilder.appendString(symbol);
    }
    return stringBuilder.finalize();
}

Optional<String*> CounterStyle::getAlphabeticSymbol(int32_t pos) const
{
    STARFISH_ASSERT(m_symbols.size());
    if (exceedBound(pos) || pos == 0) {
        // NOTE In alphabetic system, index 0 does not match any symbol
        return Optional<String*>();
    }
    size_t size = m_symbols.size();
    STARFISH_ASSERT(pos != 0);
    size_t positivePos = pos < 0 ? -pos - 1 : pos - 1;
    String* symbol = m_symbols[positivePos % size];
    positivePos /= size;
    while (positivePos > 0) {
        positivePos -= 1;
        symbol = m_symbols[positivePos % size]->concat(symbol);
        positivePos /= size;
    }
    return symbol;
}

Optional<String*> CounterStyle::getNumericSymbol(int32_t pos) const
{
    STARFISH_ASSERT(m_symbols.size());
    if (exceedBound(pos)) {
        return Optional<String*>();
    }
    size_t size = m_symbols.size();
    size_t positivePos = pos < 0 ? -pos : pos;
    String* symbol = m_symbols[positivePos % size];
    positivePos /= size;
    while (positivePos > 0) {
        symbol = m_symbols[positivePos % size]->concat(symbol);
        positivePos /= size;
    }
    return symbol;
}

Optional<String*> CounterStyle::getAdditiveSymbol(int32_t pos) const
{
    STARFISH_ASSERT(m_additiveSymbols.size());
    if (exceedBound(pos)) {
        return Optional<String*>();
    }
    size_t size = m_additiveSymbols.size();
    size_t positivePos = pos < 0 ? -pos : pos;
    if (positivePos == 0) {
        if (m_additiveSymbols.back().m_weight == 0) {
            return m_additiveSymbols.back().m_symbol;
        }
        return Optional<String*>();
    }
    StringBuilder stringBuilder;
    size_t symbolCount = 0;
    for (size_t i = 0; i < size && positivePos != 0; i++) {
        const CounterStyle::AdditiveTuple& tuple = m_additiveSymbols[i];
        if (tuple.m_weight != 0 && positivePos >= tuple.m_weight) {
            size_t repeat = positivePos / tuple.m_weight;
            positivePos -= (repeat * tuple.m_weight);
            symbolCount += repeat;
            if (symbolCount > kMaxSymbolRepetitions) {
                return Optional<String*>();
            }
            while (repeat--) {
                stringBuilder.appendString(tuple.m_symbol);
            }
        }
    }
    if (positivePos > 0) {
        return Optional<String*>();
    }
    return stringBuilder.finalize();
}

Optional<String*> CounterStyle::getChineseSymbol(int32_t pos) const
{
    STARFISH_ASSERT(m_symbols.size() == 13);
    if (exceedBound(pos)) {
        return Optional<String*>();
    }
    int32_t value = pos < 0 ? -pos : pos;
    if (!value) {
        return m_symbols[0];
    }
    StringBuilder stringBuilder;
    bool pendingZero = false;
    // Thousands down to ones; zeros between non-zero digits collapse into one
    // and trailing zeros are dropped.
    for (int32_t power = 3, divisor = 1000; power >= 0; power--) {
        int32_t digit = (value / divisor) % 10;
        divisor /= 10;
        if (!digit) {
            pendingZero = stringBuilder.length();
            continue;
        }
        if (pendingZero) {
            stringBuilder.appendString(m_symbols[0]);
            pendingZero = false;
        }
        // The informal styles drop the tens digit of 10 to 19.
        if (!(m_system == ChineseInformalSystem && power == 1 && value < 20)) {
            stringBuilder.appendString(m_symbols[digit]);
        }
        if (power) {
            stringBuilder.appendString(m_symbols[9 + power]);
        }
    }
    return stringBuilder.finalize();
}

// css-counter-styles-3 pad counts grapheme clusters, not code points.
static size_t graphemeCount(String* text)
{
    if (text->bufferAccessData().hasASCIIData()) {
        return text->length();
    }
    UTF16StringDataNonGCStd utf16 = text->toUTF16NonGCString();
    UErrorCode status = U_ZERO_ERROR;
    UBreakIterator* iterator =
        ubrk_open(UBRK_CHARACTER, "", utf16.data(),
                  static_cast<int32_t>(utf16.size()), &status);
    if (U_FAILURE(status)) {
        return text->length();
    }
    size_t count = 0;
    while (ubrk_next(iterator) != UBRK_DONE) {
        count++;
    }
    ubrk_close(iterator);
    return count;
}

String* CounterStyle::representation(int32_t pos, Starfish* starfish) const
{
    GCVector<const CounterStyle*> failedCounters;
    return representation(pos, failedCounters, starfish);
}

// css-counter-styles-3 "generate a counter representation"; prefix and suffix
// are left to the caller.
String* CounterStyle::representation(
    int32_t pos, GCVector<const CounterStyle*>& failedCounters,
    Starfish* starfish) const
{
    Optional<String*> result;
    switch (m_system) {
    case NoneSystem:
        return String::emptyString;
    case CyclicSystem:
        result = getCyclicSymbol(pos);
        break;
    case NumericSystem:
        result = getNumericSymbol(pos);
        break;
    case FixedSystem:
        result = getFixedSymbol(pos);
        break;
    case AlphabeticSystem:
        result = getAlphabeticSymbol(pos);
        break;
    case SymbolicSystem:
        result = getSymbolicSymbol(pos);
        break;
    case AdditiveSystem:
        result = getAdditiveSymbol(pos);
        break;
    case ChineseInformalSystem:
    case ChineseFormalSystem:
        result = getChineseSymbol(pos);
        break;
    }
    if (!result) {
        // A loop in the fallback chain uses decimal instead.
        for (size_t i = 0; i < failedCounters.size(); i++) {
            if (failedCounters[i] == fallback(starfish)) {
                return getDecimalCounter(starfish)->representation(pos,
                                                                   starfish);
            }
        }
        failedCounters.push_back(this);
        return fallback(starfish)->representation(pos, failedCounters,
                                                  starfish);
    }

    bool needNegativeSign = pos < 0 && !ignoreNegativeSign();
    StringBuilder stringBuilder;
    if (needNegativeSign) {
        stringBuilder.appendString(negativePrefix());
    }
    if (padSymbol()->length()) {
        int diff = (int)padWidth() - (int)graphemeCount(result.getValue());
        if (needNegativeSign) {
            diff -= (int)graphemeCount(negativePrefix()) +
                    (int)graphemeCount(negativeSuffix());
        }
        diff = std::min(diff, (int)kMaxSymbolRepetitions);
        for (; diff > 0; diff--) {
            stringBuilder.appendString(padSymbol());
        }
    }
    stringBuilder.appendString(result.getValue());
    if (needNegativeSign) {
        stringBuilder.appendString(negativeSuffix());
    }
    return stringBuilder.finalize();
}

String* CounterStyle::generateLabelForCSSContentProperty(
    int32_t pos, Starfish* starfish) const
{
    return representation(pos, starfish);
}

String* CounterStyle::generateLabel(int32_t pos, Starfish* starfish) const
{
    StringBuilder stringBuilder;
    stringBuilder.appendString(prefix());
    stringBuilder.appendString(representation(pos, starfish));
    stringBuilder.appendString(suffix());
    return stringBuilder.finalize();
}

String* CounterStyle::getDefaultNegative()
{
    STARFISH_ASSERT(isMainThread());
    static StringDataNonGCASCII negative("-", 1);
    return &negative;
}

String* CounterStyle::getDefaultSuffix()
{
    STARFISH_ASSERT(isMainThread());
    static StringDataNonGCASCII suffix(". ", 2);
    return &suffix;
}

namespace {
    // The styles the engine builds by hand, in the order its Starfish instance
    // stores them; the parsed predefined styles follow.
    enum EngineCounterStyle : size_t {
        NoneCounterStyle,
        DiscCounterStyle,
        DisclosureClosedCounterStyle,
        DisclosureOpenCounterStyle,
        DecimalCounterStyle,
        CircleCounterStyle,
        SquareCounterStyle,
        DecimalLeadingZeroCounterStyle,
        LowerRomanCounterStyle,
        UpperRomanCounterStyle,
        LowerGreekCounterStyle,
        LowerLatinCounterStyle,
        UpperLatinCounterStyle,
        ArmenianCounterStyle,
        GeorgianCounterStyle,
        LowerAlphaCounterStyle,
        UpperAlphaCounterStyle,
        EngineCounterStyleCount
    };

    const char* const kEngineCounterStyleNames[EngineCounterStyleCount] = {
        "none",
        "disc",
        "disclosure-closed",
        "disclosure-open",
        "decimal",
        "circle",
        "square",
        "decimal-leading-zero",
        "lower-roman",
        "upper-roman",
        "lower-greek",
        "lower-latin",
        "upper-latin",
        "armenian",
        "georgian",
        "lower-alpha",
        "upper-alpha"
    };

    Optional<size_t> engineCounterStyleIndex(String* name)
    {
        // "none" is a keyword, not a <custom-ident>, so its case matters.
        if (name->equals("none")) {
            return static_cast<size_t>(NoneCounterStyle);
        }
        for (size_t i = DiscCounterStyle; i < EngineCounterStyleCount; i++) {
            const char* engineName = kEngineCounterStyleNames[i];
            if (name->equalsIgnoreCase(engineName, strlen(engineName))) {
                return i;
            }
        }
        return NullOption;
    }
} // namespace

const CounterStyle* CounterStyle::getKnownCounter(String* name,
                                                  Starfish* starfish)
{
    Optional<size_t> index = engineCounterStyleIndex(name);
    if (!index) {
        return nullptr;
    }
    switch (index.value()) {
    case NoneCounterStyle:
        return getNoneCounter(starfish);
    case DiscCounterStyle:
        return getDiscCounter(starfish);
    case DisclosureClosedCounterStyle:
        return getDisclosureCounter(false, starfish);
    case DisclosureOpenCounterStyle:
        return getDisclosureCounter(true, starfish);
    case DecimalCounterStyle:
        return getDecimalCounter(starfish);
    case CircleCounterStyle:
        return getCircleCounter(starfish);
    case SquareCounterStyle:
        return getSquareCounter(starfish);
    case DecimalLeadingZeroCounterStyle:
        return getDecimalLeadingZeroCounter(starfish);
    case LowerRomanCounterStyle:
        return getLowerRomanCounter(starfish);
    case UpperRomanCounterStyle:
        return getUpperRomanCounter(starfish);
    case LowerGreekCounterStyle:
        return getLowerGreekCounter(starfish);
    case LowerLatinCounterStyle:
        return getLowerLatinCounter(starfish);
    case UpperLatinCounterStyle:
        return getUpperLatinCounter(starfish);
    case ArmenianCounterStyle:
        return getArmenianCounter(starfish);
    case GeorgianCounterStyle:
        return getGeorgianCounter(starfish);
    case LowerAlphaCounterStyle:
        return getLowerAlphaCounter(starfish);
    case UpperAlphaCounterStyle:
        return getUpperAlphaCounter(starfish);
    }
    STARFISH_ASSERT_NOT_REACHED();
    return nullptr;
}

namespace {
    struct PredefinedCounterStyle {
        const char* m_name;
        const char* m_descriptors;
    };

    // The normative @counter-style definitions of css-counter-styles-3 sections
    // 6 and 7.1.1 for the styles getKnownCounter() does not build by hand. They
    // are parsed on first use only, so unused styles cost no heap.
    const PredefinedCounterStyle kPredefinedCounterStyles[] = {
        { "arabic-indic",
          "system: numeric; symbols: \"\\660\" \"\\661\" \"\\662\" \"\\663\" "
          "\"\\664\" \"\\665\" \"\\666\" \"\\667\" \"\\668\" \"\\669\";" },
        { "upper-armenian", "system: extends armenian;" },
        { "lower-armenian",
          "system: additive; range: 1 9999; additive-symbols: 9000 \"\\584\", "
          "8000 \"\\583\", 7000 \"\\582\", 6000 \"\\581\", 5000 \"\\580\", "
          "4000 \"\\57F\", 3000 \"\\57E\", 2000 \"\\57D\", 1000 \"\\57C\", 900 "
          "\"\\57B\", 800 \"\\57A\", 700 \"\\579\", 600 \"\\578\", 500 "
          "\"\\577\", 400 \"\\576\", 300 \"\\575\", 200 \"\\574\", 100 "
          "\"\\573\", 90 \"\\572\", 80 \"\\571\", 70 \"\\570\", 60 \"\\56F\", "
          "50 \"\\56E\", 40 \"\\56D\", 30 \"\\56C\", 20 \"\\56B\", 10 "
          "\"\\56A\", 9 \"\\569\", 8 \"\\568\", 7 \"\\567\", 6 \"\\566\", 5 "
          "\"\\565\", 4 \"\\564\", 3 \"\\563\", 2 \"\\562\", 1 \"\\561\";" },
        { "bengali",
          "system: numeric; symbols: \"\\9E6\" \"\\9E7\" \"\\9E8\" \"\\9E9\" "
          "\"\\9EA\" \"\\9EB\" \"\\9EC\" \"\\9ED\" \"\\9EE\" \"\\9EF\";" },
        { "cambodian",
          "system: numeric; symbols: \"\\17E0\" \"\\17E1\" \"\\17E2\" "
          "\"\\17E3\" \"\\17E4\" \"\\17E5\" \"\\17E6\" \"\\17E7\" \"\\17E8\" "
          "\"\\17E9\";" },
        { "khmer", "system: extends cambodian;" },
        { "cjk-decimal",
          "system: numeric; range: 0 infinite; symbols: \\3007  \\4E00  \\4E8C "
          " \\4E09  \\56DB  \\4E94  \\516D  \\4E03  \\516B  \\4E5D; suffix: "
          "\"\\3001\";" },
        { "devanagari",
          "system: numeric; symbols: \"\\966\" \"\\967\" \"\\968\" \"\\969\" "
          "\"\\96A\" \"\\96B\" \"\\96C\" \"\\96D\" \"\\96E\" \"\\96F\";" },
        { "gujarati",
          "system: numeric; symbols: \"\\AE6\" \"\\AE7\" \"\\AE8\" \"\\AE9\" "
          "\"\\AEA\" \"\\AEB\" \"\\AEC\" \"\\AED\" \"\\AEE\" \"\\AEF\";" },
        { "gurmukhi",
          "system: numeric; symbols: \"\\A66\" \"\\A67\" \"\\A68\" \"\\A69\" "
          "\"\\A6A\" \"\\A6B\" \"\\A6C\" \"\\A6D\" \"\\A6E\" \"\\A6F\";" },
        { "hebrew",
          "system: additive; range: 1 10999; additive-symbols: 10000 "
          "\\5D9\\5F3, 9000 \\5D8\\5F3, 8000 \\5D7\\5F3, 7000 \\5D6\\5F3, 6000 "
          "\\5D5\\5F3, 5000 \\5D4\\5F3, 4000 \\5D3\\5F3, 3000 \\5D2\\5F3, 2000 "
          "\\5D1\\5F3, 1000 \\5D0\\5F3, 400 \\5EA, 300 \\5E9, 200 \\5E8, 100 "
          "\\5E7, 90 \\5E6, 80 \\5E4, 70 \\5E2, 60 \\5E1, 50 \\5E0, 40 \\5DE, "
          "30 \\5DC, 20 \\5DB, 19 \\5D9\\5D8, 18 \\5D9\\5D7, 17 \\5D9\\5D6, 16 "
          "\\5D8\\5D6, 15 \\5D8\\5D5, 10 \\5D9, 9 \\5D8, 8 \\5D7, 7 \\5D6, 6 "
          "\\5D5, 5 \\5D4, 4 \\5D3, 3 \\5D2, 2 \\5D1, 1 \\5D0;" },
        { "kannada",
          "system: numeric; symbols: \"\\CE6\" \"\\CE7\" \"\\CE8\" \"\\CE9\" "
          "\"\\CEA\" \"\\CEB\" \"\\CEC\" \"\\CED\" \"\\CEE\" \"\\CEF\";" },
        { "lao",
          "system: numeric; symbols: \"\\ED0\" \"\\ED1\" \"\\ED2\" \"\\ED3\" "
          "\"\\ED4\" \"\\ED5\" \"\\ED6\" \"\\ED7\" \"\\ED8\" \"\\ED9\";" },
        { "malayalam",
          "system: numeric; symbols: \"\\D66\" \"\\D67\" \"\\D68\" \"\\D69\" "
          "\"\\D6A\" \"\\D6B\" \"\\D6C\" \"\\D6D\" \"\\D6E\" \"\\D6F\";" },
        { "mongolian",
          "system: numeric; symbols: \"\\1810\" \"\\1811\" \"\\1812\" "
          "\"\\1813\" \"\\1814\" \"\\1815\" \"\\1816\" \"\\1817\" \"\\1818\" "
          "\"\\1819\";" },
        { "myanmar",
          "system: numeric; symbols: \"\\1040\" \"\\1041\" \"\\1042\" "
          "\"\\1043\" \"\\1044\" \"\\1045\" \"\\1046\" \"\\1047\" \"\\1048\" "
          "\"\\1049\";" },
        { "oriya",
          "system: numeric; symbols: \"\\B66\" \"\\B67\" \"\\B68\" \"\\B69\" "
          "\"\\B6A\" \"\\B6B\" \"\\B6C\" \"\\B6D\" \"\\B6E\" \"\\B6F\";" },
        { "persian",
          "system: numeric; symbols: \"\\6F0\" \"\\6F1\" \"\\6F2\" \"\\6F3\" "
          "\"\\6F4\" \"\\6F5\" \"\\6F6\" \"\\6F7\" \"\\6F8\" \"\\6F9\";" },
        { "tamil",
          "system: numeric; symbols: \"\\BE6\" \"\\BE7\" \"\\BE8\" \"\\BE9\" "
          "\"\\BEA\" \"\\BEB\" \"\\BEC\" \"\\BED\" \"\\BEE\" \"\\BEF\";" },
        { "telugu",
          "system: numeric; symbols: \"\\C66\" \"\\C67\" \"\\C68\" \"\\C69\" "
          "\"\\C6A\" \"\\C6B\" \"\\C6C\" \"\\C6D\" \"\\C6E\" \"\\C6F\";" },
        { "thai",
          "system: numeric; symbols: \"\\E50\" \"\\E51\" \"\\E52\" \"\\E53\" "
          "\"\\E54\" \"\\E55\" \"\\E56\" \"\\E57\" \"\\E58\" \"\\E59\";" },
        { "tibetan",
          "system: numeric; symbols: \"\\F20\" \"\\F21\" \"\\F22\" \"\\F23\" "
          "\"\\F24\" \"\\F25\" \"\\F26\" \"\\F27\" \"\\F28\" \"\\F29\";" },
        { "hiragana",
          "system: alphabetic; symbols: \"\\3042\" \"\\3044\" \"\\3046\" "
          "\"\\3048\" \"\\304A\" \"\\304B\" \"\\304D\" \"\\304F\" \"\\3051\" "
          "\"\\3053\" \"\\3055\" \"\\3057\" \"\\3059\" \"\\305B\" \"\\305D\" "
          "\"\\305F\" \"\\3061\" \"\\3064\" \"\\3066\" \"\\3068\" \"\\306A\" "
          "\"\\306B\" \"\\306C\" \"\\306D\" \"\\306E\" \"\\306F\" \"\\3072\" "
          "\"\\3075\" \"\\3078\" \"\\307B\" \"\\307E\" \"\\307F\" \"\\3080\" "
          "\"\\3081\" \"\\3082\" \"\\3084\" \"\\3086\" \"\\3088\" \"\\3089\" "
          "\"\\308A\" \"\\308B\" \"\\308C\" \"\\308D\" \"\\308F\" \"\\3090\" "
          "\"\\3091\" \"\\3092\" \"\\3093\"; suffix: \"\\3001\";" },
        { "hiragana-iroha",
          "system: alphabetic; symbols: \"\\3044\" \"\\308D\" \"\\306F\" "
          "\"\\306B\" \"\\307B\" \"\\3078\" \"\\3068\" \"\\3061\" \"\\308A\" "
          "\"\\306C\" \"\\308B\" \"\\3092\" \"\\308F\" \"\\304B\" \"\\3088\" "
          "\"\\305F\" \"\\308C\" \"\\305D\" \"\\3064\" \"\\306D\" \"\\306A\" "
          "\"\\3089\" \"\\3080\" \"\\3046\" \"\\3090\" \"\\306E\" \"\\304A\" "
          "\"\\304F\" \"\\3084\" \"\\307E\" \"\\3051\" \"\\3075\" \"\\3053\" "
          "\"\\3048\" \"\\3066\" \"\\3042\" \"\\3055\" \"\\304D\" \"\\3086\" "
          "\"\\3081\" \"\\307F\" \"\\3057\" \"\\3091\" \"\\3072\" \"\\3082\" "
          "\"\\305B\" \"\\3059\"; suffix: \"\\3001\";" },
        { "katakana",
          "system: alphabetic; symbols: \"\\30A2\" \"\\30A4\" \"\\30A6\" "
          "\"\\30A8\" \"\\30AA\" \"\\30AB\" \"\\30AD\" \"\\30AF\" \"\\30B1\" "
          "\"\\30B3\" \"\\30B5\" \"\\30B7\" \"\\30B9\" \"\\30BB\" \"\\30BD\" "
          "\"\\30BF\" \"\\30C1\" \"\\30C4\" \"\\30C6\" \"\\30C8\" \"\\30CA\" "
          "\"\\30CB\" \"\\30CC\" \"\\30CD\" \"\\30CE\" \"\\30CF\" \"\\30D2\" "
          "\"\\30D5\" \"\\30D8\" \"\\30DB\" \"\\30DE\" \"\\30DF\" \"\\30E0\" "
          "\"\\30E1\" \"\\30E2\" \"\\30E4\" \"\\30E6\" \"\\30E8\" \"\\30E9\" "
          "\"\\30EA\" \"\\30EB\" \"\\30EC\" \"\\30ED\" \"\\30EF\" \"\\30F0\" "
          "\"\\30F1\" \"\\30F2\" \"\\30F3\"; suffix: \"\\3001\";" },
        { "katakana-iroha",
          "system: alphabetic; symbols: \"\\30A4\" \"\\30ED\" \"\\30CF\" "
          "\"\\30CB\" \"\\30DB\" \"\\30D8\" \"\\30C8\" \"\\30C1\" \"\\30EA\" "
          "\"\\30CC\" \"\\30EB\" \"\\30F2\" \"\\30EF\" \"\\30AB\" \"\\30E8\" "
          "\"\\30BF\" \"\\30EC\" \"\\30BD\" \"\\30C4\" \"\\30CD\" \"\\30CA\" "
          "\"\\30E9\" \"\\30E0\" \"\\30A6\" \"\\30F0\" \"\\30CE\" \"\\30AA\" "
          "\"\\30AF\" \"\\30E4\" \"\\30DE\" \"\\30B1\" \"\\30D5\" \"\\30B3\" "
          "\"\\30A8\" \"\\30C6\" \"\\30A2\" \"\\30B5\" \"\\30AD\" \"\\30E6\" "
          "\"\\30E1\" \"\\30DF\" \"\\30B7\" \"\\30F1\" \"\\30D2\" \"\\30E2\" "
          "\"\\30BB\" \"\\30B9\"; suffix: \"\\3001\";" },
        { "cjk-earthly-branch",
          "system: fixed; symbols: \"\\5B50\" \"\\4E11\" \"\\5BC5\" \"\\536F\" "
          "\"\\8FB0\" \"\\5DF3\" \"\\5348\" \"\\672A\" \"\\7533\" \"\\9149\" "
          "\"\\620C\" \"\\4EA5\"; suffix: \"\\3001\"; fallback: cjk-decimal;" },
        { "cjk-heavenly-stem",
          "system: fixed; symbols: \"\\7532\" \"\\4E59\" \"\\4E19\" \"\\4E01\" "
          "\"\\620A\" \"\\5DF1\" \"\\5E9A\" \"\\8F9B\" \"\\58EC\" \"\\7678\"; "
          "suffix: \"\\3001\"; fallback: cjk-decimal;" },
        { "japanese",
          "system: additive; range: -9999 9999; additive-symbols: 9000 "
          "\\4E5D\\5343, 8000 \\516B\\5343, 7000 \\4E03\\5343, 6000 "
          "\\516D\\5343, 5000 \\4E94\\5343, 4000 \\56DB\\5343, 3000 "
          "\\4E09\\5343, 2000 \\4E8C\\5343, 1000 \\5343, 900 \\4E5D\\767E, 800 "
          "\\516B\\767E, 700 \\4E03\\767E, 600 \\516D\\767E, 500 \\4E94\\767E, "
          "400 \\56DB\\767E, 300 \\4E09\\767E, 200 \\4E8C\\767E, 100 \\767E, "
          "90 \\4E5D\\5341, 80 \\516B\\5341, 70 \\4E03\\5341, 60 \\516D\\5341, "
          "50 \\4E94\\5341, 40 \\56DB\\5341, 30 \\4E09\\5341, 20 \\4E8C\\5341, "
          "10 \\5341, 9 \\4E5D, 8 \\516B, 7 \\4E03, 6 \\516D, 5 \\4E94, 4 "
          "\\56DB, 3 \\4E09, 2 \\4E8C, 1 \\4E00, 0 \\3007; suffix: '\\3001'; "
          "negative: \"\\30DE\\30A4\\30CA\\30B9\"; fallback: cjk-decimal;" },
        { "japanese-formal",
          "system: additive; range: -9999 9999; additive-symbols: 9000 "
          "\\4E5D\\9621, 8000 \\516B\\9621, 7000 \\4E03\\9621, 6000 "
          "\\516D\\9621, 5000 \\4F0D\\9621, 4000 \\56DB\\9621, 3000 "
          "\\53C2\\9621, 2000 \\5F10\\9621, 1000 \\58F1\\9621, 900 "
          "\\4E5D\\767E, 800 \\516B\\767E, 700 \\4E03\\767E, 600 \\516D\\767E, "
          "500 \\4F0D\\767E, 400 \\56DB\\767E, 300 \\53C2\\767E, 200 "
          "\\5F10\\767E, 100 \\58F1\\767E, 90 \\4E5D\\62FE, 80 \\516B\\62FE, "
          "70 \\4E03\\62FE, 60 \\516D\\62FE, 50 \\4F0D\\62FE, 40 \\56DB\\62FE, "
          "30 \\53C2\\62FE, 20 \\5F10\\62FE, 10 \\58F1\\62FE, 9 \\4E5D, 8 "
          "\\516B, 7 \\4E03, 6 \\516D, 5 \\4F0D, 4 \\56DB, 3 \\53C2, 2 \\5F10, "
          "1 \\58F1, 0 \\96F6; suffix: '\\3001'; negative: "
          "\"\\30DE\\30A4\\30CA\\30B9\"; fallback: cjk-decimal;" },
        { "korean-hangul",
          "system: additive; range: -9999 9999; additive-symbols: 9000 "
          "\\AD6C\\CC9C, 8000 \\D314\\CC9C, 7000 \\CE60\\CC9C, 6000 "
          "\\C721\\CC9C, 5000 \\C624\\CC9C, 4000 \\C0AC\\CC9C, 3000 "
          "\\C0BC\\CC9C, 2000 \\C774\\CC9C, 1000 \\C77C\\CC9C, 900 "
          "\\AD6C\\BC31, 800 \\D314\\BC31, 700 \\CE60\\BC31, 600 \\C721\\BC31, "
          "500 \\C624\\BC31, 400 \\C0AC\\BC31, 300 \\C0BC\\BC31, 200 "
          "\\C774\\BC31, 100 \\C77C\\BC31, 90 \\AD6C\\C2ED, 80 \\D314\\C2ED, "
          "70 \\CE60\\C2ED, 60 \\C721\\C2ED, 50 \\C624\\C2ED, 40 \\C0AC\\C2ED, "
          "30 \\C0BC\\C2ED, 20 \\C774\\C2ED, 10 \\C77C\\C2ED, 9 \\AD6C, 8 "
          "\\D314, 7 \\CE60, 6 \\C721, 5 \\C624, 4 \\C0AC, 3 \\C0BC, 2 \\C774, "
          "1 \\C77C, 0 \\C601; suffix: ', '; negative: "
          "\"\\B9C8\\C774\\B108\\C2A4  \"; fallback: cjk-decimal;" },
        { "korean-hanja",
          "system: additive; range: -9999 9999; additive-symbols: 9000 "
          "\\4E5D\\5343, 8000 \\516B\\5343, 7000 \\4E03\\5343, 6000 "
          "\\516D\\5343, 5000 \\4E94\\5343, 4000 \\56DB\\5343, 3000 "
          "\\4E09\\5343, 2000 \\4E8C\\5343, 1000 \\5343, 900 \\4E5D\\767E, 800 "
          "\\516B\\767E, 700 \\4E03\\767E, 600 \\516D\\767E, 500 \\4E94\\767E, "
          "400 \\56DB\\767E, 300 \\4E09\\767E, 200 \\4E8C\\767E, 100 \\767E, "
          "90 \\4E5D\\5341, 80 \\516B\\5341, 70 \\4E03\\5341, 60 \\516D\\5341, "
          "50 \\4E94\\5341, 40 \\56DB\\5341, 30 \\4E09\\5341, 20 \\4E8C\\5341, "
          "10 \\5341, 9 \\4E5D, 8 \\516B, 7 \\4E03, 6 \\516D, 5 \\4E94, 4 "
          "\\56DB, 3 \\4E09, 2 \\4E8C, 1 \\4E00, 0 \\96F6; suffix: ', '; "
          "negative: \"\\B9C8\\C774\\B108\\C2A4  \"; fallback: cjk-decimal;" },
        { "korean-hanja-formal",
          "system: additive; range: -9999 9999; additive-symbols: 9000 "
          "\\4E5D\\4EDF, 8000 \\516B\\4EDF, 7000 \\4E03\\4EDF, 6000 "
          "\\516D\\4EDF, 5000 \\4E94\\4EDF, 4000 \\56DB\\4EDF, 3000 "
          "\\53C3\\4EDF, 2000 \\8CB3\\4EDF, 1000 \\58F9\\4EDF, 900 "
          "\\4E5D\\767E, 800 \\516B\\767E, 700 \\4E03\\767E, 600 \\516D\\767E, "
          "500 \\4E94\\767E, 400 \\56DB\\767E, 300 \\53C3\\767E, 200 "
          "\\8CB3\\767E, 100 \\58F9\\767E, 90 \\4E5D\\62FE, 80 \\516B\\62FE, "
          "70 \\4E03\\62FE, 60 \\516D\\62FE, 50 \\4E94\\62FE, 40 \\56DB\\62FE, "
          "30 \\53C3\\62FE, 20 \\8CB3\\62FE, 10 \\58F9\\62FE, 9 \\4E5D, 8 "
          "\\516B, 7 \\4E03, 6 \\516D, 5 \\4E94, 4 \\56DB, 3 \\53C3, 2 \\8CB3, "
          "1 \\58F9, 0 \\96F6; suffix: ', '; negative: "
          "\"\\B9C8\\C774\\B108\\C2A4  \"; fallback: cjk-decimal;" },
        { "japanese-informal", "system: extends japanese;" },
        { "korean-hangul-formal", "system: extends korean-hangul;" },
        { "korean-hanja-informal", "system: extends korean-hanja;" },
    };

    const size_t kPredefinedCounterStyleCount =
        sizeof(kPredefinedCounterStyles) / sizeof(kPredefinedCounterStyles[0]);

    // css-counter-styles-3 7.1.1.3: digits 0-9, tens, hundreds and thousands
    // markers, and the negative sign of each Chinese longhand style.
    struct ChineseCounterStyle {
        const char* m_name;
        bool m_formal;
        char32_t m_symbols[13];
        char32_t m_negative;
    };

    const ChineseCounterStyle kChineseCounterStyles[] = {
        { "simp-chinese-informal",
          false,
          { 0x96F6, 0x4E00, 0x4E8C, 0x4E09, 0x56DB, 0x4E94, 0x516D, 0x4E03,
            0x516B, 0x4E5D, 0x5341, 0x767E, 0x5343 },
          0x8D1F },
        { "simp-chinese-formal",
          true,
          { 0x96F6, 0x58F9, 0x8D30, 0x53C1, 0x8086, 0x4F0D, 0x9646, 0x67D2,
            0x634C, 0x7396, 0x62FE, 0x4F70, 0x4EDF },
          0x8D1F },
        { "trad-chinese-informal",
          false,
          { 0x96F6, 0x4E00, 0x4E8C, 0x4E09, 0x56DB, 0x4E94, 0x516D, 0x4E03,
            0x516B, 0x4E5D, 0x5341, 0x767E, 0x5343 },
          0x8CA0 },
        { "trad-chinese-formal",
          true,
          { 0x96F6, 0x58F9, 0x8CB3, 0x53C3, 0x8086, 0x4F0D, 0x9678, 0x67D2,
            0x634C, 0x7396, 0x62FE, 0x4F70, 0x4EDF },
          0x8CA0 },
        // A legacy alias of trad-chinese-informal.
        { "cjk-ideographic",
          false,
          { 0x96F6, 0x4E00, 0x4E8C, 0x4E09, 0x56DB, 0x4E94, 0x516D, 0x4E03,
            0x516B, 0x4E5D, 0x5341, 0x767E, 0x5343 },
          0x8CA0 },
    };

    const size_t kChineseCounterStyleCount =
        sizeof(kChineseCounterStyles) / sizeof(kChineseCounterStyles[0]);

    // Indexes kPredefinedCounterStyles, then kChineseCounterStyles.
    Optional<size_t> predefinedCounterStyleIndex(String* name)
    {
        for (size_t i = 0; i < kChineseCounterStyleCount; i++) {
            const char* predefinedName = kChineseCounterStyles[i].m_name;
            if (name->equalsIgnoreCase(predefinedName,
                                       strlen(predefinedName))) {
                return kPredefinedCounterStyleCount + i;
            }
        }
        for (size_t i = 0; i < kPredefinedCounterStyleCount; i++) {
            const char* predefinedName = kPredefinedCounterStyles[i].m_name;
            if (name->equalsIgnoreCase(predefinedName,
                                       strlen(predefinedName))) {
                return i;
            }
        }
        return NullOption;
    }

    // Every style the engine defines lives in its Starfish instance, built
    // on first use.
    const CounterStyle*& engineCounterStyle(Starfish* starfish, size_t index)
    {
        STARFISH_ASSERT(isMainThread());
        GCVector<const CounterStyle*>& styles = starfish->counterStyles();
        if (styles.empty()) {
            styles.resize(EngineCounterStyleCount +
                          kPredefinedCounterStyleCount +
                          kChineseCounterStyleCount);
        }
        return styles[index];
    }
} // namespace

String* CounterStyle::canonicalName(String* name)
{
    if (Optional<size_t> index = engineCounterStyleIndex(name)) {
        // The none style is nameless.
        if (index.value() == NoneCounterStyle) {
            return String::emptyString;
        }
        const char* engineName = kEngineCounterStyleNames[index.value()];
        return String::createASCIIString(engineName, strlen(engineName));
    }
    if (Optional<size_t> index = predefinedCounterStyleIndex(name)) {
        const char* predefinedName =
            index.value() < kPredefinedCounterStyleCount
                ? kPredefinedCounterStyles[index.value()].m_name
                : kChineseCounterStyles[index.value() -
                                        kPredefinedCounterStyleCount]
                      .m_name;
        return String::createASCIIString(predefinedName,
                                         strlen(predefinedName));
    }
    return name;
}

Optional<const CounterStyle*> CounterStyle::predefined(String* name,
                                                       Document* document)
{
    Starfish* starfish = document->starfish();
    if (const CounterStyle* known = getKnownCounter(name, starfish)) {
        return known;
    }
    Optional<size_t> index = predefinedCounterStyleIndex(name);
    if (!index) {
        return NullOption;
    }
    const CounterStyle*& style =
        engineCounterStyle(starfish, EngineCounterStyleCount + index.value());
    if (!style && index.value() >= kPredefinedCounterStyleCount) {
        const ChineseCounterStyle& entry =
            kChineseCounterStyles[index.value() - kPredefinedCounterStyleCount];
        CounterStyle* created = new CounterStyle(
            String::createASCIIString(entry.m_name, strlen(entry.m_name)),
            entry.m_formal ? ChineseFormalSystem : ChineseInformalSystem);
        GCVector<String*> symbols;
        for (char32_t symbol : entry.m_symbols) {
            symbols.push_back(String::createUTF32String(symbol));
        }
        created->setSymbols(symbols);
        created->setNegativePrefix(String::createUTF32String(entry.m_negative));
        created->setSuffix(String::createUTF32String(0x3001));
        created->addRange(-9999, 9999);
        created->setFallback(
            predefined(String::createASCIIString("cjk-decimal"), document)
                .value());
        style = created;
    } else if (!style) {
        const PredefinedCounterStyle& entry =
            kPredefinedCounterStyles[index.value()];
        StringBuilder text;
        text.appendString("@counter-style ");
        text.appendString(entry.m_name, strlen(entry.m_name));
        text.appendString(" { ");
        text.appendString(entry.m_descriptors, strlen(entry.m_descriptors));
        text.appendString(" }");
        CSSParser parser(document);
        StyleRuleCounterStyle* rule =
            parser.parseCounterStyleRule(text.finalize());
        STARFISH_ASSERT(rule);
        const CounterStyle* extended = getDecimalCounter(starfish);
        if (Optional<String*> extendsName = rule->extendsName()) {
            extended = predefined(extendsName.value(), document).value();
        }
        CounterStyle* created = rule->createCounterStyle(extended);
        if (Optional<String*> fallbackName = rule->fallbackName()) {
            created->setFallback(
                predefined(fallbackName.value(), document).value());
        }
        style = created;
    }
    return style;
}

const CounterStyle* CounterStyle::getNoneCounter(Starfish* starfish)
{
    const CounterStyle*& slot = engineCounterStyle(starfish, NoneCounterStyle);
    if (!slot) {
        CounterStyle* counter =
            new CounterStyle(String::emptyString, CounterStyle::NoneSystem);
        slot = counter;
    }
    return slot;
}

const CounterStyle* CounterStyle::getDiscCounter(Starfish* starfish)
{
    const CounterStyle*& slot = engineCounterStyle(starfish, DiscCounterStyle);
    if (!slot) {
        CounterStyle* counter =
            new CounterStyle(String::createASCIIString("disc"), CyclicSystem);
        counter->setSuffix(String::spaceString);
        counter->addSymbol(String::createUTF32String(0x2022));
        slot = counter;
    }
    return slot;
}

const CounterStyle* CounterStyle::getDisclosureCounter(bool open,
                                                       Starfish* starfish)
{
    const CounterStyle*& slot =
        engineCounterStyle(starfish, open ? DisclosureOpenCounterStyle
                                          : DisclosureClosedCounterStyle);
    if (!slot) {
        CounterStyle* counter = new CounterStyle(
            open ? String::createASCIIString("disclosure-open")
                 : String::createASCIIString("disclosure-closed"),
            CyclicSystem);
        counter->setSuffix(String::spaceString);
        counter->addSymbol(String::createUTF32String(open ? 0x25BE : 0x25B8));
        slot = counter;
    }
    return slot;
}

const CounterStyle* CounterStyle::getDecimalCounter(Starfish* starfish)
{
    const CounterStyle*& slot =
        engineCounterStyle(starfish, DecimalCounterStyle);
    static const int kDecimalN = 10;
    static const char kDecimalS[kDecimalN] = { '0', '1', '2', '3', '4',
                                               '5', '6', '7', '8', '9' };
    if (!slot) {
        CounterStyle* counter = new CounterStyle(
            String::createASCIIString("decimal"), NumericSystem);
        GCVector<String*>& symbols = counter->symbols();
        for (size_t i = 0; i < kDecimalN; i++) {
            symbols.emplace_back(String::createASCIIString(kDecimalS[i]));
        }
        slot = counter;
    }
    return slot;
}

const CounterStyle* CounterStyle::getCircleCounter(Starfish* starfish)
{
    const CounterStyle*& slot =
        engineCounterStyle(starfish, CircleCounterStyle);
    if (!slot) {
        CounterStyle* counter =
            new CounterStyle(String::createASCIIString("circle"), CyclicSystem);
        counter->setSuffix(String::spaceString);
        counter->symbols().emplace_back(String::createUTF32String(0x25E6));
        slot = counter;
    }
    return slot;
}

const CounterStyle* CounterStyle::getSquareCounter(Starfish* starfish)
{
    const CounterStyle*& slot =
        engineCounterStyle(starfish, SquareCounterStyle);
    if (!slot) {
        CounterStyle* counter =
            new CounterStyle(String::createASCIIString("square"), CyclicSystem);
        counter->setSuffix(String::spaceString);
        counter->symbols().emplace_back(String::createUTF32String(0x25FE));
        slot = counter;
    }
    return slot;
}

const CounterStyle* CounterStyle::getDecimalLeadingZeroCounter(
    Starfish* starfish)
{
    const CounterStyle*& slot =
        engineCounterStyle(starfish, DecimalLeadingZeroCounterStyle);
    if (!slot) {
        CounterStyle* counter =
            new CounterStyle(String::createASCIIString("decimal-leading-zero"),
                             getDecimalCounter(starfish));
        counter->setPadWidth(2);
        counter->setPadSymbol(String::createASCIIString('0'));
        slot = counter;
    }
    return slot;
}

const CounterStyle* CounterStyle::getLowerRomanCounter(Starfish* starfish)
{
    const CounterStyle*& slot =
        engineCounterStyle(starfish, LowerRomanCounterStyle);
    if (!slot) {
        CounterStyle* counter = new CounterStyle(
            String::createASCIIString("lower-roman"), AdditiveSystem);
        GCVector<AdditiveTuple>& symbols = counter->additiveSymbols();
        symbols.emplace_back(1000, String::createASCIIString('m'));
        symbols.emplace_back(900, String::createASCIIString("cm"));
        symbols.emplace_back(500, String::createASCIIString('d'));
        symbols.emplace_back(400, String::createASCIIString("cd"));
        symbols.emplace_back(100, String::createASCIIString('c'));
        symbols.emplace_back(90, String::createASCIIString("xc"));
        symbols.emplace_back(50, String::createASCIIString('l'));
        symbols.emplace_back(40, String::createASCIIString("xl"));
        symbols.emplace_back(10, String::createASCIIString('x'));
        symbols.emplace_back(9, String::createASCIIString("ix"));
        symbols.emplace_back(5, String::createASCIIString('v'));
        symbols.emplace_back(4, String::createASCIIString("iv"));
        symbols.emplace_back(1, String::createASCIIString('i'));
        counter->addRange(1, 3999);
        slot = counter;
    }
    return slot;
}

const CounterStyle* CounterStyle::getUpperRomanCounter(Starfish* starfish)
{
    const CounterStyle*& slot =
        engineCounterStyle(starfish, UpperRomanCounterStyle);
    if (!slot) {
        CounterStyle* counter = new CounterStyle(
            String::createASCIIString("upper-roman"), AdditiveSystem);
        GCVector<AdditiveTuple>& symbols = counter->additiveSymbols();
        symbols.emplace_back(1000, String::createASCIIString('M'));
        symbols.emplace_back(900, String::createASCIIString("CM"));
        symbols.emplace_back(500, String::createASCIIString('D'));
        symbols.emplace_back(400, String::createASCIIString("CD"));
        symbols.emplace_back(100, String::createASCIIString('C'));
        symbols.emplace_back(90, String::createASCIIString("XC"));
        symbols.emplace_back(50, String::createASCIIString('L'));
        symbols.emplace_back(40, String::createASCIIString("XL"));
        symbols.emplace_back(10, String::createASCIIString('X'));
        symbols.emplace_back(9, String::createASCIIString("IX"));
        symbols.emplace_back(5, String::createASCIIString('V'));
        symbols.emplace_back(4, String::createASCIIString("IV"));
        symbols.emplace_back(1, String::createASCIIString('I'));
        counter->addRange(1, 3999);
        slot = counter;
    }
    return slot;
}

const CounterStyle* CounterStyle::getLowerGreekCounter(Starfish* starfish)
{
    const CounterStyle*& slot =
        engineCounterStyle(starfish, LowerGreekCounterStyle);
    if (!slot) {
        CounterStyle* counter = new CounterStyle(
            String::createASCIIString("lower-greek"), AlphabeticSystem);
        GCVector<String*>& symbols = counter->symbols();
        symbols.push_back(String::createUTF32String(0x3B1));
        symbols.push_back(String::createUTF32String(0x3B2));
        symbols.push_back(String::createUTF32String(0x3B3));
        symbols.push_back(String::createUTF32String(0x3B4));
        symbols.push_back(String::createUTF32String(0x3B5));
        symbols.push_back(String::createUTF32String(0x3B6));
        symbols.push_back(String::createUTF32String(0x3B7));
        symbols.push_back(String::createUTF32String(0x3B8));
        symbols.push_back(String::createUTF32String(0x3B9));
        symbols.push_back(String::createUTF32String(0x3BA));
        symbols.push_back(String::createUTF32String(0x3BB));
        symbols.push_back(String::createUTF32String(0x3BC));
        symbols.push_back(String::createUTF32String(0x3BD));
        symbols.push_back(String::createUTF32String(0x3BE));
        symbols.push_back(String::createUTF32String(0x3BF));
        symbols.push_back(String::createUTF32String(0x3C0));
        symbols.push_back(String::createUTF32String(0x3C1));
        symbols.push_back(String::createUTF32String(0x3C3));
        symbols.push_back(String::createUTF32String(0x3C4));
        symbols.push_back(String::createUTF32String(0x3C5));
        symbols.push_back(String::createUTF32String(0x3C6));
        symbols.push_back(String::createUTF32String(0x3C7));
        symbols.push_back(String::createUTF32String(0x3C8));
        symbols.push_back(String::createUTF32String(0x3C9));
        slot = counter;
    }
    return slot;
}

const CounterStyle* CounterStyle::getLowerLatinCounter(Starfish* starfish)
{
    const CounterStyle*& slot =
        engineCounterStyle(starfish, LowerLatinCounterStyle);
    if (!slot) {
        CounterStyle* counter =
            new CounterStyle(String::createASCIIString("lower-latin"),
                             getLowerAlphaCounter(starfish));
        slot = counter;
    }
    return slot;
}

const CounterStyle* CounterStyle::getUpperLatinCounter(Starfish* starfish)
{
    const CounterStyle*& slot =
        engineCounterStyle(starfish, UpperLatinCounterStyle);
    if (!slot) {
        CounterStyle* counter =
            new CounterStyle(String::createASCIIString("upper-latin"),
                             getUpperAlphaCounter(starfish));
        slot = counter;
    }
    return slot;
}

const CounterStyle* CounterStyle::getArmenianCounter(Starfish* starfish)
{
    const CounterStyle*& slot =
        engineCounterStyle(starfish, ArmenianCounterStyle);
    if (!slot) {
        CounterStyle* counter = new CounterStyle(
            String::createASCIIString("armenian"), AdditiveSystem);
        GCVector<AdditiveTuple>& symbols = counter->additiveSymbols();
        symbols.emplace_back(9000, String::createUTF32String(0x554));
        symbols.emplace_back(8000, String::createUTF32String(0x553));
        symbols.emplace_back(7000, String::createUTF32String(0x552));
        symbols.emplace_back(6000, String::createUTF32String(0x551));
        symbols.emplace_back(5000, String::createUTF32String(0x550));
        symbols.emplace_back(4000, String::createUTF32String(0x54F));
        symbols.emplace_back(3000, String::createUTF32String(0x54E));
        symbols.emplace_back(2000, String::createUTF32String(0x54D));
        symbols.emplace_back(1000, String::createUTF32String(0x54C));
        symbols.emplace_back(900, String::createUTF32String(0x54B));
        symbols.emplace_back(800, String::createUTF32String(0x54A));
        symbols.emplace_back(700, String::createUTF32String(0x549));
        symbols.emplace_back(600, String::createUTF32String(0x548));
        symbols.emplace_back(500, String::createUTF32String(0x547));
        symbols.emplace_back(400, String::createUTF32String(0x546));
        symbols.emplace_back(300, String::createUTF32String(0x545));
        symbols.emplace_back(200, String::createUTF32String(0x544));
        symbols.emplace_back(100, String::createUTF32String(0x543));
        symbols.emplace_back(90, String::createUTF32String(0x542));
        symbols.emplace_back(80, String::createUTF32String(0x541));
        symbols.emplace_back(70, String::createUTF32String(0x540));
        symbols.emplace_back(60, String::createUTF32String(0x53F));
        symbols.emplace_back(50, String::createUTF32String(0x53E));
        symbols.emplace_back(40, String::createUTF32String(0x53D));
        symbols.emplace_back(30, String::createUTF32String(0x53C));
        symbols.emplace_back(20, String::createUTF32String(0x53B));
        symbols.emplace_back(10, String::createUTF32String(0x53A));
        symbols.emplace_back(9, String::createUTF32String(0x539));
        symbols.emplace_back(8, String::createUTF32String(0x538));
        symbols.emplace_back(7, String::createUTF32String(0x537));
        symbols.emplace_back(6, String::createUTF32String(0x536));
        symbols.emplace_back(5, String::createUTF32String(0x535));
        symbols.emplace_back(4, String::createUTF32String(0x534));
        symbols.emplace_back(3, String::createUTF32String(0x533));
        symbols.emplace_back(2, String::createUTF32String(0x532));
        symbols.emplace_back(1, String::createUTF32String(0x531));
        counter->addRange(1, 9999);
        slot = counter;
    }
    return slot;
}

const CounterStyle* CounterStyle::getGeorgianCounter(Starfish* starfish)
{
    const CounterStyle*& slot =
        engineCounterStyle(starfish, GeorgianCounterStyle);
    if (!slot) {
        CounterStyle* counter = new CounterStyle(
            String::createASCIIString("georgian"), AdditiveSystem);
        GCVector<AdditiveTuple>& symbols = counter->additiveSymbols();
        symbols.emplace_back(10000, String::createUTF32String(0x10F5));
        symbols.emplace_back(9000, String::createUTF32String(0x10F0));
        symbols.emplace_back(8000, String::createUTF32String(0x10EF));
        symbols.emplace_back(7000, String::createUTF32String(0x10F4));
        symbols.emplace_back(6000, String::createUTF32String(0x10EE));
        symbols.emplace_back(5000, String::createUTF32String(0x10ED));
        symbols.emplace_back(4000, String::createUTF32String(0x10EC));
        symbols.emplace_back(3000, String::createUTF32String(0x10EB));
        symbols.emplace_back(2000, String::createUTF32String(0x10EA));
        symbols.emplace_back(1000, String::createUTF32String(0x10E9));
        symbols.emplace_back(900, String::createUTF32String(0x10E8));
        symbols.emplace_back(800, String::createUTF32String(0x10E7));
        symbols.emplace_back(700, String::createUTF32String(0x10E6));
        symbols.emplace_back(600, String::createUTF32String(0x10E5));
        symbols.emplace_back(500, String::createUTF32String(0x10E4));
        symbols.emplace_back(400, String::createUTF32String(0x10F3));
        symbols.emplace_back(300, String::createUTF32String(0x10E2));
        symbols.emplace_back(200, String::createUTF32String(0x10E1));
        symbols.emplace_back(100, String::createUTF32String(0x10E0));
        symbols.emplace_back(90, String::createUTF32String(0x10DF));
        symbols.emplace_back(80, String::createUTF32String(0x10DE));
        symbols.emplace_back(70, String::createUTF32String(0x10DD));
        symbols.emplace_back(60, String::createUTF32String(0x10F2));
        symbols.emplace_back(50, String::createUTF32String(0x10DC));
        symbols.emplace_back(40, String::createUTF32String(0x10DB));
        symbols.emplace_back(30, String::createUTF32String(0x10DA));
        symbols.emplace_back(20, String::createUTF32String(0x10D9));
        symbols.emplace_back(10, String::createUTF32String(0x10D8));
        symbols.emplace_back(9, String::createUTF32String(0x10D7));
        symbols.emplace_back(8, String::createUTF32String(0x10F1));
        symbols.emplace_back(7, String::createUTF32String(0x10D6));
        symbols.emplace_back(6, String::createUTF32String(0x10D5));
        symbols.emplace_back(5, String::createUTF32String(0x10D4));
        symbols.emplace_back(4, String::createUTF32String(0x10D3));
        symbols.emplace_back(3, String::createUTF32String(0x10D2));
        symbols.emplace_back(2, String::createUTF32String(0x10D1));
        symbols.emplace_back(1, String::createUTF32String(0x10D0));
        counter->addRange(1, 19999);
        slot = counter;
    }
    return slot;
}

const CounterStyle* CounterStyle::getLowerAlphaCounter(Starfish* starfish)
{
    const CounterStyle*& slot =
        engineCounterStyle(starfish, LowerAlphaCounterStyle);
    static const int kAlphaN = 26;
    static const char kAlphaS[kAlphaN] = { 'a', 'b', 'c', 'd', 'e', 'f', 'g',
                                           'h', 'i', 'j', 'k', 'l', 'm', 'n',
                                           'o', 'p', 'q', 'r', 's', 't', 'u',
                                           'v', 'w', 'x', 'y', 'z' };
    if (!slot) {
        CounterStyle* counter = new CounterStyle(
            String::createASCIIString("lower-alpha"), AlphabeticSystem);
        GCVector<String*>& symbols = counter->symbols();
        for (size_t i = 0; i < kAlphaN; i++) {
            symbols.emplace_back(String::createASCIIString(kAlphaS[i]));
        }
        slot = counter;
    }
    return slot;
}

const CounterStyle* CounterStyle::getUpperAlphaCounter(Starfish* starfish)
{
    const CounterStyle*& slot =
        engineCounterStyle(starfish, UpperAlphaCounterStyle);
    static const int kAlphaN = 26;
    static const char kAlphaS[kAlphaN] = { 'A', 'B', 'C', 'D', 'E', 'F', 'G',
                                           'H', 'I', 'J', 'K', 'L', 'M', 'N',
                                           'O', 'P', 'Q', 'R', 'S', 'T', 'U',
                                           'V', 'W', 'X', 'Y', 'Z' };
    if (!slot) {
        CounterStyle* counter = new CounterStyle(
            String::createASCIIString("upper-alpha"), AlphabeticSystem);
        GCVector<String*>& symbols = counter->symbols();
        for (size_t i = 0; i < kAlphaN; i++) {
            symbols.emplace_back(String::createASCIIString(kAlphaS[i]));
        }
        slot = counter;
    }
    return slot;
}

bool CounterStyle::equals(const CounterStyle* b) const
{
    if (this == b) {
        return true;
    }
    if (!b) {
        return false;
    }
    if (!m_name->equals(b->m_name)) {
        return false;
    }
    if (m_system != b->m_system) {
        return false;
    }
    if (m_symbols.size() != b->m_symbols.size()) {
        return false;
    }
    if (m_additiveSymbols.size() != b->m_additiveSymbols.size()) {
        return false;
    }
    size_t size = m_symbols.size();
    for (size_t i = 0; i < size; i++) {
        if (!m_symbols[i]->equals(b->m_symbols[i])) {
            return false;
        }
    }
    size = m_additiveSymbols.size();
    for (size_t i = 0; i < size; i++) {
        if (m_additiveSymbols[i] != b->m_additiveSymbols[i]) {
            return false;
        }
    }
    if (!m_prefix->equals(b->m_prefix)) {
        return false;
    }
    if (!m_suffix->equals(b->m_suffix)) {
        return false;
    }
    if (!m_negativePrefix->equals(b->m_negativePrefix)) {
        return false;
    }
    if (!m_negativeSuffix->equals(b->m_negativeSuffix)) {
        return false;
    }
    if (m_ranges.size() != b->m_ranges.size()) {
        return false;
    }
    // Sorted
    size = m_ranges.size();
    for (size_t i = 0; i < size; i++) {
        if (m_ranges[i].m_min != b->m_ranges[i].m_min ||
            m_ranges[i].m_max != b->m_ranges[i].m_max) {
            return false;
        }
    }
    if (m_padWidth != b->m_padWidth) {
        return false;
    }
    if (!m_padSymbol->equals(b->m_padSymbol)) {
        return false;
    }
    if (m_system == FixedSystem &&
        m_firstSymbolValue != b->m_firstSymbolValue) {
        return false;
    }
    // shortcut: fallbacks compare by name since author fallback chains may
    // loop; a changed rule restyles through the rule set rebuild anyway.
    if (!m_fallback || !b->m_fallback) {
        // No fallback set means decimal.
        const CounterStyle* set = m_fallback ? m_fallback : b->m_fallback;
        return !set || set->m_name->equals("decimal");
    }
    return m_fallback->m_name->equals(b->m_fallback->m_name);
}
} /* namespace Starfish */
