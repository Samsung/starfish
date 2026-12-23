/*
 * Copyright (c) 2016-present Samsung Electronics Co., Ltd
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

#include "core/layout/StackingContext.h"
#include "core/layout/PaintPassMemo.h"

#include "Starfish.h"
#include "core/dom/Node.h"
#include "core/dom/Document.h"
#include "core/dom/HTMLBodyElement.h"
#include "core/dom/HTMLIFrameElement.h"
#include "core/dom/HTMLHtmlElement.h"
#include "core/dom/Scrolling.h"
#include "core/dom/svg/SVGElement.h"
#include "core/animation/AnimationTask.h"
#include "core/animation/AnimationExecutor.h"
#include "core/style/FilterFunctions.h"
#include "core/layout/FrameBox.h"
#include "core/layout/FrameBlockBox.h"
#include "core/layout/FrameDocument.h"
#include "core/layout/FrameReplaced.h"
#include "core/layout/ComputeOverflow.h"
#include "core/page/BrowsingContext.h"
#include "core/modules/canvas/Canvas.h"
#include "core/modules/canvas/Compositor.h"
#include "core/page/Window.h"
#include "core/page/WebView.h"
#include "core/modules/renderer/Renderer.h"
#include "core/modules/canvas/ShadowBlur.h"
#include "core/modules/canvas/image/BufferedNativeImageData.h"
#include "core/style/CSSGradientValue.h"
#include "core/style/GradientData.h"
#include "core/modules/canvas/NativeGradient.h"
#include "platform/loader/ImageResource.h"

namespace Starfish {

inline void computeBufferSizeFromVisibleRect(LayoutUnit minX, LayoutUnit minY,
                                             LayoutUnit maxX, LayoutUnit maxY,
                                             size_t& bufferWidth,
                                             size_t& bufferHeight)
{
    // Bounds come from a rect snapped to whole pixels
    // (snapVisibleRectToPixels), so the size is integral.
    bufferWidth = (maxX - minX).round();
    bufferHeight = (maxY - minY).round();
}

struct StackingContext::ComputeStackingContextContext {
    bool needsToAllocateGraphicsBufferForFixedElement;
    bool seenPositionFixed;
    // Only tracked while needsToAllocateGraphicsBufferForFixedElement is
    // set: a context was composited for a reason other than that.
    bool seenLayerCompositedOnItsOwn;
    // True while visiting the subtree of a context whose screen extent was
    // recomputed this pass; every context below it recomputes as well.
    bool ancestorScreenExtentDirty;
    std::unordered_map<StackingContext*, LayoutRect> clippedExtentPerLayer;
    // Screen extents of the overflow-clipping ancestors met while clipping
    // layers. Every layer under the same clipping box walks up through it,
    // and each computeScreenExtent() is itself a walk to the root.
    std::unordered_map<FrameBox*, LayoutRect> clipBoxExtents;
    std::vector<StackingContext*> compositedLayers;
    std::set<Document*> compositedDocuments;
    std::vector<StackingContext*> documentOwners;
    StackingContext* rootLayer;

    ComputeStackingContextContext(StackingContext* rootLayer)
        : rootLayer(rootLayer)
    {
        seenPositionFixed = false;
        seenLayerCompositedOnItsOwn = false;
        needsToAllocateGraphicsBufferForFixedElement = false;
        ancestorScreenExtentDirty = false;
    }

    // Only asked for contexts already visited this pass (self, a composited
    // ancestor, an earlier composited layer), whose extent is settled.
    LayoutRect screenExtentPerLayer(StackingContext* c)
    {
        STARFISH_ASSERT(c->m_screenExtentValid);
        return c->m_screenExtent;
    }

    // screenExtent after overflow applies
    LayoutRect clippedScreenExtentPerLayer(StackingContext* c)
    {
        STARFISH_ASSERT(c != nullptr);

        {
            auto iter = clippedExtentPerLayer.find(c);
            if (iter != clippedExtentPerLayer.end()) {
                return iter->second;
            }
        }

        LayoutRect rt = screenExtentPerLayer(c);

        if (c->owner()->style()->position() == FixedPositionValue ||
            c->isIFrameStackingContext()) {
            return rt;
        }

        Frame* f = c->owner()->layoutParent();

        while (f != nullptr) {
            if (f->isFrameBox() && f->asFrameBox()->stackingContext() &&
                f->asFrameBox()->stackingContext()->isIFrameStackingContext()) {
                break;
            }

            // An overflow: clip box that lets content past its box bounds
            // nothing here: the extent may only be too large.
            if (f->shouldApplyOverflow() &&
                f->asFrameBox()->overflowClipIsWithinBox()) {
                FrameBox* clipBox = f->asFrameBox();
                auto cached = clipBoxExtents.find(clipBox);
                if (cached == clipBoxExtents.end()) {
                    cached = clipBoxExtents
                                 .insert(std::make_pair(
                                     clipBox, clipBox->computeScreenExtent()))
                                 .first;
                }
                rt = LayoutRect::overlappedRect(cached->second, rt);

                if (rt.isEmpty() ||
                    f->style()->position() == FixedPositionValue) {
                    break;
                }
            }
            f = f->layoutParent();
        }

        clippedExtentPerLayer.insert(std::make_pair(c, rt));
        return rt;
    }

    void pushCompositedLayer(StackingContext* c)
    {
        STARFISH_ASSERT(c != nullptr);
        STARFISH_ASSERT(!isCompositedLayer(c));

        if (seenPositionFixed &&
            !needsToAllocateGraphicsBufferForFixedElement) {
            throw RecomputeStackContextReason::PositionFixed;
        }
        compositedLayers.push_back(c);
        compositedDocuments.insert(c->m_owner->node()->document());
    }

    bool isCompositedLayer(StackingContext* c, size_t* idx = nullptr)
    {
        STARFISH_ASSERT(c != nullptr);
        for (size_t i = 0; i < compositedLayers.size(); i++) {
            if (compositedLayers.at(i) == c) {
                if (idx) {
                    *idx = i;
                }
                return true;
            }
        }
        return false;
    }

    bool seenCompositedLayer()
    {
        return compositedLayers.size();
    }
};

// Whether the compositor's filter passes read neighbouring pixels of the
// layer (blur(), drop-shadow(); the SVG filter path too), so its buffer has
// to be one image. Color functions go pixel by pixel, tiles and all.
static bool filterNeedsWholeImage(StackingContext* sc)
{
    auto style = sc->owner()->style();
    if (style->hasFilter() && !style->filter()->isColorOnly()) {
        return true;
    }
    for (auto ancestor : sc->ancestorsThatHasFilters()) {
        if (!ancestor->owner()->style()->filter()->isColorOnly()) {
            return true;
        }
    }
    return false;
}

// rect grown by where the compositor's filter passes paint around it: the
// layer's functions, then those of each filtered ancestor.
static LayoutRect withCompositedFilterInk(StackingContext* sc, LayoutRect rect)
{
    if (!sc->hasFilterEffect()) {
        return rect;
    }
    if (sc->owner()->style()->hasAvailableFilter()) {
        rect = sc->owner()->style()->filter()->inkRect(rect);
    }
    for (auto ancestor : sc->ancestorsThatHasFilters()) {
        rect = ancestor->owner()->style()->filter()->inkRect(rect);
    }
    return rect;
}

// color as the compositor's filter on sc makes a plain fill of it: the
// layer's functions, then those of each filtered ancestor.
// shortcut: under an ancestor's filter the fill and the layer are filtered
// apart, so a blur() leaves the fill's edges sharp and a function that
// changes alpha or clamps (FilterFunctions::filtersLayersApart) lets the
// fill show through translucent content; paint the fill in the buffer there
// too, at the cost of repainting on scroll, if that shows.
static Unit::Color filteredFillColor(StackingContext* sc, Unit::Color color)
{
    if (sc->owner()->style()->hasAvailableFilter()) {
        color = sc->owner()->style()->filter()->filterColor(color);
    }
    for (auto ancestor : sc->ancestorsThatHasFilters()) {
        color = ancestor->owner()->style()->filter()->filterColor(color);
    }
    return color;
}

static bool canSplitBuffer(StackingContext* sc)
{
    bool canSplitGraphicsBufferCond = true;
    if (filterNeedsWholeImage(sc) || sc->owner()->isFrameSVGSVGBox()) {
        canSplitGraphicsBufferCond = false;
    } else {
        sc->owner()->iterateChildFrameBox([&](FrameBox* fb) {
            if (fb->stackingContext() &&
                fb->stackingContext()->needsGraphicsBuffer()) {
                return false;
            }

            if (fb->isFrameSVGBox()) {
                auto filterElement =
                    fb->node()->asSVGElement()->filterElement();
                if (filterElement) {
                    canSplitGraphicsBufferCond = false;
                    return false;
                }
            }

            return true;
        });
    }

    return canSplitGraphicsBufferCond;
}

// The fewest tiles of at most tileSize that cover length, as counting them
// up one by one finds it; a layer can be millions of tiles across.
static size_t tileCountFor(float length, size_t tileSize)
{
    if (!std::isfinite(length) || !(length > tileSize)) {
        return 1;
    }
    double estimate = std::ceil((double)length / (double)tileSize);
    size_t count = estimate > 1 ? (size_t)estimate : 1;
    while (count > 1 && !(length / (count - 1) > tileSize)) {
        count--;
    }
    while (length / count > tileSize) {
        count++;
    }
    return count;
}

GraphicsBufferHolder::GraphicsBufferHolder(size_t bufferWidth,
                                           size_t bufferHeight,
                                           size_t screenWidth,
                                           size_t screenHeight,
                                           StackingContext* sc)
    : m_bufferWidth(bufferWidth)
    , m_bufferHeight(bufferHeight)
    , m_tileDataWidth(bufferWidth)
    , m_tileDataHeight(bufferHeight)
    , m_horizontalTileCount(1)
    , m_verticalTileCount(1)
    , m_additionalPixelRatio(sc->additionalPixelRatio())
    , m_wholeImage(filterNeedsWholeImage(sc))
{
    bool canSplitGraphicsBufferCond = canSplitBuffer(sc);

    LayoutRect screenRect(0, 0, screenWidth, screenHeight);
    // if buffer is smaller than screen && whole content will be shown on
    // screen
    // we don't need to divide buffer
    if (screenRect.containsInVisual(sc->screenExtent()) &&
        bufferWidth <= screenWidth && bufferHeight <= screenHeight) {
        canSplitGraphicsBufferCond = false;
    }

    // Tiling only pays off for layers that actually scroll. A layer that won't
    // scroll gains nothing from being split and only multiplies draw calls, so
    // keep it as a single surface as long as it still fits in one GL texture.
    // A filter gives an element of any size a layer, a whole page body even,
    // so one larger than the screen keeps tiles for only what is shown.
    bool filteredBeyondScreen =
        sc->owner()->style()->hasAvailableFilter() &&
        (bufferWidth > screenWidth || bufferHeight > screenHeight);
    if (canSplitGraphicsBufferCond && !sc->inScrollWithGraphicsBufferActive() &&
        !filteredBeyondScreen) {
        uint32_t maxTextureSize =
            Compositor::maximumTextureSize(sc->owner()->document()->webView());
        float effectiveWidth = bufferWidth * m_additionalPixelRatio;
        float effectiveHeight = bufferHeight * m_additionalPixelRatio;
        if (effectiveWidth <= maxTextureSize &&
            effectiveHeight <= maxTextureSize) {
            canSplitGraphicsBufferCond = false;
        }
    }

    // FIXME non-integer pixel ratio makes glitch between tiles
    if (m_additionalPixelRatio != 1) {
        canSplitGraphicsBufferCond = false;
    }

    if (!canSplitGraphicsBufferCond) {
        m_tileDataWidth = ceil(bufferWidth * m_additionalPixelRatio);
        m_horizontalTileCount = 1;
        m_tileDataHeight = ceil(bufferHeight * m_additionalPixelRatio);
        m_verticalTileCount = 1;
    } else {
        size_t tileSize =
            ceil(CanvasSurface::g_canvasSurfaceTileSize /
                 sc->owner()->node()->webView()->screenInfo().devicePixelRatio);

        float effectiveWidth = bufferWidth * m_additionalPixelRatio;
        float effectiveHeight = bufferHeight * m_additionalPixelRatio;

        size_t wTextureCount = tileCountFor(effectiveWidth, tileSize);
        m_tileDataWidth = ceil(effectiveWidth / (float)wTextureCount);
        m_horizontalTileCount = wTextureCount;

        size_t hTextureCount = tileCountFor(effectiveHeight, tileSize);
        m_tileDataHeight = ceil(effectiveHeight / (float)hTextureCount);
        m_verticalTileCount = hTextureCount;
    }
}

size_t GraphicsBufferHolder::lowerBoundOfTile(size_t tileIndex) const
{
    size_t lo = 0;
    size_t hi = m_surfaces.size();
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (m_surfaces[mid].tileIndex < tileIndex) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo;
}

Optional<CanvasSurface*> GraphicsBufferHolder::surfaceAt(size_t tileIndex) const
{
    size_t i = lowerBoundOfTile(tileIndex);
    if (i < m_surfaces.size() && m_surfaces[i].tileIndex == tileIndex) {
        return m_surfaces[i].surface;
    }
    return NullOption;
}

void GraphicsBufferHolder::setSurfaceAt(size_t tileIndex,
                                        CanvasSurface* surface)
{
    size_t i = lowerBoundOfTile(tileIndex);
    if (i < m_surfaces.size() && m_surfaces[i].tileIndex == tileIndex) {
        m_surfaces[i].surface = surface;
    } else {
        m_surfaces.insert(i, TileSurface{ tileIndex, surface });
    }
}

void GraphicsBufferHolder::detachSurfaceAt(size_t tileIndex)
{
    size_t i = lowerBoundOfTile(tileIndex);
    if (i < m_surfaces.size() && m_surfaces[i].tileIndex == tileIndex) {
        m_surfaces[i].surface->detachNativeBuffer();
        m_surfaces.erase(i);
    }
}

void GraphicsBufferHolder::flushSurfaces()
{
    for (size_t i = 0; i < m_surfaces.size(); i++) {
        m_surfaces[i].surface->detachNativeBuffer();
    }
    m_surfaces.clear();
}

void GraphicsBufferHolder::detachNativeBuffers()
{
    flushSurfaces();

    m_tileDataWidth = 0;
    m_tileDataHeight = 0;
    m_horizontalTileCount = 0;
    m_verticalTileCount = 0;
}

void* GraphicsBufferHolder::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(GraphicsBufferHolder));
    bool& typeInited = GCDescriptorCache<GraphicsBufferHolder>::inited;
    GC_descr& descr = GCDescriptorCache<GraphicsBufferHolder>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(GraphicsBufferHolder)] = { 0 };
        GraphicsBufferHolder::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(GraphicsBufferHolder));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

StackingContextRareData::StackingContextRareData()
    : m_visibleRect(0, 0, 0, 0)
    , m_additionalPixelRatio(1)
    , m_graphicsBufferHolder(nullptr)
    , m_maskSurface(nullptr)
    , m_maskStyle(nullptr)
    , m_maskResourceSignature(0)
    , m_matrix(SkMatrix::I())
{
}

void* StackingContextRareData::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(StackingContextRareData));
    bool& typeInited = GCDescriptorCache<StackingContextRareData>::inited;
    GC_descr& descr = GCDescriptorCache<StackingContextRareData>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(StackingContextRareData)] = { 0 };
        StackingContextRareData::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(StackingContextRareData));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

StackingContext::StackingContext(FrameBox* owner, StackingContext* parent)
    : m_needsGraphicsBuffer(false)
    , m_hasNon2DRectTransform(false)
    , m_isVisibleRectComputedForNonGraphicsLayer(false)
    , m_hasFilterEffect(false)
    , m_needsGraphicsBufferReason(
          NeedsGraphicsLayerReason::NeedsGraphicsLayerReasonNone)
    , m_owner(owner)
    , m_parent(parent)
    , m_rareData(nullptr)
{
    if (m_parent) {
        int32_t num = zIndex();
        auto iter = m_parent->m_childContexts.rbegin();
        size_t idx = m_parent->m_childContexts.size();
        StackingContextChild* target = nullptr;
        while (iter != m_parent->m_childContexts.rend()) {
            StackingContextChild* child = *iter;

            if (child->at(0)->zIndex() == num) {
                target = child;
                break;
            } else if (child->at(0)->zIndex() < num) {
                target = new StackingContextChild();
                m_parent->m_childContexts.insert(idx, target);
                break;
            }

            idx--;
            iter++;
        }
        if (!target) {
            target = new StackingContextChild();
            m_parent->m_childContexts.insert(m_parent->m_childContexts.begin(),
                                             target);
        }
        target->push_back(this);

        StackingContext* ancestor = m_parent;
        while (ancestor) {
            if (ancestor->owner()->style()->hasAvailableFilter()) {
                ancestorsThatHasFilters().push_back(ancestor);
            }
            ancestor = ancestor->parent();
        }
    }
}

void* StackingContext::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(StackingContext));
    bool& typeInited = GCDescriptorCache<StackingContext>::inited;
    GC_descr& descr = GCDescriptorCache<StackingContext>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(StackingContext)] = { 0 };
        StackingContext::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(StackingContext));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

StackingContextRareData* StackingContext::ensureRareData()
{
    if (!m_rareData) {
        m_rareData = new StackingContextRareData();
    }
    return m_rareData;
}

int32_t StackingContext::zIndex()
{
    if (m_owner->isPositioned() ||
        (m_owner->isFlexItem() && m_owner->isSpecifiedZIndex())) {
        return m_owner->style()->zIndex();
    } else {
        return 0;
    }
}

void StackingContext::clearGraphicsBuffer()
{
    if (m_rareData && m_rareData->m_graphicsBufferHolder) {
        m_rareData->m_graphicsBufferHolder->detachNativeBuffers();
        m_rareData->m_graphicsBufferHolder = nullptr;
    }
}

static bool ownerHasFixedBackgroundAttachment(FrameBox* owner)
{
    ComputedStyle* style = owner->style();
    uint32_t layerCount = style->backgroundLayerSize();
    for (uint32_t i = 0; i < layerCount; i++) {
        if (style->backgroundAttachment(i) == FixedBackgroundAttachmentValue) {
            return true;
        }
    }
    return false;
}

RepaintingWhenScrollingReason StackingContext::repaintingWhenScrollingReason()
{
    // can't scroll: only the root (the viewport) and an overflow clip scroll;
    // any other box's content overflows it and paints unclipped (CSS 2
    // §11.1.1 overflow: visible).
    if (!m_owner->isFrameBlockBox() ||
        !(m_owner->isRootElement() || m_owner->shouldApplyOverflow())) {
        return RepaintingWhenScrollingReasonNone;
    }
    // overflow: clip does not scroll either (css-overflow-3
    // #valdef-overflow-clip), and its clip is not the padding box that a
    // scroller repainted at its scroll position is cut to.
    if (!m_owner->isRootElement() && m_owner->hasClipOverflowAxis()) {
        return RepaintingWhenScrollingReasonNone;
    }

    if (!needsGraphicsBuffer()) {
        return RepaintingWhenScrollingReasonNoGraphicsBuffer;
    }

    // check border
    auto paddingBox = owner()->makeRect(BoxValue::PaddingBoxBoxValue);
    if ((paddingBox.width() != owner()->width().toFloat()) ||
        (paddingBox.height() != owner()->height().toFloat())) {
        return RepaintingWhenScrollingReasonBorder;
    }

    if (owner()->style()->boxShadow()) {
        return RepaintingWhenScrollingReasonBoxShadow;
    }

    auto outline = owner()->style()->outline();
    if (outline && outline->isVisible()) {
        return RepaintingWhenScrollingReasonOutline;
    }

    // The overflow clip cuts the content before the filter, whose output
    // reaches past the clip, so the buffer has to hold clipped content.
    if (owner()->shouldApplyOverflow() &&
        owner()->style()->hasAvailableFilter()) {
        return RepaintingWhenScrollingReasonFilter;
    }

    bool rootBackgroundSizeIsExempt =
        m_owner->isRootElement() && !ownerHasFixedBackgroundAttachment(owner());
    if (owner()->style()->backgroundLayerSize() &&
        !rootBackgroundSizeIsExempt) {
        // background-size forces a repaint per scroll frame only for element
        // scrollers, whose background is painted anchored to the element box
        // and must stay put while the content translates. The root element's
        // background is the window background: with a composited root it is
        // painted once across the whole scroll extent
        // (FrameBox::paintBackground, isRootOrBodyElementNeedsInCompositeState)
        // so it translates with the content and repainting it every scroll
        // frame produces identical pixels -- unless a layer is
        // background-attachment:fixed, whose position FrameBox::paintBackground
        // only recomputes from the current scroll offset when it actually
        // repaints, so skipping the repaint would let a fixed background
        // drift with the content instead of staying pinned to the viewport.
        return RepaintingWhenScrollingReasonBackgroundSize;
    }

    return RepaintingWhenScrollingReasonNone;
}

bool StackingContext::needsRepaintingWhenScrolling()
{
    return repaintingWhenScrollingReason() != RepaintingWhenScrollingReasonNone;
}

bool StackingContext::needsToDrawScrollbar()
{
    // can't scroll
    if (!m_owner->isFrameBlockBox()) {
        return false;
    }

    if (!m_owner->node() || !m_owner->node()->isElement()) {
        return false;
    }

    auto frame = m_owner->asFrameBlockBox();
    bool hasVerticalScroll =
        frame->hasBiggerContentThanFrameHeight() &&
        frame->appliedOverflowY() >= OverflowValue::AutoOverflow &&
        frame->height();
    bool hasHorizontalScroll =
        frame->hasBiggerContentThanFrameWidth() &&
        frame->appliedOverflowX() >= OverflowValue::AutoOverflow &&
        frame->width();
    return hasVerticalScroll || hasHorizontalScroll;
}

bool StackingContext::scrollBackgroundDrawnByCompositor()
{
    if (!inScrollWithGraphicsBufferActive()) {
        return false;
    }
    ComputedStyle* s = owner()->style();
    return !s->hasAvailableFilter() || s->filter()->filtersLayersApart();
}

bool StackingContext::inScrollActive()
{
    auto ao = m_owner->appliedOverflow();
    auto ox = ao.first;
    auto oy = ao.second;
    bool nonVisibleOverflowValueApplied =
        ox != OverflowValue::VisibleOverflow ||
        oy != OverflowValue::VisibleOverflow;
    if (nonVisibleOverflowValueApplied && m_owner->node() &&
        m_owner->node()->isElement()) {
        if (m_owner->node()->asElement()->hasRareMembers() &&
            (m_owner->node()->asElement()->rareMembers()->m_scrollLeft ||
             m_owner->node()->asElement()->rareMembers()->m_scrollTop)) {
            return true;
        }
    }
    if (m_owner->isFrameBlockBox()) {
        if (ox == OverflowValue::AutoOverflow ||
            ox == OverflowValue::ScrollOverflow) {
            if (m_owner->asFrameBlockBox()->hasBiggerContentThanFrameWidth()) {
                return true;
            }
        }
        if (oy == OverflowValue::AutoOverflow ||
            oy == OverflowValue::ScrollOverflow) {
            if (m_owner->asFrameBlockBox()->hasBiggerContentThanFrameHeight()) {
                return true;
            }
        }
    }
    return false;
}

bool StackingContext::isIFrameStackingContext()
{
    if (m_owner->layoutParent() && m_owner->layoutParent()->isFrameDocument()) {
        if (!m_owner->node()
                 ->document()
                 ->browsingContext()
                 ->isTopLevelBrowsingContext()) {
            return true;
        }
    }
    return false;
}

bool StackingContext::isIFrameStackingContextOwner()
{
    if (m_owner->node()->isHTMLIFrameElement()) {
        return true;
    }
    return false;
}

LayoutLocation StackingContext::transformOrigin()
{
    LayoutUnit ox = m_owner->width() / 2;
    LayoutUnit oy = m_owner->height() / 2;
    ComputedStyle* cs = m_owner->style();
    if (cs->hasTransformOrigin()) {
        auto od = cs->transformOrigin()->originValue();
        ox = od->getXAxis().specifiedValue(m_owner->width(), m_owner);
        oy = od->getYAxis().specifiedValue(m_owner->height(), m_owner);
    }
    return LayoutLocation(ox, oy);
}

void StackingContext::computeTransformMatrix()
{
    ComputedStyle* cs = m_owner->style();
    if (cs->hasTransforms(m_owner)) {
        ensureRareData();
        m_rareData->m_matrix = cs->transformsToMatrix(
            m_owner->width(), m_owner->height(), m_owner, true);

        m_hasNon2DRectTransform = m_owner->style()->has3DTransforms(m_owner) ||
                                  !m_rareData->m_matrix.rectStaysRect();

        if (!m_rareData->m_matrix.isIdentity()) {
            /*
            STARFISH_LOG_INFO("matrix [%f %f %f][%f %f %f][%f %f %f]",
                               m_rareData->m_matrix.getScaleX(),
                               m_rareData->m_matrix.getSkewX(),
                               m_rareData->m_matrix.getTranslateX(),
                               m_rareData->m_matrix.getSkewY(),
                               m_rareData->m_matrix.getScaleY(),
                               m_rareData->m_matrix.getTranslateY(),
                               m_rareData->m_matrix.getPerspX(),
                               m_rareData->m_matrix.getPerspY(),
                               m_rareData->m_matrix.get(8));*/
            SkMatrix test;
            bool testResult = m_rareData->m_matrix.invert(&test);
            if (testResult) {
                for (size_t i = 0; i < 9; i++) {
                    // prevent applying too big matrix
                    // because cairo can't deal well with huge matrix
                    if (m_rareData->m_matrix.get(i) >
                        STARFISH_CANVAS_LENGTH_MAX) {
                        testResult = false;
                        break;
                    }
                }
            }
            if (!testResult) {
                m_rareData->m_matrix = SkMatrix::InvalidMatrix();
            }
        }
    } else {
        if (m_rareData) {
            m_rareData->m_matrix = SkMatrix::I();
        }
    }
}

