/*
 * Copyright (c) 2017-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishCalcData__
#define __StarfishCalcData__

#include "core/style/CSSAngle.h"
#include "core/style/CSSLength.h"
#include "core/style/CSSTime.h"
#include <stdint.h>

namespace Starfish {

class CalcValueType {
public:
    enum class ValueKind : uint8_t {
        kNone,
        kInvalid, // Only for type checking
        kNumber,
        kLength,
        kAngle,
        kTime,
        kPercentage,
        kCalcData,
    };

    STARFISH_MAKE_STACK_ALLOCATED();

    CalcValueType()
        : m_type(ValueKind::kNone)
    {
    }

    CalcValueType(ValueKind type)
        : m_type(type)
    {
    }

    bool isNone() const
    {
        return m_type == ValueKind::kNone;
    }

    bool isInvalid() const
    {
        return m_type == ValueKind::kInvalid;
    }

    bool isNumber() const
    {
        return m_type == ValueKind::kNumber;
    }

    bool isLength() const
    {
        return m_type == ValueKind::kLength;
    }

    bool isAngle() const
    {
        return m_type == ValueKind::kAngle;
    }

    bool isTime() const
    {
        return m_type == ValueKind::kTime;
    }

    bool isPercentage() const
    {
        return m_type == ValueKind::kPercentage;
    }

    bool isCalcData() const
    {
        return m_type == ValueKind::kCalcData;
    }

    bool operator==(const CalcValueType& other) const
    {
        return m_type == other.m_type;
    }

    bool operator!=(const CalcValueType& other) const
    {
        return !(operator==(other));
    }

    ValueKind m_type : 8;
};

class CalcValue {
public:
    union CalcValueData {
        float m_numberData;
        CSSLength m_lengthData;
        CSSAngle m_angleData;
        CSSTime m_timeData;
        CalcData* m_calcData;

        CalcValueData()
            : m_timeData(0)
        {
        }

        CalcValueData(float data)
        {
            m_timeData = 0; // initialize this union first
            m_numberData = data;
        }

        CalcValueData(CSSLength data)
        {
            m_timeData = 0; // initialize this union first
            m_lengthData = data;
        }

        CalcValueData(CSSAngle data)
        {
            m_timeData = 0; // initialize this union first
            m_angleData = data;
        }

        CalcValueData(CSSTime data)
            : m_timeData(data)
        {
        }

        CalcValueData(CalcData* data)
        {
            m_timeData = 0; // initialize this union first
            m_calcData = data;
        }
    };

    CalcValue()
        : m_type(CalcValueType::ValueKind::kNone)
        , m_data(0.f)
    {
    }

    CalcValue(CalcValueType type)
        : m_type(type)
        , m_data(0.f)
    {
    }

    CalcValue(float data, bool isPercentage)
        : m_type(isPercentage ? CalcValueType::ValueKind::kPercentage
                              : CalcValueType::ValueKind::kNumber)
        , m_data(data)
    {
    }

    CalcValue(CSSLength data)
        : m_type(CalcValueType::ValueKind::kLength)
        , m_data(data)
    {
    }

    CalcValue(CSSAngle data)
        : m_type(CalcValueType::ValueKind::kAngle)
        , m_data(data)
    {
    }

    CalcValue(CSSTime data)
        : m_type(CalcValueType::ValueKind::kTime)
        , m_data(data)
    {
    }

    CalcValue(CalcData* data)
        : m_type(CalcValueType::ValueKind::kCalcData)
        , m_data(data)
    {
    }

    void setType(CalcValueType type)
    {
        m_type = type;
    }

    CalcValueType type() const
    {
        return m_type;
    }

    void setValue(CalcValueData data)
    {
        memcpy(&m_data, &data, sizeof(CalcValueData));
    }

    float numberValue() const;

    float percentageValue() const
    {
        STARFISH_ASSERT(m_type.isPercentage());
        return m_data.m_numberData;
    }

    CSSLength lengthValue() const
    {
        STARFISH_ASSERT(m_type.isLength());
        return m_data.m_lengthData;
    }

    CSSAngle angleValue() const;
    CSSTime timeValue() const;

    CalcData* calcDataValue() const
    {
        STARFISH_ASSERT(m_type.isCalcData());
        return m_data.m_calcData;
    }

    String* toString();
    bool equals(const CalcValue& with) const;

private:
    CalcValueType m_type;
    CalcValueData m_data;
};

class CalcTerm : public gc {
public:
    CalcTerm()
    {
    }

    bool hasValue() const
    {
        return m_values.size() > 0;
    }

    void appendValue(CalcValue value)
    {
        STARFISH_ASSERT(m_values.size() == 0 && m_operators.size() == 0);
        m_values.push_back(value);
    }

    void appendValue(bool isMul, CalcValue value)
    {
        m_operators.push_back(isMul);
        m_values.push_back(value);
    }

    GCVector<CalcValue>& values()
    {
        return m_values;
    }

    CalcValueType type() const;

    void combineNumberFactors();

    template <typename Leaf>
    float evaluate(Leaf& leaf) const;

    template <typename Leaf>
    CalcTerm* resolvedCopy(Leaf& leaf) const;

    String* toString();
    bool equals(CalcTerm* with) const;

private:
    GCVector<bool> m_operators;
    GCVector<CalcValue> m_values;
};

class CalcData : public gc {
public:
    enum class Type : uint8_t {
        kCalc,
        kMax,
        kMin,
        kClamp,
    };

    CalcData();

    CalcData(const std::string& type);

    void appendTerm(CalcTerm* term)
    {
        m_terms.push_back(term);
    }

    GCVector<CalcTerm*>& terms()
    {
        return m_terms;
    }

    CalcValueType calcValueType() const;

    // css-values-4 "Simplification": min()/max() whose arguments are all
    // comparable absolute values (numbers, absolute lengths, angles, times)
    // fold to the compared value at parse time; percentages keep min()/max().
    // Returns true when this data became a plain calc().
    bool foldComparableArguments();

    // Evaluates in float; |leaf| gives each value that is not a number in
    // its canonical unit.
    template <typename Leaf>
    float evaluate(Leaf& leaf) const;

    // A copy whose lengths are px as |leaf| resolves them.
    template <typename Leaf>
    CalcData* resolvedCopy(Leaf& leaf) const;

    // The computed value of a length calc(): font-relative and viewport
    // lengths resolve to px, and a calc() left with only px or only
    // percentages is that value (css-values-4 #calc-computed-value).
    // Descendants inherit the computed value (css-cascade-4 #inheriting),
    // so for an |inherited| property a calc() that keeps percentages is
    // copied with those lengths in px. |percentBasis| resolves percentages
    // too, for a property whose percentages refer to the element itself.
    Length computedLength(const Length& curFontSize, const Length& rootFontSize,
                          Optional<Font*> font, LayoutUnit viewportWidth,
                          LayoutUnit viewportHeight,
                          Optional<ComputedStyle*> cs, bool inherited = false,
                          Optional<float> percentBasis = nullptr);

    float numberValue() const;

    LayoutUnit specifiedValue(const LayoutUnit& parentContentLength,
                              Node* n) const;

    LayoutUnit specifiedFontValue(Node* n) const;

    CSSAngle angleValue() const;

    CSSTime timeValue() const;

    String* toString();

    bool equals(CalcData* with) const;

    void setSign(bool isPositive)
    {
        m_isPositive = isPositive;
    }

    bool isPositive() const
    {
        return m_isPositive;
    }

    size_t requiredArguemntsCount();

    void addArgumentsStartPostion(size_t position)
    {
        m_argumentsStartPostion.push_back(position);
    }

    Type type()
    {
        return m_type;
    }

    // The property takes no negative value, so a result clamps to 0
    // (css-values-4 #calc-range).
    void setNonNegative()
    {
        m_isNonNegative = true;
    }

private:
    float clampToRange(float value) const
    {
        return m_isNonNegative ? std::max(value, 0.f) : value;
    }

    GCVector<CalcTerm*> m_terms;
    GCAtomicVector<size_t> m_argumentsStartPostion;
    Type m_type = Type::kCalc;

    // Only supports numeric types
    bool m_isPositive = true;
    bool m_isNonNegative = false;
};
} // namespace Starfish

#endif
