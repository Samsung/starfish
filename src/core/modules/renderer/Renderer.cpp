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
#include <SkMatrix.h>

#include "StarfishConfig.h"
#include "Renderer.h"

#include "Starfish.h"
#include "core/animation/AnimationTask.h"
#include "core/dom/Node.h"
#include "core/layout/StackingContext.h"
#include "core/page/BrowsingContext.h"
#include "core/page/WebView.h"
#include "core/page/Window.h"
#include "core/modules/canvas/Canvas.h"
#include "core/modules/canvas/Compositor.h"
#include "core/modules/renderer/VirtualCursor.h"
#include "core/modules/canvas/image/NativeImageData.h"
#include "core/dom/MouseEvent.h"
#include "core/dom/TouchEvent.h"
#include "core/modules/message_loop/Timer.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/modules/profiling/Profiling.h"
#include "core/modules/renderer/RendererFactory.h"
#include "platform/event/PlatformKeyEventData.h"
#include "core/modules/profiling/Profiling.h"

#define MOUSE_MOVE_EVENT_THRESHOLD 100
// While a button is held (e.g. dragging the seek bar) we still rate-limit
// mousemove, but at ~60fps instead of dropping the throttle entirely, so the
// drag stays smooth while capping the per-move hit-test + layout + paint cost.
#define MOUSE_MOVE_DRAG_EVENT_THRESHOLD 16

#ifdef STARFISH_ENABLE_TEST
Starfish::CanvasSurface* g_surfaceForScreehShot;
bool g_forceRendering = false;
int32_t g_renderingCount;
#endif