static void extractMaxScaleFactorFromAnimation(AnimatedValue* v,
                                               float& transformScaleMaxValue,
                                               ActiveAnimationTask* task)
{
    if (v->isTransformData()) {
        auto transformData =
            ((ActiveTransformAnimationTask*)task)->toTransformValue();
        if (transformData) {
            for (size_t i = 0; i < transformData->size(); i++) {
                if (transformData->at(i).type() == StyleTransformData::Scale) {
                    transformScaleMaxValue =
                        std::max(transformScaleMaxValue,
                                 (float)transformData->at(i).scale()->x());
                    transformScaleMaxValue =
                        std::max(transformScaleMaxValue,
                                 (float)transformData->at(i).scale()->y());
                }
            }
        }

    } else {
        auto m = v->getMatrix();
        transformScaleMaxValue =
            std::max(transformScaleMaxValue, m.getScaleX());
        transformScaleMaxValue =
            std::max(transformScaleMaxValue, m.getScaleY());
    }
}

// The largest factors that the running tasks of an element give to
// the properties that scale it.
struct AnimatedScale {
    Optional<float> transform;
    Optional<float> scale;
};

static void findAnimationTaskRelatedWithTransformScale(
    ActiveAnimationTask* task, AnimatedScale& animatedScale)
{
    const auto& v = task->values();
    if (task->property() == CSSStyleValuePair::Transform) {
        float maxValue =
            animatedScale.transform ? animatedScale.transform.value() : 1;
        for (size_t i = 0; i < v.size(); i++) {
            extractMaxScaleFactorFromAnimation(v.at(i), maxValue, task);
        }
        animatedScale.transform = maxValue;
    } else if (task->property() == CSSStyleValuePair::Scale) {
        float maxValue = animatedScale.scale ? animatedScale.scale.value() : 1;
        for (size_t i = 0; i < v.size(); i++) {
            if (Optional<IndividualScale*> scale = v.at(i)->getScale()) {
                maxValue = std::max({ maxValue, scale->x(), scale->y() });
            }
        }
        animatedScale.scale = maxValue;
    }
}

static bool maskPaintsOpaqueBorderBox(FrameBox* box)
{
    ComputedStyle* style = box->style();
    PositionedMaskData* mask = style->mask();
    if (!mask) {
        return false;
    }

    Unit::Rect positioningRect = box->makeRect(BoxValue::PaddingBoxBoxValue);
    Unit::Rect paintingRect = box->makeRect(BoxValue::BorderBoxBoxValue);
    if (positioningRect.x() != paintingRect.x() ||
        positioningRect.y() != paintingRect.y() ||
        positioningRect.width() != paintingRect.width() ||
        positioningRect.height() != paintingRect.height()) {
        return false;
    }

    for (uint32_t i = 0; i < style->maskLayerSize(); i++) {
        ImageValue* image = style->maskImage(i);
        if (!image || !image->type().isGradient() ||
            !image->gradientValue()->isEffective() ||
            !mask->maskSizeIsLength(i)) {
            continue;
        }
        LengthSize size = mask->maskSizeLengthValue(i);
        if (!size.width().isAuto() || !size.height().isAuto()) {
            continue;
        }

        const auto& stops = image->gradientValue()->colorStopList();
        if (stops.empty()) {
            continue;
        }
        bool opaque = true;
        for (ColorStop* stop : stops) {
            if (stop->color().hasAlpha()) {
                opaque = false;
                break;
            }
        }
        if (opaque) {
            return true;
        }
    }
    return false;
}

void StackingContext::computeStackingContextProperties()
{
    STARFISH_ASSERT(isRootContext());

    // Layout is settled for the whole pass, and each context updates its own
    // transform matrix before any descendant walks up through it.
    ScreenMatrixCacheScope screenMatrixCache(m_owner->node()->webView());

    // A position:fixed context next to a composited layer needs a buffer of
    // its own, which the pass only learns partway through; it then starts
    // over. A page in that state stays in it from frame to frame, so begin
    // the way the last pass ended. The outcome is the same either way: a
    // pass that gave fixed contexts a buffer is kept only if a pass that did
    // not would have started over, that is, if it met a fixed context and
    // something composited without that buffer.
    WebView* webView = m_owner->node()->webView();
    ComputeStackingContextContext ctx(this);
    ctx.needsToAllocateGraphicsBufferForFixedElement =
        webView->m_fixedStackingContextNeededGraphicsBuffer;
    try {
        computeStackingContextProperties(ctx);
        if (ctx.needsToAllocateGraphicsBufferForFixedElement &&
            !(ctx.seenPositionFixed && ctx.seenLayerCompositedOnItsOwn)) {
            ctx = ComputeStackingContextContext(this);
            computeStackingContextProperties(ctx);
        }
    } catch (RecomputeStackContextReason e) {
        if (e == RecomputeStackContextReason::PositionFixed) {
            ctx = ComputeStackingContextContext(this);
            ctx.needsToAllocateGraphicsBufferForFixedElement = true;
            // The abandoned pass cleared the screen extent marks of the
            // contexts it visited without reaching everything below them.
            ctx.ancestorScreenExtentDirty = true;
            computeStackingContextProperties(ctx);
        }
    }
    webView->m_fixedStackingContextNeededGraphicsBuffer =
        ctx.needsToAllocateGraphicsBufferForFixedElement;
    applyStackingContextProperties(ctx);

    ApplyPropertiesPostProcessingContext postCtx;
    applyStackingContextPropertiesPostProcessing(postCtx);

    m_owner->node()
        ->window()
        ->webView()
        ->m_stackingContextsNeedsGraphicsBuffer =
        std::move(postCtx.stackingContextsNeedsGraphicsBuffer);
}

void StackingContext::computeStackingContextProperties(
    ComputeStackingContextContext& compositingState)
{
    computeTransformMatrix();

    bool screenExtentDirty = compositingState.ancestorScreenExtentDirty ||
                             m_screenExtentDirtySubtree || !m_screenExtentValid;
    if (screenExtentDirty) {
        m_screenExtent = m_owner->computeScreenExtent();
        m_screenExtentValid = true;
        m_screenExtentDirtySubtree = false;
        m_windowRectOffscreenValid = false;
    }

    m_hasFilterEffect = false;
    if ((owner()->style()->hasAvailableFilter() ||
         m_ancestorsThatHasFilters.size() != 0)) {
        m_hasFilterEffect = true;
    }

    if (m_owner->isRootElement()) {
        compositingState.documentOwners.push_back(this);
    }

    NeedsGraphicsLayerReason reason =
        NeedsGraphicsLayerReason::NeedsGraphicsLayerReasonNone;

    bool selfNeedsGraphicsBuffer = m_owner->needsGraphicsBuffer();
    if (!m_owner->isFrameReplaced() && maskPaintsOpaqueBorderBox(m_owner)) {
        ComputedStyle* style = m_owner->style();
        bool hasOtherBufferReason = style->has3DTransforms(m_owner);
        auto willChange = style->willChange();
        hasOtherBufferReason |=
            willChange && (willChange->transform() || willChange->opacity());
        for (size_t i = 0; i < style->transitionLayerSize(); i++) {
            auto property = style->transitionProperty(i);
            if (property == CSSStyleValuePair::KeyKind::Transform ||
                property == CSSStyleValuePair::KeyKind::All) {
                hasOtherBufferReason = true;
                break;
            }
        }
        selfNeedsGraphicsBuffer = hasOtherBufferReason;
    }
    bool bufferOnlyForFixedElement = false;

    if (m_owner->style()->position() == PositionValue::FixedPositionValue) {
        // position:fixed inside a scrolling ancestor does not follow the
        // scroll. Without its own buffer it would be composited as part of the
        // scroll container's buffer and appear to move with the scrolled
        // content. Giving it a buffer lets the compositor place it at its fixed
        // screen position independently, and guarantees that
        // Scrolling::giveDamageToTarget can skip SC recomputation on every
        // scroll tick.
        bool hasScrollingAncestor = false;
        for (StackingContext* p = parent(); p; p = p->parent()) {
            if (p->inScrollActive()) {
                hasScrollingAncestor = true;
                break;
            }
        }
        if (hasScrollingAncestor) {
            selfNeedsGraphicsBuffer = true;
        } else if (!compositingState
                        .needsToAllocateGraphicsBufferForFixedElement &&
                   compositingState.seenCompositedLayer()) {
            throw RecomputeStackContextReason::PositionFixed;
        } else if (compositingState
                       .needsToAllocateGraphicsBufferForFixedElement) {
            compositingState.seenPositionFixed = true;
            bufferOnlyForFixedElement = !selfNeedsGraphicsBuffer;
            selfNeedsGraphicsBuffer = true;
        } else {
            compositingState.seenPositionFixed = true;
        }
    } else if (m_owner->style()->position() ==
               PositionValue::AbsolutePositionValue) {
        // position:absolute whose containing block lies above a scrolling
        // ancestor does not follow that scroll (its layout position is relative
        // to the containing block, which is outside the scroll container). Same
        // reasoning as the fixed case: own buffer keeps it composited at its
        // correct screen position independently of the scroll container's
        // buffer, enabling the SC-recompute skip in
        // Scrolling::giveDamageToTarget.
        FrameBox* cb = containingBlock(m_owner);
        Frame* f = m_owner->parent();
        while (f && f != cb) {
            if (f->isFrameBox()) {
                StackingContext* fSC = f->asFrameBox()->stackingContext();
                if (fSC && fSC->inScrollActive()) {
                    selfNeedsGraphicsBuffer = true;
                    break;
                }
            }
            f = f->parent();
        }
    } else if (m_owner->style()->position() ==
               PositionValue::StickyPositionValue) {
        // position:sticky moves against the content of the scroll container
        // it sticks to on every scroll tick. Its own buffer lets the
        // compositor place it there, so a scroll repaints neither the sticky
        // box nor the scroll container's buffer.
        for (StackingContext* p = parent(); p; p = p->parent()) {
            if (p->inScrollActive()) {
                selfNeedsGraphicsBuffer = true;
                break;
            }
        }
    }

    // check self visibility
    if (selfNeedsGraphicsBuffer && m_owner->isBoxesInvisibleFromHere()) {
        selfNeedsGraphicsBuffer = false;
    }
    if (selfNeedsGraphicsBuffer &&
        m_owner->style()->visibility() == HiddenVisibilityValue) {
        bool everyDesendentBoxIsHidden = true;
        m_owner->iterateChildFrameBox(
            [&everyDesendentBoxIsHidden](FrameBox* fb) {
                if (!fb->isAnonymous() &&
                    fb->style()->visibility() != HiddenVisibilityValue) {
                    everyDesendentBoxIsHidden = false;
                }
            });
        if (everyDesendentBoxIsHidden) {
            selfNeedsGraphicsBuffer = false;
        }
    }

    auto selfExtent = compositingState.screenExtentPerLayer(this);

    bool compositedBySelf = selfNeedsGraphicsBuffer;
    // What composites this context whether or not position:fixed contexts
    // are given a buffer of their own; see computeStackingContextProperties().
    bool compositedOnItsOwn =
        selfNeedsGraphicsBuffer && !bufferOnlyForFixedElement;

    if (m_owner->node() && m_owner->node()->isElement() &&
        m_owner->node()->window()->webView()->hasActiveAnimationExecutor(
            m_owner->node()->asElement())) {
        compositedBySelf = true;
        compositedOnItsOwn = true;
    }

#if !defined(STARFISH_ENABLE_TEST)
    if (m_owner->isRootElement()) {
        FrameBlockBox* fb = m_owner->asFrameBlockBox();
        if (isRootContext()) {
            fb = m_owner->node()
                     ->document()
                     ->frame()
                     ->asFrameBox()
                     ->asFrameBlockBox();
        }
        if ((fb->hasBiggerContentThanFrameWidth() ||
             fb->hasBiggerContentThanFrameHeight())) {
            compositedBySelf = true;
            compositedOnItsOwn = true;
        }
    }
#endif

    if (compositingState.seenCompositedLayer() && !isRootContext() &&
        m_owner->isAbsolutePositioned()) {
        if (!m_windowRectOffscreenValid) {
            SkMatrix windowMatrix = m_owner->computeMatrixOnWindow();
            auto windowRect = computeBoxExtent(
                LayoutRect(0, 0, m_owner->width(), m_owner->height()),
                windowMatrix);
            m_windowRectOffscreen =
                windowRect.maxX() < 0 || windowRect.maxY() < 0;
            m_windowRectOffscreenValid = true;
        }
        if (m_windowRectOffscreen) {
            compositedBySelf = true;
        }
    }

    // The filter applies to the element and its descendants as one image
    // (Filter Effects 1), so descendants paint into this layer rather than
    // each into its own.
    if (Compositor::supportsFilterEffect(m_owner->document()->webView(), 1,
                                         1) ==
            true /* test whatever compositor supports filter */
        && owner()->style()->hasAvailableFilter()) {
        compositedBySelf = true;
        compositedOnItsOwn = true;
    }

    if (compositingState.needsToAllocateGraphicsBufferForFixedElement &&
        (compositedOnItsOwn || inScrollActive())) {
        compositingState.seenLayerCompositedOnItsOwn = true;
    }

    if (compositedBySelf) {
        reason = NeedsGraphicsLayerReason::NeedsGraphicsLayerReasonBySelf;
        m_passCompositedBySelf = true;
    } else {
        if (inScrollActive()) {
            compositedBySelf = true;
            reason =
                NeedsGraphicsLayerReason::NeedsGraphicsLayerReasonNeedsScroll;
        }
        m_passCompositedBySelf = compositedBySelf;
    }
    bool willBeComposited = compositedBySelf;

    if (!willBeComposited && compositingState.seenCompositedLayer() &&
        compositingState.compositedDocuments.find(
            m_owner->node()->document()) !=
            compositingState.compositedDocuments.end()) {
        // find most nearest Composited ancestor index
        size_t ancestorIndex = 0;

        StackingContext* p = parent();
        StackingContext* compositedAncestor = nullptr;
        bool hasScrollBetweenThisStackigContextAndGraphicsBuffer = false;
        while (p) {
            if (p->inScrollActive()) {
                hasScrollBetweenThisStackigContextAndGraphicsBuffer = true;
            }
            if (compositingState.isCompositedLayer(p, &ancestorIndex)) {
                compositedAncestor = p;
                break;
            }
            p = p->parent();
        }
        STARFISH_ASSERT(compositedAncestor);
        bool canConveredByParentCompositedLayer = false;
        bool isCollapsedWithSilbingLayer = false;
        bool parentIsRootElementLayer = false; // parent layer is html element

        auto parentExtent =
            compositingState.screenExtentPerLayer(compositedAncestor);

        if (compositedAncestor->owner()->isRootElement()) {
            parentIsRootElementLayer = true;
        }

        bool thereIsOverflowHiddenBetweenSelfAndCompositedAncestor = false;
        {
            Frame* f = m_owner;
            while (f != nullptr) {
                if (f->shouldApplyOverflow()) {
                    thereIsOverflowHiddenBetweenSelfAndCompositedAncestor =
                        true;
                }
                if (f == compositedAncestor->owner()) {
                    break;
                }
                f = f->layoutParent();
            }
        }

        if (m_owner->isAbsolutePositioned() &&
            hasScrollBetweenThisStackigContextAndGraphicsBuffer) {
            reason = NeedsGraphicsLayerReason::
                NeedsGraphicsLayerReasonNotCoveredByParent;
        } else if (parentIsRootElementLayer ||
                   // A filter takes its descendants as one image, so its
                   // layer holds them wherever they reach.
                   compositedAncestor->owner()->style()->hasAvailableFilter() ||
                   (parentExtent.containsInVisual(selfExtent.x(),
                                                  selfExtent.y()) == true &&
                    parentExtent.containsInVisual(selfExtent.maxX(),
                                                  selfExtent.y()) == true &&
                    parentExtent.containsInVisual(selfExtent.x(),
                                                  selfExtent.maxY()) == true &&
                    parentExtent.containsInVisual(selfExtent.maxX(),
                                                  selfExtent.maxY())) ||
                   thereIsOverflowHiddenBetweenSelfAndCompositedAncestor) {
            canConveredByParentCompositedLayer = true;
        } else {
            reason = NeedsGraphicsLayerReason::
                NeedsGraphicsLayerReasonNotCoveredByParent;
        }

        if (canConveredByParentCompositedLayer) {
            auto& cv = compositingState.compositedLayers;
            for (size_t i = ancestorIndex + 1; i < cv.size(); i++) {
                auto extent =
                    compositingState.clippedScreenExtentPerLayer(cv[i]);
                if (extent.intersects(selfExtent)) {
                    isCollapsedWithSilbingLayer = true;
                    reason = NeedsGraphicsLayerReason::
                        NeedsGraphicsLayerReasonCollapsedWithSiblingLayer;
                    break;
                }

                if (cv[i]->owner()->isRunningTransformAnimation()) {
                    // find never collapsed case by overflow: hidden;
                    Frame* f = cv[i]->owner();
                    bool foundOverflow = false;
                    LayoutRect clippedExtentRect;
                    while (f != nullptr) {
                        if (f->isAncestorOf(owner())) {
                            break;
                        }
                        if (f->shouldApplyOverflow()) {
                            foundOverflow = true;
                            clippedExtentRect =
                                compositingState.clippedScreenExtentPerLayer(
                                    cv[i]);
                            break;
                        }
                        f = f->layoutParent();
                    }

                    if (foundOverflow) {
                        if (clippedExtentRect.intersects(selfExtent)) {
                            isCollapsedWithSilbingLayer = true;
                            reason = NeedsGraphicsLayerReason::
                                NeedsGraphicsLayerReasonSiblingLayerNeedsAnimation;
                        }
                    } else {
                        isCollapsedWithSilbingLayer = true;
                        reason = NeedsGraphicsLayerReason::
                            NeedsGraphicsLayerReasonSiblingLayerNeedsAnimation;
                    }

                    if (isCollapsedWithSilbingLayer) {
                        break;
                    }
                }
            }
        }

        if (canConveredByParentCompositedLayer &&
            !isCollapsedWithSilbingLayer) {
        } else {
            willBeComposited = true;
        }
    }

    if (willBeComposited) {
        for (size_t i = 0; i < compositingState.documentOwners.size(); i++) {
            if ((compositingState.documentOwners[i]->isRootContext()) ||
                (compositingState.documentOwners[i]
                     ->owner()
                     ->asFrameBlockBox()
                     ->hasBiggerContentThanFrameWidth()) ||
                (compositingState.documentOwners[i]
                     ->owner()
                     ->asFrameBlockBox()
                     ->hasBiggerContentThanFrameHeight())) {
                if (compositingState.compositedLayers.size() == 0) {
                    STARFISH_ASSERT(
                        compositingState.documentOwners[i]->isRootContext());
                }
                if (!compositingState.isCompositedLayer(
                        compositingState.documentOwners[i])) {
                    compositingState.pushCompositedLayer(
                        compositingState.documentOwners[i]);
                }
            }
        }
        if (!compositingState.isCompositedLayer(this)) {
            compositingState.pushCompositedLayer(this);
        }
    }

    m_needsGraphicsBufferReason = reason;

    bool ancestorScreenExtentDirty = compositingState.ancestorScreenExtentDirty;
    compositingState.ancestorScreenExtentDirty = screenExtentDirty;

    auto iter = m_childContexts.begin();
    while (iter != m_childContexts.end()) {
        StackingContextChild* child = *iter;
        int32_t num = child->at(0)->zIndex();
        if (num >= 0) {
            break;
        }
        auto iter2 = child->begin();
        while (iter2 != child->end()) {
            (*iter2)->computeStackingContextProperties(compositingState);
            iter2++;
        }
        iter++;
    }

    iter = m_childContexts.begin();
    while (iter != m_childContexts.end()) {
        StackingContextChild* child = *iter;
        int32_t num = child->at(0)->zIndex();
        if (num >= 0) {
            auto iter2 = child->begin();
            while (iter2 != child->end()) {
                (*iter2)->computeStackingContextProperties(compositingState);
                iter2++;
            }
        }
        iter++;
    }

    compositingState.ancestorScreenExtentDirty = ancestorScreenExtentDirty;

    if (m_owner->isRootElement()) {
        if (compositingState.isCompositedLayer(this)) {
            willBeComposited = true;
            m_needsGraphicsBufferReason = NeedsGraphicsLayerReason::
                NeedsGraphicsLayerReasonCollapsedWithSiblingLayer;
        }
    }

    m_passWillBeComposited = willBeComposited;
}

