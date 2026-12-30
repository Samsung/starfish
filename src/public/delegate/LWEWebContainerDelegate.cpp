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
#include "Starfish.h"

#include "public/contract/LWEWebContainerDelegate.h"
#include "ThreadedCallHelper.h"

#include "public/contract/LWEDelegate.h"
#include "SettingsBoolean.h"
#include "public/contract/SettingsDelegate.h"
#include "public/contract/ResourceErrorDelegate.h"

#include "core/modules/renderer/Renderer.h"
#include "PlatformImageGLAdapter.h"
#include "PlatformImageSoftwareAdapter.h"
#include "public/contract/ConsoleMessageDelegate.h"
#include "core/dom/Touch.h"
#include "core/extra/Console.h"
#include "browser/history/HistoryManager.h"
#include "core/page/BrowsingContext.h"
#include "core/page/Window.h"
#include "core/page/UserAgent.h"
#include "core/page/WebView.h"
#include "core/page/History.h"
#include "core/page/Location.h"
#include "core/dom/Document.h"
#include "binding/ScriptWrappable.h"
#include "JavaScriptNativeHandler.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/modules/message_loop/Timer.h"
#include "core/modules/profiling/Profiling.h"
#include "core/modules/tts/TTS.h"
#include "core/dom/MouseEvent.h"
#include "core/dom/KeyboardEvent.h"
#include "platform/network/http/HTTPCache.h"
#include "platform/event/PlatformKeyEventData.h"
#include "platform/loader/ResourceURL.h"
#include "platform/loader/ResourceLoader.h"

#include <EscargotPublic.h>
#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>

#define LWE_DEFAULT_FONT_SIZE 16
#define LWE_MIN_FONT_SIZE 1
#define LWE_MAX_FONT_SIZE 72

namespace LWEDelegate {
extern Starfish::Starfish* g_starfishInstance;

static int convertErrorCode(Starfish::RequestErrorType errortype)
{
    return static_cast<int>(errortype);
}

static std::string convertErrorDescriton(Starfish::RequestErrorType errortype)
{
    // TODO:
    switch (errortype) {
    case Starfish::RequestErrorType::UnknownError:
        return "UnknownError";

    case Starfish::RequestErrorType::HostLookupError:
        return "HostLookupError";

    case Starfish::RequestErrorType::UnsupportedAuthSchemeError:
        return "UnsupportedAuthSchemeError";

    case Starfish::RequestErrorType::AuthenticationError:
        return "AuthenticationError";

    case Starfish::RequestErrorType::ProxyAuthenticationError:
        return "ProxyAuthenticationError";

    case Starfish::RequestErrorType::ConnectError:
        return "ConnectError";

    case Starfish::RequestErrorType::IOError:
        return "IOError";

    case Starfish::RequestErrorType::TimeoutError:
        return "TimeoutError";

    case Starfish::RequestErrorType::RedirectLoopError:
        return "RedirectLoopError";

    case Starfish::RequestErrorType::UnsupportedSchemeError:
        return "UnsupportedSchemeError";

    case Starfish::RequestErrorType::FailedSSLHandshakeError:
        return "FailedSSLHandshakeError";

    case Starfish::RequestErrorType::BadURLError:
        return "BadURLError";

    case Starfish::RequestErrorType::FileError:
        return "FileError";

    case Starfish::RequestErrorType::FileNotFoundError:
        return "FileNotFoundError";

    case Starfish::RequestErrorType::TooManyRequestError:
        return "TooManyRequestError";

    default:
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }
    return 0;
}

static Starfish::ScriptValue nativeCallbackFunction(
    Starfish::ScriptExecutionState state, Starfish::ScriptValue thisValue,
    size_t argc, Starfish::ScriptValue* argv, bool isNewExpression)
{
    auto callee = Starfish::toCalleeObject(state);
    if (callee) {
        void* data = callee->extraData();
        if (data) {
            Starfish::ScriptWrappable* w = (Starfish::ScriptWrappable*)data;
            if (w->isJavaScriptNativeHandler()) {
                Starfish::JavaScriptNativeHandler* jsNhandler =
                    (Starfish::JavaScriptNativeHandler*)w;
                Starfish::String* result = Starfish::String::emptyString;
                Starfish::String* param = Starfish::String::emptyString;
                if (argc > 0) {
                    Starfish::ScriptValue arg0 = argv[0];
                    param = Starfish::toBrowserString(state, arg0);
                }
                result = jsNhandler->callNativeHandler(param);
                return Starfish::createScriptValue(
                    Starfish::createScriptString(result));
            }
        }
    }
    return Starfish::scriptUndefined();
}

static Starfish::WebView* createStarfishWebViewInstance(
    unsigned width, unsigned height, float devicePixelRatio,
    const char* defaultFontName, const char* locale, const char* timezoneID,
    bool useSwRenderer = false)
{
    if (!LWEDelegate::LWE::IsInitialized()) {
        STARFISH_LOG_ERROR(
            "You must call LWE::Initialize function before using WebContainer "
            "or WebView");
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }
    std::string customUserAgentString;
    std::string builtinPolyfillPathString;

    Starfish::LayoutUnit scaledWidth = width / devicePixelRatio;
    scaledWidth = scaledWidth.ceil();
    Starfish::LayoutUnit scaledHeight = height / devicePixelRatio;
    scaledHeight = scaledHeight.ceil();
    Starfish::ScreenInfo info;
    info.rect.setWidth(scaledWidth);
    info.rect.setHeight(scaledHeight);
    info.availableRect.setWidth(scaledWidth);
    info.availableRect.setHeight(scaledHeight);
    info.devicePixelRatio = devicePixelRatio;

    STARFISH_RELEASE_ASSERT(defaultFontName != nullptr);
    STARFISH_RELEASE_ASSERT(locale != nullptr);
    STARFISH_RELEASE_ASSERT(timezoneID != nullptr);

    // A headless process never paints, so it keeps its headless renderer.
    auto* starfish = LWEDelegate::g_starfishInstance;
    auto type = useSwRenderer && !starfish->isHeadless()
                    ? Starfish::StarfishRendererType::kSoftware
                    : starfish->rendererType();
    auto* renderer = Starfish::Renderer::create(starfish, type, width, height);

    ::Starfish::WebView* webView = ::Starfish::WebView::create(
        starfish, locale, timezoneID, renderer, LWE_DEFAULT_FONT_SIZE,
        Starfish::String::createASCIIString(defaultFontName,
                                            strlen(defaultFontName)),
        info,
        Starfish::String::fromUTF8(customUserAgentString.data(),
                                   customUserAgentString.size()),
        Starfish::String::fromUTF8(builtinPolyfillPathString.data(),
                                   builtinPolyfillPathString.size()));
    return webView;
}

class WebContainerImpl : public WebContainer {
public:
    virtual void RegisterPreRenderingHandler(
        const std::function<RenderInfo(void)>& cb) override;
    virtual void RegisterOnRenderedHandler(
        const std::function<void(
            WebContainer*, const RenderResult& renderResult)>& cb) override;
    virtual void UpdateBuffer(void* buffer, unsigned width, unsigned height,
                              unsigned stride);

    virtual void AddIdleCallback(void (*callback)(void*), void* data) override;
    virtual size_t AddTimeout(void (*callback)(void*), void* data,
                              size_t timeoutInMS) override;
    void ClearTimeout(size_t handle) override;

    void RegisterCanRenderingHandler(
        const std::function<bool(WebContainer*)>& cb) override;

    Settings* GetSettings() override;
    void LoadURL(const std::string& url) override;
    std::string GetURL() override;
    void LoadData(const std::string& data) override;
    void Reload() override;
    void StopLoading() override;
    void GoBack() override;
    void GoForward() override;
    bool CanGoBack() override;
    bool CanGoForward() override;
    void AddJavaScriptInterface(
        const std::string& exposedObjectName, const std::string& jsFunctionName,
        std::function<std::string(const std::string&)> cb) override;
    std::string EvaluateJavaScript(const std::string& script) override;
    void EvaluateJavaScript(
        const std::string& script,
        std::function<void(const std::string&)> cb) override;
    void ClearHistory() override;
    void Destroy() override;
    void Pause() override;
    void Resume() override;

    void ResizeTo(size_t width, size_t height) override;

    void Focus() override;
    void Blur() override;

    void SetSettings(const Settings* settings) override;
    void RemoveJavascriptInterface(const std::string& exposedObjectName,
                                   const std::string& jsFunctionName) override;
    void ClearCache() override;

    void RegisterOnReceivedErrorHandler(
        const std::function<void(WebContainer*, ResourceError*)>& cb) override;
    void RegisterOnPageParsedHandler(
        std::function<void(WebContainer*, const std::string&)> cb) override;
    void RegisterOnPageLoadedHandler(
        std::function<void(WebContainer*, const std::string&)> cb) override;
    void RegisterOnPageStartedHandler(
        const std::function<void(WebContainer*, const std::string&)>& cb)
        override;
    void RegisterOnLoadResourceHandler(
        const std::function<void(WebContainer*, const std::string&)>& cb)
        override;
    void RegisterShouldOverrideUrlLoadingHandler(
        const std::function<bool(WebContainer*, const std::string&)>& cb)
        override;
    void RegisterOnProgressChangedHandler(
        const std::function<void(WebContainer*, int progress)>& cb) override;
    void RegisterOnDownloadStartHandler(
        const std::function<void(WebContainer*, const std::string&,
                                 const std::string&, const std::string&,
                                 const std::string&, long)>& cb) override;

