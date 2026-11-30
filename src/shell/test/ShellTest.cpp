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
#include "MiniBrowser.h"
#include "Shell.h"

#include <cstdio>
#include <string>
#include <unistd.h>
#include <vector>

namespace StarfishShell {

// The shell's own entry points, run in-process. Each MiniBrowser run
// initializes and finalizes the engine itself, like a separate launch.
static int runShell(std::vector<const char*> args)
{
    Shell shell;
    return shell.run(static_cast<int>(args.size()),
                     const_cast<char**>(args.data()));
}

TEST(ShellTest, VersionAndHelp)
{
    EXPECT_EQ(0, runShell({ "Starfish", "--version" }));
    EXPECT_EQ(0, runShell({ "Starfish", "-h" }));
    // No arguments is a usage error.
    EXPECT_EQ(1, runShell({ "Starfish" }));
}

// A timeout below one second must still end the run; parsed as an
// integer it became "no timeout" and the browser never exited.
TEST(ShellTest, SubSecondTimeout)
{
    EXPECT_EQ(0, runShell({ "Starfish", "about:blank", "--timeout=0.5" }));
}

TEST(ShellTest, CreateDestroyTest)
{
    // Wrong arity prints the usage and reports failure.
    EXPECT_EQ(1, runShell({ "Starfish", "create-destroy-test", "1" }));
    // Two full create/run/destroy cycles of one second each.
    EXPECT_EQ(0, runShell({ "Starfish", "create-destroy-test", "2", "1",
                            "about:blank" }));
}

#if defined(SHELL_ENABLE_BROWSER)
#if defined(STARFISH_ENABLE_TEST)
// --screen-shot makes the engine exit the process and leaves its settings
// in the environment, hence the fresh process. The engine takes
// screenshots in test builds only.
TEST(ShellBrowserDeathTest, ScreenShot)
{
    const char* path = "/tmp/starfish_shell_browser_test.png";
    unlink(path);
    GTEST_FLAG_SET(death_test_style, "threadsafe");
    EXPECT_EXIT(
        {
            runShell({ "Starfish", "browser",
                       "data:text/html,<body>screenshot</body>",
                       "--screen-shot=/tmp/starfish_shell_browser_test.png",
                       "--width=320", "--height=240", "--timeout=20" });
            exit(1);
        },
        ::testing::ExitedWithCode(0), "");
    // The page fills the window: a screenshot run has no tab strip, which
    // could be the view that gets captured otherwise.
    unsigned char header[24] = {};
    FILE* png = fopen(path, "rb");
    ASSERT_NE(png, nullptr);
    EXPECT_EQ(sizeof(header), fread(header, 1, sizeof(header), png));
    fclose(png);
    // Width and height, big-endian, at the start of the IHDR chunk.
    EXPECT_EQ(320u, static_cast<unsigned>(header[18] << 8 | header[19]));
    EXPECT_EQ(240u, static_cast<unsigned>(header[22] << 8 | header[23]));
    unlink(path);
}
#endif

TEST(ShellTest, BrowserMode)
{
    EXPECT_EQ(
        0, runShell({ "Starfish", "browser", "about:blank", "--timeout=0.5" }));
    // The URL is optional.
    EXPECT_EQ(0, runShell({ "Starfish", "browser", "--timeout=0.5" }));
    // Without the tab strip.
    EXPECT_EQ(0, runShell({ "Starfish", "browser", "about:blank", "--no-ui",
                            "--timeout=0.5" }));
    // A UI directory without the UI page is an error.
    EXPECT_EQ(1, runShell({ "Starfish", "browser", "about:blank",
                            "--ui-dir=/nonexistent", "--timeout=0.5" }));
    // Options the mode cannot honor are errors, not silently dropped.
    EXPECT_EQ(1, runShell({ "Starfish", "browser", "about:blank",
                            "--prefer-isolated-thread", "--timeout=0.5" }));
    EXPECT_EQ(1, runShell({ "Starfish", "browser", "about:blank", "--headless",
                            "--timeout=0.5" }));
    // A screenshot is taken of one view, so of one tab.
    EXPECT_EQ(1, runShell({ "Starfish", "browser", "about:blank", "about:blank",
                            "--screen-shot=/tmp/starfish_shell_browser.png",
                            "--timeout=0.5" }));
#if defined(STARFISH_ENABLE_TEST)
    // Other builds do not know the option.
    EXPECT_EQ(1, runShell({ "Starfish", "browser", "about:blank", "about:blank",
                            "--ref-test", "--timeout=0.5" }));
#endif
    // One tab per URL.
    EXPECT_EQ(0, runShell({ "Starfish", "browser", "about:blank", "about:blank",
                            "--timeout=0.5" }));
}
#endif

#if defined(STARFISH_ENABLE_TEST)
// Without the replay command its name is taken for a URL, and that run
// never ends.
TEST(ShellTest, ReplayRecording)
{
    EXPECT_EQ(1, runShell({ "Starfish", "replay" }));

    const char* path = "/tmp/starfish_shell_replay_test.jsonl";
    FILE* f = fopen(path, "w");
    ASSERT_NE(f, nullptr);
    fprintf(
        f,
        "{\"type\":\"header\",\"ts_us\":0,\"args\":"
        "{\"version\":1,\"w\":320,\"h\":240,\"dpr\":1.000,"
        "\"font\":\"serif\",\"locale\":\"ko-KR\",\"tz\":\"Asia/Seoul\"}}\n");
    fprintf(f,
            "{\"type\":\"LoadURL\",\"ts_us\":100,\"args\":"
            "{\"url\":\"data:text/html,<title>replayed</title>\"}}\n");
    fprintf(f,
            "{\"type\":\"SetDevicePixelRatio\",\"ts_us\":2000,\"args\":"
            "{\"dpr\":2.000}}\n");
    fprintf(f,
            "{\"type\":\"ScrollTo\",\"ts_us\":3000,\"args\":"
            "{\"x\":0,\"y\":10}}\n");
    fprintf(f, "{\"type\":\"Reload\",\"ts_us\":4000,\"args\":{}}\n");
    fclose(f);
    // The replay drives a MiniBrowser until its timeout, then exits cleanly.
    EXPECT_EQ(0, runShell({ "Starfish", "replay", path, "--speed=10",
                            "--timeout=2" }));
    unlink(path);
}
#endif

TEST(ShellTest, MiniBrowserControls)
{
    MiniBrowser browser;
    MiniBrowser::InitOption init;
    init.geometry = { 0, 0, 320, 240 };
    ASSERT_TRUE(browser.init(init));
    // Spins the browser's loop until `script` evaluates to `expected`.
    auto waitFor = [&browser](const std::string& script,
                              const std::string& expected) {
        for (int i = 0; i < 100; i++) {
            if (browser.evaluateJavaScript(script) == expected) {
                return true;
            }
            browser.runMainLoopWithTimeout(0.05);
        }
        return false;
    };

    MiniBrowser::Settings settings;
    settings.customUserAgentString = "ShellTest/1.0";
    browser.setSettings(settings);
    browser.loadURL("data:text/html,<title>mini</title>");
    browser.focus();
    EXPECT_TRUE(waitFor("document.title", "mini"));
    EXPECT_EQ("ShellTest/1.0",
              browser.evaluateJavaScript("navigator.userAgent"));

    browser.setDevicePixelRatio(2);
    EXPECT_TRUE(waitFor("String(devicePixelRatio)", "2"));

    browser.setRotate(90);
    browser.runMainLoopWithTimeout(0.1);
    browser.setRotate(0);

    // A reload starts a new document, with a new time origin.
    std::string origin =
        browser.evaluateJavaScript("String(performance.timeOrigin)");
    browser.reload();
    EXPECT_TRUE(
        waitFor("String(performance.timeOrigin) !== '" + origin + "'", "true"));
}

} // namespace StarfishShell
