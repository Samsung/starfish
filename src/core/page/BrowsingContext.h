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

#ifndef __StarfishBrowsingContext__
#define __StarfishBrowsingContext__

#include "binding/WebViewHoldable.h"
#include "core/layout/LayoutRepaintTracker.h"
#include "core/util/WeakPointer.h"

namespace Starfish {

class Document;
class Node;
class WebView;
class ResourceURL;
class ScriptEngineInstance;
class Starfish;
class StackingContext;
class CanvasSurface;
class Renderer;
class FrameSVGSVGBox;
class Window;
class HTMLIFrameElement;
#ifdef STARFISH_ENABLE_MULTIMEDIA
class HTMLMediaElement;
#endif
class MouseData;
class TouchData;
class PlatformKeyEventData;
class Canvas;
class EventTarget;
class HistoryManager;
class KeyboardEvent;

enum class TouchEventKind;
enum class KeyEventKind;
enum class MouseEventKind;
enum class CompositionEventKind;
enum class HistoryManagerAction;

class BrowsingContext : public gc, public WebViewHoldable {
    friend class Renderer;
    friend class Window;
    friend class HTMLHtmlElement;
    friend class HTMLBodyElement;
    friend class HTMLLinkElement;
    friend class WebView;
    friend class HTMLIFrameElement;
    friend class FrameReplacedIFrame;

public:
    static BrowsingContext* create(WebView* webView);
    static BrowsingContext* create(HTMLIFrameElement* sourceElement,
                                   bool isScriptingEnabled = true);
    virtual ~BrowsingContext()
    {
    }

    virtual bool isDocument() const final
    {
        return true;
    }

    void initFlags();

    ScriptBindingInstance* scriptBindingInstance();

    Window* window()
    {
        return m_window;
    }

    Document* document();

    WebView* webView()
    {
        return m_webView;
    }

    HTMLIFrameElement* sourceElement()
    {
        STARFISH_ASSERT(!isTopLevelBrowsingContext());
        return m_sourceElement;
    }

    void pause();
    void resume();
    void dispose();

    void setNeedsStyleRecalc()
    {
        if (!m_needsStyleRecalc || m_styleRecalcRenderingSkipped) {
            m_needsStyleRecalc = true;
            m_styleRecalcRenderingSkipped = false;
            setNeedsRendering();
            registerNeedsLayoutInWebView();
        }
    }

    // Marks style dirty without waking the renderer. The recalc still runs
    // on the next forced layout (e.g. getBoundingClientRect goes through
    // WebView::layoutIfNeeded, which resolves every registered context) or
    // whenever anything else schedules rendering. Only for changes proven
    // unable to affect visible pixels.
    void setNeedsStyleRecalcWithoutSchedulingRendering()
    {
        if (!m_needsStyleRecalc) {
            m_needsStyleRecalc = true;
            m_styleRecalcRenderingSkipped = true;
            registerNeedsLayoutInWebView();
        }
    }

    void setWholeDocumentNeedsStyleRecalc();
    void setNeedsStyleSheetsRecalc();
    void setNeedsStyleSheetsRecalcAndWholeDocumentNeedsStyleRecalc();

    void updateDefaultFontSize();
    void invalidateForDevicePixelRatioChange();

    void setNeedsFrameTreeBuild()
    {
        if (!m_needsFrameTreeBuild) {
            m_needsFrameTreeBuild = true;
            setNeedsRendering();
            registerNeedsLayoutInWebView();
        }
        setNeedsLayout();
    }

    void setNeedsLayout()
    {
        if (!m_needsLayout) {
            m_needsLayout = true;
            setNeedsRendering();
            registerNeedsLayoutInWebView();
        }
    }

    // A scroll offset changed: position: sticky boxes re-stick in the next
    // layoutIfNeeded(), without a layout.
    void setNeedsStickyPositionUpdate()
    {
        if (!m_needsStickyPositionUpdate) {
            m_needsStickyPositionUpdate = true;
            setNeedsRendering();
            registerNeedsLayoutInWebView();
        }
    }