static void computeVisibleRectPedigreeWorker(
    StackingContext* c, std::vector<FrameBox*>& pedigree,
    std::vector<FrameBox*>::reverse_iterator iter,
    Frame::ComputeVisibleRectContext& ctx)
{
    if (pedigree.rend() == iter) {
        if (ctx.visbleRectComputedBox.find(c->owner()) ==
            ctx.visbleRectComputedBox.end()) {
            ctx.visbleRectComputedBox.insert(c->owner());
            c->owner()->computeVisibleRect(ctx);
        }
    } else {
        Frame::ComputeVisibleRectContextFragment f(ctx, *iter);
        computeVisibleRectPedigreeWorker(c, pedigree, iter + 1, ctx);
    }
}

// Composed mode: contribute a child context's already-composed local
// visibleRect() as a single rect, placed through the same fragment chain
// (ancestor boxes, then the child's own box for its transform/overflow) the
// per-leaf walk would have replayed.
static void seedChildContextRectWorker(
    StackingContext* c, const LayoutRect& childLocalRect,
    std::vector<FrameBox*>& pedigree,
    std::vector<FrameBox*>::reverse_iterator iter,
    Frame::ComputeVisibleRectContext& ctx)
{
    if (pedigree.rend() == iter) {
        if (ctx.visbleRectComputedBox.find(c->owner()) ==
            ctx.visbleRectComputedBox.end()) {
            ctx.visbleRectComputedBox.insert(c->owner());
            Frame::ComputeVisibleRectContextFragment f(ctx, c->owner());
            ctx.uniteRect(childLocalRect);
        }
    } else {
        Frame::ComputeVisibleRectContextFragment f(ctx, *iter);
        seedChildContextRectWorker(c, childLocalRect, pedigree, iter + 1, ctx);
    }
}

static void computeVisibleRect(StackingContext* source, StackingContext* c,
                               Frame::ComputeVisibleRectContext& ctx)
{
    if (c != source && c->needsGraphicsBuffer()) {
        return;
    }

    if (c->owner()->isBoxesInvisibleFromHere()) {
        return;
    }

    // The composed path reuses each child context's local visibleRect(),
    // which is computed with the collapsible leaf filter; a non-collapsible
    // request (root layer painting the window background) must keep the
    // original per-leaf traversal.
    bool composed = ctx.isVisibleRectCollapsible;

    // A context flagged with a needs-graphics-buffer reason is excluded from
    // ancestor walks box-by-box (tryUniteVisibleRect drops its owner box and
    // therefore its whole non-context subtree), but the context's own
    // composed rect is computed from its own perspective, where the owner
    // box is exempt from that check. Seeding such a rect would leak content
    // the per-leaf walk never contributes - an iframe's replaced surface,
    // for instance - and grow (and move) ancestor buffer origins. Keep the
    // per-leaf path for those; their child contexts still compose below.

    if (c != source) {
        std::vector<FrameBox*> pedigree;
        FrameBox* box = c->owner()->layoutParent()->asFrameBox();
        while (source->owner() != box) {
            pedigree.push_back(box);
            box = box->layoutParent()->asFrameBox();
        }

        if (composed && !c->needsGraphicsBufferReason()) {
            // May recurse: a cold child re-enters this function with itself
            // as the source, composing its own subtree the same way.
            LayoutRect childLocalRect = c->visibleRectContentOnly();
            seedChildContextRectWorker(c, childLocalRect, pedigree,
                                       pedigree.rbegin(), ctx);
            // The whole subtree is inside childLocalRect - no descent needed.
            return;
        }

        computeVisibleRectPedigreeWorker(c, pedigree, pedigree.rbegin(), ctx);
    } else {
        if (ctx.visbleRectComputedBox.find(c->owner()) ==
            ctx.visbleRectComputedBox.end()) {
            ctx.visbleRectComputedBox.insert(c->owner());
            ctx.subtreeRectsFromChildContexts = composed;
            c->owner()->computeVisibleRect(ctx);
            ctx.subtreeRectsFromChildContexts = false;
        }
    }

    auto iter = c->childContexts().begin();
    while (iter != c->childContexts().end()) {
        StackingContextChild* child = *iter;
        auto iter2 = child->begin();
        while (iter2 != child->end()) {
            computeVisibleRect(source, (*iter2), ctx);
            iter2++;
        }
        iter++;
    }
}

// A buffer's rect is both where its content is painted from and where the
// compositor places it. Text widens its contribution by a fractional glyph
// overhang allowance (InlineTextBox::computeVisibleRect), so a rect whose edge
// is set by text has a fractional origin: every edge inside the buffer is then
// painted at a sub-pixel phase the non-composited path never produces, and the
// finished buffer is resampled again at composite time. Snap outward to whole
// pixels so a layer paints and composites at the same phase as direct painting.
// The compositor places the buffer at the owner's position plus the rect
// origin, so the grid to snap to is the screen's, not the owner's: `phase` is
// the fraction of the owner's position (bufferPixelPhase). An owner laid out
// between pixels gets a rect that starts between its own pixels, and its
// content is antialiased into the buffer the way direct painting does it.
// The snap is in CSS pixels. Under a fractional device pixel ratio the buffer
// can still sit between device pixels; snapping to device pixels instead would
// re-quantise the rect whenever additionalPixelRatio changes and repaint the
// buffer through every frame of a scale animation, so that case is left alone.
static void snapVisibleRectToPixels(LayoutRect& rect,
                                    const LayoutLocation& phase)
{
    if (rect.isEmpty()) {
        // Nothing to place; growing it would allocate a buffer for nothing.
        return;
    }
    LayoutUnit minX = LayoutUnit((rect.x() + phase.x()).floor()) - phase.x();
    LayoutUnit minY = LayoutUnit((rect.y() + phase.y()).floor()) - phase.y();
    LayoutUnit maxX = LayoutUnit((rect.maxX() + phase.x()).ceil()) - phase.x();
    LayoutUnit maxY = LayoutUnit((rect.maxY() + phase.y()).ceil()) - phase.y();
    rect = LayoutRect(minX, minY, maxX - minX, maxY - minY);
}

// The fraction of the owner's laid-out position. Layout replaces the stacking
// contexts, so it is current whenever a rect is computed. Transforms are left
// out on purpose: a layer keeps its buffer while a transform moves it, so a
// phase taken from an animated matrix would be stale on the next frame and
// leave the layer blurred once it comes to rest on a whole pixel.
static LayoutLocation bufferPixelPhase(FrameBox* owner)
{
    LayoutLocation position = owner->absolutePoint(nullptr);
    return LayoutLocation(position.x().fraction(), position.y().fraction());
}

static CanvasSurface::CanvasSurfaceFlag computeSurfaceFlag(StackingContext* sc,
                                                           size_t tileWidth,
                                                           size_t tileHeight)
{
    if (sc->owner()->isFrameSVGSVGBox()) {
        return static_cast<CanvasSurface::CanvasSurfaceFlag>(
            CanvasSurface::PreferEGLImage |
            CanvasSurface::PreferRetainCPUBufferWhenUnmap |
            CanvasSurface::PreferUnitedTexture);
    }
    if (filterNeedsWholeImage(sc)) {
        return CanvasSurface::PreferUnitedTexture;
    }
    // A layer that won't scroll gains nothing from CanvasSurfaceGL splitting it
    // into g_canvasSurfaceTileSize (128px) texture tiles: that only multiplies
    // drawSurface blits at composite time. Use a single united texture so its
    // composite is one draw call, as long as it fits in one GL texture.
    if (!sc->inScrollWithGraphicsBufferActive()) {
        float pr = sc->additionalPixelRatio();
        uint32_t maxTextureSize =
            Compositor::maximumTextureSize(sc->owner()->document()->webView());
        if (tileWidth * pr <= maxTextureSize &&
            tileHeight * pr <= maxTextureSize) {
            return CanvasSurface::PreferUnitedTexture;
        }
    }
    return CanvasSurface::PlainElement;
}

bool StackingContext::isOwnerBackgroundDrawnByCompositor()
{
    if (!needsGraphicsBuffer()) {
        return false;
    }
    if (inScrollWithGraphicsBufferActive()) {
        return false;
    }
    // Only a leaf whose sole paint is a solid background-color (optionally with
    // border-radius, which the compositor reproduces by filling a rounded
    // path): no children, and nothing else the compositor's solid fill cannot
    // reproduce (border / outline / box-shadow / background-image). This is
    // exactly the case whose visibleRect collapses to empty once the bg-color
    // is excluded, so it is a purely structural test that needs no visibleRect
    // (avoiding the chicken-and-egg with tryUniteVisibleRect, which builds
    // visibleRect). All three call sites can therefore share this identical
    // predicate.
    if (owner()->hasChildren()) {
        return false;
    }
    // A filter applies to the texture only; a solid fill would skip it.
    ComputedStyle* s = owner()->style();
    if (s->maskLayerSize() || s->clipPathShape() || s->hasAvailableFilter()) {
        return false;
    }
    for (StackingContext* ancestor = parent(); ancestor;
         ancestor = ancestor->parent()) {
        ComputedStyle* ancestorStyle = ancestor->owner()->style();
        if (ancestorStyle->maskLayerSize() || ancestorStyle->clipPathShape() ||
            ancestorStyle->hasAvailableFilter()) {
            return false;
        }
    }
    if (s->backgroundColor().isTransparent()) {
        return false;
    }
    auto border = s->border();
    if (s->boxShadow() || s->backgroundLayerSize() ||
        border.hasBorderImageData() || border.hasBorderStyle() ||
        (s->outline() && s->outline()->isVisible())) {
        return false;
    }
    return true;
}

void StackingContext::drawOwnerBackgroundByCompositor(Compositor* compositor)
{
    auto rect =
        snapRectToDeviceGrid(compositor->currentTransformMatrix(),
                             m_owner->makeRect(BoxValue::PaddingBoxBoxValue));
    compositor->setFillColor(m_owner->style()->backgroundColor());
    if (m_owner->hasFrameBorderRadius()) {
        // the compositor cannot fill an arbitrary path; clip to the rounded
        // border-box then drawRect so the elided buffer's bg-color keeps its
        // rounded corners when drawn directly by the compositor
        compositor->save();
        m_owner->applyBorderRadiusClippingIfNeeds(
            compositor,
            LayoutRect(rect.x(), rect.y(), rect.width(), rect.height()));
        compositor->drawRect(rect);
        compositor->restore();
    } else {
        compositor->drawRect(rect);
    }
}

void StackingContext::applyStackingContextProperties(
    ComputeStackingContextContext& ctx)
{
    restorePrevVisibleRectIfPossible();

    auto iter = m_childContexts.begin();
    while (iter != m_childContexts.end()) {
        StackingContextChild* child = *iter;
        auto iter2 = child->rbegin();
        while (iter2 != child->rend()) {
            (*iter2)->applyStackingContextProperties(ctx);
            iter2++;
        }
        iter++;
    }

    bool inAnimation = m_owner->node()->isRunningOpacityAnimation() ||
                       m_owner->node()->isRunningTransformAnimation();
    auto& prevDrawnMap =
        m_owner->node()->webView()->prevDrawnStackingContextInfo();
    bool compositedBefore = false;
    auto prevDrawnMapIter = prevDrawnMap.find(m_owner->node());
    if (prevDrawnMap.end() != prevDrawnMapIter) {
        compositedBefore = prevDrawnMapIter->second.needsGraphicsBuffer;
        if (compositedBefore) {
            ensureRareData()->m_graphicsBufferHolder =
                prevDrawnMapIter->second.graphicsBufferHolder;
        }
    }
    if (m_rareData && m_rareData->m_graphicsBufferHolder &&
        m_rareData->m_graphicsBufferHolder->m_wholeImage !=
            filterNeedsWholeImage(this)) {
        // Its filter, or an ancestor's, came to read neighbouring pixels or
        // stopped: painted again into a holder made for that.
        m_owner->node()->setNeedsPainting();
    }
    bool willBeComposited = m_passWillBeComposited;
    bool willBeCompositedDueToSelf = m_passCompositedBySelf;

    if (inAnimation || (compositedBefore && !willBeComposited)) {
        willBeComposited = true;
    }

    bool wasGraphicsBuffer = m_needsGraphicsBuffer;

    if (willBeComposited) {
        m_needsGraphicsBuffer = true;
        ensureRareData();
        // Scoped invalidation: only a context marked by a mutation (or whose
        // buffered state changed) recomputes its visibleRect; an unmarked
        // layer keeps the rect from the previous pass.
        bool recomputeVisibleRect =
            m_visibleRectDirty || !m_isVisibleRectComputedForNonGraphicsLayer ||
            !wasGraphicsBuffer;
        if (recomputeVisibleRect) {
            m_rareData->m_visibleRect = LayoutRect(0, 0, 0, 0);
            bool shouldPaintWindowBackgroundImage = false;
            if (m_owner->isRootElement()) {
                BrowsingContext* bc =
                    m_owner->node()->document()->browsingContext();
                HTMLElement* e = nullptr;
                if (bc->hasRootElementBackground()) {
                    HTMLHtmlElement* root = bc->document()->rootElement();
                    e = root;
                } else if (bc->hasBodyElementBackground()) {
                    HTMLBodyElement* body =
                        bc->document()->rootElement()->body();
                    e = body;
                }

                if (e) {
                    if (e->style()->backgroundLayerSize()) {
                        shouldPaintWindowBackgroundImage = true;
                    }
                }
            }

            SkMatrix l = SkMatrix::I();
            Frame::ComputeVisibleRectContext::ComputePurpose purpose =
                willBeCompositedDueToSelf
                    ? Frame::ComputeVisibleRectContext::GraphicsBufferBySelf
                    : Frame::ComputeVisibleRectContext::
                          GraphicsBufferByOtherLayer;

            Frame::ComputeVisibleRectContext ctx(purpose, this, l,
                                                 m_rareData->m_visibleRect);

            if (shouldPaintWindowBackgroundImage) {
                ctx.isVisibleRectCollapsible = false;
            }

            computeVisibleRect(this, this, ctx);

            // The filter draws outside everything it is applied to, the
            // descendants included (Filter Effects 1 ink overflow). The
            // compositor's passes paint that around the buffer; a filter
            // applied in the buffer needs the room in it.
            if (m_owner->style()->hasAvailableFilter() &&
                !m_rareData->m_visibleRect.isEmpty() &&
                !Compositor::supportsFilterEffect(
                    m_owner->document()->webView(), 1, 1)) {
                m_rareData->m_visibleRect = m_owner->style()->filter()->inkRect(
                    m_rareData->m_visibleRect);
            }

            if (shouldPaintWindowBackgroundImage) {
                LayoutRect scrollRect(
                    0, 0, m_owner->document()->window()->scrollWidth(false),
                    m_owner->document()->window()->scrollHeight(false));
                m_rareData->m_visibleRect.unite(scrollRect);
                m_rareData->m_visibleRect.unite(
                    LayoutRect(0, 0, m_owner->node()->window()->innerWidth(),
                               m_owner->node()->window()->innerHeight()));
            } else if (inScrollActive()) {
                if (needsRepaintingWhenScrolling()) {
                    // expand visibleRect to draw border
                    LayoutRect scrollRect(
                        0, 0, m_owner->asFrameBlockBox()->scrollWidth(),
                        m_owner->asFrameBlockBox()->scrollHeight());
                    auto paddingBox =
                        owner()->makeRect(BoxValue::PaddingBoxBoxValue);
                    auto bw = owner()->width().toFloat() - paddingBox.width();
                    auto bh = owner()->height().toFloat() - paddingBox.height();
                    scrollRect.setWidth(scrollRect.width() + bw);
                    scrollRect.setHeight(scrollRect.height() + bh);
                    m_rareData->m_visibleRect.unite(scrollRect);
                }
            }

            snapVisibleRectToPixels(m_rareData->m_visibleRect,
                                    bufferPixelPhase(m_owner));

            if (m_owner->isRootElement()) {
                if (m_rareData->m_visibleRect.x() < 0) {
                    if (m_rareData->m_visibleRect.width() +
                            m_rareData->m_visibleRect.x() >
                        0) {
                        m_rareData->m_visibleRect.setWidth(
                            m_rareData->m_visibleRect.width() +
                            m_rareData->m_visibleRect.x());
                        m_rareData->m_visibleRect.setX(0);
                    } else {
                        m_rareData->m_visibleRect.setWidth(0);
                    }
                }
                if (m_rareData->m_visibleRect.y() < 0) {
                    if (m_rareData->m_visibleRect.height() +
                            m_rareData->m_visibleRect.y() >
                        0) {
                        m_rareData->m_visibleRect.setHeight(
                            m_rareData->m_visibleRect.height() +
                            m_rareData->m_visibleRect.y());
                        m_rareData->m_visibleRect.setY(0);
                    } else {
                        m_rareData->m_visibleRect.setHeight(0);
                    }
                }
            }
        }
        m_isVisibleRectComputedForNonGraphicsLayer = true;
        m_visibleRectDirty = false;
    } else {
        m_needsGraphicsBuffer = false;
        if (m_visibleRectDirty || wasGraphicsBuffer) {
            m_isVisibleRectComputedForNonGraphicsLayer = false;
            m_visibleRectDirty = false;
        }
    }

    if (compositedBefore != willBeComposited) {
        // Ancestors' composed rects include this subtree only while it is
        // not composited into its own buffer; flipping that state changes
        // what they must contain, so recompose them on a follow-up pass.
        if (m_parent) {
            m_parent->markVisibleRectDirtyUpward();
            m_owner->node()
                ->webView()
                ->setNeedsComputeStackingContextProperties();
        }
        m_owner->node()->webView()->markNeedsPaintingConsiderInRendering();
    } else if (compositedBefore && compositedBefore == willBeComposited) {
        if (prevDrawnMapIter != prevDrawnMap.end()) {
            if (prevDrawnMapIter->second.graphicsBufferVisibleRect !=
                    m_rareData->m_visibleRect ||
                prevDrawnMapIter->second.backgroundDrawnByCompositor !=
                    backgroundDrawnByCompositor()) {
                // visible rect changed, or the background-color has to enter
                // or leave the buffer
                m_owner->node()->setNeedsPainting();
            }
        }
    } else if (!compositedBefore && !willBeComposited) {
        if (prevDrawnMapIter != prevDrawnMap.end()) {
            if ((prevDrawnMapIter->second.opacity !=
                 m_owner->style()->opacity()) ||
                (prevDrawnMapIter->second.transformMatrix !=
                 transformMatrix())) {
                m_owner->node()
                    ->webView()
                    ->markNeedsPaintingConsiderInRendering();
            }
        } else {
            if (transformMatrix() != SkMatrix::I()) {
                m_owner->node()
                    ->webView()
                    ->markNeedsPaintingConsiderInRendering();
            }
        }
    }

    if (isRootContext() && willBeComposited) {
        m_owner->node()->webView()->markNeedsCompositeConsiderInRendering();
    }
}

