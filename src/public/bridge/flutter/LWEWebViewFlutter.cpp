/*
 * Copyright (c) 2021-present Samsung Electronics Co., Ltd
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

#include "LWEWebView.h"
#ifdef STARFISH_API_ENABLE_LOADER
#include "LWEDelegateLoader.h"
#else
#include "public/contract/LWEDelegate.h"
#include "public/contract/ResourceErrorDelegate.h"
#include "public/contract/SettingsDelegate.h"
#include "public/contract/CookieManagerDelegate.h"
// #include "public/contract/LWEWebContainerDelegate.h"
#include "public/contract/LWEWebViewDelegate.h"
#endif

#include "PlatformIntegrationData.h"
#include "public/delegate/LWEWebViewDelegateImpl.h"
#include "public/contract/LWEWebContainerDelegate.h"

#if defined(PORT_WEBVIEW_BRIDGE_FLUTTER)
#define STARFISH_ENABLE_PROFILE_TIMER

#define EFL_BETA_API_SUPPORT
#include <Ecore_Wl2.h>
#undef EFL_BETA_API_SUPPORT
#include <wayland-egl-core.h>
#include <GLES2/gl2.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>

#include "core/modules/threading/Thread.h"
#include "core/modules/message_loop/MessageLoop.h"

#ifdef STREAMLINE_PROFILE
#include "streamline_annotate.h"
#else
#define ANNOTATE_SETUP
#define ANNOTATE_CHANNEL_COLOR(channel, color, str)
#define ANNOTATE_CHANNEL_END(channel)
#define ANNOTATE_GREEN 0x00ff001b
#endif

typedef EGLSyncKHR(EGLAPIENTRYP PFNEGLCREATESYNCKHRPROC)(
    EGLDisplay dpy, EGLenum type, const EGLint* attrib_list);
typedef EGLBoolean(EGLAPIENTRYP PFNEGLDESTROYSYNCKHRPROC)(EGLDisplay dpy,
                                                          EGLSyncKHR sync);
typedef EGLint(EGLAPIENTRYP PFNEGLCLIENTWAITSYNCKHRPROC)(EGLDisplay dpy,
                                                         EGLSyncKHR sync,
                                                         EGLint flags,
                                                         EGLTimeKHR timeout);

static PFNEGLCREATESYNCKHRPROC g_eglCreateSyncKHRProc;
static PFNEGLDESTROYSYNCKHRPROC g_eglDestroySyncKHRProc;
static PFNEGLCLIENTWAITSYNCKHRPROC g_eglClientWaitSyncKHRProc;

const int g_arrowKeyDownMinimumDelayInMS = 150;
static int g_arrowKeyDownTimestamp[4];

namespace LWEDelegate {

using namespace LWE;

enum class PORT_WINDOW_BACKEND : int { GB, GL, HEADLESS };
enum class PORT_COMPOSITOR_BACKEND : int { CAIRO, GL, MOCK };

class WebViewFlutter : public WebViewImpl {
public:
    WebViewFlutter(
        unsigned x, unsigned y, unsigned width, unsigned height,
        float devicePixelRatio, const char* defaultFontName, const char* locale,
        const char* timezoneID,
        const std::function<WebContainer::ExternalImageInfo(void)>&
            prepareImageCb,
        const std::function<void(WebContainer*, bool needsFlush)>& flushCb,
        bool useSWBackend = false)
        : m_isMouseLbuttonDown(false)
        , m_isBufferSwapped(false)
        , m_hasFocus(true)
        , m_isShowing(false)
        , m_useSWBackend(useSWBackend)
        , m_lastInputTime(0)
    {
        ::LWEDelegate::WebContainer* webContainer;
        float glScale = 1;
#if defined(STARFISH_ENABLE_TEST)
        // Product builds take no environment switches.
        if (getenv("LWE_GL_COMPOSITOR_SCALE")) {
            glScale = atof(getenv("LWE_GL_COMPOSITOR_SCALE"));
        }
#endif
        if (glScale != 1) {
            width = (unsigned)(width / glScale);
            height = (unsigned)(height / glScale);
            devicePixelRatio = 1 / glScale;
        }

        WebContainer::WebContainerArguments args{
            width,           height, devicePixelRatio,
            defaultFontName, locale, timezoneID,
        };

        if (!useSWBackend) {
            initEGL();
            eglMakeCurrent(m_display, EGL_NO_SURFACE, EGL_NO_SURFACE,
                           EGL_NO_CONTEXT);

            WebContainer::RendererGLConfiguration config;

            config.onMakeCurrent = [this](WebContainer* wc) {
                if (m_isBufferSwapped) {
                    if (m_fence) {
                        Starfish::LongTaskFinder p(
                            "WebViewFlutter - eglClientWaitSyncKHRProc", 1);
                        EGLint result = g_eglClientWaitSyncKHRProc(
                            m_display, m_fence, EGL_SYNC_FLUSH_COMMANDS_BIT_KHR,
                            EGL_FOREVER_KHR);
                        if (result == EGL_FALSE) {
                            STARFISH_LOG_INFO(
                                "EGL FENCE: error waiting for fence: "
                                "%d",
                                (int)eglGetError());
                        }
                        g_eglDestroySyncKHRProc(m_display, m_fence);
                        m_fence = nullptr;
                    }
                    m_isBufferSwapped = false;
                }
                {
                    Starfish::LongTaskFinder p(
                        "WebViewFlutter - eglMakeCurrent", 1);
                    if (!eglMakeCurrent(m_display, m_surface, m_surface,
                                        m_context)) {
                        auto eglError = eglGetError();
                        STARFISH_LOG_ERROR("Made current failed error -> %d",
                                           (int)eglError);
                    }
                }
            };
            config.onSwapBuffers = [this](WebContainer* wc, bool mayNeedsSync) {
                Starfish::LongTaskFinder p("WebViewFlutter - eglSwapBuffers",
                                           2);
                if (!eglSwapBuffers(m_display, m_surface)) {
                    auto eglError = eglGetError();
                    STARFISH_LOG_ERROR("Made current failed error -> %d",
                                       (int)eglError);
                }
                if (m_lastInputTime) {
                    ANNOTATE_SETUP;
                    ANNOTATE_CHANNEL_COLOR(3002, ANNOTATE_GREEN,
                                           "response time");
#ifdef STARFISH_ENABLE_PROFILE_TIMER
                    uint64_t end = Starfish::longTickCount();
                    float time = (float)((end - m_lastInputTime) / 1000.f);
                    STARFISH_LOG_INFO("response time is %f ms", time);
#endif
                    m_lastInputTime = 0;
                    ANNOTATE_CHANNEL_END(3002);
                }
                if (mayNeedsSync) {
                    m_fence = g_eglCreateSyncKHRProc(m_display,
                                                     EGL_SYNC_FENCE_KHR, NULL);
                    if (!m_fence) {
                        STARFISH_LOG_INFO("eglCreateSyncKHR Error: %d",
                                          (int)eglGetError());
                    }
                }
                m_isBufferSwapped = true;
            };

            config.onCreateSharedContext = [](WebContainer* wc) -> uintptr_t {
                return 0;
            };

            config.onDestroyContext = [](WebContainer* wc,
                                         uintptr_t context) -> bool {
                return false;
            };

            config.onClearCurrentContext = [](WebContainer* wc) -> bool {
                return false;
            };

            config.onMakeCurrentWithContext = [](WebContainer* wc,
                                                 uintptr_t context) -> bool {
                return false;
            };

            config.onGetProcAddress = [this](WebContainer* wc,
                                             const char* name) -> void* {
                return (void*)eglGetProcAddress(name);
            };

            config.onIsSupportedExtension =
                [this](WebContainer* wc, const char* extension) -> bool {
                return false;
            };

            webContainer =
                ::LWEDelegate::WebContainer::CreateGLWithPlatformImage(
                    args, config, prepareImageCb, flushCb);
        } else {
            webContainer = ::LWEDelegate::WebContainer::CreateWithPlatformImage(
                args, prepareImageCb, flushCb);
        }
        SetWebContainer(webContainer);
        webContainer->RegisterGetScreenMatrixHandler(
            [this, args](::LWEDelegate::WebContainer*)
                -> ::LWEDelegate::WebContainer::TransformationMatrix {
                ::LWEDelegate::WebContainer::TransformationMatrix result;
                result = {
                    1.0, 0.0, 0.0, 0.0, 1.0, 0.0, // y
                    0.0, 0.0, 1.0                 // perspective
                };
                result.scaleX = 1;
                result.scaleY = -1;
                result.translateY = args.height * args.devicePixelRatio;
                return result;
            });
    }
    void initEGL()
    {
        bool needsEGLInitization = false;
        if (!m_ecoreWlDisplay) {
            g_eglCreateSyncKHRProc = reinterpret_cast<PFNEGLCREATESYNCKHRPROC>(
                eglGetProcAddress("eglCreateSyncKHR"));
            g_eglDestroySyncKHRProc =
                reinterpret_cast<PFNEGLDESTROYSYNCKHRPROC>(
                    eglGetProcAddress("eglDestroySyncKHR"));
            g_eglClientWaitSyncKHRProc =
                reinterpret_cast<PFNEGLCLIENTWAITSYNCKHRPROC>(
                    eglGetProcAddress("eglClientWaitSyncKHR"));

            m_ecoreWlDisplay = ecore_wl2_display_connect(nullptr);
            needsEGLInitization = true;
        }

        wl_display* m_wlDisplay = ecore_wl2_display_get(m_ecoreWlDisplay);

        EGLint major, minor, count, n, size;
        EGLConfig* configs;
        int i;
        EGLint config_attribs[] = { EGL_SURFACE_TYPE,
                                    EGL_WINDOW_BIT,
                                    EGL_RED_SIZE,
                                    8,
                                    EGL_GREEN_SIZE,
                                    8,
                                    EGL_BLUE_SIZE,
                                    8,
                                    EGL_ALPHA_SIZE,
                                    8,
                                    EGL_DEPTH_SIZE,
                                    0,
                                    EGL_STENCIL_SIZE,
                                    0,
                                    EGL_RENDERABLE_TYPE,
                                    EGL_OPENGL_ES2_BIT,
                                    EGL_NONE };

        if (!m_display) {
            m_display = eglGetDisplay((EGLNativeDisplayType)m_wlDisplay);
            if (m_display == EGL_NO_DISPLAY) {
                STARFISH_LOG_ERROR("Can't create egl display");
                exit(1);
            } else {
                STARFISH_LOG_INFO("Created egl display");
            }

            if (eglInitialize(m_display, &major, &minor) != EGL_TRUE) {
                STARFISH_LOG_ERROR("Can't initialise egl display");
                exit(1);
            }
            STARFISH_LOG_INFO("EGL major: %d, minor %d", major, minor);

            if (eglBindAPI(EGL_OPENGL_ES_API) != EGL_TRUE) {
                STARFISH_LOG_ERROR("Can't bind egl api");
            }
        }

        eglGetConfigs(m_display, NULL, 0, &count);
        STARFISH_LOG_INFO("EGL has %d configs", count);

        configs = ALLOCA(count * sizeof(*configs), void*);

        eglChooseConfig(m_display, config_attribs, configs, count, &n);

        EGLConfig eglConf = configs[0];
        for (i = 0; i < n; i++) {
            eglGetConfigAttrib(m_display, configs[i], EGL_BUFFER_SIZE, &size);
            STARFISH_LOG_INFO("Buffer size for config %d is %d", i, size);
            eglGetConfigAttrib(m_display, configs[i], EGL_RED_SIZE, &size);
            STARFISH_LOG_INFO("Red size for config %d is %d", i, size);
            eglGetConfigAttrib(m_display, configs[i], EGL_GREEN_SIZE, &size);
            STARFISH_LOG_INFO("Green size for config %d is %d", i, size);
            eglGetConfigAttrib(m_display, configs[i], EGL_BLUE_SIZE, &size);
            STARFISH_LOG_INFO("Blue size for config %d is %d", i, size);
            eglGetConfigAttrib(m_display, configs[i], EGL_ALPHA_SIZE, &size);
            STARFISH_LOG_INFO("Alpha size for config %d is %d", i, size);
            eglGetConfigAttrib(m_display, configs[i], EGL_STENCIL_SIZE, &size);
            STARFISH_LOG_INFO("Stencil size for config %d is %d", i, size);
            eglGetConfigAttrib(m_display, configs[i], EGL_DEPTH_SIZE, &size);
            STARFISH_LOG_INFO("Depth size for config %d is %d", i, size);
            // just choose the first one
            eglConf = configs[i];
            break;
        }

        if (!m_context) {
            // Create EGL Context

            // test version 3 first
            EGLint contextAttribs[] = { EGL_CONTEXT_CLIENT_VERSION, 3,
                                        EGL_NONE };
            m_context = eglCreateContext(m_display, eglConf, EGL_NO_CONTEXT,
                                         contextAttribs);
            if (!m_context) {
                EGLint contextAttribs[] = { EGL_CONTEXT_CLIENT_VERSION, 2,
                                            EGL_NONE };
                STARFISH_LOG_INFO(
                    "failed to create opengl es 3+ context. use 2 instead");
                m_context = eglCreateContext(m_display, eglConf, EGL_NO_CONTEXT,
                                             contextAttribs);
            }
        }

        const EGLint attribs[] = { EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE };
        m_surface = eglCreatePbufferSurface(m_display, eglConf, attribs);
        if (m_surface == EGL_NO_SURFACE) {
            STARFISH_LOG_ERROR(
                "eglCreatePbufferSurface fail error code:  %d\n ",
                (int)eglGetError());
        }

        if (eglMakeCurrent(m_display, m_surface, m_surface, m_context)) {
            STARFISH_LOG_INFO("Made current");
        } else {
            STARFISH_LOG_ERROR("Made current failed");
        }

        if (needsEGLInitization) {
            m_fence = nullptr;

            glClearColor(0.0, 0.0, 0.0, 0.0);
            glClear(GL_COLOR_BUFFER_BIT);
            glFlush();

            if (eglSwapBuffers(m_display, m_surface)) {
                STARFISH_LOG_INFO("Swapped buffers");
            } else {
                STARFISH_LOG_ERROR("Swapped buffers failed");
            }

            STARFISH_LOG_INFO("wl_display_dispatch few times");
            size_t dispatchCount = 0;
            while (dispatchCount < 3) {
                // Separate wl_display connection: no events arrive here,
                // so a blocking dispatch() never returns.
                wl_display_dispatch_pending(m_wlDisplay);
                dispatchCount++;
            }
        }
    }

    virtual void Destroy() override
    {
        Blur();

        FetchWebContainer()->Destroy();

        if (m_fence) {
            g_eglDestroySyncKHRProc(m_display, m_fence);
        }
        eglDestroySurface(m_display, m_surface);
        eglDestroyContext(m_display, m_context);
        eglTerminate(m_display);
        ecore_wl2_display_disconnect(m_ecoreWlDisplay);
        m_context = nullptr;
        m_ecoreWlDisplay = nullptr;
        m_display = nullptr;
        delete this;
    }

    virtual void Focus() override
    {
        WebViewImpl::Focus();

        m_hasFocus = true;
    }

    virtual void Blur() override
    {
        WebViewImpl::Blur();

        m_hasFocus = false;
    }

    bool m_isMouseLbuttonDown;
    bool m_isBufferSwapped;
    bool m_hasFocus;
    bool m_isShowing;
    bool m_useSWBackend;
    uint64_t m_lastInputTime;

    static EGLDisplay m_display;
    EGLSurface m_surface;
    static EGLContext m_context;
    EGLSyncKHR m_fence = nullptr;
    static Ecore_Wl2_Display* m_ecoreWlDisplay;
}; // namespace LWEDelegate

EGLDisplay WebViewFlutter::m_display = nullptr;
EGLContext WebViewFlutter::m_context = nullptr;
Ecore_Wl2_Display* WebViewFlutter::m_ecoreWlDisplay = nullptr;

WebView* WebView::Create(void* win, unsigned x, unsigned y, unsigned width,
                         unsigned height, float devicePixelRatio,
                         const char* defaultFontName, const char* locale,
                         const char* timezoneID)
{
    // This is only for executable build. Flutter doesn't support executable
    // mode.
    return new WebViewFlutter(
        x, y, width, height, devicePixelRatio, defaultFontName, locale,
        timezoneID,
        []() -> WebContainer::ExternalImageInfo {
            WebContainer::ExternalImageInfo result;
            result.imageAddress = nullptr;
            return result;
        },
        [](WebContainer* c, bool needsFlush) {});
}
} // namespace LWEDelegate
extern "C" size_t __attribute__((visibility("default"))) createWebViewInstance(
    unsigned x, unsigned y, unsigned width, unsigned height,
    float devicePixelRatio, const char* defaultFontName, const char* locale,
    const char* timezoneID,
    const std::function<::LWEDelegate::WebContainer::ExternalImageInfo(void)>&
        prepareImageCb,
    const std::function<void(::LWEDelegate::WebContainer*, bool needsFlush)>&
        flushCb,
    bool useSWBackend)
{
    ::LWEDelegate::WebViewFlutter* wv = new ::LWEDelegate::WebViewFlutter(
        x, y, width, height, devicePixelRatio, defaultFontName, locale,
        timezoneID, prepareImageCb, flushCb, useSWBackend);
    return (size_t)::LWE::WebContainer::CreateWebContainer(
        static_cast<void*>(wv->FetchWebContainer()));
}
#endif