    // Queues an <svg> viewport whose content geometry changed. Processed in
    // layoutIfNeeded(), which lays out that viewport's content instead of the
    // whole document - an SVG box folds its transform into its frame rect, so
    // a transform animation inside an icon would otherwise relayout every box
    // on the page on every tick.
    void addSVGViewportNeedingContentLayout(FrameSVGSVGBox* viewport);
    void layoutSVGViewportsNeedingContentLayout();

    void setNeedsFullLayout();
    void setNeedsPainting();
    void setNeedsComposite();

    bool needsFrameTreeBuild()
    {
        return m_needsFrameTreeBuild;
    }

    bool needsLayout()
    {
        return m_needsLayout;
    }

    bool needsStyleRecalc()
    {
        return m_needsStyleRecalc;
    }

    bool needsStyleRecalcForWholeDocument()
    {
        return m_needsStyleRecalcForWholeDocument;
    }

    bool hasRootElementBackground()
    {
        return m_hasRootElementBackground;
    }

    bool hasBodyElementBackground()
    {
        return m_hasBodyElementBackground;
    }

    Node* hitTest(float x, float y);

    bool hasPendingStyleSheet()
    {
        return m_pendingStyleSheetCount;
    }
    void markHasPendingStyleSheet();
    void unmarkHasPendingStyleSheet();

    bool isInnerIFrameEvent(Node* targetNode, double& posX, double& posY);
    // Converts page coordinates of this context to the inner viewport of
    // iframe.
    void mapToIFrame(HTMLIFrameElement* iframe, double& posX, double& posY);
    HTMLIFrameElement* pointerDownIFrame();
    void handleActiveAndFocus(MouseEventKind kind, Node* targetNode,
                              double posX, double posY);
    void handleHover(MouseEventKind kind, Node* targetNode,
                     unsigned char button, unsigned char buttons, double posX,
                     double posY);

    bool dispatchTouchEvent(TouchEventKind kind, TouchData* touches,
                            size_t touchCount);
    bool dispatchMouseEvent(MouseEventKind kind, MouseData data);
    bool dispatchMouseWheelEvent(
        float screenX, float screenY, int z,
        bool isVerticalWheelEvent); // z : -1(up, left) or 1(down, right)
    void dispatchKeyEvent(KeyEventKind kind, PlatformKeyEventData& data);
    void dispatchCompositionEvent(CompositionEventKind kind, String* data,
                                  Optional<Node*> node);

    bool setActiveNode(Node* n);
    void releaseActiveNode();

    bool setHoveredNode(Node* n,
                        Optional<GCUnorderedSet<Node*>*> oldHoveredNodeSet);
    void releaseHoveredNode();

    Node* focusedNode();
    void setFocusedNode(Node* n, bool byMouseEvent);
    void releaseFocusedNode(Node* n, bool resetActiveElement = true);
    Element* activeElement();
    // Moves the focus to the document, or to the element in it that had the
    // focus last. onMoved runs between the two, for the window events.
    bool focusDocument(const std::function<void()>& onMoved);

    // Pointer capture (https://w3c.github.io/pointerevents/#pointer-capture).
    // Single active pointer is assumed, so pointerId is ignored.
    // setPointerCapture()/releasePointerCapture() only move the pending
    // capture target override; gotpointercapture/lostpointercapture fire
    // from "process pending pointer capture", never from those calls.
    Node* pendingPointerCaptureTarget()
    {
        return m_isUAPointerCapture ? nullptr : m_pendingPointerCaptureTarget;
    }
    void setPendingPointerCaptureTarget(Node* n)
    {
        m_pendingPointerCaptureTarget = n;
        m_isUAPointerCapture = false;
    }
    // UA-internal capture (e.g. <input type=range> drag) stays invisible to
    // page script: hasPointerCapture() is false, releasePointerCapture() is a
    // no-op, and no got/lostpointercapture events are dispatched.
    Node* uaPointerCaptureTarget()
    {
        return m_isUAPointerCapture ? m_pendingPointerCaptureTarget : nullptr;
    }
    void setUAPointerCaptureTarget(Node* n)
    {
        m_pointerCaptureTarget = n;
        m_pendingPointerCaptureTarget = n;
        m_isUAPointerCapture = true;
    }
    void releaseUAPointerCaptureTarget(Node* n)
    {
        if (m_isUAPointerCapture && m_pendingPointerCaptureTarget == n) {
            m_pointerCaptureTarget = nullptr;
            m_pendingPointerCaptureTarget = nullptr;
            m_isUAPointerCapture = false;
        }
    }
    void processPendingPointerCapture(MouseData& data, String* pointerType);
    Node* imageAreaForImage(Frame* cb, float x, float y);