    void RegisterShowDropdownMenuHandler(
        const std::function<void(WebContainer*, const std::vector<std::string>*,
                                 int)>& cb) override;
    void RegisterShowAlertHandler(
        const std::function<void(WebContainer*, const std::string&,
                                 const std::string&)>& cb) override;

    void RegisterCustomFileResourceRequestHandlers(
        std::function<const char*(const char* path)> resolveFilePathCallback,
        std::function<void*(const char* path)> fileOpenCallback,
        std::function<size_t(uint8_t* destBuffer, size_t size, void* handle)>
            fileReadCallback,
        std::function<long int(void* handle)> fileLengthCallback,
        std::function<void(void* handle)> fileCloseCallback) override;

    void RegisterDebuggerShouldInitHandler(
        const std::function<void(const std::string& url, int port,
                                 bool& shouldInit)>& cb) override;
    void RegisterDebuggerShouldContinueWaitingHandler(
        const std::function<void(const std::string& url, int port,
                                 bool& shouldWait)>& cb) override;

    void RegisterOnIdleHandler(
        const std::function<void(WebContainer*)>& cb) override;

    void CallHandler(const std::string& handler, void* param) override;

    void SetUserAgentString(const std::string& userAgent) override;
    std::string GetUserAgentString() override;
    void SetCacheMode(int mode) override;
    int GetCacheMode() override;
    void SetDefaultFontSize(uint32_t size) override;
    uint32_t GetDefaultFontSize() override;

    void DispatchMouseMoveEvent(::LWE::MouseButtonValue button,
                                ::LWE::MouseButtonsValue buttons, double x,
                                double y) override;
    void DispatchMouseDownEvent(::LWE::MouseButtonValue button,
                                ::LWE::MouseButtonsValue buttons, double x,
                                double y) override;
    void DispatchMouseUpEvent(::LWE::MouseButtonValue button,
                              ::LWE::MouseButtonsValue buttons, double x,
                              double y) override;
    void DispatchMouseWheelEvent(double x, double y, int delta) override;
    void DispatchTouchStartEvent(const float* points, const int* ids,
                                 size_t pointCount) override;
    void DispatchTouchMoveEvent(const float* points, const int* ids,
                                size_t pointCount) override;
    void DispatchTouchEndEvent(const float* points, const int* ids,
                               size_t pointCount) override;
    void DispatchKeyDownEvent(::LWE::KeyValue keyCode) override;
    void DispatchKeyPressEvent(::LWE::KeyValue keyCode) override;
    void DispatchKeyUpEvent(::LWE::KeyValue keyCode) override;

    void DispatchCompositionStartEvent(
        const std::string& currentCompositionString) override;
    void DispatchCompositionUpdateEvent(
        const std::string& currentCompositionString) override;
    void DispatchCompositionEndEvent(
        const std::string& currentCompositionString) override;
    void RegisterOnShowSoftwareKeyboardIfPossibleHandler(
        const std::function<void(WebContainer*)>& cb) override;
    void RegisterOnHideSoftwareKeyboardIfPossibleHandler(
        const std::function<void(WebContainer*)>& cb) override;

    void SetUserData(const std::string& key, void* data) override;
    void* GetUserData(const std::string& key) override;

    std::string GetTitle() override;
    void ScrollTo(int x, int y) override;
    void ScrollBy(int x, int y) override;
    int GetScrollX() override;
    int GetScrollY() override;

    size_t Width() override;
    size_t Height() override;

    void RegisterSetNeedsRenderingCallback(
        const std::function<void(
            WebContainer*, const std::function<void()>& doRenderingFunction)>&
            cb) override;
    void SetDevicePixelRatio(float dpr) override;
    float GetDevicePixelRatio() override;

    virtual void RegisterGetScreenMatrixHandler(
        const std::function<TransformationMatrix(WebContainer*)>& cb) override;

    virtual void SetNeedsFullRepainting() override;

    void RegisterOnConsoleMessageHandler(
        const std::function<void(WebContainer*, const ConsoleMessage&)>& cb);

    WebContainerImpl(Starfish::WebView* webView);

    void SetGLFrameCommandCallbacks(const Starfish::GLFrameCommandCallbacks& cb)
    {
        ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() {
            m_webView->renderer()->registerGLFrameCommandCallbacks(cb);
        });
    }

    void TakeSharedGLReplayTextures(std::vector<unsigned>& textures)
    {
        ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() {
            auto* renderer = m_webView->renderer();
            auto* state = renderer->replayState();
            if (!state) {
                return;
            }
            renderer->waitForReplayReads();
            state->retiringTextures = &textures;
            m_webView->clearDrawnBuffers();
            state->retiringTextures.reset();
        });
    }

    void SetGLReplayCallbacks(const Starfish::GLReplayCallbacks& cb)
    {
        ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync(
            [&]() { m_webView->renderer()->registerGLReplayCallbacks(cb); });
    }

    void SetCompositorCommandCallbacks(
        const Starfish::CompositorCommandCallbacks& callbacks)
    {
        ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() {
            m_webView->renderer()->registerCompositorCommandCallbacks(
                callbacks);
        });
    }

    void SetGLRenderTargetCallbacks(
        const Starfish::GLRenderTargetCallbacks& callbacks)
    {
        ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() {
            m_webView->renderer()->registerGLRenderTargetCallbacks(callbacks);
        });
    }

    void SetSoftwareRenderTargetCallbacks(
        const Starfish::SoftwareRenderTargetCallbacks& callbacks)
    {
        m_webView->renderer()->registerSoftwareRenderTargetCallbacks(callbacks);
    }

private:
    // use Destroy function instead of using delete operator
    virtual ~WebContainerImpl()
    {
    }

    Starfish::WebView* m_webView = nullptr;
    void applyUserAgent(const std::string& userAgent);
#if defined(STARFISH_ANDROID)
    bool m_androidTablet = false;
#endif

    // Mouse-move coalescing. A burst of native motion events (e.g. dragging the
    // seek bar) would otherwise post one async task each, and every task forces
    // a hit-test + layoutIfNeeded on the LWE thread. We instead keep only the
    // newest position and post a single task while one is still pending, so a
    // fast drag collapses to one dispatch per drained queue. UA coalescing of
    // mousemove is permitted by the spec.
    std::mutex m_mouseMoveLock;
    bool m_mouseMovePending = false;
    ::LWE::MouseButtonValue m_mouseMoveButton = ::LWE::MouseButtonValue();
    ::LWE::MouseButtonsValue m_mouseMoveButtons = ::LWE::MouseButtonsValue();
    double m_mouseMoveX = 0;
    double m_mouseMoveY = 0;

    // Touch-move coalescing, mirroring the mouse-move coalescing above. Touch
    // panels report motion at 90-120Hz and every dispatched task runs a full
    // hit-test (plus touchmove and pointermove dispatch) on the LWE thread, so
    // without coalescing a drag during video playback builds a task backlog
    // and the page sees touch positions seconds behind the finger. Only
    // touchmove is coalesced; start/end/cancel stay one task each, and the
    // message loop's FIFO order guarantees a pending move still runs before a
    // subsequently posted end. UA coalescing of touchmove is permitted by the
    // spec.
    std::mutex m_touchMoveLock;
    bool m_touchMovePending = false;
    std::vector<::Starfish::TouchData> m_touchMoveData;

    // Tracks in-flight EvaluateJavaScript idlers so Destroy() can cancel any
    // not yet fired and synthesize their callback, avoiding a reentrant
    // evaluateJavaScript() call during teardown (hang) or a stray completion
    // hitting torn-down state.
    struct PendingEvaluateJavaScript {
        std::atomic<bool> fired{ false };
        std::atomic<bool> idlerFired{ false };
        size_t idlerHandle = 0;
        bool isMainThreadIdler = false;
        std::function<void(const std::string&)> cb;
        // Frees the Params* the idler owns; Destroy() calls this when it
        // cancels an idler that hasn't fired, since a cancelled idler's
        // callback (which normally does `delete p`) never runs.
        std::function<void()> cancelParams;
    };
    using PendingEvaluateJavaScriptPtr =
        std::shared_ptr<PendingEvaluateJavaScript>;

    std::mutex m_pendingEvalLock;
    std::vector<PendingEvaluateJavaScriptPtr> m_pendingEvalCallbacks;
};

WebContainer* WebContainer::CreateWithBuffer(void* buffer, unsigned width,
                                             unsigned height, unsigned stride,
                                             float scaleFactor,
                                             const char* defaultFontName,
                                             const char* locale,
                                             const char* timezoneID)
{
    STARFISH_RELEASE_ASSERT(defaultFontName != nullptr);
    STARFISH_RELEASE_ASSERT(locale != nullptr);
    STARFISH_RELEASE_ASSERT(timezoneID != nullptr);

    WebContainer* newWebContainer = nullptr;
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        Starfish::WebView* webView = createStarfishWebViewInstance(
            width, height, scaleFactor, defaultFontName, locale, timezoneID,
            true);

        newWebContainer = new (NoGC) WebContainerImpl(webView);
        newWebContainer->UpdateBuffer(buffer, width, height, stride);
    });
    return newWebContainer;
}

