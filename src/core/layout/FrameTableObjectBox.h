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

#ifndef __StarfishFrameTableObjectBox__
#define __StarfishFrameTableObjectBox__

#include "core/layout/FrameBlockBox.h"

namespace Starfish {

class FrameTableCellBox;

// FrameTableObjectBox is an abstract class where
// common table-related methods are implemented

class FrameTableObjectBox : public FrameBlockBox {
public:
    FrameTableObjectBox(Node* node, ComputedStyle* style);
    virtual bool isFrameTableObjectBox() override
    {
        return true;
    }

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

    virtual bool isInternalTableBox()
    {
        return false;
    }

    // The table sizes its parts itself. A new size is marked, so that boxes
    // whose containing block is the part are laid out again.
    void updateWidth(LayoutUnit newWidth)
    {
        if (width() != newWidth) {
            setWidth(newWidth);
            markContentWidthDamaged();
        }
    }

    void updateHeight(LayoutUnit newHeight)
    {
        if (height() != newHeight) {
            setHeight(newHeight);
            markContentHeightDamaged();
        }
    }

protected:
    // Paints the background of the table part |part| behind |cell|, with the
    // canvas at the cell's origin. |area| is the part's box and |cellOrigin|
    // the cell's position, both in the same coordinates.
    static void paintPartBackgroundBehindCell(Canvas* canvas, FrameBox* part,
                                              FrameTableCellBox* cell,
                                              const LayoutRect& area,
                                              const LayoutLocation& cellOrigin);

    static inline void fillGCDescriptor(GC_word* desc)
    {
        FrameBlockBox::fillGCDescriptor(desc);
    }
};
} // namespace Starfish

#endif