    void setKeydownEventDefaultPrevented(bool b)
    {
        m_keydownEventDefaultPrevented = b;
    }

    bool keydownEventDefaultPrevented() const
    {
        return m_keydownEventDefaultPrevented;
    }

    void setCompositionStartEventDefeaultPrevented(bool b)
    {
        m_compositionStartEventDefeaultPrevented = b;
    }

    bool compositionStartEventDefaultPrevented() const
    {
        return m_compositionStartEventDefeaultPrevented;
    }

    template <typename T>
    void clearingBeforePaint(T canvas);
    void paintWindowBackground(Canvas* canvas);

    std::pair<Optional<Element*>, Unit::Color> hasWindowBackgroundColor();
    bool rootStackingContextNeedsGraphicsBuffer();

    bool isTopLevelBrowsingContext()
    {
        return m_parentBrowsingContext == nullptr;
    }

    BrowsingContext* parentBrowsingContext()
    {
        return m_parentBrowsingContext;
    }

    // Whether this context renders an SVG document used as an image, itself
    // or through an ancestor.
    bool isInSVGImage()
    {
        for (BrowsingContext* c = this; c; c = c->m_parentBrowsingContext) {
            if (c->m_isSVGImage) {
                return true;
            }
        }
        return false;
    }

    // dispose() has run: the document is no longer fully active and its
    // pending tasks were dropped (HTML "destroy a document").
    bool isDisposed()
    {
        return m_disposed;
    }

    // dispose() is running but unload has not been fired yet. HTML keeps the
    // document fully active until then ("unload a document").
    bool isUnloading()
    {
        return m_isUnloading;
    }

    void didFireUnload()
    {
        m_isUnloading = false;
    }

    bool isDescendantOf(BrowsingContext* other);

    HistoryManager* historyManager();

    void resolveStyleIfNeeds();
    // Elements in a query container have their final style only after layout.
    // This does one if the document has any container.
    void resolveContainerQueriesIfNeeded();
    void buildFrameTreeIfNeeds();
    // return did layout
    bool layoutIfNeeded();
    // Page-script gate: false also when CDP
    // Emulation.setScriptExecutionDisabled is active on the owning WebView, so
    // page <script>/event-handler/module execution is blocked while inspector
    // evaluation (which uses isScriptingEnabledIgnoringCDP) keeps working.
    bool isScriptingEnabled();
    // Fundamental scripting availability (e.g. sandboxed iframe), ignoring any
    // CDP script-execution-disabled override.
    bool isScriptingEnabledIgnoringCDP()
    {
        return m_isScriptingEnabled;
    }
#ifdef STARFISH_ENABLE_MULTIMEDIA
    void registerMediaElement(HTMLMediaElement* element);
#endif
    void onIdle();

    String* name()
    {
        return m_name;
    }
    void setName(String* name)
    {
        m_name = name;
    }

    uint64_t styleResolveStartTick()
    {
        return m_styleResolveStartTick;
    }

    LayoutRepaintTracker& layoutRepaintTracker()
    {
        return m_layoutRepaintTracker;
    }

    void iterateChildContext(const std::function<void(BrowsingContext*)>& fn);

private:
    // Don't call function directly
    // you can use this function from WebView::navigate or
    // HTMLIFrameElement::navigate
    void open(ResourceURL* url, HistoryManagerAction type,
              ReferrerURL* referrerURL, Optional<String*> srcdocSource = {},
              Optional<ScriptEngineInstance*> pendingEngine = {});
    void activateDocument(ResourceURL* url, HistoryManagerAction type);

