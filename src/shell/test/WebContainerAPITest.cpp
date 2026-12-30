/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd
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

#include "ShellConfig.h"

#include "gtest/gtest.h"

#include "LWEWebView.h"
#include "Window.h"

#if defined(STARFISH_SHELL_X11) || defined(STARFISH_SHELL_X11_WEBCONTAINER)
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#if defined(STARFISH_USE_FFMPEG_MEDIAPLAYER)
#include <glib.h>
#endif
#endif

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <string>
#include <vector>

// EGL can pull in Xlib macros that collide with the test's C++ names.
#undef None
#undef Status

namespace StarfishShell {

// Defined in WebContainerTest.cpp.
LWE::WebContainer::WebContainerArguments getWebContainerArgs();
LWE::WebContainer::RendererGLConfiguration getRendererConfig(Window* window);

namespace {

    using PageHandler =
        std::function<void(LWE::WebContainer*, const std::string&)>;

    const char* kStorage = "/tmp/starfish_storage/";

} // namespace

// Exercises the embedding API surface of one GL WebContainer: navigation
// history, timers, user data, load-cycle and UI callbacks, input dispatch.
class WebContainerAPITest : public ::testing::Test {
protected:
    void SetUp() override
    {
        LWE::LWE::Initialize(kStorage);
        m_window = Window::create();
        m_window->setInitHint(HINT_VISIBLE, 0);
        m_window->init("Starfish", 800, 600);
        m_lwe = LWE::WebContainer::CreateGL(getWebContainerArgs(),
                                            getRendererConfig(m_window));
        ASSERT_TRUE(m_lwe);
    }

    void TearDown() override
    {
        if (m_lwe) {
            m_lwe->RegisterOnPageLoadedHandler(
                [](LWE::WebContainer*, const std::string&) {});
            spin(0.1);
            m_lwe->Destroy();
            m_lwe = nullptr;
        }
        delete m_window;
        m_window = nullptr;
        LWE::LWE::Finalize();
    }

    void spin(double seconds)
    {
        m_window->appLoop()->start(seconds);
    }

    // Runs the shell loop until done() holds or the deadline passes.
    bool runUntil(const std::function<bool()>& done, double seconds = 10)
    {
        auto end = std::chrono::steady_clock::now() +
                   std::chrono::duration<double>(seconds);
        while (!done()) {
            if (std::chrono::steady_clock::now() >= end) {
                return false;
            }
            spin(0.05);
        }
        return true;
    }

    // Loads through `start` and waits for the load event.
    void loadAndWait(const std::function<void()>& start)
    {
        bool loaded = false;
        m_lwe->RegisterOnPageLoadedHandler(
            [&loaded](LWE::WebContainer*, const std::string&) {
                loaded = true;
            });
        start();
        ASSERT_TRUE(runUntil([&] { return loaded; }));
        m_lwe->RegisterOnPageLoadedHandler(
            [](LWE::WebContainer*, const std::string&) {});
    }

    void loadData(const std::string& html)
    {
        loadAndWait([&] { m_lwe->LoadData(html); });
    }

    void loadURL(const std::string& url)
    {
        loadAndWait([&] { m_lwe->LoadURL(url); });
    }

    std::string js(const std::string& script)
    {
        return m_lwe->EvaluateJavaScript(script);
    }