WebContainer* WebContainer::Create(unsigned width, unsigned height,
                                   float scaleFactor,
                                   const char* defaultFontName,
                                   const char* locale, const char* timezoneID)
{
    STARFISH_RELEASE_ASSERT(defaultFontName != nullptr);
    STARFISH_RELEASE_ASSERT(locale != nullptr);
    STARFISH_RELEASE_ASSERT(timezoneID != nullptr);

    WebContainer* newWebContainer = nullptr;
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        Starfish::WebView* webView = createStarfishWebViewInstance(
            width, height, scaleFactor, defaultFontName, locale, timezoneID);

        newWebContainer = new (NoGC) WebContainerImpl(webView);
    });
    return newWebContainer;
}

void WebContainerImpl::UpdateBuffer(void* buffer, unsigned width,
                                    unsigned height, unsigned stride)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        ResizeTo(width, height);
        m_webView->renderer()->updateDrawingBufferAddress(buffer, stride);
    });
}

void WebContainerImpl::RegisterPreRenderingHandler(
    const std::function<WebContainer::RenderInfo(void)>& cb)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        m_webView->renderer()->registerRenderingPrepareCallback(
            [cb](void) -> Starfish::RenderInfo {
                WebContainer::RenderInfo tmp = cb();
                Starfish::RenderInfo result;
                result.updatedBufferAddress = tmp.updatedBufferAddress;
                result.bufferStride = tmp.bufferStride;

                return result;
            });
    });
}

void WebContainerImpl::RegisterOnRenderedHandler(
    const std::function<void(WebContainer*, const WebContainer::RenderResult&)>&
        cb)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        m_webView->renderer()->registerRenderingFinishedCallback(
            [this, cb](const Starfish::RenderResult& renderResult) {
                WebContainer::RenderResult result;
                result.updatedX = (int)renderResult.updateRect.x();
                result.updatedY = (int)renderResult.updateRect.y();
                result.updatedWidth = (int)renderResult.updateRect.width();
                result.updatedHeight = (int)renderResult.updateRect.height();
                result.updatedBufferAddress =
                    m_webView->renderer()->drawingBufferAddress();
                result.bufferImageWidth = m_webView->renderer()->width();
                result.bufferImageHeight = m_webView->renderer()->height();
                cb(this, result);
            });
    });
}

WebContainer* WebContainer::CreateGL(const WebContainerArguments& args,
                                     const RendererGLConfiguration& config)
{
    if (LWEDelegate::g_starfishInstance->isHeadless()) {
        STARFISH_LOG_ERROR(
            "LWE was initialized headless; a GL view never "
            "paints, create it with CreateHeadless instead");
    }
    WebContainer* newWebContainer = nullptr;
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        Starfish::WebView* webView = createStarfishWebViewInstance(
            args.width, args.height, args.devicePixelRatio,
            args.defaultFontName, args.locale, args.timezoneID);

        newWebContainer = new (NoGC) WebContainerImpl(webView);

        webView->renderer()->registerOnMakeCurrent(
            [config, newWebContainer](Starfish::Renderer* renderer) {
                config.onMakeCurrent(newWebContainer);
            });

        webView->renderer()->registerOnSwapBuffers(
            [config, newWebContainer](Starfish::Renderer* renderer,
                                      bool mayNeedsSync) {
                config.onSwapBuffers(newWebContainer, mayNeedsSync);
            });

        if (config.onCreateSharedContext) {
            webView->renderer()->registerOnCreateSharedContext(
                [config,
                 newWebContainer](Starfish::Renderer* renderer) -> uintptr_t {
                    return config.onCreateSharedContext(newWebContainer);
                });
        }
        if (config.onDestroyContext) {
            webView->renderer()->registerOnDestroyContext(
                [config, newWebContainer](Starfish::Renderer* renderer,
                                          uintptr_t context) -> bool {
                    return config.onDestroyContext(newWebContainer, context);
                });
        }
        if (config.onClearCurrentContext) {
            webView->renderer()->registerOnClearCurrentContext(
                [config,
                 newWebContainer](Starfish::Renderer* renderer) -> bool {
                    return config.onClearCurrentContext(newWebContainer);
                });
        }
        if (config.onMakeCurrentWithContext) {
            webView->renderer()->registerOnMakeCurrentWithContext(
                [config, newWebContainer](Starfish::Renderer* renderer,
                                          uintptr_t context) -> bool {
                    return config.onMakeCurrentWithContext(newWebContainer,
                                                           context);
                });
        }
        if (config.onGetProcAddress) {
            webView->renderer()->registerOnGetProcAddress(
                [config, newWebContainer](Starfish::Renderer* renderer,
                                          const char* name) -> void* {
                    return config.onGetProcAddress(newWebContainer, name);
                });
        }
        if (config.onIsSupportedExtension) {
            webView->renderer()->registerOnIsSupportedExtension(
                [config, newWebContainer](Starfish::Renderer* renderer,
                                          const char* extension) -> bool {
                    return config.onIsSupportedExtension(newWebContainer,
                                                         extension);
                });
        }
    });
    return newWebContainer;
}

WebContainer* WebContainer::CreateWithPlatformImage(
    const WebContainerArguments& args, const OnPrepareImage& prepareImageCb,
    const OnFlush& flushCb)
{
    WebContainer* newWebContainer = nullptr;
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        Starfish::WebView* webView = createStarfishWebViewInstance(
            args.width, args.height, args.devicePixelRatio,
            args.defaultFontName, args.locale, args.timezoneID, true);

        newWebContainer = new (NoGC) WebContainerImpl(webView);

        auto adapter = std::make_shared<PlatformImageSoftwareAdapter>();

        Starfish::SoftwareRenderTargetCallbacks callbacks;
        callbacks.acquire = [prepareImageCb,
                             adapter](Starfish::SoftwareRenderTarget& target) {
            target = adapter->map(prepareImageCb().imageAddress);
            return target.pixels != nullptr;
        };
        callbacks.release = [newWebContainer, flushCb, adapter](bool rendered) {
            adapter->unmap();
            if (rendered) {
                flushCb(newWebContainer, true);
            }
        };
        webView->renderer()->registerSoftwareRenderTargetCallbacks(callbacks);
    });
    return newWebContainer;
}

WebContainer* WebContainer::CreateGLWithPlatformImage(
    const WebContainerArguments& args, const RendererGLConfiguration& config,
    const OnPrepareImage& prepareImageCb, const OnFlush& flushCb)
{
    WebContainer* newWebContainer = nullptr;
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        Starfish::WebView* webView = createStarfishWebViewInstance(
            args.width, args.height, args.devicePixelRatio,
            args.defaultFontName, args.locale, args.timezoneID);

        newWebContainer = new (NoGC) WebContainerImpl(webView);

        webView->renderer()->registerOnMakeCurrent(
            [config, newWebContainer](Starfish::Renderer* renderer) {
                config.onMakeCurrent(newWebContainer);
            });

        webView->renderer()->registerOnSwapBuffers(
            [config, newWebContainer](Starfish::Renderer* renderer,
                                      bool mayNeedsSync) {
                config.onSwapBuffers(newWebContainer, mayNeedsSync);
            });

        if (config.onCreateSharedContext) {
            webView->renderer()->registerOnCreateSharedContext(
                [config,
                 newWebContainer](Starfish::Renderer* renderer) -> uintptr_t {
                    return config.onCreateSharedContext(newWebContainer);
                });
        }
        if (config.onDestroyContext) {
            webView->renderer()->registerOnDestroyContext(
                [config, newWebContainer](Starfish::Renderer* renderer,
                                          uintptr_t context) -> bool {
                    return config.onDestroyContext(newWebContainer, context);
                });
        }
        if (config.onClearCurrentContext) {
            webView->renderer()->registerOnClearCurrentContext(
                [config,
                 newWebContainer](Starfish::Renderer* renderer) -> bool {
                    return config.onClearCurrentContext(newWebContainer);
                });
        }
        if (config.onMakeCurrentWithContext) {
            webView->renderer()->registerOnMakeCurrentWithContext(
                [config, newWebContainer](Starfish::Renderer* renderer,
                                          uintptr_t context) -> bool {
                    return config.onMakeCurrentWithContext(newWebContainer,
                                                           context);
                });
        }
        if (config.onGetProcAddress) {
            webView->renderer()->registerOnGetProcAddress(
                [config, newWebContainer](Starfish::Renderer* renderer,
                                          const char* name) -> void* {
                    return config.onGetProcAddress(newWebContainer, name);
                });
        }
        if (config.onIsSupportedExtension) {
            webView->renderer()->registerOnIsSupportedExtension(
                [config, newWebContainer](Starfish::Renderer* renderer,
                                          const char* extension) -> bool {
                    return config.onIsSupportedExtension(newWebContainer,
                                                         extension);
                });
        }
#if defined(STARFISH_ENABLE_TBM_PLATFORM_IMAGE)
        auto adapter = std::make_shared<PlatformImageGLAdapter>();
        Starfish::GLRenderTargetCallbacks callbacks;
        callbacks.acquire = [adapter, prepareImageCb, flushCb, newWebContainer,
                             webView](Starfish::GLRenderTarget& target) {
            auto image = prepareImageCb();
            if (!adapter->acquire(
                    static_cast<tbm_surface_h>(image.imageAddress), target)) {
                flushCb(newWebContainer, true);
                return false;
            }
            auto matrix = webView->renderer()->screenMatrix();
            target.matrix[0] = matrix.scaleX;
            target.matrix[1] = matrix.skewX;
            target.matrix[2] = matrix.translateX;
            target.matrix[3] = matrix.skewY;
            target.matrix[4] = matrix.scaleY;
            target.matrix[5] = matrix.translateY;
            target.matrix[6] = matrix.perspectiveX;
            target.matrix[7] = matrix.perspectiveY;
            target.matrix[8] = matrix.perspectiveScale;
            return true;
        };
        callbacks.release = [adapter, flushCb, newWebContainer](bool rendered) {
            adapter->release(rendered);
            flushCb(newWebContainer, rendered);
        };
        webView->renderer()->registerGLRenderTargetCallbacks(callbacks);
#endif
    });
    return newWebContainer;
}