    void didFocusEvent();
#if defined(STARFISH_ANDROID)
    void focusNavigationWithArrow(KeyboardEvent*);
#endif
    void focusNavigation(bool forward = true);

    BrowsingContext(WebView* webView, HTMLIFrameElement* source = nullptr,
                    bool isScriptingEnabled = true);

    void setNeedsRendering();
    void registerNeedsLayoutInWebView();
    void unregisterNeedsLayoutInWebView();

    void registerDidLayoutInWebView();
    void unregisterDidLayoutInWebView();
    void didMoveBoxes();

    void computeLayoutPaintingDirty();

    bool layoutFrameTree(unsigned pass);

    WebView* m_webView;
    Window* m_window;

    BrowsingContext* m_parentBrowsingContext;
    HTMLIFrameElement* m_sourceElement;

    bool m_disposed : 1;
    bool m_isUnloading : 1;
    bool m_needsStyleRecalc : 1;
    bool m_styleRecalcRenderingSkipped : 1;
    bool m_needsStyleRecalcForWholeDocument : 1;
    bool m_needsStyleSheetsRecalc : 1;
    bool m_needsFrameTreeBuild : 1;
    bool m_needsLayout : 1;
    bool m_needsStickyPositionUpdate : 1;
    bool m_isResolvingContainerQueries : 1;

    bool m_keydownEventDefaultPrevented : 1;
    bool m_compositionStartEventDefeaultPrevented : 1;

    bool m_hasRootElementBackground : 1;
    bool m_hasBodyElementBackground : 1;

    bool m_isScriptingEnabled : 1;
    bool m_isSVGImage : 1;
    bool m_spaceActivationPending : 1;

    size_t m_pendingStyleSheetCount;
    size_t m_pendingRenderingCount;

    Unit::Location m_touchDownPoint;
    // Latched once a touch gesture moves past the slop threshold; further
    // touchmoves in the same gesture bypass the slop check so drags (e.g.
    // seek-bar scrubbing back near the touch-down point) are not suppressed.
    bool m_touchSlopExceeded;
    Unit::Location m_lastMouseMovePoint;

    GCUnorderedSet<Node*> m_activeNodeSet;
    Node* m_activeNodeTarget;
    size_t m_documentVersionWhenComputingActiveNodeSet;

    // Element that captured the pointer; retargets move/up events during a
    // drag. nullptr = no capture. Conservatively scanned (BrowsingContext is
    // a gc object), so no explicit trace needed.
    Node* m_pointerCaptureTarget;
    Node* m_pendingPointerCaptureTarget;
    bool m_isUAPointerCapture : 1;
    // iframe the current touch or mouse press started in. It keeps receiving
    // the pointer outside its box until the release. Touch Events requires
    // this; for a mouse no spec does, but browsers agree on it (see WPT
    // pointerevents/pointerevent_pointercapture_in_frame.html).
    // https://w3c.github.io/touch-events/#event-touchmove
    HTMLIFrameElement* m_pointerDownIFrame;

    GCUnorderedSet<Node*> m_hoveredNodeSet;
    Node* m_hoveredNodeTarget;
    size_t m_documentVersionWhenComputingHoveredNodeSet;

    void focusElement(Element* e, Node* relatedTarget);

    Node* m_focusedNode;
    Element* m_activeElement;

#ifdef STARFISH_ENABLE_MULTIMEDIA
    // Weak: an element nothing else holds closes its player when collected.
    // Its player keeps it alive while loading, seeking or playing.
    GCVector<WeakPointer<HTMLMediaElement>> m_existingMediaElements;
#endif
    String* m_name;

    uint64_t m_styleResolveStartTick;

    GCVector<FrameSVGSVGBox*> m_svgViewportsNeedingContentLayout;

    LayoutRepaintTracker m_layoutRepaintTracker;
};
} // namespace Starfish

#endif