    Window* m_window = nullptr;
    LWE::WebContainer* m_lwe = nullptr;
};

TEST_F(WebContainerAPITest, TitleUserAgentFontSizeAndCacheMode)
{
    loadData("<title>API title</title>");
    EXPECT_EQ("API title", m_lwe->GetTitle());

    m_lwe->SetUserAgentString("LWE-API-Test/1.0");
    EXPECT_EQ("LWE-API-Test/1.0", m_lwe->GetUserAgentString());

    m_lwe->SetDefaultFontSize(20);
    EXPECT_EQ(20u, m_lwe->GetDefaultFontSize());

    int mode = m_lwe->GetCacheMode();
    m_lwe->SetCacheMode(mode);
    EXPECT_EQ(mode, m_lwe->GetCacheMode());
}

TEST_F(WebContainerAPITest, SettingsRoundTrip)
{
    LWE::Settings settings = m_lwe->GetSettings();
    settings.SetUserAgentString("LWE-Settings/2.0");
    settings.setDefaultFontSize(18);
    settings.SetScrollbarVisible(false);
    settings.SetUseExternalPopup(true);
    m_lwe->SetSettings(settings);
    spin(0.1); // applied on the engine loop

    LWE::Settings copy(m_lwe->GetSettings());
    EXPECT_EQ("LWE-Settings/2.0", copy.GetUserAgentString());
    EXPECT_FALSE(copy.ScrollbarVisible());
    EXPECT_TRUE(copy.UseExternalPopup());
}

TEST_F(WebContainerAPITest, HistoryNavigation)
{
    loadURL("data:text/html,<title>one</title>");
    loadURL("data:text/html,<title>two</title>");
    ASSERT_TRUE(m_lwe->CanGoBack());
    EXPECT_FALSE(m_lwe->CanGoForward());

    m_lwe->GoBack();
    EXPECT_TRUE(runUntil([&] { return m_lwe->GetTitle() == "one"; }));
    EXPECT_TRUE(m_lwe->CanGoForward());

    m_lwe->GoForward();
    EXPECT_TRUE(runUntil([&] { return m_lwe->GetTitle() == "two"; }));

    m_lwe->ClearHistory();
    EXPECT_TRUE(runUntil([&] { return !m_lwe->CanGoBack(); }));
    EXPECT_FALSE(m_lwe->CanGoForward());

    m_lwe->ClearCache();
}

TEST_F(WebContainerAPITest, TimeoutFiresUnlessCleared)
{
    struct Flags {
        bool fired = false;
        bool clearedFired = false;
    } flags;
    m_lwe->AddTimeout([](void* d) { static_cast<Flags*>(d)->fired = true; },
                      &flags, 10);
    size_t cleared = m_lwe->AddTimeout(
        [](void* d) { static_cast<Flags*>(d)->clearedFired = true; }, &flags,
        10);
    m_lwe->ClearTimeout(cleared);

    EXPECT_TRUE(runUntil([&] { return flags.fired; }));
    spin(0.2);
    EXPECT_FALSE(flags.clearedFired);
}

TEST_F(WebContainerAPITest, UserData)
{
    int value = 7;
    m_lwe->SetUserData("key", &value);
    spin(0.1); // stored on the engine loop
    EXPECT_EQ(&value, m_lwe->GetUserData("key"));
    EXPECT_EQ(nullptr, m_lwe->GetUserData("missing"));
}

TEST_F(WebContainerAPITest, ScrollBy)
{
    loadData(
        "<body style='margin:0'><div style='width:3000px;height:3000px'>"
        "</div></body>");
    m_lwe->ScrollTo(0, 0);
    m_lwe->ScrollBy(30, 40);
    EXPECT_TRUE(runUntil([&] {
        return m_lwe->GetScrollX() == 30 && m_lwe->GetScrollY() == 40;
    }));
    m_lwe->ScrollBy(-10, -10);
    EXPECT_TRUE(runUntil([&] {
        return m_lwe->GetScrollX() == 20 && m_lwe->GetScrollY() == 30;
    }));
}

TEST_F(WebContainerAPITest, LoadCycleCallbacks)
{
    std::vector<std::string> started, parsed, resources;
    std::vector<int> progress;
    m_lwe->RegisterOnPageStartedHandler(
        [&](LWE::WebContainer*, const std::string& url) {
            started.push_back(url);
        });
    m_lwe->RegisterOnPageParsedHandler(
        [&](LWE::WebContainer*, const std::string& url) {
            parsed.push_back(url);
        });
    m_lwe->RegisterOnLoadResourceHandler(
        [&](LWE::WebContainer*, const std::string& url) {
            resources.push_back(url);
        });
    m_lwe->RegisterOnProgressChangedHandler(
        [&](LWE::WebContainer*, int p) { progress.push_back(p); });
    spin(0.1);

    loadURL("data:text/html,<p>cycle</p>");
    EXPECT_FALSE(started.empty());
    EXPECT_FALSE(parsed.empty());
    EXPECT_FALSE(progress.empty());

    PageHandler none = [](LWE::WebContainer*, const std::string&) {};
    m_lwe->RegisterOnPageStartedHandler(none);
    m_lwe->RegisterOnPageParsedHandler(none);
    m_lwe->RegisterOnLoadResourceHandler(none);
    m_lwe->RegisterOnProgressChangedHandler([](LWE::WebContainer*, int) {});
}

TEST_F(WebContainerAPITest, ShouldOverrideUrlLoading)
{
    loadData("<title>stay</title>");
    std::vector<std::string> asked;
    m_lwe->RegisterShouldOverrideUrlLoadingHandler(
        [&](LWE::WebContainer*, const std::string& url) {
            asked.push_back(url);
            return true; // the embedder takes over: no navigation
        });
    spin(0.1);
    js("location.href = 'data:text/html,<title>moved</title>'");
    ASSERT_TRUE(runUntil([&] { return !asked.empty(); }));
    EXPECT_NE(std::string::npos, asked[0].find("moved"));
    spin(0.3);
    EXPECT_EQ("stay", m_lwe->GetTitle());

    // Returning false lets the navigation continue.
    m_lwe->RegisterShouldOverrideUrlLoadingHandler(
        [](LWE::WebContainer*, const std::string&) { return false; });
    spin(0.1);
    js("location.href = 'data:text/html,<title>moved</title>'");
    EXPECT_TRUE(runUntil([&] { return m_lwe->GetTitle() == "moved"; }));
}

TEST_F(WebContainerAPITest, ReceivedErrorCarriesResourceError)
{
    bool called = false;
    int code = 0;
    std::string url;
    m_lwe->RegisterOnReceivedErrorHandler(
        [&](LWE::WebContainer*, LWE::ResourceError error) {
            called = true;
            code = error.GetErrorCode();
            url = error.GetUrl();
            error.GetDescription();
        });
    spin(0.1);
    m_lwe->LoadURL("file:///nonexistent/lwe-api-test.html");
    ASSERT_TRUE(runUntil([&] { return called; }));
    EXPECT_NE(0, code);
    EXPECT_NE(std::string::npos, url.find("lwe-api-test.html"));
}

// Inside the fixture: with the dynamic loader, API objects need an
// initialized engine.
TEST_F(WebContainerAPITest, ResourceErrorAccessors)
{
    LWE::ResourceError error(-2, "host lookup failed", "http://invalid./");
    LWE::ResourceError copy(error);
    EXPECT_EQ(-2, copy.GetErrorCode());
    EXPECT_EQ("host lookup failed", copy.GetDescription());
    EXPECT_EQ("http://invalid./", copy.GetUrl());
}

TEST_F(WebContainerAPITest, ShowAlert)
{
    std::string message;
    m_lwe->RegisterShowAlertHandler(
        [&](LWE::WebContainer*, const std::string&, const std::string& msg) {
            message = msg;
        });
    loadData("<p>alert</p>");
    js("setTimeout(() => alert('hello from page'), 0)");
    EXPECT_TRUE(runUntil([&] { return !message.empty(); }));
    EXPECT_EQ("hello from page", message);
}

TEST_F(WebContainerAPITest, ExternalDropdownMenu)
{
    LWE::Settings settings = m_lwe->GetSettings();
    settings.SetUseExternalPopup(true);
    m_lwe->SetSettings(settings);

    std::vector<std::string> items;
    int checked = -1;
    m_lwe->RegisterShowDropdownMenuHandler(
        [&](LWE::WebContainer*, const std::vector<std::string>* list,
            int position) {
            items = *list;
            checked = position;
        });
    loadData(
        "<body style='margin:0'><select id=s style='width:200px;"
        "height:40px'><option>apple</option><option>banana</option>"
        "</select></body>");
    m_lwe->DispatchMouseDownEvent(LWE::LeftButton, LWE::LeftButtonDown, 20, 20);
    m_lwe->DispatchMouseUpEvent(LWE::LeftButton, LWE::NoButtonDown, 20, 20);
    ASSERT_TRUE(runUntil([&] { return !items.empty(); }));
    EXPECT_EQ(2u, items.size());
    EXPECT_EQ(0, checked);

    // The engine's handler takes ownership of this layout and deletes it.
    struct Selection {
        int position;
    };
    m_lwe->CallHandler("onDropdownMenuItemSelected", new Selection{ 1 });
    EXPECT_TRUE(runUntil([&] {
        return js("document.getElementById('s').selectedIndex") == "1";
    }));
}

TEST_F(WebContainerAPITest, CustomFileResourceHandlers)
{
    static const char kPage[] = "<title>custom io</title>";
    struct Handle {
        size_t offset = 0;
    };
    std::vector<std::string> opened;
    m_lwe->RegisterCustomFileResourceRequestHandlers(
        [](const char* path) -> const char* { return path; },
        [&](const char* path) -> void* {
            opened.push_back(path);
            return new Handle;
        },
        [](uint8_t* dest, size_t size, void* h) -> size_t {
            Handle* handle = static_cast<Handle*>(h);
            size_t left = sizeof(kPage) - 1 - handle->offset;
            size_t n = size < left ? size : left;
            memcpy(dest, kPage + handle->offset, n);
            handle->offset += n;
            return n;
        },
        [](void*) -> long int { return sizeof(kPage) - 1; },
        [](void* h) { delete static_cast<Handle*>(h); });
    spin(0.1);
    loadURL("file:///virtual/lwe-custom-io.html");
    EXPECT_EQ("custom io", m_lwe->GetTitle());
    ASSERT_FALSE(opened.empty());
    EXPECT_NE(std::string::npos, opened[0].find("lwe-custom-io.html"));
}

TEST_F(WebContainerAPITest, SystemFocus)
{
    loadData("<input><iframe></iframe><iframe></iframe>");
    js("window.focusEvents = [];"
       "for (const type of ['focus', 'blur']) {"
       "  addEventListener(type, e => focusEvents.push("
       "    [e.type, document.hasFocus(), e.isTrusted].join(':')));"
       "}");
    EXPECT_EQ("false", js("document.hasFocus()"));

    m_lwe->Focus();
    m_lwe->Focus();
    ASSERT_TRUE(runUntil([&] { return js("focusEvents.length") == "1"; }));
    EXPECT_EQ("focus:true:true", js("focusEvents.join(',')"));
    EXPECT_EQ("BODY", js("document.activeElement.tagName"));
    EXPECT_EQ("false", js("frames[0].document.hasFocus()"));

    js("document.querySelector('iframe').focus()");
    EXPECT_EQ("true", js("frames[0].document.hasFocus()"));
    EXPECT_EQ("false", js("frames[1].document.hasFocus()"));

    m_lwe->Blur();
    m_lwe->Blur();
    ASSERT_TRUE(runUntil([&] { return js("focusEvents.length") == "2"; }));
    EXPECT_EQ("focus:true:true,blur:false:true", js("focusEvents.join(',')"));
    EXPECT_EQ("false", js("frames[0].document.hasFocus()"));
    js("document.querySelector('input').focus()");
    EXPECT_EQ("false", js("document.hasFocus()"));

    m_lwe->Focus();
    ASSERT_TRUE(runUntil([&] { return js("focusEvents.length") == "3"; }));
    EXPECT_EQ("focus:true:true,blur:false:true,focus:true:true",
              js("focusEvents.join(',')"));
    EXPECT_EQ("INPUT", js("document.activeElement.tagName"));

    loadData("<p>Next document</p>");
    EXPECT_EQ("true", js("document.hasFocus()"));
}

// A player page hands the keys to the creative that it nests with
// window.focus(), before the embedder gives the system focus back.
TEST_F(WebContainerAPITest, WindowFocusKeepsFocusedElement)
{
    loadData(R"HTML(
        <script>
        window.clicks = 0;
        const frame = (doc, html) => new Promise((resolve) => {
            const f = doc.createElement('iframe');
            f.srcdoc = html;
            f.onload = () => resolve(f);
            doc.body.appendChild(f);
        });
        onload = async () => {
            const player = await frame(document, '<body></body>');
            const creative = await frame(player.contentDocument,
                                         '<button id=cta>CTA</button>');
            window.creative = creative.contentWindow;
            window.cta = creative.contentDocument.getElementById('cta');
            cta.onclick = () => clicks++;
        };
        </script>)HTML");
    ASSERT_TRUE(runUntil([&] { return js("typeof window.cta") == "object"; }));
    auto pressEnter = [&](const char* clicks) {
        m_lwe->DispatchKeyDownEvent(LWE::EnterKey);
        m_lwe->DispatchKeyUpEvent(LWE::EnterKey);
        return runUntil([&] { return js("String(clicks)") == clicks; }, 2);
    };
    // Focus() and Blur() reach the page from a task.
    auto hasFocus = [&](const char* expected) {
        return runUntil(
            [&] { return js("String(document.hasFocus())") == expected; });
    };

    m_lwe->Focus();
    ASSERT_TRUE(hasFocus("true"));
    js("cta.focus()");
    EXPECT_TRUE(pressEnter("1"));

    m_lwe->Blur();
    ASSERT_TRUE(hasFocus("false"));
    EXPECT_EQ("cta", js("creative.document.activeElement.id"));
    js("creative.focus()");
    m_lwe->Focus();
    ASSERT_TRUE(hasFocus("true"));
    EXPECT_EQ("cta", js("creative.document.activeElement.id"));
    EXPECT_EQ("true", js("String(cta.matches(':focus'))"));
    EXPECT_TRUE(pressEnter("2"));
}

TEST_F(WebContainerAPITest, InputEventDispatch)
{
    bool keyboardShown = false;
    m_lwe->RegisterOnShowSoftwareKeyboardIfPossibleHandler(
        [&](LWE::WebContainer*) { keyboardShown = true; });
    m_lwe->RegisterOnHideSoftwareKeyboardIfPossibleHandler(
        [](LWE::WebContainer*) {});
    loadData(R"HTML(
        <body style='margin:0'>
        <input id=i style='position:absolute;left:0;top:0;width:200px;height:40px'>
        <div style='height:3000px'></div>
        <script>
        window.seen = new Set();
        for (const t of ['mousemove', 'mousedown', 'mouseup', 'wheel',
                         'touchstart', 'touchmove', 'touchend',
                         'pointerdown', 'pointerup', 'keydown', 'keypress',
                         'keyup', 'compositionstart', 'compositionupdate',
                         'compositionend'])
            document.addEventListener(t, e => seen.add(e.type), true);
        </script>
        </body>)HTML");

    m_lwe->DispatchMouseMoveEvent(LWE::NoButton, LWE::NoButtonDown, 50, 20);
    m_lwe->DispatchMouseDownEvent(LWE::LeftButton, LWE::LeftButtonDown, 50, 20);
    m_lwe->DispatchMouseUpEvent(LWE::LeftButton, LWE::NoButtonDown, 50, 20);
    js("window.cancelWheel = e => {"
       "window.wheelReceived = e instanceof WheelEvent && e.isTrusted && "
       "e.deltaY === 3 && e.deltaMode === WheelEvent.DOM_DELTA_LINE;"
       "e.preventDefault(); };"
       "document.querySelector('div').addEventListener('wheel', cancelWheel)");
    m_lwe->DispatchMouseWheelEvent(100, 300, 3);
    EXPECT_TRUE(
        runUntil([&] { return js("String(window.wheelReceived)") == "true"; }));
    EXPECT_EQ("0", js("String(scrollY)"));
    js("document.querySelector('div').removeEventListener('wheel', "
       "cancelWheel)");
    m_lwe->DispatchMouseWheelEvent(100, 300, 3);
    EXPECT_TRUE(runUntil([&] { return js("String(scrollY)") != "0"; }));

    float points[] = { 60.f, 20.f, 120.f, 200.f };
    int ids[] = { 1, 2 };
    m_lwe->DispatchTouchStartEvent(points, ids, 2);
    points[1] = 90.f; // beyond the touch slop, so touchmove reaches the page
    m_lwe->DispatchTouchMoveEvent(points, ids, 2);
    m_lwe->DispatchTouchEndEvent(points, ids, 2);

    js("document.getElementById('i').focus()");
    m_lwe->DispatchKeyDownEvent(LWE::AKey);
    m_lwe->DispatchKeyPressEvent(LWE::AKey);
    m_lwe->DispatchKeyUpEvent(LWE::AKey);
    m_lwe->DispatchCompositionStartEvent("");
    m_lwe->DispatchCompositionUpdateEvent("ㅎ");
    m_lwe->DispatchCompositionEndEvent("한");

    auto saw = [&](const char* type) {
        return js(std::string("seen.has('") + type + "')") == "true";
    };
    EXPECT_TRUE(runUntil([&] { return saw("compositionend"); }));
    for (const char* type :
         { "mousemove", "mousedown", "mouseup", "wheel", "touchstart",
           "touchmove", "touchend", "keydown", "keypress", "keyup",
           "compositionstart", "compositionupdate" }) {
        EXPECT_TRUE(saw(type)) << type;
    }
    EXPECT_TRUE(keyboardShown);

    m_lwe->Blur();
    m_lwe->Focus();
}

TEST_F(WebContainerAPITest, CompositionFiresInputEvent)
{
    loadData(R"HTML(
        <textarea id=t></textarea>
        <script>
        window.log = [];
        t.addEventListener('input',
            e => log.push(e.inputType + ':' + e.data + ':' + t.value));
        </script>)HTML");

    js("t.focus()");
    m_lwe->DispatchCompositionStartEvent("");
    m_lwe->DispatchCompositionUpdateEvent("ㅎ");
    m_lwe->DispatchCompositionUpdateEvent("하");
    m_lwe->DispatchCompositionEndEvent("한");
    m_lwe->DispatchCompositionEndEvent("a");

    EXPECT_TRUE(runUntil([&] { return js("t.value") == "한a"; }));
    EXPECT_EQ(
        "insertCompositionText:ㅎ:ㅎ,insertCompositionText:하:하,"
        "insertCompositionText:한:한,insertCompositionText:a:한a",
        js("log.join()"));
}

TEST_F(WebContainerAPITest, EditingReplacesTextControlSelection)
{
    loadData("<textarea id=t>hello world</textarea>");

    js("t.focus(); t.setSelectionRange(0, 5)");
    m_lwe->DispatchCompositionEndEvent("bye");
    EXPECT_TRUE(runUntil([&] { return js("t.value") == "bye world"; }));
    EXPECT_EQ("3,3", js("t.selectionStart + ',' + t.selectionEnd"));

    js("t.setSelectionRange(3, 8)");
    m_lwe->DispatchKeyDownEvent(LWE::BackspaceKey);
    m_lwe->DispatchKeyUpEvent(LWE::BackspaceKey);
    EXPECT_TRUE(runUntil([&] { return js("t.value") == "byed"; }));

    js("t.setSelectionRange(1, 3)");
    m_lwe->DispatchKeyDownEvent(LWE::LowerAKey);
    m_lwe->DispatchKeyUpEvent(LWE::LowerAKey);
    EXPECT_TRUE(runUntil([&] { return js("t.value") == "bad"; }));
    EXPECT_EQ("2,2", js("t.selectionStart + ',' + t.selectionEnd"));

    js("t.setSelectionRange(1, 3)");
    m_lwe->DispatchKeyDownEvent(LWE::ArrowLeftKey);
    m_lwe->DispatchKeyUpEvent(LWE::ArrowLeftKey);
    EXPECT_TRUE(runUntil([&] {
        return js("t.selectionStart + ',' + t.selectionEnd") == "1,1";
    }));
}

TEST_F(WebContainerAPITest, WheelScrollChainsOutOfFrame)
{
    loadData(R"HTML(
        <body style="margin:0;height:3000px">
        <iframe style="display:block;border:0;width:200px;height:100px"
                srcdoc="<body style='margin:0;height:100px'>inside"></iframe>
        <script>
        window.outerWheels = 0;
        window.innerWheels = 0;
        window.addEventListener("wheel", () => outerWheels++);
        </script></body>)HTML");
    js("document.querySelector('iframe').contentWindow.addEventListener("
       "'wheel', () => innerWheels++)");
    m_lwe->DispatchMouseWheelEvent(30, 30, 3);
    EXPECT_TRUE(runUntil([&] { return js("String(scrollY > 0)") == "true"; }));
    EXPECT_EQ("1", js("String(innerWheels)"));
    EXPECT_EQ("0", js("String(outerWheels)"));
}

TEST_F(WebContainerAPITest, IdleRenderingAndDebuggerHooks)
{
    // Static: the engine still calls these while the fixture tears down, and
    // from its own thread when it runs threaded (uv backends).
    static std::atomic<bool> idle, needsRendering;
    static std::function<void()> pendingRender;
    idle = needsRendering = false;
    m_lwe->RegisterOnIdleHandler([](LWE::WebContainer*) { idle = true; });
    m_lwe->RegisterCanRenderingHandler([](LWE::WebContainer*) { return true; });
    // The embedder renders later, not from inside the callback. It does so
    // on the engine's loop, since a threaded engine renders on its thread.
    m_lwe->RegisterSetNeedsRenderingCallback(
        [](LWE::WebContainer* wc, const std::function<void()>& render) {
            needsRendering = true;
            pendingRender = render;
            wc->AddIdleCallback(
                [](void*) {
                    auto run = std::move(pendingRender);
                    pendingRender = nullptr;
                    if (run) {
                        run();
                    }
                },
                nullptr);
        });
    // The screen matrix is only asked by hit testing in transformed views.
    m_lwe->RegisterGetScreenMatrixHandler([](LWE::WebContainer*) {
        return LWE::WebContainer::TransformationMatrix{ 1, 0, 0, 0, 1,
                                                        0, 0, 0, 1 };
    });
    m_lwe->RegisterDebuggerShouldInitHandler(
        [](const std::string&, int, bool& shouldInit) { shouldInit = false; });
    m_lwe->RegisterDebuggerShouldContinueWaitingHandler(
        [](const std::string&, int, bool& shouldWait) { shouldWait = false; });
    m_lwe->RegisterOnDownloadStartHandler(
        [](LWE::WebContainer*, const std::string&, const std::string&,
           const std::string&, const std::string&, long) {});
    spin(0.1);

    loadData("<div style='width:100px;height:100px;background:green'></div>");
    js("document.body.style.background = 'yellow'");
    EXPECT_TRUE(runUntil([] { return idle && needsRendering; }));
}

// Containers created through the GL render-target entry points. The
// software and buffer entry points need a software backend, not this one.
class WebContainerVariantTest : public ::testing::Test {
protected:
    void SetUp() override
    {
        LWE::LWE::Initialize(kStorage, m_initializeOption);
        m_window = Window::create();
        m_window->setInitHint(HINT_VISIBLE, 0);
        m_window->init("Starfish", 320, 240);
    }