WebContainer* WebContainer::CreateHeadless(unsigned width, unsigned height,
                                           float devicePixelRatio,
                                           const char* defaultFontName,
                                           const char* locale,
                                           const char* timezoneID)
{
    WebContainer* newWebContainer = nullptr;
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        Starfish::WebView* webView =
            createStarfishWebViewInstance(width, height, devicePixelRatio,
                                          defaultFontName, locale, timezoneID);
        newWebContainer = new (NoGC) WebContainerImpl(webView);
    });
    return newWebContainer;
}

void WebContainerImpl::ResizeTo(size_t width, size_t height)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        m_webView->renderer()->resizeTo((int)width, (int)height);
    });
}

WebContainerImpl::WebContainerImpl(Starfish::WebView* webView)
    : m_webView(webView)
{
}

void WebContainerImpl::AddIdleCallback(void (*callback)(void*), void* data)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        struct Data : public gc {
            void (*callback)(void*);
            void* data;
        };

        Data* d = new Data();
        d->callback = callback;
        d->data = data;
        m_webView->messageLoop()->addIdler(
            nullptr,
            [](size_t, void* data) {
                Data* d = (Data*)data;
                d->callback(d->data);
            },
            d);
    });
}

size_t WebContainerImpl::AddTimeout(void (*callback)(void*), void* data,
                                    size_t timeoutInMS)
{
    size_t ret = 0;
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        struct Data : public gc {
            void (*callback)(void*);
            void* data;
        };

        Data* d = new Data();
        d->callback = callback;
        d->data = data;
        ret = m_webView->timer()->addTimer(
            timeoutInMS, nullptr,
            [](void* data) {
                Data* d = (Data*)data;
                d->callback(d->data);
            },
            d, false);
    });
    return ret;
}

void WebContainerImpl::ClearTimeout(size_t handle)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(),
        [=]() -> void { m_webView->timer()->removeTimer(handle); });
}

void WebContainerImpl::RegisterCanRenderingHandler(
    const std::function<bool(WebContainer*)>& cb)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        m_webView->renderer()->registerCanRenderingCallback(
            [this, cb](Starfish::Renderer* renderer) -> bool {
                return cb(this);
            });
    });
}

Settings* WebContainerImpl::GetSettings()
{
    Settings* result = nullptr;
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
#if defined(STARFISH_ANDROID)
        result =
            Settings::Create(Starfish::defaultUserAgent(m_androidTablet), "");
#else
        result = Settings::Create(Starfish::defaultUserAgent(), "");
#endif
        result->SetUserAgentString(m_webView->userAgent()->toUTF8NonGCString());
#ifdef STARFISH_ENABLE_HTTPCACHE
        Optional<::Starfish::HTTPCache*> cache =
            m_webView->starfish()->httpCache();
        if (cache.hasValue()) {
            result->SetCacheMode(cache->cacheMode());
        } else {
            result->SetCacheMode(::Starfish::HTTPCache::LOAD_NO_CACHE);
        }
#endif
        result->SetProxyURL(m_webView->proxyURL());
#ifdef STARFISH_ENABLE_TTS
        result->SetTTSMode(m_webView->tts()->mode());
        result->SetTTSLanguage(m_webView->tts()->userLanguage());
#endif
        result->SetWebSecurityMode(m_webView->getWebSecurityMode());
        result->SetIdleModeJob(m_webView->idleModeJob());
        result->SetIdleModeCheckIntervalInMS(
            m_webView->idleModeCheckIntervalInMS());
        result->SetNeedsDownloadWebFontsEarly(
            m_webView->needsDownloadWebFontsEarly());
        result->SetNeedsDownScaleImageResourceLargerThan(
            m_webView->needsDownScaleImageResourceLargerThan());
        result->SetMaxVideoDecodeSize(m_webView->maxVideoDecodeWidth(),
                                      m_webView->maxVideoDecodeHeight());
        result->SetScrollbarVisible(m_webView->scrollbarVisible());
        result->SetUseExternalPopup(m_webView->useExternalPopup());
        result->SetUseSpatialNavigation(m_webView->useSpatialNavigation());
    });
    return result;
}

void WebContainerImpl::LoadURL(const std::string& url)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->loadHTMLDocument(
                Starfish::String::fromUTF8(url.data(), url.size()));
        });
}

std::string WebContainerImpl::GetURL()
{
    std::string ret;
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        if (m_webView->mainBrowsingContext()) {
            ret = m_webView->mainBrowsingContext()
                      ->window()
                      ->location()
                      ->url()
                      ->urlString()
                      ->toUTF8NonGCString();
        }
    });
    return ret;
}

void WebContainerImpl::LoadData(const std::string& data)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            if (data.size() > 0) {
                auto dataURI =
                    Starfish::Base64Utils::encodeBase64HTMLDataURI(data);
                m_webView->loadHTMLDocument(
                    Starfish::String::fromUTF8(dataURI.data(), dataURI.size()));
            } else {
                m_webView->loadHTMLDocument(
                    Starfish::String::fromUTF8("about:blank"));
            }
        });
}

void WebContainerImpl::Reload()
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            if (m_webView->mainBrowsingContext()) {
                m_webView->mainBrowsingContext()
                    ->window()
                    ->location()
                    ->reload();
            }
        });
}

void WebContainerImpl::StopLoading()
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            STARFISH_ASSERT(m_webView);
            m_webView->cancelPendingNavigation();
            if (m_webView->mainBrowsingContext()) {
                m_webView->mainBrowsingContext()
                    ->document()
                    ->resourceLoader()
                    .clear();
            }
        });
}

void WebContainerImpl::GoBack()
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            if (m_webView->mainBrowsingContext()) {
                m_webView->mainBrowsingContext()->window()->history()->back();
            }
        });
}

void WebContainerImpl::GoForward()
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            if (m_webView->mainBrowsingContext()) {
                m_webView->mainBrowsingContext()
                    ->window()
                    ->history()
                    ->forward();
            }
        });
}

bool WebContainerImpl::CanGoBack()
{
    bool ret = false;
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        if (m_webView->mainBrowsingContext()) {
            ret = m_webView->mainBrowsingContext()
                      ->window()
                      ->history()
                      ->canGoBack();
        }
    });
    return ret;
}

bool WebContainerImpl::CanGoForward()
{
    bool ret = false;
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        if (m_webView->mainBrowsingContext()) {
            ret = m_webView->mainBrowsingContext()
                      ->window()
                      ->history()
                      ->canGoForward();
        }
    });
    return ret;
}

void WebContainerImpl::AddJavaScriptInterface(
    const std::string& exposedObjectName, const std::string& jsFunctionName,
    std::function<std::string(const std::string&)> cb)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            Starfish::String* objectName = Starfish::String::fromUTF8(
                exposedObjectName.data(), exposedObjectName.size());
            Starfish::String* functionName = Starfish::String::fromUTF8(
                jsFunctionName.data(), jsFunctionName.size());

            m_webView->addJavaScriptNativeInterface(
                objectName, functionName,
                new Starfish::JavaScriptNativeHandler(m_webView, functionName,
                                                      cb),
                nativeCallbackFunction);

            if (m_webView->mainBrowsingContext()) {
                Starfish::registerJavaScriptNativeInterface(
                    m_webView->mainBrowsingContext()
                        ->window()
                        ->scriptBindingInstance(),
                    objectName, functionName,
                    new Starfish::JavaScriptNativeHandler(m_webView,
                                                          functionName, cb),
                    nativeCallbackFunction);
            }
        });
}

std::string WebContainerImpl::EvaluateJavaScript(const std::string& script)
{
    std::string ret;
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        ret = m_webView
                  ->evaluateJavaScript(
                      Starfish::String::fromUTF8(script.data(), script.size()))
                  ->toUTF8NonGCString();
    });
    return ret;
}

void WebContainerImpl::EvaluateJavaScript(
    const std::string& script, std::function<void(const std::string&)> cb)
{
    struct Params {
        Starfish::WebView* webview;
        std::string script;
        std::function<void(const std::string&)> cb;
        PendingEvaluateJavaScriptPtr pending;
    };
    Params* p = new Params;
    p->webview = m_webView;
    p->script = script;

    auto pending = std::make_shared<PendingEvaluateJavaScript>();
    pending->cb = cb;
    pending->cancelParams = [p] { delete p; };
    p->pending = pending;
    p->cb = [this, pending](const std::string& result) {
        bool expected = false;
        if (!pending->fired.compare_exchange_strong(expected, true)) {
            return;
        }
        {
            std::lock_guard<std::mutex> lock(m_pendingEvalLock);
            auto& v = m_pendingEvalCallbacks;
            v.erase(std::remove(v.begin(), v.end(), pending), v.end());
        }
        pending->cb(result);
    };

    // Locked so Destroy() never observes a pending entry before idlerHandle is
    // set.
    std::lock_guard<std::mutex> lock(m_pendingEvalLock);
    m_pendingEvalCallbacks.push_back(pending);

    if (Starfish::isMainThread()) {
        pending->isMainThreadIdler = true;
        pending->idlerHandle = p->webview->messageLoop()->addIdler(
            m_webView->mainBrowsingContext()
                ? p->webview->mainBrowsingContext()->window()
                : nullptr,
            [](size_t handle, void* data) {
                STARFISH_ASSERT(data != nullptr);
                Params* p = (Params*)data;
                p->pending->idlerFired.store(true, std::memory_order_relaxed);
                p->webview->evaluateJavaScript(
                    Starfish::String::fromUTF8(p->script.data(),
                                               p->script.size()),
                    p->cb);
                delete p;
            },
            p);
    } else {
        pending->isMainThreadIdler = false;
        pending->idlerHandle =
            p->webview->messageLoop()->addIdlerWithNoGCRootingInOtherThread(
                m_webView->mainBrowsingContext()
                    ? p->webview->mainBrowsingContext()->window()
                    : nullptr,
                [](size_t handle, void* data) {
                    STARFISH_ASSERT(data != nullptr);
                    Params* p = (Params*)data;
                    p->pending->idlerFired.store(true,
                                                 std::memory_order_relaxed);
                    p->webview->evaluateJavaScript(
                        Starfish::String::fromUTF8(p->script.data(),
                                                   p->script.size()),
                        p->cb);
                    delete p;
                },
                p);
    }
}

