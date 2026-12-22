/*
 * Copyright (c) 2024-present Samsung Electronics Co., Ltd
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

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <mutex>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <vector>

namespace StarfishShell {

LWE::WebContainer::WebContainerArguments getWebContainerArgs()
{
    LWE::WebContainer::WebContainerArguments args{
        .width = 800,
        .height = 600,
        .devicePixelRatio = 1,
        .defaultFontName = "serif",
        .locale = "ko-KR",
        .timezoneID = "Asia/Seoul",
    };
    return args;
}

LWE::WebContainer::RendererGLConfiguration getRendererConfig(Window* window)
{
    LWE::WebContainer::RendererGLConfiguration config;
    config.onMakeCurrent = [window](LWE::WebContainer* wc) {
        if (!window->renderer()) {
            return;
        }
        window->renderer()->makeCurrent();
    };
    config.onSwapBuffers = [window](LWE::WebContainer* wc, bool mayNeedsSync) {
        if (!window->renderer()) {
            return;
        }
        window->renderer()->swapBuffers();
    };
    config.onCreateSharedContext =
        [window](LWE::WebContainer* wc) -> uintptr_t {
        if (!window->renderer()) {
            return 0;
        }
        return window->renderer()->createSharedContext();
    };
    config.onDestroyContext = [window](LWE::WebContainer* wc,
                                       uintptr_t context) -> bool {
        if (!window->renderer()) {
            return false;
        }
        return window->renderer()->destroyContext(context);
    };
    config.onClearCurrentContext = [window](LWE::WebContainer* wc) -> bool {
        if (!window->renderer()) {
            return false;
        }
        return window->renderer()->clearCurrentContext();
    };
    config.onMakeCurrentWithContext = [window](LWE::WebContainer* wc,
                                               uintptr_t context) -> bool {
        if (!window->renderer()) {
            return false;
        }
        return window->renderer()->makeCurrentWithContext(context);
    };
    config.onGetProcAddress = [window](LWE::WebContainer* wc,
                                       const char* name) -> void* {
        if (!window->renderer()) {
            return nullptr;
        }
        return window->renderer()->getProcAddress(name);
    };
    config.onIsSupportedExtension = [window](LWE::WebContainer* wc,
                                             const char* extension) -> bool {
        if (!window->renderer()) {
            return false;
        }
        return window->renderer()->isSupportedExtension(extension);
    };

    return config;
}

class WebContainerCreationTest : public ::testing::Test {
public:
    WebContainerCreationTest() = default;

protected:
    void SetUp() override
    {
        LWE::LWE::Initialize("/tmp/starfish_storage/");
        m_window = Window::create();
        m_window->setInitHint(HINT_VISIBLE, 0);
        m_window->init("Starfish", 800, 600);
    }

    void TearDown()
    {
        if (m_lwe) {
            m_lwe->Destroy();
            m_lwe = nullptr;
        }

        if (m_window) {
            delete m_window;
            m_window = nullptr;
        }
        LWE::LWE::Finalize();
    }

    Window* m_window = nullptr;
    LWE::WebContainer* m_lwe = nullptr;
};

TEST_F(WebContainerCreationTest, CreateGL)
{
    LWE::WebContainer::WebContainerArguments args = getWebContainerArgs();
    LWE::WebContainer::RendererGLConfiguration config =
        getRendererConfig(m_window);

    m_lwe = LWE::WebContainer::CreateGL(args, config);
    EXPECT_TRUE(m_lwe != nullptr);
}

#if defined(__linux__) && !defined(STARFISH_HEADLESS)
// The font files this process has mapped; FreeType maps the file of each
// face it opens.
static size_t countMappedFontFiles()
{
    size_t count = 0;
    std::ifstream maps("/proc/self/maps");
    std::string line;
    while (std::getline(maps, line)) {
        for (const char* suffix : { ".ttf", ".otf", ".ttc" }) {
            size_t length = strlen(suffix);
            if (line.size() >= length &&
                !line.compare(line.size() - length, length, suffix)) {
                count++;
                break;
            }
        }
    }
    return count;
}

// A view opens no face of its own for a system font file another view of
// the thread has open, and a closed view leaves none behind: the second
// view below draws the same text with the faces of the first.
TEST_F(WebContainerCreationTest, ViewsShareSystemFontFaces)
{
    const char* page =
        "<p style='font-family: serif'>serif <b>bold</b></p>"
        "<p style='font-family: sans-serif'>sans <i>it</i></p>"
        "<p style='font-family: monospace'>mono</p>";
    m_lwe = LWE::WebContainer::CreateGL(getWebContainerArgs(),
                                        getRendererConfig(m_window));
    ASSERT_TRUE(m_lwe);
    m_lwe->LoadData(page);
    m_window->appLoop()->start(1);
    size_t withOneView = countMappedFontFiles();
    ASSERT_GT(withOneView, 0u);

    LWE::WebContainer* second = LWE::WebContainer::CreateGL(
        getWebContainerArgs(), getRendererConfig(m_window));
    ASSERT_TRUE(second);
    second->LoadData(page);
    m_window->appLoop()->start(1);
    EXPECT_EQ(withOneView, countMappedFontFiles());

    m_lwe->Destroy();
    m_lwe = second;
    m_window->appLoop()->start(1);
    EXPECT_EQ(withOneView, countMappedFontFiles());
}

// The faces outlive the last view: the next view draws with them instead
// of opening the files again.
TEST_F(WebContainerCreationTest, SystemFontFacesOutliveTheLastView)
{
    const char* page = "<p style='font-family: serif'>serif <b>bold</b></p>";
    size_t withFirstView = 0;
    for (int round = 0; round < 3; round++) {
        LWE::WebContainer* view = LWE::WebContainer::CreateGL(
            getWebContainerArgs(), getRendererConfig(m_window));
        ASSERT_TRUE(view);
        view->LoadData(page);
        m_window->appLoop()->start(1);
        if (round == 0) {
            withFirstView = countMappedFontFiles();
            ASSERT_GT(withFirstView, 0u);
        }
        EXPECT_EQ(withFirstView, countMappedFontFiles());
        view->Destroy();
        m_window->appLoop()->start(1);
    }
}
#endif

#if defined(STARFISH_ENABLE_WEBGL)
TEST_F(WebContainerCreationTest, WebGLAfterRecreatingContainer)
{
    const char* draw = R"JS(
        (() => {
            const canvas = document.querySelector('canvas');
            const gl = canvas.getContext('webgl', { antialias: false });
            if (!gl)
                return false;
            for (let i = 0; i < 8; ++i)
                canvas.width = 64 + i;
            gl.clearColor(0, 1, 0, 1);
            gl.clear(gl.COLOR_BUFFER_BIT);
            const pixel = new Uint8Array(4);
            gl.readPixels(0, 0, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, pixel);
            return pixel[0] === 0 && pixel[1] === 255 &&
                   pixel[2] === 0 && pixel[3] === 255;
        })()
    )JS";

    for (int i = 0; i < 2; ++i) {
        SCOPED_TRACE(i);
        m_lwe = LWE::WebContainer::CreateGL(getWebContainerArgs(),
                                            getRendererConfig(m_window));
        ASSERT_TRUE(m_lwe);
        m_lwe->LoadData("<canvas></canvas>");
        if (i == 1) {
            // Collect the first view's old surfaces after its native GL
            // context is gone, with the second view already alive.
            auto settings = m_lwe->GetSettings();
            settings.SetIdleModeJob(LWE::IdleModeJob::ForceGC);
            settings.SetIdleModeCheckIntervalInMS(25);
            m_lwe->SetSettings(settings);
        }
        m_window->appLoop()->start(1);
        ASSERT_EQ("true", m_lwe->EvaluateJavaScript(draw));
        if (i == 0) {
            m_lwe->StopLoading();
            m_lwe->Destroy();
            m_lwe = nullptr;
            delete m_window;
            m_window = Window::create();
            m_window->setInitHint(HINT_VISIBLE, 0);
            m_window->init("Starfish", 800, 600);
        }
    }
}

// Tearing one window down must leave the GL of a view on another window
// usable; they share the process' default EGL display.
TEST_F(WebContainerCreationTest, WebGLSurvivesAnotherWindowTeardown)
{
    // Draws red, then green, and reads each back: first on the context the
    // previous call left current, then on a new one.
    static const char* draw = R"JS(
        (function() {
            function drawsBothColors(gl) {
                const pixel = new Uint8Array(4);
                for (const [r, g] of [[1, 0], [0, 1]]) {
                    gl.clearColor(r, g, 0, 1);
                    gl.clear(gl.COLOR_BUFFER_BIT);
                    gl.readPixels(0, 0, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE,
                                  pixel);
                    if (pixel[0] !== r * 255 || pixel[1] !== g * 255 ||
                        pixel[2] !== 0 || pixel[3] !== 255)
                        return false;
                }
                return true;
            }
            function create() {
                return document.createElement('canvas').getContext(
                    'webgl', { antialias: false });
            }
            // The context drawn last is reused by the next call, before
            // anything else binds one.
            const kept = window.keptGL;
            if (kept && !drawsBothColors(kept))
                return false;
            const fresh = create();
            window.keptGL = fresh;
            return !!fresh && drawsBothColors(fresh);
        })()
    )JS";

    Window* otherWindow = Window::create();
    otherWindow->setInitHint(HINT_VISIBLE, 0);
    otherWindow->init("Starfish", 800, 600);
    LWE::WebContainer* other = LWE::WebContainer::CreateGL(
        getWebContainerArgs(), getRendererConfig(otherWindow));
    ASSERT_TRUE(other);
    other->LoadData("<p>other</p>");

    m_lwe = LWE::WebContainer::CreateGL(getWebContainerArgs(),
                                        getRendererConfig(m_window));
    ASSERT_TRUE(m_lwe);
    m_lwe->LoadData("<p>survivor</p>");
    m_window->appLoop()->start(1);
    EXPECT_EQ("true", other->EvaluateJavaScript(draw));
    EXPECT_EQ("true", m_lwe->EvaluateJavaScript(draw));

    other->StopLoading();
    other->Destroy();
    // The survivor binds its own context between the two teardown steps.
    EXPECT_EQ("true", m_lwe->EvaluateJavaScript(draw));
    delete otherWindow;

    m_window->appLoop()->start(1);
    EXPECT_EQ("true", m_lwe->EvaluateJavaScript(draw));
}

static void alternateWebGLBetweenViewsInThreadMode()
{
    // Each view fills a framebuffer of its own with its own colour, and on
    // the next call expects to read that colour back from the context it
    // kept. Landing on the other view's context reads the other colour.
    static const char* draw = R"JS(
        (function() {
            let gl = window.keptGL;
            if (gl) {
                const pixel = new Uint8Array(4);
                gl.readPixels(0, 0, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, pixel);
                for (let i = 0; i < 3; i++) {
                    if (pixel[i] !== window.viewColor[i] * 255)
                        return false;
                }
            } else {
                gl = window.keptGL = document.createElement('canvas')
                    .getContext('webgl', { antialias: false });
                if (!gl)
                    return false;
                const texture = gl.createTexture();
                gl.bindTexture(gl.TEXTURE_2D, texture);
                gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 1, 1, 0, gl.RGBA,
                              gl.UNSIGNED_BYTE, null);
                gl.bindFramebuffer(gl.FRAMEBUFFER, gl.createFramebuffer());
                gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0,
                                        gl.TEXTURE_2D, texture, 0);
            }
            gl.clearColor(...window.viewColor, 1);
            gl.clear(gl.COLOR_BUFFER_BIT);
            return gl.getError() === gl.NO_ERROR;
        })()
    )JS";
    static const char* colors[2] = { "window.viewColor = [1, 0, 0]",
                                     "window.viewColor = [0, 1, 0]" };

    LWE::LWE::Initialize("/tmp/starfish_storage/",
                         LWE::InitializeOption::PreferSeparateThread);
    Window* windows[2];
    LWE::WebContainer* views[2];
    // Both windows are set up before the engine thread touches EGL.
    for (int i = 0; i < 2; i++) {
        windows[i] = Window::create();
        windows[i]->setInitHint(HINT_VISIBLE, 0);
        windows[i]->init("Starfish", 800, 600);
    }
    for (int i = 0; i < 2; i++) {
        views[i] = LWE::WebContainer::CreateGL(getWebContainerArgs(),
                                               getRendererConfig(windows[i]));
        ASSERT_TRUE(views[i]);
        views[i]->LoadData("<p>view</p>");
    }
    windows[0]->appLoop()->start(1);
    for (int i = 0; i < 2; i++) {
        views[i]->EvaluateJavaScript(colors[i]);
    }

    for (int round = 0; round < 3; round++) {
        EXPECT_EQ("true", views[0]->EvaluateJavaScript(draw));
        EXPECT_EQ("true", views[1]->EvaluateJavaScript(draw));
    }

    for (int i = 0; i < 2; i++) {
        views[i]->Destroy();
        delete windows[i];
    }
    LWE::LWE::Finalize();
}

// Embedders that host several views run the engine on its own thread, so
// every view's renderer binds its contexts on that one thread. A process
// cannot change its thread mode, hence the fresh one.
TEST(WebContainerThreadModeDeathTest, WebGLAlternatesBetweenViews)
{
    GTEST_FLAG_SET(death_test_style, "threadsafe");
    EXPECT_EXIT(
        {
            alternateWebGLBetweenViewsInThreadMode();
            exit(::testing::Test::HasFailure() ? 1 : 0);
        },
        ::testing::ExitedWithCode(0), "");
}
#endif

class WebContainerDestroyTest : public ::testing::Test {
public:
    WebContainerDestroyTest() = default;

protected:
    void SetUp() override
    {
        LWE::LWE::Initialize("/tmp/starfish_storage/");
        m_window = Window::create();
        m_window->setInitHint(HINT_VISIBLE, 0);
        m_window->init("Starfish", 800, 600);

        LWE::WebContainer::WebContainerArguments args = getWebContainerArgs();
        LWE::WebContainer::RendererGLConfiguration config =
            getRendererConfig(m_window);
        m_lwe = LWE::WebContainer::CreateGL(args, config);
    }

    void TearDown()
    {
        if (m_window) {
            delete m_window;
            m_window = nullptr;
        }
        LWE::LWE::Finalize();
    }

    Window* m_window = nullptr;
    LWE::WebContainer* m_lwe = nullptr;
};

TEST_F(WebContainerDestroyTest, Destroy)
{
    m_lwe->Destroy();
    // Expect no error.
    EXPECT_TRUE(true);
}

TEST_F(WebContainerDestroyTest, AddRemoveJavaScriptInterfaceBeforePageLoad)
{
    // Reproduces a crash where RemoveJavascriptInterface dereferenced
    // mainBrowsingContext() without checking it, which is still null
    // because no page has been loaded yet.
    m_lwe->AddJavaScriptInterface(
        "TEST", "echo1",
        [](std::string param) -> std::string { return param; });
    m_lwe->AddJavaScriptInterface(
        "TEST", "echo2",
        [](std::string param) -> std::string { return param; });
    m_lwe->RemoveJavascriptInterface("TEST", "");
    m_window->appLoop()->start(1);
    m_lwe->Destroy();
    // Expect no crash.
    EXPECT_TRUE(true);
}

class WebContainerTest : public ::testing::Test {
public:
    WebContainerTest() = default;

protected:
    static void SetUpTestCase()
    {
        // give some delay for x11 server
        usleep(1000000);
        LWE::LWE::Initialize("/tmp/starfish_storage/");
        window = Window::create();
        window->setInitHint(HINT_VISIBLE, 0);
        window->init("Starfish", 800, 600);

        LWE::WebContainer::WebContainerArguments args = getWebContainerArgs();
        LWE::WebContainer::RendererGLConfiguration config =
            getRendererConfig(window);
        lwe = LWE::WebContainer::CreateGL(args, config);
    }

    static void TearDownTestCase()
    {
        if (window) {
            window->appLoop()->start(1); // ensure calling all pending jobs.
        }

        if (lwe) {
            lwe->Destroy();
            lwe = nullptr;
        }

        if (window) {
            delete window;
            window = nullptr;
        }
        LWE::LWE::Finalize();
    }

    static Window* window;
    static LWE::WebContainer* lwe;
};

Window* WebContainerTest::window = nullptr;
LWE::WebContainer* WebContainerTest::lwe = nullptr;

TEST_F(WebContainerTest, LoadURL)
{
    bool loaded = false;
    lwe->RegisterOnPageLoadedHandler(
        [&loaded](LWE::WebContainer* wc, const std::string& string) {
            window->appLoop()->stop();
            loaded = true;
        });
    lwe->LoadURL("about:blank");
    window->appLoop()->start(1);
    EXPECT_TRUE(loaded);

    lwe->RegisterOnPageLoadedHandler(
        [](LWE::WebContainer*, const std::string&) {});
}

TEST_F(WebContainerTest, LoadData)
{
    bool loaded = false;
    lwe->RegisterOnPageLoadedHandler(
        [&loaded](LWE::WebContainer* wc, const std::string& string) {
            window->appLoop()->stop();
            loaded = true;
        });
    lwe->LoadData("<html><body>Hello World!</body></html>");
    window->appLoop()->start(1);
    EXPECT_TRUE(loaded);

    lwe->RegisterOnPageLoadedHandler(
        [](LWE::WebContainer*, const std::string&) {});
}

TEST_F(WebContainerTest, GetURL)
{
    std::string onloadUrl;
    lwe->RegisterOnPageLoadedHandler(
        [&onloadUrl](LWE::WebContainer* wc, const std::string& string) {
            window->appLoop()->stop();
            onloadUrl = string;
        });
    lwe->LoadURL("about:blank");
    window->appLoop()->start(1);
    std::string getUrl = lwe->GetURL();
    EXPECT_TRUE(getUrl == onloadUrl);

    lwe->RegisterOnPageLoadedHandler(
        [](LWE::WebContainer*, const std::string&) {});
}

TEST_F(WebContainerTest, ResizeAndWidthHeight)
{
    std::string onloadUrl;
    lwe->ResizeTo(640, 480);
    window->appLoop()->start(1);
    size_t width = lwe->Width();
    size_t height = lwe->Height();
    EXPECT_EQ(width, 640);
    EXPECT_EQ(height, 480);

    lwe->ResizeTo(800, 600);
    window->appLoop()->start(1);
    width = lwe->Width();
    height = lwe->Height();
    EXPECT_EQ(width, 800);
    EXPECT_EQ(height, 600);
}

TEST_F(WebContainerTest, ScrollTo)
{
    std::string onloadUrl;
    lwe->LoadData(
        "<html><head><style> body { overflow-x: scroll; overflow-y: scroll; "
        "width: 2000px; height: 2000px; } </style></head><body> "
        "</body></html>");
    window->appLoop()->start(1);
    lwe->ScrollTo(100, 100);
    int x = lwe->GetScrollX();
    int y = lwe->GetScrollY();
    EXPECT_EQ(x, 100);
    EXPECT_EQ(y, 100);
}

TEST_F(WebContainerTest, JavaScriptInterfaceAndEvaluateJavaScript)
{
    lwe->LoadURL("about:blank");
    lwe->AddJavaScriptInterface(
        "TEST", "echo", [](std::string param) -> std::string { return param; });
    window->appLoop()->start(1);
    std::string result = lwe->EvaluateJavaScript("TEST.echo('test')");
    EXPECT_TRUE(result == "test");

    lwe->RemoveJavascriptInterface("TEST", "echo");
    window->appLoop()->start(1);
    result = lwe->EvaluateJavaScript("TEST.echo('test')");
    EXPECT_TRUE(result != "test");
}

namespace {

    struct ConsoleRecord {
        LWE::ConsoleMessageLevel level;
        LWE::ConsoleMessageKind kind;
        std::string message;
    };

    // Collects what the page of `container` writes to its console until the
    // returned records go away with the test.
    void recordConsole(LWE::WebContainer* container,
                       std::vector<ConsoleRecord>& records)
    {
        container->RegisterOnConsoleMessageHandler(
            [&records](LWE::WebContainer*, const LWE::ConsoleMessage& message) {
                records.push_back({ message.GetLevel(), message.GetKind(),
                                    message.GetText() });
            });
    }

    void stopRecordingConsole(LWE::WebContainer* container, Window* window)
    {
        container->RegisterOnConsoleMessageHandler(
            [](LWE::WebContainer*, const LWE::ConsoleMessage&) {});
        // Registration takes effect on a later turn of the loop.
        window->appLoop()->start(0.2);
    }

} // namespace

TEST_F(WebContainerTest, ConsoleMessageHandlerGetsLevelAndText)
{
    std::vector<ConsoleRecord> records;
    lwe->LoadURL("about:blank");
    recordConsole(lwe, records);
    window->appLoop()->start(1);

    lwe->EvaluateJavaScript(
        "console.log('a', 1);"
        "console.info('b');"
        "console.warn('c');"
        "console.error('d');"
        "console.debug('e');");
    ASSERT_EQ(records.size(), 5u);
    EXPECT_EQ(records[0].level, LWE::ConsoleMessageLevel::Log);
    EXPECT_EQ(records[0].message, "a 1");
    EXPECT_EQ(records[1].level, LWE::ConsoleMessageLevel::Info);
    EXPECT_EQ(records[1].message, "b");
    EXPECT_EQ(records[2].level, LWE::ConsoleMessageLevel::Warning);
    EXPECT_EQ(records[2].message, "c");
    EXPECT_EQ(records[3].level, LWE::ConsoleMessageLevel::Error);
    EXPECT_EQ(records[3].kind, LWE::ConsoleMessageKind::ConsoleAPI);
    EXPECT_EQ(records[3].message, "d");
    EXPECT_EQ(records[4].level, LWE::ConsoleMessageLevel::Log);
    EXPECT_EQ(records[4].message, "e");

    stopRecordingConsole(lwe, window);
}

TEST_F(WebContainerTest, ConsoleMessageArrivesBeforeTheScriptReturns)
{
    std::vector<ConsoleRecord> records;
    lwe->LoadURL("about:blank");
    recordConsole(lwe, records);
    window->appLoop()->start(1);

    std::string result = lwe->EvaluateJavaScript("console.log('first'); 2");
    EXPECT_EQ(result, "2");
    ASSERT_EQ(records.size(), 1u);
    EXPECT_EQ(records[0].message, "first");

    stopRecordingConsole(lwe, window);
}

static void recordConsoleInThreadMode()
{
    LWE::LWE::Initialize("/tmp/starfish_storage/",
                         LWE::InitializeOption::PreferSeparateThread);
    ASSERT_TRUE(LWE::LWE::IsUsingSeparateThread());
    Window* window = Window::create();
    window->setInitHint(HINT_VISIBLE, 0);
    window->init("Starfish", 800, 600);
    LWE::WebContainer* container = LWE::WebContainer::CreateGL(
        getWebContainerArgs(), getRendererConfig(window));
    ASSERT_TRUE(container);

    std::mutex mutex;
    std::vector<std::string> messages;
    std::thread::id handlerThread;
    container->RegisterOnConsoleMessageHandler(
        [&](LWE::WebContainer*, const LWE::ConsoleMessage& message) {
            std::lock_guard<std::mutex> lock(mutex);
            messages.push_back(message.GetText());
            handlerThread = std::this_thread::get_id();
        });
    container->AddJavaScriptInterface(
        "TEST", "echo",
        [](const std::string& param) -> std::string { return param; });
    container->LoadData("<p>view</p>");
    window->appLoop()->start(1);

    const std::vector<std::string> expected = { "before", "echoed", "after" };
    static const char* script =
        "console.log('before');"
        "console.log(TEST.echo('echoed'));"
        "console.log('after');";

    // This thread is blocked in the call while the handler runs.
    for (int i = 0; i < 100; i++) {
        container->EvaluateJavaScript(script);
        std::lock_guard<std::mutex> lock(mutex);
        ASSERT_EQ(expected, messages);
        messages.clear();
    }
    EXPECT_NE(std::this_thread::get_id(), handlerThread);

    // This thread runs its own loop while the handler runs.
    container->EvaluateJavaScript("setTimeout(function() {" +
                                  std::string(script) + "}, 0); 0");
    window->appLoop()->start(1);
    {
        std::lock_guard<std::mutex> lock(mutex);
        EXPECT_EQ(expected, messages);
    }

    container->Destroy();
    delete window;
    LWE::LWE::Finalize();
}

// The handler runs on the engine's thread, whatever the embedder's thread is
// doing. A process cannot change its thread mode, hence the fresh one.
TEST(WebContainerThreadModeDeathTest, ConsoleMessageHandlerRunsOnLWEThread)
{
    GTEST_FLAG_SET(death_test_style, "threadsafe");
    EXPECT_EXIT(
        {
            recordConsoleInThreadMode();
            exit(::testing::Test::HasFailure() ? 1 : 0);
        },
        ::testing::ExitedWithCode(0), "");
}

TEST_F(WebContainerTest, ConsoleMessageHandlerGetsMessagesOfFrames)
{
    std::vector<ConsoleRecord> records;
    lwe->LoadURL("about:blank");
    recordConsole(lwe, records);
    window->appLoop()->start(1);

    lwe->EvaluateJavaScript(
        "var frame = document.createElement('iframe');"
        "document.body.appendChild(frame);"
        "frame.contentWindow.console.log('inner')");
    ASSERT_EQ(records.size(), 1u);
    EXPECT_EQ(records[0].message, "inner");

    stopRecordingConsole(lwe, window);
}

TEST_F(WebContainerTest, ConsoleMessageHandlerGetsFailedAssertions)
{
    std::vector<ConsoleRecord> records;
    lwe->LoadURL("about:blank");
    recordConsole(lwe, records);
    window->appLoop()->start(1);

    lwe->EvaluateJavaScript(
        "console.assert(true, 'kept quiet');"
        "console.assert(false, 'spoken');");
    ASSERT_EQ(records.size(), 1u);
    EXPECT_EQ(records[0].level, LWE::ConsoleMessageLevel::Error);
    EXPECT_EQ(records[0].kind, LWE::ConsoleMessageKind::ConsoleAPI);
    EXPECT_EQ(records[0].message, "Assertion failed: spoken");

    stopRecordingConsole(lwe, window);
}

TEST_F(WebContainerTest, ConsoleMessageHandlerGetsUncaughtExceptions)
{
    std::vector<ConsoleRecord> records;
    lwe->LoadURL("about:blank");
    recordConsole(lwe, records);
    window->appLoop()->start(1);

    lwe->EvaluateJavaScript("setTimeout(function() { missingFunction(); }, 0)");
    window->appLoop()->start(0.5);
    ASSERT_EQ(records.size(), 1u);
    EXPECT_EQ(records[0].level, LWE::ConsoleMessageLevel::Error);
    EXPECT_EQ(records[0].kind, LWE::ConsoleMessageKind::Exception);
    EXPECT_EQ(records[0].message.find(
                  "Uncaught ReferenceError: missingFunction is not defined"),
              0u)
        << records[0].message;

    stopRecordingConsole(lwe, window);
}

TEST_F(WebContainerTest, ConsoleMessageHandlerSkipsHandledExceptions)
{
    std::vector<ConsoleRecord> records;
    lwe->LoadURL("about:blank");
    recordConsole(lwe, records);
    window->appLoop()->start(1);

    lwe->EvaluateJavaScript(
        "addEventListener('error', function(e) { e.preventDefault(); });"
        "setTimeout(function() { missingFunction(); }, 0)");
    window->appLoop()->start(0.5);
    EXPECT_EQ(records.size(), 0u);

    stopRecordingConsole(lwe, window);
}

TEST_F(WebContainerTest, ConsoleMessageHandlerGetsUnhandledRejections)
{
    std::vector<ConsoleRecord> records;
    lwe->LoadURL("about:blank");
    recordConsole(lwe, records);
    window->appLoop()->start(1);

    // The groups the script leaves open do not indent the report.
    lwe->EvaluateJavaScript(
        "console.group('a'); console.group('b');"
        "Promise.reject(new Error('dropped'))");
    window->appLoop()->start(0.5);
    // The two group labels, then the rejection.
    ASSERT_EQ(records.size(), 3u);
    EXPECT_EQ(records[2].level, LWE::ConsoleMessageLevel::Error);
    EXPECT_EQ(records[2].kind, LWE::ConsoleMessageKind::Exception);
    EXPECT_EQ(records[2].message, "Uncaught (in promise) Error: dropped");

    stopRecordingConsole(lwe, window);
}

TEST_F(WebContainerTest, Reload)
{
    int cnt = 0;
    lwe->RegisterOnPageLoadedHandler(
        [&cnt](LWE::WebContainer* wc, const std::string& string) {
            window->appLoop()->stop();
            cnt++;
        });
    lwe->LoadURL("about:blank");
    window->appLoop()->start(1);
    lwe->Reload();
    window->appLoop()->start(1);
    EXPECT_EQ(cnt, 2);
    lwe->RegisterOnPageLoadedHandler(
        [](LWE::WebContainer*, const std::string&) {});
}

TEST_F(WebContainerTest, DevicePixelRatio)
{
    int cnt = 0;
    lwe->LoadURL("about:blank");
    EXPECT_EQ(lwe->GetDevicePixelRatio(), 1);
    lwe->SetDevicePixelRatio(2);
    EXPECT_EQ(lwe->GetDevicePixelRatio(), 2);
    lwe->SetDevicePixelRatio(1);
    EXPECT_EQ(lwe->GetDevicePixelRatio(), 1);
}

TEST_F(WebContainerTest, AddIdleCallback)
{
    int called = false;
    lwe->AddIdleCallback(
        [](void* data) {
            int* called = static_cast<int*>(data);
            *called = true;
            window->appLoop()->stop();
        },
        &called);
    lwe->LoadURL("about:blank");
    window->appLoop()->start(3);
    EXPECT_EQ(called, true);
    lwe->AddIdleCallback([](void* data) {}, nullptr);
}

TEST_F(WebContainerTest, PauseResume)
{
    std::string result = "";
    lwe->AddJavaScriptInterface("TEST", "setResult",
                                [&result](std::string param) -> std::string {
                                    result = param;
                                    return param;
                                });
    lwe->LoadData(
        "<html><head></head><body></"
        "body><script>document.addEventListener('visibilitychange',() => {  "
        "TEST.setResult(document.visibilityState);});</script></html>");
    window->appLoop()->start(1);
    lwe->Pause();
    window->appLoop()->start(1);
    EXPECT_EQ(result, "hidden");

    lwe->Resume();
    window->appLoop()->start(1);
    EXPECT_EQ(result, "visible");

    lwe->RemoveJavascriptInterface("TEST", "setResult");
}

class WebContainerLocaleTest : public ::testing::Test {
public:
    WebContainerLocaleTest() = default;

protected:
    void SetUp() override
    {
        LWE::LWE::Initialize("/tmp/starfish_storage/");
        m_window = Window::create();
        m_window->setInitHint(HINT_VISIBLE, 0);
        m_window->init("Starfish", 800, 600);

        LWE::WebContainer::WebContainerArguments args = getWebContainerArgs();
        // An embedder without a system language passes an empty locale; the
        // engine must still expose a well-formed navigator.language.
        args.locale = "";
        LWE::WebContainer::RendererGLConfiguration config =
            getRendererConfig(m_window);
        m_lwe = LWE::WebContainer::CreateGL(args, config);
    }

    void TearDown()
    {
        if (m_lwe) {
            m_lwe->Destroy();
            m_lwe = nullptr;
        }

        if (m_window) {
            delete m_window;
            m_window = nullptr;
        }
        LWE::LWE::Finalize();
    }

    Window* m_window = nullptr;
    LWE::WebContainer* m_lwe = nullptr;
};

TEST_F(WebContainerLocaleTest, EmptyLocaleFallsBackToDefaultLanguage)
{
    bool loaded = false;
    m_lwe->RegisterOnPageLoadedHandler(
        [this, &loaded](LWE::WebContainer*, const std::string&) {
            m_window->appLoop()->stop();
            loaded = true;
        });
    m_lwe->LoadURL("about:blank");
    m_window->appLoop()->start(1);
    EXPECT_TRUE(loaded);

    std::string language = m_lwe->EvaluateJavaScript("navigator.language");
    EXPECT_FALSE(language.empty());

    m_lwe->RegisterOnPageLoadedHandler(
        [](LWE::WebContainer*, const std::string&) {});
}

// Every document of an origin reaches one localStorage map (Storage
// "obtain a local storage bottle map"): a second container sees the first
// one's writes at once, and the file keeps the writes of both.
class LocalStorageSharingTest : public ::testing::Test {
protected:
    void SetUp() override
    {
        mkdir(kStorage, 0700);
        std::remove((std::string(kStorage) + "localStorage.txt").c_str());
        m_page = std::string(kStorage) + "blank.html";
        std::ofstream(m_page) << "<!doctype html><title>blank</title>";
        start();
    }

    void TearDown() override
    {
        stop();
    }

    void start()
    {
        LWE::LWE::Initialize(kStorage);
        m_window = Window::create();
        m_window->setInitHint(HINT_VISIBLE, 0);
        m_window->init("Starfish", 800, 600);
    }

    void stop()
    {
        for (LWE::WebContainer* container : m_containers) {
            container->RegisterOnPageLoadedHandler(
                [](LWE::WebContainer*, const std::string&) {});
            container->Destroy();
        }
        m_containers.clear();
        delete m_window;
        m_window = nullptr;
        LWE::LWE::Finalize();
    }

    LWE::WebContainer* open()
    {
        LWE::WebContainer* container = LWE::WebContainer::CreateGL(
            getWebContainerArgs(), getRendererConfig(m_window));
        m_containers.push_back(container);
        bool loaded = false;
        container->RegisterOnPageLoadedHandler(
            [this, &loaded](LWE::WebContainer*, const std::string&) {
                loaded = true;
                m_window->appLoop()->stop();
            });
        container->LoadURL("file://" + m_page);
        m_window->appLoop()->start(5);
        EXPECT_TRUE(loaded);
        return container;
    }

    static constexpr const char* kStorage =
        "/tmp/starfish_storage_local_sharing/";
    std::string m_page;
    Window* m_window = nullptr;
    std::vector<LWE::WebContainer*> m_containers;
};

TEST_F(LocalStorageSharingTest, ContainersShareOneMapAndFile)
{
    LWE::WebContainer* first = open();
    LWE::WebContainer* second = open();
    ASSERT_TRUE(first && second);

    // The first container reads the map before the second one writes.
    EXPECT_EQ("null", first->EvaluateJavaScript(
                          "JSON.stringify(localStorage.getItem('x'))"));
    second->EvaluateJavaScript("localStorage.setItem('x', '1')");
    EXPECT_EQ("1", first->EvaluateJavaScript("localStorage.getItem('x')"));
    first->EvaluateJavaScript("localStorage.setItem('y', '2')");

    stop();
    start();
    LWE::WebContainer* later = open();
    ASSERT_TRUE(later);
    EXPECT_EQ("1", later->EvaluateJavaScript("localStorage.getItem('x')"));
    EXPECT_EQ("2", later->EvaluateJavaScript("localStorage.getItem('y')"));
}

} // namespace StarfishShell