    void TearDown() override
    {
        if (m_lwe) {
            m_lwe->Destroy();
        }
        delete m_window;
        LWE::LWE::Finalize();
        // Static linkage never unloads the implementation; this must still
        // answer after Finalize.
        LWE::LWE::CanUnload();
    }

    LWE::WebContainer::WebContainerArguments args()
    {
        LWE::WebContainer::WebContainerArguments a = getWebContainerArgs();
        a.width = 320;
        a.height = 240;
        return a;
    }

    bool runUntil(const std::function<bool()>& done, double seconds = 10)
    {
        auto end = std::chrono::steady_clock::now() +
                   std::chrono::duration<double>(seconds);
        while (!done()) {
            if (std::chrono::steady_clock::now() >= end) {
                return false;
            }
            m_window->appLoop()->start(0.05);
        }
        return true;
    }

    void loadGreen()
    {
        bool loaded = false;
        m_lwe->RegisterOnPageLoadedHandler(
            [&loaded](LWE::WebContainer*, const std::string&) {
                loaded = true;
            });
        m_lwe->LoadData("<body style='margin:0;background:#00ff00'></body>");
        ASSERT_TRUE(runUntil([&] { return loaded; }));
        m_lwe->RegisterOnPageLoadedHandler(
            [](LWE::WebContainer*, const std::string&) {});
    }

    LWE::InitializeOption m_initializeOption = LWE::InitializeOption::None;
    Window* m_window = nullptr;
    LWE::WebContainer* m_lwe = nullptr;
};

#if defined(STARFISH_SHELL_X11) || defined(STARFISH_SHELL_X11_WEBCONTAINER)
class WebContainerGLReplayTest : public WebContainerVariantTest {
protected:
    using Target = LWE::WebContainer::GLRenderTarget;
    enum class FrameCommands { None, Transient, Cached, Deferred };
    enum { width = 320, height = 240 };

    void SetUp() override
    {
        WebContainerVariantTest::SetUp();
        m_display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        ASSERT_TRUE(eglInitialize(m_display, nullptr, nullptr));
        const EGLint attributes[] = { EGL_SURFACE_TYPE,
                                      EGL_PBUFFER_BIT,
                                      EGL_RENDERABLE_TYPE,
                                      EGL_OPENGL_ES2_BIT,
                                      EGL_RED_SIZE,
                                      8,
                                      EGL_GREEN_SIZE,
                                      8,
                                      EGL_BLUE_SIZE,
                                      8,
                                      EGL_ALPHA_SIZE,
                                      8,
                                      EGL_NONE };
        EGLint count = 0;
        ASSERT_TRUE(
            eglChooseConfig(m_display, attributes, &m_config, 1, &count));
        ASSERT_EQ(1, count);
        const EGLint extent[] = { EGL_WIDTH, width, EGL_HEIGHT, height,
                                  EGL_NONE };
        m_producerSurface =
            eglCreatePbufferSurface(m_display, m_config, extent);
        m_consumerSurface =
            eglCreatePbufferSurface(m_display, m_config, extent);
        ASSERT_NE(EGL_NO_SURFACE, m_producerSurface);
        ASSERT_NE(EGL_NO_SURFACE, m_consumerSurface);
        m_producer = createContext(EGL_NO_CONTEXT);
        m_consumer = createContext(m_producer);
        ASSERT_NE(EGL_NO_CONTEXT, m_producer);
        ASSERT_NE(EGL_NO_CONTEXT, m_consumer);

        ASSERT_TRUE(makeCurrent(m_producer, m_producerSurface));
        glGenTextures(1, &m_targetTexture);
        glBindTexture(GL_TEXTURE_2D, m_targetTexture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, nullptr);
        ASSERT_NO_FATAL_FAILURE(
            attachTarget(m_producerFramebuffer, m_targetTexture));
        glFinish();
        ASSERT_TRUE(makeCurrent(m_consumer, m_consumerSurface));
        ASSERT_NO_FATAL_FAILURE(
            attachTarget(m_consumerFramebuffer, m_targetTexture));
        ASSERT_TRUE(clearCurrent());
        ASSERT_TRUE(strstr(eglQueryString(m_display, EGL_EXTENSIONS),
                           "EGL_KHR_fence_sync"));
        m_createSync = reinterpret_cast<PFNEGLCREATESYNCKHRPROC>(
            eglGetProcAddress("eglCreateSyncKHR"));
        m_waitSync = reinterpret_cast<PFNEGLCLIENTWAITSYNCKHRPROC>(
            eglGetProcAddress("eglClientWaitSyncKHR"));
        m_destroySync = reinterpret_cast<PFNEGLDESTROYSYNCKHRPROC>(
            eglGetProcAddress("eglDestroySyncKHR"));
        ASSERT_TRUE(m_createSync && m_waitSync && m_destroySync);
    }

    void TearDown() override
    {
        destroyView();
        if (m_display != EGL_NO_DISPLAY) {
            if (m_consumer != EGL_NO_CONTEXT &&
                makeCurrent(m_consumer, m_consumerSurface)) {
                m_replayResources.Release();
            }
            clearCurrent();
            if (m_consumer != EGL_NO_CONTEXT) {
                eglDestroyContext(m_display, m_consumer);
            }
            if (m_producer != EGL_NO_CONTEXT) {
                eglDestroyContext(m_display, m_producer);
            }
            if (m_consumerSurface != EGL_NO_SURFACE) {
                eglDestroySurface(m_display, m_consumerSurface);
            }
            if (m_producerSurface != EGL_NO_SURFACE) {
                eglDestroySurface(m_display, m_producerSurface);
            }
        }
        WebContainerVariantTest::TearDown();
    }