void WebContainerImpl::ClearHistory()
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(),
        [=]() -> void { m_webView->historyManager()->clear(); });
}

void WebContainerImpl::Destroy()
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        std::vector<PendingEvaluateJavaScriptPtr> pendingToDrain;
        {
            std::lock_guard<std::mutex> lock(m_pendingEvalLock);
            pendingToDrain.swap(m_pendingEvalCallbacks);
        }
        for (auto& pending : pendingToDrain) {
            bool fired = pending->idlerFired.load(std::memory_order_relaxed);
            if (!fired) {
                if (pending->isMainThreadIdler) {
                    m_webView->messageLoop()->removeIdler(pending->idlerHandle);
                } else {
                    m_webView->messageLoop()->removeIdlerWithNoGCRooting(
                        pending->idlerHandle);
                }
                // The idler is cancelled unfired, so its callback (which
                // owns `delete p`) never runs; free it here instead.
                pending->cancelParams();
            }
            bool expected = false;
            if (pending->fired.compare_exchange_strong(expected, true)) {
                pending->cb(std::string());
            }
        }

        m_webView->destroy();
        m_webView = nullptr;
        GC_FREE(this);
    });
}

void WebContainerImpl::Resume()
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync(
        [&]() -> void { m_webView->renderer()->resume(); });
}

void WebContainerImpl::Pause()
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync(
        [&]() -> void { m_webView->renderer()->pause(); });
}

void WebContainerImpl::Focus()
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(),
        [=]() -> void { m_webView->renderer()->webView()->focus(); });
}

void WebContainerImpl::Blur()
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(),
        [=]() -> void { m_webView->renderer()->webView()->blur(); });
}

void WebContainerImpl::SetSettings(const Settings* settings)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            applyUserAgent(settings->GetUserAgentString());
            m_webView->setProxyURL(settings->GetProxyURL());
#ifdef STARFISH_ENABLE_TTS
            m_webView->tts()->setMode(settings->GetTTSMode());
            m_webView->tts()->setUserLanguage(settings->GetTTSLanguage());
#endif
            unsigned char r, g, b, a;
            settings->GetBaseBackgroundColor(r, g, b, a);
            m_webView->setBaseBackgroundColor(
                Starfish::Unit::Color(r, g, b, a));
            settings->GetBaseForegroundColor(r, g, b, a);
            m_webView->setBaseForegroundColor(
                Starfish::Unit::Color(r, g, b, a));
#ifdef STARFISH_ENABLE_HTTPCACHE
            Optional<::Starfish::HTTPCache*> cache =
                m_webView->starfish()->httpCache();
            if (cache.hasValue()) {
                cache->setCacheMode(settings->GetCacheMode());
            } else {
                STARFISH_LOG_ERROR(
                    "Http Cache could not initialized. So Changing cache mode "
                    "is no "
                    "effect.. ");
            }
#endif
            m_webView->setWebSecurityMode(settings->GetWebSecurityMode());
            m_webView->setIdleModeJob(settings->GetIdleModeJob());
            m_webView->setIdleModeCheckIntervalInMS(
                settings->GetIdleModeCheckIntervalInMS());
            m_webView->setNeedsDownloadWebFontsEarly(
                settings->NeedsDownloadWebFontsEarly());
            m_webView->setUseHttp2(settings->UseHttp2());
            // These three have no typed accessor on Settings, so they are read
            // straight out of the map.
            m_webView->setVideoOverlayEnabled(
                ParseBool(settings->GetSetting("videoOverlayEnabled")));
            m_webView->setNeedsDownScaleImageResourceLargerThan(
                settings->NeedsDownScaleImageResourceLargerThan());
            {
                uint32_t width = 0, height = 0;
                settings->GetMaxVideoDecodeSize(width, height);
                if (width && height) {
                    m_webView->setMaxVideoDecodeSize(width, height);
                }
            }
            m_webView->setScrollbarVisible(settings->ScrollbarVisible());
            // Default-on: an absent key (host built against an older
            // Settings) keeps the default true; ParseBool handles any
            // casing of "True"/"False" consistently with the other readers.
            std::string linkEffect = settings->GetSetting("linkEffectEnabled");
            m_webView->setLinkEffectEnabled(linkEffect.empty() ||
                                            ParseBool(linkEffect));
            m_webView->setUseExternalPopup(settings->UseExternalPopup());
            m_webView->setUseSpatialNavigation(
                settings->UseSpatialNavigation());
            m_webView->setShowFps(
                ParseBool(settings->GetSetting("--show-fps")));
            m_webView->setShowLoadFailMsg(
                ParseBool(settings->GetSetting("showLoadFailMsg")));

            delete settings;
        });
}

void WebContainerImpl::RemoveJavascriptInterface(
    const std::string& exposedObjectName, const std::string& jsFunctionName)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            Starfish::String* objectName = Starfish::String::fromUTF8(
                exposedObjectName.data(), exposedObjectName.size());
            Starfish::String* functionName = Starfish::String::fromUTF8(
                jsFunctionName.data(), jsFunctionName.size());

            m_webView->removeJavaScriptNativeInterface(objectName,
                                                       functionName);

            if (m_webView->mainBrowsingContext()) {
                if (!jsFunctionName.empty()) {
                    Starfish::unregisterJavaScriptNativeInterface(
                        m_webView->mainBrowsingContext()
                            ->window()
                            ->scriptBindingInstance(),
                        objectName, functionName);
                } else {
                    Starfish::unregisterJavaScriptNativeInterface(
                        m_webView->mainBrowsingContext()
                            ->window()
                            ->scriptBindingInstance(),
                        objectName);
                }
            }
        });
}
void WebContainerImpl::ClearCache()
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
#ifdef STARFISH_ENABLE_HTTPCACHE
            Optional<::Starfish::HTTPCache*> cache =
                m_webView->starfish()->httpCache();
            if (cache.hasValue()) {
                cache->clear();
            }
#endif
        });
}

void WebContainerImpl::RegisterOnReceivedErrorHandler(
    const std::function<void(WebContainer*, ResourceError*)>& cb)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->registerPublicWebViewHandler(
                Starfish::OnReceivedError, [this, cb](void* param) -> void {
                    struct Param {
                        Starfish::RequestErrorType errorCode;
                        Starfish::String* url;
                    };
                    Param* p = (Param*)param;
                    ResourceError* error = ResourceError::Create(
                        convertErrorCode(p->errorCode),
                        convertErrorDescriton(p->errorCode),
                        p->url->toUTF8NonGCString());
                    cb(this, error);
                    delete error;
                });
        });
}

void WebContainerImpl::RegisterOnPageParsedHandler(
    std::function<void(WebContainer*, const std::string&)> cb)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->registerPublicWebViewHandler(
                Starfish::OnPageParsed, [this, cb](void* param) -> void {
                    struct Param {
                        Starfish::String* url;
                    };
                    Param* p = (Param*)param;
                    cb(this, p->url->toUTF8NonGCString());
                });
        });
}

void WebContainerImpl::RegisterOnPageLoadedHandler(
    std::function<void(WebContainer*, const std::string&)> cb)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->registerPublicWebViewHandler(
                Starfish::OnPageLoaded, [this, cb](void* param) -> void {
                    struct Param {
                        Starfish::String* url;
                    };
                    Param* p = (Param*)param;
                    cb(this, p->url->toUTF8NonGCString());
                });
        });
}

void WebContainerImpl::RegisterOnPageStartedHandler(
    const std::function<void(WebContainer*, const std::string&)>& cb)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->registerPublicWebViewHandler(
                Starfish::OnPageStarted, [this, cb](void* param) -> void {
                    struct Param {
                        Starfish::String* url;
                    };
                    Param* p = (Param*)param;
                    cb(this, p->url->toUTF8NonGCString());
                });
        });
}

void WebContainerImpl::RegisterOnLoadResourceHandler(
    const std::function<void(WebContainer*, const std::string&)>& cb)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->registerPublicWebViewHandler(
                Starfish::OnLoadResource, [this, cb](void* param) -> void {
                    struct Param {
                        Starfish::String* url;
                    };
                    Param* p = (Param*)param;
                    cb(this, p->url->toUTF8NonGCString());
                });
        });
}

