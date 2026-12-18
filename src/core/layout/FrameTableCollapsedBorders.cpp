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
    return origin > other.origin;
}

static BorderValue borderValueOf(Frame* frame, FrameBox::BoxSide side)
{
    auto data = frame->style()->nullableBorder();
    if (!data) {
        return BorderValue();
    }
    auto& border = *data.value();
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

void CollapsedBorders::EdgeRows::reset(size_t rows)
{
    edges.clear();
    offsets.resize(rows + 1);
    offsets[0] = 0;
}

const CollapsedBorderEdge& CollapsedBorders::EdgeRows::at(size_t row,
                                                          size_t column) const
{
    static const CollapsedBorderEdge empty;
    size_t first = offsets[row], last = offsets[row + 1];
    if (first == last) {
        return empty;
    }
    // A fully bordered row has no gaps.
    if (column < last - first && edges[first + column].column == column) {
        return edges[first + column];
    }
    while (first < last) {
        size_t mid = first + (last - first) / 2;
        if (edges[mid].column < column) {
            first = mid + 1;
        } else {
            last = mid;
        }
    }
    if (first < offsets[row + 1] && edges[first].column == column) {
        return edges[first];
    }
    return empty;
}

size_t CollapsedBorders::endRow(size_t row, FrameTableCellBox* cell) const
{
    size_t span = cell->updatedRowspan();
    return span ? row + std::min(span, m_sectionEnd[row] - row)
                : m_sectionEnd[row];
}

void CollapsedBorders::resolve(FrameTableBox* table, LayoutContext& ctx)
{
    invalidateGeometry();
    m_grid.clear();
    m_rowIndices.clear();
    m_sectionEnd.clear();
    m_tableBorder = LayoutBoxSurroundData();
    m_columns = 0;
    m_rtl = table->style()->direction() == RtlDirectionValue;

    // Use layout's adjusted spans and column indices in visual section order.
    GCVector<FrameTableSectionBox*> sectionOfRow;
    auto append = [&](FrameTableSectionBox* section) {
        size_t end = m_grid.size() + section->grid().size();
        for (auto* row : section->grid()) {
            m_rowIndices[row->tableRow()] = m_grid.size();
            m_grid.push_back(row);
            sectionOfRow.push_back(section);
            m_sectionEnd.push_back(end);
            for (auto* entry : row->cells()) {
                auto* cell = entry->cell();
                m_columns = std::max(m_columns, cell->absoluteColumnIndex() +
                                                    cell->updatedColspan());
            }
        }
    };
    auto* head = table->thead();
    auto* foot = table->tfoot();
    if (head) {
        append(head);
    }
    for (Frame* part = table->firstChild(); part; part = part->next()) {
        if (part->isFrameTableSectionBox() && part != head && part != foot) {
            append(part->asFrameTableSectionBox());
        }
    }
    if (foot) {
        append(foot);
    }
    m_rows = m_grid.size();
    m_horizontal.reset(m_rows + 1);
    m_vertical.reset(m_rows);
    if (!hasGrid()) {
        return;
    }

    // Associate each grid column with its column and group.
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

    // Only adjacent rows can contest a grid line. Carry spanning cells
    // forward until the end of their row group, without a dense slot matrix.
    GCVector<FrameTableCellBox*> previous, current;
    previous.resize(m_columns);
    current.resize(m_columns);
    std::vector<size_t> until(m_columns, 0);
    for (size_t r = 0; r <= m_rows; r++) {
        for (size_t c = 0; c < m_columns; c++) {
            current[c] = r < until[c] ? previous[c] : nullptr;
        }
        if (r < m_rows) {
            for (auto* entry : m_grid[r]->cells()) {
                auto* cell = entry->cell();
                size_t first = cell->absoluteColumnIndex();
                for (size_t c = first; c < first + cell->updatedColspan();
                     c++) {
                    current[c] = cell;
                    until[c] = endRow(r, cell);
                }
            }
        }
        for (size_t c = 0; c < m_columns; c++) {
            CollapsedBorderEdge edge;
            auto* above = r ? previous[c] : nullptr;
            auto* below = current[c];
            if (above && above == below) {
                continue;
            }
            contest(edge, above, FrameBox::BottomSide,
                    CollapsedBorderEdge::Cell);
            contest(edge, below, FrameBox::TopSide, CollapsedBorderEdge::Cell);
            if (r > 0) {
                contest(edge, m_grid[r - 1]->tableRow(), FrameBox::BottomSide,
                        CollapsedBorderEdge::Row);
            }
            if (r < m_rows) {
                contest(edge, m_grid[r]->tableRow(), FrameBox::TopSide,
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
            if (edge.isVisible()) {
                edge.column = c;
                m_horizontal.edges.push_back(edge);
            }
        }
        m_horizontal.offsets[r + 1] = m_horizontal.edges.size();
        if (r == m_rows) {
            break;
        }
        for (size_t c = 0; c <= m_columns; c++) {
            CollapsedBorderEdge edge;
            auto* left = c ? current[c - 1] : nullptr;
            auto* right = c < m_columns ? current[c] : nullptr;
            if (left && left == right) {
                continue;
            }
            // CSS2 §17.6.2.1 breaks ties in favor of the inline-start box.
            auto pair = [&](Frame* before, Frame* after,
                            CollapsedBorderEdge::Origin origin) {
                if (m_rtl) {
                    contest(edge, after, FrameBox::LeftSide, origin);
                    contest(edge, before, FrameBox::RightSide, origin);
                } else {
                    contest(edge, before, FrameBox::RightSide, origin);
                    contest(edge, after, FrameBox::LeftSide, origin);
                }
            };
            pair(left, right, CollapsedBorderEdge::Cell);
            pair(c ? columnOf[c - 1] : nullptr,
                 c < m_columns ? columnOf[c] : nullptr,
                 CollapsedBorderEdge::Column);
            auto* leftGroup = c ? groupOf[c - 1] : nullptr;
            auto* rightGroup = c < m_columns ? groupOf[c] : nullptr;
            if (leftGroup != rightGroup) {
                pair(leftGroup, rightGroup, CollapsedBorderEdge::ColumnGroup);
            }
            if (c == 0 || c == m_columns) {
                FrameBox::BoxSide side =
                    c == 0 ? FrameBox::LeftSide : FrameBox::RightSide;
                contest(edge, m_grid[r]->tableRow(), side,
                        CollapsedBorderEdge::Row);
                contest(edge, sectionOfRow[r], side,
                        CollapsedBorderEdge::RowGroup);
                contest(edge, table, side, CollapsedBorderEdge::Table);
            }
            if (edge.isVisible()) {
                edge.column = c;
                m_vertical.edges.push_back(edge);
            }
        }
        m_vertical.offsets[r + 1] = m_vertical.edges.size();
        previous.swap(current);
    }
    computeCellBorders(ctx);
    computeTableBorder();
}

void CollapsedBorders::computeCellBorders(LayoutContext& ctx)
{
    for (size_t r = 0; r < m_rows; r++) {
        for (auto* entry : m_grid[r]->cells()) {
            auto* cell = entry->cell();
            size_t first = cell->absoluteColumnIndex();
            size_t last = first + cell->updatedColspan();
            size_t end = endRow(r, cell);
            LayoutUnit top, right, bottom, left;
            for (size_t c = first; c < last; c++) {
                top = std::max(top, horizontal(r, c).halfAfter());
                bottom = std::max(bottom, horizontal(end, c).halfBefore());
            }
            for (size_t y = r; y < end; y++) {
                left = std::max(left, vertical(y, first).halfAfter());
                right = std::max(right, vertical(y, last).halfBefore());
            }
            // Intrinsic sizing restores both padding and borders together.
            cell->computeBorderMarginPadding(
                ctx, containingBlock(cell)->contentWidth());
            cell->setBorderTop(top);
            cell->setBorderRight(right);
            cell->setBorderBottom(bottom);
            cell->setBorderLeft(left);
        }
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
    paintEdges(canvas, NullOption);
}

void CollapsedBorders::paintAroundCell(Canvas* canvas, FrameTableCellBox* cell)
{
    paintEdges(canvas, cell);
}

void CollapsedBorders::invalidateParts(FrameTableBox* table)
{
    // Style changes can precede layout, when cached rows may be detached.
    auto invalidate = [](Frame* part) {
        if (part->isPositioned() ||
            part->asFrameBox()->canOwnsStackingContext()) {
            part->markNeedsPainting();
        }
    };
    for (Frame* section = table->firstChild(); section;
         section = section->next()) {
        if (!section->isFrameTableSectionBox()) {
            continue;
        }
        invalidate(section);
        for (Frame* row = section->firstChild(); row; row = row->next()) {
            if (!row->isFrameTableRowBox()) {
                continue;
            }
            invalidate(row);
            for (Frame* cell = row->firstChild(); cell; cell = cell->next()) {
                if (cell->isFrameTableCellBox()) {
                    invalidate(cell);
                }
            }
        }
    }
}

LayoutRect CollapsedBorders::inkRect()
{
    LayoutRect ink;
    for (const CollapsedBorderSegment& s : segments(NullOption)) {
        ink.unite(s.band);
    }
    return ink;
}

void CollapsedBorders::computeGeometry()
{
    if (!m_columnLine.empty()) {
        return;
    }
    m_rowLine.resize(m_rows + 1);
    m_columnLine.resize(m_columns + 1);
    m_columnLine[0] = 0;
    std::vector<bool> known(m_columns + 1, false);
    for (size_t r = 0; r < m_rows; r++) {
        auto* row = m_grid[r]->tableRow();
        auto* section = row->sectionBox();
        m_rowLine[r] = section->y() + row->y();
        m_rowLine[r + 1] = m_rowLine[r] + row->height();
        for (auto* entry : m_grid[r]->cells()) {
            auto* cell = entry->cell();
            size_t first = cell->absoluteColumnIndex();
            size_t last = first + cell->updatedColspan();
            LayoutUnit x = section->x() + row->x() + cell->x();
            if (!known[first]) {
                m_columnLine[first] = x;
                known[first] = true;
            }
            if (!known[last]) {
                m_columnLine[last] = x + cell->width();
                known[last] = true;
            }
        }
    }
    for (size_t c = 1; c <= m_columns; c++) {
        if (!known[c]) {
            m_columnLine[c] = m_columnLine[c - 1];
        }
    }
}

GCVector<CollapsedBorderSegment> CollapsedBorders::segments(
    Optional<FrameTableCellBox*> onlyCell)
{
    GCVector<CollapsedBorderSegment> segments;
    if (!hasVisibleEdges()) {
        return segments;
    }
    if (!onlyCell) {
        segments.reserve(m_horizontal.edges.size() + m_vertical.edges.size());
    }
    computeGeometry();
    const auto& rowLine = m_rowLine;
    const auto& columnLine = m_columnLine;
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

    // A separately painted cell needs only its perimeter. Reuse the grid
    // lines measured for this layout, including spans across multiple rows.
    LayoutUnit originX, originY;
    auto addHorizontal = [&](size_t r, size_t c,
                             const CollapsedBorderEdge& edge) {
        if (!edge.isVisible()) {
            return;
        }
        LayoutUnit x1 = columnLine[c] - before(verticalAt(r, c));
        LayoutUnit x2 = columnLine[c + 1] + after(verticalAt(r, c + 1));
        LayoutUnit y = rowLine[r] - edge.halfBefore();
        segments.push_back(
            { LayoutRect(x1 - originX, y - originY, x2 - x1, edge.width),
              FrameBox::TopSide, &edge, r, c });
    };
    auto addVertical = [&](size_t r, size_t c,
                           const CollapsedBorderEdge& edge) {
        if (!edge.isVisible()) {
            return;
        }
        LayoutUnit y1 = rowLine[r] - before(horizontalAt(r, c));
        LayoutUnit y2 = rowLine[r + 1] + after(horizontalAt(r + 1, c));
        LayoutUnit x = columnLine[c] - edge.halfBefore();
        segments.push_back(
            { LayoutRect(x - originX, y1 - originY, edge.width, y2 - y1),
              FrameBox::LeftSide, &edge, r, c });
    };
    if (onlyCell) {
        auto* cell = onlyCell.value();
        auto row = m_rowIndices.find(cell->rowBox());
        if (row == m_rowIndices.end()) {
            return segments;
        }
        size_t first = cell->absoluteColumnIndex();
        size_t last = first + cell->updatedColspan();
        size_t top = row->second;
        size_t bottom = endRow(top, cell);
        segments.reserve(2 * (last - first + bottom - top));
        originX = columnLine[first];
        originY = rowLine[top];
        for (size_t c = first; c < last; c++) {
            addHorizontal(top, c, horizontal(top, c));
            addHorizontal(bottom, c, horizontal(bottom, c));
        }
        for (size_t r = top; r < bottom; r++) {
            addVertical(r, first, vertical(r, first));
            addVertical(r, last, vertical(r, last));
        }
    } else {
        for (size_t r = 0; r <= m_rows; r++) {
            for (size_t i = m_horizontal.offsets[r];
                 i < m_horizontal.offsets[r + 1]; i++) {
                const auto& edge = m_horizontal.edges[i];
                addHorizontal(r, edge.column, edge);
            }
            if (r < m_rows) {
                for (size_t i = m_vertical.offsets[r];
                     i < m_vertical.offsets[r + 1]; i++) {
                    const auto& edge = m_vertical.edges[i];
                    addVertical(r, edge.column, edge);
                }
            }
        }
    }
    return segments;
}

void CollapsedBorders::paintEdges(Canvas* canvas,
                                  Optional<FrameTableCellBox*> onlyCell)
{
    GCVector<CollapsedBorderSegment> segments = this->segments(onlyCell);
    // Paint stronger borders last. Equal borders favor the top and the
    // inline-start side, as in edge conflict resolution.
    std::sort(segments.begin(), segments.end(),
              [this](const CollapsedBorderSegment& a,
                     const CollapsedBorderSegment& b) {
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
                      return m_rtl ? a.column < b.column : a.column > b.column;
                  }
                  return a.side == FrameBox::TopSide &&
                         b.side == FrameBox::LeftSide;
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
