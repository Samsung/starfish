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

#ifndef __StarfishFrameTableCollapsedBorders__
#define __StarfishFrameTableCollapsedBorders__

#include "core/layout/FrameBox.h"

#include <vector>

namespace Starfish {

class Canvas;
class FrameTableBox;
class FrameTableCellBox;
class FrameTableRowBox;
class RowStruct;

// One border segment of the table grid after conflict resolution
// (CSS2 §17.6.2.1): the edge of one slot, between two rows or two columns.
struct CollapsedBorderEdge {
    // Which kind of box the winning border came from, weakest first.
    enum Origin : uint8_t {
        Table,
        ColumnGroup,
        Column,
        RowGroup,
        Row,
        Cell,
    };

    CollapsedBorderEdge()
        : width(0)
        , style(NoneBorderStyleValue)
        , origin(Table)
        , side(FrameBox::TopSide)
        , owner(nullptr)
    {
    }

    // The color as the winning box's style has it now: a new color does not
    // lay the table out again.
    Unit::Color currentColor() const;

    // The border, if any, that is painted on this edge.
    bool isVisible() const
    {
        return width > 0 && style != NoneBorderStyleValue &&
               style != HiddenBorderStyleValue;
    }

    LayoutUnit visibleWidth() const
    {
        return isVisible() ? width : LayoutUnit();
    }

    // The grid line runs through the border. The box after it (below or to
    // the right) takes the smaller half, the box before it the rest.
    LayoutUnit halfAfter() const;
    LayoutUnit halfBefore() const
    {
        return visibleWidth() - halfAfter();
    }

    // Whether this border wins the conflict against |other|.
    bool beats(const CollapsedBorderEdge& other) const;

    LayoutUnit width;
    BorderStyleValue style : 4;
    Origin origin : 3;
    FrameBox::BoxSide side : 2;
    // Only visible edges are kept, in column order within each row.
    size_t column = 0;
    // The box whose border won, and the side of it.
    Frame* owner;
};

// The strip one edge's border paints over, reaching over the corners it
// meets.
struct CollapsedBorderSegment {
    LayoutRect band;
    FrameBox::BoxSide side;
    const CollapsedBorderEdge* edge;
    // The grid line crossing where the segment starts.
    size_t row;
    size_t column;
};

// The borders of a table in the collapsing border model (CSS2 §17.6.2).
// The table resolves them from the styles of its parts before layout. Each
// cell then lays out with half of the borders on its edges, the table with
// half of its outer ones, and the table paints all of them.
class CollapsedBorders : public gc {
public:
    CollapsedBorders();

    // Resolves the borders for the current parts of |table| and stores each
    // cell's share of them.
    void resolve(FrameTableBox* table, LayoutContext& ctx);
    void invalidateGeometry()
    {
        m_columnLine.clear();
    }
    static void invalidateParts(FrameTableBox* table);

    bool hasGrid() const
    {
        return m_rows && m_columns;
    }

    bool hasVisibleEdges() const
    {
        return !m_horizontal.edges.empty() || !m_vertical.edges.empty();
    }

    // The table's own border widths: half of its outer borders.
    const LayoutBoxSurroundData& tableBorder() const
    {
        return m_tableBorder;
    }

    // Paints every border of the table, in the table's coordinates.
    void paint(Canvas* canvas);
    // Paints the borders around |cell| again, in its coordinates, for a
    // cell that paints apart from the table and covers them.
    void paintAroundCell(Canvas* canvas, FrameTableCellBox* cell);
    // Where the borders paint, in the table's coordinates; wider borders of
    // later rows spill past the table's border box.
    LayoutRect inkRect();

private:
    struct EdgeRows {
        GCVector<CollapsedBorderEdge> edges;
        GCAtomicVector<size_t> offsets;
        void reset(size_t rows);
        const CollapsedBorderEdge& at(size_t row, size_t column) const;
    };

    const CollapsedBorderEdge& horizontal(size_t row, size_t column) const
    {
        return m_horizontal.at(row, column);
    }

    const CollapsedBorderEdge& vertical(size_t row, size_t column) const
    {
        return m_vertical.at(row, column);
    }

    GCVector<CollapsedBorderSegment> segments(
        Optional<FrameTableCellBox*> cell);
    void paintEdges(Canvas* canvas, Optional<FrameTableCellBox*> cell);
    void computeCellBorders(LayoutContext& ctx);
    void computeTableBorder();
    void computeGeometry();
    size_t endRow(size_t row, FrameTableCellBox* cell) const;

    size_t m_rows;
    size_t m_columns;
    EdgeRows m_horizontal;
    EdgeRows m_vertical;
    GCVector<RowStruct*> m_grid;
    GCAtomicVector<size_t> m_sectionEnd;
    GCUnorderedMap<FrameTableRowBox*, size_t> m_rowIndices;
    GCAtomicVector<LayoutUnit> m_rowLine;
    GCAtomicVector<LayoutUnit> m_columnLine;
    bool m_rtl = false;
    LayoutBoxSurroundData m_tableBorder;
};
} // namespace Starfish

#endif