void StackingContext::applyStackingContextPropertiesPostProcessing(
    ApplyPropertiesPostProcessingContext& ctx)
{
    float orgBaseAdditionalPixelRatio = ctx.baseAdditionalPixelRatio;

    if (needsComposite()) {
        ctx.stackingContextsNeedsGraphicsBuffer.push_back(this);
        ensureRareData();
        STARFISH_ASSERT(m_rareData);
        float oldAdditionalPixelRatio = m_rareData->m_additionalPixelRatio;
        m_rareData->m_additionalPixelRatio = ctx.baseAdditionalPixelRatio;

        const float minScale = 1;
        const float maxScale = 4;

        if (m_owner->node() && m_owner->node()->isRunningTransformAnimation()) {
            AnimatedScale animatedScale;

            auto& transitions = m_owner->node()
                                    ->document()
                                    ->animationExecutor()
                                    ->activeTransitions();
            auto iter = transitions.begin();
            while (iter != transitions.end()) {
                if ((*iter)->targetElement() == m_owner->node()) {
                    findAnimationTaskRelatedWithTransformScale(*iter,
                                                               animatedScale);
                }
                iter++;
            }
            auto& animations = m_owner->node()
                                   ->document()
                                   ->animationExecutor()
                                   ->activeAnimations();
            auto iter2 = animations.begin();
            while (iter2 != animations.end()) {
                if (iter2->first->element() == m_owner->node()) {
                    auto& v = iter2->second;
                    auto iter3 = v.begin();
                    while (iter3 != v.end()) {
                        findAnimationTaskRelatedWithTransformScale(
                            *iter3, animatedScale);
                        iter3++;
                    }
                }
                iter2++;
            }

            // A property without a task scales as the style says.
            float transformScaleMaxValue = 1;
            if (animatedScale.transform) {
                transformScaleMaxValue = animatedScale.transform.value();
            } else if (StyleTransformDataGroup* transforms =
                           m_owner->style()->transforms(m_owner)) {
                SkMatrix matrix = ComputedStyle::transformToMatrix(
                    transforms, m_owner->width(), m_owner->height(), m_owner);
                transformScaleMaxValue =
                    std::max(matrix.getScaleX(), matrix.getScaleY());
            }
            if (animatedScale.scale) {
                transformScaleMaxValue *= animatedScale.scale.value();
            } else if (Optional<IndividualScale*> scale =
                           m_owner->style()->scale()) {
                transformScaleMaxValue *= std::max(scale->x(), scale->y());
            }

            if (transformScaleMaxValue < minScale) {
                transformScaleMaxValue = minScale;
            } else if (transformScaleMaxValue > maxScale) {
                transformScaleMaxValue = maxScale;
            }

            m_rareData->m_additionalPixelRatio =
                std::max(ctx.baseAdditionalPixelRatio, transformScaleMaxValue);
            ctx.baseAdditionalPixelRatio =
                std::max(ctx.baseAdditionalPixelRatio,
                         m_rareData->m_additionalPixelRatio);
        } else {
            auto matrix = m_owner->style()->transformsToMatrix(
                m_owner->width(), m_owner->height(), m_owner,
                m_owner->isTransformable());

            int32_t windowWidth = m_owner->node()->window()->innerWidth();
            int32_t windowHeight = m_owner->node()->window()->innerHeight();
            LayoutUnit visibleWidth = m_rareData->m_visibleRect.width();
            LayoutUnit visibleHeight = m_rareData->m_visibleRect.height();
            // additional
#ifndef STARFISH_GRAPHICS_BUFFER_ADDITIONAL_FACTOR_MAX_SCALE
#define STARFISH_GRAPHICS_BUFFER_ADDITIONAL_FACTOR_MAX_SCALE 6
#endif

#ifdef DISABLE_SCALE_OPTIMIZE
            const int32_t minimumScale =
                STARFISH_GRAPHICS_BUFFER_ADDITIONAL_FACTOR_MAX_SCALE;

            if ((!m_rareData->m_visibleRect.isEmpty() &&
                 !m_owner->node()->window()->isInnerSizeEmpty()) &&
                ((visibleWidth > windowWidth * minimumScale) ||
                 (visibleHeight > windowHeight * minimumScale))) {
                int m = std::max(visibleWidth / windowWidth,
                                 visibleHeight / windowHeight);
                float scale = std::min(matrix.getScaleX(), matrix.getScaleY());
                scale = std::min(1.f / m, scale);
                // respect org scale
                m_rareData->m_additionalPixelRatio =
                    std::min(ctx.baseAdditionalPixelRatio, scale);
                ctx.baseAdditionalPixelRatio =
                    std::min(ctx.baseAdditionalPixelRatio,
                             m_rareData->m_additionalPixelRatio);
            } else {
#endif
                float scale = std::max(matrix.getScaleX(), matrix.getScaleY());
                if (scale < minScale) {
                    scale = minScale;
                } else if (scale > maxScale) {
                    scale = maxScale;
                }

                m_rareData->m_additionalPixelRatio =
                    std::max(ctx.baseAdditionalPixelRatio, scale);
                ctx.baseAdditionalPixelRatio =
                    std::max(ctx.baseAdditionalPixelRatio,
                             m_rareData->m_additionalPixelRatio);
#ifdef DISABLE_SCALE_OPTIMIZE
            }
#endif
        }
        if (oldAdditionalPixelRatio != m_rareData->m_additionalPixelRatio) {
            m_owner->node()->webView()->markNeedsPaintingConsiderInRendering();
        }
    } else {
        if (m_rareData) {
            m_rareData->m_additionalPixelRatio = 1;
        }
    }

    auto iter = childContexts().begin();
    while (iter != childContexts().end()) {
        StackingContextChild* child = *iter;
        auto iter2 = child->begin();
        while (iter2 != child->end()) {
            (*iter2)->applyStackingContextPropertiesPostProcessing(ctx);
            iter2++;
        }
        iter++;
    }

    ctx.baseAdditionalPixelRatio = orgBaseAdditionalPixelRatio;
}

class FilterContext : public gc {
public:
    FilterContext(Canvas** origin, StackingContext* owner,
                  StackingContext::PaintingStackingContextContext& ctx)
        : m_origin(origin)
        , m_originCanvas(*origin)
        , m_ownerStackingContext(owner)
        , m_maxRadiusOffset(0.0f)
        , m_nativeImageToApplyFilter(nullptr)
        , m_canvasToApplyFilter(nullptr)
    {
        auto style = m_ownerStackingContext->owner()->style();
        // Filter values are CSS px. A buffer painted through the canvas'
        // matrix has its pixels; one painted unscaled and scaled when drawn
        // back has CSS px (none under a perspective, without a single scale).
        m_scale = 1;
        if (m_ownerStackingContext->needsGraphicsBuffer() ||
            owner->owner()->node()->webView()->needsComposite()) {
            float scale =
                m_originCanvas->currentTransformMatrix().getMaxScale();
            m_scale = scale > 0 ? scale : 1;
        }

        // Each function reaches out from what the ones before drew, the
        // ancestors' after the layer's own: the room adds up. An ancestor's
        // drop-shadow() counts too, as applyAllFilter applies it here.
        auto room = [](FilterFunctions* filters) {
            float total = 0;
            for (auto f : *filters) {
                if (f->type() == FilterFunctionType::BlurFilterFunctionType) {
                    total += static_cast<BlurFilterFunction*>(f)
                                 ->standardDeviation()
                                 .numberData() *
                             2 * 1.8f;
                } else if (f->type() ==
                           FilterFunctionType::DropShadowFilterFunctionType) {
                    // Each side: the offset plus the blur's extent.
                    auto ds = static_cast<DropShadowFilterFunction*>(f);
                    total += (std::max(std::abs(ds->offsetX()),
                                       std::abs(ds->offsetY())) +
                              ShadowBlur::computeKernelSizeAtStdDeviation(
                                  ds->stdDeviation())) *
                             2;
                }
            }
            return total;
        };
        if (style->hasAvailableFilter()) {
            m_maxRadiusOffset = room(style->filter().value());
        }
        for (auto ancestor :
             m_ownerStackingContext->ancestorsThatHasFilters()) {
            m_maxRadiusOffset +=
                room(ancestor->owner()->style()->filter().value());
        }
        m_maxRadiusOffset =
            std::min(ShadowBlur::RADIUS_LIMIT, m_maxRadiusOffset * m_scale);

        if (!m_ownerStackingContext->needsGraphicsBuffer()) {
            LayoutRect rect = m_ownerStackingContext->screenExtent();
            // Already in screen coordinates.
            snapVisibleRectToPixels(rect, LayoutLocation(0, 0));
            LayoutUnit minX = rect.x();
            LayoutUnit maxX = rect.maxX();
            LayoutUnit minY = rect.y();
            LayoutUnit maxY = rect.maxY();

            size_t bufferWidth;
            size_t bufferHeight;
            computeBufferSizeFromVisibleRect(minX, minY, maxX, maxY,
                                             bufferWidth, bufferHeight);

            SkMatrix matrix;
            if (owner->owner()->node()->webView()->needsComposite()) {
                // Only the part of the render target the context paints: a
                // buffer as large as the target, per paint, is megabytes.
                // The owner's own ink is in the rect already
                // (FrameBox::frameVisibleRect) and the margin below holds
                // the rest of its filter's.
                auto& renderTarget = m_originCanvas->renderTargetInfo();
                LayoutRect rect = m_ownerStackingContext->visibleRect();
                for (auto ancestor :
                     m_ownerStackingContext->ancestorsThatHasFilters()) {
                    rect = ancestor->owner()->style()->filter()->inkRect(rect);
                }
                SkRect area = SkRect::MakeXYWH(rect.x(), rect.y(), rect.width(),
                                               rect.height());
                matrix = m_originCanvas->currentTransformMatrix();
                matrix.mapRect(&area);
                area.roundOut(&area);
                if (!area.intersect(SkRect::MakeWH(renderTarget.m_width,
                                                   renderTarget.m_height))) {
                    area.setEmpty();
                }
                m_bufferX = area.x();
                m_bufferY = area.y();
                bufferWidth = area.width();
                bufferHeight = area.height();
                matrix.postTranslate(ceil(m_maxRadiusOffset / 2) - m_bufferX,
                                     ceil(m_maxRadiusOffset / 2) - m_bufferY);
            }

            m_nativeImageToApplyFilter = BufferedNativeImageData::create(
                bufferWidth + ceil(m_maxRadiusOffset),
                bufferHeight + ceil(m_maxRadiusOffset));

            m_canvasToApplyFilter = Canvas::create(
                m_ownerStackingContext->owner()->node()->webView(),
                m_nativeImageToApplyFilter);

            m_canvasToApplyFilter->clearColor(Unit::Color(0, 0, 0, 0));

            m_canvasToApplyFilter->setFont(style->font());
            m_canvasToApplyFilter->setFillColor(style->color());
            m_canvasToApplyFilter->setTextDecorationData(
                m_originCanvas->textDecorationData());

            if (owner->owner()->node()->webView()->needsComposite()) {
                m_canvasToApplyFilter->setMatrix(matrix);
            } else {
                m_canvasToApplyFilter->translate(ceil(m_maxRadiusOffset / 2),
                                                 ceil(m_maxRadiusOffset / 2));
            }

            (*m_origin) = m_canvasToApplyFilter;
        }
    }

    ~FilterContext()
    {
    }

    void changeCurrentCanvasToOriginal()
    {
        (*m_origin) = m_originCanvas;
    }

    void changeCurrentCanvasToApplyFilter()
    {
        if (m_canvasToApplyFilter) {
            (*m_origin) = m_canvasToApplyFilter;
        }
    }

    void applyAllFilter(StackingContext::PaintingStackingContextContext& ctx)
    {
        auto webView = m_ownerStackingContext->owner()->node()->webView();

        uint8_t* buffer;
        size_t width, height, stride;

        if (m_ownerStackingContext->needsGraphicsBuffer()) {
            const auto& info = m_originCanvas->renderTargetInfo();
            buffer = info.m_buffer;
            width = info.m_width;
            height = info.m_height;
            stride = info.m_stride;
        } else {
            buffer = m_nativeImageToApplyFilter->data();
            width = m_nativeImageToApplyFilter->width();
            height = m_nativeImageToApplyFilter->height();
            stride = m_nativeImageToApplyFilter->stride();
        }

        size_t imageStartYPosition = height;
        if (!m_ownerStackingContext->needsGraphicsBuffer()) {
            delete m_canvasToApplyFilter;

            LongTaskFinder t("testing painting result in FilterContext", 1);
            uint32_t* ptr = (uint32_t*)m_nativeImageToApplyFilter->data();
            size_t len = stride * height / 4;
            for (size_t i = 0; i < len; i++) {
                if (ptr[i]) {
                    imageStartYPosition = i * 4 / stride;
                    break;
                }
            }

            if (imageStartYPosition != height) {
                // give a room for blurred image
                auto offset = ceil(m_maxRadiusOffset / 2);
                if ((int)imageStartYPosition - offset > 0) {
                    imageStartYPosition -= offset;
                } else {
                    imageStartYPosition = 0;
                }
            }
        } else {
            // TODO
            imageStartYPosition = 0;
        }

        if (imageStartYPosition != height) {
            auto style = m_ownerStackingContext->owner()->style();
            if (style->hasAvailableFilter()) {
                for (auto filter : *style->filter()) {
                    filter->apply(
                        webView, buffer + imageStartYPosition * stride, width,
                        height - imageStartYPosition, stride, m_scale);
                }
            }

            for (auto ancestor :
                 m_ownerStackingContext->ancestorsThatHasFilters()) {
                style = ancestor->owner()->style();
                for (auto filter : *style->filter()) {
                    filter->apply(
                        webView, buffer + imageStartYPosition * stride, width,
                        height - imageStartYPosition, stride, m_scale);
                }
            }
        }

        if (!m_ownerStackingContext->needsGraphicsBuffer()) {
            if (imageStartYPosition != height) {
                Unit::Rect rect(0, 0, m_nativeImageToApplyFilter->width(),
                                m_nativeImageToApplyFilter->height());
                float offset = ceil(m_maxRadiusOffset / 2);
                m_originCanvas->save();
                if (m_ownerStackingContext->owner()
                        ->node()
                        ->webView()
                        ->needsComposite()) {
                    m_originCanvas->setMatrix(SkMatrix::I());
                }
                m_originCanvas->translate(m_bufferX - offset,
                                          m_bufferY - offset);
                m_originCanvas->drawImage(m_nativeImageToApplyFilter, rect);
                m_originCanvas->restore();
            }
            delete m_nativeImageToApplyFilter;
            (*m_origin) = m_originCanvas;
        }
    }

private:
    Canvas** m_origin;
    Canvas* m_originCanvas;
    StackingContext* m_ownerStackingContext;
    float m_maxRadiusOffset;
    // Where the buffer sits on the render target.
    float m_bufferX = 0;
    float m_bufferY = 0;

    NativeImageData* m_nativeImageToApplyFilter;
    Canvas* m_canvasToApplyFilter;
    // Pixels of the buffers per CSS px.
    float m_scale;
};

static bool canCullChildStackingContextVisit(bool hasClipRect,
                                             const LayoutRect& clipRect,
                                             StackingContext* sCtx,
                                             FrameBox* parentBox,
                                             PaintPassMemos* memos);
static bool childCullClipRect(Canvas* canvas, LayoutRect& out);

void StackingContext::fillGraphicsBufferContents(
    Canvas* canvas, PaintingStackingContextContext& ctx)
{
    canvas->save();

    if (isRootContext()) {
        m_owner->node()->document()->browsingContext()->paintWindowBackground(
            canvas);
    }

    if (owner()->shouldResetTextDecoration()) {
        canvas->resetTextDecorationData();
    } else {
        canvas->mergeTextDecorationData(owner()->style());
    }

    if (owner()->isAbsolutePositioned()) {
        RectData* rect = owner()->style()->clip();
        if (rect) {
            canvas->clip(rect->toRect(owner()->width(), owner()->height()));
        }
    }

    // The clip-path goes after the filter (CSS Masking placement): on a layer
    // the compositor filters, it clips the composited result instead.
    auto shape = owner()->style()->clipPathShape();
    if (shape && !(owner()->style()->hasAvailableFilter() &&
                   Compositor::supportsFilterEffect(
                       m_owner->document()->webView(),
                       canvas->renderTargetInfo().m_width,
                       canvas->renderTargetInfo().m_height))) {
        owner()->clipToClipPathShape(canvas, shape.value());
    }

    bool canRejectPainting =
        canvas->canRejectPainting(StackingContext::visibleRect());
    bool needsComputeOverflow =
        !isRootContext() && !isIFrameStackingContext() &&
        m_owner->isFrameBlockBox() && m_owner->shouldApplyOverflow();
    bool canApplyScroll =
        !ctx.willCompositing ||
        ctx.paintingForCompositingStartingFrom.valueOrNull() != this;
    bool drawBorderAtAnotherPlaceDueToScroll =
        !canApplyScroll && needsRepaintingWhenScrolling();

    if (!canRejectPainting) {
        applyMask(canvas, ctx);
        if (drawBorderAtAnotherPlaceDueToScroll) {
            canvas->save();
            canvas->translate(m_owner->asFrameBlockBox()->scrollLeft(),
                              m_owner->asFrameBlockBox()->scrollTop());
        }
        m_owner->paintBackgroundAndBorders(canvas);
        if (drawBorderAtAnotherPlaceDueToScroll) {
            canvas->restore();
        }
    }
    if (needsComputeOverflow && canApplyScroll) {
        canvas->save();
        m_owner->applyOverflowClip(canvas);
        if (canApplyScroll) {
            ctx.layerScrollX = m_owner->asFrameBlockBox()->scrollLeft();
            ctx.layerScrollY = m_owner->asFrameBlockBox()->scrollTop();
        }
    } else if (drawBorderAtAnotherPlaceDueToScroll) {
        canvas->save();
        auto rt = m_owner->makeRect(BoxValue::PaddingBoxBoxValue);
        LayoutUnit scrollLeft = m_owner->asFrameBlockBox()->scrollLeft();
        LayoutUnit scrollTop = m_owner->asFrameBlockBox()->scrollTop();
        rt.setX(rt.x() + scrollLeft);
        rt.setY(rt.y() + scrollTop);
        canvas->clip(rt);
        // The compositor clips this buffer to the border box plus the
        // outline and shadows, so the rounded corners of the overflow clip
        // have to be cut here, at the scrolled position of the box: the
        // border-box radius path intersected with the padding box, as the
        // non-composited path does.
        m_owner->applyBorderRadiusClippingIfNeeds(
            canvas, LayoutRect(scrollLeft, scrollTop, m_owner->width(),
                               m_owner->height()));
    }

    // Within each stacking context, the following layers are painted in
    // back-to-front order:
    // the background and borders of the element forming the stacking context.
    if (isIFrameStackingContext()) {
        FrameBlockBox* document = m_owner->layoutParent()->asFrameBlockBox();
        FrameBox* iframeBox = m_owner->node()
                                  ->document()
                                  ->browsingContext()
                                  ->sourceElement()
                                  ->frame()
                                  ->asFrameBox();
        auto clipRect = iframeBox->makeRect(BoxValue::PaddingBoxBoxValue);
        HTMLIFrameElement* iframe =
            m_owner->node()->document()->browsingContext()->sourceElement();
        clipRect.setX(clipRect.x() + m_owner->node()
                                         ->document()
                                         ->browsingContext()
                                         ->window()
                                         ->scrollX());
        clipRect.setY(clipRect.y() + m_owner->node()
                                         ->document()
                                         ->browsingContext()
                                         ->window()
                                         ->scrollY());

        if (!needsGraphicsBuffer()) {
            canvas->translate(iframeBox->borderLeft() +
                                  iframeBox->paddingLeft(),
                              iframeBox->borderTop() + iframeBox->paddingTop());
        }

        if (needsGraphicsBuffer()) {
            canvas->save();
            canvas->resetMatrixAndClip();
            m_owner->node()
                ->document()
                ->browsingContext()
                ->paintWindowBackground(canvas);
            canvas->restore();
        } else {
            m_owner->node()
                ->document()
                ->browsingContext()
                ->paintWindowBackground(canvas);
        }
    }

    LayoutRect cullClipRect;
    bool hasCullClip = childCullClipRect(canvas, cullClipRect);

    // the child stacking contexts with negative stack levels (most negative
    // first).
    {
        auto iter = childContexts().begin();
        while (iter != childContexts().end()) {
            StackingContextChild* child = *iter;
            int32_t num = child->at(0)->zIndex();
            if (num >= 0) {
                break;
            }
            auto iter2 = child->begin();
            while (iter2 != child->end()) {
                StackingContext* sCtx = *iter2;
                if (!canCullChildStackingContextVisit(
                        hasCullClip, cullClipRect, sCtx, m_owner, ctx.memos)) {
                    ComputeOverflow<Canvas> r(canvas, sCtx, m_owner, ctx);
                    sCtx->paintStackingContext(canvas, ctx);
                }
                iter2++;
            }
            iter++;
        }
    }

    if (!canRejectPainting) {
        if (m_hasFilterEffect && !Compositor::supportsFilterEffect(
                                     m_owner->document()->webView(),
                                     canvas->renderTargetInfo().m_width,
                                     canvas->renderTargetInfo().m_height)) {
            FilterContext filterContext(&canvas, this, ctx);
            m_owner->paintStackingContextContent(canvas, ctx.memos);
            m_owner->paintOutline(canvas);
            filterContext.applyAllFilter(ctx);
        } else {
            m_owner->paintStackingContextContent(canvas, ctx.memos);
            m_owner->paintOutline(canvas);
        }
    }

    // the child stacking contexts with positive stack levels (least positive
    // first).
    {
        auto iter = childContexts().begin();
        while (iter != childContexts().end()) {
            StackingContextChild* child = *iter;
            int32_t num = child->at(0)->zIndex();
            if (num >= 0) {
                auto iter2 = child->begin();
                while (iter2 != child->end()) {
                    StackingContext* sCtx = *iter2;
                    if (!canCullChildStackingContextVisit(hasCullClip,
                                                          cullClipRect, sCtx,
                                                          m_owner, ctx.memos)) {
                        ComputeOverflow<Canvas> r(canvas, sCtx, m_owner, ctx);
                        sCtx->paintStackingContext(canvas, ctx);
                    }
                    iter2++;
                }
            }
            iter++;
        }
    }

    if (needsComputeOverflow && canApplyScroll) {
        canvas->restore();
    } else if (drawBorderAtAnotherPlaceDueToScroll) {
        canvas->restore();
    }

    paintScrollbar(canvas);

    canvas->restore();
}

void StackingContext::markVisibleRectDirtyInSubtree()
{
    markVisibleRectDirtyUpward();
    m_visibleRectDirty = true;
    for (StackingContextChild* child : childContexts()) {
        for (StackingContext* c : *child) {
            c->markVisibleRectDirtyInSubtree();
        }
    }
}

void StackingContext::collectPrevVisibleRect(
    PrevStackingContextVisibleRectMap& map)
{
    if (!m_isVisibleRectComputedForNonGraphicsLayer || m_visibleRectDirty) {
        return;
    }
    if (!m_rareData || m_owner->isAnonymous()) {
        return;
    }
    Node* nd = m_owner->node();
    if (!nd) {
        return;
    }
    PrevStackingContextVisibleRect info;
    info.ownerFrameRect = m_owner->frameRect();
    info.visibleRect = m_rareData->m_visibleRect;
    info.visibleRectContentOnly = m_visibleRectContentOnly;
    info.wasGraphicsBuffer = m_needsGraphicsBuffer;
    // emplace keeps an outdated mark placed before the teardown.
    map.emplace(nd, info);
}

void StackingContext::restorePrevVisibleRectIfPossible()
{
    if (m_isVisibleRectComputedForNonGraphicsLayer || m_visibleRectDirty) {
        // Live already, or a mutation reached this (fresh) context - both
        // must go through the normal recompute.
        return;
    }
    if (m_owner->isAnonymous()) {
        return;
    }
    Node* nd = m_owner->node();
    if (!nd) {
        return;
    }
    auto& map = nd->webView()->prevStackingContextVisibleRects();
    auto iter = map.find(nd);
    if (iter == map.end()) {
        return;
    }
    const PrevStackingContextVisibleRect& info = iter->second;
    if (info.outdated || info.ownerFrameRect != m_owner->frameRect()) {
        // A mutation the old context missed, or the owner moved or resized
        // across the rebuild.
        return;
    }
    if (info.wasGraphicsBuffer) {
        // Buffered layers keep their unconditional recompute in
        // applyStackingContextProperties: their pass has effects beyond the
        // rect itself, and with the descendants' rects carried over the
        // recompute is a cheap rect composition anyway.
        return;
    }
    ensureRareData()->m_visibleRect = info.visibleRect;
    m_visibleRectContentOnly = info.visibleRectContentOnly;
    m_isVisibleRectComputedForNonGraphicsLayer = true;
}