    EGLContext createContext(EGLContext share)
    {
        const EGLint attributes[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
        return eglCreateContext(m_display, m_config, share, attributes);
    }

    bool makeCurrent(EGLContext context, EGLSurface surface)
    {
        return eglMakeCurrent(m_display, surface, surface, context) == EGL_TRUE;
    }

    bool clearCurrent()
    {
        return makeCurrent(EGL_NO_CONTEXT, EGL_NO_SURFACE);
    }

    void attachTarget(GLuint& framebuffer, GLuint texture)
    {
        glGenFramebuffers(1, &framebuffer);
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_2D, texture, 0);
        ASSERT_EQ(static_cast<GLenum>(GL_FRAMEBUFFER_COMPLETE),
                  glCheckFramebufferStatus(GL_FRAMEBUFFER));
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    void clearTarget(GLuint framebuffer)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        glDisable(GL_SCISSOR_TEST);
        glClearColor(0, 1, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    EGLSyncKHR fence()
    {
        EGLSyncKHR sync = m_createSync(m_display, EGL_SYNC_FENCE_KHR, nullptr);
        EXPECT_NE(EGL_NO_SYNC_KHR, sync);
        glFlush();
        return sync;
    }

    void waitAndDestroy(EGLSyncKHR sync)
    {
        ASSERT_NE(EGL_NO_SYNC_KHR, sync);
        const EGLint result = m_waitSync(m_display, sync, 0, 5000000000ULL);
        EXPECT_TRUE(m_destroySync(m_display, sync));
        ASSERT_EQ(EGL_CONDITION_SATISFIED_KHR, result);
    }

    void readTarget()
    {
        GLint framebuffer = 0;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &framebuffer);
        glBindFramebuffer(GL_FRAMEBUFFER, m_producerFramebuffer);
        std::lock_guard<std::mutex> lock(m_pixelsMutex);
        m_pixels.resize(width * height * 4);
        glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE,
                     m_pixels.data());
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    }

    void submit(const std::function<void()>& replay,
                EGLSyncKHR* completion = nullptr)
    {
        ASSERT_EQ(m_producer, eglGetCurrentContext());
        const EGLSyncKHR ready = fence();
        EGLSyncKHR consumed = EGL_NO_SYNC_KHR;
        std::thread render([&] {
            ASSERT_TRUE(makeCurrent(m_consumer, m_consumerSurface));
            ASSERT_NO_FATAL_FAILURE(waitAndDestroy(ready));
            clearTarget(m_consumerFramebuffer);
            const unsigned previousImports = m_imports.load();
            replay();
            m_lastPassImports = m_imports.load() - previousImports;
            glDeleteTextures(m_frameTextures.size(), m_frameTextures.data());
            m_frameTextures.clear();
            EXPECT_EQ(m_consumer, eglGetCurrentContext());
            EXPECT_EQ(m_consumerSurface, eglGetCurrentSurface(EGL_DRAW));
            consumed = fence();
            ASSERT_TRUE(clearCurrent());
        });
        render.join();
        if (completion) {
            *completion = consumed;
        } else {
            ASSERT_NO_FATAL_FAILURE(waitAndDestroy(consumed));
        }
        ASSERT_EQ(m_producer, eglGetCurrentContext());
        readTarget();
    }

    void destroyView()
    {
        if (m_lwe) {
            m_lwe->Destroy();
            m_lwe = nullptr;
        }
    }

    void createView(
        bool recorded,
        const LWE::WebContainer::PrepareGLTexture& prepareTexture = {},
        const std::function<void(Target&)>& configureTarget = {},
        FrameCommands frameCommands = FrameCommands::None)
    {
        auto cfg = getRendererConfig(m_window);
        cfg.onMakeCurrent = [this](LWE::WebContainer*) {
            ASSERT_TRUE(makeCurrent(m_producer, m_producerSurface));
        };
        cfg.onClearCurrentContext = [this](LWE::WebContainer*) {
            return clearCurrent();
        };
        cfg.onSwapBuffers = [](LWE::WebContainer*, bool) {};
        cfg.onCreateSharedContext = [this](LWE::WebContainer*) {
            return reinterpret_cast<uintptr_t>(createContext(m_producer));
        };
        cfg.onMakeCurrentWithContext = [this](LWE::WebContainer*,
                                              uintptr_t ctx) {
            return makeCurrent(reinterpret_cast<EGLContext>(ctx),
                               m_producerSurface);
        };
        cfg.onDestroyContext = [this](LWE::WebContainer*, uintptr_t ctx) {
            return eglDestroyContext(m_display, reinterpret_cast<EGLContext>(
                                                    ctx)) == EGL_TRUE;
        };
        cfg.onGetProcAddress = [](LWE::WebContainer*, const char* name) {
            return reinterpret_cast<void*>(eglGetProcAddress(name));
        };
        cfg.onIsSupportedExtension = [this](LWE::WebContainer*,
                                            const char* ext) {
            return strstr(eglQueryString(m_display, EGL_EXTENSIONS), ext) !=
                   nullptr;
        };
        auto acquire = [this, recorded, configureTarget,
                        frameCommands](LWE::WebContainer*, Target& t) {
            if (frameCommands != FrameCommands::Deferred) {
                EXPECT_EQ(m_producer, eglGetCurrentContext());
            } else {
                EXPECT_TRUE(clearCurrent());
            }
            m_receivedFinalOutput = false;
            t = {};
            t.width = width;
            t.height = t.clipHeight = height;
            t.clipX = 10;
            t.clipWidth = width - t.clipX;
            t.matrix[0] = t.matrix[4] = t.matrix[8] = 1;
            t.opacity = t.color[0] = t.color[1] = t.color[2] = 1;
            t.preserveContents = true;
            t.framebuffer =
                recorded ? m_consumerFramebuffer : m_producerFramebuffer;
            if (configureTarget) {
                configureTarget(t);
            }
            if (!recorded) {
                clearTarget(t.framebuffer);
            }
            return true;
        };
        {
            std::lock_guard<std::mutex> lock(m_pixelsMutex);
            m_pixels.clear();
        }
        if (recorded) {
            auto prepare = [this, prepareTexture](unsigned name,
                                                  uintptr_t nativeImage) {
                auto import = prepareTexture ? prepareTexture(name, nativeImage)
                                             : std::function<unsigned()>{};
                EXPECT_EQ(m_producer, eglGetCurrentContext());
                auto producerThread = std::this_thread::get_id();
                return [this, producerThread, name, import] {
                    EXPECT_EQ(m_consumer, eglGetCurrentContext());
                    EXPECT_NE(producerThread, std::this_thread::get_id());
                    ++m_imports;
                    if (import) {
                        return import();
                    }
                    EXPECT_TRUE(glIsTexture(name));
                    return name;
                };
            };
            if (frameCommands == FrameCommands::Cached ||
                frameCommands == FrameCommands::Deferred) {
                m_lwe = LWE::WebContainer::CreateGLWithReplayResources(
                    args(), cfg, acquire, prepare,
                    [this, frameCommands](const std::function<void(
                                              LWE::GLReplayResources&)>& replay,
                                          bool finalOutput)
                        -> LWE::WebContainer::GLReplayCompletion {
                        recordFinalOutput(finalOutput);
                        EXPECT_EQ(m_pendingReads.load(), 0u);
                        EGLSyncKHR done = EGL_NO_SYNC_KHR;
                        const bool defer =
                            frameCommands == FrameCommands::Deferred;
                        submit(
                            [&] {
                                if (m_releaseReplayResources.exchange(false)) {
                                    m_replayResources.Release();
                                    ++m_replayResourceReleases;
                                }
                                glDisable(GL_BLEND);
                                replay(m_replayResources);
                            },
                            defer ? &done : nullptr);
                        if (!defer) {
                            return {};
                        }
                        ++m_pendingReads;
                        return [this, done] {
                            waitAndDestroy(done);
                            EXPECT_EQ(m_pendingReads.fetch_sub(1), 1u);
                            ++m_completedReads;
                        };
                    });
            } else if (frameCommands == FrameCommands::Transient) {
                m_lwe = LWE::WebContainer::CreateGLWithRecordedFrameCommands(
                    args(), cfg, acquire, prepare,
                    [this](const std::function<void()>& replay,
                           bool finalOutput) {
                        recordFinalOutput(finalOutput);
                        submit(replay);
                    });
            } else {
                m_lwe = LWE::WebContainer::CreateGLWithRecordedCommands(
                    args(), cfg, acquire, prepare,
                    [this](const std::function<void()>& replay) {
                        submit(replay);
                    });
            }
        } else {
            m_lwe = LWE::WebContainer::CreateGLWithRenderTarget(
                args(), cfg, acquire, [this](LWE::WebContainer*, bool drawn) {
                    if (drawn) {
                        readTarget();
                    }
                });
        }
        ASSERT_TRUE(m_lwe);
    }

    void recordFinalOutput(bool finalOutput)
    {
        EXPECT_FALSE(m_receivedFinalOutput);
        m_receivedFinalOutput = finalOutput;
        if (finalOutput) {
            ++m_terminalSubmissions;
        }
    }

    ::testing::AssertionResult waitForPixel(int x, int y, int r, int g, int b,
                                            int tolerance = 2, int alpha = 255)
    {
        int last[4] = { -1, -1, -1, -1 };
        if (runUntil([&] {
                std::lock_guard<std::mutex> lock(m_pixelsMutex);
                if (m_pixels.empty()) {
                    return false;
                }
                const auto offset = 4 * ((height - 1 - y) * width + x);
                for (int i = 0; i < 4; ++i) {
                    last[i] = m_pixels[offset + i];
                }
                return std::abs(last[0] - r) <= tolerance &&
                       std::abs(last[1] - g) <= tolerance &&
                       std::abs(last[2] - b) <= tolerance &&
                       std::abs(last[3] - alpha) <= tolerance;
            })) {
            return ::testing::AssertionSuccess();
        }
        return ::testing::AssertionFailure()
               << "pixel (" << x << ", " << y << ") was RGBA(" << last[0]
               << ", " << last[1] << ", " << last[2] << ", " << last[3] << ")";
    }

    std::vector<uint8_t> snapshot()
    {
        std::lock_guard<std::mutex> lock(m_pixelsMutex);
        return m_pixels;
    }

    EGLDisplay m_display = EGL_NO_DISPLAY;
    EGLConfig m_config{};
    EGLContext m_producer = EGL_NO_CONTEXT, m_consumer = EGL_NO_CONTEXT;
    EGLSurface m_producerSurface = EGL_NO_SURFACE,
               m_consumerSurface = EGL_NO_SURFACE;
    GLuint m_targetTexture = 0, m_producerFramebuffer = 0,
           m_consumerFramebuffer = 0;
    std::vector<GLuint> m_frameTextures;
    std::atomic<unsigned> m_imports{ 0 };
    std::atomic<unsigned> m_lastPassImports{ 0 };
    std::atomic<unsigned> m_terminalSubmissions{ 0 };
    LWE::GLReplayResources m_replayResources;
    std::atomic<bool> m_replaceConsumer{ false };
    std::atomic<bool> m_releaseReplayResources{ false };
    std::atomic<unsigned> m_pendingReads{ 0 };
    std::atomic<unsigned> m_completedReads{ 0 };
    std::atomic<unsigned> m_replayResourceReleases{ 0 };
    bool m_receivedFinalOutput{ false };
    std::mutex m_pixelsMutex;
    std::vector<uint8_t> m_pixels;
    PFNEGLCREATESYNCKHRPROC m_createSync = nullptr;
    PFNEGLCLIENTWAITSYNCKHRPROC m_waitSync = nullptr;
    PFNEGLDESTROYSYNCKHRPROC m_destroySync = nullptr;
};

#if defined(STARFISH_LINUX) && defined(STARFISH_GLIB_CAIRO_GL)
class WebContainerThreadedGLReplayTest : public WebContainerGLReplayTest {
public:
    void run()
    {
        SetUp();
        if (!HasFatalFailure()) {
            runReplay();
        }
        TearDown();
    }

private:
    void TestBody() override
    {
    }

