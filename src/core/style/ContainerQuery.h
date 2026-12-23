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

#ifndef __StarfishContainerQuery__
#define __StarfishContainerQuery__

#include "core/layout/LayoutUtil.h"
#include "core/style/Length.h"
#include "core/style/Style.h"

namespace Starfish {

// What a query container is measured by: the size of its content box, on each
// axis its box is contained on, and what lengths in a query are relative to.
struct QueryContainerMetrics {
    Optional<LayoutUnit> width;
    Optional<LayoutUnit> height;
    float fontSize = 0;
    float rootFontSize = 0;
    LayoutUnit viewportWidth;
    LayoutUnit viewportHeight;

    bool operator==(const QueryContainerMetrics& other) const;
};

// Unknown differs from false in that its negation is unknown too.
// https://drafts.csswg.org/mediaqueries-4/#evaluating
enum class QueryResult : uint8_t { False, True, Unknown };

// https://drafts.csswg.org/css-conditional-5/#typedef-container-query
class ContainerQuery : public gc {
public:
    virtual ~ContainerQuery()
    {
    }

    // Whether a query container of the type can answer the query. None can
    // answer one with a feature that is unknown.
    virtual bool canQuery(ContainerTypeValue type) const = 0;
    virtual QueryResult evaluate(
        const QueryContainerMetrics& container) const = 0;
};

// <general-enclosed>, and whatever else in parentheses is not supported.
class UnknownContainerQuery final : public ContainerQuery {
public:
    bool canQuery(ContainerTypeValue type) const override
    {
        return false;
    }

    QueryResult evaluate(const QueryContainerMetrics& container) const override
    {
        return QueryResult::Unknown;
    }
};

class CombinedContainerQuery final : public ContainerQuery {
public:
    enum class Operator : uint8_t { Not, And, Or };

    CombinedContainerQuery(Operator op,
                           const GCVector<ContainerQuery*>& operands)
        : m_operands(operands)
        , m_operator(op)
    {
    }

    bool canQuery(ContainerTypeValue type) const override;
    QueryResult evaluate(const QueryContainerMetrics& container) const override;

private:
    GCVector<ContainerQuery*> m_operands;
    Operator m_operator;
};

// A size feature, in a boolean context as long as it is compared to nothing.
// https://drafts.csswg.org/css-conditional-5/#container-features
class SizeContainerQuery : public ContainerQuery {
public:
    enum class Comparison : uint8_t {
        Less,
        LessOrEqual,
        Equal,
        GreaterOrEqual,
        Greater
    };

    // Returns nothing if there is no feature of that name.
    static Optional<SizeContainerQuery*> create(String* name);

    // Whether the feature takes min-, max-, and comparison operators.
    virtual bool isRange() const
    {
        return true;
    }

    // Also requires the feature to compare to the value like that. Returns
    // the serialized value, or nothing if the feature cannot have it.
    virtual Optional<String*> compare(Comparison comparison, String* value) = 0;
};

// width, height, inline-size, and block-size
class LengthContainerQuery final : public SizeContainerQuery {
public:
    explicit LengthContainerQuery(bool isWidth)
        : m_isWidth(isWidth)
    {
    }

    Optional<String*> compare(Comparison comparison, String* value) override;
    bool canQuery(ContainerTypeValue type) const override;
    QueryResult evaluate(const QueryContainerMetrics& container) const override;

private:
    struct LengthComparison {
        Comparison comparison;
        Length length;
    };
    GCVector<LengthComparison> m_comparisons;
    bool m_isWidth;
};

class AspectRatioContainerQuery final : public SizeContainerQuery {
public:
    Optional<String*> compare(Comparison comparison, String* value) override;
    bool canQuery(ContainerTypeValue type) const override;
    QueryResult evaluate(const QueryContainerMetrics& container) const override;

private:
    struct RatioComparison {
        Comparison comparison;
        float width;
        float height;
    };
    GCAtomicVector<RatioComparison> m_comparisons;
};

class OrientationContainerQuery final : public SizeContainerQuery {
public:
    bool isRange() const override
    {
        return false;
    }

    Optional<String*> compare(Comparison comparison, String* value) override;
    bool canQuery(ContainerTypeValue type) const override;
    QueryResult evaluate(const QueryContainerMetrics& container) const override;

private:
    Optional<bool> m_isPortrait;
};

// https://drafts.csswg.org/css-conditional-5/#typedef-container-condition
struct ContainerCondition {
    // Both as they are serialized; empty if there is none.
    String* nameText() const;
    String* text() const;

    // Empty if the condition gives no name.
    AtomicString name;
    Optional<ContainerQuery*> query;
    String* queryText = String::emptyString;
};

} // namespace Starfish

#endif