bool StackingContext::tryFastBufferedLayerVisit(PaintPassMemos* memos)
{
    STARFISH_ASSERT(needsGraphicsBuffer());
    typedef StackingContextPassMemo Memo;
    if (memos) {
        if (Memo* m = memos->m_stackingContext.find(this)) {
            if (m->isComputed(Memo::FastBufferedVisit)) {
                return m->flag(Memo::FastBufferedVisit);
            }
        }
    }
    bool ok = true;
    Frame* f = m_owner->layoutParent();
    while (f) {
        ComputedStyle* st = f->style();
        // Boxes that reset the state keep it at the default; only a merge
        // that is not a known no-op can make the captured value differ.
        if (st && !f->shouldResetTextDecoration()) {
            if (st->m_textDecorationMergeState == 0) {
                // Unknown yet - run one merge on a scratch value purely to
                // classify the style (merge() memoizes the verdict).
                TextDecorationData scratch;
                scratch.merge(st);
            }
            if (st->m_textDecorationMergeState != 1) {
                ok = false;
                break;
            }
        }
        f = f->layoutParent();
    }
    if (ok) {
        ensureRareData()->m_textDecorationData = TextDecorationData();
    }
    if (memos) {
        Memo memo;
        if (Memo* existing = memos->m_stackingContext.find(this)) {
            memo = *existing;
        }
        memo.setFlag(Memo::FastBufferedVisit, ok);
        memos->m_stackingContext.put(this, memo);
    }
    return ok;
}

bool StackingContext::tryFastCaptureBufferedDescendants(PaintPassMemos* memos)
{
    typedef StackingContextPassMemo Memo;
    if (memos) {
        if (Memo* m = memos->m_stackingContext.find(this)) {
            if (m->isComputed(Memo::FastCaptureDescendants)) {
                return m->flag(Memo::FastCaptureDescendants);
            }
        }
    }
    bool ok = true;
    auto iter = childContexts().begin();
    while (ok && iter != childContexts().end()) {
        auto iter2 = (*iter)->begin();
        while (iter2 != (*iter)->end()) {
            StackingContext* c = *iter2;
            if (c->needsGraphicsBuffer()) {
                if (!c->tryFastBufferedLayerVisit(memos)) {
                    ok = false;
                    break;
                }
            } else if (c->subtreeContainsGraphicsBufferLayer(memos)) {
                if (!c->tryFastCaptureBufferedDescendants(memos)) {
                    ok = false;
                    break;
                }
            }
            iter2++;
        }
        iter++;
    }
    if (memos) {
        Memo memo;
        if (Memo* existing = memos->m_stackingContext.find(this)) {
            memo = *existing;
        }
        memo.setFlag(Memo::FastCaptureDescendants, ok);
        memos->m_stackingContext.put(this, memo);
    }
    return ok;
}

LayoutRect StackingContext::cullRectInParentSpace(PaintPassMemos* memos)
{
    typedef StackingContextPassMemo Memo;
    Memo memo;
    if (memos) {
        if (Memo* existing = memos->m_stackingContext.find(this)) {
            if (existing->isComputed(Memo::CullRectInParentSpace)) {
                return existing->m_cullRectInParentSpace;
            }
            memo = *existing;
        }
    }
    STARFISH_ASSERT(parent());
    LayoutRect vr = visibleRect();
    LayoutLocation o =
        m_owner->absolutePointIncludingScroll(parent()->owner(), false);
    vr.setX(vr.x() + o.x());
    vr.setY(vr.y() + o.y());
    if (memos) {
        memo.m_cullRectInParentSpace = vr;
        memo.setFlag(Memo::CullRectInParentSpace, true);
        memos->m_stackingContext.put(this, memo);
    }
    return vr;
}

bool StackingContext::subtreeContainsGraphicsBufferLayer(PaintPassMemos* memos)
{
    typedef StackingContextPassMemo Memo;
    if (memos) {
        if (Memo* m = memos->m_stackingContext.find(this)) {
            if (m->isComputed(Memo::SubtreeContainsGraphicsBufferLayer)) {
                return m->flag(Memo::SubtreeContainsGraphicsBufferLayer);
            }
        }
    }
    bool has = needsGraphicsBuffer();
    if (!has) {
        auto iter = childContexts().begin();
        while (!has && iter != childContexts().end()) {
            auto iter2 = (*iter)->begin();
            while (iter2 != (*iter)->end()) {
                if ((*iter2)->subtreeContainsGraphicsBufferLayer(memos)) {
                    has = true;
                    break;
                }
                iter2++;
            }
            iter++;
        }
    }
    if (memos) {
        Memo memo;
        if (Memo* existing = memos->m_stackingContext.find(this)) {
            memo = *existing;
        }
        memo.setFlag(Memo::SubtreeContainsGraphicsBufferLayer, has);
        memos->m_stackingContext.put(this, memo);
    }
    return has;
}

// Clip-based culling of a child stacking-context visit: when the child's
// subtree visible rect, placed at its position inside parentBox's coordinate
// space (the canvas user space at every ComputeOverflow<Canvas> call site),
// cannot intersect the canvas clip, the whole visit - ComputeOverflow's
// ancestor-path replay plus paintStackingContext - is a no-op and can be
// skipped. Bails to a normal visit whenever geometry is not a plain
// translate (fixed position, transforms) or the visit has side effects
// beyond pixels (graphics-buffer layers capture state during the walk).
static bool canCullChildStackingContextVisit(bool hasClipRect,
                                             const LayoutRect& clipRect,
                                             StackingContext* sCtx,
                                             FrameBox* parentBox,
                                             PaintPassMemos* memos)
{
    if (sCtx->needsGraphicsBuffer()) {
        // The visit would only capture text-decoration state; when that
        // capture has a known-default result it is done directly here.
        return sCtx->tryFastBufferedLayerVisit(memos);
    }
    if (!hasClipRect) {
        return false;
    }
    FrameBox* childBox = sCtx->owner();
    if (childBox->style()->position() == FixedPositionValue) {
        return false;
    }
    if (sCtx->subtreeContainsGraphicsBufferLayer(memos) &&
        !sCtx->tryFastCaptureBufferedDescendants(memos)) {
        return false;
    }
    if (!sCtx->transformMatrix().isIdentity()) {
        return false;
    }
    STARFISH_ASSERT(sCtx->parent() && sCtx->parent()->owner() == parentBox);
    (void)parentBox;
    return !clipRect.intersects(sCtx->cullRectInParentSpace(memos));
}

// Fetches the clip bounding rect for canCullChildStackingContextVisit(),
// inflated by 1 layout unit to absorb fixed-point/device rounding at the
// clip edges.
static bool childCullClipRect(Canvas* canvas, LayoutRect& out)
{
    if (!canvas->clipBoundingRect(out)) {
        return false;
    }
    out =
        LayoutRect(out.x() - 1, out.y() - 1, out.width() + 2, out.height() + 2);
    return true;
}

LayoutRect StackingContext::visibleRect()
{
    if (!m_isVisibleRectComputedForNonGraphicsLayer) {
        // Accumulate painted content into an empty rect first, so the
        // content-only rect (what ancestors compose) is separable from the
        // seeded rect (which keeps the owner's frameVisibleRect as a lower
        // bound for this layer's own consumers, as it always has).
        ensureRareData()->m_visibleRect = LayoutRect(0, 0, 0, 0);
        SkMatrix l = SkMatrix::I();
        Frame::ComputeVisibleRectContext ctx(
            Frame::ComputeVisibleRectContext::GraphicsBufferBySelf, this, l,
            m_rareData->m_visibleRect);
        ctx.contentOnlyExtent = true;
        computeVisibleRect(this, this, ctx);
        m_visibleRectContentOnly = m_rareData->m_visibleRect;
        // Recombine exactly like the seeded traversal did: start from the
        // seed and unite the content into it. Order matters for degenerate
        // (zero-area) seeds - LayoutRect::unite ignores an empty *operand*
        // but replaces an empty *accumulator*, and a zero-height owner kept
        // its 800x0 rect under the old scheme.
        {
            LayoutRect seeded = m_owner->frameVisibleRect();
            seeded.unite(m_visibleRectContentOnly);
            m_rareData->m_visibleRect = seeded;
        }
        m_isVisibleRectComputedForNonGraphicsLayer = true;
    }
    return m_rareData ? m_rareData->m_visibleRect : LayoutRect(0, 0, 0, 0);
}

LayoutRect StackingContext::compositedVisibleRect()
{
    return withCompositedFilterInk(this, visibleRect());
}

LayoutRect StackingContext::visibleRectContentOnly()
{
    visibleRect();
    return m_visibleRectContentOnly;
}

float StackingContext::additionalPixelRatio()
{
    return m_rareData ? m_rareData->m_additionalPixelRatio : 1;
}

static LayoutRect computeScreenRect(StackingContext* ctx)
{
    LayoutRect screenRect(0, 0,
                          ctx->owner()
                              ->node()
                              ->webView()
                              ->mainBrowsingContext()
                              ->window()
                              ->innerWidth(),
                          ctx->owner()
                              ->node()
                              ->webView()
                              ->mainBrowsingContext()
                              ->window()
                              ->innerHeight());
    LayoutRect windowRect = screenRect;

    if (!ctx->owner()
             ->node()
             ->document()
             ->browsingContext()
             ->isTopLevelBrowsingContext()) {
        FrameBox* f = ctx->owner();

        while (f) {
            if (f->isFrameReplaced() &&
                f->asFrameReplaced()->isFrameReplacedIFrame()) {
                break;
            }
            f = f->layoutParent()->asFrameBox();
        }

        if (f) {
            windowRect = f->computeScreenExtent();
        }
    }

    return windowRect;
}

static LayoutRect computeWindowRectOnScreen(StackingContext* ctx)
{
    LayoutRect windowRect = computeScreenRect(ctx);

    if (!ctx->owner()
             ->node()
             ->document()
             ->browsingContext()
             ->isTopLevelBrowsingContext()) {
        FrameBox* f = ctx->owner();

        while (f) {
            if (f->isFrameReplaced() &&
                f->asFrameReplaced()->isFrameReplacedIFrame()) {
                break;
            }
            f = f->layoutParent()->asFrameBox();
        }

        if (f) {
            windowRect = f->computeScreenExtent();
        }
    }
    return windowRect;
}

// Tiles [xStart, xEnd) x [yStart, yEnd) of a GraphicsBufferHolder.
struct GraphicsBufferTileRange {
    size_t xStart;
    size_t xEnd;
    size_t yStart;
    size_t yEnd;

    bool contains(size_t x, size_t y) const
    {
        return xStart <= x && x < xEnd && yStart <= y && y < yEnd;
    }
};

// The tiles that can meet screenRect: every tile whose extent on the screen,
// as the tile loops compute it, intersects screenRect, and a margin of tiles
// around them. The loops still test each of these tiles; this only spares
// them the rest, as a layer can have millions of tiles.
static GraphicsBufferTileRange tilesNearScreenRect(
    StackingContext* sc, GraphicsBufferHolder* holder, LayoutUnit minX,
    LayoutUnit minY, const SkMatrix& screenMatrix, const LayoutRect& screenRect)
{
    size_t wCount = holder->horizontalTileCount();
    size_t hCount = holder->verticalTileCount();
    GraphicsBufferTileRange all = { 0, wCount, 0, hCount };
    if (wCount * hCount <= 1 || holder->additionalPixelRatio() != 1 ||
        screenMatrix.hasPerspective()) {
        return all;
    }
    SkMatrix inverse;
    SkScalar scales[2];
    if (!screenMatrix.invert(&inverse) ||
        !screenMatrix.getMinMaxScales(scales) || !(scales[0] > 0)) {
        return all;
    }

    // The part of the layer under screenRect.
    SkRect area =
        SkRect::MakeXYWH((float)screenRect.x(), (float)screenRect.y(),
                         (float)screenRect.width(), (float)screenRect.height());
    inverse.mapRect(&area);

    // A tile is tested by the bounds of its ink on the screen. They reach
    // past the tile by at most its ink's diagonal there, which is at most
    // that diagonal times scales[1] / scales[0] in the layer.
    double tileWidth = holder->tileBufferWidth() / wCount;
    double tileHeight = holder->tileBufferHeight() / hCount;
    double outset = 0;
    if (sc->hasFilterEffect()) {
        LayoutRect ink = withCompositedFilterInk(sc, LayoutRect(0, 0, 1, 1));
        outset =
            std::max(std::max(-(float)ink.x(), -(float)ink.y()),
                     std::max((float)ink.maxX() - 1, (float)ink.maxY() - 1));
        outset = std::max(outset, 0.0);
    }
    double inkWidth = tileWidth + 2 * outset;
    double inkHeight = tileHeight + 2 * outset;
    double reach = outset +
                   std::sqrt(inkWidth * inkWidth + inkHeight * inkHeight) *
                       ((double)scales[1] / (double)scales[0]) +
                   1;

    // A tile more on each side covers the rounding to tiles.
    auto index = [](double position, double tileSize, double offset,
                    size_t count) -> size_t {
        double i = std::floor(position / tileSize) + offset;
        if (!(i > 0)) {
            return 0;
        }
        return i < count ? (size_t)i : count;
    };
    GraphicsBufferTileRange range;
    range.xStart =
        index(area.left() - reach - (float)minX, tileWidth, -1, wCount);
    range.xEnd =
        index(area.right() + reach - (float)minX, tileWidth, 2, wCount);
    range.yStart =
        index(area.top() - reach - (float)minY, tileHeight, -1, hCount);
    range.yEnd =
        index(area.bottom() + reach - (float)minY, tileHeight, 2, hCount);
    return range;
}

bool canSkipFillGraphicsBufferDueToOpacityIsZero(
    StackingContext* stackingContext)
{
    STARFISH_ASSERT(stackingContext != nullptr);

    if (stackingContext->needsGraphicsBuffer() &&
        stackingContext->owner()->style()->opacity() == 0 &&
        !stackingContext->owner()->isRunningOpacityAnimation()) {
        return true;
    }

    return false;
}

bool StackingContext::fillGraphicsBufferContentsWithoutClipRect()
{
    if (needsGraphicsBuffer()) {
        if (canSkipFillGraphicsBufferDueToOpacityIsZero(this)) {
            return false;
        }

        LayoutRect visibleRect = StackingContext::visibleRect();
        LayoutUnit minX = visibleRect.x();
        LayoutUnit maxX = visibleRect.maxX();
        LayoutUnit minY = visibleRect.y();
        LayoutUnit maxY = visibleRect.maxY();
        size_t bufferWidth;
        size_t bufferHeight;
        computeBufferSizeFromVisibleRect(minX, minY, maxX, maxY, bufferWidth,
                                         bufferHeight);

        if (bufferWidth && bufferHeight) {
            ensureRareData();
            if (!m_rareData->m_graphicsBufferHolder) {
                m_rareData->m_graphicsBufferHolder = new GraphicsBufferHolder(
                    bufferWidth, bufferHeight,
                    m_owner->node()->window()->innerWidth(),
                    m_owner->node()->window()->innerHeight(), this);
            }

            size_t wTileSize =
                m_rareData->m_graphicsBufferHolder->m_tileDataWidth;
            size_t hTileSize =
                m_rareData->m_graphicsBufferHolder->m_tileDataHeight;
            size_t wTextureCount =
                m_rareData->m_graphicsBufferHolder->m_horizontalTileCount;
            size_t hTextureCount =
                m_rareData->m_graphicsBufferHolder->m_verticalTileCount;

            auto screenMatrix = m_owner->computeScreenMatrix(true);
            LayoutRect screenRect = computeScreenRect(this);
            LayoutRect windowRect = computeWindowRectOnScreen(this);
            Optional<LayoutRect> scrollRect;
            if (inScrollWithGraphicsBufferActive()) {
                scrollRect = computeBoxExtent(
                    LayoutRect(0, 0, m_owner->width(), m_owner->height()),
                    m_owner->computeScreenMatrix(false));
            }

            size_t hVisibleTextureStart = hTextureCount;
            size_t hVisibleTextureEnd = 0;
            size_t wVisibleTextureStart = wTextureCount;
            size_t wVisibleTextureEnd = 0;

            // Every tile that can be on the screen is in nearScreen.
            GraphicsBufferTileRange nearScreen =
                tilesNearScreenRect(this, m_rareData->m_graphicsBufferHolder,
                                    minX, minY, screenMatrix, screenRect);

            for (size_t y = nearScreen.yStart; y < nearScreen.yEnd; y++) {
                for (size_t x = nearScreen.xStart; x < nearScreen.xEnd; x++) {
                    size_t tileDataX = x * wTileSize;
                    size_t tileDataY = y * hTileSize;
                    size_t tileDataWidth = std::min(
                        wTileSize,
                        m_rareData->m_graphicsBufferHolder->bufferWidth() -
                            tileDataX);
                    size_t tileDataHeight = std::min(
                        hTileSize,
                        m_rareData->m_graphicsBufferHolder->bufferHeight() -
                            tileDataY);

                    LayoutRect tileExtent = computeBoxExtent(
                        withCompositedFilterInk(
                            this, LayoutRect(minX + (LayoutUnit)tileDataX,
                                             minY + (LayoutUnit)tileDataY,
                                             tileDataWidth, tileDataHeight)),
                        screenMatrix);

                    bool willPaintOnScreen =
                        screenRect.intersects(tileExtent) &&
                        windowRect.intersects(tileExtent);

                    if (scrollRect) {
                        willPaintOnScreen =
                            willPaintOnScreen &&
                            scrollRect.value().intersects(tileExtent);
                    }

                    if (willPaintOnScreen) {
                        wVisibleTextureStart =
                            std::min(wVisibleTextureStart, x);
                        wVisibleTextureEnd =
                            std::max(wVisibleTextureEnd, x + 1);
                        hVisibleTextureStart =
                            std::min(hVisibleTextureStart, y);
                        hVisibleTextureEnd =
                            std::max(hVisibleTextureEnd, y + 1);
                    }
                }
            }

            Scrolling* scrolling = nullptr;
            if (m_owner->isRootElement()) {
                scrolling = m_owner->node()->window()->scrolling();
            } else {
                if (m_owner->node()->isElement() &&
                    m_owner->node()->asElement()->rareMembers()) {
                    scrolling = m_owner->node()
                                    ->asElement()
                                    ->rareMembers()
                                    ->asRareElementMembers()
                                    ->m_scrolling;
                }
            }

            size_t hEarlyPaintingTextureStart = hVisibleTextureStart;
            size_t hEarlyPaintingTextureEnd = hVisibleTextureEnd;
            size_t wEarlyPaintingTextureStart = wVisibleTextureStart;
            size_t wEarlyPaintingTextureEnd = wVisibleTextureEnd;

            if (scrolling) {
                if (scrolling->inVerticalScrollingDown()) {
                    hEarlyPaintingTextureEnd = hVisibleTextureEnd + 1;
                }
                if (hVisibleTextureStart != 0 &&
                    scrolling->inVerticalScrollingUp()) {
                    hEarlyPaintingTextureStart = hVisibleTextureStart - 1;
                }

                if (scrolling->inHorizontalScrollingRight()) {
                    wEarlyPaintingTextureEnd = wVisibleTextureEnd + 1;
                }
                if (wVisibleTextureStart != 0 &&
                    scrolling->inHorizontalScrollingLeft()) {
                    wEarlyPaintingTextureStart = wVisibleTextureStart - 1;
                }
            }

            if (m_owner->node()->isElement() &&
                m_owner->node()->isRunningTransformAnimation()) {
                struct Data {
                    Element* element;
                    size_t* hEarlyPaintingTextureStart;
                    size_t* hEarlyPaintingTextureEnd;
                    size_t* wEarlyPaintingTextureStart;
                    size_t* wEarlyPaintingTextureEnd;
                } d;
                d.element = m_owner->node()->asElement();
                d.hEarlyPaintingTextureStart = &hEarlyPaintingTextureStart;
                d.hEarlyPaintingTextureEnd = &hEarlyPaintingTextureEnd;
                d.wEarlyPaintingTextureStart = &wEarlyPaintingTextureStart;
                d.wEarlyPaintingTextureEnd = &wEarlyPaintingTextureEnd;

                m_owner->node()
                    ->document()
                    ->animationExecutor()
                    ->iterateAnimationTasks(
                        [](ActiveAnimationTask* task, void* data) {
                            Data* d = (Data*)data;
                            if (task->targetElement() == d->element &&
                                task->property() ==
                                    CSSStyleValuePair::KeyKind::Transform &&
                                task->fraction(d->element->document()
                                                   ->browsingContext()
                                                   ->styleResolveStartTick())) {
                                const auto& fromValue =
                                    ((ActiveTransformAnimationTask*)task)
                                        ->decomposedFrom();
                                const auto& toValue =
                                    ((ActiveTransformAnimationTask*)task)
                                        ->decomposedTo();

                                if (fromValue.translateX < toValue.translateX) {
                                    if (*d->wEarlyPaintingTextureStart != 0) {
                                        *d->wEarlyPaintingTextureStart =
                                            *d->wEarlyPaintingTextureStart - 1;
                                    }
                                }
                                if (fromValue.translateX > toValue.translateX) {
                                    *d->wEarlyPaintingTextureEnd =
                                        *d->wEarlyPaintingTextureEnd + 1;
                                }

                                if (fromValue.translateY < toValue.translateY) {
                                    if (*d->hEarlyPaintingTextureStart != 0) {
                                        *d->hEarlyPaintingTextureStart =
                                            *d->hEarlyPaintingTextureStart - 1;
                                    }
                                }
                                if (fromValue.translateY > toValue.translateY) {
                                    *d->hEarlyPaintingTextureEnd =
                                        *d->hEarlyPaintingTextureEnd + 1;
                                }
                            }
                        },
                        &d);
            }

            GraphicsBufferHolder* holder = m_rareData->m_graphicsBufferHolder;

            // Drop the surfaces of the tiles to be neither shown nor painted
            // ahead.
            for (size_t i = holder->m_surfaces.size(); i-- > 0;) {
                size_t tileIndex = holder->m_surfaces[i].tileIndex;
                size_t y = tileIndex / wTextureCount;
                size_t x = tileIndex % wTextureCount;
                bool isVisible =
                    hVisibleTextureStart <= y && y < hVisibleTextureEnd &&
                    wVisibleTextureStart <= x && x < wVisibleTextureEnd;
                bool isEarlyPainting = hEarlyPaintingTextureStart <= y &&
                                       y < hEarlyPaintingTextureEnd &&
                                       wEarlyPaintingTextureStart <= x &&
                                       x < wEarlyPaintingTextureEnd;
                if (!isVisible && !isEarlyPainting) {
                    holder->detachSurfaceAt(tileIndex);
                }
            }

            // Paint the tiles that are missing a surface, in rows.
            size_t yStart =
                std::min(hVisibleTextureStart, hEarlyPaintingTextureStart);
            size_t yEnd =
                std::min(hTextureCount, std::max(hVisibleTextureEnd,
                                                 hEarlyPaintingTextureEnd));
            size_t xStart =
                std::min(wVisibleTextureStart, wEarlyPaintingTextureStart);
            size_t xEnd =
                std::min(wTextureCount, std::max(wVisibleTextureEnd,
                                                 wEarlyPaintingTextureEnd));

            for (size_t y = yStart; y < yEnd; y++) {
                for (size_t x = xStart; x < xEnd; x++) {
                    size_t tileIndex = y * wTextureCount + x;
                    size_t tileDataX = x * wTileSize;
                    size_t tileDataY = y * hTileSize;
                    size_t tileDataWidth = std::min(
                        wTileSize,
                        m_rareData->m_graphicsBufferHolder->tileBufferWidth() -
                            tileDataX);
                    size_t tileDataHeight = std::min(
                        hTileSize,
                        m_rareData->m_graphicsBufferHolder->tileBufferHeight() -
                            tileDataY);

                    bool isVisible =
                        hVisibleTextureStart <= y && y < hVisibleTextureEnd &&
                        wVisibleTextureStart <= x && x < wVisibleTextureEnd;
                    bool isEarlyPainting = hEarlyPaintingTextureStart <= y &&
                                           y < hEarlyPaintingTextureEnd &&
                                           wEarlyPaintingTextureStart <= x &&
                                           x < wEarlyPaintingTextureEnd;

                    if (isVisible || isEarlyPainting) {
                        if (!holder->surfaceAt(tileIndex)) {
                            if (m_owner->document()
                                    ->webView()
                                    ->didFirstRenderingAfterWakeup() &&
                                !isVisible && isEarlyPainting) {
                                auto tick = longTickCount();
                                if (tick - m_owner->node()
                                               ->webView()
                                               ->lastRenderingTick() >
                                    (uint64_t)WebView::
                                            g_fillingGraphicsBufferTileFrameTimeLimitInMS *
                                        1000) {
                                    continue;
                                }
                            }

                            CanvasSurface* canvasSurface =
                                CanvasSurface::create(
                                    m_owner->document()->webView()->renderer(),
                                    tileDataWidth, tileDataHeight,
                                    additionalPixelRatio(),
                                    computeSurfaceFlag(this, tileDataWidth,
                                                       tileDataHeight));
                            Canvas* canvas = Canvas::create(
                                m_owner->node()->webView(), canvasSurface);

                            canvas->setTextDecorationData(
                                m_rareData->m_textDecorationData);

                            // give empty repaint region
                            // this stage. we will just filling empty tiles
                            // if
                            // needed
                            RepaintRegion rr;
                            StackingContext::PaintingStackingContextContext ctx(
                                true,
                                m_owner->node()
                                    ->webView()
                                    ->m_prevDrawnStackingContextInfo,
                                LayoutRect(0, 0, 0, 0), rr, 0, 0,
                                m_owner->node()->webView()->paintPassMemos());
                            ctx.paintingForCompositingStartingFrom = this;

                            ctx.layerBaseX = tileDataX;
                            ctx.layerBaseY = tileDataY;

                            ctx.layerClipRect =
                                LayoutRect(0, 0, canvasSurface->width(),
                                           canvasSurface->height());

                            canvas->translate(-minX, -minY);
                            canvas->translate(-ctx.layerBaseX, -ctx.layerBaseY);

                            fillGraphicsBufferContents(canvas, ctx);
                            delete canvas;
                            canvasSurface->unmapBufferAndNotifyUpdatedRegion(
                                0, 0, canvasSurface->bufferWidth(),
                                canvasSurface->bufferHeight());

                            holder->setSurfaceAt(tileIndex, canvasSurface);
                        }
                    }
                }
            }
        }
    }

    return false;
}