    void SetUp() override
    {
        m_initializeOption = LWE::InitializeOption::PreferSeparateThread;
        WebContainerGLReplayTest::SetUp();
    }

    void runReplay()
    {
        ASSERT_TRUE(LWE::LWE::IsUsingSeparateThread());
        const auto host = std::this_thread::get_id();
        ASSERT_NO_FATAL_FAILURE(
            createView(true, [host](unsigned name, uintptr_t) {
                const auto producer = std::this_thread::get_id();
                EXPECT_NE(host, producer);
                return [host, producer, name] {
                    const auto consumer = std::this_thread::get_id();
                    EXPECT_NE(host, consumer);
                    EXPECT_NE(producer, consumer);
                    return name;
                };
            }));
        m_lwe->LoadData(R"HTML(
            <body style="margin:0"><canvas width="96" height="96"></canvas>
            <script>
            const ctx = document.querySelector('canvas').getContext('2d');
            function paint(color) {
                ctx.fillStyle = color;
                ctx.fillRect(0, 0, 96, 96);
            }
            paint('#990033');
            </script>)HTML");
        ASSERT_TRUE(waitForPixel(42, 60, 153, 0, 51));
        const unsigned firstFrameImports = m_imports.load();
        ASSERT_GT(firstFrameImports, 0u);
        m_lwe->EvaluateJavaScript("paint('#3388cc')");
        EXPECT_TRUE(waitForPixel(42, 60, 51, 136, 204));
        EXPECT_GT(m_imports.load(), firstFrameImports);
    }
};

// Thread mode is fixed for the lifetime of a process.
TEST(WebContainerThreadModeDeathTest, ReplayFromDedicatedLWEThread)
{
    GTEST_FLAG_SET(death_test_style, "threadsafe");
    EXPECT_EXIT(
        {
            WebContainerThreadedGLReplayTest test;
            test.run();
            exit(::testing::Test::HasFailure() ? 1 : 0);
        },
        ::testing::ExitedWithCode(0), "");
}
#endif

TEST_F(WebContainerGLReplayTest, DeferredReadsSurviveUntilRepaintOrDestroy)
{
    ASSERT_NO_FATAL_FAILURE(createView(true, {}, {}, FrameCommands::Deferred));
    m_lwe->LoadData("<body style='margin:0;background:red'>");
    ASSERT_TRUE(waitForPixel(42, 60, 255, 0, 0));
    EXPECT_EQ(1u, m_pendingReads.load());
    m_lwe->EvaluateJavaScript("document.body.style.background = 'lime'");
    ASSERT_TRUE(waitForPixel(42, 60, 0, 255, 0));
    EXPECT_GT(m_completedReads.load(), 0u);
    destroyView();
    EXPECT_EQ(0u, m_pendingReads.load());
}

TEST_F(WebContainerGLReplayTest, ReplaysWithReusableGLResources)
{
    ASSERT_TRUE(LWE::WebContainer::SupportsSharedGLReplayResources());
    ASSERT_NO_FATAL_FAILURE(createView(
        true, {},
        [this](Target& t) {
            t.sharedLayerTextures = true;
            // Replace the consumer between submissions on the producer
            // thread. The host cannot bind a dedicated LWE thread's context.
            if (m_replaceConsumer.exchange(false)) {
                ASSERT_TRUE(eglDestroyContext(m_display, m_consumer));
                m_consumer = createContext(m_producer);
                ASSERT_NE(EGL_NO_CONTEXT, m_consumer);
                ASSERT_TRUE(makeCurrent(m_consumer, m_consumerSurface));
                ASSERT_NO_FATAL_FAILURE(
                    attachTarget(m_consumerFramebuffer, m_targetTexture));
                t.framebuffer = m_consumerFramebuffer;
                ASSERT_TRUE(makeCurrent(m_producer, m_producerSurface));
            }
        },
        FrameCommands::Cached));
    m_lwe->LoadData(R"HTML(<!doctype html>
        <body style="margin:0;background:red">
        <div id="layer" style="width:96px;height:96px;background:blue;
                               opacity:.5;transform:translateZ(0)"></div>
        </body>)HTML");
    ASSERT_TRUE(waitForPixel(42, 60, 128, 0, 128));
    // Retire the old consumer but retain its share group and replay cache.
    m_replaceConsumer = true;
    m_lwe->EvaluateJavaScript("layer.style.background = 'lime'");
    ASSERT_TRUE(waitForPixel(42, 60, 128, 128, 0));

    m_releaseReplayResources = true;
    m_lwe->EvaluateJavaScript("layer.style.background = 'white'");
    EXPECT_TRUE(waitForPixel(42, 60, 255, 128, 128));
    EXPECT_EQ(1u, m_replayResourceReleases.load());
    EXPECT_EQ(0u, m_imports.load());

    // Solid fills can be emitted without a backing texture.
    m_lwe->EvaluateJavaScript(
        "layer.style.opacity = 1;"
        "layer.style.background = 'linear-gradient(blue, blue)'");
    ASSERT_TRUE(waitForPixel(42, 60, 0, 0, 255));
    const auto textures = m_lwe->TakeSharedGLReplayTextures();
    ASSERT_FALSE(textures.empty());
    EXPECT_TRUE(m_lwe->TakeSharedGLReplayTextures().empty());
    std::thread consumer([&] {
        ASSERT_TRUE(makeCurrent(m_consumer, m_consumerSurface));
        for (auto texture : textures) {
            EXPECT_TRUE(glIsTexture(texture));
        }
        glDeleteTextures(static_cast<GLsizei>(textures.size()),
                         textures.data());
        EXPECT_EQ(GL_NO_ERROR, glGetError());
        EXPECT_TRUE(clearCurrent());
    });
    consumer.join();
}

TEST_F(WebContainerGLReplayTest, ReplayPreservesBatchedFillOrder)
{
    ASSERT_NO_FATAL_FAILURE(createView(true, {}, {}, FrameCommands::Cached));
    m_lwe->LoadData(R"HTML(<!doctype html>
        <style>
        body { margin:0; background:white }
        div { position:absolute }
        #red { left:20px; top:20px; width:80px; height:80px;
               background:red; transform:rotate(25deg) }
        #overlap { left:28px; top:24px; width:80px; height:80px;
                   background:rgba(0,0,255,.5); transform:rotate(-25deg) }
        #green { left:50px; top:40px; width:20px; height:20px;
                 background:lime }
        #yellow { left:45px; top:35px; width:30px; height:30px;
                  background:rgba(255,255,0,.5); transform:rotate(20deg) }
        </style>
        <div id="red"></div><div id="overlap"></div>
        <div id="green"></div><div id="yellow"></div>)HTML");
    EXPECT_TRUE(waitForPixel(34, 52, 128, 0, 128, 2));
    EXPECT_TRUE(waitForPixel(60, 50, 128, 255, 0, 2));
    m_lwe->EvaluateJavaScript(
        "document.querySelector('#overlap').style.background = "
        "'rgba(0,255,255,.5)'");
    ASSERT_TRUE(waitForPixel(34, 52, 128, 128, 128, 2));
    EXPECT_TRUE(waitForPixel(60, 50, 128, 255, 0, 2));
}

TEST_F(WebContainerGLReplayTest, ReplayInvalidatesFilteredSurfaceOnRepaint)
{
    ASSERT_NO_FATAL_FAILURE(createView(true, {}, {}, FrameCommands::Cached));
    m_lwe->LoadData(R"HTML(<!doctype html>
        <body style="margin:0;background:white">
        <div id="blur" style="position:absolute;left:20px;top:20px;
                              width:80px;height:80px;background:lime;
                              filter:blur(3px) grayscale(1)"></div>
        </body>)HTML");
    ASSERT_TRUE(waitForPixel(60, 55, 182, 182, 182, 4));
    m_lwe->EvaluateJavaScript(
        "document.querySelector('#blur').style.background = 'red'");
    EXPECT_TRUE(waitForPixel(60, 55, 54, 54, 54, 4));
}

TEST_F(WebContainerGLReplayTest, FinalOutputForPaintAndCompositedLayer)
{
    ASSERT_NO_FATAL_FAILURE(createView(true, {}, {}, FrameCommands::Transient));
    m_lwe->LoadData("<body style='margin:0;background:#993311'></body>");
    ASSERT_TRUE(waitForPixel(42, 60, 153, 51, 17));
    const auto painted = m_terminalSubmissions.load();
    EXPECT_GT(painted, 0u);
    m_lwe->EvaluateJavaScript(
        "document.body.innerHTML = \"<div style='transform:translateZ(0);"
        "background:#3388cc;width:100px;height:100px'></div>\"");
    ASSERT_TRUE(waitForPixel(42, 60, 51, 136, 204));
    EXPECT_GT(m_terminalSubmissions.load(), painted);
}

TEST_F(WebContainerGLReplayTest, RenderedHandlerKeepsSubmissionSynchronous)
{
    ASSERT_NO_FATAL_FAILURE(createView(true, {}, {}, FrameCommands::Transient));
    auto notifications = std::make_shared<std::atomic<unsigned>>(0u);
    m_lwe->RegisterOnRenderedHandler(
        [notifications](LWE::WebContainer*,
                        const LWE::WebContainer::RenderResult&) {
            ++*notifications;
        });
    const auto before = m_terminalSubmissions.load();
    m_lwe->LoadData("<body style='margin:0;background:#993311'></body>");
    ASSERT_TRUE(waitForPixel(42, 60, 153, 51, 17));
    EXPECT_EQ(before, m_terminalSubmissions.load());
    EXPECT_GT(notifications->load(), 0u);
    destroyView();
}

TEST_F(WebContainerGLReplayTest, DeferredReadsCompleteBeforeRenderedHandler)
{
    ASSERT_NO_FATAL_FAILURE(createView(true, {}, {}, FrameCommands::Deferred));
    m_lwe->RegisterOnRenderedHandler(
        [this](LWE::WebContainer*, const LWE::WebContainer::RenderResult&) {
            EXPECT_EQ(0u, m_pendingReads.load());
        });
    m_lwe->LoadData("<body style='margin:0;background:blue'>");
    ASSERT_TRUE(waitForPixel(42, 60, 0, 0, 255));
    EXPECT_GT(m_completedReads.load(), 0u);
    EXPECT_EQ(0u, m_pendingReads.load());
    EXPECT_EQ(0u, m_terminalSubmissions.load());
}

