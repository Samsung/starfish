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

#ifndef __StarfishRenderResult__
#define __StarfishRenderResult__

#include <SkMatrix.h>
#include "core/layout/LayoutUtil.h"

namespace Starfish {

class CanvasSurface;
class GraphicsBufferHolder;
class FrameBox;
class Node;
class ComputedStyle;

struct RenderInfo {
    void* updatedBufferAddress;
    size_t bufferStride;
    RenderInfo()
        : updatedBufferAddress(nullptr)
        , bufferStride(0)
    {
    }
};

struct RenderResult {
    bool didPaintingOrCompositing;
    LayoutRect updateRect;
    LayoutRect computedRepaintRect;
};

struct PrevDrawnStackingContextInfo {
    PrevDrawnStackingContextInfo()
    {
        needsGraphicsBuffer = hasThisLayerThisTime = isEqualsWithPrevDrawing =
            isVisibleBefore = backgroundDrawnByCompositor = false;
        graphicsBufferHolder = nullptr;
        maskSurface = nullptr;
        maskStyle = nullptr;
        maskResourceSignature = 0;
        graphicsLayerOwner = nullptr;
        opacity = 1;
        transformMatrix = SkMatrix::I();
        additionalPixelRatio = 1;
    }

    // flags for RepaintRegionTracker
    bool isEqualsWithPrevDrawing;
    bool hasThisLayerThisTime;
    bool needsGraphicsBuffer;
    bool isVisibleBefore;
    bool backgroundDrawnByCompositor;

    LayoutRect screenExtent;
    Node* graphicsLayerOwner;
    LayoutRect extentOnGraphicsLayer;

    SkMatrix transformMatrix;
    float opacity;
    GraphicsBufferHolder* graphicsBufferHolder;
    CanvasSurface* maskSurface;
    ComputedStyle* maskStyle;
    size_t maskResourceSignature;
    LayoutRect graphicsBufferVisibleRect;
    float additionalPixelRatio;
};

typedef GCUnorderedMap<Node*, PrevDrawnStackingContextInfo>
    PrevDrawnStackingContextInfoMap;

// Carries a stacking context's composed visibleRect across a full
// stacking-context re-establish (a frame-tree rebuild replaces every
// FrameBox, so the whole SC tree is recreated). Collected per node while
// the old tree is torn down, restored onto the freshly created context in
// the following properties pass when the owner's geometry is unchanged and
// the old context was not marked dirty by the mutation. Lives only within
// that one rendering pass.
struct PrevStackingContextVisibleRect {
    LayoutRect ownerFrameRect;
    LayoutRect visibleRect;
    LayoutRect visibleRectContentOnly;
    bool wasGraphicsBuffer{ false };
    // Set when a mutation reached the node between the rebuild and the
    // teardown (Frame::markAncestorStackingContextVisibleRectDirty): the old
    // context missed that mark, so its rect is not carried over.
    bool outdated{ false };
};

// Plain std map: entries live only until the next properties pass (outdated
// marks from the preceding mutations, then the SC tree teardown, consumed by
// that pass), and the Node keys are only compared, never dereferenced.
typedef std::unordered_map<Node*, PrevStackingContextVisibleRect>
    PrevStackingContextVisibleRectMap;

typedef std::unordered_map<Node*, LayoutRect> RepaintRegion;

class RepaintRegionTrackerContext {
    friend class RepaintRegionTracker;

public:
    void clear()
    {
        std::unordered_map<const void*, LayoutRect>().swap(
            m_visibleRectOfFrameRectIsOverflowedBoxes);
    }

protected:
    // Keyed by the FrameBox, and also by its node (element or pseudo-element)
    // for a box the node owns outright -- see overflowedBoxNodeKey() in
    // RepaintRegionTracker.cpp. A style change can rebuild a subtree's
    // frames, and the next frame must still find what the old box painted
    // outside its rect (a box-shadow, an outline) to erase it; the FrameBox*
    // key dies with the old box, the node survives the rebuild.
    std::unordered_map<const void*, LayoutRect>
        m_visibleRectOfFrameRectIsOverflowedBoxes;
};
} // namespace Starfish

#endif
