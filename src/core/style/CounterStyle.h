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

#ifndef __StarfishCounterStyle__
#define __StarfishCounterStyle__

namespace Starfish {

class Document;
class Starfish;

class CounterStyle : public gc {
public:
    enum System {
        NoneSystem,
        CyclicSystem,
        FixedSystem,
        SymbolicSystem,
        AlphabeticSystem,
        NumericSystem,
        AdditiveSystem,
        // css-counter-styles-3 7.1.1.3: the Chinese longhand algorithm,
        // predefined styles only. Symbols are digits 0-9, then the tens,
        // hundreds and thousands markers.
        ChineseInformalSystem,
        ChineseFormalSystem
    };

    static const int32_t kMaxRangeValue = (1 << 15) - 1;
    static const int32_t kMinRangeValue = -1 * kMaxRangeValue - 1;
    static const int32_t kPositiveInfiniteRangeValue = kMaxRangeValue + 1;
    static const int32_t kNegativeInfiniteRangeValue = kMinRangeValue - 1;
    // css-counter-styles-3 lets UAs bound representations that grow with the
    // value; beyond this many symbols the symbolic and additive systems fall
    // back, so a large counter value cannot request a huge string.
    static const size_t kMaxSymbolRepetitions = 60;

    struct AdditiveTuple {
        AdditiveTuple(uint32_t weight, String* symbol)
            : m_weight(weight)
            , m_symbol(symbol)
        {
        }
        bool operator==(const AdditiveTuple& other) const
        {
            return m_weight == other.m_weight &&
                   m_symbol->equals(other.m_symbol);
        }

        bool operator!=(const AdditiveTuple& other) const
        {
            return !operator==(other);
        }

        uint32_t m_weight;
        String* m_symbol;
    };

protected:
    struct Range {
        Range(int32_t min, int32_t max)
            : m_min(min)
            , m_max(max)
        {
        }

        bool exceed(int32_t v) const
        {
            if (m_min != kNegativeInfiniteRangeValue && v < m_min) {
                return true;
            }
            if (m_max != kPositiveInfiniteRangeValue && v > m_max) {
                return true;
            }
            return false;
        }

        int32_t m_min;
        int32_t m_max;
    };

public:
    CounterStyle(String* v, System s)
        : m_name(v)
        , m_system(s)
        , m_firstSymbolValue(1)
        , m_negativePrefix(getDefaultNegative())
        , m_negativeSuffix(String::emptyString)
        , m_prefix(String::emptyString)
        , m_suffix(getDefaultSuffix())
        , m_padWidth(0)
        , m_padSymbol(String::emptyString)
        , m_fallback()
    {
    }

    // css-counter-styles-3 "extends": unspecified descriptors come from the
    // extended style, so start from a copy of it under the new name.
    CounterStyle(String* v, const CounterStyle* parent)
        : CounterStyle(*parent)
    {
        m_name = v;
    }

    static const CounterStyle* getKnownCounter(String* name,
                                               Starfish* starfish);
    // css-counter-styles-3: predefined names are ASCII-lowercased on parse.
    static String* canonicalName(String* name);
    // A predefined counter style, matched ASCII case-insensitively.
    static Optional<const CounterStyle*> predefined(String* name,
                                                    Document* document);
    static const CounterStyle* getNoneCounter(Starfish* starfish);
    static const CounterStyle* getDiscCounter(Starfish* starfish);
    static const CounterStyle* getDisclosureCounter(bool open,
                                                    Starfish* starfish);
    static const CounterStyle* getDecimalCounter(Starfish* starfish);
    static const CounterStyle* getCircleCounter(Starfish* starfish);
    static const CounterStyle* getSquareCounter(Starfish* starfish);
    static const CounterStyle* getDecimalLeadingZeroCounter(Starfish* starfish);
    static const CounterStyle* getLowerRomanCounter(Starfish* starfish);
    static const CounterStyle* getUpperRomanCounter(Starfish* starfish);
    static const CounterStyle* getLowerGreekCounter(Starfish* starfish);
    static const CounterStyle* getLowerLatinCounter(Starfish* starfish);
    static const CounterStyle* getUpperLatinCounter(Starfish* starfish);
    static const CounterStyle* getArmenianCounter(Starfish* starfish);
    static const CounterStyle* getGeorgianCounter(Starfish* starfish);
    static const CounterStyle* getLowerAlphaCounter(Starfish* starfish);
    static const CounterStyle* getUpperAlphaCounter(Starfish* starfish);
    static String* getDefaultNegative();
    static String* getDefaultSuffix();

    String* name() const
    {
        if (m_system == NoneSystem) {
            return String::createASCIIString("none");
        }
        return m_name;
    }

    System system() const
    {
        return m_system;
    }

    void setSystem(System s)
    {
        m_system = s;
    }

    void setFirstSymbolValue(int32_t v)
    {
        STARFISH_ASSERT(m_system == FixedSystem);
        m_firstSymbolValue = v;
    }

