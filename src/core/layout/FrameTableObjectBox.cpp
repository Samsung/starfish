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
#include "core/style/Style.h"
#include "core/style/ComputedStyle.h"
#include "core/dom/Node.h"
#include "core/layout/FrameTableObjectBox.h"
#include "core/layout/FrameTableCellBox.h"
#include "core/modules/canvas/Canvas.h"

namespace Starfish {

void* FrameTableObjectBox::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(FrameTableObjectBox));
    bool& typeInited = GCDescriptorCache<FrameTableObjectBox>::inited;
    GC_descr& descr = GCDescriptorCache<FrameTableObjectBox>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(FrameTableObjectBox)] = { 0 };
        FrameTableObjectBox::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(FrameTableObjectBox));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

FrameTableObjectBox::FrameTableObjectBox(Node* node, ComputedStyle* style)
    : FrameBlockBox(node, style)
{
}

void FrameTableObjectBox::paintPartBackgroundBehindCell(
    Canvas* canvas, FrameBox* part, FrameTableCellBox* cell,
    const LayoutRect& area, const LayoutLocation& cellOrigin)
{
    // A row, row group, column or column group background is positioned
    // against the box of that part, and shows only behind the part's cells.
    // https://drafts.csswg.org/css-tables-3/#drawing-cell-backgrounds
    LayoutUnit x = area.x() - cellOrigin.x();
    LayoutUnit y = area.y() - cellOrigin.y();
    canvas->save();
    canvas->translate(x, y);
    part->setX(x);
    part->setY(y);
    part->setWidth(area.width());
    part->setHeight(area.height());
    // The part box is placed in the cell's coordinates, so a fixed background
    // resolves its viewport offset through the cell.
    part->setLayoutParent(cell);
    // A spanning cell paints beyond its originating row or column. Keep
    // the part as the positioning area and paint the cell in part coordinates.
    Unit::Rect cellArea(-x.toFloat(), -y.toFloat(), cell->width().toFloat(),
                        cell->height().toFloat());
    paintBackground(canvas, part, nullptr, &cellArea);
    canvas->restore();
}
} // namespace Starfish