void WebContainerImpl::RegisterShouldOverrideUrlLoadingHandler(
    const std::function<bool(WebContainer*, const std::string&)>& cb)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->registerPublicWebViewHandler(
                Starfish::ShouldOverrideUrlLoading,
                [this, cb](void* param) -> void {
                    struct Param {
                        Starfish::ResourceURL* url;
                        Starfish::ReferrerURL* referrerURL;
                        bool canNavigate;
                        bool force;
                    };
                    Param* p = (Param*)param;
                    bool ret = cb(
                        this, p->url->urlString()->toUTF8NonGCString().data());
                    if ((ret == false) && p->canNavigate) {
                        // continue loading
                        m_webView->navigateAsync(
                            p->url, Starfish::HistoryManagerAction::Add,
                            p->referrerURL);
                    }
                });
        });
}

void WebContainerImpl::RegisterOnDownloadStartHandler(
    const std::function<void(WebContainer*, const std::string&,
                             const std::string&, const std::string&,
                             const std::string&, long)>& cb)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->registerPublicWebViewHandler(
                Starfish::OnDownloadStart, [this, cb](void* param) -> void {
                    struct Param {
                        std::string url;
                        std::string userAgent;
                        std::string contentDisposition;
                        std::string mimetype;
                        long contentLength;
                    };
                    STARFISH_LOG_ERROR(
                        "Http Cache could not initialized. So Changing cache "
                        "mode is no effect.. ");
                    Param* p = (Param*)param;
                    cb(this, p->url, p->userAgent, p->contentDisposition,
                       p->mimetype, p->contentLength);
                    delete p;
                });
        });
}

void WebContainerImpl::RegisterShowDropdownMenuHandler(
    const std::function<void(WebContainer*, const std::vector<std::string>*,
                             int)>& cb)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->renderer()->registerCallbackHandler(
                Starfish::WindowHandlerShowDropdownMenu,
                [this, cb](void* param) -> void {
                    struct Param {
                        std::vector<std::string>* list;
                        int checkedPosition;
                    };

                    Param* p = (Param*)param;
                    cb(this, p->list, p->checkedPosition);
                    delete p->list;
                    delete p;
                });
        });
}

void WebContainerImpl::RegisterShowAlertHandler(
    const std::function<void(WebContainer*, const std::string&,
                             const std::string&)>& cb)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->renderer()->registerCallbackHandler(
                Starfish::WindowHandlerShowAlert,
                [this, cb](void* param) -> void {
                    struct Param {
                        std::string title;
                        std::string message;
                    };

                    Param* p = (Param*)param;
                    cb(this, p->title, p->message);
                    delete p;
                });
        });
}

void WebContainerImpl::RegisterCustomFileResourceRequestHandlers(
    std::function<const char*(const char* path)> resolveFilePathCallback,
    std::function<void*(const char* path)> fileOpenCallback,
    std::function<size_t(uint8_t* destBuffer, size_t size, void* handle)>
        fileReadCallback,
    std::function<long int(void* handle)> fileLengthCallback,
    std::function<void(void* handle)> fileCloseCallback)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->registerCustomFileResourceRequestCallbacks(
                resolveFilePathCallback, fileOpenCallback, fileReadCallback,
                fileLengthCallback, fileCloseCallback);
        });
}

void WebContainerImpl::CallHandler(const std::string& handler, void* param)
{
#if defined(STARFISH_ANDROID)
    if (handler == Starfish::initializeAndroidTabletUserAgent) {
        ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([this]() {
            m_androidTablet = true;
            applyUserAgent("");
        });
        return;
    }
#endif
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            if (handler.compare("onDropdownMenuItemSelected") == 0) {
                m_webView->renderer()->callHandler(
                    Starfish::WindowHandlerOnDropdownMenuItemSelected, param);
            }
        });
}

size_t WebContainerImpl::Width()
{
    size_t ret = 0;
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync(
        [&]() -> void { ret = m_webView->renderer()->width(); });
    return ret;
}

size_t WebContainerImpl::Height()
{
    size_t ret = 0;
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync(
        [&]() -> void { ret = m_webView->renderer()->height(); });
    return ret;
}

void WebContainerImpl::RegisterOnProgressChangedHandler(
    const std::function<void(WebContainer*, int)>& cb)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->registerPublicWebViewHandler(
                Starfish::OnProgressChanged, [this, cb](void* param) -> void {
                    struct Param {
                        int newProgress;
                    };
                    Param* p = (Param*)param;
                    cb(this, p->newProgress);
                });
        });
}

void WebContainerImpl::RegisterDebuggerShouldInitHandler(
    const std::function<void(const std::string& url, int port, bool& ret)>& cb)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->registerPublicWebViewHandler(
                Starfish::DebuggerShouldInit, [cb](void* param) -> void {
                    struct Param {
                        std::string url;
                        int port;
                        bool* ret;
                    };
                    Param* p = (Param*)param;
                    cb(p->url, p->port, *p->ret);
                });
        });
}

void WebContainerImpl::RegisterDebuggerShouldContinueWaitingHandler(
    const std::function<void(const std::string& url, int port, bool& ret)>& cb)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->registerPublicWebViewHandler(
                Starfish::DebuggerShouldContinueWaiting,
                [cb](void* param) -> void {
                    struct Param {
                        std::string url;
                        int port;
                        bool* ret;
                    };
                    Param* p = (Param*)param;
                    cb(p->url, p->port, *p->ret);
                });
        });
}

void WebContainerImpl::RegisterOnIdleHandler(
    const std::function<void(WebContainer*)>& cb)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [cb, this]() -> void {
            m_webView->registerPublicWebViewHandler(
                Starfish::OnIdle,
                [cb, this](void* param) -> void { cb(this); });
        });
}

void WebContainerImpl::applyUserAgent(const std::string& userAgent)
{
#if defined(STARFISH_ANDROID)
    if (m_androidTablet && userAgent.empty()) {
        const char* ua = Starfish::defaultUserAgent(true);
        m_webView->setCustomUserAgentString(
            Starfish::String::createASCIIString(ua, strlen(ua)));
        return;
    }
#endif
    m_webView->setCustomUserAgentString(
        Starfish::String::fromUTF8(userAgent.data(), userAgent.size()));
}

void WebContainerImpl::SetUserAgentString(const std::string& userAgent)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync(
        [&]() { applyUserAgent(userAgent); });
}

std::string WebContainerImpl::GetUserAgentString()
{
    std::string ret;
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync(
        [&]() -> void { ret = m_webView->userAgent()->toUTF8NonGCString(); });
    return ret;
}

void WebContainerImpl::SetCacheMode(int mode)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
#ifdef STARFISH_ENABLE_HTTPCACHE
        Optional<::Starfish::HTTPCache*> cache =
            m_webView->starfish()->httpCache();
        if (cache.hasValue()) {
            cache->setCacheMode(mode);
        }
#endif
    });
}

int WebContainerImpl::GetCacheMode()
{
    int ret = 0;
#ifdef STARFISH_ENABLE_HTTPCACHE
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        Optional<::Starfish::HTTPCache*> cache =
            m_webView->starfish()->httpCache();
        if (cache.hasValue()) {
            ret = cache->cacheMode();
        }
    });
#endif
    return ret;
}

void WebContainerImpl::SetDefaultFontSize(uint32_t size)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        if (LWE_MIN_FONT_SIZE <= size && size <= LWE_MAX_FONT_SIZE) {
            m_webView->setDefaultFontSize(size);
        }
    });
}

uint32_t WebContainerImpl::GetDefaultFontSize()
{
    uint32_t ret = 0;
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync(
        [&]() -> void { ret = m_webView->defaultFontSize(); });
    return ret;
}

void WebContainerImpl::DispatchMouseMoveEvent(MouseButtonValue button,
                                              MouseButtonsValue buttons,
                                              double x, double y)
{
    bool needPost = false;
    {
        std::lock_guard<std::mutex> guard(m_mouseMoveLock);
        // Always remember the newest position so the eventual dispatch uses it.
        m_mouseMoveButton = button;
        m_mouseMoveButtons = buttons;
        m_mouseMoveX = x;
        m_mouseMoveY = y;
        // Only post a task if none is already in flight; an in-flight task will
        // pick up the position we just stored.
        if (!m_mouseMovePending) {
            m_mouseMovePending = true;
            needPost = true;
        }
    }

    if (!needPost) {
        return;
    }

    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [this]() -> void {
            MouseButtonValue b;
            MouseButtonsValue bs;
            double mx, my;
            {
                std::lock_guard<std::mutex> guard(m_mouseMoveLock);
                b = m_mouseMoveButton;
                bs = m_mouseMoveButtons;
                mx = m_mouseMoveX;
                my = m_mouseMoveY;
                m_mouseMovePending = false;
            }
            m_webView->renderer()->dispatchMouseEvent(
                ::Starfish::MouseEventKind::MouseEventMove,
                ::Starfish::MouseData(b, bs, mx, my, 0, Starfish::timestamp()));
        });
}

void WebContainerImpl::DispatchMouseDownEvent(MouseButtonValue button,
                                              MouseButtonsValue buttons,
                                              double x, double y)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->renderer()->dispatchMouseEvent(
                ::Starfish::MouseEventKind::MouseEventDown,
                ::Starfish::MouseData(button, buttons, x, y, 0,
                                      Starfish::timestamp()));
        });
}

void WebContainerImpl::DispatchMouseUpEvent(MouseButtonValue button,
                                            MouseButtonsValue buttons, double x,
                                            double y)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->renderer()->dispatchMouseEvent(
                ::Starfish::MouseEventKind::MouseEventUp,
                ::Starfish::MouseData(button, buttons, x, y, 0,
                                      Starfish::timestamp()));
        });
}