    String* negativePrefix() const
    {
        return m_negativePrefix;
    }

    void setNegativePrefix(String* v)
    {
        m_negativePrefix = v;
    }

    String* negativeSuffix() const
    {
        return m_negativeSuffix;
    }

    void setNegativeSuffix(String* v)
    {
        m_negativeSuffix = v;
    }

    String* prefix() const
    {
        return m_prefix;
    }

    void setPrefix(String* v)
    {
        m_prefix = v;
    }

    String* suffix() const
    {
        return m_suffix;
    }

    void setSuffix(String* v)
    {
        m_suffix = v;
    }

    void addRange(int32_t min, int32_t max)
    {
        // "infinite" bounds stay unbounded; finite ones clamp to the
        // supported range.
        if (min != kNegativeInfiniteRangeValue) {
            min = min < kMinRangeValue ? kMinRangeValue : min;
        }
        if (max != kPositiveInfiniteRangeValue) {
            max = max > kMaxRangeValue ? kMaxRangeValue : max;
        }
        m_ranges.emplace_back(min, max);
    }

    void clearRanges()
    {
        m_ranges.clear();
    }

    void setRanges(const CounterStyle* from)
    {
        m_ranges = from->m_ranges;
    }

    const CounterStyle* fallback(Starfish* starfish) const
    {
        if (!m_fallback) {
            return getDecimalCounter(starfish);
        }
        return m_fallback;
    }

    void setFallback(const CounterStyle* v)
    {
        STARFISH_ASSERT(v);
        if (v != this) {
            m_fallback = v;
        }
    }

    void setSymbols(const GCVector<String*>& ref)
    {
        m_symbols = ref;
    }

    const GCVector<String*>& symbols() const
    {
        return m_symbols;
    }

    void setAdditiveSymbols(const GCVector<AdditiveTuple>& ref)
    {
        m_additiveSymbols = ref;
    }

    const GCVector<AdditiveTuple>& additiveSymbols() const
    {
        return m_additiveSymbols;
    }

    uint32_t padWidth() const
    {
        return m_padWidth;
    }

    void setPadWidth(uint32_t v)
    {
        m_padWidth = v;
    }

    String* padSymbol() const
    {
        return m_padSymbol;
    }

    void setPadSymbol(String* v)
    {
        m_padSymbol = v;
    }

    bool equals(const CounterStyle* other) const;

    String* generateLabel(int32_t index, Starfish* starfish) const;
    String* generateLabelForCSSContentProperty(int32_t index,
                                               Starfish* starfish) const;

protected:
    Range getDefaultRange() const
    {
        int32_t min = kNegativeInfiniteRangeValue;
        int32_t max = kPositiveInfiniteRangeValue;
        switch (m_system) {
        case AlphabeticSystem:
        case SymbolicSystem:
            min = 1;
            break;
        case AdditiveSystem:
            min = 0;
            break;
        default:
            break;
        }
        return Range(min, max);
    }

    bool ignoreNegativeSign() const
    {
        switch (m_system) {
        case NoneSystem:
        case CyclicSystem:
        case FixedSystem:
            return true;
        default:
            break;
        }
        return false;
    }

    GCVector<String*>& symbols()
    {
        STARFISH_ASSERT(m_system != AdditiveSystem);
        return m_symbols;
    }

    void addSymbol(String* s)
    {
        STARFISH_ASSERT(m_system != AdditiveSystem);
        if (m_symbols.size() < kMaxRangeValue) {
            m_symbols.push_back(s);
        }
    }

    GCVector<AdditiveTuple>& additiveSymbols()
    {
        STARFISH_ASSERT(m_system == AdditiveSystem);
        return m_additiveSymbols;
    }

    bool exceedBound(int32_t index) const;
    String* representation(int32_t index, Starfish* starfish) const;
    String* representation(int32_t index,
                           GCVector<const CounterStyle*>& failedCounters,
                           Starfish* starfish) const;
    Optional<String*> getCyclicSymbol(int32_t index) const;
    Optional<String*> getFixedSymbol(int32_t index) const;
    Optional<String*> getSymbolicSymbol(int32_t index) const;
    Optional<String*> getAlphabeticSymbol(int32_t index) const;
    Optional<String*> getNumericSymbol(int32_t index) const;
    Optional<String*> getAdditiveSymbol(int32_t index) const;
    Optional<String*> getChineseSymbol(int32_t index) const;

protected:
    String* m_name;
    System m_system;
    int32_t m_firstSymbolValue;
    String* m_negativePrefix;
    String* m_negativeSuffix;
    String* m_prefix;
    String* m_suffix;
    GCAtomicVector<Range> m_ranges;
    uint32_t m_padWidth;
    String* m_padSymbol;
    const CounterStyle* m_fallback;
    GCVector<String*> m_symbols;
    GCVector<AdditiveTuple> m_additiveSymbols;
};
} // namespace Starfish

#endif