bool StackingContext::fillGraphicsBufferContents(
    PaintingStackingContextContext& globalCtx)
{
    if (!needsGraphicsBuffer()) {
        return false;
    }

    bool drawnSomething = false;
    LayoutRect visibleRect = StackingContext::visibleRect();
    LayoutUnit minX = visibleRect.x();
    LayoutUnit maxX = visibleRect.maxX();
    LayoutUnit minY = visibleRect.y();
    LayoutUnit maxY = visibleRect.maxY();

    size_t bufferWidth;
    size_t bufferHeight;
    computeBufferSizeFromVisibleRect(minX, minY, maxX, maxY, bufferWidth,
                                     bufferHeight);

    if (canSkipFillGraphicsBufferDueToOpacityIsZero(this)) {
        return false;
    }

    if (bufferWidth == 0 || bufferHeight == 0) {
        return false;
    }

    LayoutRect deviceLayerClipRect;

    // A filter that came to read neighbouring pixels needs the tiles as one
    // image: the holder is made again.
    const bool wholeImage = filterNeedsWholeImage(this);
    if (m_rareData->m_graphicsBufferHolder == nullptr ||
        m_rareData->m_graphicsBufferHolder->bufferWidth() != bufferWidth ||
        m_rareData->m_graphicsBufferHolder->bufferHeight() != bufferHeight ||
        m_rareData->m_graphicsBufferHolder->additionalPixelRatio() !=
            additionalPixelRatio() ||
        m_rareData->m_graphicsBufferHolder->m_wholeImage != wholeImage) {
        bool reuse = false;
        auto iter =
            globalCtx.prevDrawnStackingContextInfoMap.find(m_owner->node());
        if (iter != globalCtx.prevDrawnStackingContextInfoMap.end()) {
            if (iter->second.graphicsBufferHolder &&
                iter->second.graphicsBufferHolder->bufferWidth() ==
                    bufferWidth &&
                iter->second.graphicsBufferHolder->bufferHeight() ==
                    bufferHeight &&
                iter->second.graphicsBufferHolder->additionalPixelRatio() ==
                    additionalPixelRatio() &&
                iter->second.graphicsBufferHolder->m_wholeImage == wholeImage) {
                reuse = true;
                m_rareData->m_graphicsBufferHolder =
                    iter->second.graphicsBufferHolder;
                iter.value().graphicsBufferHolder = nullptr;
            } else {
                if (iter->second.graphicsBufferHolder) {
                    iter->second.graphicsBufferHolder->flushSurfaces();
                    iter.value().graphicsBufferHolder = nullptr;
                }
            }
        }

        if (!reuse) {
            m_rareData->m_graphicsBufferHolder = new GraphicsBufferHolder(
                bufferWidth, bufferHeight,
                m_owner->node()->window()->innerWidth(),
                m_owner->node()->window()->innerHeight(), this);
        }
    } else {
        auto iter =
            globalCtx.prevDrawnStackingContextInfoMap.find(m_owner->node());
        if (iter != globalCtx.prevDrawnStackingContextInfoMap.end()) {
            iter.value().graphicsBufferHolder = nullptr;
        }
    }

    size_t wTileSize = m_rareData->m_graphicsBufferHolder->m_tileDataWidth;
    size_t hTileSize = m_rareData->m_graphicsBufferHolder->m_tileDataHeight;
    size_t wTextureCount =
        m_rareData->m_graphicsBufferHolder->m_horizontalTileCount;

    auto screenMatrix = m_owner->computeScreenMatrix(true);

    LayoutRect screenRect = computeScreenRect(this);
    LayoutRect windowRect = computeWindowRectOnScreen(this);
    Optional<LayoutRect> scrollRect;
    if (inScrollWithGraphicsBufferActive()) {
        scrollRect = computeBoxExtent(
            LayoutRect(0, 0, m_owner->width(), m_owner->height()),
            m_owner->computeScreenMatrix(false));
    }
    GraphicsBufferHolder* holder = m_rareData->m_graphicsBufferHolder;
    // Every tile that can be on the screen is in nearScreen; outside it only
    // the tiles that have a surface need a look.
    GraphicsBufferTileRange nearScreen =
        tilesNearScreenRect(this, holder, minX, minY, screenMatrix, screenRect);
    {
        LayoutRect layerClipRect = globalCtx.repaintRegion[owner()->node()];
        for (size_t i = holder->m_surfaces.size(); i-- > 0;) {
            size_t tileIndex = holder->m_surfaces[i].tileIndex;
            size_t y = tileIndex / wTextureCount;
            size_t x = tileIndex % wTextureCount;
            if (nearScreen.contains(x, y)) {
                continue;
            }
            size_t tileDataX = x * wTileSize;
            size_t tileDataY = y * hTileSize;
            size_t tileDataWidth =
                std::min(wTileSize, holder->tileBufferWidth() - tileDataX);
            size_t tileDataHeight =
                std::min(hTileSize, holder->tileBufferHeight() - tileDataY);
            if (!layerClipRect.isEmpty() &&
                layerClipRect.intersects(LayoutRect(
                    (LayoutUnit)tileDataX + minX, (LayoutUnit)tileDataY + minY,
                    tileDataWidth, tileDataHeight))) {
                holder->detachSurfaceAt(tileIndex);
            }
        }
    }

    for (size_t y = nearScreen.yStart; y < nearScreen.yEnd; y++) {
        for (size_t x = nearScreen.xStart; x < nearScreen.xEnd; x++) {
            size_t tileIndex = y * wTextureCount + x;
            size_t tileDataX = x * wTileSize;
            size_t tileDataY = y * hTileSize;
            size_t tileDataWidth =
                std::min(wTileSize,
                         m_rareData->m_graphicsBufferHolder->tileBufferWidth() -
                             tileDataX);
            size_t tileDataHeight = std::min(
                hTileSize,
                m_rareData->m_graphicsBufferHolder->tileBufferHeight() -
                    tileDataY);

            LayoutRect tileExtent = computeBoxExtent(
                withCompositedFilterInk(
                    this, LayoutRect(minX + (LayoutUnit)tileDataX,
                                     minY + (LayoutUnit)tileDataY,
                                     tileDataWidth, tileDataHeight)),
                screenMatrix);

            bool willPaintOnScreen = screenRect.intersects(tileExtent) &&
                                     windowRect.intersects(tileExtent);
            if (scrollRect) {
                willPaintOnScreen = willPaintOnScreen &&
                                    scrollRect.value().intersects(tileExtent);
            }

            LayoutRect layerClipRect = globalCtx.repaintRegion[owner()->node()];
            bool isOverlappedWithScreenClipRect =
                !layerClipRect.isEmpty() &&
                layerClipRect.intersects(LayoutRect(
                    (LayoutUnit)tileDataX + minX, (LayoutUnit)tileDataY + minY,
                    tileDataWidth, tileDataHeight));
            layerClipRect.setX(layerClipRect.x() - (LayoutUnit)tileDataX -
                               minX);
            layerClipRect.setY(layerClipRect.y() - (LayoutUnit)tileDataY -
                               minY);

            if (isOverlappedWithScreenClipRect && !willPaintOnScreen) {
                holder->detachSurfaceAt(tileIndex);
            } else if (willPaintOnScreen) {
                bool gotNewBuffer = false;
                if (!holder->surfaceAt(tileIndex)) {
                    holder->setSurfaceAt(
                        tileIndex,
                        CanvasSurface::create(
                            m_owner->document()->webView()->renderer(),
                            tileDataWidth, tileDataHeight,
                            additionalPixelRatio(),
                            computeSurfaceFlag(this, tileDataWidth,
                                               tileDataHeight)));
                    gotNewBuffer = true;
                }

                if (isOverlappedWithScreenClipRect || gotNewBuffer) {
                    CanvasSurface* canvasSurface =
                        holder->surfaceAt(tileIndex).value();
                    Canvas* canvas = Canvas::create(m_owner->node()->webView(),
                                                    canvasSurface);

                    canvas->setTextDecorationData(
                        m_rareData->m_textDecorationData);

                    StackingContext::PaintingStackingContextContext ctx(
                        true, globalCtx.prevDrawnStackingContextInfoMap,
                        globalCtx.screenClipRect, globalCtx.repaintRegion,
                        globalCtx.scrollX, globalCtx.scrollY, globalCtx.memos);
                    ctx.paintingForCompositingStartingFrom = this;
                    ctx.layerBaseX = tileDataX;
                    ctx.layerBaseY = tileDataY;

                    bool needsInitialClip = false;
                    ctx.layerClipRect = LayoutRect(0, 0, canvasSurface->width(),
                                                   canvasSurface->height());

                    if (isOverlappedWithScreenClipRect && !gotNewBuffer) {
                        ctx.layerClipRect = layerClipRect;
                        needsInitialClip = true;

                        if (ctx.layerClipRect.x() <= 0 &&
                            ctx.layerClipRect.y() <= 0 &&
                            ctx.layerClipRect.maxX() >=
                                (int)canvasSurface->width() &&
                            ctx.layerClipRect.maxY() >=
                                (int)canvasSurface->height()) {
                            needsInitialClip = false;
                            ctx.layerClipRect =
                                LayoutRect(0, 0, canvasSurface->width(),
                                           canvasSurface->height());
                        }
                    } else if (isOverlappedWithScreenClipRect || gotNewBuffer) {
                    } else {
                        ctx.layerClipRect = LayoutRect(0, 0, 0, 0);
                        needsInitialClip = true;
                    }

                    if (needsInitialClip) {
                        deviceLayerClipRect =
                            canvas->pixelSnappedClip(ctx.layerClipRect);
                    } else {
                        deviceLayerClipRect =
                            LayoutRect(0, 0, canvasSurface->bufferWidth(),
                                       canvasSurface->bufferHeight());
                    }
                    canvas->translate(-minX, -minY);
                    canvas->translate(-ctx.layerBaseX, -ctx.layerBaseY);

                    ComputedStyle* cs = owner()->node()->style();
                    bool canSkipClear =
                        gotNewBuffer ||
                        (!isRootContext() && !isIFrameStackingContext() &&
                         !cs->backgroundColor()
                              .hasAlpha() && // if bg-color is solid
                         cs->outlineColor().isTransparent() && // no outline
                         !cs->boxShadow());                    // no shadow

                    if (!canSkipClear) {
                        if (needsInitialClip) {
                            canvas->clearColor(Unit::Color(0, 0, 0, 0));
                        } else if (!gotNewBuffer) {
                            memset(canvas->renderTargetInfo().m_buffer, 0,
                                   canvas->renderTargetInfo().m_stride *
                                       canvas->renderTargetInfo().m_height);
                        }
                    }

                    fillGraphicsBufferContents(canvas, ctx);
                    delete canvas;

                    deviceLayerClipRect = LayoutRect::overlappedRect(
                        deviceLayerClipRect,
                        LayoutRect(0, 0,
                                   (LayoutUnit)canvasSurface->bufferWidth(),
                                   (LayoutUnit)canvasSurface->bufferHeight()));

                    if ((bool)deviceLayerClipRect.width() ||
                        (bool)deviceLayerClipRect.height()) {
                        canvasSurface->unmapBufferAndNotifyUpdatedRegion(
                            (int)deviceLayerClipRect.x(),
                            (int)deviceLayerClipRect.y(),
                            (int)deviceLayerClipRect.width(),
                            (int)deviceLayerClipRect.height());
                    } else {
                        canvasSurface->unmapBufferAndNotifyUpdatedRegion(0, 0,
                                                                         0, 0);
                    }

                    drawnSomething = true;
                }
            }
        }
    }

    return drawnSomething;
}

void StackingContext::paintStackingContext(Canvas* canvas,
                                           PaintingStackingContextContext& ctx)
{
    if (needsGraphicsBuffer()) {
        ensureRareData()->m_textDecorationData = canvas->textDecorationData();
        return;
    }

    {
        // draw debug rect
        // canvas->save();
        // canvas->setFillColor(Color(0, 0, 255, 64));
        // canvas->drawRect(visibleRect);
        // canvas->restore();
    }

    float opacity = owner()->style()->opacity();

    if (opacity == 0) {
        // invisible from here
        return;
    }

    // Unless the compositor applies them to the layer this paints into.
    const bool appliesFilters =
        m_hasFilterEffect &&
        !Compositor::supportsFilterEffect(m_owner->document()->webView(),
                                          canvas->renderTargetInfo().m_width,
                                          canvas->renderTargetInfo().m_height);

    canvas->save();

    if (owner()->style()->mixBlendMode() != BlendMode::Normal) {
        canvas->setCompositeOperator(CanvasCompositeOperator::SourceOver,
                                     owner()->style()->mixBlendMode());
    }

    if (opacity != 1) {
        canvas->beginOpacityLayer(owner()->style()->opacity(), visibleRect());
    }

    {
        SkMatrix m = transformMatrix();

        if (!m.isIdentity()) {
            SkMatrix test;
            bool testResult = m_rareData->m_matrix.invert(&test);
            if (!testResult) {
                // ignorePaintingDueToInvalidMatrix
                if (owner()->style()->opacity() != 1) {
                    canvas->endOpacityLayer();
                }
                canvas->restore();
                return;
            }
            LayoutLocation to = transformOrigin();
            canvas->translate(to.x(), to.y());
            canvas->postMatrix(m);
            canvas->translate(-to.x(), -to.y());
        }
    }

    if (owner()->shouldResetTextDecoration()) {
        canvas->resetTextDecorationData();
    } else {
        canvas->mergeTextDecorationData(owner()->style());
    }

    if (owner()->style()->visibility() ==
        VisibilityValue::HiddenVisibilityValue) {
        canvas->setVisible(false);
    } else {
        canvas->setVisible(true);
    }

    if (owner()->isAbsolutePositioned()) {
        RectData* rect = owner()->style()->clip();
        if (rect) {
            canvas->clip(rect->toRect(owner()->width(), owner()->height()));
        }
    }

    if (auto shape = owner()->style()->clipPathShape()) {
        owner()->clipToClipPathShape(canvas, shape.value());
    }

    bool canRejectPainting;
    if (owner()->shouldApplyOverflow() && owner()->overflowClipIsWithinBox()) {
        canRejectPainting =
            canvas->canRejectPainting(m_owner->frameVisibleRect());
    } else {
        canRejectPainting =
            canvas->canRejectPainting(StackingContext::visibleRect());
    }

    applyMask(canvas, ctx);

    if (!canRejectPainting) {
        if (appliesFilters) {
            FilterContext filterContext(&canvas, this, ctx);
            m_owner->paintBackgroundAndBorders(canvas);
            filterContext.applyAllFilter(ctx);
        } else {
            m_owner->paintBackgroundAndBorders(canvas);
        }
    }

    // Within each stacking context, the following layers are painted in
    // back-to-front order:
    // the background and borders of the element forming the stacking context.
    if (isIFrameStackingContext()) {
        FrameBlockBox* document = m_owner->layoutParent()->asFrameBlockBox();
        FrameBox* iframeBox = m_owner->node()
                                  ->document()
                                  ->browsingContext()
                                  ->sourceElement()
                                  ->frame()
                                  ->asFrameBox();
        auto clipRect = iframeBox->makeRect(BoxValue::PaddingBoxBoxValue);
        HTMLIFrameElement* iframe =
            m_owner->node()->document()->browsingContext()->sourceElement();
        clipRect.setX(clipRect.x() + m_owner->node()
                                         ->document()
                                         ->browsingContext()
                                         ->window()
                                         ->scrollX());
        clipRect.setY(clipRect.y() + m_owner->node()
                                         ->document()
                                         ->browsingContext()
                                         ->window()
                                         ->scrollY());
        canvas->clip(clipRect);
        canvas->translate(iframeBox->borderLeft() + iframeBox->paddingLeft(),
                          iframeBox->borderTop() + iframeBox->paddingTop());

        if (needsGraphicsBuffer()) {
            canvas->save();
            canvas->resetMatrixAndClip();

            m_owner->node()
                ->document()
                ->browsingContext()
                ->paintWindowBackground(canvas);
            canvas->restore();
        } else {
            m_owner->node()
                ->document()
                ->browsingContext()
                ->paintWindowBackground(canvas);
        }
    }

    bool wasTranslateAppliedDueToScroll = false;
    if (owner()->shouldApplyOverflow()) {
        m_owner->applyOverflowClip(canvas);
        if (m_owner->isFrameBlockBox()) {
            wasTranslateAppliedDueToScroll = true;
            canvas->save();
            canvas->translate(-m_owner->asFrameBlockBox()->scrollLeft(),
                              -m_owner->asFrameBlockBox()->scrollTop());
        }
    }

    LayoutRect cullClipRect;
    bool hasCullClip = childCullClipRect(canvas, cullClipRect);

    // the child stacking contexts with negative stack levels (most negative
    // first).
    {
        auto iter = childContexts().begin();
        while (iter != childContexts().end()) {
            StackingContextChild* child = *iter;
            int32_t num = child->at(0)->zIndex();
            if (num >= 0) {
                break;
            }
            auto iter2 = child->begin();
            while (iter2 != child->end()) {
                StackingContext* sCtx = *iter2;
                if (!canCullChildStackingContextVisit(
                        hasCullClip, cullClipRect, sCtx, m_owner, ctx.memos)) {
                    ComputeOverflow<Canvas> r(canvas, sCtx, m_owner, ctx);
                    sCtx->paintStackingContext(canvas, ctx);
                }
                iter2++;
            }
            iter++;
        }
    }

    if (!canRejectPainting) {
        if (appliesFilters) {
            FilterContext filterContext(&canvas, this, ctx);
            m_owner->paintStackingContextContent(canvas, ctx.memos);
            m_owner->paintOutline(canvas);
            filterContext.applyAllFilter(ctx);
        } else {
            m_owner->paintStackingContextContent(canvas, ctx.memos);
            m_owner->paintOutline(canvas);
        }
    }

    // the child stacking contexts with positive stack levels (least positive
    // first).
    {
        auto iter = childContexts().begin();
        while (iter != childContexts().end()) {
            StackingContextChild* child = *iter;
            int32_t num = child->at(0)->zIndex();
            if (num >= 0) {
                auto iter2 = child->begin();
                while (iter2 != child->end()) {
                    StackingContext* sCtx = *iter2;
                    if (!canCullChildStackingContextVisit(hasCullClip,
                                                          cullClipRect, sCtx,
                                                          m_owner, ctx.memos)) {
                        ComputeOverflow<Canvas> r(canvas, sCtx, m_owner, ctx);
                        sCtx->paintStackingContext(canvas, ctx);
                    }
                    iter2++;
                }
            }
            iter++;
        }
    }

    if (wasTranslateAppliedDueToScroll) {
        canvas->restore();
    }

    if (opacity != 1) {
        canvas->endOpacityLayer();
    }

    paintScrollbar(canvas);

    canvas->restore();
}

