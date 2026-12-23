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
#include <algorithm>

#include "core/style/Style.h"
#include "core/style/ComputedStyle.h"
#include "core/dom/Node.h"
#include "core/dom/Element.h"
#include "core/layout/FrameGridBox.h"
#include "core/layout/FrameDocument.h"
#include "core/style/CSSStyleDeclaration.h"
#include "core/style/CSSParser.h"
#include "core/layout/FrameFlexibleBox.h"

namespace Starfish {

struct GridLayoutScope {
    GridLayoutScope(FrameBox* box)
        : m_box(box)
    {
        ComputedStyle* style = box->style();
        m_width = style->width();
        m_height = style->height();
        m_minWidth = style->minWidth();
        m_maxWidth = style->maxWidth();
        m_minHeight = style->minHeight();
        m_maxHeight = style->maxHeight();

        m_margin = style->margin();
        m_border = style->border();
        m_padding = style->padding();
    }

    ~GridLayoutScope()
    {
        ComputedStyle* style = m_box->style();
        style->setWidth(m_width);
        style->setHeight(m_height);
        style->setMinWidth(m_minWidth);
        style->setMaxWidth(m_maxWidth);
        style->setMinHeight(m_minHeight);
        style->setMaxHeight(m_maxHeight);

        *style->rareComputedStyleData()->ensureMargin() = m_margin;
        *style->rareComputedStyleData()->ensureBorder() = m_border;
        *style->rareComputedStyleData()->ensurePadding() = m_padding;
    }

    FrameBox* m_box;
    Length m_width;
    Length m_height;
    Length m_minWidth;
    Length m_maxWidth;
    Length m_minHeight;
    Length m_maxHeight;

