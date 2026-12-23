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

#include "StarfishConfig.h"
#include "core/dom/Node.h"
#include "core/layout/FrameTableColBox.h"
#include "core/layout/FrameTableBox.h"
#include "core/layout/FrameTableRowBox.h"
#include "core/layout/FrameTableSectionBox.h"
#include "core/modules/canvas/Canvas.h"

namespace Starfish {

void* CellStruct::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(CellStruct));
    bool& typeInited = GCDescriptorCache<CellStruct>::inited;
    GC_descr& descr = GCDescriptorCache<CellStruct>::descr;
    if (!typeInited) {
        GC_word obj_bitmap[GC_BITMAP_SIZE(CellStruct)] = { 0 };
        CellStruct::fillGCDescriptor(obj_bitmap);
        descr = GC_make_descriptor(obj_bitmap, GC_WORD_LEN(CellStruct));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

void* RowStruct::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(RowStruct));
    bool& typeInited = GCDescriptorCache<RowStruct>::inited;
    GC_descr& descr = GCDescriptorCache<RowStruct>::descr;
    if (!typeInited) {
        GC_word obj_bitmap[GC_BITMAP_SIZE(RowStruct)] = { 0 };
        RowStruct::fillGCDescriptor(obj_bitmap);
        descr = GC_make_descriptor(obj_bitmap, GC_WORD_LEN(RowStruct));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

RowStruct::RowStruct(FrameTableRowBox* tableRow)
    : m_tableRow(tableRow)
{
}

unsigned RowStruct::logicalColumnSize()
{
    if (lastCell()) {
        FrameTableCellBox* cell = lastCell()->cell();
        return cell->absoluteColumnIndex() + cell->updatedColspan();
    }
    return 0;
}

FrameTableCellBox* RowStruct::physicalCellAtLogicalColumn(size_t id)
{
    if (id < m_cells.size()) {
        if (m_cells[id]->cell()->absoluteColumnIndex() == id) {
            return m_cells[id]->cell();
        }
    }

    for (size_t i = id; i <= id; i--) {
        if (i < m_cells.size()) {
            FrameTableCellBox* cell = m_cells[i]->cell();
            if (cell->absoluteColumnIndex() <= id) {
                return cell;
            }
        }
    }

    // A cell does not exist at logical column `id`, when that cell's space
    // is occupied by a cell with rowspan.
    // e.g., given column id = 0
    //
    // | 0 |   |   |
    // |   +---+---+
    // |   | 1 | 2 |
    // +---+---+---+
    return nullptr;
}

FrameTableSectionBox::FrameTableSectionBox(Node* node, ComputedStyle* style)
    : FrameTableObjectBox(node, style)
{
}

void* FrameTableSectionBox::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(FrameTableSectionBox));
    bool& typeInited = GCDescriptorCache<FrameTableSectionBox>::inited;
    GC_descr& descr = GCDescriptorCache<FrameTableSectionBox>::descr;
    if (!typeInited) {
        GC_word obj_bitmap[GC_BITMAP_SIZE(FrameTableSectionBox)] = { 0 };
        FrameTableSectionBox::fillGCDescriptor(obj_bitmap);
        descr =
            GC_make_descriptor(obj_bitmap, GC_WORD_LEN(FrameTableSectionBox));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

LayoutRect FrameTableSectionBox::rowGroupArea()
{
    LayoutUnit hSpacing = tableBox()->usedHorizontalBorderSpacing();
    LayoutUnit vSpacing = tableBox()->usedVerticalBorderSpacing();
    LayoutUnit top =
        firstChild() ? firstChild()->asFrameBox()->y() : LayoutUnit();
    LayoutUnit bottom = std::max(top, height() - vSpacing);
    return LayoutRect(hSpacing, top,
                      std::max(LayoutUnit(), width() - hSpacing - hSpacing),
                      bottom - top);
}

void FrameTableSectionBox::paintBackgroundAndBorders(Canvas* canvas)
{
    FrameTableBox* table = tableBox();
    LayoutRect sectionArea = rowGroupArea();
    paintBoxShadows(canvas);
    for (auto& rowStruct : m_grid) {
        for (auto& cellStruct : rowStruct->cells()) {
            FrameTableCellBox* cell = cellStruct->cell();
            LayoutLocation cellOrigin(rowStruct->tableRow()->x() + cell->x(),
                                      rowStruct->tableRow()->y() + cell->y());
            // Column boxes are measured in the table's coordinates.
            LayoutLocation cellOriginInTable(x() + cellOrigin.x(),
                                             y() + cellOrigin.y());
            canvas->save();
            canvas->translate(cellOrigin.x(), cellOrigin.y());

            FrameTableColBox* col =
                table->columnAtAbsoluteColumnIndex(cell->absoluteColumnIndex());
            if (col) {
                if (col->parent()->isFrameTableColBox()) {
                    FrameTableColBox* colGroup =
                        col->parent()->asFrameTableColBox();
                    FrameBox fakeColGroup(colGroup->node(), colGroup->style());
                    paintPartBackgroundBehindCell(canvas, &fakeColGroup, cell,
                                                  table->columnArea(colGroup),
                                                  cellOriginInTable);
                }
                FrameBox fakeCol(col->node(), col->style());
                paintPartBackgroundBehindCell(canvas, &fakeCol, cell,
                                              table->columnArea(col),
                                              cellOriginInTable);
            }
            FrameBox fakeSection(node(), style());
            paintPartBackgroundBehindCell(canvas, &fakeSection, cell,
                                          sectionArea, cellOrigin);

            canvas->restore();
        }
    }
    paintInsetBoxShadows(canvas);
    // TODO : Below should be fixed when 'border-collpase:collapse' is
    // supported.
    paintBorders(canvas, m_frameRect);
    return;
}

void FrameTableSectionBox::collectCellWidthInfo(LayoutContext& ctx)
{
    // 0. We traverse the cells first to determine min/max cell size
    for (Frame* c = firstChild(); c; c = c->next()) {
        STARFISH_ASSERT(c->isFrameTableRowBox());
        c->asFrameTableRowBox()->collectCellWidthInfo(ctx);
    }

    // 1. get max logical column size
    size_t logicalColSize = 0;
    for (size_t i = 0; i < m_grid.size(); i++) {
        RowStruct* row = m_grid[i];
        unsigned colSize = row->logicalColumnSize();
        logicalColSize = std::max<size_t>(logicalColSize, colSize);
    }

    // 2. get min/max preferred column width for each column.
    m_columnWidths.clear();
    for (size_t i = 0; i < logicalColSize; i++) {
        ColSizeStruct* col = new ColSizeStruct();
        col->id = i;
        m_columnWidths.push_back(col);
    }

    for (auto& rowStruct : m_grid) {
        for (auto& cellStruct : rowStruct->cells()) {
            FrameTableCellBox* cell = cellStruct->cell();
            size_t index = cell->absoluteColumnIndex();
            STARFISH_ASSERT(index < m_columnWidths.size());
            ColSizeStruct* col = m_columnWidths[index];

            if (cell->updatedColspan() == 1) {
                col->minCellWidth =
                    std::max(col->minCellWidth, cell->minCellWidth());
                col->maxCellWidth =
                    std::max(col->maxCellWidth, cell->maxCellWidth());
                Length width = cell->style()->width();
                if (width.isDefinite(false)) {
                    LayoutUnit unused;
                    LayoutUnit w = cell->borderBoxWidthAfterApplyingBoxSizing(
                        width.specifiedValue(unused, this));
                    col->maxSpecifiedWidth =
                        std::max(col->maxSpecifiedWidth, w);
                } else if (width.isPercent()) {
                    col->maxPercentageWidth =
                        std::max(col->maxPercentageWidth,
                                 (double)cell->style()->width().percent());
                }
            }

            col->isNullCell = false;
        }
    }
}

void FrameTableSectionBox::calAbsoluteColumnIndicesForCells()
{
    // 1. Set to normal indices
    for (auto& rowStruct : grid()) {
        size_t colId = 0;
        for (auto& cellStruct : rowStruct->cells()) {
            FrameTableCellBox* cell = cellStruct->cell();
            cell->setAbsoluteColumnIndex(colId);
            colId++;
        }
    }

    // 2. Cal indices
    size_t rowId = 0;
    for (auto& rowStruct : grid()) {
        FrameTableRowBox* row = rowStruct->tableRow();

        for (auto& cellStruct : rowStruct->cells()) {
            FrameTableCellBox* cell = cellStruct->cell();
            if (cell->updatedColspan() > 1) {
                calAbsoluteColumnIndicesForCellsAffectedByColspan(cell, rowId);
            }
            if (cell->updatedRowspan() > 1) {
                calAbsoluteColumnIndicesForCellsAffectedByRowspan(cell, rowId);
            }
        }
        rowId++;
    }
}

void FrameTableSectionBox::calAbsoluteColumnIndicesForCellsAffectedByColspan(
    FrameTableCellBox* cell, size_t rowId)
{
    size_t shiftCellBy = cell->updatedColspan() - 1;
    size_t colId = cell->absoluteColumnIndex();
    RowStruct* rowStruct = grid()[rowId];
    for (size_t i = 0; i < rowStruct->cells().size(); i++) {
        CellStruct* cellStruct = rowStruct->cells()[i];
        FrameTableCellBox* curCell = cellStruct->cell();

        if (curCell->absoluteColumnIndex() > colId) {
            curCell->setAbsoluteColumnIndex(curCell->absoluteColumnIndex() +
                                            shiftCellBy);
        }
    }
}

void FrameTableSectionBox::calAbsoluteColumnIndicesForCellsAffectedByRowspan(
    FrameTableCellBox* cell, size_t rowId)
{
    size_t rowEnd = rowId + cell->updatedRowspan();
    size_t colId = cell->absoluteColumnIndex();
    for (size_t curRowId = rowId + 1; curRowId < rowEnd; curRowId++) {
        if (curRowId < grid().size()) {
            RowStruct* rowStruct = grid()[curRowId];

            for (size_t i = 0; i < rowStruct->cells().size(); i++) {
                CellStruct* cellStruct = rowStruct->cells()[i];
                FrameTableCellBox* curCell = cellStruct->cell();

                if (curCell->absoluteColumnIndex() >= colId) {
                    curCell->setAbsoluteColumnIndex(
                        curCell->absoluteColumnIndex() +
                        cell->updatedColspan());
                }
            }
        }
    }
}

void FrameTableSectionBox::calCellWidthsWithColspans()
{
    LayoutUnit borderSpacing = tableBox()->usedHorizontalBorderSpacing();

    for (auto& rowStruct : grid()) {
        for (auto& cellStruct : rowStruct->cells()) {
            FrameTableCellBox* cell = cellStruct->cell();

            if (cell->updatedColspan() > 1) {
                LayoutUnit maxCellWidth = 0;
                LayoutUnit minCellWidth = 0;

                size_t colId = cell->absoluteColumnIndex();
                for (size_t i = colId; i < colId + cell->updatedColspan();
                     i++) {
                    STARFISH_ASSERT(i < tableBox()->columnWidths().size());
                    if (tableBox()->columnWidths()[i]->hasSpecifiedWidth()) {
                        maxCellWidth +=
                            tableBox()->columnWidths()[i]->maxSpecifiedWidth;
                    } else {
                        maxCellWidth +=
                            tableBox()->columnWidths()[i]->maxCellWidth;
                    }

                    minCellWidth += tableBox()->columnWidths()[i]->minCellWidth;

                    if (i < colId + cell->updatedColspan() - 1) {
                        maxCellWidth += borderSpacing;
                        minCellWidth += borderSpacing;
                    }
                }

                cell->setMaxCellWidth(
                    std::max(cell->maxCellWidth(), maxCellWidth));
                cell->setMinCellWidth(
                    std::max(cell->minCellWidth(), minCellWidth));
            }
        }
    }
}

void FrameTableSectionBox::calCellHeightsWithRowspans()
{
    size_t rowId = 0;
    for (auto& rowStruct : grid()) {
        size_t colId = 0;
        for (auto& cellStruct : rowStruct->cells()) {
            FrameTableCellBox* cell = cellStruct->cell();

            // increase the height of the cell if the cell's height
            // is smaller than the row's height
            if (cell->updatedRowspan() > 1) {
                LayoutUnit cellHeight =
                    calCellHeightWithRowspan(cell, rowId, colId);
                cell->updateHeight(std::max(cell->height(), cellHeight));
            }

            colId++;
        }
        rowId++;
    }
}

LayoutUnit FrameTableSectionBox::calCellHeightWithRowspan(
    FrameTableCellBox* cell, size_t rowId, size_t colId)
{
    LayoutUnit borderSpacing = tableBox()->usedVerticalBorderSpacing();

    LayoutUnit cellHeight = 0;
    size_t rowspan = cell->updatedRowspan();
    size_t rowEnd = rowId + rowspan;
    for (size_t curRowId = rowId; curRowId < rowEnd; curRowId++) {
        if (curRowId < grid().size()) {
            RowStruct* rowStruct = grid()[curRowId];

            cellHeight += rowStruct->tableRow()->height();
            if (curRowId < rowEnd - 1) {
                cellHeight += borderSpacing;
            }
        }
    }

    return cellHeight;
}

void FrameTableSectionBox::layoutWidth(LayoutContext& ctx)
{
    LayoutUnit maxRowWidth = 0;

    // There are no child nodes
    if (!firstChild()) {
        LayoutUnit borderSpacing = tableBox()->usedHorizontalBorderSpacing();
        maxRowWidth += borderSpacing * 2;
    } else {
        for (Frame* c = firstChild(); c; c = c->next()) {
            STARFISH_ASSERT(c->isFrameTableRowBox());
            c->asFrameTableRowBox()->layoutWidth(ctx);
            maxRowWidth = std::max(maxRowWidth, c->asFrameBox()->width());
        }
    }

    // The width of all rows should be the same, so ideally, the maxWidth
    // should be the same as the width of any row.
    updateWidth(maxRowWidth);
}

void FrameTableSectionBox::layoutHeight(LayoutContext& ctx)
{
    LayoutUnit ySoFar = 0;
    LayoutUnit borderSpacing = tableBox()->usedVerticalBorderSpacing();

    if (tableBox()->firstSectionBoxInVisualOrder() == this) {
        ySoFar += borderSpacing;
    }

    for (Frame* c = firstChild(); c; c = c->next()) {
        STARFISH_ASSERT(c->isFrameTableRowBox());
        c->asFrameBox()->setY(ySoFar);
        c->asFrameTableRowBox()->layoutHeight(ctx);
        ySoFar += c->asFrameBox()->height();
        ySoFar += borderSpacing;
    }

    calCellHeightsWithRowspans();

    // A cell's height can be greater than the row's height when the cell
    // has rowspan > 1. This results from not considering the cell's height
    // when the row's height is calculated. In this case, table section's
    // height is increased to include oversized cells, not row's height.
    //
    // Blink does not increase the row's height, while Firefox does.
    // We follow how Blink does (although what Firefox does looks correct)
    std::vector<LayoutUnit> sumOfCellHeightsSoFar(
        tableBox()->columnWidths().size(), 0);
    if (tableBox()->firstSectionBoxInVisualOrder() == this) {
        for (size_t i = 0; i < sumOfCellHeightsSoFar.size(); i++) {
            sumOfCellHeightsSoFar[i] += borderSpacing;
        }
    }

    // Traverse each column top to bottom, and calculate the sum of cell's
    // height
    for (size_t colId = 0; colId < sumOfCellHeightsSoFar.size(); colId++) {
        size_t rowId = 0;
        for (auto& rowStruct : grid()) {
            FrameTableCellBox* cell =
                rowStruct->physicalCellAtLogicalColumn(colId);

            if (cell && cell->absoluteColumnIndex() == colId) {
                sumOfCellHeightsSoFar[colId] += cell->height();

                if (rowId < grid().size()) {
                    sumOfCellHeightsSoFar[colId] += borderSpacing;
                }
            }

            rowId++;
        }
    }

    LayoutUnit maxSumOfCellHeights = 0;
    for (auto& sumOfCellHeight : sumOfCellHeightsSoFar) {
        maxSumOfCellHeights = std::max(maxSumOfCellHeights, sumOfCellHeight);
    }

    updateHeight(std::max(ySoFar, maxSumOfCellHeights));
}

void FrameTableSectionBox::increaseRowHeightBy(LayoutUnit rowHeightOffset)
{
    LayoutUnit extraHeight = 0;
    LayoutUnit heightIncreasedBy = 0;
    for (Frame* c = firstChild(); c; c = c->next()) {
        STARFISH_ASSERT(c->isFrameTableRowBox());
        FrameTableRowBox* row = c->asFrameTableRowBox();
        row->setY(row->y() + heightIncreasedBy);
        LayoutUnit heightBefore = row->height();
        c->asFrameTableRowBox()->increaseCellHeightBy(rowHeightOffset);
        LayoutUnit heightAfter = row->height();
        heightIncreasedBy = heightAfter - heightBefore;
        extraHeight += heightIncreasedBy;
    }
    updateHeight(height() + extraHeight);
    calCellHeightsWithRowspans();
}

void FrameTableSectionBox::applyVerticalAlign(LayoutContext& ctx)
{
    for (Frame* c = firstChild(); c; c = c->next()) {
        STARFISH_ASSERT(c->isFrameTableRowBox());
        c->asFrameTableRowBox()->applyVerticalAlign(ctx);
    }
}

void FrameTableSectionBox::layoutAbsolutePositionedBoxes(LayoutContext& ctx)
{
    for (Frame* row = firstChild(); row; row = row->next()) {
        for (Frame* cell = row->firstChild(); cell; cell = cell->next()) {
            ctx.layoutRegisteredAbsolutePositionedBoxes(
                cell->asFrameTableCellBox());
        }
        ctx.layoutRegisteredAbsolutePositionedBoxes(row->asFrameTableRowBox());
        row->clearContentWidthDamaged();
        row->clearContentHeightDamaged();
    }
    ctx.layoutRegisteredAbsolutePositionedBoxes(this);
    clearContentWidthDamaged();
    clearContentHeightDamaged();
}

void FrameTableSectionBox::layout(LayoutContext& ctx,
                                  Frame::LayoutWantToResolve resolveWhat)
{
    // This method should not be called, as table uses its own layout algorithm
    STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
}
} // namespace Starfish