namespace Starfish {

const TransformationMatrix& TransformationMatrix::identityMatrix()
{
    static const TransformationMatrix identityMatrix = {
        1.0, 0.0, 0.0, // x
        0.0, 1.0, 0.0, // y
        0.0, 0.0, 1.0  // perspective
    };
    return identityMatrix;
}

// The if-def statements below are temporary soluation to avoid affecting other
// ports of LWE except flutter. In the future, It will be removed when LWE's all
// ports are changed to a single binary.
Renderer* Renderer::create(Starfish* starfish,
                           StarfishRendererType rendererType, uint32_t width,
                           uint32_t height)
{
#if !defined(STARFISH_HEADLESS)
    if (rendererType == StarfishRendererType::kOpenGL) {
        return RendererFactory::createGL(starfish, width, height);
    } else if (rendererType == StarfishRendererType::kSoftware) {
        return RendererFactory::createSoftware(starfish, width, height);
    }
#endif
    if (rendererType == StarfishRendererType::kHeadless) {
        return RendererFactory::createHeadless(starfish, width, height);
    }
    STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    return nullptr;
}

Renderer::Renderer(Starfish* starfish, StarfishRendererType type)
    : m_starfish(starfish)
    , m_webView(nullptr)
    , m_renderingAnimator(TimerInvalidID)
    , m_nextFrameTimer(TimerInvalidID)
    , m_compositorContext(nullptr)
    , m_lastMouseMoveX(std::numeric_limits<float>::max())
    , m_lastMouseMoveY(std::numeric_limits<float>::max())
    , m_lastMouseMoveEventFiredTime(0)
    , m_isDestroyed(false)
    , m_rendererType(type)
#ifdef STARFISH_ENABLE_VIRTUAL_CURSOR
    , m_isButtonOfVirtualCursorClicked(false)
    , m_virtualCursorX(-1)
    , m_virtualCursorY(-1)
    , m_virtualCursorSpeed(0)
    , m_virtualCursorMoveingLastTimestamp(0)
    , m_virtualCursorCanvasSurface(nullptr)
#endif
{
}

#if !defined(STARFISH_HEADLESS)
GL* Renderer::gl()
{
    if (!m_gl) {
        m_gl.reset(GL::create(this));
    }
    return m_gl.get();
}
#endif

void Renderer::setWebView(WebView* webView)
{
    m_webView = webView;
}

void Renderer::pause()
{
    if (webView()) {
        webView()->pause();
    }
}

void Renderer::resume()
{
    if (webView()) {
        webView()->resume();
    }
}

void Renderer::clearNativeHandlers()
{
    m_setNeedsRenderingCallback = nullptr;

    m_renderingPrepareCallback = nullptr;
    m_renderingFinishedCallback = nullptr;
    m_glRenderTargetCallbacks = {};
    m_compositorCommandCallbacks.reset();
    m_replayState.reset();
    m_softwareRenderTargetCallbacks = {};

    m_showSoftwareKeyboardIfPossibleCallback = nullptr;
    m_hideSoftwareKeyboardIfPossibleCallback = nullptr;

    m_onMakeCurrent = nullptr;
    m_onSwapBuffer = nullptr;
    m_onCreateSharedContext = nullptr;
    m_onDestroyContext = nullptr;
    m_onClearCurrentContext = nullptr;
    m_onMakeCurrentWithContext = nullptr;
    m_onGetProcAddress = nullptr;
    m_onIsSupportedExtension = nullptr;

    m_getScreenMatrix = nullptr;

    m_canRenderingCallback = nullptr;

    std::unordered_map<WindowHandlerKind, std::function<void(void*)>>().swap(
        m_handlersToCallbacks);
}

void Renderer::destroy()
{
    STARFISH_LOG_INFO("Renderer::destroy()");
    m_isDestroyed = true;
    clearResources();
    // The compositor owns GL resources; release them while its context and
    // host callbacks remain usable. Detaching first leaks these resources.
    if (m_compositorContext) {
        delete m_compositorContext;
        m_compositorContext = nullptr;
    }
#if !defined(STARFISH_HEADLESS)
    m_gl = nullptr;
#endif
    clearCurrentContext();
    clearNativeHandlers();
}

void Renderer::dispatchTouchEvent(TouchEventKind kind, TouchData* touches,
                                  size_t touchCount)
{
    // Scale on a local copy: callers reuse one TouchData array across
    // dispatches (Window::simulateClick passes the same array to
    // TouchEventStart and TouchEventEnd), so dividing by the device pixel
    // ratio in place would compound it on the second dispatch.
    std::vector<TouchData> scaledTouches(touches, touches + touchCount);
    touches = scaledTouches.data();
    const float devicePixelRatio = webView()->screenInfo().devicePixelRatio;
    for (size_t i = 0; i < touchCount; i++) {
        touches[i].setScreenX(touches[i].screenX() / devicePixelRatio);
        touches[i].setScreenY(touches[i].screenY() / devicePixelRatio);
        touches[i].setClientX(touches[i].clientX() / devicePixelRatio);
        touches[i].setClientY(touches[i].clientY() / devicePixelRatio);
    }
    webView()->dispatchTouchEvent(kind, touches, touchCount);
}

void Renderer::dispatchMouseEvent(MouseEventKind kind, MouseData data,
                                  bool isSimulation)
{
    bool isMouseEventMove = kind == MouseEventKind::MouseEventMove;
    if (!isSimulation && isMouseEventMove) {
        bool isHoldingDowngLButton =
            data.buttons() & MouseButtonsValue::LeftButtonDown;
        uint64_t dt = timestamp() - m_lastMouseMoveEventFiredTime;
        // Hover moves are throttled coarsely; drag moves (button held) are
        // throttled at ~60fps rather than processed unconditionally. The final
        // position is still delivered by the mouseup, so dropping intermediate
        // drag moves only reduces redundant work, it does not lose the target.
        uint64_t threshold = isHoldingDowngLButton
                                 ? MOUSE_MOVE_DRAG_EVENT_THRESHOLD
                                 : MOUSE_MOVE_EVENT_THRESHOLD;
        if (dt < threshold) {
            return;
        }
    }

    if (isMouseEventMove) {
        if (m_lastMouseMoveX == data.screenX() &&
            m_lastMouseMoveY == data.screenY()) {
            return;
        }
        m_lastMouseMoveX = data.screenX();
        m_lastMouseMoveY = data.screenY();
    } else {
        m_lastMouseMoveX = data.screenX();
        m_lastMouseMoveY = data.screenY();
    }
    const float dpr = webView()->screenInfo().devicePixelRatio;
    data.setScreenX(data.screenX() / dpr);
    data.setScreenY(data.screenY() / dpr);
    data.setClientX(data.clientX() / dpr);
    data.setClientY(data.clientY() / dpr);
    data.setPageX(data.pageX() / dpr);
    data.setPageY(data.pageY() / dpr);
    webView()->dispatchMouseEvent(kind, data);

    if (isMouseEventMove) {
        m_lastMouseMoveEventFiredTime = timestamp();
    }
}

void Renderer::dispatchMouseWheelEvent(float screenX, float screenY, int z,
                                       bool isVerticalWheelEvent)
{
    screenX /= webView()->screenInfo().devicePixelRatio;
    screenY /= webView()->screenInfo().devicePixelRatio;
    webView()->dispatchMouseWheelEvent(screenX, screenY, z,
                                       isVerticalWheelEvent);
}

void Renderer::dispatchKeyEvent(KeyEventKind kind, PlatformKeyEventData data)
{
    STARFISH_LOG_INFO("Renderer::dispatchKeyEvent %d", (int)data.keyValue());

    LongTaskFinder p("Renderer::dispatchKeyEvent", 1);

#ifdef STARFISH_ENABLE_VIRTUAL_CURSOR
    if (!isIMEEnabledNow()) {
        const int virtualCursorInitialSpeed = 1;
        const int virtualCursorMaxSpeed = 30;
        bool isMouseMoved = false;
        MouseEventKind eventKind = MouseEventMove;
#define ADJEST_VIRTUAL_CURSOR_POSITION()                                    \
    isMouseMoved = true;                                                    \
    if (m_virtualCursorX < 0) {                                             \
        m_virtualCursorX = 0;                                               \
        if (!m_isButtonOfVirtualCursorClicked) {                            \
            dispatchMouseWheelEvent(m_virtualCursorX, m_virtualCursorY, -1, \
                                    false);                                 \
        }                                                                   \
    }                                                                       \
    if (m_virtualCursorX >= width()) {                                      \
        m_virtualCursorX = width() - 1;                                     \
        if (!m_isButtonOfVirtualCursorClicked) {                            \
            dispatchMouseWheelEvent(m_virtualCursorX, m_virtualCursorY, 1,  \
                                    false);                                 \
        }                                                                   \
    }                                                                       \
    if (m_virtualCursorY < 0) {                                             \
        m_virtualCursorY = 0;                                               \
        if (!m_isButtonOfVirtualCursorClicked) {                            \
            dispatchMouseWheelEvent(m_virtualCursorX, m_virtualCursorY, -1, \
                                    true);                                  \
        }                                                                   \
    }                                                                       \
    if (m_virtualCursorY >= height()) {                                     \
        m_virtualCursorY = height() - 1;                                    \
        if (!m_isButtonOfVirtualCursorClicked) {                            \
            dispatchMouseWheelEvent(m_virtualCursorX, m_virtualCursorY, 1,  \
                                    true);                                  \
        }                                                                   \
    }
#define DO_REDRAW_DISPATCH()                                         \
    if (webView()->didCompositeBefore()) {                           \
        webView()->setNeedsComposite();                              \
    } else {                                                         \
        webView()->setNeedsPainting();                               \
    }                                                                \
    dispatchMouseEvent(                                              \
        eventKind,                                                   \
        MouseData(MouseData::MouseButtonValue::LeftButton,           \
                  m_isButtonOfVirtualCursorClicked                   \
                      ? MouseData::MouseButtonsValue::LeftButtonDown \
                      : MouseData::MouseButtonsValue::NoButtonDown,  \
                  m_virtualCursorX, m_virtualCursorY,                \
                  m_isButtonOfVirtualCursorClicked));
        if (KeyEventDown == kind) {
            if (data.keyCode() >= 37 && data.keyCode() <= 40) {
                auto ts = timestamp();
                if ((ts - m_virtualCursorMoveingLastTimestamp) > 250) {
                    m_virtualCursorSpeed = virtualCursorInitialSpeed;
                } else {
                    m_virtualCursorSpeed += 3;
                    if (m_virtualCursorSpeed > virtualCursorMaxSpeed) {
                        m_virtualCursorSpeed = virtualCursorMaxSpeed;
                    }
                }

                m_virtualCursorMoveingLastTimestamp = ts;
            }

            int virtualCursorSpeed = m_virtualCursorSpeed;

            if (data.keyValue() == ArrowLeftKey) {
                // left
                m_virtualCursorX -= virtualCursorSpeed;
                ADJEST_VIRTUAL_CURSOR_POSITION()
                DO_REDRAW_DISPATCH()
            } else if (data.keyValue() == ArrowUpKey) {
                // up
                m_virtualCursorY -= virtualCursorSpeed;
                ADJEST_VIRTUAL_CURSOR_POSITION()
                DO_REDRAW_DISPATCH()
            } else if (data.keyValue() == ArrowRightKey) {
                // right
                m_virtualCursorX += virtualCursorSpeed;
                ADJEST_VIRTUAL_CURSOR_POSITION()
                DO_REDRAW_DISPATCH()
            } else if (data.keyValue() == ArrowDownKey) {
                // down
                m_virtualCursorY += virtualCursorSpeed;
                ADJEST_VIRTUAL_CURSOR_POSITION()
                DO_REDRAW_DISPATCH()
            } else if (data.keyValue() == SpaceKey ||
                       data.keyValue() == EnterKey) {
                // click
                eventKind = MouseEventDown;
                m_isButtonOfVirtualCursorClicked = true;
                isMouseMoved = true;
                DO_REDRAW_DISPATCH()
            }
        } else {
            if (data.keyValue() == SpaceKey || data.keyValue() == EnterKey) {
                // click
                eventKind = MouseEventUp;
                m_isButtonOfVirtualCursorClicked = false;
                isMouseMoved = true;
                DO_REDRAW_DISPATCH()
            }
        }
        if (isMouseMoved) {
            return;
        }
    } else {
        if (data.keyValue() == EscapeKey) {
            webView()->blur();
            return;
        }
    }

#undef DO_REDRAW_DISPATCH
#undef ADJEST_VIRTUAL_CURSOR_POSITION
#endif

    if (kind == KeyEventKind::KeyEventDown ||
        kind == KeyEventKind::KeyEventUp) {
        bool active = kind == KeyEventKind::KeyEventDown;
        if (data.keyValue() == KeyValue::ShiftLeftKey ||
            data.keyValue() == KeyValue::ShiftRightKey) {
            m_eventModifierData.setShiftKey(active);
        } else if (data.keyValue() == KeyValue::AltLeftKey ||
                   data.keyValue() == KeyValue::AltRightKey) {
            m_eventModifierData.setAltKey(active);
        } else if (data.keyValue() == KeyValue::ControlLeftKey ||
                   data.keyValue() == KeyValue::ControlRightKey) {
            m_eventModifierData.setCtrlKey(active);
        } else if (data.keyValue() == KeyValue::MetaKey) {
            m_eventModifierData.setMetaKey(active);
        }
    }

    webView()->dispatchKeyEvent(kind, data);
}

void Renderer::dispatchCompositionEvent(CompositionEventKind kind, String* data,
                                        Optional<Node*> node)
{
    webView()->dispatchCompositionEvent(kind, data, node);
}

void Renderer::clearResources()
{
    if (m_renderingAnimator != TimerInvalidID) {
        webView()->timer()->removeGenericAnimator(m_renderingAnimator);
        m_renderingAnimator = TimerInvalidID;
    }
    if (m_nextFrameTimer != TimerInvalidID) {
        webView()->timer()->removeTimer(m_nextFrameTimer);
        m_nextFrameTimer = TimerInvalidID;
    }
    webView()->clearStackingContext();

    if (m_compositorContext) {
#if !defined(STARFISH_HEADLESS)
        // Resource cleanup can be queued after another WebView rendered.
        // GL names are scoped to the owning context/share group, not a thread.
        if (!m_isDestroyed) {
            makeCurrent();
        }
#endif
        m_compositorContext->onIdle();
    }
}

// One frame at 60Hz.
static constexpr unsigned frameIntervalMs = 16;

void Renderer::finishOutputCompositor(Compositor* compositor)
{
    m_finishingOutput = true;
    delete compositor;
    m_finishingOutput = false;
}

void Renderer::setNeedsRendering()
{
    if (UNLIKELY(!canRendering())) {
        return;
    }

    if (m_setNeedsRenderingCallback) {
        m_setNeedsRenderingCallback(this);
        return;
    }

    Renderer* renderer = this;

    if (renderer->m_renderingAnimator != TimerInvalidID) {
        return;
    }

    // The paced next frame renders this change too; rendering now would
    // add a frame inside the interval.
    if (renderer->m_nextFrameTimer != TimerInvalidID) {
        return;
    }

    renderer->m_renderingAnimator = webView()->timer()->addAnimator(
        nullptr,
        [](void* data) {
            Renderer* renderer = (Renderer*)data;
            if (!renderer->starfish()) {
                renderer->m_renderingAnimator = TimerInvalidID;
                return false;
            }

            uint64_t frameStartMs = tickCount();
            bool presented = false;
            if (renderer->width() != 0 && renderer->height() != 0) {
                presented = renderer->rendering().didPaintingOrCompositing;
            } else {
                STARFISH_LOG_WARN("Renderer size error");
            }

            if (renderer->webView()->needsContinuousRendering()) {
                STARFISH_ASSERT(!renderer->m_setNeedsRenderingCallback);
                uint64_t elapsedMs = tickCount() - frameStartMs;
                // A frame that took a whole interval was paced, by a swap
                // that waited for vsync or by its own work. Whether a swap
                // waits is up to the embedder, so its time proves nothing.
                // shortcut: caps displays above 60Hz at 60Hz, take the
                // interval from the embedder if high refresh rates matter.
                if (presented && elapsedMs >= frameIntervalMs) {
                    return true;
                }
                // Nothing reached the display, or presenting did not wait
                // for it, so nothing paced this frame; without a wait,
                // requestAnimationFrame callbacks would run back to back
                // instead of once per frame.
                // https://html.spec.whatwg.org/multipage/webappapis.html#update-the-rendering
                renderer->m_renderingAnimator = TimerInvalidID;
                renderer->scheduleNextFrame(
                    frameIntervalMs -
                    std::min<uint64_t>(elapsedMs, frameIntervalMs));
                return false;
            }

            renderer->m_renderingAnimator = TimerInvalidID;
            return false;
        },
        renderer);
}

void Renderer::scheduleNextFrame(unsigned delayMs)
{
    if (m_nextFrameTimer != TimerInvalidID) {
        return;
    }
    m_nextFrameTimer = webView()->timer()->addTimer(
        delayMs, nullptr,
        [](void* data) {
            Renderer* renderer = (Renderer*)data;
            renderer->m_nextFrameTimer = TimerInvalidID;
            renderer->setNeedsRendering();
        },
        this, false);
}

RenderResult Renderer::rendering()
{
    return renderFrame(m_renderingFinishedCallback);
}

RenderResult Renderer::renderFrame(
    const std::function<void(const RenderResult&)>& onPainted)
{
#ifdef STARFISH_ENABLE_TEST
    g_renderingCount++;
#endif
    if (UNLIKELY(!canRendering())) {
        return RenderResult();
    }

    auto renderResult = webView()->rendering();
    if (renderResult.didPaintingOrCompositing && onPainted) {
        onPainted(renderResult);
    }
    if (m_setNeedsRenderingCallback) {
        if (webView()->needsContinuousRendering()) {
            webView()->timer()->addAnimator(
                webView()->mainBrowsingContext()->window(),
                [](void* data) -> bool {
                    WebView* wv = (WebView*)data;
                    wv->setNeedsRendering();
                    return false;
                },
                webView());
        }
    }

    return renderResult;
}

void Renderer::registerCallbackHandler(
    WindowHandlerKind handlerKind, const std::function<void(void*)>& handler)
{
    auto it = m_handlersToCallbacks.find(handlerKind);
    if (it == m_handlersToCallbacks.end()) {
        m_handlersToCallbacks.insert(std::make_pair(handlerKind, handler));
    } else {
        it->second = handler;
    }
}

void Renderer::callHandler(WindowHandlerKind handlerKind, void* param)
{
    auto it = m_handlersToCallbacks.find(handlerKind);
    if (it == m_handlersToCallbacks.end()) {
        return;
    }

    struct Env : public gc {
        Renderer* renderer;
        WindowHandlerKind handlerKind;
        void* param;
    };

    Env* env = new Env();
    env->renderer = this;
    env->handlerKind = handlerKind;
    env->param = param;

    webView()->messageLoop()->addIdler(
        nullptr,
        [](size_t, void* env) {
            Env* e = (Env*)env;
            auto it = e->renderer->m_handlersToCallbacks.find(e->handlerKind);
            if (it != e->renderer->m_handlersToCallbacks.end()) {
                (it->second)(e->param);
            }
        },
        env);
}

void Renderer::registerCanRenderingCallback(
    const std::function<bool(Renderer* renderer)>& cb)
{
    m_canRenderingCallback = cb;
    m_webView->m_isActive = cb(this);
}

#ifdef STARFISH_ENABLE_VIRTUAL_CURSOR
template <typename T>
void Renderer::paintVirtualCursor(T canvas)
{
    if (m_virtualCursorX == -1) {
        m_virtualCursorX = width() / 2;
    }
    if (m_virtualCursorY == -1) {
        m_virtualCursorY = height() / 2;
    }
    if (!m_virtualCursorCanvasSurface) {
        m_virtualCursorCanvasSurface = CanvasSurface::create(this, 25, 36);
        Canvas* c = Canvas::create(webView(), m_virtualCursorCanvasSurface);
        c->drawImage(
            NativeImageData::create((const char*)g_virtualCursorPNGData,
                                    g_virtualCursorPNGDataSize),
            Unit::Rect(0, 0, 25, 36));
        delete c;
    }

    canvas->drawImage(m_virtualCursorCanvasSurface,
                      Unit::Rect(m_virtualCursorX, m_virtualCursorY, 25, 36));
}
template void Renderer::paintVirtualCursor<Canvas*>(Canvas*);
template void Renderer::paintVirtualCursor<Compositor*>(Compositor*);
#endif

void Renderer::onResize()
{
#ifdef STARFISH_ENABLE_VIRTUAL_CURSOR
    if (m_virtualCursorX > width()) {
        m_virtualCursorX = width() - 10;
    }
    if (m_virtualCursorY > height()) {
        m_virtualCursorY = height() - 10;
    }
#endif
    webView()->resize(width(), height());
}

void Renderer::setDevicePixelRatio(float dpr)
{
    webView()->setDevicePixelRatio(dpr);
    webView()->resize(width(), height());
}

float Renderer::getDevicePixelRatio()
{
    return webView()->screenInfo().devicePixelRatio;
}

#ifdef STARFISH_ENABLE_TEST
void Renderer::screenShot(std::string filePath, void (*callback)(void*),
                          void* data)
{
    bool oldNeedsPainting = webView()->m_needsPainting;
    bool oldOnLoad = g_fireOnloadEvent;
    g_fireOnloadEvent = true;
    g_forceRendering = true;
    webView()->setNeedsPainting();
    setenv("SCREEN_SHOT", filePath.data(), 1);
    rendering();
    setenv("SCREEN_SHOT", "", 1);
    g_fireOnloadEvent = oldOnLoad;
    g_forceRendering = false;

    webView()->m_needsPainting = oldNeedsPainting;
    webView()->setNeedsRendering();

    callback(data);
}
#endif
} // namespace Starfish
