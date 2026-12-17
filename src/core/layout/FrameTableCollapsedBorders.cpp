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
#include "core/dom/Node.h"
#include "core/layout/FrameTableCollapsedBorders.h"
#include "core/layout/FrameTableBox.h"
#include "core/layout/FrameTableCellBox.h"
#include "core/layout/FrameTableColBox.h"
#include "core/layout/FrameTableRowBox.h"
#include "core/layout/FrameTableSectionBox.h"
#include "core/modules/canvas/Canvas.h"

#include <algorithm>
#include <cmath>

namespace Starfish {

// CSS2 §17.6.2.1: the styles in order of priority, weakest first.
static int borderStyleRank(BorderStyleValue style)
{
    switch (style) {
    case InsetBorderStyleValue:
        return 1;
    case GrooveBorderStyleValue:
        return 2;
    case OutsetBorderStyleValue:
        return 3;
    case RidgeBorderStyleValue:
        return 4;
    case DottedBorderStyleValue:
        return 5;
    case DashedBorderStyleValue:
        return 6;
    case SolidBorderStyleValue:
        return 7;
    case DoubleBorderStyleValue:
        return 8;
    default:
        return 0;
    }
}

LayoutUnit CollapsedBorderEdge::halfAfter() const
{
    return LayoutUnit(std::floor(visibleWidth().toDouble() / 2));
}

// CSS2 §17.6.2.1 Border conflict resolution.
bool CollapsedBorderEdge::beats(const CollapsedBorderEdge& other) const
{
    // 'hidden' suppresses every other border on the edge.
    if (other.style == HiddenBorderStyleValue) {
        return false;
    }
    if (style == HiddenBorderStyleValue) {
        return true;
    }
    // 'none' has the lowest priority.
    if (style == NoneBorderStyleValue) {
        return false;
    }
    if (other.style == NoneBorderStyleValue) {
        return true;
    }
    if (width != other.width) {
        return width > other.width;
    }
    int rank = borderStyleRank(style);
    int otherRank = borderStyleRank(other.style);
    if (rank != otherRank) {
        return rank > otherRank;
    }
    // On a tie the border met first, the one further left or further up,
    // wins, so a later one must be strictly stronger.
    return origin > other.origin;
}

static BorderValue borderValueOf(Frame* frame, FrameBox::BoxSide side)
{
    BorderData border = frame->style()->border();
    switch (side) {
    case FrameBox::TopSide:
        return border.top();
    case FrameBox::RightSide:
        return border.right();
    case FrameBox::BottomSide:
        return border.bottom();
    case FrameBox::LeftSide:
        break;
    }
    return border.left();
}

Unit::Color CollapsedBorderEdge::currentColor() const
{
    return borderValueOf(owner, side).color();
}

static CollapsedBorderEdge borderOf(Frame* frame, FrameBox::BoxSide side,
                                    CollapsedBorderEdge::Origin origin)
{
    BorderValue value = borderValueOf(frame, side);

    CollapsedBorderEdge edge;
    edge.style = value.style();
    edge.origin = origin;
    edge.side = side;
    edge.owner = frame;
    if (value.hasBorderStyle() && value.width().isSpecified()) {
        edge.width = value.width().specifiedValue(LayoutUnit(), frame);
    }
    return edge;
}

static void contest(CollapsedBorderEdge& edge, Frame* frame,
                    FrameBox::BoxSide side, CollapsedBorderEdge::Origin origin)
{
    if (!frame) {
        return;
    }
    CollapsedBorderEdge candidate = borderOf(frame, side, origin);
    if (candidate.beats(edge)) {
        edge = candidate;
    }
}

CollapsedBorders::CollapsedBorders()
    : m_rows(0)
    , m_columns(0)
{
}

bool CollapsedBorders::resolve(FrameTableBox* table)
{
    m_rows = 0;
    m_columns = 0;
    m_horizontal.clear();
    m_vertical.clear();
    m_rowBoxes.clear();
    m_cells.clear();
    m_placements.clear();
    m_tableBorder = LayoutBoxSurroundData();

    // 1. The row groups in the order layoutHeight() stacks them.
    GCVector<FrameTableSectionBox*> sections;
    FrameTableSectionBox* thead = table->thead();
    FrameTableSectionBox* tfoot = table->tfoot();
    if (thead) {
        sections.push_back(thead);
    }
    for (Frame* c = table->firstChild(); c; c = c->next()) {
        if (c->isFrameTableSectionBox() && c != thead && c != tfoot) {
            sections.push_back(c->asFrameTableSectionBox());
        }
    }
    if (tfoot) {
        sections.push_back(tfoot);
    }

    GCVector<FrameTableSectionBox*> sectionOfRow;
    std::vector<size_t> sectionEnd;
    for (FrameTableSectionBox* section : sections) {
        size_t first = m_rowBoxes.size();
        for (Frame* r = section->firstChild(); r; r = r->next()) {
            if (r->isFrameTableRowBox()) {
                m_rowBoxes.push_back(r->asFrameTableRowBox());
                sectionOfRow.push_back(section);
            }
        }
        for (size_t i = first; i < m_rowBoxes.size(); i++) {
            sectionEnd.push_back(m_rowBoxes.size());
        }
    }
    m_rows = m_rowBoxes.size();

    // 2. Place the cells in the slots (HTML "forming a table"); a cell does
    // not span past its row group.
    std::vector<std::vector<int>> owner(m_rows);
    auto occupied = [&](size_t r, size_t c) {
        return c < owner[r].size() && owner[r][c] >= 0;
    };
    for (size_t r = 0; r < m_rows; r++) {
        size_t c = 0;
        for (Frame* f = m_rowBoxes[r]->firstChild(); f; f = f->next()) {
            if (!f->isFrameTableCellBox()) {
                continue;
            }
            FrameTableCellBox* cell = f->asFrameTableCellBox();
            while (occupied(r, c)) {
                c++;
            }
            Placement p;
            p.row = r;
            p.column = c;
            p.columnSpan = std::max<size_t>(1, cell->colspan());
            p.rowSpan = cell->rowspan();
            if (p.rowSpan == 0 || r + p.rowSpan > sectionEnd[r]) {
                p.rowSpan = sectionEnd[r] - r;
            }
            int index = m_cells.size();
            m_cells.push_back(cell);
            m_placements.push_back(p);
            for (size_t y = r; y < r + p.rowSpan; y++) {
                if (owner[y].size() < c + p.columnSpan) {
                    owner[y].resize(c + p.columnSpan, -1);
                }
                for (size_t x = c; x < c + p.columnSpan; x++) {
                    owner[y][x] = index;
                }
            }
            m_columns = std::max(m_columns, c + p.columnSpan);
            c += p.columnSpan;
        }
    }
    if (!hasGrid()) {
        return false;
    }
    auto cellAt = [&](size_t r, size_t c) -> int {
        return c < owner[r].size() ? owner[r][c] : -1;
    };

    // 3. The column and column group of each grid column.
    GCVector<FrameTableColBox*> columnOf;
    GCVector<FrameTableColBox*> groupOf;
    for (size_t c = 0; c < m_columns; c++) {
        columnOf.push_back(nullptr);
        groupOf.push_back(nullptr);
    }
    size_t next = 0;
    auto assign = [&](FrameTableColBox* column, FrameTableColBox* group,
                      size_t span) {
        for (size_t i = 0; i < span && next < m_columns; i++, next++) {
            columnOf[next] = column;
            groupOf[next] = group;
        }
    };
    for (Frame* c = table->firstChild(); c; c = c->next()) {
        if (!c->isFrameTableColBox()) {
            continue;
        }
        FrameTableColBox* box = c->asFrameTableColBox();
        if (box->style()->display() != TableColumnGroupDisplayValue) {
            assign(box, nullptr, box->span());
        } else if (!box->hasChildColBox()) {
            assign(nullptr, box, box->span());
        } else {
            for (Frame* col = box->firstChild(); col; col = col->next()) {
                if (col->isFrameTableColBox()) {
                    assign(col->asFrameTableColBox(), box,
                           col->asFrameTableColBox()->span());
                }
            }
        }
    }

    // 4. Resolve each edge. Candidates are offered left to right and top to
    // bottom, so on a full tie the first one stays.
    m_horizontal.resize((m_rows + 1) * m_columns);
    for (size_t r = 0; r <= m_rows; r++) {
        for (size_t c = 0; c < m_columns; c++) {
            CollapsedBorderEdge& edge = horizontal(r, c);
            int above = r > 0 ? cellAt(r - 1, c) : -1;
            int below = r < m_rows ? cellAt(r, c) : -1;
            if (above >= 0 && above == below) {
                edge.insideCell = true;
                continue;
            }
            if (above >= 0) {
                contest(edge, m_cells[above], FrameBox::BottomSide,
                        CollapsedBorderEdge::Cell);
            }
            if (below >= 0) {
                contest(edge, m_cells[below], FrameBox::TopSide,
                        CollapsedBorderEdge::Cell);
            }
            if (r > 0) {
                contest(edge, m_rowBoxes[r - 1], FrameBox::BottomSide,
                        CollapsedBorderEdge::Row);
            }
            if (r < m_rows) {
                contest(edge, m_rowBoxes[r], FrameBox::TopSide,
                        CollapsedBorderEdge::Row);
            }
            if (r > 0 &&
                (r == m_rows || sectionOfRow[r] != sectionOfRow[r - 1])) {
                contest(edge, sectionOfRow[r - 1], FrameBox::BottomSide,
                        CollapsedBorderEdge::RowGroup);
            }
            if (r < m_rows &&
                (r == 0 || sectionOfRow[r] != sectionOfRow[r - 1])) {
                contest(edge, sectionOfRow[r], FrameBox::TopSide,
                        CollapsedBorderEdge::RowGroup);
            }
            if (r == 0 || r == m_rows) {
                FrameBox::BoxSide side =
                    r == 0 ? FrameBox::TopSide : FrameBox::BottomSide;
                contest(edge, columnOf[c], side, CollapsedBorderEdge::Column);
                contest(edge, groupOf[c], side,
                        CollapsedBorderEdge::ColumnGroup);
                contest(edge, table, side, CollapsedBorderEdge::Table);
            }
        }
    }

    m_vertical.resize(m_rows * (m_columns + 1));
    for (size_t r = 0; r < m_rows; r++) {
        for (size_t c = 0; c <= m_columns; c++) {
            CollapsedBorderEdge& edge = vertical(r, c);
            int left = c > 0 ? cellAt(r, c - 1) : -1;
            int right = c < m_columns ? cellAt(r, c) : -1;
            if (left >= 0 && left == right) {
                edge.insideCell = true;
                continue;
            }
            if (left >= 0) {
                contest(edge, m_cells[left], FrameBox::RightSide,
                        CollapsedBorderEdge::Cell);
            }
            if (right >= 0) {
                contest(edge, m_cells[right], FrameBox::LeftSide,
                        CollapsedBorderEdge::Cell);
            }
            if (c > 0) {
                contest(edge, columnOf[c - 1], FrameBox::RightSide,
                        CollapsedBorderEdge::Column);
            }
            if (c < m_columns) {
                contest(edge, columnOf[c], FrameBox::LeftSide,
                        CollapsedBorderEdge::Column);
            }
            if (c > 0 && (c == m_columns || groupOf[c] != groupOf[c - 1])) {
                contest(edge, groupOf[c - 1], FrameBox::RightSide,
                        CollapsedBorderEdge::ColumnGroup);
            }
            if (c < m_columns && (c == 0 || groupOf[c] != groupOf[c - 1])) {
                contest(edge, groupOf[c], FrameBox::LeftSide,
                        CollapsedBorderEdge::ColumnGroup);
            }
            if (c == 0 || c == m_columns) {
                FrameBox::BoxSide side =
                    c == 0 ? FrameBox::LeftSide : FrameBox::RightSide;
                contest(edge, m_rowBoxes[r], side, CollapsedBorderEdge::Row);
                contest(edge, sectionOfRow[r], side,
                        CollapsedBorderEdge::RowGroup);
                contest(edge, table, side, CollapsedBorderEdge::Table);
            }
        }
    }

    computeCellBorders();
    computeTableBorder();
    return true;
}

// Each cell lays out with half of the borders on its edges; a side along
// several slots takes the widest of them.
void CollapsedBorders::computeCellBorders()
{
    for (size_t i = 0; i < m_cells.size(); i++) {
        const Placement& p = m_placements[i];
        LayoutUnit top, right, bottom, left;
        for (size_t c = p.column; c < p.column + p.columnSpan; c++) {
            top = std::max(top, horizontal(p.row, c).halfAfter());
            bottom =
                std::max(bottom, horizontal(p.row + p.rowSpan, c).halfBefore());
        }
        for (size_t r = p.row; r < p.row + p.rowSpan; r++) {
            left = std::max(left, vertical(r, p.column).halfAfter());
            right = std::max(right,
                             vertical(r, p.column + p.columnSpan).halfBefore());
        }
        m_cells[i]->setCollapsedBorder(
            LayoutBoxSurroundData(top, right, bottom, left));
    }
}

// CSS2 §17.6.2: the table's border is half of the first row's outer left
// and right borders, and half of the widest outer top and bottom borders.
// Wider borders of later rows spill into the margin.
void CollapsedBorders::computeTableBorder()
{
    LayoutUnit top, bottom;
    for (size_t c = 0; c < m_columns; c++) {
        top = std::max(top, horizontal(0, c).halfBefore());
        bottom = std::max(bottom, horizontal(m_rows, c).halfAfter());
    }
    m_tableBorder =
        LayoutBoxSurroundData(top, vertical(0, m_columns).halfAfter(), bottom,
                              vertical(0, 0).halfBefore());
}

void CollapsedBorders::paint(Canvas* canvas)
{
    paintEdges(canvas, Optional<size_t>());
}

void CollapsedBorders::paintAroundCell(Canvas* canvas, FrameTableCellBox* cell)
{
    for (size_t i = 0; i < m_cells.size(); i++) {
        if (m_cells[i] == cell) {
            paintEdges(canvas, i);
            return;
        }
    }
}

LayoutRect CollapsedBorders::inkRect()
{
    LayoutRect ink;
    for (const CollapsedBorderSegment& s : segments(Optional<size_t>())) {
        ink.unite(s.band);
    }
    return ink;
}

std::vector<CollapsedBorderSegment> CollapsedBorders::segments(
    Optional<size_t> onlyCell)
{
    std::vector<CollapsedBorderSegment> segments;
    if (!hasGrid()) {
        return segments;
    }

    // The grid lines, in the table's coordinates. A row line is the top of
    // a row box; a column line is where a cell starts or ends.
    std::vector<LayoutUnit> rowLine(m_rows + 1);
    for (size_t r = 0; r < m_rows; r++) {
        FrameTableRowBox* row = m_rowBoxes[r];
        FrameTableSectionBox* section = row->sectionBox();
        rowLine[r] = section->y() + row->y();
        if (r + 1 == m_rows) {
            rowLine[r + 1] = rowLine[r] + row->height();
        }
    }
    std::vector<LayoutUnit> columnLine(m_columns + 1);
    std::vector<bool> knownColumn(m_columns + 1, false);
    for (size_t i = 0; i < m_cells.size(); i++) {
        FrameTableCellBox* cell = m_cells[i];
        FrameTableRowBox* row = cell->rowBox();
        LayoutUnit x = row->sectionBox()->x() + row->x() + cell->x();
        const Placement& p = m_placements[i];
        if (!knownColumn[p.column]) {
            columnLine[p.column] = x;
            knownColumn[p.column] = true;
        }
        size_t end = p.column + p.columnSpan;
        if (!knownColumn[end]) {
            columnLine[end] = x + cell->width();
            knownColumn[end] = true;
        }
    }
    // A line only spanning cells cross lies between its neighbors; no
    // border meets it.
    for (size_t c = 1; c < m_columns; c++) {
        if (!knownColumn[c]) {
            columnLine[c] = columnLine[c - 1];
        }
    }

    auto verticalAt = [&](size_t r, size_t c) -> LayoutUnit {
        // The widest vertical border meeting the row line r at column line c.
        LayoutUnit w;
        if (r > 0) {
            w = std::max(w, vertical(r - 1, c).visibleWidth());
        }
        if (r < m_rows) {
            w = std::max(w, vertical(r, c).visibleWidth());
        }
        return w;
    };
    auto horizontalAt = [&](size_t r, size_t c) -> LayoutUnit {
        LayoutUnit w;
        if (c > 0) {
            w = std::max(w, horizontal(r, c - 1).visibleWidth());
        }
        if (c < m_columns) {
            w = std::max(w, horizontal(r, c).visibleWidth());
        }
        return w;
    };
    auto before = [](LayoutUnit w) {
        return w - LayoutUnit(std::floor(w.toDouble() / 2));
    };
    auto after = [](LayoutUnit w) {
        return LayoutUnit(std::floor(w.toDouble() / 2));
    };

    // Painting only around one cell, the edges are those of its slots, in
    // the cell's coordinates.
    size_t firstRow = 0, endRow = m_rows;
    size_t firstColumn = 0, endColumn = m_columns;
    LayoutUnit originX, originY;
    if (onlyCell) {
        const Placement& p = m_placements[onlyCell.value()];
        firstRow = p.row;
        endRow = p.row + p.rowSpan;
        firstColumn = p.column;
        endColumn = p.column + p.columnSpan;
        originX = columnLine[firstColumn];
        originY = rowLine[firstRow];
    }
    auto bounds = [&](size_t r, size_t c, FrameBox::BoxSide side) {
        if (!onlyCell) {
            return true;
        }
        if (side == FrameBox::TopSide) {
            return (r == firstRow || r == endRow) && c >= firstColumn &&
                   c < endColumn;
        }
        return (c == firstColumn || c == endColumn) && r >= firstRow &&
               r < endRow;
    };

    // Each segment reaches over the corners it meets, and the stronger
    // borders are painted last, so a corner shows the winning border.
    for (size_t r = 0; r <= m_rows; r++) {
        for (size_t c = 0; c < m_columns; c++) {
            const CollapsedBorderEdge& edge = horizontal(r, c);
            if (!edge.isVisible() || !bounds(r, c, FrameBox::TopSide)) {
                continue;
            }
            LayoutUnit x1 = columnLine[c] - before(verticalAt(r, c));
            LayoutUnit x2 = columnLine[c + 1] + after(verticalAt(r, c + 1));
            LayoutUnit y = rowLine[r] - edge.halfBefore();
            segments.push_back(
                { LayoutRect(x1 - originX, y - originY, x2 - x1, edge.width),
                  FrameBox::TopSide, &edge, r, c });
        }
    }
    for (size_t r = 0; r < m_rows; r++) {
        for (size_t c = 0; c <= m_columns; c++) {
            const CollapsedBorderEdge& edge = vertical(r, c);
            if (!edge.isVisible() || !bounds(r, c, FrameBox::LeftSide)) {
                continue;
            }
            LayoutUnit y1 = rowLine[r] - before(horizontalAt(r, c));
            LayoutUnit y2 = rowLine[r + 1] + after(horizontalAt(r + 1, c));
            LayoutUnit x = columnLine[c] - edge.halfBefore();
            segments.push_back(
                { LayoutRect(x - originX, y1 - originY, edge.width, y2 - y1),
                  FrameBox::LeftSide, &edge, r, c });
        }
    }
    return segments;
}

void CollapsedBorders::paintEdges(Canvas* canvas, Optional<size_t> onlyCell)
{
    std::vector<CollapsedBorderSegment> segments = this->segments(onlyCell);
    // Between equal borders the corner goes to the one from further up and
    // further left, as the conflict on an edge does: it is painted last.
    std::sort(
        segments.begin(), segments.end(),
        [](const CollapsedBorderSegment& a, const CollapsedBorderSegment& b) {
            if (b.edge->beats(*a.edge)) {
                return true;
            }
            if (a.edge->beats(*b.edge)) {
                return false;
            }
            if (a.row != b.row) {
                return a.row > b.row;
            }
            if (a.column != b.column) {
                return a.column > b.column;
            }
            return a.side == FrameBox::TopSide && b.side == FrameBox::LeftSide;
        });

    for (const CollapsedBorderSegment& s : segments) {
        // CSS2 §17.6.3: in the collapsing border model 'inset' is drawn
        // as 'ridge' and 'outset' as 'groove'.
        BorderStyleValue style = s.edge->style;
        if (style == InsetBorderStyleValue) {
            style = RidgeBorderStyleValue;
        } else if (style == OutsetBorderStyleValue) {
            style = GrooveBorderStyleValue;
        }
        // Snap the edges to device pixels as a box's own borders are.
        Unit::Rect snapped = canvas->snapRectToDevicePixels(
            Unit::Rect(s.band.x().toFloat(), s.band.y().toFloat(),
                       s.band.width().toFloat(), s.band.height().toFloat()));
        LayoutRect band(snapped.x(), snapped.y(), snapped.width(),
                        snapped.height());
        FrameBox::paintBorderBand(canvas, s.side, band, style,
                                  s.edge->currentColor());
    }
}
} // namespace Starfish