void WebContainerImpl::DispatchMouseWheelEvent(double x, double y, int delta)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->renderer()->dispatchMouseWheelEvent(x, y, delta, true);
        });
}

static std::vector<::Starfish::TouchData> buildTouchData(const float* points,
                                                         const int* ids,
                                                         size_t pointCount)
{
    std::vector<::Starfish::TouchData> touches;
    touches.reserve(pointCount);
    for (size_t i = 0; i < pointCount; i++) {
        float x = points[i * 2];
        float y = points[i * 2 + 1];
        ::Starfish::TouchData td(x, y, x, y);
        td.setIdentifier(ids[i]);
        touches.push_back(td);
    }
    return touches;
}

void WebContainerImpl::DispatchTouchStartEvent(const float* points,
                                               const int* ids,
                                               size_t pointCount)
{
    std::vector<::Starfish::TouchData> touches =
        buildTouchData(points, ids, pointCount);
    auto wv = m_webView;
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [touches, wv]() -> void {
            wv->renderer()->dispatchTouchEvent(
                ::Starfish::TouchEventKind::TouchEventStart,
                const_cast<::Starfish::TouchData*>(touches.data()),
                touches.size());
        });
}

void WebContainerImpl::DispatchTouchMoveEvent(const float* points,
                                              const int* ids, size_t pointCount)
{
    bool needPost = false;
    {
        std::lock_guard<std::mutex> guard(m_touchMoveLock);
        // Always remember the newest touch state so the eventual dispatch
        // uses it.
        m_touchMoveData = buildTouchData(points, ids, pointCount);
        // Only post a task if none is already in flight; an in-flight task
        // will pick up the state we just stored.
        if (!m_touchMovePending) {
            m_touchMovePending = true;
            needPost = true;
        }
    }

    if (!needPost) {
        return;
    }

    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [this]() -> void {
            std::vector<::Starfish::TouchData> touches;
            {
                std::lock_guard<std::mutex> guard(m_touchMoveLock);
                touches = std::move(m_touchMoveData);
                m_touchMoveData.clear();
                m_touchMovePending = false;
            }
            m_webView->renderer()->dispatchTouchEvent(
                ::Starfish::TouchEventKind::TouchEventMove, touches.data(),
                touches.size());
        });
}

void WebContainerImpl::DispatchTouchEndEvent(const float* points,
                                             const int* ids, size_t pointCount)
{
    std::vector<::Starfish::TouchData> touches =
        buildTouchData(points, ids, pointCount);
    auto wv = m_webView;
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [touches, wv]() -> void {
            wv->renderer()->dispatchTouchEvent(
                ::Starfish::TouchEventKind::TouchEventEnd,
                const_cast<::Starfish::TouchData*>(touches.data()),
                touches.size());
        });
}

void WebContainerImpl::DispatchKeyDownEvent(KeyValue keyCode)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->renderer()->dispatchKeyEvent(
                ::Starfish::KeyEventKind::KeyEventDown,
                ::Starfish::PlatformKeyEventData(keyCode));
        });
}

void WebContainerImpl::DispatchKeyPressEvent(KeyValue keyCode)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->renderer()->dispatchKeyEvent(
                ::Starfish::KeyEventKind::KeyEventPress,
                ::Starfish::PlatformKeyEventData(keyCode));
        });
}

void WebContainerImpl::DispatchKeyUpEvent(KeyValue keyCode)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->renderer()->dispatchKeyEvent(
                ::Starfish::KeyEventKind::KeyEventUp,
                ::Starfish::PlatformKeyEventData(keyCode));
        });
}

void WebContainerImpl::DispatchCompositionStartEvent(
    const std::string& currentCompositionString)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->renderer()->dispatchCompositionEvent(
                ::Starfish::CompositionEventKind::CompositionEventStart,
                ::Starfish::String::fromUTF8(currentCompositionString.data(),
                                             currentCompositionString.length()),
                nullptr);
        });
}

void WebContainerImpl::DispatchCompositionUpdateEvent(
    const std::string& currentCompositionString)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->renderer()->dispatchCompositionEvent(
                ::Starfish::CompositionEventKind::CompositionEventUpdate,
                ::Starfish::String::fromUTF8(currentCompositionString.data(),
                                             currentCompositionString.length()),
                nullptr);
        });
}

void WebContainerImpl::DispatchCompositionEndEvent(
    const std::string& currentCompositionString)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->renderer()->dispatchCompositionEvent(
                ::Starfish::CompositionEventKind::CompositionEventEnd,
                ::Starfish::String::fromUTF8(currentCompositionString.data(),
                                             currentCompositionString.length()),
                nullptr);
        });
}
void WebContainerImpl::RegisterOnShowSoftwareKeyboardIfPossibleHandler(
    const std::function<void(WebContainer*)>& cb)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->renderer()
                ->registerShowSoftwareKeyboardIfPossibleCallback(
                    [this, cb]() { cb(this); });
        });
}

void WebContainerImpl::RegisterOnHideSoftwareKeyboardIfPossibleHandler(
    const std::function<void(WebContainer*)>& cb)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->renderer()
                ->registerHideSoftwareKeyboardIfPossibleCallback(
                    [this, cb]() { cb(this); });
        });
}

void WebContainerImpl::RegisterSetNeedsRenderingCallback(
    const std::function<void(
        WebContainer*, const std::function<void()>& doRenderingFunction)>& cb)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->renderer()->registerSetNeedsRenderingCallback(
                [this, cb](Starfish::Renderer* renderer) {
                    std::function<void()> fn = [renderer]() {
                        auto p = renderer;
                        p->rendering();
                    };
                    cb(this, fn);
                });
        });
}

void WebContainerImpl::SetUserData(const std::string& key, void* data)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(),
        [=]() -> void { m_webView->publicLayerUserDataMap()[key] = data; });
}

void* WebContainerImpl::GetUserData(const std::string& key)
{
    void* ret = nullptr;
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync(
        [&]() -> void { ret = m_webView->publicLayerUserDataMap()[key]; });
    return ret;
}

std::string WebContainerImpl::GetTitle()
{
    Starfish::String* ret = Starfish::String::emptyString;
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        if (m_webView->mainBrowsingContext()) {
            ret = m_webView->mainBrowsingContext()->document()->title();
        }
    });
    return ret->toUTF8NonGCString();
}

void WebContainerImpl::ScrollTo(int x, int y)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        if (m_webView->mainBrowsingContext()) {
            m_webView->mainBrowsingContext()->window()->scrollTo((double)x,
                                                                 (double)y);
        }
    });
}

void WebContainerImpl::ScrollBy(int x, int y)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        if (m_webView->mainBrowsingContext()) {
            m_webView->mainBrowsingContext()->window()->scrollBy((double)x,
                                                                 (double)y);
        }
    });
}

int WebContainerImpl::GetScrollX()
{
    int x = 0;
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        if (m_webView->mainBrowsingContext()) {
            x = (int)m_webView->mainBrowsingContext()->window()->scrollX();
        }
    });
    return x;
}

int WebContainerImpl::GetScrollY()
{
    int y = 0;
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        if (m_webView->mainBrowsingContext()) {
            y = (int)m_webView->mainBrowsingContext()->window()->scrollY();
        }
    });
    return y;
}

void WebContainerImpl::SetDevicePixelRatio(float dpr)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync(
        [&]() -> void { m_webView->renderer()->setDevicePixelRatio(dpr); });
}

float WebContainerImpl::GetDevicePixelRatio()
{
    float dpr = 0;
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync(
        [&]() -> void { dpr = m_webView->renderer()->getDevicePixelRatio(); });
    return dpr;
}

void WebContainerImpl::RegisterGetScreenMatrixHandler(
    const std::function<TransformationMatrix(WebContainer*)>& cb)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync([&]() -> void {
        m_webView->renderer()->registerGetScreenMatrix(
            [this, cb](Starfish::Renderer* renderer)
                -> Starfish::TransformationMatrix {
                TransformationMatrix m = cb(this);
                return {
                    m.scaleX,       m.skewX,        m.translateX,
                    m.skewY,        m.scaleY,       m.translateY,
                    m.perspectiveX, m.perspectiveY, m.perspectiveScale,
                };
            });
    });
}

void WebContainerImpl::SetNeedsFullRepainting()
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync(
        [&]() -> void { m_webView->setNeedsFullRepainting(); });
}

namespace {

    // Reads the engine's message in place: it is on the stack of the
    // console call for as long as the handler runs.
    class ConsoleMessageImpl : public ConsoleMessage {
    public:
        explicit ConsoleMessageImpl(const Starfish::ConsoleMessage& message)
            : m_message(message)
        {
        }

        ::LWE::ConsoleMessageLevel GetLevel() const override
        {
            switch (m_message.level) {
            case Starfish::LogLevel::Log:
                return ::LWE::ConsoleMessageLevel::Log;
            case Starfish::LogLevel::Info:
                return ::LWE::ConsoleMessageLevel::Info;
            case Starfish::LogLevel::Warn:
                return ::LWE::ConsoleMessageLevel::Warning;
            case Starfish::LogLevel::Error:
                return ::LWE::ConsoleMessageLevel::Error;
            }
            return ::LWE::ConsoleMessageLevel::Log;
        }