    LengthData m_margin;
    BorderData m_border;
    LengthData m_padding;
};

GridFormattingContext::GridFormattingContext(LayoutContext& ctx,
                                             FrameGridBox* container,
                                             LayoutUnit availableWidth)
    : m_layoutContext(ctx)
    , m_container(container)
    , m_availableWidth(availableWidth)
    , m_rowGap(0)
    , m_columnGap(0)
{
    if (m_container->style()->rowGap().isFixed()) {
        m_rowGap = m_container->style()->rowGap().fixed();
    }

    if (m_container->style()->columnGap().isFixed()) {
        m_columnGap = m_container->style()->columnGap().fixed();
    }
}

// Gutters only sit between tracks, so a grid with no tracks in an axis has
// none (tracks[0] is a placeholder).
static size_t gutterCount(const GCVector<GridTrack>& tracks)
{
    return tracks.size() > 2 ? tracks.size() - 2 : 0;
}

LayoutUnit GridFormattingContext::preferredWidth()
{
    LayoutUnit sumOfWidths = 0;
    for (size_t col = 1; col < m_gridTemplateColumns.size(); col++) {
        sumOfWidths += m_gridTemplateColumns[col].size();
    }

    sumOfWidths += m_columnGap * gutterCount(m_gridTemplateColumns);

    return sumOfWidths;
}

void GridFormattingContext::computeColumnsAndRows(bool measuringPreferredWidth)
{
    buildGridTrackTemplate(measuringPreferredWidth);
    layoutGridItems();
    applyJustifyContent();
    applyJustifyItems();
    applyAlignItems();
    layoutNonGridItems();
}

void GridFormattingContext::layoutGridItems()
{
    for (auto& area : m_orderedGridArea) {
        FrameBox* gridItem = area.box();

        LayoutUnit xPosSoFar =
            m_container->borderLeft() + m_container->paddingLeft();

        for (size_t i = 1; i < area.columnStart(); i++) {
            xPosSoFar += m_gridTemplateColumns[i].size();
        }

        xPosSoFar += m_columnGap * (area.columnStart() - 1);

        if (area.isMarginLeftAuto()) {
            LayoutUnit margin = 0;
            for (size_t i = area.columnStart(); i < area.columnEnd(); i++) {
                margin += m_gridTemplateColumns[i].size();
            }
            if (area.isMarginRightAuto()) {
                margin = (margin - gridItem->width()) / 2;
            } else {
                margin -= gridItem->width() + gridItem->marginRight();
            }
            // Auto margins only absorb positive free space: an item wider
            // than its area ignores them and overflows in the end direction.
            // https://drafts.csswg.org/css-grid/#auto-margins
            xPosSoFar += std::max(margin, LayoutUnit(0));
        } else if (gridItem->marginLeft()) {
            xPosSoFar += gridItem->marginLeft();
        }

        LayoutUnit yPosSoFar =
            m_container->borderTop() + m_container->paddingTop();

        for (size_t i = 1; i < area.rowStart(); i++) {
            yPosSoFar += m_gridTemplateRows[i].size();
        }

        yPosSoFar += m_rowGap * (area.rowStart() - 1);
        yPosSoFar += gridItem->marginTop();

        gridItem->setX(xPosSoFar);
        gridItem->setY(yPosSoFar);
    }

    // Without its items a grid keeps the rows of a fixed size.
    bool fixedRowsOnly = m_container->hasSizeContainment();
    LayoutUnit sumOfHeights = 0;
    for (size_t i = 1; i < m_gridTemplateRows.size(); i++) {
        if (!fixedRowsOnly || m_gridTemplateRows[i].isLength()) {
            sumOfHeights += m_gridTemplateRows[i].size();
        }
    }

    sumOfHeights += m_rowGap * gutterCount(m_gridTemplateRows);

    m_container->computeContentHeight(m_layoutContext, sumOfHeights);
}

void GridFormattingContext::insertNamedGridArea(
    const std::pair<String*, GridArea>& pair)
{
    auto iter = m_namedAreaMap.find(pair.first);
    if (iter != m_namedAreaMap.end()) {
        iter.value().push_back(pair.second);
    } else {
        GCVector<GridArea> v;
        v.push_back(pair.second);
        m_namedAreaMap.insert(std::make_pair(pair.first, std::move(v)));
    }
}

GridArea* GridFormattingContext::getNamedGridArea(String* name)
{
    auto it = m_namedAreaMap.find(name);
    if (it != m_namedAreaMap.end()) {
        return it.value().data();
    }

    return nullptr;
}

// The nth line named |name| for a start or end edge.
// https://drafts.csswg.org/css-grid/#line-placement
size_t GridFormattingContext::resolveNamedGridLine(String* name, bool isColumn,
                                                   bool isStart, size_t nth)
{
    const auto& explicitNames = isColumn ? m_columnLineNames : m_rowLineNames;
    std::vector<size_t> lines;
    auto collect = [&](String* lineName) {
        for (const auto& pair : explicitNames) {
            if (pair.first->equals(lineName)) {
                lines.push_back(pair.second);
            }
        }
        // A grid area names the lines at its edges <area>-start and
        // <area>-end.
        for (bool start : { true, false }) {
            const char* suffix = start ? "-start" : "-end";
            size_t suffixLength = strlen(suffix);
            if (lineName->length() <= suffixLength ||
                !lineName->endsWith(suffix, suffixLength)) {
                continue;
            }
            GridArea* area = getNamedGridArea(
                lineName->substring(0, lineName->length() - suffixLength));
            if (area) {
                lines.push_back(
                    isColumn ? (start ? area->columnStart() : area->columnEnd())
                             : (start ? area->rowStart() : area->rowEnd()));
            }
        }
    };
    // A start edge looks for <name>-start before <name>, an end edge for
    // <name>-end.
    collect(name->concat(isStart ? String::fromUTF8("-start")
                                 : String::fromUTF8("-end")));
    if (lines.empty()) {
        collect(name);
    }
    std::sort(lines.begin(), lines.end());
    lines.erase(std::unique(lines.begin(), lines.end()), lines.end());

    nth = std::max<size_t>(nth, 1);
    if (nth <= lines.size()) {
        return lines[nth - 1];
    }
    // Every implicit line after the explicit grid counts as having the name.
    size_t lastExplicitLine =
        (isColumn ? m_explicitColumnCount : m_explicitRowCount) + 1;
    return lastExplicitLine + nth - lines.size();
}

const GCVector<GridTrack>& GridFormattingContext::gridTemplateColumns() const
{
    return m_gridTemplateColumns;
}

FrameBox* GridFormattingContext::firstItem() const
{
    const GridArea* first = nullptr;
    for (const GridArea& area : m_orderedGridArea) {
        // The areas are sorted by row only.
        if (!first || (area.rowStart() == first->rowStart() &&
                       area.columnStart() < first->columnStart())) {
            first = &area;
        }
    }
    return first ? first->box() : nullptr;
}

// https://drafts.csswg.org/css-grid/#grid-item-placement-algorithm
void GridFormattingContext::placeGridItemsIntoCells(
    bool measuringPreferredWidth)
{
    // Create areas from grid items.
    GCVector<GridArea*> areas;
    if (!measuringPreferredWidth || !m_container->hasInlineSizeContainment()) {
        areas = createGridAreas();
    }

    // Initialize grid track from grid-template-columns and rows.
    initializeGridTracksFromGridTemplateColumnsAndRows(areas);

    // Line names resolve against the explicit grid.
    for (auto gridArea : areas) {
        gridArea->parseGridRowAndColumnValues(*this);
        gridArea->resolveDefinitePositionValues();
    }

    GCVector<GridArea*> definiteAreas, autoAreas;
    // Classify grid areas into definite areas and auto areas.
    classifyGridAreas(areas, definiteAreas, autoAreas);

    // 1. Position anything that’s not auto-positioned.
    placeGridAreasWithDefinitePositions(definiteAreas);

    // 2-4. Auto-place the rest.
    autoPlaceGridAreas(autoAreas);

    for (auto gridArea : definiteAreas) {
        m_orderedGridArea.push_back(*gridArea);
    }

    for (auto gridArea : autoAreas) {
        m_orderedGridArea.push_back(*gridArea);
    }

    std::stable_sort(m_orderedGridArea.begin(), m_orderedGridArea.end(),
                     [](const GridArea& a, const GridArea& b) {
                         return a.rowStart() < b.rowStart();
                     });
}

GCVector<GridArea*> GridFormattingContext::createGridAreas()
{
    GCVector<FrameBox*> orderedGridItems;
    for (Frame* c = m_container->firstChild(); c; c = c->next()) {
        if (c->isGridItem()) {
            orderedGridItems.push_back(c->asFrameBox());
        }
    }

    std::stable_sort(orderedGridItems.begin(), orderedGridItems.end(),
                     [](FrameBox* a, FrameBox* b) {
                         STARFISH_ASSERT(a != nullptr);
                         STARFISH_ASSERT(b != nullptr);
                         return a->style()->order() < b->style()->order();
                     });

    size_t documentOrder = 0;
    GCVector<GridArea*> gridAreas;
    for (auto gridItem : orderedGridItems) {
        if (gridItem->style()->position() == AbsolutePositionValue ||
            gridItem->style()->position() == FixedPositionValue) {
            m_nonGridItems.push_back(gridItem);
            continue;
        }

        gridAreas.push_back(new GridArea(gridItem, documentOrder));
        documentOrder++;
    }
    return gridAreas;
}

void GridFormattingContext::classifyGridAreas(
    const GCVector<GridArea*>& areas, GCVector<GridArea*>& definiteAreas,
    GCVector<GridArea*>& autoAreas)
{
    for (auto gridArea : areas) {
        bool rowOk = addImplicitGridLineRows(gridArea);
        bool colOk = addImplicitGridLineColumns(gridArea);

        if (rowOk && colOk) {
            if (gridArea->isDefinite()) {
                definiteAreas.push_back(gridArea);
            } else {
                autoAreas.push_back(gridArea);
            }
        }
    }
}

void GridArea::parseGridRowAndColumnValues(GridFormattingContext& ctx)
{
    // NOTE: When `grid-row: n` is given, both gridRowStart() and gridRowEnd()
    // returns n. The value for `grid-row-end` will be correctly adjusted in the
    // later step. The same applies to `grid-column: n`.
    auto parseLines = [&](GridLine*& startLine, GridLine*& endLine,
                          String* start, String* end, bool isColumn) {
        startLine = parseGridLine(start);
        endLine = parseGridLine(end);
        for (bool isStart : { true, false }) {
            GridLine* line = isStart ? startLine : endLine;
            if (!line->hasSpan() && line->hasCustomIdent()) {
                // An integer next to the name picks the nth such line.
                line->setValue(ctx.resolveNamedGridLine(
                    line->customIdent(), isColumn, isStart, line->value()));
            }
        }

        if (startLine->value() > 0 && endLine->isAuto()) {
            endLine->setValue(startLine->value() + startLine->spanValue());
        } else if (startLine->isAuto() && endLine->value() > 0) {
            startLine->setValue(endLine->value() - endLine->spanValue());
        }
    };
    ComputedStyle* style = box()->style();
    parseLines(m_rowStartLine, m_rowEndLine, style->gridRowStart(),
               style->gridRowEnd(), false);
    parseLines(m_columnStartLine, m_columnEndLine, style->gridColumnStart(),
               style->gridColumnEnd(), true);
}

void GridArea::resolveDefinitePositionValues()
{
    {
        if (m_rowStartLine->isDefinite() && m_rowEndLine->isDefinite()) {
            if (rowStart() >= rowEnd()) {
                setRowEnd(rowStart() + 1);
            }
        } else if (m_rowStartLine->isDefinite()) {
            if (m_rowEndLine->isAuto()) {
                setRowEnd(rowStart() + 1);
            } else if (m_rowEndLine->hasSpan()) {
                setRowEnd(rowStart() + m_rowEndLine->spanValue());
            } else {
                STARFISH_LOG_WARN("missing values");
            }
        } else if (m_rowEndLine->isDefinite()) {
            if (m_rowStartLine->isAuto()) {
                setRowStart(rowEnd() - 1);
            } else if (m_rowStartLine->hasSpan()) {
                setRowStart(rowEnd() - m_rowStartLine->spanValue());
            } else {
                STARFISH_LOG_WARN("missing values");
            }
        }
    }

    {
        if (m_columnStartLine->isDefinite() && m_columnEndLine->isDefinite()) {
            if (columnStart() >= columnEnd()) {
                setColumnEnd(columnStart() + 1);
            }
        } else if (m_columnStartLine->isDefinite()) {
            if (m_columnEndLine->isAuto()) {
                setColumnEnd(columnStart() + 1);
            } else if (m_columnEndLine->hasSpan()) {
                setColumnEnd(columnStart() + m_columnEndLine->spanValue());
            } else {
                STARFISH_LOG_WARN("missing values");
            }
        } else if (m_columnEndLine->isDefinite()) {
            if (m_columnStartLine->isAuto()) {
                setColumnStart(columnEnd() - 1);
            } else if (m_columnStartLine->hasSpan()) {
                setColumnStart(columnEnd() - m_columnStartLine->spanValue());
            } else {
                STARFISH_LOG_WARN("missing values");
            }
        }
    }
}

GridLine* GridArea::parseGridLine(String* gridLineValue)
{
    auto val = gridLineValue->toUTF8NonGCString();
    CSSTokenVector tokens;
    CSSStyleDeclaration::tokenizeCSSValue(tokens, val.data(), val.length());

    GridLine* gridLine = new GridLine();
    bool foundSpan = false;
    for (size_t i = 0; i < tokens.size(); i++) {
        CSSTokenValue token = tokens[i];
        if (token.equals("auto")) {
        } else if (token.equals("span")) {
            foundSpan = true;
            if (i + 1 < tokens.size()) {
                CSSTokenValue nextToken = tokens[i + 1];
                String* nextTokenStr =
                    String::fromUTF8(nextToken.data(), nextToken.length());
                if (String::validDouble(nextTokenStr)) {
                    // Clamped so that a huge span cannot allocate as many
                    // implicit tracks.
                    double span = String::parseDouble(nextTokenStr);
                    gridLine->setSpanValue(
                        span < 1
                            ? 1
                            : std::min<double>(span, GridCellTable::kMaxTrack));
                }
                // shortcut: span <custom-ident> spans one track instead of
                // up to the named line; resolve it once spans by name land.
                i++;
            } else {
                STARFISH_LOG_WARN("missing a value after span");
            }
        } else {
            String* tokenStr = String::fromUTF8(token.data(), token.length());
            if (String::validDouble(tokenStr)) {
                gridLine->setValue(String::parseDouble(tokenStr));
                if (i + 1 < tokens.size()) {
                    CSSTokenValue nextToken = tokens[i + 1];
                    String* nextTokenStr =
                        String::fromUTF8(nextToken.data(), nextToken.length());
                    if (!String::validDouble(nextTokenStr)) {
                        gridLine->setCustomIdent(nextTokenStr);
                        i++;
                    }
                }
            } else {
                gridLine->setCustomIdent(tokenStr);
            }
        }
    }

    return gridLine;
}

size_t GridArea::rowSpanValue()
{
    if (rowStart() > 0 && rowEnd() > 0) {
        return rowEnd() - rowStart();
    } else if (m_rowStartLine->hasSpan() && !m_rowEndLine->hasSpan()) {
        return m_rowStartLine->spanValue();
    } else if (!m_rowStartLine->hasSpan() && m_rowEndLine->hasSpan()) {
        return m_rowEndLine->spanValue();
    } else {
        return m_rowStartLine->spanValue();
    }
}

size_t GridArea::columnSpanValue()
{
    if (columnStart() > 0 && columnEnd() > 0) {
        return columnEnd() - columnStart();
    } else if (m_columnStartLine->hasSpan() && !m_columnEndLine->hasSpan()) {
        return m_columnStartLine->spanValue();
    } else if (!m_columnStartLine->hasSpan() && m_columnEndLine->hasSpan()) {
        return m_columnEndLine->spanValue();
    } else {
        return m_columnStartLine->spanValue();
    }
}

void GridFormattingContext::placeGridAreasWithDefinitePositions(
    GCVector<GridArea*>& gridAreaDefinite)
{
    for (auto gridArea : gridAreaDefinite) {
        placeGridArea(gridArea);
    }
}

// Implicit tracks take their sizes from grid-auto-columns/grid-auto-rows,
// repeating the list from the first track after the explicit grid.
void GridFormattingContext::ensureGridLines(bool isColumn, size_t endLine)
{
    GCVector<GridTrack>& tracks =
        isColumn ? m_gridTemplateColumns : m_gridTemplateRows;
    GCVector<GridTrackSize*>* autoSizes =
        isColumn ? m_container->style()->gridAutoColumns()
                 : m_container->style()->gridAutoRows();
    size_t explicitCount =
        isColumn ? m_explicitColumnCount : m_explicitRowCount;
    // tracks[0] is a placeholder, so track n ends at line n + 1.
    while (tracks.size() < endLine) {
        if (!autoSizes) {
            tracks.push_back(GridTrack());
            continue;
        }
        size_t implicitIndex = tracks.size() - 1 - explicitCount;
        tracks.push_back(gridTrackSizeToGridTrack(
            (*autoSizes)[implicitIndex % autoSizes->size()], isColumn));
    }
}

bool GridFormattingContext::addImplicitGridLineRows(GridArea* gridArea)
{
    if (GridCellTable::kMaxTrack < gridArea->rowStart() ||
        GridCellTable::kMaxTrack < gridArea->rowEnd()) {
        STARFISH_LOG_WARN("exceeds the max number of rows");
        return false;
    }

    ensureGridLines(false, gridArea->rowEnd());
    return true;
}

bool GridFormattingContext::addImplicitGridLineColumns(GridArea* gridArea)
{
    if (GridCellTable::kMaxTrack < gridArea->columnStart() ||
        GridCellTable::kMaxTrack < gridArea->columnEnd()) {
        STARFISH_LOG_WARN("exceeds the max number of columns");
        return false;
    }

    ensureGridLines(true, gridArea->columnEnd());
    return true;
}

// Steps 2-4 of the placement algorithm. In terms of row flow: items locked
// to a row are placed first, the implicit grid gets its columns, and then
// the auto-placement cursor walks the rest across the columns and down the
// rows. Column flow swaps the axes.
// https://drafts.csswg.org/css-grid/#auto-placement-algo
void GridFormattingContext::autoPlaceGridAreas(
    const GCVector<GridArea*>& autoAreas)
{
    Optional<String*> flow = m_container->style()->gridAutoFlow();
    bool columnFlow = flow && flow->startsWith("column");
    bool dense = flow && flow->endsWith("dense");

    // "major" is the axis the cursor advances to find room (rows in row
    // flow), "minor" the axis it walks along (columns in row flow).
    auto majorStart = [&](GridArea* a) {
        return columnFlow ? a->columnStart() : a->rowStart();
    };
    auto minorStart = [&](GridArea* a) {
        return columnFlow ? a->rowStart() : a->columnStart();
    };
    auto majorSpan = [&](GridArea* a) {
        return columnFlow ? a->columnSpanValue() : a->rowSpanValue();
    };
    auto minorSpan = [&](GridArea* a) {
        return columnFlow ? a->rowSpanValue() : a->columnSpanValue();
    };
    auto fits = [&](size_t major, size_t mSpan, size_t minor, size_t sSpan) {
        return columnFlow ? hasAvailableGridCells(minor, major, sSpan, mSpan)
                          : hasAvailableGridCells(major, minor, mSpan, sSpan);
    };
    auto place = [&](GridArea* a, size_t major, size_t mSpan, size_t minor,
                     size_t sSpan) {
        size_t row = columnFlow ? minor : major;
        size_t rowSpan = columnFlow ? sSpan : mSpan;
        size_t column = columnFlow ? major : minor;
        size_t columnSpan = columnFlow ? mSpan : sSpan;
        a->setRowStart(row);
        a->setRowEnd(row + rowSpan);
        a->setColumnStart(column);
        a->setColumnEnd(column + columnSpan);
        ensureGridLines(false, row + rowSpan);
        ensureGridLines(true, column + columnSpan);
        placeGridArea(a);
    };

    // Items locked to a row are placed before the others, which keep their
    // order-modified document order.
    GCVector<GridArea*> lockedAreas, remainingAreas;
    for (auto gridArea : autoAreas) {
        (majorStart(gridArea) ? lockedAreas : remainingAreas)
            .push_back(gridArea);
    }

    // 2. Process the items locked to a given row. In sparse packing each
    // goes past the items this step already put in its row.
    std::vector<size_t> rowCursors;
    for (auto gridArea : lockedAreas) {
        size_t major = majorStart(gridArea);
        size_t mSpan = majorSpan(gridArea);
        size_t sSpan = minorSpan(gridArea);
        if (rowCursors.size() <= major) {
            rowCursors.resize(major + 1, 1);
        }
        size_t minor = dense ? 1 : rowCursors[major];
        while (!fits(major, mSpan, minor, sSpan)) {
            minor++;
        }
        place(gridArea, major, mSpan, minor, sSpan);
        rowCursors[major] = minor + sSpan;
    }

    // 3. Determine the columns in the implicit grid: enough for the widest
    // auto-positioned span. With no explicit columns and no such item the
    // grid has none, so an empty grid stays 0 wide.
    GCVector<GridTrack>& minorTracks =
        columnFlow ? m_gridTemplateRows : m_gridTemplateColumns;
    size_t minorLines = minorTracks.size();
    for (auto gridArea : remainingAreas) {
        if (!minorStart(gridArea)) {
            minorLines = std::max(minorLines, minorSpan(gridArea) + 1);
        }
    }
    ensureGridLines(!columnFlow, minorLines);

    // 4. Position the remaining grid items.
    size_t cursorMajor = 1, cursorMinor = 1;
    for (auto gridArea : remainingAreas) {
        size_t mSpan = majorSpan(gridArea);
        size_t sSpan = minorSpan(gridArea);
        if (size_t minor = minorStart(gridArea)) {
            // A definite column position: only the row is searched.
            if (dense) {
                cursorMajor = 1;
            } else if (minor < cursorMinor) {
                cursorMajor++;
            }
            cursorMinor = minor;
            while (!fits(cursorMajor, mSpan, cursorMinor, sSpan)) {
                cursorMajor++;
            }
        } else {
            if (dense) {
                cursorMajor = cursorMinor = 1;
            }
            while (true) {
                while (cursorMinor + sSpan <= minorLines &&
                       !fits(cursorMajor, mSpan, cursorMinor, sSpan)) {
                    cursorMinor++;
                }
                if (cursorMinor + sSpan <= minorLines) {
                    break;
                }
                cursorMajor++;
                cursorMinor = 1;
            }
        }
        place(gridArea, cursorMajor, mSpan, cursorMinor, sSpan);
    }
}

bool GridFormattingContext::hasAvailableGridCells(size_t row, size_t col,
                                                  size_t rowSpan,
                                                  size_t columnSpan)
{
    for (size_t r = row; r < row + rowSpan; r++) {
        for (size_t c = col; c < col + columnSpan; c++) {
            if (!m_gridCellTable.hasFreeSlot(r, c)) {
                return false;
            }
        }
    }
    return true;
}

void GridFormattingContext::placeGridArea(GridArea* gridArea)
{
    for (size_t r = gridArea->rowStart(); r < gridArea->rowEnd(); r++) {
        for (size_t c = gridArea->columnStart(); c < gridArea->columnEnd();
             c++) {
            m_gridCellTable.setOccupied(r, c);
        }
    }
}

bool GridCellTable::hasFreeSlot(size_t row, size_t col)
{
    return row >= m_rows.size() || col >= m_rows[row].size() ||
           !m_rows[row][col];
}

void GridCellTable::setOccupied(size_t row, size_t col)
{
    if (m_rows.size() <= row) {
        m_rows.resize(row + 1);
    }
    if (m_rows[row].size() <= col) {
        m_rows[row].resize(col + 1);
    }
    m_rows[row][col] = true;
}

void GridFormattingContext::initializeGridTemplateAreas()
{
    NamedGridAreaDataMap* gridTemplateArea =
        m_container->style()->gridTemplateAreas();
    if (gridTemplateArea) {
        for (auto& pair : gridTemplateArea->map()) {
            for (auto& value : pair.second) {
                GridArea gridArea(nullptr, -1, value.rowStart, value.rowEnd,
                                  value.columnStart, value.columnEnd);
                insertNamedGridArea(std::make_pair(pair.first, gridArea));
            }
        }
    }
}

GridTrack GridFormattingContext::gridTrackSizeToGridTrack(
    GridTrackSize* gridTrackSize, bool isColumnDirection)
{
    switch (gridTrackSize->type()) {
    case GridTrackSizeType::kLength: {
        GridTrackSizeLength* gridTrackSizeLength =
            gridTrackSize->as<GridTrackSizeLength>();
        GridLength gridLength = gridTrackSizeLength->gridLegnth();
        if (gridLength.isFlexibleLength()) {
            return GridTrack(gridLength.flexibleLength(), false);
        }

        STARFISH_ASSERT(gridLength.isLength());
        if (isColumnDirection) {
            LayoutUnit baseSize = intMaxForLayoutUnit;
            // TODO: Apply other length types.
            Length length = gridLength.length();
            if (length.isDefinite(m_availableWidth != intMaxForLayoutUnit)) {
                baseSize = length.specifiedValue(m_availableWidth, m_container);
                if (m_availableWidth == 0 && length.isPercent()) {
                    return GridTrack(GridTrackType::kAuto);
                } else {
                    return GridTrack(baseSize);
                }
            } else if (length.isAuto()) {
                return GridTrack(GridTrackType::kAuto);
            }

        } else {
            Length length = gridLength.length();
            auto height = definiteContainerHeight();
            if (length.isDefinite(height.hasValue())) {
                return GridTrack(length.specifiedValue(
                    height ? height.value() : LayoutUnit(), m_container));
            }
            // An unresolved percentage acts as auto for intrinsic sizing
            // but does not have an auto maximum for track stretching.
            return GridTrack(length.isAuto()
                                 ? GridTrackType::kAuto
                                 : GridTrackType::kUnresolvedLength);
        }
    } break;
    case GridTrackSizeType::kMinMax: {
        // TODO: support values other than fixed
        GridTrackSizeMinMax* gridTrackSizeMinMax =
            gridTrackSize->as<GridTrackSizeMinMax>();
        return GridTrack(gridTrackSizeMinMax->min(),
                         gridTrackSizeMinMax->max());
    } break;
    case GridTrackSizeType::kMinContent:
        return GridTrack(GridTrackType::kMinContent);
    case GridTrackSizeType::kMaxContent:
        return GridTrack(GridTrackType::kMaxContent);
    case GridTrackSizeType::kFitContent: {
        GridTrack track(GridTrackType::kFitContent);
        track.setMinMax(
            GridLength(),
            GridLength(gridTrackSize->as<GridTrackSizeFitContent>()->limit()));
        return track;
    }
    case GridTrackSizeType::kFixedRepeat:
        STARFISH_ASSERT_NOT_REACHED();
        break;
    default:
        STARFISH_LOG_WARN("Unknown GridTrackSizeType.");
        return GridTrack();
    }
    return GridTrack();
}

void GridFormattingContext::initializeGridTracksFromGridTemplateColumnsAndRows(
    const GCVector<GridArea*>& areas)
{
    GridTrack dummyPlaceholder = GridTrack(0);
    m_gridTemplateColumns.push_back(dummyPlaceholder);
    const GCVector<GridTrackSize*>* columns =
        m_container->style()->gridTemplateColumns();
    if (columns) {
        initializeGridTracks(m_gridTemplateColumns, columns, true, areas);
    }
    m_explicitColumnCount = m_gridTemplateColumns.size() - 1;

    m_gridTemplateRows.push_back(dummyPlaceholder);
    const GCVector<GridTrackSize*>* rows =
        m_container->style()->gridTemplateRows();
    if (rows) {
        initializeGridTracks(m_gridTemplateRows, rows, false, areas);
    }
    m_explicitRowCount = m_gridTemplateRows.size() - 1;
}

void GridFormattingContext::initializeGridTracks(
    GCVector<GridTrack>& gridTracks,
    const GCVector<GridTrackSize*>* gridTrackSizes, bool isColumnDirection,
    const GCVector<GridArea*>& areas)
{
    for (auto* gridTrackSize : *gridTrackSizes) {
        GridTrackSizeType type = gridTrackSize->type();
        if (type == GridTrackSizeType::kFixedRepeat) {
            GridTrackSizeFixedRepeat* fixedRepeat =
                gridTrackSize->as<GridTrackSizeFixedRepeat>();
            initializeGridTracksWithFixedRepeat(gridTracks, fixedRepeat,
                                                isColumnDirection);
        } else if (type == GridTrackSizeType::kAutoRepeat) {
            GridTrackSizeAutoRepeat* autoRepeat =
                gridTrackSize->as<GridTrackSizeAutoRepeat>();
            initializeGridTracksWithAutoRepeat(gridTracks, autoRepeat,
                                               isColumnDirection, areas);
        } else {
            appendGridTrack(gridTracks, gridTrackSize, isColumnDirection);
        }
    }
}

void GridFormattingContext::appendGridTrack(GCVector<GridTrack>& gridTracks,
                                            GridTrackSize* gridTrackSize,
                                            bool isColumnDirection)
{
    if (gridTrackSize->type() == GridTrackSizeType::kLineNames) {
        // The names go to the line after the tracks so far.
        auto& lineNames =
            isColumnDirection ? m_columnLineNames : m_rowLineNames;
        for (String* name :
             gridTrackSize->as<GridTrackSizeLineNames>()->names()) {
            lineNames.push_back(std::make_pair(name, gridTracks.size()));
        }
        return;
    }
    gridTracks.push_back(
        gridTrackSizeToGridTrack(gridTrackSize, isColumnDirection));
}

void GridFormattingContext::initializeGridTracksWithFixedRepeat(
    GCVector<GridTrack>& gridTracks, GridTrackSizeFixedRepeat* fixedRepeat,
    bool isColumnDirection)
{
    for (size_t i = 0; i < fixedRepeat->repeatCount() &&
                       gridTracks.size() < kGridMaxRepeatTracks;
         i++) {
        for (auto* repeatGridTrackSize : fixedRepeat->gridTrackSizes()) {
            appendGridTrack(gridTracks, repeatGridTrackSize, isColumnDirection);
        }
    }
}

void GridFormattingContext::initializeGridTracksWithAutoRepeat(
    GCVector<GridTrack>& gridTracks, GridTrackSizeAutoRepeat* autoRepeat,
    bool isColumnDirection, const GCVector<GridArea*>& areas)
{
    if (!isColumnDirection) {
        // FIXME: This implementation supports only current grid template
        // columns. and please remove this block when adding support for
        // grid-template-rows.
        return;
    }

    auto insertTemplateTracks = [](GCVector<GridTrack>& gridTracks,
                                   LayoutUnit& remainingSpace,
                                   const GCVector<GridTrack>& templateTracks,
                                   const LayoutUnit& templateTracksSize,
                                   const LayoutUnit& columnGap) -> bool {
        LayoutUnit neededSize = templateTracksSize;
        if (gridTracks.size() > 1) {
            neededSize += columnGap;
        }
        if (remainingSpace >= neededSize) {
            remainingSpace -= neededSize;
            gridTracks.insert(gridTracks.end(), templateTracks.begin(),
                              templateTracks.end());
            return true;
        }
        return false;
    };

    if (autoRepeat->gridTrackSizes().size() == 1 &&
        autoRepeat->gridTrackSizes()[0]->type() == GridTrackSizeType::kMinMax) {
        GridTrack track = gridTrackSizeToGridTrack(
            autoRepeat->gridTrackSizes()[0], isColumnDirection);
        STARFISH_ASSERT(track.isMinMax());
        GridLength trackMin = track.min();
        GridLength trackMax = track.max();

        float min =
            trackMin.length().specifiedValue(m_availableWidth, m_container);
        float max = 0;
        if (trackMax.isLength()) {
            max =
                trackMax.length().specifiedValue(m_availableWidth, m_container);
        }

        // If max is smaller than min, then max is ignored
        LayoutUnit templateTracksSize = std::max(min, max);
        GCVector<GridTrack> templateTracks;
        templateTracks.push_back(track);
        LayoutUnit remainingSpace = m_availableWidth;

        // Repeat adding track as much as the available width allows.
        while (remainingSpace > 0 && gridTracks.size() - 1 < areas.size() &&
               gridTracks.size() < kGridMaxRepeatTracks) {
            if (!insertTemplateTracks(gridTracks, remainingSpace,
                                      templateTracks, templateTracksSize,
                                      m_columnGap)) {
                break;
            }
        }

        // If It has still remaining space and tpye is auto-fill, more tracks
        // are implicitly added.
        if (autoRepeat->autoRepeatType() == AutoRepeatType::kAutoFill &&
            remainingSpace) {
            if (templateTracksSize == 0) {
                templateTracksSize = 1;
            }
            while (remainingSpace > 0 &&
                   gridTracks.size() < kGridMaxRepeatTracks) {
                if (!insertTemplateTracks(gridTracks, remainingSpace,
                                          templateTracks, templateTracksSize,
                                          m_columnGap)) {
                    break;
                }
            }
        }

        // Fallback
        if (gridTracks.size() == 1) {
            gridTracks.push_back(track);
        }
    } else if (autoRepeat->gridTrackSizes().size() &&
               autoRepeat->gridTrackSizes()[0]->type() ==
                   GridTrackSizeType::kLength) {
        // Covert GridTrackSize to GridTrack and Calculate total width
        // occupied by the template.
        GCVector<GridTrack> templateTracks;
        LayoutUnit templateTracksSize;
        for (auto* repeatGridTrackSize : autoRepeat->gridTrackSizes()) {
            STARFISH_ASSERT(repeatGridTrackSize->type() ==
                            GridTrackSizeType::kLength);
            GridTrack gridTrack = gridTrackSizeToGridTrack(repeatGridTrackSize,
                                                           isColumnDirection);
            templateTracks.push_back(gridTrack);
            // css-grid-1 #auto-repeat: floor each track to 1px when counting
            // repetitions, so zero-size tracks cannot repeat forever.
            templateTracksSize += std::max(gridTrack.size(), LayoutUnit(1));
        }
        templateTracksSize += m_columnGap * (templateTracks.size() - 1);

        // Repeat adding tracks as much as the available width allows.
        LayoutUnit remainingSpace = m_availableWidth;
        while (remainingSpace > 0 && gridTracks.size() < kGridMaxRepeatTracks) {
            if (!insertTemplateTracks(gridTracks, remainingSpace,
                                      templateTracks, templateTracksSize,
                                      m_columnGap)) {
                break;
            }
        }

        // Handle if the template is larger than the available width.
        if (gridTracks.size() == 1) {
            gridTracks.insert(gridTracks.end(), templateTracks.begin(),
                              templateTracks.end());
        }
    } else {
        STARFISH_UNSUPPORTED(
            "GridTrackSizeType other than kLength, kMinMax are not supported");
    }
}

void GridFormattingContext::buildGridTrackTemplate(bool measuringPreferredWidth)
{
    initializeGridTemplateAreas();
    placeGridItemsIntoCells(measuringPreferredWidth);

    initializePreferredWidths();
    resolveIntrinsicColumnTrackSizes(measuringPreferredWidth);
    maximizeColumnTracks();
    expandFlexibleColumnTracks();
    stretchAutoColumnTracks();

    initializeContentHeights();
    applyImplicitTrackSizing();
    resolveIntrinsicRowTrackSizes();
    expandFlexibleRowTracks();
    stretchAutoRowsToMinHeight();
    layoutGridItemFrameBoxes();
}
LayoutSize GridFormattingContext::fetchFixedMargin(FrameGridBox* grid,
                                                   ComputedStyle* style)
{
    LayoutSize result;

    LengthData margin = style->margin();
    if (margin.left().isDefinite(false)) {
        result.setWidth(result.width() + margin.left().specifiedValue(0, grid));
    }
    if (margin.right().isDefinite(false)) {
        result.setWidth(result.width() +
                        margin.right().specifiedValue(0, grid));
    }
    if (margin.top().isDefinite(false)) {
        result.setHeight(result.height() +
                         margin.top().specifiedValue(0, grid));
    }
    if (margin.bottom().isDefinite(false)) {
        result.setHeight(result.height() +
                         margin.bottom().specifiedValue(0, grid));
    }

    return result;
}

LayoutSize GridFormattingContext::fetchFixedMarginBorderPadding(
    FrameGridBox* grid, ComputedStyle* style)
{
    LayoutSize result;
    // margin
    result = fetchFixedMargin(grid, style);

    // border
    BorderData border = style->border();
    if (border.left().width().isDefinite(false)) {
        result.setWidth(result.width() +
                        border.left().width().specifiedValue(0, grid));
    }
    if (border.right().width().isDefinite(false)) {
        result.setWidth(result.width() +
                        border.right().width().specifiedValue(0, grid));
    }
    if (border.top().width().isDefinite(false)) {
        result.setHeight(result.height() +
                         border.top().width().specifiedValue(0, grid));
    }
    if (border.bottom().width().isDefinite(false)) {
        result.setHeight(result.height() +
                         border.bottom().width().specifiedValue(0, grid));
    }

    // padding
    LengthData padding = style->padding();
    if (padding.left().isDefinite(false)) {
        result.setWidth(result.width() +
                        padding.left().specifiedValue(0, grid));
    }
    if (padding.right().isDefinite(false)) {
        result.setWidth(result.width() +
                        padding.right().specifiedValue(0, grid));
    }
    if (padding.top().isDefinite(false)) {
        result.setHeight(result.height() +
                         padding.top().specifiedValue(0, grid));
    }
    if (padding.bottom().isDefinite(false)) {
        result.setHeight(result.height() +
                         padding.bottom().specifiedValue(0, grid));
    }

    return result;
}

void GridFormattingContext::initializePreferredWidths()
{
    for (GridArea& gridArea : m_orderedGridArea) {
        FrameBox* gridItemBox = gridArea.box();
        ComputedStyle* style = gridItemBox->style();

        LayoutUnit contentWidth;
        LayoutUnit preferredMinWidth;

        LayoutSize mbp = fetchFixedMarginBorderPadding(m_container, style);

        if (style->width().isFixed()) {
            // A border-box width already contains the border and the padding,
            // as initializeContentHeights() does for a fixed height.
            LayoutUnit width =
                style->boxSizing() == BoxSizingValue::BorderBoxBoxSizingValue
                    ? style->width().fixed() +
                          fetchFixedMargin(m_container, style).width()
                    : style->width().fixed() + mbp.width();
            preferredMinWidth = contentWidth = width;
        } else {
            auto cache = m_layoutContext.testGridItemPreferredWidthCache(
                gridItemBox, m_availableWidth);
            if (cache.hasValue()) {
                contentWidth = cache.getValue().first + mbp.width();
                preferredMinWidth = cache.getValue().second + mbp.width();
            } else {
                PreferredWidthContext p(m_layoutContext, nullptr, gridItemBox,
                                        gridItemBox, m_availableWidth);
                p.computePreferredWidth();
                contentWidth = p.preferredWidth() + mbp.width();
                preferredMinWidth = p.preferredMinWidth() + mbp.width();
                m_layoutContext.registerToGridItemPreferredWidthCache(
                    gridItemBox, m_availableWidth, p.preferredWidth(),
                    p.preferredMinWidth());
            }

            // https://drafts.csswg.org/css-grid/#min-size-auto
            // The automatic minimum size of a grid item that is a scroll
            // container is zero, so such an item lets its track shrink below
            // its content instead of overflowing the grid. Only when there is
            // a width to size the track against: with no available width,
            // which is the intrinsic pass of computePreferredWidth(),
            // maximizeColumnTracks() never grows the track back up to its
            // growth limit, so the grid would report a zero max-content width
            // and collapse instead of shrinking to fit its content.
            if (m_availableWidth > 0 && style->minWidth().isAuto() &&
                style->overflowX() >= OverflowValue::HiddenOverflow) {
                preferredMinWidth = mbp.width();
            }
        }
        gridArea.setPreferredWidth(contentWidth);
        gridArea.setPreferredMinWidth(preferredMinWidth);
    }
}

void GridFormattingContext::resolveIntrinsicColumnTrackSizes(
    bool measuringPreferredWidth)
{
    GCVector<GridArea*> gridAreasWithSpans;
    // 1-2
    // Cal widths using only the items with span=1.
    // Consider widths with min-content, max-content, auto, and fit-content.
    for (auto& gridArea : m_orderedGridArea) {
        if (gridArea.columnEnd() - gridArea.columnStart() > 1) {
            gridAreasWithSpans.push_back(&gridArea);
            continue;
        }

        GridTrack& track = m_gridTemplateColumns[gridArea.columnStart()];
        LayoutUnit maxContent =
            std::max(track.growthLimit(), gridArea.preferredWidth());
        LayoutUnit minContent =
            std::max(track.size(), gridArea.preferredMinWidth());
        LayoutUnit autoMinimum = minContent;
        ComputedStyle* style = gridArea.box()->style();

        // CSS Grid #algo-content: with definite grid space, an auto track
        // minimum uses the item's minimum contribution. An auto-width item
        // with a fixed min-width can shrink to that width, even when its
        // min-content contribution is wider.
        if (!measuringPreferredWidth && style->width().isAuto() &&
            style->minWidth().isFixed()) {
            LayoutSize margin = fetchFixedMargin(m_container, style);
            LayoutSize mbp = fetchFixedMarginBorderPadding(m_container, style);
            LayoutUnit minWidth = style->minWidth().fixed();
            LayoutUnit outerMinWidth =
                style->boxSizing() == BoxSizingValue::BorderBoxBoxSizingValue
                    ? std::max(minWidth + margin.width(), mbp.width())
                    : minWidth + mbp.width();
            autoMinimum = std::max(track.size(), outerMinWidth);
            minContent = std::max(minContent, outerMinWidth);
            maxContent = std::max(maxContent, outerMinWidth);
        }

        if (track.isAuto() || track.isImplicitLine()) {
            track.setSize(autoMinimum);
            track.setGrowthLimit(maxContent);
        } else if (track.isMinContent()) {
            track.setSize(minContent);
        } else if (track.isMaxContent()) {
            track.setSize(maxContent);
        } else if (track.isFitContent()) {
            // fit-content(limit) is max(auto, min(limit, max-content)).
            // https://drafts.csswg.org/css-grid/#valdef-grid-template-columns-fit-content
            LayoutUnit limit = maxContent;
            const Length& length = track.max().length();
            if (length.isDefinite(m_availableWidth != intMaxForLayoutUnit)) {
                limit = std::min(limit, LayoutUnit(length.specifiedValue(
                                            m_availableWidth, m_container)));
            }
            track.setSize(autoMinimum);
            track.setGrowthLimit(std::max(autoMinimum, limit));
        } else if (track.isMinMax()) {
            // TODO: min- and max-content
            GridLength minGridLength = track.min();
            if (minGridLength.isLength()) {
                Length length = minGridLength.length();
                if (length.isFixed()) {
                    track.setSize(length.fixed());
                } else if (length.isAuto()) {
                    track.setSize(autoMinimum);
                }
            }

            GridLength maxGridLength = track.max();
            if (maxGridLength.isLength()) {
                Length length = maxGridLength.length();
                if (length.isFixed()) {
                    track.setGrowthLimit(
                        std::max(track.size(), LayoutUnit(length.fixed())));
                }
            }
        } else if (track.isFlexibleLength()) {
            track.setSize(autoMinimum);
        }
    }

    std::stable_sort(gridAreasWithSpans.begin(), gridAreasWithSpans.end(),
                     [](const GridArea* a, const GridArea* b) {
                         STARFISH_ASSERT(a != nullptr);
                         STARFISH_ASSERT(b != nullptr);

                         size_t spanLength1 = a->columnEnd() - a->columnStart();
                         size_t spanLength2 = b->columnEnd() - b->columnStart();
                         return spanLength1 < spanLength2;
                     });
    increaseColumnGridTracksForSpans(gridAreasWithSpans);

    // 4: Cal widths for the items with spans > 1, and with fr
}

void GridFormattingContext::increaseColumnGridTracksForSpans(
    GCVector<GridArea*>& gridAreasWithSpans)
{
    // 3: Adjust the size of widths considering spans
    // intrinsic: min-content, max-content, auto, fit-content
    // no fr and minmax(intrinsic, _);
    // 3.1, increase basesize of a track with minmax(intrinsic, _)
    // 3.2, increase basesize of a track with
    //      minmax(min-content | max-content, _)
    // 3.3, increase basesize of a track with minmax(auto | max-content, _), if
    //      the grid container is being sized unera max-content constraint.
    // 3.4, if growthLimit < baseSize, growthLimit = baseSize
    // 3.5, increase the growthLimit of a track with minmax(_, intrinsic)
    // 3.6, increase the growthLimit of a track with minmax(_, max-content)

    for (auto gridArea : gridAreasWithSpans) {
        if (isFrPartOfTrack(gridArea)) {
            continue;
        }

        LayoutUnit sumOfTracks = 0;
        LayoutUnit numOfAutoTracks = 0;
        for (size_t i = gridArea->columnStart(); i < gridArea->columnEnd();
             i++) {
            GridTrack* track = &m_gridTemplateColumns[i];
            sumOfTracks += track->size();
            if (track->isAuto()) {
                numOfAutoTracks += 1;
            }
        }

        if (numOfAutoTracks == 0) {
            continue;
        }

        LayoutUnit spannedGaps =
            (gridArea->columnEnd() - gridArea->columnStart() - 1) * m_columnGap;
        LayoutUnit requiredSpace =
            gridArea->preferredWidth() - sumOfTracks - spannedGaps;
        if (requiredSpace <= 0) {
            continue;
        }

        // The space the item still needs is shared by the auto tracks it
        // spans, on top of the size they already have.
        LayoutUnit eachColumnSize = requiredSpace.toDouble() / numOfAutoTracks;
        for (size_t i = gridArea->columnStart(); i < gridArea->columnEnd();
             i++) {
            GridTrack* track = &m_gridTemplateColumns[i];
            if (track->isAuto()) {
                track->setSize(track->size() + eachColumnSize);
                track->setGrowthLimit(
                    std::max(track->size(), track->growthLimit()));
            }
        }
    }
}

bool GridFormattingContext::isFrPartOfTrack(GridArea* gridArea)
{
    bool hasFr = false;
    for (size_t i = gridArea->columnStart(); i < gridArea->columnEnd(); i++) {
        if (m_gridTemplateColumns[i].isFlexibleLength()) {
            hasFr = true;
            break;
        }
    }
    return hasFr;
}

bool GridFormattingContext::isFrPartOfRowTrack(GridArea* gridArea)
{
    bool hasFr = false;
    for (size_t i = gridArea->rowStart(); i < gridArea->rowEnd(); i++) {
        if (m_gridTemplateRows[i].isFlexibleLength()) {
            hasFr = true;
            break;
        }
    }
    return hasFr;
}

void GridFormattingContext::maximizeColumnTracks()
{
    LayoutUnit sumOfColumnWidths = 0;
    GCVector<GridTrack*> growableTracks;
    for (size_t i = 1; i < m_gridTemplateColumns.size(); i++) {
        GridTrack& track = m_gridTemplateColumns[i];
        sumOfColumnWidths += track.size();
        if (track.isAuto() || track.isFitContent()) {
            growableTracks.push_back(&track);
        } else if (track.isMinMax()) {
            if (track.max().isLength() && track.max().length().isFixed()) {
                growableTracks.push_back(&track);
            }
        }
    }

    LayoutUnit gapSpace = m_columnGap * gutterCount(m_gridTemplateColumns);
    LayoutUnit remainingSpace =
        m_availableWidth - (sumOfColumnWidths + gapSpace);

    LayoutUnit availableSpace = remainingSpace;
    // Iterate until either all remaining space is allocated or tracks
    // can no longer be extended. Only positive free space is distributed: a
    // track never grows smaller than the base size it was given while
    // resolving the intrinsic sizes, a grid whose tracks do not fit simply
    // overflows. https://drafts.csswg.org/css-grid/#algo-grow-tracks
    while (availableSpace.toInt() > 0 && growableTracks.size() > 0) {
        LayoutUnit additionalWidth = availableSpace / growableTracks.size();
        // With more tracks than LayoutUnit steps left, the share rounds down
        // to zero and no further iteration can make progress.
        if (additionalWidth <= 0) {
            break;
        }

        GCVector<GridTrack*> remainingGrowableTracks;
        for (auto track : growableTracks) {
            LayoutUnit newWidth = track->size() + additionalWidth;

            if (newWidth >= track->growthLimit()) {
                availableSpace -= track->growthLimit() - track->size();
                track->setSize(track->growthLimit());
            } else if (newWidth > 0) {
                if (track->isMinMax() && newWidth < track->size()) {
                    // Do nothing.
                    // In this case, the track size is already at its minimum
                    // value. It can't get any smaller.
                } else {
                    availableSpace -= additionalWidth;
                    track->setSize(newWidth);
                    remainingGrowableTracks.push_back(track);
                }
            }
        }

        growableTracks.clear();
        growableTracks.insert(growableTracks.end(),
                              remainingGrowableTracks.begin(),
                              remainingGrowableTracks.end());
    }
}

void GridFormattingContext::expandFlexibleColumnTracks()
{
    LayoutUnit sumOfFrs = 0;
    LayoutUnit sumOfColumnWidths = 0;
    for (size_t i = 1; i < m_gridTemplateColumns.size(); i++) {
        GridTrack& track = m_gridTemplateColumns[i];

        if (track.isFlexibleLength()) {
            sumOfFrs += track.flexibleLength();
        } else if (track.isMinMax() && track.max().isFlexibleLength()) {
            sumOfFrs += LayoutUnit(track.max().flexibleLength());
        } else {
            sumOfColumnWidths += m_gridTemplateColumns[i].size();
        }
    }

    if (sumOfFrs < 1) {
        sumOfFrs = 1;
    }

    LayoutUnit gapSpace = m_columnGap * gutterCount(m_gridTemplateColumns);
    LayoutUnit remainingSpace =
        m_availableWidth - (sumOfColumnWidths + gapSpace);

    if (remainingSpace <= 0) {
        return;
    }

    for (size_t i = 1; i < m_gridTemplateColumns.size(); i++) {
        GridTrack& track = m_gridTemplateColumns[i];

        if (track.isFlexibleLength()) {
            LayoutUnit width =
                (track.flexibleLength().toDouble() / sumOfFrs) * remainingSpace;
            track.setSize(std::max(track.size(), width));
        } else if (track.isMinMax() && track.max().isFlexibleLength()) {
            LayoutUnit width =
                (track.max().flexibleLength() / sumOfFrs) * remainingSpace;
            track.setSize(std::max(track.size(), width));
        }
    }
}

void GridFormattingContext::stretchAutoColumnTracks()
{
    if (m_availableWidth <= 0) {
        return;
    }

    if (!m_container->canStratchItem()) {
        return;
    }

    LayoutUnit sumOfAllNonAutoWidths;
    int numOfAutoTracks = 0;
    for (size_t i = 1; i < m_gridTemplateColumns.size(); i++) {
        GridTrack& track = m_gridTemplateColumns[i];
        sumOfAllNonAutoWidths += track.size();
        if (track.isAuto() && !track.isMinContent() && !track.isMaxContent()) {
            numOfAutoTracks++;
        }
    }

    if (numOfAutoTracks == 0) {
        return;
    }

    LayoutUnit gapSpace = m_columnGap * gutterCount(m_gridTemplateColumns);
    LayoutUnit remainingSpace =
        m_availableWidth - (sumOfAllNonAutoWidths + gapSpace);

    if (remainingSpace <= 0) {
        return;
    }

    LayoutUnit additionalAutoTrackSpace =
        remainingSpace.toDouble() / numOfAutoTracks;
    for (size_t i = 1; i < m_gridTemplateColumns.size(); i++) {
        GridTrack& track = m_gridTemplateColumns[i];
        if (track.isAuto() && !track.isMinContent() && !track.isMaxContent()) {
            track.setSize(track.size() + additionalAutoTrackSpace);
        }
    }
}

Optional<LayoutUnit> GridFormattingContext::definiteContainerHeight()
{
    if (m_container->hasFixedStyleHeight()) {
        return Optional<LayoutUnit>(
            m_container->contentHeightAfterApplyingBoxSizing(
                m_container->style()->height().fixed()));
    }

    const Length& height = m_container->style()->height();
    if (!height.isFixed() && height.isDefinite(false)) {
        return Optional<LayoutUnit>(
            m_container->contentHeightAfterApplyingBoxSizing(
                height.specifiedValue(0, m_container)));
    }
    // css-sizing-4 5.1: an auto height the preferred aspect ratio derives
    // from the width is known before the rows are sized.
    double ratio = m_container->preferredAspectRatio();
    if (ratio && m_container->style()->height().isAuto()) {
        return Optional<LayoutUnit>(m_container->contentHeightFromAspectRatio(
            ratio, m_container->contentWidth()));
    }
    return Optional<LayoutUnit>();
}

void GridFormattingContext::applyImplicitTrackSizing()
{
    const GCVector<GridTrackSize*>* rows =
        m_container->style()->gridTemplateRows();

    GCVector<GridTrack*> autoRows;
    Optional<LayoutUnit> definiteHeight = definiteContainerHeight();
    // Flexible rows consume free space before auto tracks can stretch.
    bool hasFlexibleRows = std::any_of(
        m_gridTemplateRows.begin(), m_gridTemplateRows.end(),
        [](const GridTrack& track) {
            return track.isFlexibleLength() ||
                   (track.isMinMax() && track.max().isFlexibleLength());
        });
    if (definiteHeight && !hasFlexibleRows) {
        double containerHeight = definiteHeight.value().toDouble();
        double availableHeight = containerHeight;
        size_t autoRowsNum = 0;
        for (size_t i = 1; i < m_gridTemplateRows.size(); i++) {
            GridTrack& track = m_gridTemplateRows[i];
            // TODO: Apply other length types.
            if (track.isLength()) {
                availableHeight -= track.size().toDouble();
            } else if (track.isAuto()) {
                autoRows.push_back(&track);
            }
        }

        if (!autoRows.size()) {
            return;
        }

        double eachRowHeight = availableHeight / autoRows.size();
        for (auto* row : autoRows) {
            row->setSize(LayoutUnit(eachRowHeight));
        }
    }
}

void GridFormattingContext::initializeContentHeights()
{
    for (GridArea& gridArea : m_orderedGridArea) {
        FrameBox* gridItem = gridArea.box();
        GridLayoutScope scope(gridItem);
        ComputedStyle* style = gridItem->style();
        LayoutSize mbp = fetchFixedMarginBorderPadding(m_container, style);
        LayoutSize margin = fetchFixedMargin(m_container, style);

        LayoutUnit contentHeight = 0;

        if (style->height().isFixed()) {
            if (style->boxSizing() == BoxSizingValue::BorderBoxBoxSizingValue) {
                contentHeight = style->height().fixed() + margin.height();
            } else {
                contentHeight = style->height().fixed() + mbp.height();
            }
        } else {
            layoutGridItemFrameBox(gridArea, true);
            contentHeight = gridItem->contentHeight() + mbp.height();
        }

        gridArea.setContentHeight(contentHeight);
    }
}

void GridFormattingContext::resolveIntrinsicRowTrackSizes()
{
    GCVector<GridArea*> gridAreasWithSpans;

    for (GridArea& gridArea : m_orderedGridArea) {
        if (gridArea.rowEnd() - gridArea.rowStart() > 1) {
            gridAreasWithSpans.push_back(&gridArea);
            continue;
        }

        GridTrack& track = m_gridTemplateRows[gridArea.rowStart()];
        LayoutUnit maxContent =
            std::max(track.size(), gridArea.contentHeight());

        if (track.isAuto() || track.isImplicitLine()) {
            track.setSize(maxContent);
            track.setGrowthLimit(maxContent);
        } else if (track.isFlexibleLength() || track.isMinContent() ||
                   track.isMaxContent() || track.isFitContent()) {
            // A row's min- and max-content contributions are both the
            // item's height, and fit-content() never goes below its auto
            // minimum, so all of these size to the content.
            track.setSize(maxContent);
        }
    }

    std::stable_sort(gridAreasWithSpans.begin(), gridAreasWithSpans.end(),
                     [](const GridArea* a, const GridArea* b) {
                         STARFISH_ASSERT(a != nullptr);
                         STARFISH_ASSERT(b != nullptr);

                         size_t spanLength1 = a->columnEnd() - a->columnStart();
                         size_t spanLength2 = b->columnEnd() - b->columnStart();
                         return spanLength1 < spanLength2;
                     });
    increaseRowGridTracksForSpans(gridAreasWithSpans);
}

void GridFormattingContext::increaseRowGridTracksForSpans(
    GCVector<GridArea*>& gridAreasWithSpans)
{
    for (auto gridArea : gridAreasWithSpans) {
        if (isFrPartOfRowTrack(gridArea)) {
            continue;
        }

        LayoutUnit sumOfTracks = 0;
        LayoutUnit numOfAutoTracks = 0;
        for (size_t i = gridArea->rowStart(); i < gridArea->rowEnd(); i++) {
            GridTrack* track = &m_gridTemplateRows[i];
            sumOfTracks += track->size();
            if (track->isAuto()) {
                numOfAutoTracks += 1;
            }
        }

        if (numOfAutoTracks == 0) {
            continue;
        }

        LayoutUnit requiredSpace = gridArea->contentHeight() - sumOfTracks;
        LayoutUnit additionalRowHeight =
            requiredSpace.toDouble() / numOfAutoTracks;

        if (additionalRowHeight <= 0) {
            continue;
        }

        for (size_t i = gridArea->rowStart(); i < gridArea->rowEnd(); i++) {
            GridTrack* track = &m_gridTemplateRows[i];
            if (track->isAuto()) {
                // increase size
                track->setSize(track->size() + additionalRowHeight);
                track->setGrowthLimit(track->size());
            }
        }
    }
}

void GridFormattingContext::expandFlexibleRowTracks()
{
    LayoutUnit sumOfFrs = 0;
    LayoutUnit sumOfRowHeights = 0;
    LayoutUnit maxHeightSoFar = 0;
    for (size_t i = 1; i < m_gridTemplateRows.size(); i++) {
        GridTrack& track = m_gridTemplateRows[i];

        if (track.isFlexibleLength()) {
            sumOfFrs += track.flexibleLength();
            maxHeightSoFar = std::max(maxHeightSoFar, track.size());
        } else if (track.isMinMax() && track.max().isFlexibleLength()) {
            sumOfFrs += LayoutUnit(track.max().flexibleLength());
        } else {
            sumOfRowHeights += m_gridTemplateRows[i].size();
        }
    }

    if (sumOfFrs < 1) {
        sumOfFrs = 1;
    }

    LayoutUnit flexFraction = 0;
    LayoutUnit flexFactor = 1;
    Optional<LayoutUnit> definiteHeight = definiteContainerHeight();
    if (definiteHeight) {
        LayoutUnit availableHeight = definiteHeight.value();
        LayoutUnit gapSpace = m_rowGap * gutterCount(m_gridTemplateRows);
        LayoutUnit remainingSpace =
            availableHeight - (sumOfRowHeights + gapSpace);
        flexFraction = remainingSpace;
        flexFactor = sumOfFrs;
    } else {
        flexFraction = maxHeightSoFar;
    }

    if (flexFraction <= 0) {
        return;
    }

    for (size_t i = 1; i < m_gridTemplateRows.size(); i++) {
        GridTrack& track = m_gridTemplateRows[i];

        if (track.isFlexibleLength()) {
            LayoutUnit height =
                (track.flexibleLength().toDouble() / flexFactor) * flexFraction;
            track.setSize(std::max(track.size(), height));
        } else if (track.isMinMax() && track.max().isFlexibleLength()) {
            LayoutUnit height =
                (track.max().flexibleLength() / flexFactor) * flexFraction;
            track.setSize(std::max(track.size(), height));
        }
    }
}

void GridFormattingContext::stretchAutoRowsToMinHeight()
{
    auto* style = m_container->style();
    const Length& minHeight = style->minHeight();
    if (style->alignContent() != StretchAlignContentValue ||
        !style->height().isAuto() || !minHeight.isSpecified() ||
        m_gridTemplateRows.size() <= 1 || definiteContainerHeight()) {
        return;
    }

    const bool parentHasFixedHeight =
        m_layoutContext.parentHasFixedHeight(m_container);
    if (!minHeight.isDefinite(parentHasFixedHeight)) {
        return;
    }

    // CSS Grid §12.8: with indefinite free space, a definite minimum size
    // supplies the space for stretching tracks whose maximum is auto.
    // https://drafts.csswg.org/css-grid/#algo-stretch
    const LayoutUnit parentHeight =
        parentHasFixedHeight ? m_layoutContext.parentFixedHeight(m_container)
                             : LayoutUnit();
    LayoutUnit freeSpace = m_container->contentHeightAfterApplyingBoxSizing(
        minHeight.specifiedValue(parentHeight, m_container));
    freeSpace -= m_rowGap * gutterCount(m_gridTemplateRows);

    size_t autoTrackCount = 0;
    for (size_t i = 1; i < m_gridTemplateRows.size(); i++) {
        const GridTrack& track = m_gridTemplateRows[i];
        // Flexible rows need to be resolved against the minimum before
        // any of that space can be distributed to auto rows.
        if (track.isFlexibleLength() ||
            (track.isMinMax() && track.max().isFlexibleLength())) {
            return;
        }
        freeSpace -= track.size();
        if (track.hasAutoMax()) {
            autoTrackCount++;
        }
    }
    if (freeSpace <= 0 || !autoTrackCount) {
        return;
    }

    const LayoutUnit extra = freeSpace.toDouble() / autoTrackCount;
    for (size_t i = 1; i < m_gridTemplateRows.size(); i++) {
        GridTrack& track = m_gridTemplateRows[i];
        if (track.hasAutoMax()) {
            track.setSize(track.size() + extra);
        }
    }
}

void GridFormattingContext::layoutGridItemFrameBoxes()
{
    for (GridArea& gridArea : m_orderedGridArea) {
        layoutGridItemFrameBox(gridArea, false);
    }
}

void GridFormattingContext::layoutGridItemFrameBox(GridArea& gridArea,
                                                   bool widthOnly)
{
    FrameBox* gridItem = gridArea.box();
    GridLayoutScope scope(gridItem);
    // The track-sizing measurements below force-mark and lay out the item;
    // when the item was clean, restore that state afterwards (see
    // clearNeedsLayoutIgnoringBasisComputation()). Otherwise, under a flex
    // basis computation the suppressed clearNeedsLayout() leaves every grid
    // item permanently dirty, and FrameGridBox::shouldLayout() then re-lays
    // the whole grid on every later pass.
    struct CleanStateRestorer {
        FrameBox* m_item;
        bool m_wasClean;
        LayoutContext& m_ctx;
        ~CleanStateRestorer()
        {
            if (m_wasClean && m_ctx.inComputingBasisSize()) {
                m_item->clearNeedsLayoutIgnoringBasisComputation();
            }
        }
    } cleanStateRestorer{ gridItem, !gridItem->needsLayout(), m_layoutContext };
    ComputedStyle* style = gridItem->style();

    LayoutSize margin = fetchFixedMargin(m_container, style);
    LayoutSize mbp = fetchFixedMarginBorderPadding(m_container, style);

    // Compute column track width;
    LayoutUnit colTrackWidth;
    GridTrack& colTrack = m_gridTemplateColumns[gridArea.columnStart()];
    for (size_t i = gridArea.columnStart(); i < gridArea.columnEnd(); i++) {
        colTrackWidth += m_gridTemplateColumns[i].size();
    }

    colTrackWidth +=
        ((gridArea.columnEnd() - gridArea.columnStart() - 1) * m_columnGap);

    // css-grid-2 6.2: a grid item with a preferred aspect ratio is not
    // stretched by `normal` alignment; its auto side follows from the other
    // one as for a block-level box. An explicit `stretch` still stretches.
    // Loaded images also use the default object size for any axis that has
    // no natural dimension, even when the image has no natural ratio.
    bool hasRatio = gridItem->preferredAspectRatio() != 0;
    bool hasIntrinsicSizing = false;
    if (gridItem->isFrameReplaced()) {
        auto* replaced = gridItem->asFrameReplaced();
        auto intrinsic = replaced->intrinsicSize();
        hasIntrinsicSizing =
            intrinsic.m_hasAspectRatio ||
            (replaced->isFrameReplacedImage() && intrinsic.m_isContentExists);
    }
    bool keepsAutoHeight =
        (hasRatio || hasIntrinsicSizing) && style->height().isAuto() &&
        !(style->alignSelfSpecifiedByUser() &&
          style->alignSelf() == AlignItemValue::StretchAlignItemValue);
    // A height stretched on request is as definite as a specified one.
    bool keepsAutoWidth =
        style->width().isAuto() &&
        (hasIntrinsicSizing ||
         (hasRatio && (style->height().isSpecified() || !keepsAutoHeight))) &&
        !(style->justifySelfSpecifiedByUser() &&
          style->justifySelf() == AlignItemValue::StretchAlignItemValue);

    // Apply specified width of grid item.
    LayoutUnit width = 0;
    if (style->width().isSpecified()) {
        width = style->width().specifiedValue(colTrackWidth, gridItem->node()) +
                mbp.width();
    } else {
        // start, center, end are supported.
        // justify-self is overwritten by justify-items
        AlignItemValue justify = style->justifySelf();
        bool isSelfAligned =
            justify == AlignItemValue::StartAlignItemValue ||
            justify == AlignItemValue::FlexStartAlignItemValue ||
            justify == AlignItemValue::CenterAlignItemValue ||
            justify == AlignItemValue::EndAlignItemValue ||
            justify == AlignItemValue::FlexEndAlignItemValue;
        if (style->width().isIntrinsic()) {
            // css-sizing-3 §5: the item sizes to its content, not the track.
            width =
                gridItem->intrinsicContentWidth(m_layoutContext, style->width(),
                                                colTrackWidth - mbp.width()) +
                mbp.width();
        } else if (gridArea.isMarginLeftAuto() ||
                   gridArea.isMarginRightAuto()) {
            // Auto margins disable stretching, so the item is fit-content
            // sized. That is its max-content size unless the track is
            // narrower.
            // https://drafts.csswg.org/css-grid/#grid-item-sizing
            width = gridArea.preferredWidth();
            if (width > colTrackWidth && !keepsAutoWidth) {
                width =
                    gridItem->intrinsicContentWidth(
                        m_layoutContext, Length(Length::FitContent),
                        std::max(colTrackWidth - mbp.width(), LayoutUnit(0))) +
                    mbp.width();
            }
        } else if (isSelfAligned) {
            // A self-aligned item is fit-content sized, so it never overflows
            // its track.
            width = std::min(gridArea.preferredWidth(), colTrackWidth);
        } else {
            width = colTrackWidth;
        }

        if (style->boxSizing() == BoxSizingValue::BorderBoxBoxSizingValue) {
            width += mbp.width() - margin.width();
        }
    }

    LayoutUnit widthWillBe = width;

    // ref: https://www.w3.org/TR/css-grid-1/#auto-margins
    // TODO: auto margins absorb positive free space prior to alignment via the
    // box alignment properties.
    if (style->margin().left().isAuto()) {
        style->setMarginLeft(Length(Length::Fixed, 0));
    } else {
        style->setMarginLeft(
            Length(Length::Fixed,
                   style->margin().left().specifiedValue(width, m_container)));
        widthWillBe -= style->margin().left().fixed();
    }

    if (style->margin().right().isAuto()) {
        style->setMarginRight(Length(Length::Fixed, 0));
    } else {
        style->setMarginRight(
            Length(Length::Fixed,
                   style->margin().right().specifiedValue(width, m_container)));
        widthWillBe -= style->margin().right().fixed();
    }

    if (style->padding().left().isAuto()) {
        style->setPaddingLeft(Length(Length::Fixed, 0));
    } else {
        style->setPaddingLeft(
            Length(Length::Fixed,
                   style->padding().left().specifiedValue(width, m_container)));
        widthWillBe -= style->padding().left().fixed();
    }

    if (style->padding().right().isAuto()) {
        style->setPaddingRight(Length(Length::Fixed, 0));
    } else {
        style->setPaddingRight(Length(
            Length::Fixed,
            style->padding().right().specifiedValue(width, m_container)));
        widthWillBe -= style->padding().right().fixed();
    }

    // Initialize the border to avoid setting an unintended value when setting
    // the border in layout GridItem() in a situation where no border is given.
    if (style->nullableBorder().hasValue() == false) {
        style->rareComputedStyleData()->ensureBorder()->makeZeroWidth();
    }

    style->setBorderLeftWidth(Length(
        Length::Fixed,
        style->border().left().width().specifiedValue(width, m_container)));
    widthWillBe -= style->border().left().width().fixed();
    style->setBorderRightWidth(Length(
        Length::Fixed,
        style->border().right().width().specifiedValue(width, m_container)));
    widthWillBe -= style->border().right().width().fixed();

    width = widthWillBe;
    if (width < 0) {
        width = 0;
    }

    if (!keepsAutoWidth) {
        style->setWidth(Length(Length::Fixed, width));
    }

    // A clean item whose childNeedsLayout bit is raised had frames below it
    // laid out by a measurement in this pass (track sizing computes the
    // items' preferred widths through the flex basis protocol, which restores
    // the measured frames to clean); that geometry is not the item's final
    // one, so the item is laid out again.
    if (widthOnly) {
        if (gridItem->childNeedsLayout() ||
            needsGridItemLayout(gridItem, style, true)) {
            gridItem->markNeedsLayout();
        }
        gridItem->layout(m_layoutContext,
                         Frame::LayoutWantToResolve::ResolveAll);
        return;
    }

    // Compute row track height.
    GridTrack& rowTrack = m_gridTemplateRows[gridArea.rowStart()];
    LayoutUnit rowTrackHeight;
    for (size_t i = gridArea.rowStart(); i < gridArea.rowEnd(); i++) {
        rowTrackHeight += m_gridTemplateRows[i].size();
    }

    rowTrackHeight +=
        ((gridArea.rowEnd() - gridArea.rowStart() - 1) * m_rowGap);
    if (style->boxSizing() == BoxSizingValue::BorderBoxBoxSizingValue) {
        rowTrackHeight += mbp.height() - margin.height();
    }

    // Apply specified height of grid item.
    LayoutUnit height = 0;
    if (style->height().isSpecified()) {
        height =
            style->height().specifiedValue(rowTrackHeight, gridItem->node()) +
            mbp.height();
    } else {
        // start, center, end are supported.
        // align-self is overwritten by align-itmes
        AlignItemValue align = style->alignSelf();
        if (align == AlignItemValue::StartAlignItemValue ||
            align == AlignItemValue::CenterAlignItemValue ||
            align == AlignItemValue::EndAlignItemValue) {
            height = gridArea.contentHeight();
            if (style->boxSizing() == BoxSizingValue::BorderBoxBoxSizingValue) {
                height += mbp.height() - margin.height();
            }
        } else {
            height = rowTrackHeight;
        }
    }

    LayoutUnit heightWillBe = height;
    if (style->margin().top().isAuto()) {
        style->setMarginTop(Length(Length::Fixed, 0));
    } else {
        style->setMarginTop(
            Length(Length::Fixed,
                   style->margin().top().specifiedValue(height, m_container)));
        heightWillBe -= style->margin().top().fixed();
    }

    if (style->margin().bottom().isAuto()) {
        style->setMarginBottom(Length(Length::Fixed, 0));
    } else {
        style->setMarginBottom(Length(
            Length::Fixed,
            style->margin().bottom().specifiedValue(height, m_container)));
        heightWillBe -= style->margin().bottom().fixed();
    }

    if (style->padding().top().isAuto()) {
        style->setPaddingTop(Length(Length::Fixed, 0));
    } else {
        style->setPaddingTop(
            Length(Length::Fixed,
                   style->padding().top().specifiedValue(height, m_container)));
        heightWillBe -= style->padding().top().fixed();
    }

    if (style->padding().bottom().isAuto()) {
        style->setPaddingBottom(Length(Length::Fixed, 0));
    } else {
        style->setPaddingBottom(Length(
            Length::Fixed,
            style->padding().bottom().specifiedValue(height, m_container)));
        heightWillBe -= style->padding().bottom().fixed();
    }

    style->setBorderTopWidth(Length(
        Length::Fixed,
        style->border().top().width().specifiedValue(height, m_container)));
    heightWillBe -= style->border().top().width().fixed();
    style->setBorderBottomWidth(Length(
        Length::Fixed,
        style->border().bottom().width().specifiedValue(height, m_container)));
    heightWillBe -= style->border().bottom().width().fixed();

    height = heightWillBe;

    if (height < 0) {
        height = 0;
    }

    if (!keepsAutoHeight) {
        style->setHeight(Length(Length::Fixed, height));
    }

    if (gridItem->needsLayout() || gridItem->childNeedsLayout() ||
        needsGridItemLayout(gridItem, style, false)) {
        gridItem->markNeedsLayout();
        gridItem->layout(m_layoutContext,
                         Frame::LayoutWantToResolve::ResolveAll);
    }
}

void GridFormattingContext::applyAlignItems()
{
    // Compute y-offsets.
    GCVector<LayoutUnit> yOffsetsForRows;
    LayoutUnit yOffsetForRowsSoFar = 0;
    bool needAdjustCenter = true;
    yOffsetsForRows.push_back(yOffsetForRowsSoFar);
    for (size_t i = 1; i < m_gridTemplateRows.size(); i++) {
        yOffsetsForRows.push_back(yOffsetForRowsSoFar);
        GridTrack& track = m_gridTemplateRows[i];
        yOffsetForRowsSoFar += track.size();
        if (track.isLength()) {
            needAdjustCenter = false;
        }
        if (i != m_gridTemplateRows.size()) {
            yOffsetForRowsSoFar += m_rowGap;
        }
    }

    // The row offsets above are measured from the container's content edge,
    // which is where layoutGridItems() placed the items.
    LayoutUnit contentTop =
        m_container->borderTop() + m_container->paddingTop();

    for (GridArea& area : m_orderedGridArea) {
        STARFISH_ASSERT(area.rowStart() < yOffsetsForRows.size());
        LayoutUnit yOffset = yOffsetsForRows[area.rowStart()];

        LayoutUnit trackSize;
        for (size_t i = area.rowStart(); i < area.rowEnd(); i++) {
            trackSize += m_gridTemplateRows[i].size();
        }
        trackSize += (area.rowEnd() - area.rowStart() - 1) * m_rowGap;

        // 'flex-start' and 'flex-end' are only meaningful in flex layout;
        // everywhere else they behave as 'start' and 'end'.
        // https://drafts.csswg.org/css-align-3/#typedef-self-position
        switch (area.box()->style()->alignSelf()) {
        case AlignItemValue::StretchAlignItemValue:
        case AlignItemValue::StartAlignItemValue:
        case AlignItemValue::FlexStartAlignItemValue:
            // Do nothing.
            break;
        case AlignItemValue::CenterAlignItemValue: {
            if (needAdjustCenter &&
                m_container->contentHeight() > yOffsetForRowsSoFar) {
                yOffset +=
                    ((m_container->contentHeight() - yOffsetForRowsSoFar) / 2);
            }
            LayoutUnit yPos = contentTop + yOffset + (trackSize / 2) -
                              (area.box()->height() / 2);
            area.box()->setY(yPos);
        } break;
        case AlignItemValue::EndAlignItemValue:
        case AlignItemValue::FlexEndAlignItemValue: {
            LayoutUnit yPos = contentTop + yOffset + trackSize -
                              area.box()->height() - area.box()->marginBottom();
            area.box()->setY(yPos);
        } break;
        default:
            // Other values are not supported.
            STARFISH_UNSUPPORTED(
                "css property (grid): align-items with stretch");
            break;
        }
    }
}

void GridFormattingContext::applyJustifyItems()
{
    // Inline-axis counterpart of applyAlignItems(). The item already sits at
    // the inline start edge of its grid area, so only center and end need to
    // move it; stretch, start and baseline keep the start edge.
    for (GridArea& area : m_orderedGridArea) {
        // An auto margin absorbs the free space of the track and takes
        // precedence over the alignment properties, so layoutGridItems() has
        // already placed the item and there is nothing left to distribute.
        // https://drafts.csswg.org/css-grid/#auto-margins
        if (area.isMarginLeftAuto() || area.isMarginRightAuto()) {
            continue;
        }

        AlignItemValue justify = area.box()->style()->justifySelf();
        if (justify != AlignItemValue::CenterAlignItemValue &&
            justify != AlignItemValue::EndAlignItemValue &&
            justify != AlignItemValue::FlexEndAlignItemValue) {
            continue;
        }

        LayoutUnit trackSize;
        for (size_t i = area.columnStart(); i < area.columnEnd(); i++) {
            trackSize += m_gridTemplateColumns[i].size();
        }
        trackSize += (area.columnEnd() - area.columnStart() - 1) * m_columnGap;

        // The default alignment is unsafe: an item wider than its track keeps
        // being aligned and overflows the track on both sides.
        FrameBox* box = area.box();
        LayoutUnit freeSpace =
            trackSize - box->marginLeft() - box->width() - box->marginRight();

        box->moveX(justify == AlignItemValue::CenterAlignItemValue
                       ? freeSpace / 2
                       : freeSpace);
    }
}

void GridFormattingContext::applyJustifyContent()
{
    GCVector<LayoutUnit> xOffsetsForColumns;
    LayoutUnit xOffsetForColumnsSoFar = 0;
    xOffsetsForColumns.push_back(xOffsetForColumnsSoFar);
    JustifyContentValue justifyContent = m_container->style()->justifyContent();

    for (size_t i = 1; i < m_gridTemplateColumns.size(); i++) {
        xOffsetsForColumns.push_back(xOffsetForColumnsSoFar);
        GridTrack& track = m_gridTemplateColumns[i];
        xOffsetForColumnsSoFar += m_columnGap + track.size();
    }
    LayoutUnit sumOfColumns = xOffsetForColumnsSoFar;
    LayoutUnit remainingWidth = m_availableWidth - sumOfColumns;
    for (GridArea& area : m_orderedGridArea) {
        STARFISH_ASSERT(area.columnStart() < xOffsetsForColumns.size());
        LayoutUnit xOffset = xOffsetsForColumns[area.columnStart()];

        LayoutUnit trackSize;
        for (size_t i = area.columnStart(); i < area.columnEnd(); i++) {
            trackSize += m_gridTemplateColumns[i].size();
        }
        trackSize += (area.columnEnd() - area.columnStart() - 1) * m_columnGap;

        switch (justifyContent) {
        case JustifyContentValue::StartJustifyContentValue:
        case JustifyContentValue::StretchJustifyContentValue:
        case JustifyContentValue::NormalJustifyContentValue:
            // Do nothing.
            break;
        case JustifyContentValue::CenterJustifyContentValue: {
            LayoutUnit xPos = remainingWidth / 2 + xOffset;
            area.box()->setX(xPos);
        } break;
        case JustifyContentValue::EndJustifyContentValue: {
            LayoutUnit xPos = remainingWidth + xOffset;
            area.box()->setX(xPos);
        } break;
        default:
            // Other values are not supported.
            STARFISH_UNSUPPORTED("unsupported justify-content value in grid");
            break;
        }
    }
}

// Offset of a box of marginBoxSize within a staticPositionRectSize long
// static position rectangle, per its self-alignment value in that axis.
// https://drafts.csswg.org/css-align-3/#staticpos-rect
static LayoutUnit staticPositionAlignmentOffset(
    AlignItemValue alignment, LayoutUnit staticPositionRectSize,
    LayoutUnit marginBoxSize)
{
    // 'stretch' behaves as 'start' here: the box was already sized by its own
    // layout, which resolves an auto size as shrink-to-fit rather than
    // stretching it to the static position rectangle.
    if (alignment != AlignItemValue::CenterAlignItemValue &&
        alignment != AlignItemValue::EndAlignItemValue &&
        alignment != AlignItemValue::FlexEndAlignItemValue) {
        return 0;
    }

    LayoutUnit freeSpace = staticPositionRectSize - marginBoxSize;
    return alignment == AlignItemValue::CenterAlignItemValue ? freeSpace / 2
                                                             : freeSpace;
}

void GridFormattingContext::layoutNonGridItems()
{
    // https://drafts.csswg.org/css-grid/#abspos
    // https://www.w3.org/TR/css-position-3/#staticpos-rect
    // GridItems with position: absolute do not participate in the grid layout.
    LayoutUnit xPosSoFar =
        m_container->borderLeft() + m_container->paddingLeft();
    LayoutUnit yPosSoFar = m_container->borderTop() + m_container->paddingTop();

    for (auto nonGridItem : m_nonGridItems) {
        GridLayoutScope scope(nonGridItem);

        nonGridItem->layout(m_layoutContext,
                            Frame::LayoutWantToResolve::ResolveAll);

        auto position = nonGridItem->style()->position();
        if (position == AbsolutePositionValue) {
            // The static position rectangle of an absolutely positioned child
            // of a grid container is the container's content box, and the box
            // is self-aligned within it just like a grid item is within its
            // grid area.
            // https://drafts.csswg.org/css-grid/#static-position
            //
            // It only applies on an axis whose insets are both auto; a
            // specified inset is resolved against the grid container's padding
            // box by the box's own layout above.
            ComputedStyle* style = nonGridItem->style();
            LengthData offset = style->offset();
            if (offset.left().isAuto() && offset.right().isAuto()) {
                nonGridItem->setX(
                    xPosSoFar +
                    staticPositionAlignmentOffset(
                        style->justifySelf(), m_container->contentWidth(),
                        nonGridItem->marginLeft() + nonGridItem->width() +
                            nonGridItem->marginRight()));
            }
            if (offset.top().isAuto() && offset.bottom().isAuto()) {
                nonGridItem->setY(
                    yPosSoFar +
                    staticPositionAlignmentOffset(
                        style->alignSelf(), m_container->contentHeight(),
                        nonGridItem->marginTop() + nonGridItem->height() +
                            nonGridItem->marginBottom()));
            }
        } else if (position == FixedPositionValue) {
            repositionFixedNonGridItem(nonGridItem);
        }
    }
}

void GridFormattingContext::repositionFixedNonGridItem(FrameBox* nonGridItem)
{
    LayoutUnit xPosSoFar =
        m_container->borderLeft() + m_container->paddingLeft();
    LayoutUnit yPosSoFar = m_container->borderTop() + m_container->paddingTop();

    LayoutLocation absLocation =
        m_container->absolutePoint(m_layoutContext.frameDocument());
    LengthData insets = m_container->insets();

    if (nonGridItem->style()->top().isAuto()) {
        nonGridItem->setY(yPosSoFar);
    } else if (nonGridItem->style()->top().isFixed()) {
        if (insets.top().isFixed()) {
            nonGridItem->setY(nonGridItem->style()->top().fixed() -
                              absLocation.y().toDouble() -
                              insets.top().fixed());
        } else {
            STARFISH_UNIMPLEMENTED("insets: percentage");
        }
    } else {
        STARFISH_UNIMPLEMENTED("nonGridItem: other units");
    }

    if (nonGridItem->style()->left().isAuto()) {
        nonGridItem->setX(xPosSoFar);
    } else if (nonGridItem->style()->left().isFixed()) {
        if (insets.left().isFixed()) {
            nonGridItem->setX(nonGridItem->style()->left().fixed() -
                              absLocation.x().toDouble() -
                              insets.left().fixed());
        } else {
            STARFISH_UNIMPLEMENTED("insets: percentage");
        }
    } else {
        STARFISH_UNIMPLEMENTED("nonGridItem: other units");
    }
}

bool GridFormattingContext::needsGridItemLayout(FrameBox* gridItem,
                                                ComputedStyle* style,
                                                bool testWidthOnly)
{
    // A side left auto for the item's preferred aspect ratio has no fixed
    // size to compare with; the item is laid out to find it.
    if (!style->width().isFixed() ||
        (!testWidthOnly && !style->height().isFixed())) {
        return true;
    }

    bool changed = false;

    if (style->boxSizing() == BoxSizingValue::BorderBoxBoxSizingValue) {
        changed = changed || (gridItem->width() != style->width().fixed());
    } else {
        changed =
            changed || (gridItem->contentWidth() != style->width().fixed());
    }

    auto styleMargin = style->margin();
    auto stylePadding = style->padding();
    auto styleBorder = style->border();

    changed = changed || (gridItem->marginLeft() != styleMargin.left().fixed());
    changed =
        changed || (gridItem->marginRight() != styleMargin.right().fixed());

    changed =
        changed || (gridItem->paddingLeft() != stylePadding.left().fixed());
    changed =
        changed || (gridItem->paddingRight() != stylePadding.right().fixed());

    changed = changed ||
              (gridItem->borderLeft() != styleBorder.left().width().fixed());
    changed = changed ||
              (gridItem->borderRight() != styleBorder.right().width().fixed());

    if (testWidthOnly) {
        return changed;
    }

    if (style->boxSizing() == BoxSizingValue::BorderBoxBoxSizingValue) {
        changed = changed || (gridItem->height() != style->height().fixed());
    } else {
        changed =
            changed || (gridItem->contentHeight() != style->height().fixed());
    }

    changed = changed || (gridItem->marginTop() != styleMargin.top().fixed());
    changed =
        changed || (gridItem->marginBottom() != styleMargin.bottom().fixed());

    changed = changed || (gridItem->paddingTop() != stylePadding.top().fixed());
    changed =
        changed || (gridItem->paddingBottom() != stylePadding.bottom().fixed());

    changed =
        changed || (gridItem->borderTop() != styleBorder.top().width().fixed());
    changed = changed || (gridItem->borderBottom() !=
                          styleBorder.bottom().width().fixed());

    return changed;
}

bool GridFormattingContext::doesParticipateInGridFormattingContext(
    Frame* gridItem)
{
    if (gridItem->isFrameBlockBox() && gridItem->isAnonymous()) {
        FrameBlockBox* blockBox = gridItem->asFrameBlockBox();
        for (Frame* c = blockBox->firstChild(); c; c = c->next()) {
            // If the entire sequence of child text runs contains only white
            // space,
            // it is instead not rendered.
            if (!(c->isFrameText() &&
                  c->asFrameText()->text()->containsOnlyWhitespace())) {
                return true;
            }
        }

        return false;
    }

    return true;
}

FrameGridBox::FrameGridBox(Node* node, ComputedStyle* cs)
    : FrameBlockBox(node, cs)
{
    computeStyleFlags();

    m_hasFixedStyleWidth = style()->width().isFixed();
    m_hasFixedStyleHeight = style()->height().isFixed();
}

void FrameGridBox::computeStyleFlags()
{
    FrameBlockBox::computeStyleFlags();
    m_hasFixedStyleWidth = style()->width().isFixed();
    m_hasFixedStyleHeight = style()->height().isFixed();
}

bool FrameGridBox::shouldLayout(LayoutContext& ctx,
                                LayoutWantToResolve resolveWhat,
                                FrameBox* containingBox)
{
    if (FrameBlockBox::shouldLayout(ctx, resolveWhat, containingBox)) {
        return true;
    }

    for (Frame* c = firstChild(); c; c = c->next()) {
        if (c->isGridItem() && c->needsLayout()) {
            return true;
        }
    }

    return false;
}

void FrameGridBox::layoutGrid(LayoutContext& ctx)
{
    GridFormattingContext gridFormattingContext(ctx, this, contentWidth());
    gridFormattingContext.computeColumnsAndRows();

    // Store layout result to provide comptuted style.
    m_gridTemplateColumns = gridFormattingContext.gridTemplateColumns();
    m_firstItem = gridFormattingContext.firstItem();
}

bool FrameGridBox::canStratchItem()
{
    if (isFlexItem()) {
        auto cb = containingBlock(this);
        if (cb->isFrameFlexibleBox()) {
            if (cb->asFrameFlexibleBox()->isColumnDirection()) {
                return cb->style()->flexWrap() ==
                           FlexWrapValue::NoWrapFlexWrapValue &&
                       cb->style()->alignItems() == StretchAlignItemValue;
            }
        }
    }

    JustifyContentValue justifyContent = style()->justifyContent();
    return justifyContent == JustifyContentValue::NormalJustifyContentValue ||
           justifyContent == JustifyContentValue::StretchJustifyContentValue;
}

// https://www.w3.org/TR/css-position-3/#inset-properties
// https://www.w3.org/TR/css-position-3/#staticpos-rect
LengthData FrameGridBox::insets()
{
    if (style()->position() == AbsolutePositionValue ||
        style()->position() == RelativePositionValue) {
        return style()->offset();
    }

    return LengthData();
}

const GCVector<GridTrack>& FrameGridBox::gridTemplateColumns() const
{
    return m_gridTemplateColumns;
}

} // namespace Starfish