TEST_F(WebContainerGLReplayTest, DeferredCanvasResize)
{
    ASSERT_NO_FATAL_FAILURE(createView(true, {}, {}, FrameCommands::Deferred));
    m_lwe->LoadData(R"HTML(
        <body style="margin:0"><canvas width="96" height="96"></canvas>
        <script>
        const ctx = document.querySelector('canvas').getContext('2d');
        ctx.fillStyle = 'red';
        ctx.fillRect(0, 0, 96, 96);
        </script>)HTML");
    ASSERT_TRUE(waitForPixel(42, 20, 255, 0, 0));
    const auto completed = m_completedReads.load();
    m_lwe->ResizeTo(width - 1, height - 1);
    EXPECT_GT(m_completedReads.load(), completed);
    m_lwe->EvaluateJavaScript(
        "ctx.fillStyle = 'blue'; ctx.fillRect(0, 0, 96, 96)");
    EXPECT_TRUE(waitForPixel(42, 20, 0, 0, 255));
}

TEST_F(WebContainerGLReplayTest, OpaqueCoverSkipsHiddenTexture)
{
    ASSERT_NO_FATAL_FAILURE(createView(true));
    m_lwe->LoadData(R"HTML(<!doctype html>
        <style>
        body { margin:0; background:white }
        canvas, div { position:absolute; transform:translateZ(0) }
        canvas { left:40px; top:40px }
        div { left:30px; top:30px; width:100px; height:100px; background:blue }
        </style><canvas width="80" height="80"></canvas><div></div>
        <script>
        const ctx = document.querySelector('canvas').getContext('2d');
        ctx.fillStyle = 'red'; ctx.fillRect(0, 0, 80, 80);
        </script>)HTML");
    ASSERT_TRUE(waitForPixel(45, 45, 0, 0, 255));
    const auto coveredImports = m_lastPassImports.load();
    m_lwe->EvaluateJavaScript(
        "document.querySelector('div').style.opacity = '.5'");
    ASSERT_TRUE(waitForPixel(45, 45, 128, 0, 128, 2));
    EXPECT_GT(m_lastPassImports.load(), coveredImports);
    m_lwe->EvaluateJavaScript(
        "document.querySelector('div').style.cssText = 'left:70px'");
    EXPECT_TRUE(waitForPixel(45, 45, 255, 0, 0));
    EXPECT_TRUE(waitForPixel(90, 45, 0, 0, 255));
}

TEST_F(WebContainerGLReplayTest, ReplayMatchesDirectCompositing)
{
    std::vector<uint8_t> reference;
    for (bool recorded : { false, true }) {
        SCOPED_TRACE(recorded ? "replayed" : "direct");
        ASSERT_NO_FATAL_FAILURE(createView(recorded));
        m_lwe->LoadData(R"HTML(
            <style>
            * {margin:0} body {background:#fff}
            div {position:absolute;top:20px;width:60px;height:60px}
            #paint {left:20px;background:red;transform:translateZ(0)}
            #mask {left:100px;background:blue;mask-image:linear-gradient(to right,black 50%,transparent 50%)}
            #blur {left:180px;background:lime;filter:blur(3px) grayscale(1)}
            #clip {left:250px;background:black;opacity:.5;clip-path:circle(22px)}
            </style><div id=paint>Layer</div><div id=mask></div>
            <div id=blur></div><div id=clip></div>)HTML");
        ASSERT_TRUE(waitForPixel(42, 60, 255, 0, 0));
        EXPECT_TRUE(waitForPixel(2, 60, 0, 255, 0));
        EXPECT_TRUE(waitForPixel(115, 60, 0, 0, 255));
        EXPECT_TRUE(waitForPixel(145, 60, 255, 255, 255));
        EXPECT_TRUE(waitForPixel(210, 50, 182, 182, 182, 4));
        EXPECT_TRUE(waitForPixel(280, 50, 128, 128, 128, 3));
        EXPECT_TRUE(waitForPixel(251, 21, 255, 255, 255));
        m_lwe->EvaluateJavaScript(
            "document.querySelector('#paint').style.background='blue'");
        ASSERT_TRUE(waitForPixel(42, 60, 0, 0, 255));
        auto pixels = snapshot();
        if (recorded) {
            EXPECT_TRUE(reference == pixels);
            EXPECT_GT(m_imports.load(), 0u);
        } else {
            reference = std::move(pixels);
        }
        destroyView();
    }
}

TEST_F(WebContainerGLReplayTest, ReplayPreservesNestedClipScopes)
{
    ASSERT_NO_FATAL_FAILURE(createView(true));
    m_lwe->LoadData(R"HTML(
        <style>
        body { margin:0; background:white }
        #outer { position:absolute; left:20px; top:20px; width:120px;
                 height:120px; border-radius:40px; overflow:hidden }
        #outer div { position:absolute; left:0; top:0; width:120px;
                     height:120px; transform:translateZ(0) }
        #before { background:red }
        #outer #inner { left:60px; width:60px; border-radius:20px;
                            overflow:hidden }
        #inner div { background:lime }
        #outer #after { left:0; top:75px; width:30px; height:20px;
                        background:blue }
        </style>
        <div id=outer><div id=before></div><div id=inner><div></div></div>
        <div id=after></div></div>)HTML");
    ASSERT_TRUE(waitForPixel(115, 75, 0, 255, 0));
    EXPECT_TRUE(waitForPixel(45, 75, 255, 0, 0));
    EXPECT_TRUE(waitForPixel(40, 105, 0, 0, 255));
    EXPECT_TRUE(waitForPixel(22, 22, 255, 255, 255));
    EXPECT_TRUE(waitForPixel(138, 22, 255, 255, 255));
}

TEST_F(WebContainerGLReplayTest, ReplayModulatesAndClipsTransformedTarget)
{
    for (bool recorded : { false, true }) {
        SCOPED_TRACE(recorded ? "replayed" : "direct");
        auto moved = std::make_shared<std::atomic<bool>>(false);
        ASSERT_NO_FATAL_FAILURE(createView(recorded, {}, [moved](Target& t) {
            t.clipX = 20;
            t.clipY = 80;
            t.clipWidth = 180;
            t.clipHeight = 100;
            t.matrix[2] = *moved ? 100 : 55;
            t.matrix[5] = 90;
            t.color[0] = .5f;
            t.color[2] = .25f;
            t.opacity = .5f;
            t.preserveContents = false;
        }));
        m_lwe->LoadData("<body style='margin:0;background:#c08040'></body>");
        // The clip covers y=[60,160) in page coordinates. The part of
        // the clip before the translated page is cleared to transparent.
        ASSERT_TRUE(waitForPixel(80, 120, 48, 64, 8, 2, 128));
        EXPECT_TRUE(waitForPixel(40, 120, 0, 0, 0, 0, 0));
        EXPECT_TRUE(waitForPixel(80, 75, 0, 0, 0, 0, 0));
        EXPECT_TRUE(waitForPixel(210, 120, 0, 255, 0));
        EXPECT_TRUE(waitForPixel(80, 170, 0, 255, 0));

        *moved = true;
        m_lwe->EvaluateJavaScript("document.body.style.background='#4080c0'");
        ASSERT_TRUE(waitForPixel(135, 120, 16, 64, 24, 2, 128));
        EXPECT_TRUE(waitForPixel(80, 120, 0, 0, 0, 0, 0));
        destroyView();
    }
}

TEST_F(WebContainerGLReplayTest, ReplaySamplesConsumerTexture)
{
    ASSERT_TRUE(makeCurrent(m_consumer, m_consumerSurface));
    GLuint replacement = 0;
    glGenTextures(1, &replacement);
    glBindTexture(GL_TEXTURE_2D, replacement);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    const uint8_t texel[] = { 219, 34, 219, 255 };
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 texel);
    ASSERT_TRUE(clearCurrent());
    ASSERT_NO_FATAL_FAILURE(
        createView(true, [replacement](unsigned, uintptr_t) {
            return [replacement] { return replacement; };
        }));
    m_lwe->LoadData(R"HTML(
        <body style="margin:0"><canvas width="96" height="96"></canvas>
        <script>const ctx=document.querySelector('canvas').getContext('2d');
        ctx.fillStyle='red';ctx.fillRect(0,0,96,96);</script>)HTML");
    ASSERT_TRUE(waitForPixel(42, 60, 219, 34, 219));
    EXPECT_TRUE(waitForPixel(2, 60, 0, 255, 0));
    EXPECT_GT(m_imports.load(), 0u);
}

#if defined(STARFISH_USE_FFMPEG_MEDIAPLAYER)
TEST_F(WebContainerGLReplayTest, ReplayDecodedVideoFrames)
{
    ASSERT_NO_FATAL_FAILURE(createView(true));
    m_lwe->LoadData(
        "<body style='margin:0;background:#182838'>"
        "<video id='movie' muted loop "
        "style='width:160px;height:120px'></video>");
    ASSERT_TRUE(waitForPixel(220, 160, 24, 40, 56));

    // Both fixtures contain moving video. Their centers stay red (VP8) or
    // green (H.264), so the sample does not depend on decoder scheduling.
    struct Video {
        const char* file;
        const char* type;
        int red, green;
    };
    const Video videos[] = {
        { "tests/assertion/media/resources/test-v-128k-320x240-24fps-8kfr.webm",
          "video/webm", 255, 0 },
        { "tests/assertion/media/resources/test-v-128k-640x480-30fps-10kfr.mp4",
          "video/mp4", 0, 255 }
    };
    for (const auto& video : videos) {
        SCOPED_TRACE(video.file);
        gchar* bytes = nullptr;
        gsize length;
        ASSERT_TRUE(g_file_get_contents(video.file, &bytes, &length, nullptr));
        gchar* encoded =
            g_base64_encode(reinterpret_cast<const guchar*>(bytes), length);
        g_free(bytes);
        auto script = std::string("movie.src='data:") + video.type +
                      ";base64," + encoded + "';movie.muted=true;movie.play()";
        g_free(encoded);
        const unsigned previousImports = m_imports.load();
        m_lwe->EvaluateJavaScript(script);
        ASSERT_TRUE(waitForPixel(80, 60, video.red, video.green, 0, 18));
        ASSERT_TRUE(runUntil([&] {
            return m_lwe->EvaluateJavaScript("movie.currentTime > 0.1") ==
                   "true";
        }));
        EXPECT_GT(m_imports.load(), previousImports);
        EXPECT_TRUE(waitForPixel(220, 160, 24, 40, 56));
    }
}
#endif