        ::LWE::ConsoleMessageKind GetKind() const override
        {
            switch (m_message.kind) {
            case Starfish::ConsoleMessageKind::ConsoleAPI:
                return ::LWE::ConsoleMessageKind::ConsoleAPI;
            case Starfish::ConsoleMessageKind::Exception:
                return ::LWE::ConsoleMessageKind::Exception;
            }
            return ::LWE::ConsoleMessageKind::ConsoleAPI;
        }

        std::string GetText() const override
        {
            return m_message.text->toUTF8NonGCString();
        }

    private:
        const Starfish::ConsoleMessage& m_message;
    };

} // namespace

void WebContainerImpl::RegisterOnConsoleMessageHandler(
    const std::function<void(WebContainer*, const ConsoleMessage&)>& cb)
{
    ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadAsync(
        m_webView->messageLoop(), [=]() -> void {
            m_webView->registerPublicWebViewHandler(
                Starfish::OnConsoleMessage, [this, cb](void* param) -> void {
                    ConsoleMessageImpl message(
                        *static_cast<Starfish::ConsoleMessage*>(param));
                    cb(this, message);
                });
        });
}

} // namespace LWEDelegate

extern "C" {

bool EXPORT_UNMANAGED_API LWEDelegate_WebContainer_SetGLFrameCommandCallbacks(
    uintptr_t container, uintptr_t callbacks)
{
#if defined(STARFISH_HEADLESS)
    return false;
#else
    static_cast<LWEDelegate::WebContainerImpl*>(
        reinterpret_cast<LWEDelegate::WebContainer*>(container))
        ->SetGLFrameCommandCallbacks(
            *reinterpret_cast<const Starfish::GLFrameCommandCallbacks*>(
                callbacks));
    return true;
#endif
}

bool EXPORT_UNMANAGED_API LWEDelegate_WebContainer_TakeSharedGLReplayTextures(
    uintptr_t container, uintptr_t textures)
{
#if defined(STARFISH_HEADLESS)
    return false;
#else
    static_cast<LWEDelegate::WebContainerImpl*>(
        reinterpret_cast<LWEDelegate::WebContainer*>(container))
        ->TakeSharedGLReplayTextures(
            *reinterpret_cast<std::vector<unsigned>*>(textures));
    return true;
#endif
}

bool EXPORT_UNMANAGED_API LWEDelegate_WebContainer_SetSharedGLReplayCallbacks(
    uintptr_t container, uintptr_t callbacks)
{
    return LWEDelegate_WebContainer_SetGLReplayCallbacks(container, callbacks);
}

bool EXPORT_UNMANAGED_API LWEDelegate_WebContainer_SetGLReplayCallbacks(
    uintptr_t container, uintptr_t callbacks)
{
#if defined(STARFISH_HEADLESS)
    return false;
#else
    static_cast<LWEDelegate::WebContainerImpl*>(
        reinterpret_cast<LWEDelegate::WebContainer*>(container))
        ->SetGLReplayCallbacks(
            *reinterpret_cast<const Starfish::GLReplayCallbacks*>(callbacks));
    return true;
#endif
}

bool EXPORT_UNMANAGED_API
LWEDelegate_WebContainer_SetCompositorCommandCallbacks(uintptr_t container,
                                                       uintptr_t callbacks)
{
#if defined(STARFISH_HEADLESS)
    return false;
#else
    static_cast<LWEDelegate::WebContainerImpl*>(
        reinterpret_cast<LWEDelegate::WebContainer*>(container))
        ->SetCompositorCommandCallbacks(
            *reinterpret_cast<Starfish::CompositorCommandCallbacks*>(
                callbacks));
    return true;
#endif
}

void EXPORT_UNMANAGED_API LWEDelegate_WebContainer_SetConsoleMessageCallback(
    uintptr_t container, uintptr_t callback)
{
    static_cast<LWEDelegate::WebContainerImpl*>(
        reinterpret_cast<LWEDelegate::WebContainer*>(container))
        ->RegisterOnConsoleMessageHandler(
            *reinterpret_cast<
                const std::function<void(LWEDelegate::WebContainer*,
                                         const LWEDelegate::ConsoleMessage&)>*>(
                callback));
}

bool EXPORT_UNMANAGED_API LWEDelegate_WebContainer_SetGLRenderTargetCallbacks(
    uintptr_t container, uintptr_t callbacks)
{
#if defined(STARFISH_HEADLESS)
    return false;
#else
    if (LWEDelegate::g_starfishInstance->isHeadless()) {
        return false;
    }
    static_cast<LWEDelegate::WebContainerImpl*>(
        reinterpret_cast<LWEDelegate::WebContainer*>(container))
        ->SetGLRenderTargetCallbacks(
            *reinterpret_cast<Starfish::GLRenderTargetCallbacks*>(callbacks));
    return true;
#endif
}

uintptr_t EXPORT_UNMANAGED_API
LWEDelegate_WebContainer_CreateSoftwareWithRenderTarget(uintptr_t arguments,
                                                        uintptr_t callbacks)
{
#if defined(STARFISH_HEADLESS)
    return 0;
#else
    auto& args =
        *reinterpret_cast<LWEDelegate::WebContainer::WebContainerArguments*>(
            arguments);
    auto& target =
        *reinterpret_cast<Starfish::SoftwareRenderTargetCallbacks*>(callbacks);
    LWEDelegate::WebContainerImpl* instance = nullptr;
    LWEDelegate::ThreadedCallHelper::Instance()->PostTaskToLWEMainThreadSync(
        [&]() {
            auto* view = LWEDelegate::createStarfishWebViewInstance(
                args.width, args.height, args.devicePixelRatio,
                args.defaultFontName, args.locale, args.timezoneID, true);
            instance = new (NoGC) LWEDelegate::WebContainerImpl(view);
            instance->SetSoftwareRenderTargetCallbacks(target);
        });
    return reinterpret_cast<uintptr_t>(instance);
#endif
}

uintptr_t LWEDelegate_WebContainer_Create(unsigned width, unsigned height,
                                          float devicePixelRatio,
                                          const char* defaultFontName,
                                          const char* locale,
                                          const char* timezoneID)
{
    return reinterpret_cast<uintptr_t>(LWEDelegate::WebContainer::Create(
        width, height, devicePixelRatio, defaultFontName, locale, timezoneID));
}

uintptr_t LWEDelegate_WebContainer_CreateWithBuffer(
    void* buffer, unsigned bufferWidth, unsigned bufferHeight,
    unsigned bufferStride, float devicePixelRatio, const char* defaultFontName,
    const char* locale, const char* timezoneID)
{
    return reinterpret_cast<uintptr_t>(
        LWEDelegate::WebContainer::CreateWithBuffer(
            buffer, bufferWidth, bufferHeight, bufferStride, devicePixelRatio,
            defaultFontName, locale, timezoneID));
}

uintptr_t LWEDelegate_WebContainer_Create_With_PlatformImage(
    uintptr_t webContainerArguments, uintptr_t prepareImageCb,
    uintptr_t flushCb)
{
    auto* args = reinterpret_cast<
        const LWEDelegate::WebContainer::WebContainerArguments*>(
        webContainerArguments);
    auto* onPrepareImagePtr =
        reinterpret_cast<const LWEDelegate::WebContainer::OnPrepareImage*>(
            prepareImageCb);
    auto* onFlushPtr =
        reinterpret_cast<const LWEDelegate::WebContainer::OnFlush*>(flushCb);

    return reinterpret_cast<uintptr_t>(
        LWEDelegate::WebContainer::CreateWithPlatformImage(
            *args, *onPrepareImagePtr, *onFlushPtr));
}

uintptr_t EXPORT_UNMANAGED_API LWEDelegate_WebContainer_CreateGL(
    uintptr_t webContainerArguments, uintptr_t rendererGLConfiguration)
{
    auto* args = reinterpret_cast<
        const LWEDelegate::WebContainer::WebContainerArguments*>(
        webContainerArguments);
    auto* config = reinterpret_cast<
        const LWEDelegate::WebContainer::RendererGLConfiguration*>(
        rendererGLConfiguration);
    return reinterpret_cast<uintptr_t>(
        LWEDelegate::WebContainer::CreateGL(*args, *config));
}

uintptr_t LWEDelegate_WebContainer_CreateGLWithPlatformImage(
    uintptr_t webContainerArguments, uintptr_t rendererGLConfiguration,
    uintptr_t prepareImageCb, uintptr_t flushCb)
{
    auto* args = reinterpret_cast<
        const LWEDelegate::WebContainer::WebContainerArguments*>(
        webContainerArguments);
    auto* config = reinterpret_cast<
        const LWEDelegate::WebContainer::RendererGLConfiguration*>(
        rendererGLConfiguration);
    auto* onPrepareImagePtr =
        reinterpret_cast<const LWEDelegate::WebContainer::OnPrepareImage*>(
            prepareImageCb);
    auto* onFlushPtr =
        reinterpret_cast<const LWEDelegate::WebContainer::OnFlush*>(flushCb);
    return reinterpret_cast<uintptr_t>(
        LWEDelegate::WebContainer::CreateGLWithPlatformImage(
            *args, *config, *onPrepareImagePtr, *onFlushPtr));
}
uintptr_t LWEDelegate_WebContainer_CreateHeadless(
    unsigned width, unsigned height, float devicePixelRatio,
    const char* defaultFontName, const char* locale, const char* timezoneID)
{
    return reinterpret_cast<uintptr_t>(
        LWEDelegate::WebContainer::CreateHeadless(
            width, height, devicePixelRatio, defaultFontName, locale,
            timezoneID));
}
}