void StackingContext::paintScrollbar(Canvas* canvas)
{
    if (isIFrameStackingContext()) {
        HTMLIFrameElement* iframe =
            m_owner->node()->document()->browsingContext()->sourceElement();
        if (!iframe->scrolling()->toASCIILower()->equals("no")) {
            canvas->save();
            canvas->translate(m_owner->node()
                                  ->document()
                                  ->browsingContext()
                                  ->window()
                                  ->scrollX(),
                              m_owner->node()
                                  ->document()
                                  ->browsingContext()
                                  ->window()
                                  ->scrollY());
            FrameBlockBox* document =
                m_owner->layoutParent()->asFrameBlockBox();
            if (!needsGraphicsBuffer()) {
                Scrolling::paintScrollbars<Canvas*>(
                    m_owner->node()
                        ->document()
                        ->browsingContext()
                        ->window()
                        ->scrolling(),
                    canvas, document, document->appliedOverflowX(),
                    document->appliedOverflowY());
            }
            canvas->restore();
        }
    } else if (!isRootContext()) {
        if (m_owner->shouldApplyOverflow() && m_owner->node() &&
            m_owner->node()->isElement() && m_owner->isFrameBlockBox() &&
            !needsComposite()) {
            Scrolling::paintScrollbars<Canvas*>(
                m_owner->node()->asElement()->rareMembers()
                    ? m_owner->node()->asElement()->rareMembers()->m_scrolling
                    : nullptr,
                canvas, m_owner->asFrameBlockBox(), m_owner->appliedOverflowX(),
                m_owner->appliedOverflowY());
        }
    }
}

void StackingContext::compositeScrollbar(Compositor* compositor)
{
    if (isIFrameStackingContextOwner()) {
        if (m_childContexts.size()) {
            StackingContext* childCtx = m_childContexts[0]->at(0);
            if (childCtx->needsGraphicsBuffer()) {
                auto bc = m_owner->node()
                              ->asHTMLIFrameElement()
                              ->contentDocument()
                              ->browsingContext();
                compositor->translate(
                    m_owner->borderLeft() + m_owner->paddingLeft(),
                    m_owner->borderTop() + m_owner->paddingTop());
                FrameBlockBox* mainFrame =
                    bc->document()->frame()->asFrameBlockBox();
                Scrolling::paintScrollbars<Compositor*>(
                    m_owner->node()
                        ->document()
                        ->browsingContext()
                        ->window()
                        ->scrolling(),
                    compositor, mainFrame, mainFrame->appliedOverflowX(),
                    mainFrame->appliedOverflowY());
            }
        }
    } else if (!isRootContext()) {
        if (needsToDrawScrollbar()) {
            Scrolling::paintScrollbars<Compositor*>(
                m_owner->node()->asElement()->rareMembers()
                    ? m_owner->node()->asElement()->rareMembers()->m_scrolling
                    : nullptr,
                compositor, m_owner->asFrameBlockBox(),
                m_owner->appliedOverflowX(), m_owner->appliedOverflowY());
        }
    }
}

// The compositor passes for a filter list, in its order (Filter Effects 1:
// each function takes the result of the one before).
static void addFilterOperations(FilterFunctions* filters, bool withDropShadows,
                                std::vector<Compositor::FilterOperation>& out)
{
    for (auto f : *filters) {
        Compositor::FilterOperation op = {};
        switch (f->type()) {
        case FilterFunctionType::BlurFilterFunctionType:
            op.kind = Compositor::FilterOperation::Blur;
            op.values[0] = static_cast<BlurFilterFunction*>(f)
                               ->standardDeviation()
                               .numberData();
            if (op.values[0] <= 0) {
                continue;
            }
            break;
        case FilterFunctionType::DropShadowFilterFunctionType: {
            if (!withDropShadows) {
                continue;
            }
            auto shadow = static_cast<DropShadowFilterFunction*>(f);
            const Unit::Color& c = shadow->color();
            if (!c.a()) {
                continue;
            }
            op.kind = Compositor::FilterOperation::DropShadow;
            op.values[0] = shadow->offsetX();
            op.values[1] = shadow->offsetY();
            op.values[2] = shadow->stdDeviation();
            op.values[3] = c.r() / 255.f;
            op.values[4] = c.g() / 255.f;
            op.values[5] = c.b() / 255.f;
            op.values[6] = c.a() / 255.f;
        } break;
        case FilterFunctionType::SVGUrlFilterFunctionType:
            // Rendered by the SVG filter path.
            continue;
        default:
            if (static_cast<ColorFilterFunction*>(f)->isIdentity()) {
                continue;
            }
            op.kind = Compositor::FilterOperation::ColorMatrix;
            static_cast<ColorFilterFunction*>(f)->colorMatrix(op.values);
            break;
        }
        out.push_back(op);
    }
}

void StackingContext::compositeStackingContext(
    Compositor* compositor,
    std::vector<Compositor::FilterOperation>& filterOperations)
{
    STARFISH_ASSERT(compositor != nullptr);
    STARFISH_ASSERT(needsComposite());

    // A layer may stay composited even while fully hidden by visibility:hidden
    // -- e.g. when an active transition/animation on the element forces
    // compositing (see computeStackingContextProperties), overriding the
    // visibility cull. The composite-draw path does not otherwise honor
    // visibility, so its cached buffer keeps being blitted. That is how the
    // YouTube progress ("position") bar, hidden via visibility:hidden on its
    // own composited layer, stays painted over the video. Skip drawing when the
    // owner and its whole subtree are hidden.
    if (!owner()->contentSurface() &&
        owner()->style()->visibility() == HiddenVisibilityValue) {
        bool everyDescendantHidden = true;
        owner()->iterateChildFrameBox([&everyDescendantHidden](FrameBox* fb) {
            if (!fb->isAnonymous() &&
                fb->style()->visibility() != HiddenVisibilityValue) {
                everyDescendantHidden = false;
            }
        });
        if (everyDescendantHidden) {
            owner()->didCullStackingContext();
            return;
        }
    }

    LayoutRect visibleRect = StackingContext::visibleRect();
    LayoutUnit minX = visibleRect.x();
    LayoutUnit maxX = visibleRect.maxX();
    LayoutUnit minY = visibleRect.y();
    LayoutUnit maxY = visibleRect.maxY();

    // An SC with an empty visible rect has no tiles to draw; unless it
    // composites through another channel (video/canvas contentSurface,
    // compositor-drawn background, iframe child-document background or
    // scrollbars, own scrollbars via shouldApplyOverflow), the rest of this
    // function is pure setup overhead. Skip before the matrix computations.
    if (visibleRect.isEmpty() && !owner()->contentSurface() &&
        !isOwnerBackgroundDrawnByCompositor() &&
        !isIFrameStackingContextOwner() &&
        !(m_owner->isFrameBlockBox() && m_owner->shouldApplyOverflow())) {
        owner()->didCullStackingContext();
        return;
    }

    auto screenMatrix = m_owner->computeScreenMatrix(true);
    LayoutRect screenRect = computeScreenRect(this);
    LayoutRect stackingContextExtent =
        computeBoxExtent(compositedVisibleRect(), screenMatrix);
    // stacking context owner's bg-color is excluded from visibleRect so the
    // buffer is sized to content only; compositor draws it directly
    bool isOwnerBackgroundDrawnByCompositor =
        this->isOwnerBackgroundDrawnByCompositor();

    if (!stackingContextExtent.intersects(screenRect)) {
        bool needsCompositeAnyWay = false;
        if (inScrollWithGraphicsBufferActive()) {
            auto clr = owner()->style()->backgroundColor();
            if (!clr.isTransparent()) {
                needsCompositeAnyWay = true;
            }
        }
        if (owner()->contentSurface()) {
            needsCompositeAnyWay = true;
        }
        if (isOwnerBackgroundDrawnByCompositor) {
            needsCompositeAnyWay = true;
        }
        if (!needsCompositeAnyWay) {
            owner()->didCullStackingContext();
            return;
        }
    }

    size_t bufferWidth;
    size_t bufferHeight;
    computeBufferSizeFromVisibleRect(minX, minY, maxX, maxY, bufferWidth,
                                     bufferHeight);

    bool thereIsNoBufferBecauseThereIsNoVisibleContent =
        !bufferWidth || !bufferHeight;

    ComputedStyle* ownerStyle = m_owner->style();
    STARFISH_ASSERT(ownerStyle != nullptr);

    FrameBox* parentBox = parent() ? parent()->owner() : nullptr;

    if (isIFrameStackingContextOwner()) {
        if (m_childContexts.size()) {
            StackingContext* childCtx = m_childContexts[0]->at(0);
            STARFISH_ASSERT(childCtx != nullptr);

            auto bc = m_owner->node()
                          ->asHTMLIFrameElement()
                          ->contentDocument()
                          ->browsingContext();
            auto bgColor = bc->hasWindowBackgroundColor();

            // shortcut: a composited inner root never draws its canvas
            // colour (its buffer leaves it out, FrameBox::paintBackground);
            // only a composited iframe draws it here. A filter on an iframe
            // document's root element, which composites that root, so drops
            // the document's canvas background otherwise. Fill it from the
            // inner root's composite, before its own transform and under its
            // opacity, if pages need it.
            if (bgColor.first || visibleRect.isEmpty()) {
                if (bgColor.second.a()) {
                    ComputeOverflow<Compositor> r(compositor, this,
                                                  parent()->owner());
                    SkMatrix test;
                    if (r.canvasOrCompositor()->currentTransformMatrix().invert(
                            &test)) {
                        compositor->save();
                        compositor->setFillColor(bgColor.second);
                        compositor->drawRect(LayoutRect(
                            m_owner->borderLeft() + m_owner->paddingLeft(),
                            m_owner->borderTop() + m_owner->paddingTop(),
                            m_owner->contentWidth(), m_owner->contentHeight()));
                        compositor->restore();
                    }
                }
            }
        }
    }

    ComputeOverflow<Compositor> r(compositor, this, parentBox);

    // If current matrix is invalid, we could not composite StackckingContext
    SkMatrix test;
    if (!r.canvasOrCompositor()->currentTransformMatrix().invert(&test)) {
        owner()->didCullStackingContext();
        return;
    }

    // CSS Masking applies an element's mask to its rendered descendants too,
    // so the masks of all masked ancestors multiply into this context's
    // pixels. Overlapping composited descendants still require group
    // compositing to apply a mask only once to their combined pixels.
    // shortcut: only the two nearest masks are applied, deeper nesting drops
    // the outer ones; collect more if a backend can sample them.
    StackingContext* maskContexts[Compositor::maxMaskSurfaces];
    CanvasSurface* compositingMasks[Compositor::maxMaskSurfaces];
    // Maps this context's local coordinates to each mask owner's. It is a
    // full affine map: a rotated or skewed descendant must sample the mask
    // along its own axes, not along the mask owner's.
    SkMatrix maskMatrices[Compositor::maxMaskSurfaces];
    size_t compositingMaskCount = 0;
    for (StackingContext* maskContext = this;
         maskContext && compositingMaskCount < Compositor::maxMaskSurfaces;
         maskContext = maskContext->parent()) {
        if (maskContext->owner()->isFrameSVGBox() ||
            !maskContext->owner()->style()->maskLayerSize()) {
            continue;
        }
        maskContext->updateMaskSurface();
        if (!maskContext->maskSurface()) {
            continue;
        }
        SkMatrix& maskMatrix = maskMatrices[compositingMaskCount];
        maskMatrix.reset();
        if (maskContext != this) {
            SkMatrix maskInverse;
            if (maskContext->owner()->computeScreenMatrix(false).invert(
                    &maskInverse)) {
                SkPoint points[] = { SkPoint::Make(0, 0), SkPoint::Make(1, 0),
                                     SkPoint::Make(0, 1) };
                m_owner
                    ->computeScreenMatrix(m_owner->isFrameBlockBox() &&
                                          m_owner->shouldApplyOverflow())
                    .mapPoints(points, 3);
                maskInverse.mapPoints(points, 3);
                maskMatrix.setAll(points[1].x() - points[0].x(),
                                  points[2].x() - points[0].x(), points[0].x(),
                                  points[1].y() - points[0].y(),
                                  points[2].y() - points[0].y(), points[0].y(),
                                  0, 0, 1);
            }
        } else if (maskContext->owner()->isFrameBlockBox() &&
                   maskContext->owner()->shouldApplyOverflow()) {
            maskMatrix.setTranslate(
                -maskContext->owner()->asFrameBlockBox()->scrollLeft(),
                -maskContext->owner()->asFrameBlockBox()->scrollTop());
        }
        maskContexts[compositingMaskCount] = maskContext;
        compositingMasks[compositingMaskCount] = maskContext->maskSurface();
        compositingMaskCount++;
    }
    auto addCompositingMasks = [&](float x, float y) {
        for (size_t i = 0; i < compositingMaskCount; i++) {
            SkMatrix drawToMask = maskMatrices[i];
            drawToMask.preTranslate(x, y);
            compositor->addMaskSurface(compositingMasks[i], drawToMask,
                                       maskContexts[i]->owner()->width(),
                                       maskContexts[i]->owner()->height());
        }
    };

    auto contentSurface = owner()->contentSurface();
    if (!thereIsNoBufferBecauseThereIsNoVisibleContent || contentSurface ||
        isOwnerBackgroundDrawnByCompositor) {
        owner()->willCompositeStackingContext(compositor);

        // The compositor filters each texture: a tile or the united buffer.
        auto holder = m_rareData->m_graphicsBufferHolder;
        bool hasFilterEffect = false;
        if (m_hasFilterEffect &&
            Compositor::supportsFilterEffect(
                m_owner->document()->webView(),
                holder ? holder->m_tileDataWidth : bufferWidth,
                holder ? holder->m_tileDataHeight : bufferHeight)) {
            hasFilterEffect = true;
            compositor->save();
            // shortcut: a descendant composited apart from a filtered
            // ancestor (for a reason of its own, a filter of its own among
            // them; the others paint into the ancestor's layer) goes through
            // the ancestor's functions after its own, but casts none of the
            // ancestor's drop-shadow(), which would fall on the ancestor's
            // content. Compositing the subtree into one surface would give
            // it the group's shadow, at the cost of a target per group.
            filterOperations.clear();
            if (ownerStyle->hasAvailableFilter()) {
                addFilterOperations(ownerStyle->filter().value(), true,
                                    filterOperations);
            }
            for (auto ancestor : ancestorsThatHasFilters()) {
                addFilterOperations(
                    ancestor->owner()->style()->filter().value(), false,
                    filterOperations);
            }
            if (!filterOperations.empty()) {
                compositor->enableFilterEffect(filterOperations.data(),
                                               filterOperations.size());
            }
        }

        if (m_rareData->m_graphicsBufferHolder) {
            compositor->save();

            // The clip-path the buffer was painted without, after the filter.
            auto clipPathShape = ownerStyle->clipPathShape();
            if (hasFilterEffect && ownerStyle->hasAvailableFilter() &&
                clipPathShape) {
                m_owner->clipToClipPathShape(compositor, clipPathShape.value());
            }

            // bg-color was skipped in paintBackground; compositor draws it
            // before tiles so the buffer only needs to hold content
            if (isOwnerBackgroundDrawnByCompositor) {
                compositor->save();
                drawOwnerBackgroundByCompositor(compositor);
                compositor->restore();
            }

            if (m_owner->isFrameBlockBox() && m_owner->shouldApplyOverflow()) {
                Unit::Rect fullRect;

                if (needsRepaintingWhenScrolling()) {
                    fullRect = m_owner->makeRect(BoxValue::BorderBoxBoxValue);
                } else {
                    fullRect = m_owner->overflowClipRect(
                        compositor->currentTransformMatrix());
                }

                if (scrollBackgroundDrawnByCompositor()) {
                    auto clr = owner()->style()->backgroundColor();
                    if (m_hasFilterEffect) {
                        // The filter applies to the background too.
                        clr = filteredFillColor(this, clr);
                    }
                    if (!clr.isTransparent()) {
                        compositor->save();
                        if (compositingMaskCount && maskContexts[0] == this) {
                            compositor->beginOpacityLayer(clr.A(), fullRect);
                            compositor->drawSurface(compositingMasks[0],
                                                    fullRect);
                            compositor->endOpacityLayer();
                        } else {
                            compositor->setFillColor(clr);
                            compositor->drawRect(fullRect);
                        }
                        compositor->restore();
                    }
                }

                if (needsRepaintingWhenScrolling()) {
                    auto outline = owner()->style()->outline();
                    if (outline && outline->isVisible()) {
                        fullRect.setX(fullRect.x() -
                                      owner()->outlineThickness());
                        fullRect.setY(fullRect.y() -
                                      owner()->outlineThickness());
                        fullRect.setWidth(fullRect.width() +
                                          owner()->outlineThickness() * 2);
                        fullRect.setHeight(fullRect.height() +
                                           owner()->outlineThickness() * 2);
                    }
                    if (owner()->style()->boxShadow()) {
                        CanvasShadowDataList list =
                            owner()
                                ->style()
                                ->boxShadow()
                                ->toCanvasShadowDataList(owner());
                        LayoutRect ownerRect = owner()->frameRect();
                        LayoutRect shadowRect;
                        ownerRect.setX(0);
                        ownerRect.setY(0);
                        for (auto shadow = list.rbegin(); shadow != list.rend();
                             shadow++) {
                            LayoutRect rect =
                                computeVisibleShadowRect(ownerRect, *shadow);
                            shadowRect.unite(rect);
                        }
                        fullRect.unite(Unit::Rect(
                            shadowRect.x(), shadowRect.y(), shadowRect.width(),
                            shadowRect.height()));
                    }
                    if (owner()->style()->hasAvailableFilter()) {
                        LayoutRect ink = owner()->style()->filter()->inkRect(
                            LayoutRect(fullRect.x(), fullRect.y(),
                                       fullRect.width(), fullRect.height()));
                        fullRect = Unit::Rect(ink.x(), ink.y(), ink.width(),
                                              ink.height());
                    }
                }

                compositor->clip(fullRect);
                if (!needsRepaintingWhenScrolling() &&
                    m_owner->overflowClipFollowsBorderRadius()) {
                    // The buffer holds unclipped content; a rounded overflow
                    // clip has to be cut by the compositor, like the padding
                    // box above. A box that repaints on scroll already clipped
                    // its content in the buffer, and the rect here also covers
                    // its outline and shadows, which must not be cut. Without
                    // a border (one makes the box repaint on scroll) the
                    // padding box is the border box the radius belongs to.
                    const LayoutRect rect(0, 0, m_owner->width(),
                                          m_owner->height());
                    m_owner->applyBorderRadiusClippingIfNeeds(compositor, rect);
                }

                compositor->translate(-m_owner->asFrameBlockBox()->scrollLeft(),
                                      -m_owner->asFrameBlockBox()->scrollTop());
            }
            size_t wTileSize =
                m_rareData->m_graphicsBufferHolder->m_tileDataWidth;
            size_t hTileSize =
                m_rareData->m_graphicsBufferHolder->m_tileDataHeight;
            size_t wTextureCount =
                m_rareData->m_graphicsBufferHolder->m_horizontalTileCount;

            float additionalPixelRatio = this->additionalPixelRatio();

            compositor->translate(minX, minY);

            // Only a tile with a surface has anything to draw; they are kept
            // in rows, as drawn before.
            GraphicsBufferHolder* holder = m_rareData->m_graphicsBufferHolder;
            for (size_t i = 0; i < holder->m_surfaces.size(); i++) {
                size_t tileIndex = holder->m_surfaces[i].tileIndex;
                size_t tileDataX = (tileIndex % wTextureCount) * wTileSize;
                size_t tileDataY = (tileIndex / wTextureCount) * hTileSize;
                size_t tileDataWidth =
                    std::min(wTileSize, holder->tileBufferWidth() - tileDataX);
                size_t tileDataHeight =
                    std::min(hTileSize, holder->tileBufferHeight() - tileDataY);

                LayoutRect tileExtent = computeBoxExtent(
                    withCompositedFilterInk(
                        this, LayoutRect(minX + (LayoutUnit)tileDataX,
                                         minY + (LayoutUnit)tileDataY,
                                         tileDataWidth, tileDataHeight)),
                    screenMatrix);

                bool willPaintOnScreen = screenRect.intersects(tileExtent);
                if (!willPaintOnScreen) {
                    continue;
                }

                float tx = tileDataX / additionalPixelRatio;
                float ty = tileDataY / additionalPixelRatio;
                float w = tileDataWidth / additionalPixelRatio;
                float h = tileDataHeight / additionalPixelRatio;

                addCompositingMasks(minX, minY);
                compositor->drawSurface(holder->m_surfaces[i].surface,
                                        Unit::Rect(tx, ty, w, h));
                if (compositingMaskCount) {
                    compositor->clearMaskSurfaces();
                }
#ifdef STARFISH_ENABLE_TEST
                if (UNLIKELY(owner()->node()->webView()->startUpFlag() &
                             StarfishStartUpFlag::enableDebugGraphicsLayer)) {
                    compositor->save();
                    compositor->setFillColor(Unit::Color(255, 64, 0, 64));
                    compositor->drawRect(Unit::Rect(tx, ty, 1, h));
                    compositor->drawRect(Unit::Rect(tx, ty, w, 1));
                    compositor->drawRect(Unit::Rect(tx, ty + h - 1, w, 1));
                    compositor->drawRect(Unit::Rect(tx + w - 1, ty, 1, h));
                    compositor->restore();
                }
#endif
            }

            compositor->restore();
        }

        // buffer-empty fallback: when a graphics buffer exists the bg-color was
        // already drawn before the tiles above, so only draw here when there is
        // no buffer (otherwise a semi-transparent bg-color would be doubled)
        if (isOwnerBackgroundDrawnByCompositor &&
            !m_rareData->m_graphicsBufferHolder) {
            drawOwnerBackgroundByCompositor(compositor);
        }

        if (contentSurface) {
            compositor->save();

            // there is only background-color on video or canvas element, we
            // should not make graphics buffer since we can draw background
            // color property with compositor
            if (thereIsNoBufferBecauseThereIsNoVisibleContent) {
                auto clr = owner()->style()->backgroundColor();
                if (!clr.isTransparent()) {
                    compositor->setFillColor(clr);
                    compositor->drawRect(
                        LayoutRect(0, 0, owner()->width(), owner()->height()));
                }
            }
            auto dx = owner()->borderLeft() + owner()->paddingLeft();
            auto dy = owner()->borderTop() + owner()->paddingTop();
            compositor->translate(dx, dy);

            addCompositingMasks(dx, dy);
            compositor->drawSurface(contentSurface.getValue(),
                                    Unit::Rect(0, 0, owner()->contentWidth(),
                                               owner()->contentHeight()));
            if (compositingMaskCount) {
                compositor->clearMaskSurfaces();
            }
            compositor->restore();
        }

#ifdef STARFISH_ENABLE_TEST
        if (UNLIKELY(owner()->node()->webView()->startUpFlag() &
                     StarfishStartUpFlag::enableDebugGraphicsLayer)) {
            // debug compositing method
            switch (m_needsGraphicsBufferReason) {
            case NeedsGraphicsLayerReasonNone:
                compositor->setFillColor(Unit::Color(255, 64, 0, 64));
                break;
            case NeedsGraphicsLayerReasonBySelf:
                compositor->setFillColor(Unit::Color(255, 0, 0, 64));
                break;
            case NeedsGraphicsLayerReasonNotCoveredByParent:
                compositor->setFillColor(Unit::Color(0, 255, 0, 64));
                break;
            case NeedsGraphicsLayerReasonCollapsedWithSiblingLayer:
                compositor->setFillColor(Unit::Color(0, 0, 255, 64));
                break;
            case NeedsGraphicsLayerReasonSiblingLayerNeedsAnimation:
                compositor->setFillColor(Unit::Color(0, 255, 255, 64));
                break;
            case NeedsGraphicsLayerReasonNeedsScroll:
                compositor->setFillColor(Unit::Color(255, 0, 255, 64));
                break;
            default:
                STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
            }
            auto rt = Unit::Rect(minX, minY, bufferWidth, bufferHeight);
            compositor->beginOpacityLayer(0.5, rt);
            compositor->drawRect(rt);
            compositor->endOpacityLayer();
        }

        if (UNLIKELY(owner()->node()->webView()->startUpFlag() &
                     StarfishStartUpFlag::enableDebugRepaintRegion)) {
            auto iter =
                owner()->node()->webView()->repaintRegionInRendering().find(
                    owner()->node());

            if (iter !=
                owner()->node()->webView()->repaintRegionInRendering().end()) {
                compositor->beginOpacityLayer(0.5, iter->second);
                compositor->setFillColor(Unit::Color(0, 255, 0, 64));
                compositor->drawRect(iter->second);
                compositor->endOpacityLayer();
            }
        }
#endif

        if (hasFilterEffect) {
            compositor->restore();
        }

        owner()->didCompositeStackingContext(compositor);
    }

    compositeScrollbar(compositor);
}