TEST_F(WebContainerGLReplayTest, ReplayImportedImagesInUnsharedContext)
{
    // The consumer and producer have separate object namespaces. EGLImages
    // carry the host target in one direction and each painted layer in the
    // other.
    auto createImage = reinterpret_cast<PFNEGLCREATEIMAGEKHRPROC>(
        eglGetProcAddress("eglCreateImageKHR"));
    auto destroyImage = reinterpret_cast<PFNEGLDESTROYIMAGEKHRPROC>(
        eglGetProcAddress("eglDestroyImageKHR"));
    auto bindImage = reinterpret_cast<PFNGLEGLIMAGETARGETTEXTURE2DOESPROC>(
        eglGetProcAddress("glEGLImageTargetTexture2DOES"));
    const char* extensions = eglQueryString(m_display, EGL_EXTENSIONS);
    if (!strstr(extensions, "EGL_KHR_gl_texture_2D_image") || !createImage ||
        !destroyImage || !bindImage) {
        GTEST_SKIP() << "EGL texture image import unavailable";
    }
    auto exportImage = [this, createImage, destroyImage](GLuint name) {
        const EGLint attributes[] = { EGL_IMAGE_PRESERVED_KHR, EGL_TRUE,
                                      EGL_NONE };
        EGLImageKHR image = createImage(
            m_display, m_producer, EGL_GL_TEXTURE_2D_KHR,
            reinterpret_cast<EGLClientBuffer>(static_cast<uintptr_t>(name)),
            attributes);
        EXPECT_NE(EGL_NO_IMAGE_KHR, image);
        return std::shared_ptr<void>(
            image, [this, destroyImage](EGLImageKHR handle) {
                if (handle) {
                    EXPECT_TRUE(destroyImage(m_display, handle));
                }
            });
    };
    auto importImage = [bindImage](EGLImageKHR image) {
        GLuint name = 0;
        glGenTextures(1, &name);
        glBindTexture(GL_TEXTURE_2D, name);
        bindImage(GL_TEXTURE_2D, image);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        EXPECT_EQ(static_cast<GLenum>(GL_NO_ERROR), glGetError());
        return name;
    };
    ASSERT_TRUE(makeCurrent(m_producer, m_producerSurface));
    auto targetImage = exportImage(m_targetTexture);
    ASSERT_TRUE(targetImage);
    ASSERT_TRUE(eglDestroyContext(m_display, m_consumer));
    m_consumer = createContext(EGL_NO_CONTEXT);
    ASSERT_TRUE(makeCurrent(m_consumer, m_consumerSurface));
    ASSERT_NO_FATAL_FAILURE(
        attachTarget(m_consumerFramebuffer, importImage(targetImage.get())));
    ASSERT_TRUE(clearCurrent());
    auto prepare = [this, exportImage, importImage](unsigned name,
                                                    uintptr_t nativeImage) {
        EXPECT_EQ(0u, nativeImage);
        auto image = exportImage(name);
        return [this, image, importImage] {
            if (!image)
                return 0u;
            GLuint imported = importImage(image.get());
            m_frameTextures.push_back(imported);
            return imported;
        };
    };
    for (FrameCommands commands :
         { FrameCommands::None, FrameCommands::Cached }) {
        SCOPED_TRACE(commands == FrameCommands::Cached ? "cached"
                                                       : "transient");
        ASSERT_NO_FATAL_FAILURE(createView(true, prepare, {}, commands));
        m_lwe->LoadData(R"HTML(
            <body style="margin:0"><canvas width="96" height="96"></canvas>
            <script>const ctx=document.querySelector('canvas').getContext('2d');
            function fill(c) { ctx.fillStyle=c;ctx.fillRect(0,0,96,96); }
            fill('#dd2211');</script>)HTML");
        ASSERT_TRUE(waitForPixel(42, 60, 221, 34, 17));
        m_lwe->EvaluateJavaScript("fill('#1122dd')");
        ASSERT_TRUE(waitForPixel(42, 60, 17, 34, 221));
        m_lwe->EvaluateJavaScript("fill('#22bb22')");
        EXPECT_TRUE(waitForPixel(42, 60, 34, 187, 34));
        EXPECT_TRUE(waitForPixel(2, 60, 0, 255, 0));
        EXPECT_GT(m_imports.load(), 0u);
        destroyView();
    }
}

#if defined(STARFISH_ENABLE_WEBGL)
TEST_F(WebContainerGLReplayTest, DeferredWebGLBindsBeforeAnimationFrame)
{
    ASSERT_NO_FATAL_FAILURE(createView(true, {}, {}, FrameCommands::Deferred));
    m_lwe->LoadData(R"HTML(
        <body style="margin:0"><canvas width="96" height="96"></canvas>
        <script>
        const gl = document.querySelector('canvas').getContext('webgl',
            {antialias:false, preserveDrawingBuffer:true});
        function paint(r, b) {
            gl.clearColor(r, 0, b, 1);
            gl.clear(gl.COLOR_BUFFER_BIT);
        }
        paint(1, 0);
        </script>)HTML");
    ASSERT_TRUE(waitForPixel(42, 20, 255, 0, 0));
    m_lwe->EvaluateJavaScript("requestAnimationFrame(() => paint(0, 1))");
    EXPECT_TRUE(waitForPixel(42, 20, 0, 0, 255));
}

TEST_F(WebContainerGLReplayTest, DeferredWebGLCanvasesChangeTogether)
{
    ASSERT_NO_FATAL_FAILURE(createView(true, {}, {}, FrameCommands::Deferred));
    m_lwe->LoadData(R"HTML(
        <body style="margin:0"><canvas width="96" height="96"></canvas><canvas
            width="96" height="96"></canvas>
        <script>
        const contexts = Array.from(document.querySelectorAll('canvas'),
            c => c.getContext('webgl', {alpha:false, antialias:false}));
        function paint(red) {
            for (const gl of contexts) {
                gl.clearColor(red, 0, 1-red, 1);
                gl.clear(gl.COLOR_BUFFER_BIT);
            }
        }
        paint(1);
        </script>)HTML");
    ASSERT_TRUE(waitForPixel(42, 20, 255, 0, 0));
    for (int i = 0; i < 8; ++i) {
        const int red = i % 2;
        m_lwe->EvaluateJavaScript(
            red ? "requestAnimationFrame(() => paint(1))"
                : "requestAnimationFrame(() => paint(0))");
        ASSERT_TRUE(waitForPixel(42, 20, 255 * red, 0, 255 * (1 - red)));
        const auto pixels = snapshot();
        const auto left = 4 * ((height - 1 - 20) * width + 42);
        const auto right = left + 4 * 96;
        EXPECT_EQ(pixels[left], pixels[right]);
        EXPECT_EQ(pixels[left + 2], pixels[right + 2]);
    }
}

TEST_F(WebContainerGLReplayTest, ReplayUpdatedWebGLCanvas)
{
    ASSERT_NO_FATAL_FAILURE(createView(true));
    m_lwe->LoadData(R"HTML(
        <body style="margin:0;background:#abc"><canvas width="96" height="96"></canvas>
        <script>
        const gl = document.querySelector('canvas').getContext('webgl',
            {antialias:false, preserveDrawingBuffer:true});
        function paint(red, blue) {
            gl.disable(gl.SCISSOR_TEST);
            gl.clearColor(red, 0, blue, 1);
            gl.clear(gl.COLOR_BUFFER_BIT);
            gl.enable(gl.SCISSOR_TEST);
            gl.scissor(0,0,96,32);
            gl.clearColor(1,1,0,1);
            gl.clear(gl.COLOR_BUFFER_BIT);
        }
        paint(1, 0);
        </script>)HTML");
    ASSERT_TRUE(waitForPixel(42, 20, 255, 0, 0));
    EXPECT_TRUE(waitForPixel(42, 80, 255, 255, 0));
    EXPECT_TRUE(waitForPixel(150, 120, 170, 187, 204));
    m_lwe->EvaluateJavaScript("paint(0,1)");
    ASSERT_TRUE(waitForPixel(42, 20, 0, 0, 255));
    EXPECT_TRUE(waitForPixel(42, 80, 255, 255, 0));
    EXPECT_TRUE(waitForPixel(2, 20, 0, 255, 0));
    EXPECT_GT(m_imports.load(), 0u);
}
#endif
#endif

#if defined(STARFISH_SHELL_X11) || defined(STARFISH_SHELL_X11_WEBCONTAINER)
TEST_F(WebContainerGLReplayTest, ReplayAlongsideSoftwareView)
{
    ASSERT_NO_FATAL_FAILURE(createView(true));
    m_lwe->LoadData("<body style='background:red'></body>");
    ASSERT_TRUE(waitForPixel(80, 80, 255, 0, 0));

    std::vector<uint32_t> pixels(320 * 240);
    std::atomic<uint32_t> center{ 0 };
    auto destroy = [](LWE::WebContainer* view) { view->Destroy(); };
    std::unique_ptr<LWE::WebContainer, decltype(destroy)> software(
        LWE::WebContainer::CreateSoftwareWithRecordedCommands(
            args(),
            [&](LWE::WebContainer*,
                LWE::WebContainer::SoftwareRenderTarget& target) {
                target = { pixels.data(), 320 * sizeof(uint32_t), 320, 240 };
                return true;
            },
            [&](LWE::WebContainer*, bool painted) {
                if (painted) {
                    center = pixels[120 * 320 + 160];
                }
            },
            [](const std::function<void()>& replay) {
                std::thread consumer(replay);
                consumer.join();
            }),
        destroy);
    ASSERT_TRUE(software);
    software->LoadData("<body style='background:lime'></body>");
    ASSERT_TRUE(runUntil([&] { return center == 0xff00ff00u; }));
    m_lwe->EvaluateJavaScript("document.body.style.background='blue'");
    ASSERT_TRUE(waitForPixel(80, 80, 0, 0, 255));

    destroyView();
    ASSERT_NO_FATAL_FAILURE(createView(true));
    m_lwe->LoadData("<body style='background:yellow'></body>");
    ASSERT_TRUE(waitForPixel(80, 80, 255, 255, 0));
    software->EvaluateJavaScript("document.body.style.background='magenta'");
    ASSERT_TRUE(runUntil([&] { return center == 0xffff00ffu; }));
}
#endif

