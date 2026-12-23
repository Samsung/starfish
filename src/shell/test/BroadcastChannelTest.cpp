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

#include <chrono>
#include <fstream>
#include <string>
#include <unistd.h>

namespace StarfishShell {

// Defined in WebContainerTest.cpp.
LWE::WebContainer::WebContainerArguments getWebContainerArgs();
LWE::WebContainer::RendererGLConfiguration getRendererConfig(Window* window);

// Several containers of one process. A test page has only its own container,
// so what BroadcastChannel does between them is tested here.
class BroadcastChannelTest : public ::testing::Test {
protected:
    enum { viewCount = 3 };

    void SetUp() override
    {
        LWE::LWE::Initialize("/tmp/starfish_storage/", m_initializeOption);
        std::ofstream(kPagePath) << "<!DOCTYPE html><body></body>";
        // Every window is set up before the engine thread touches EGL.
        for (auto& window : m_windows) {
            window = Window::create();
            window->setInitHint(HINT_VISIBLE, 0);
            window->init("Starfish", 320, 240);
        }
        for (int i = 0; i < viewCount; i++) {
            m_views[i] = LWE::WebContainer::CreateGL(
                getWebContainerArgs(), getRendererConfig(m_windows[i]));
            ASSERT_TRUE(m_views[i]);
        }
    }

    void TearDown() override
    {
        for (int i = 0; i < viewCount; i++) {
            destroyView(i);
        }
        for (auto* window : m_windows) {
            delete window;
        }
        unlink(kPagePath);
        LWE::LWE::Finalize();
    }

    void destroyView(int i)
    {
        if (m_views[i]) {
            m_views[i]->Destroy();
            m_views[i] = nullptr;
        }
    }

    // file: documents share one origin.
    void loadFilePage(int i)
    {
        m_views[i]->LoadURL(std::string("file://") + kPagePath);
        ASSERT_TRUE(
            runUntil(i,
                     "location.protocol == 'file:' && document.readyState == "
                     "'complete'"));
    }

    std::string js(int i, const std::string& script)
    {
        return m_views[i]->EvaluateJavaScript(script);
    }

    void spin(double seconds)
    {
        m_windows[0]->appLoop()->start(seconds);
    }

    // Runs the shell loop until `condition` holds in the page of a view.
    bool runUntil(int i, const std::string& condition)
    {
        auto end = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (js(i, "String(!!(" + condition + "))") != "true") {
            if (std::chrono::steady_clock::now() >= end) {
                return false;
            }
            spin(0.02);
        }
        return true;
    }

    void listen(int i)
    {
        js(i,
           "window.received = [];"
           "window.channel = new BroadcastChannel('views');"
           "channel.onmessage = e => { received.push(e.data); }; 0");
    }

    void exchangeBetweenViews()
    {
        loadFilePage(0);
        loadFilePage(1);
        // A page without a URL of its own has an opaque origin.
        m_views[2]->LoadData("<title>opaque</title>");
        ASSERT_TRUE(runUntil(2, "document.title == 'opaque'"));
        for (int i = 0; i < viewCount; i++) {
            listen(i);
        }

        js(2, "channel.postMessage('from opaque'); 0");
        js(0, "channel.postMessage('from 0'); 0");
        EXPECT_TRUE(runUntil(1, "received.length"));
        js(1, "channel.postMessage('from 1'); 0");
        EXPECT_TRUE(runUntil(0, "received.length"));
        spin(0.1);
        EXPECT_EQ("from 1", js(0, "received.join()"));
        EXPECT_EQ("from 0", js(1, "received.join()"));
        EXPECT_EQ("", js(2, "received.join()"));

        // The receiver goes away with a message on its way to it.
        js(0, "channel.postMessage('late'); 0");
        destroyView(1);
        js(0,
           "channel.postMessage('nobody');"
           "new BroadcastChannel('views').postMessage('again'); 0");
        EXPECT_TRUE(runUntil(0, "received.length == 2"));
        EXPECT_EQ("from 1,again", js(0, "received.join()"));
    }

    static constexpr const char* kPagePath =
        "/tmp/starfish_broadcast_channel_test.html";
    LWE::InitializeOption m_initializeOption = LWE::InitializeOption::None;
    Window* m_windows[viewCount] = {};
    LWE::WebContainer* m_views[viewCount] = {};
};

constexpr const char* BroadcastChannelTest::kPagePath;

TEST_F(BroadcastChannelTest, ReachesSameOriginPagesOfOtherContainers)
{
    exchangeBetweenViews();
}

// A message to a document that goes away before it arrives takes its copy
// of a Blob, which lives outside of the GC heap, with it.
TEST_F(BroadcastChannelTest, UndeliveredMessageFreesItsBlob)
{
    auto residentMB = [] {
        size_t total = 0, resident = 0;
        std::ifstream("/proc/self/statm") >> total >> resident;
        return resident * sysconf(_SC_PAGESIZE) / (1024 * 1024);
    };
    loadFilePage(0);
    if (js(0, "typeof forceGC") != "function") {
        GTEST_SKIP() << "needs a debug build or ENABLE_TEST=1";
    }
    js(0,
       "window.blob = new Blob([new Uint8Array(4 << 20).fill(1)]);"
       "window.sender = new BroadcastChannel('blob');"
       "window.send = () => {"
       "  const frame = document.createElement('iframe');"
       "  document.body.append(frame);"
       "  new frame.contentWindow.BroadcastChannel('blob')"
       "    .onmessage = () => {};"
       "  sender.postMessage(blob);"
       "  frame.remove(); }; 0");
    auto sendAndCollect = [&](int times) {
        for (int i = 0; i < times; i++) {
            js(0, "send()");
            spin(0.02);
            js(0, "forceGC()");
        }
    };
    sendAndCollect(5);
    size_t before = residentMB();
    // 200 MB of copies.
    sendAndCollect(50);
    EXPECT_LT(residentMB(), before + 60);
}

class BroadcastChannelThreadModeDeathTest : public BroadcastChannelTest {
protected:
    // The fixture of the parent process stays idle: a process cannot change
    // its thread mode, so the test runs in a fresh one.
    void SetUp() override
    {
    }
    void TearDown() override
    {
    }

    void runInThreadMode()
    {
        m_initializeOption = LWE::InitializeOption::PreferSeparateThread;
        BroadcastChannelTest::SetUp();
        ASSERT_TRUE(LWE::LWE::IsUsingSeparateThread());
        exchangeBetweenViews();
        BroadcastChannelTest::TearDown();
    }
};

TEST_F(BroadcastChannelThreadModeDeathTest,
       ReachesSameOriginPagesOfOtherContainers)
{
    GTEST_FLAG_SET(death_test_style, "threadsafe");
    EXPECT_EXIT(
        {
            runInThreadMode();
            exit(HasFailure() ? 1 : 0);
        },
        ::testing::ExitedWithCode(0), "");
}

} // namespace StarfishShell