LayoutLocation StackingContext::relativeLocation(StackingContext* sCtx)
{
    LayoutLocation l = sCtx->owner()->absolutePoint(m_owner);
    bool isFixed = sCtx->owner()->style()->position() == FixedPositionValue;

    if (isFixed) {
        Frame* parent = sCtx->owner()->layoutParent();
        while ((!parent->style() || !parent->style()->hasTransforms(parent)) &&
               !parent->isFrameDocument() &&
               (isFixed || !parent->isPositioned())) {
            parent = parent->layoutParent();
        }

        if (isFixed && parent->isFrameBlockBox()) {
            l.setX(l.x() + parent->asFrameBlockBox()->scrollLeft());
            l.setY(l.y() + parent->asFrameBlockBox()->scrollTop());
        }
    } else {
        FrameBox* box = sCtx->owner()->layoutParent()->asFrameBox();
        while (!box->stackingContext()) {
            if (box->isFrameBlockBox()) {
                l.setX(l.x() - box->asFrameBlockBox()->scrollLeft());
                l.setY(l.y() - box->asFrameBlockBox()->scrollTop());
            }

            box = box->layoutParent()->asFrameBox();
        }
    }

    return l;
}

Frame* StackingContext::hitTestStackingContext(LayoutUnit x, LayoutUnit y,
                                               BrowsingContext* from)
{
    SkMatrix m = transformMatrix();
    if (!m.isIdentity()) {
        SkMatrix invert;
        if (!m.invert(&invert)) {
            return nullptr;
        }

        auto to = transformOrigin();
        LayoutUnit ox = to.x();
        LayoutUnit oy = to.y();
        x -= ox;
        y -= oy;
        SkPoint pt = SkPoint::Make((float)x, (float)y);
        invert.mapPoints(&pt, 1);
        x = pt.x() + ox;
        y = pt.y() + oy;
    }

    if (!m_owner->isAnonymous() &&
        m_owner->node()->document()->browsingContext() != from) {
        if (m_owner->FrameBox::hitTest(x, y, HitTestStageEnd)) {
            return m_owner->node()
                ->document()
                ->browsingContext()
                ->sourceElement()
                ->frame();
        } else {
            return nullptr;
        }
    }

    if (owner()->style()->visibility() ==
        VisibilityValue::HiddenVisibilityValue) {
        return nullptr;
    }

    if (owner()->shouldApplyOverflow()) {
        LayoutRect fr = owner()->asFrameBox()->frameRect();
        // The used values: clip beside a scrollable value is hidden.
        auto ao = owner()->appliedOverflow();
        if (ao.first == OverflowValue::HiddenOverflow &&
            (x < 0 || x >= fr.width())) {
            return nullptr;
        }
        if (ao.second == OverflowValue::HiddenOverflow &&
            (y < 0 || y >= fr.height())) {
            return nullptr;
        }
        if (owner()->hasClipOverflowAxis() &&
            !owner()->overflowClipEdgeContains(x, y)) {
            return nullptr;
        }
        if (owner()->isFrameReplaced()) {
            return owner()->hitTest(x, y, HitTestStageEnd);
        }
    }

    if (m_owner->isFrameBlockBox()) {
        x += m_owner->asFrameBlockBox()->scrollLeft();
        y += m_owner->asFrameBlockBox()->scrollTop();
    }

    Frame* result = nullptr;
    // the child stacking contexts with positive stack levels (least positive
    // first).
    {
        auto iter = childContexts().rbegin();
        while (iter != childContexts().rend()) {
            StackingContextChild* child = *iter;
            int32_t num = child->at(0)->zIndex();
            if (num >= 0) {
                auto iter2 = child->rbegin();
                LayoutUnit oldX = x;
                LayoutUnit oldY = y;
                while (iter2 != child->rend()) {
                    StackingContext* sCtx = *iter2;
                    LayoutLocation l = relativeLocation(sCtx);
                    x -= l.x();
                    y -= l.y();
                    result = sCtx->hitTestStackingContext(x, y, from);
                    x = oldX;
                    y = oldY;
                    if (result) {
                        // TODO test overflow between sCtx and this
                        return result;
                    }

                    iter2++;
                }
            }
            iter++;
        }
    }

    // the child stacking contexts with stack level 0 and the positioned
    // descendants with stack level 0.
    result = m_owner->hitTestChildrenWith(x, y, HitTestPositionedElements);
    if (result) {
        return result;
    }

    // the in-flow, inline-level, non-positioned descendants, including inline
    // tables and inline blocks.
    result = m_owner->hitTestChildrenWith(x, y, HitTestNormalFlowInline);
    if (result) {
        return result;
    }

    // the non-positioned float.
    result = m_owner->hitTestChildrenWith(x, y, HitTestNonPositionedFloats);
    if (result) {
        return result;
    }

    // the in-flow, non-inline-level, non-positioned descendants.
    result = m_owner->hitTestChildrenWith(x, y, HitTestNormalFlowBlock);
    if (result) {
        return result;
    }

    // the child stacking contexts with negative stack levels (most negative
    // first).
    {
        auto iter = childContexts().rbegin();
        while (iter != childContexts().rend()) {
            StackingContextChild* child = *iter;
            int32_t num = child->at(0)->zIndex();
            if (num > 0) {
                break;
            }
            auto iter2 = child->rbegin();
            LayoutUnit oldX = x;
            LayoutUnit oldY = y;
            while (iter2 != child->rend()) {
                StackingContext* sCtx = *iter2;
                LayoutLocation l = relativeLocation(sCtx);
                x -= l.x();
                y -= l.y();
                result = sCtx->hitTestStackingContext(x, y, from);
                if (result) {
                    return result;
                }

                x = oldX;
                y = oldY;
                iter2++;
            }
            iter++;
        }
    }

    if (m_owner->isFrameBlockBox()) {
        x -= m_owner->asFrameBlockBox()->scrollLeft();
        y -= m_owner->asFrameBlockBox()->scrollTop();
    }

    // the background and borders of the element forming the stacking context.
    result = m_owner->FrameBox::hitTest(x, y, HitTestNormalFlowBlock);
    if (result) {
        return result;
    }

    return nullptr;
}

void StackingContext::applyMask(Canvas* canvas,
                                PaintingStackingContextContext& ctx)
{
    if (m_owner->isFrameSVGBox() || needsGraphicsBuffer()) {
        return;
    }

    if (m_owner->style() == nullptr || m_owner->style()->maskLayerSize() == 0) {
        return;
    }

    Unit::Rect rect =
        m_owner->makeRect(BoxValue::BorderBoxBoxValue).snapSizeToPixel();
    if (rect.width() <= 0 || rect.height() <= 0) {
        return;
    }

    auto imageData =
        BufferedNativeImageData::create(rect.width(), rect.height());
    Canvas* maskCanvas = Canvas::create(m_owner->node()->webView(), imageData);
    maskCanvas->clearColor(Unit::Color(0, 0, 0, 0));
    paintMask(maskCanvas);
    delete maskCanvas;
    canvas->maskNativeImage(imageData, rect);
}

void StackingContext::updateMaskSurface()
{
    Unit::Rect rect =
        m_owner->makeRect(BoxValue::BorderBoxBoxValue).snapSizeToPixel();
    if (rect.width() <= 0 || rect.height() <= 0) {
        return;
    }

    float devicePixelRatio =
        m_owner->node()->webView()->screenInfo().devicePixelRatio;
    float maxSize =
        Compositor::maximumTextureSize(m_owner->document()->webView());
    float maxLogicalSize = std::max(1.0f, maxSize - 1) / devicePixelRatio;
    float scale = std::min(1.0f, std::min(maxLogicalSize / rect.width(),
                                          maxLogicalSize / rect.height()));
    size_t surfaceWidth = std::max((size_t)1, (size_t)(rect.width() * scale));
    size_t surfaceHeight = std::max((size_t)1, (size_t)(rect.height() * scale));

    CanvasSurface* surface = maskSurface();
    if (!surface) {
        auto& previous =
            m_owner->node()->webView()->prevDrawnStackingContextInfo();
        auto iter = previous.find(m_owner->node());
        if (iter != previous.end() && iter->second.maskSurface) {
            surface = iter->second.maskSurface;
            ensureRareData()->m_maskStyle = iter->second.maskStyle;
            m_rareData->m_maskResourceSignature =
                iter->second.maskResourceSignature;
            iter.value().maskSurface = nullptr;
            setMaskSurface(surface);
        }
    }

    ComputedStyle* style = m_owner->style();
    size_t resourceSignature = style->maskLayerSize();
    PositionedMaskData* maskData =
        style->rareComputedStyleData()->positionedMask();
    for (uint32_t i = 0; i < style->maskLayerSize(); i++) {
        ImageValue* image = style->maskImage(i);
        if (image && image->type().isURL() && maskData) {
            ImageResource* resource = maskData->imageResource(i);
            if (resource) {
                m_owner->node()
                    ->webView()
                    ->putURLIntoActiveImageURLsInRenderingSet(
                        resource->url()->urlString()->toUTF8NonGCString());
            }
            NativeImageData* data = resource ? resource->imageData() : nullptr;
            resourceSignature =
                resourceSignature * 31 + reinterpret_cast<size_t>(data);
            if (data) {
                resourceSignature = resourceSignature * 31 + data->width();
                resourceSignature = resourceSignature * 31 + data->height();
            }
        }
    }
    if (surface &&
        (surface->width() != surfaceWidth ||
         surface->height() != surfaceHeight ||
         surface->bufferWidth() !=
             std::max((size_t)1, (size_t)(surfaceWidth * devicePixelRatio)) ||
         surface->bufferHeight() !=
             std::max((size_t)1, (size_t)(surfaceHeight * devicePixelRatio)))) {
        surface->detachNativeBuffer();
        surface = nullptr;
    }
    if (surface && m_rareData->m_maskStyle == style &&
        m_rareData->m_maskResourceSignature == resourceSignature) {
        return;
    }
    if (!surface) {
        surface = CanvasSurface::create(
            m_owner->node()->webView()->renderer(), surfaceWidth, surfaceHeight,
            1,
            static_cast<CanvasSurface::CanvasSurfaceFlag>(
                CanvasSurface::PreferUnitedTexture |
                CanvasSurface::CompactRepeatedRows |
                CanvasSurface::ReleaseNativeBufferOnIdle));
        setMaskSurface(surface);
    }

    Canvas* maskCanvas = Canvas::create(m_owner->node()->webView(), surface);
    maskCanvas->clearColor(Unit::Color(0, 0, 0, 0));
    maskCanvas->scale((float)surfaceWidth / rect.width(),
                      (float)surfaceHeight / rect.height());
    paintMask(maskCanvas);
    delete maskCanvas;
    if (inScrollWithGraphicsBufferActive() &&
        !style->backgroundColor().isTransparent()) {
        auto mapped = surface->mapBuffer(0, 0, surface->bufferWidth(),
                                         surface->bufferHeight());
        Unit::Color color = style->backgroundColor();
        for (size_t y = 0; y < mapped.m_mappedBufferHeight; y++) {
            uint8_t* row =
                mapped.m_bufferAddress + y * mapped.m_mappedBufferStride;
            for (size_t x = 0; x < mapped.m_mappedBufferWidth; x++) {
                uint8_t* pixel = row + x * 4;
                uint8_t alpha = pixel[3];
#if defined(PORT_PIXEL_ORDER_BGRA)
                pixel[0] = color.b() * alpha / 255;
                pixel[1] = color.g() * alpha / 255;
                pixel[2] = color.r() * alpha / 255;
#else
                pixel[0] = color.r() * alpha / 255;
                pixel[1] = color.g() * alpha / 255;
                pixel[2] = color.b() * alpha / 255;
#endif
            }
        }
    }
    surface->unmapBufferAndNotifyUpdatedRegion(0, 0, surface->bufferWidth(),
                                               surface->bufferHeight());
    m_rareData->m_maskStyle = style;
    m_rareData->m_maskResourceSignature = resourceSignature;
}

static CanvasCompositeOperator toCanvasCompositeOperator(
    CompositingOperatorValue value)
{
    // The layer being composited is the source, the layers below it the
    // destination.
    switch (value) {
    case CompositingOperatorValue::SubtractCompositingOperatorValue:
        return CanvasCompositeOperator::SourceOut;
    case CompositingOperatorValue::IntersectCompositingOperatorValue:
        return CanvasCompositeOperator::SourceIn;
    case CompositingOperatorValue::ExcludeCompositingOperatorValue:
        return CanvasCompositeOperator::XOR;
    default:
        return CanvasCompositeOperator::SourceOver;
    }
}

void StackingContext::paintMask(Canvas* maskCanvas)
{
    auto style = m_owner->style();
    uint32_t layerCount = style->maskLayerSize();
    // The first layer is the top one, so paint from the last layer up.
    // https://drafts.fxtf.org/css-masking/#the-mask-composite
    for (uint32_t i = layerCount; i-- > 0;) {
        if (style->maskImage(i) == nullptr) {
            continue;
        }

        PositionedMaskData* maskStyle =
            style->rareComputedStyleData()->positionedMask();

        FrameBox* box = m_owner;
        auto type = style->maskImage(i)->type();
        NativeImageData* id = nullptr;
        float width = 0;
        float height = 0;
        unsigned int idx = i;
        if (type.isURL()) {
            STARFISH_ASSERT(maskStyle != nullptr);

            ImageResource* ir = maskStyle->imageResource(i);

            if (!ir) {
                continue;
            }
            if (box->node() != nullptr) {
                box->node()->webView()->putURLIntoActiveImageURLsInRenderingSet(
                    ir->url()->urlString()->toUTF8NonGCString());
            }

            id = ir->imageData();
            if (id == nullptr || id->width() == 0 || id->height() == 0) {
                continue;
            }

            if (id->isSVGNativeImageData() &&
                !id->asSVGNativeImageData()->hasViewport()) {
                id->asSVGNativeImageData()->updateContentSize(box);
            }

            width = id->width();
            height = id->height();
        } else if (type.isGradient()) {
            ImageValue* imageValue = style->maskImage(i);

            if (!imageValue->gradientValue()->isEffective()) {
                continue;
            }

            Unit::Rect rect;
            rect = box->makeRect(BoxValue::PaddingBoxBoxValue);
            width = rect.width();
            height = rect.height();
        } else {
            continue;
        }

        Unit::Rect paintingRect;
        Unit::Rect positioningRect;

        positioningRect = box->makeRect(BoxValue::PaddingBoxBoxValue);
        paintingRect = box->makeRect(style->maskClip(i));
        float positionW = positioningRect.width();
        float positionH = positioningRect.height();
        float paintingW = paintingRect.width();
        float paintingH = paintingRect.height();
        float imgW = positionW;
        float imgH = positionH;

        float boxR = positionW / positionH;
        float imgR = width / height;
        float hasSpecifiedSize = false;

        if (maskStyle->maskSizeIsLength(i)) {
            LengthSize bgSize = maskStyle->maskSizeLengthValue(i);
            if (bgSize.width().isAuto() && bgSize.height().isAuto()) {
                imgW = width;
                imgH = height;
            } else if (bgSize.width().isAuto() && !bgSize.height().isAuto()) {
                hasSpecifiedSize = true;
                imgH = bgSize.height().specifiedValue(positionH, box);
                imgW = imgH * width / height;
            } else if (!bgSize.width().isAuto() && bgSize.height().isAuto()) {
                hasSpecifiedSize = true;
                imgW = bgSize.width().specifiedValue(positionW, box);
                imgH = imgW * height / width;
            } else {
                hasSpecifiedSize = true;
                imgW = bgSize.width().specifiedValue(positionW, box);
                imgH = bgSize.height().specifiedValue(positionH, box);
            }
        } else {
            BackgroundSizeValue bgSize = maskStyle->maskSizeTypeValue(i);
            if (bgSize == BackgroundSizeValue::CoverBackgroundSizeValue) {
                if (boxR < imgR) {
                    imgW = positionH * imgR;
                } else {
                    imgH = positionW / imgR;
                }
            } else {
                STARFISH_ASSERT(
                    bgSize == BackgroundSizeValue::ContainBackgroundSizeValue);
                if (boxR > imgR) {
                    imgW = positionH * imgR;
                } else {
                    imgH = positionW / imgR;
                }
            }
        }

        Length positionX = maskStyle->positionX(i);
        Length positionY = maskStyle->positionY(i);
        LayoutUnit x;
        LayoutUnit y;

        if (positionX.isSpecified()) {
            x = positionX.specifiedValue(positionW - imgW, box) +
                positioningRect.x() - paintingRect.x();
        }

        if (positionY.isSpecified()) {
            y = positionY.specifiedValue(positionH - imgH, box) +
                positioningRect.y() - paintingRect.y();
        }

        auto repeatX = maskStyle->repeatX(i);
        auto repeatY = maskStyle->repeatY(i);

        bool shouldApplyRepeat = type.isGradient() ? hasSpecifiedSize : true;

        // The bottom layer has nothing below it to composite with.
        CompositingOperatorValue composite = i + 1 < layerCount
                                                 ? style->maskComposite(i)
                                                 : AddCompositingOperatorValue;
        bool needsCompositeLayer = composite != AddCompositingOperatorValue;
        if (needsCompositeLayer) {
            // Draw the layer on its own, then composite it as a whole so the
            // operator also clears what lies below outside of it.
            maskCanvas->save();
            maskCanvas->setCompositeOperator(
                toCanvasCompositeOperator(composite), BlendMode::Normal);
            maskCanvas->beginLayer(box->makeRect(BoxValue::BorderBoxBoxValue),
                                   1, CanvasLayerMode::SubLayer);
            maskCanvas->setCompositeOperator(
                CanvasCompositeOperator::SourceOver, BlendMode::Normal);
        }

        maskCanvas->save();
        box->clipToBox(maskCanvas, style->maskClip(i));
        maskCanvas->translate(paintingRect.x(), paintingRect.y());

        if (shouldApplyRepeat &&
            (repeatX == RepeatStyleValue::RepeatRepeatValue &&
             repeatY == RepeatStyleValue::RepeatRepeatValue)) {
            if (type.isURL()) {
                if (positioningRect.x() == paintingRect.x() &&
                    positioningRect.y() == paintingRect.y() &&
                    paintingW == imgW && paintingH == imgH) {
                    maskCanvas->drawImage(id, Unit::Rect(x, y, imgW, imgH));
                } else {
                    maskCanvas->drawRepeatImage(
                        id, Unit::Rect(x, y, paintingW, paintingH), imgW, imgH,
                        true, true);
                }
            } else if (type.isGradient()) {
                FrameBox::paintGradient(
                    maskCanvas, box, style->maskImage(idx),
                    Unit::Rect(x, y, paintingW, paintingH), imgW, imgH, true,
                    true, ImageRenderingValue::ImageRenderingAutoValue);
            }
        } else if (shouldApplyRepeat &&
                   repeatX == RepeatStyleValue::NoRepeatRepeatValue &&
                   repeatY == RepeatStyleValue::RepeatRepeatValue) {
            if (type.isURL()) {
                maskCanvas->drawRepeatImage(id,
                                            Unit::Rect(x, y, imgW, paintingH),
                                            imgW, imgH, false, true);
            } else if (type.isGradient()) {
                FrameBox::paintGradient(
                    maskCanvas, box, style->maskImage(idx),
                    Unit::Rect(x, y, imgW, paintingH), imgW, imgH, false, true,
                    ImageRenderingValue::ImageRenderingAutoValue);
            }

        } else if (shouldApplyRepeat &&
                   repeatX == RepeatStyleValue::RepeatRepeatValue &&
                   repeatY == RepeatStyleValue::NoRepeatRepeatValue) {
            if (type.isURL()) {
                maskCanvas->drawRepeatImage(id,
                                            Unit::Rect(x, y, paintingW, imgH),
                                            imgW, imgH, true, false);
            } else if (type.isGradient()) {
                FrameBox::paintGradient(
                    maskCanvas, box, style->maskImage(idx),
                    Unit::Rect(x, y, paintingW, imgH), imgW, imgH, true, false,
                    ImageRenderingValue::ImageRenderingAutoValue);
            }
        } else {
            if (type.isURL()) {
                maskCanvas->drawImage(id, Unit::Rect(x, y, imgW, imgH));
            } else if (type.isGradient()) {
                FrameBox::paintGradient(
                    maskCanvas, box, style->maskImage(idx),
                    Unit::Rect(x, y, imgW, imgH), imgW, imgH, false, false,
                    ImageRenderingValue::ImageRenderingAutoValue);
            }
        }
        maskCanvas->fill();
        maskCanvas->restore();

        if (needsCompositeLayer) {
            maskCanvas->endLayer();
            maskCanvas->restore();
        }
    }
}

} // namespace Starfish