#if !defined(SHELL_HOST_HEADLESS_WEBCONTAINER)
TEST_F(WebContainerVariantTest, ReplaySoftwareOnConsumerThread)
{
    // A non-tight stride exposes writes outside the view, including the last
    // row. Snapshots are published only after the target has been released.
    struct Frame {
        static size_t stride()
        {
            return 327;
        }
        std::vector<uint32_t> pixels =
            std::vector<uint32_t>(stride() * 241, 0xdecafbad);
        std::shared_ptr<std::vector<uint32_t>> presented;
        std::thread::id producer;
        bool acquired = false;
        bool replayed = false;
        bool notified = false;
        unsigned partialUpdates = 0;
    };

    const char* html = R"HTML(
      <!DOCTYPE html><style>
      * {margin:0} body {background:white}
      #patch {position:absolute;left:12px;top:14px;width:20px;height:16px;background:red}
      #tile {position:absolute;left:44px;top:10px;width:45px;height:40px;overflow:hidden}
      #tile div {width:60px;height:50px;border-radius:12px;opacity:.75;
                 background:linear-gradient(90deg, blue, lime);transform:rotate(12deg)}
      #photo {position:absolute;left:12px;top:60px;width:15px;height:14px}
      canvas {position:absolute;left:44px;top:58px}
      #label {position:absolute;left:94px;top:12px;font:14px sans-serif;
              color:#432; text-shadow:1px 1px 1px #888}
      #mark {position:absolute;left:0;top:0;width:5px;height:5px;background:#aa1133}
      </style>
      <div id="patch"></div><div id="tile"><div></div></div>
      <img id="photo" src="data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGMwTJ0IAAHyASiROhZkAAAAAElFTkSuQmCC">
      <canvas width="32" height="23"></canvas><div id="label">Replay</div><div id="mark"></div>
      <script>
        const ctx = document.querySelector('canvas').getContext('2d');
        ctx.fillStyle = '#3a65bd'; ctx.fillRect(0, 0, 32, 23);
        ctx.clearRect(12, 8, 8, 5);
      </script>)HTML";
    const char* change =
        "document.getElementById('patch').style.background='#62c271';"
        "document.getElementById('mark').style.background='#2244bb';";
    for (unsigned dpr : { 1u, 2u }) {
        SCOPED_TRACE(dpr);
        std::vector<std::shared_ptr<std::vector<uint32_t>>> direct;
        for (bool record : { false, true }) {
            SCOPED_TRACE(record);
            auto frame = std::make_shared<Frame>();
            auto acquire =
                [frame](LWE::WebContainer*,
                        LWE::WebContainer::SoftwareRenderTarget& target) {
                    EXPECT_FALSE(frame->acquired);
                    frame->producer = std::this_thread::get_id();
                    frame->acquired = true;
                    frame->notified = frame->replayed = false;
                    target = { frame->pixels.data(),
                               Frame::stride() * sizeof(uint32_t), 320, 240 };
                    return true;
                };
            auto release = [frame, record](LWE::WebContainer*, bool painted) {
                EXPECT_TRUE(frame->acquired);
                EXPECT_EQ(frame->producer, std::this_thread::get_id());
                if (painted) {
                    EXPECT_EQ(record, frame->replayed);
                    if (frame->notified) {
                        std::atomic_store(
                            &frame->presented,
                            std::make_shared<std::vector<uint32_t>>(
                                frame->pixels));
                    }
                } else {
                    EXPECT_FALSE(frame->notified);
                    EXPECT_FALSE(frame->replayed);
                }
                frame->acquired = false;
            };
            auto viewArgs = args();
            viewArgs.devicePixelRatio = dpr;
            if (record) {
                m_lwe = LWE::WebContainer::CreateSoftwareWithRecordedCommands(
                    viewArgs, acquire, release,
                    [frame](const std::function<void()>& replay) {
                        EXPECT_EQ(frame->producer, std::this_thread::get_id());
                        EXPECT_TRUE(frame->acquired);
                        EXPECT_FALSE(frame->notified);
                        std::thread consumer([&] {
                            EXPECT_NE(frame->producer,
                                      std::this_thread::get_id());
                            replay();
                        });
                        consumer.join();
                        frame->replayed = true;
                    });
            } else {
                m_lwe = LWE::WebContainer::CreateSoftwareWithRenderTarget(
                    viewArgs, acquire, release);
            }
            ASSERT_TRUE(m_lwe);
            m_lwe->RegisterOnRenderedHandler(
                [frame, record](LWE::WebContainer*,
                                const LWE::WebContainer::RenderResult& r) {
                    EXPECT_TRUE(frame->acquired);
                    EXPECT_EQ(record, frame->replayed);
                    EXPECT_EQ(frame->producer, std::this_thread::get_id());
                    EXPECT_EQ(frame->pixels.data(), r.updatedBufferAddress);
                    frame->notified = true;
                    if (r.updatedWidth > 0 && r.updatedWidth < 320) {
                        ++frame->partialUpdates;
                    }
                });
            auto settings = m_lwe->GetSettings();
            settings.SetBaseBackgroundColor(0, 0, 0, 0);
            m_lwe->SetSettings(settings);
            std::shared_ptr<std::vector<uint32_t>> image;
            auto waitForMarker = [&](uint32_t color) {
                return runUntil([&] {
                    image = std::atomic_load(&frame->presented);
                    return image && (*image)[Frame::stride() + 1] == color;
                });
            };
            // No composited content: a local invalidation repaints a small
            // damage rect into the same padded buffer.
            m_lwe->LoadData(
                "<!doctype html><style>*{margin:0}body{background:#eee}"
                "b{position:absolute;z-index:1;left:0;top:0;width:10px;"
                "height:10px;background:#123456}</style><b></b>");
            ASSERT_TRUE(waitForMarker(0xff123456));
            m_lwe->EvaluateJavaScript(
                "document.querySelector('b').style.background='#784512'");
            ASSERT_TRUE(waitForMarker(0xff784512));
            EXPECT_EQ(0xffeeeeeeu, (*image)[200 * Frame::stride() + 200]);
            m_lwe->LoadData(html);
            unsigned stage = 0;
            for (uint32_t marker :
                 { 0xffaa1133u, 0xff2244bbu, 0xff00aaaau, 0xffde2317u }) {
                SCOPED_TRACE(stage);
                if (stage == 1) {
                    m_lwe->EvaluateJavaScript(change);
                } else if (stage == 2) {
                    m_lwe->EvaluateJavaScript(
                        "document.getElementById('tile').style.transform='"
                        "translateZ(0)';"
                        "document.getElementById('label').style.filter='blur("
                        "1px)';"
                        "document.getElementById('mark').style.background='#"
                        "00aaaa';");
                } else if (stage == 3) {
                    m_lwe->EvaluateJavaScript(
                        "document.body.style.background='transparent';"
                        "document.getElementById('tile').style.maskImage="
                        "'linear-gradient(to right, black 45%, transparent "
                        "55%)';"
                        "document.getElementById('mark').style.background='#"
                        "de2317';");
                }
                // Decoding the data URL can finish one frame after layout.
                ASSERT_TRUE(runUntil([&] {
                    image = std::atomic_load(&frame->presented);
                    return image && (*image)[Frame::stride() + 1] == marker &&
                           (*image)[65 * dpr * Frame::stride() + 18 * dpr] ==
                               0xff316591u;
                }));
                auto pixel = [&](unsigned x, unsigned y) {
                    return (*image)[y * dpr * Frame::stride() + x * dpr];
                };
                EXPECT_EQ(stage ? 0xff62c271u : 0xffff0000u, pixel(20, 20));
                EXPECT_EQ(0xff316591u, pixel(18, 65));
                EXPECT_EQ(0xff3a65bdu, pixel(46, 60));
                EXPECT_EQ(stage == 3 ? 0u : 0xffffffffu, pixel(80, 95));
                for (size_t y = 0; y < 241; ++y) {
                    const size_t start = (y == 240 ? 0 : 320);
                    for (size_t x = start; x < Frame::stride(); ++x) {
                        ASSERT_EQ(0xdecafbadu,
                                  (*image)[y * Frame::stride() + x]);
                    }
                }
                if (record) {
                    EXPECT_EQ(*direct[stage], *image);
                } else {
                    direct.push_back(image);
                }
                ++stage;
            }
            m_lwe->Destroy();
            m_lwe = nullptr;
            EXPECT_FALSE(frame->acquired);
            EXPECT_GT(frame->partialUpdates, 0u);
        }
    }
}

TEST_F(WebContainerVariantTest, ReplaySoftwareTargetAvailability)
{
    enum class Status { Unavailable, ShortStride, UnalignedStride, Ready };
    struct Host {
        std::vector<uint32_t> pixels =
            std::vector<uint32_t>(320 * 240, 0xdecafbad);
        std::atomic<Status> status{ Status::Unavailable };
        Status acquiredStatus = Status::Unavailable;
        std::atomic<unsigned> declined{ 0 }, skipped{ 0 }, submitted{ 0 };
        unsigned acquired = 0, released = 0;
        std::atomic<uint32_t> center{ 0 };
    };
    auto host = std::make_shared<Host>();
    m_lwe = LWE::WebContainer::CreateSoftwareWithRecordedCommands(
        args(),
        [host](LWE::WebContainer*,
               LWE::WebContainer::SoftwareRenderTarget& target) {
            host->acquiredStatus = host->status.load();
            if (host->acquiredStatus == Status::Unavailable) {
                ++host->declined;
                return false;
            }
            size_t stride = 320 * sizeof(uint32_t);
            if (host->acquiredStatus == Status::ShortStride) {
                stride -= sizeof(uint32_t);
            } else if (host->acquiredStatus == Status::UnalignedStride) {
                ++stride;
            }
            target = { host->pixels.data(), stride, 320, 240 };
            ++host->acquired;
            return true;
        },
        [host](LWE::WebContainer*, bool painted) {
            ++host->released;
            if (host->acquiredStatus != Status::Ready) {
                EXPECT_FALSE(painted);
                ++host->skipped;
            } else if (painted) {
                host->center = host->pixels[120 * 320 + 160];
            }
        },
        [host](const std::function<void()>& replay) {
            EXPECT_EQ(Status::Ready, host->acquiredStatus);
            std::thread consumer(replay);
            consumer.join();
            ++host->submitted;
        });
    ASSERT_TRUE(m_lwe);
    m_lwe->LoadData("<body style='background:red'></body>");
    ASSERT_TRUE(runUntil([&] { return host->declined > 0; }));
    for (Status status : { Status::ShortStride, Status::UnalignedStride }) {
        auto previous = host->skipped.load();
        host->status = status;
        m_lwe->LoadData("<body style='background:blue'></body>");
        ASSERT_TRUE(runUntil([&] { return host->skipped > previous; }));
    }
    EXPECT_EQ(0u, host->submitted.load());
    EXPECT_EQ(0xdecafbadu, host->pixels.front());
    host->status = Status::Ready;
    m_lwe->LoadData("<body style='background:lime'></body>");
    ASSERT_TRUE(runUntil([&] { return host->center == 0xff00ff00u; }));
    m_lwe->Destroy();
    m_lwe = nullptr;
    EXPECT_EQ(host->acquired, host->released);
    EXPECT_GT(host->submitted.load(), 0u);
}
#endif

// A headless shell has no GL to render into the target.
#if !defined(SHELL_HOST_HEADLESS_WEBCONTAINER)
TEST_F(WebContainerVariantTest, GLRenderTarget)
{
    int acquired = 0, released = 0;
    m_lwe = LWE::WebContainer::CreateGLWithRenderTarget(
        args(), getRendererConfig(m_window),
        [&](LWE::WebContainer*, LWE::WebContainer::GLRenderTarget& t) {
            t = LWE::WebContainer::GLRenderTarget{};
            t.width = 320;
            t.height = 240;
            t.clipWidth = 320;
            t.clipHeight = 240;
            t.matrix[0] = t.matrix[4] = t.matrix[8] = 1;
            t.opacity = 1;
            t.color[0] = t.color[1] = t.color[2] = 1;
            t.framebuffer = 0;
            acquired++;
            return true;
        },
        [&](LWE::WebContainer*, bool) { released++; });
    ASSERT_TRUE(m_lwe);
    loadGreen();
    EXPECT_TRUE(runUntil([&] { return released > 0; }));
    EXPECT_EQ(acquired, released);
}
#endif

TEST_F(WebContainerVariantTest, GLPlatformImage)
{
    // Without a platform image backend the prepared image maps to nothing,
    // so this only has to create, load and tear down cleanly.
    m_lwe = LWE::WebContainer::CreateGLWithPlatformImage(
        args(), getRendererConfig(m_window),
        []() { return LWE::WebContainer::ExternalImageInfo{ nullptr }; },
        [](LWE::WebContainer*, bool) {});
    ASSERT_TRUE(m_lwe);
    loadGreen();
}

} // namespace StarfishShell
