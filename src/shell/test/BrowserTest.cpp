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

#if defined(SHELL_ENABLE_BROWSER)

#include "gtest/gtest.h"

#include "LWEWebView.h"
#include "browser/Browser.h"
#include "browser/x11/XimPreedit.h"

#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <glib.h>
#include <random>
#include <sstream>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

extern char** environ;

// After gtest: Xlib defines None, Bool and Status as macros.
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>

namespace StarfishShell {

// Drives the browser the way a user does: through a second X connection
// that sends input to the browser window and reads its pixels back.
// What an input method asks to be drawn through the XIM preedit draw
// callback, applied to the text the window keeps for it.
class ShellXimPreeditTest : public ::testing::Test {
protected:
    bool draw(int first, int length, XIMText* text)
    {
        XIMPreeditDrawCallbackStruct call = {};
        call.chg_first = first;
        call.chg_length = length;
        call.text = text;
        return applyPreeditDraw(m_preedit, call);
    }

    static XIMText wideText(const wchar_t* string, unsigned short length)
    {
        XIMText text = {};
        text.length = length;
        text.encoding_is_wchar = True;
        text.string.wide_char = const_cast<wchar_t*>(string);
        return text;
    }

    static XIMText multiByteText(const char* string, unsigned short length)
    {
        XIMText text = {};
        text.length = length;
        text.encoding_is_wchar = False;
        text.string.multi_byte = const_cast<char*>(string);
        return text;
    }

    std::wstring m_preedit;
};

TEST_F(ShellXimPreeditTest, InsertsAndReplacesText)
{
    XIMText first = wideText(L"\uD55C", 1);
    EXPECT_TRUE(draw(0, 0, &first));
    EXPECT_EQ(L"\uD55C", m_preedit);

    XIMText second = wideText(L"\uAE00", 1);
    EXPECT_TRUE(draw(0, 1, &second));
    EXPECT_EQ(L"\uAE00", m_preedit);

    XIMText more = multiByteText("ab", 2);
    EXPECT_TRUE(draw(1, 0, &more));
    EXPECT_EQ(
        L"\uAE00"
        L"ab",
        m_preedit);
}

TEST_F(ShellXimPreeditTest, DeletesTextWithoutAText)
{
    m_preedit = L"abc";
    EXPECT_TRUE(draw(1, 2, nullptr));
    EXPECT_EQ(L"a", m_preedit);
    EXPECT_FALSE(draw(1, 0, nullptr));
    EXPECT_EQ(L"a", m_preedit);
}

// A text with no string changes the highlight of the characters only.
TEST_F(ShellXimPreeditTest, KeepsTextWhenOnlyTheFeedbackChanges)
{
    m_preedit = L"abc";
    XIMText wide = wideText(nullptr, 3);
    EXPECT_FALSE(draw(0, 3, &wide));
    EXPECT_EQ(L"abc", m_preedit);

    XIMText multiByte = multiByteText(nullptr, 3);
    EXPECT_FALSE(draw(0, 3, &multiByte));
    EXPECT_EQ(L"abc", m_preedit);
}

TEST_F(ShellXimPreeditTest, KeepsARangeInsideTheText)
{
    m_preedit = L"ab";
    XIMText text = wideText(L"c", 1);
    EXPECT_TRUE(draw(5, 9, &text));
    EXPECT_EQ(L"abc", m_preedit);
    EXPECT_TRUE(draw(-1, 9, nullptr));
    EXPECT_EQ(L"", m_preedit);
}

class ShellBrowserTest : public ::testing::Test {
protected:
    void SetUp() override
    {
        m_display = XOpenDisplay(nullptr);
        ASSERT_TRUE(m_display);
    }

    void TearDown() override
    {
        XCloseDisplay(m_display);
    }

    void open(const std::string& html, unsigned width = 400,
              unsigned height = 300)
    {
        Browser::Options options;
        options.width = width;
        options.height = height;
        options.storageDir = "/tmp/starfish_storage/";
        options.hasUI = m_hasUI;
        options.urls.push_back(page(html));
        ASSERT_TRUE(m_browser.init(options));
        waitForActiveTab();
    }

    static std::string page(const std::string& html)
    {
        return "data:text/html," + html;
    }

    static std::string colorPage(const std::string& color)
    {
        return page("<body style='margin:0;background:%23" + color +
                    "'></body>");
    }

    // Until the active tab has loaded and drawn.
    void waitForActiveTab()
    {
        ASSERT_TRUE(runUntil([this] {
            const TabModel& tabs = m_browser.tabs();
            return !tabs.tab(tabs.activeTab()).isLoading &&
                   m_browser.activeView()->hasFrame();
        }));
    }

    TabModel::TabId newTab(const std::string& url)
    {
        TabModel::TabId tab = m_browser.newTab(url);
        EXPECT_NE(TabModel::kNoTab, tab);
        waitForActiveTab();
        return tab;
    }

    bool showsColor(unsigned long color)
    {
        return runUntil(
            [this, color] { return windowPixel(200, 150) == color; }, 5);
    }

    std::string evaluateIn(TabModel::TabId tab, const std::string& script)
    {
        return m_browser.viewOf(tab)->container()->EvaluateJavaScript(script);
    }

    bool runUntil(const std::function<bool()>& isDone, double seconds = 10)
    {
        auto end = std::chrono::steady_clock::now() +
                   std::chrono::duration<double>(seconds);
        while (!isDone()) {
            if (std::chrono::steady_clock::now() >= end) {
                return false;
            }
            m_browser.run(0.05);
        }
        return true;
    }

    std::string evaluate(const std::string& script)
    {
        return m_browser.activeView()->container()->EvaluateJavaScript(script);
    }

    // 0xRRGGBB of a window pixel, as the X server shows it.
    unsigned long windowPixel(int x, int y)
    {
        XImage* image = XGetImage(m_display, m_browser.window().nativeHandle(),
                                  x, y, 1, 1, AllPlanes, ZPixmap);
        if (!image) {
            return ~0ul;
        }
        unsigned long pixel = XGetPixel(image, 0, 0) & 0xffffff;
        XDestroyImage(image);
        return pixel;
    }

    void send(XEvent& event, long mask)
    {
        ::Window window = m_browser.window().nativeHandle();
        event.xany.display = m_display;
        event.xany.window = window;
        XSendEvent(m_display, window, False, mask, &event);
        XFlush(m_display);
    }

    void sendButton(int type, unsigned button, int x, int y)
    {
        XEvent event = {};
        event.xbutton.type = type;
        event.xbutton.button = button;
        event.xbutton.x = x;
        event.xbutton.y = y;
        event.xbutton.same_screen = True;
        send(event, type == ButtonPress ? ButtonPressMask : ButtonReleaseMask);
    }

    void sendKey(int type, KeySym keysym, unsigned state = 0)
    {
        XEvent event = {};
        event.xkey.type = type;
        event.xkey.keycode = XKeysymToKeycode(m_display, keysym);
        event.xkey.state = state;
        event.xkey.same_screen = True;
        send(event, type == KeyPress ? KeyPressMask : KeyReleaseMask);
    }

    void command(KeySym keysym, unsigned state = ControlMask)
    {
        sendKey(KeyPress, keysym, state);
        sendKey(KeyRelease, keysym, state);
    }

    Display* m_display = nullptr;
    Browser m_browser;
    // Most tests are about pages, which then fill the window.
    bool m_hasUI = false;
};

TEST_F(ShellBrowserTest, ShowsPageInWindow)
{
    open(
        "<title>Green</title>"
        "<body style='margin:0;background:%2300ff00'></body>");

    const TabModel& tabs = m_browser.tabs();
    ASSERT_EQ(1u, tabs.tabs().size());
    EXPECT_EQ("Green", tabs.tab(tabs.activeTab()).title);
    EXPECT_EQ(0, tabs.tab(tabs.activeTab()).url.find("data:text/html,"));

    EXPECT_TRUE(runUntil([this] {
        return windowPixel(0, 0) == 0x00ff00 &&
               windowPixel(399, 299) == 0x00ff00;
    }));
}

TEST_F(ShellBrowserTest, PageIsDrawnUpright)
{
    // Red at the top, blue at the bottom.
    open(
        "<body style='margin:0;background:%230000ff'>"
        "<div style='height:150px;background:%23ff0000'></div></body>");

    EXPECT_TRUE(runUntil([this] {
        return windowPixel(200, 10) == 0xff0000 &&
               windowPixel(200, 290) == 0x0000ff;
    }));
}

TEST_F(ShellBrowserTest, PointerReachesPage)
{
    open(
        "<body style='margin:0'><script>"
        "var seen = '';"
        "onmousedown = function(e) {"
        "  seen += 'down@' + e.clientX + ',' + e.clientY + ' '; };"
        "onmouseup = function(e) { seen += 'up'; };"
        "onwheel = function(e) { seen += ' wheel' + (e.deltaY > 0); };"
        "</script></body>");

    sendButton(ButtonPress, Button1, 120, 80);
    sendButton(ButtonRelease, Button1, 120, 80);
    EXPECT_TRUE(runUntil([this] {
        return evaluate("seen") == "down@120,80 up";
    })) << evaluate("seen");

    sendButton(ButtonPress, Button5, 120, 80);
    EXPECT_TRUE(runUntil([this] {
        return evaluate("seen") == "down@120,80 up wheeltrue";
    })) << evaluate("seen");
}

TEST_F(ShellBrowserTest, KeysReachFocusedPage)
{
    open(
        "<body><input id='field'><script>"
        "var keys = '';"
        "onkeydown = function(e) { keys += e.key + ' '; };"
        "field.focus();"
        "</script></body>");

    sendKey(KeyPress, XK_a);
    sendKey(KeyRelease, XK_a);
    sendKey(KeyPress, XK_b);
    sendKey(KeyRelease, XK_b);
    sendKey(KeyPress, XK_Left);
    sendKey(KeyRelease, XK_Left);
    EXPECT_TRUE(runUntil([this] {
        return evaluate("keys") == "a b ArrowLeft ";
    })) << evaluate("keys");
    EXPECT_EQ("ab", evaluate("field.value"));
}

TEST_F(ShellBrowserTest, EnterInSearchFieldActivatesDefaultSubmitButton)
{
    open(
        "<button id='search' type='submit' form='searchForm' hidden>Search"
        "</button>"
        "<form id='searchForm'><input id='query' type='search'>"
        "<button id='other' type='submit'>Other</button></form>"
        "<script>"
        "var seen = '', releases = 0, canceledEvent = '';"
        "function cancel(e) { if (e.type === canceledEvent) e.preventDefault(); }"
        "query.onkeydown = query.onkeypress = cancel;"
        "query.onkeyup = function() { releases++; };"
        "search.onclick = function(e) { seen += 'click:' + e.isTrusted + ' '; };"
        "searchForm.onsubmit = function(e) {"
        "  e.preventDefault(); seen += 'submit:' + e.submitter.id; };"
        "query.focus();"
        "</script>");

    command(XK_Return, 0);
    ASSERT_TRUE(runUntil([this] { return evaluate("releases") == "1"; }));
    EXPECT_EQ("click:true submit:search", evaluate("seen"));

    evaluate("seen = ''; canceledEvent = 'keydown'");
    command(XK_Return, 0);
    ASSERT_TRUE(runUntil([this] { return evaluate("releases") == "2"; }));
    EXPECT_EQ("", evaluate("seen"));

    evaluate("canceledEvent = 'keypress'");
    command(XK_Return, 0);
    ASSERT_TRUE(runUntil([this] { return evaluate("releases") == "3"; }));
    EXPECT_EQ("", evaluate("seen"));
}

TEST_F(ShellBrowserTest, CompositionTextReachesFocusedPage)
{
    open(
        "<body><input id='field'><script>"
        "var seen = '';"
        "['compositionstart', 'compositionupdate', 'compositionend']"
        "    .forEach(function(type) {"
        "  field.addEventListener(type, function(e) {"
        "    seen += type.slice(11) + ':' + e.data + ' ';"
        "  });"
        "});"
        "field.focus();"
        "</script></body>");

    m_browser.inputRouter().textComposing("그");
    EXPECT_TRUE(runUntil([this] { return evaluate("field.value") == "그"; }))
        << evaluate("field.value");
    m_browser.inputRouter().textCommitted("그");
    EXPECT_TRUE(runUntil([this] {
        return evaluate("seen") == "start: update:그 end:그 ";
    })) << evaluate("seen");
    EXPECT_EQ("그", evaluate("field.value"));
}

TEST_F(ShellBrowserTest, CompositionStaysInItsFieldOnAPress)
{
    open(
        "<body style='margin:0'><style>"
        "input { position: absolute; top: 0; width: 150px; height: 40px; }"
        "</style>"
        "<input id='a' style='left: 0'>"
        "<input id='b' style='left: 200px'>"
        "<script>"
        "var ends = '';"
        "[a, b].forEach(function(field) {"
        "  field.addEventListener('compositionend', function(e) {"
        "    ends += field.id + ':' + e.data + ' ';"
        "  });"
        "});"
        "a.focus();"
        "</script></body>");

    InputRouter& input = m_browser.inputRouter();
    input.textComposing("그");
    ASSERT_TRUE(runUntil([this] { return evaluate("a.value") == "그"; }));

    sendButton(ButtonPress, Button1, 275, 20);
    sendButton(ButtonRelease, Button1, 275, 20);
    ASSERT_TRUE(runUntil(
        [this] { return evaluate("document.activeElement.id") == "b"; }));

    // The input method may still commit the text that has stayed in the
    // first field. Other text is new input.
    input.textCommitted("그");
    input.textCommitted("가");
    EXPECT_TRUE(runUntil([this] { return evaluate("b.value") == "가"; }))
        << evaluate("b.value");
    EXPECT_EQ("그", evaluate("a.value"));
    EXPECT_EQ("a:그 b:가 ", evaluate("ends"));
}

TEST_F(ShellBrowserTest, CommaKeyReachesFocusedPage)
{
    open(
        "<body><input id='field'><script>"
        "var keys = [];"
        "onkeydown = onkeyup = function(e) {"
        "    keys.push(e.type + ':' + e.key);"
        "};"
        "field.focus();"
        "</script></body>");

    sendKey(KeyPress, XK_comma);
    sendKey(KeyRelease, XK_comma);
    ASSERT_TRUE(runUntil([this] { return evaluate("keys.length") == "2"; }));
    EXPECT_EQ("keydown:,|keyup:,", evaluate("keys.join('|')"));
}

TEST_F(ShellBrowserTest, KeypadKeysAreKeys)
{
    open(
        "<body><input id='field'><script>"
        "var keys = '';"
        "onkeydown = function(e) { keys += e.key + ' '; };"
        "field.focus();"
        "</script></body>");

    for (KeySym keysym : { XK_KP_Enter, XK_KP_Left, XK_KP_Home }) {
        sendKey(KeyPress, keysym);
        sendKey(KeyRelease, keysym);
    }
    EXPECT_TRUE(runUntil([this] {
        return evaluate("keys") == "Enter ArrowLeft Home ";
    })) << evaluate("keys");
    EXPECT_EQ("", evaluate("field.value"));
}

// A modifier that is held while a command moves the keys to another view
// is released in the view that saw it go down.
TEST_F(ShellBrowserTest, HeldModifierFollowsTheKeys)
{
    open(
        "<body><script>"
        "var keys = '';"
        "onkeydown = function(e) {"
        "  if (e.key == 'a') keys += 'a:' + e.ctrlKey + ' '; };"
        "</script></body>");
    TabModel::TabId first = m_browser.tabs().activeTab();

    sendKey(KeyPress, XK_Control_L);
    command(XK_t);
    sendKey(KeyRelease, XK_Control_L, ControlMask);
    ASSERT_TRUE(
        runUntil([this] { return m_browser.tabs().tabs().size() == 2; }));
    waitForActiveTab();

    ASSERT_TRUE(m_browser.activateTab(first));
    sendKey(KeyPress, XK_a);
    sendKey(KeyRelease, XK_a);
    EXPECT_TRUE(runUntil([&] {
        return evaluateIn(first, "keys") == "a:false ";
    })) << evaluateIn(first, "keys");
}

// The release of a modifier goes to whichever window has the keys by then.
TEST_F(ShellBrowserTest, ModifierIsReleasedWhenTheWindowLosesFocus)
{
    open(
        "<body><script>"
        "var keys = '';"
        "onkeydown = function(e) {"
        "  if (e.key == 'a') keys += 'a:' + e.ctrlKey + ' '; };"
        "</script></body>");

    sendKey(KeyPress, XK_Control_L);
    XEvent focus = {};
    focus.xfocus.type = FocusOut;
    focus.xfocus.mode = NotifyNormal;
    focus.xfocus.detail = NotifyNonlinear;
    send(focus, FocusChangeMask);
    sendKey(KeyPress, XK_a);
    sendKey(KeyRelease, XK_a);
    EXPECT_TRUE(runUntil([&] { return evaluate("keys") == "a:false "; }))
        << evaluate("keys");
}

// Input the engine has queued for a view must not outlive it.
TEST_F(ShellBrowserTest, ClosingTabWithQueuedInput)
{
    open("<body style='margin:0;background:%23ff0000'></body>");
    newTab(colorPage("00ff00"));

    // All in one batch of X events: keys and a pointer move for the page,
    // then the command that closes it.
    sendKey(KeyPress, XK_a);
    sendKey(KeyRelease, XK_a);
    XEvent motion = {};
    motion.xmotion.type = MotionNotify;
    motion.xmotion.x = 100;
    motion.xmotion.y = 100;
    motion.xmotion.same_screen = True;
    send(motion, PointerMotionMask);
    sendKey(KeyPress, XK_Control_L);
    command(XK_w);
    sendKey(KeyRelease, XK_Control_L, ControlMask);

    ASSERT_TRUE(
        runUntil([this] { return m_browser.tabs().tabs().size() == 1; }));
    EXPECT_TRUE(showsColor(0xff0000));

    // The same without the X events in between.
    TabModel::TabId tab = newTab(colorPage("00ff00"));
    LWE::WebContainer* container = m_browser.viewOf(tab)->container();
    container->DispatchKeyDownEvent(LWE::KeyValue::AKey);
    container->DispatchMouseMoveEvent(LWE::MouseButtonValue::NoButton,
                                      LWE::MouseButtonsValue::NoButtonDown, 10,
                                      10);
    ASSERT_TRUE(m_browser.closeTab(tab));
    EXPECT_TRUE(showsColor(0xff0000));

    // Every other kind of input the shell sends.
    tab = newTab(page("<body><input autofocus></body>"));
    container = m_browser.viewOf(tab)->container();
    const float point[] = { 10, 10 };
    const int id[] = { 0 };
    container->DispatchMouseDownEvent(LWE::MouseButtonValue::LeftButton,
                                      LWE::MouseButtonsValue::LeftButtonDown,
                                      10, 10);
    container->DispatchMouseUpEvent(LWE::MouseButtonValue::LeftButton,
                                    LWE::MouseButtonsValue::NoButtonDown, 10,
                                    10);
    container->DispatchMouseWheelEvent(10, 10, 1);
    container->DispatchTouchStartEvent(point, id, 1);
    container->DispatchTouchMoveEvent(point, id, 1);
    container->DispatchTouchEndEvent(point, id, 1);
    container->DispatchKeyPressEvent(LWE::KeyValue::AKey);
    container->DispatchKeyUpEvent(LWE::KeyValue::AKey);
    container->DispatchCompositionStartEvent("a");
    container->DispatchCompositionUpdateEvent("ab");
    container->DispatchCompositionEndEvent("abc");
    ASSERT_TRUE(m_browser.closeTab(tab));
    EXPECT_TRUE(showsColor(0xff0000));
}

// Destroying a view runs what is still queued for it, and with that the
// loop the window's events come from: a command can arrive while a tab is
// being closed. Whether this one does depends on when the X server
// delivers it; StripCommandArrivingWhileATabCloses always does.
TEST_F(ShellBrowserTest, CommandArrivingWhileATabCloses)
{
    open(colorPage("ff0000"));
    newTab(colorPage("00ff00"));
    TabModel::TabId last = newTab(colorPage("0000ff"));

    m_browser.viewOf(last)->container()->DispatchKeyDownEvent(
        LWE::KeyValue::AKey);
    // Closes the tab that is active once `last` is gone.
    command(XK_w);
    XSync(m_display, False);
    ASSERT_TRUE(m_browser.closeTab(last));

    ASSERT_TRUE(
        runUntil([this] { return m_browser.tabs().tabs().size() == 1; }));
    EXPECT_TRUE(showsColor(0xff0000));
}

TEST_F(ShellBrowserTest, LastTabClosedWhileAnotherCloses)
{
    open(colorPage("ff0000"));
    TabModel::TabId last = newTab(colorPage("00ff00"));

    command(XK_w);
    XSync(m_display, False);
    // Inside the loop and ahead of the command, as a close requested by
    // the tab strip is.
    struct Close {
        Browser& browser;
        TabModel::TabId tab;
        bool isDone;
    } close = { m_browser, last, false };
    g_idle_add_full(
        G_PRIORITY_HIGH,
        [](gpointer data) -> gboolean {
            Close* close = static_cast<Close*>(data);
            close->browser.viewOf(close->tab)
                ->container()
                ->DispatchKeyDownEvent(LWE::KeyValue::AKey);
            close->isDone = close->browser.closeTab(close->tab);
            return G_SOURCE_REMOVE;
        },
        &close, nullptr);

    auto start = std::chrono::steady_clock::now();
    m_browser.run(10);
    EXPECT_LT(std::chrono::steady_clock::now() - start,
              std::chrono::seconds(5));
    EXPECT_TRUE(close.isDone);
    EXPECT_TRUE(m_browser.tabs().tabs().empty());
}

TEST_F(ShellBrowserTest, RunEndsAtOnceWithoutTabs)
{
    open("<body></body>");
    ASSERT_TRUE(m_browser.closeTab(m_browser.tabs().activeTab()));

    auto start = std::chrono::steady_clock::now();
    m_browser.run(10);
    EXPECT_LT(std::chrono::steady_clock::now() - start,
              std::chrono::seconds(5));
}

TEST_F(ShellBrowserTest, FailedLoadStopsLoading)
{
    open("<body></body>");
    TabModel::TabId tab =
        m_browser.newTab("file:///nonexistent/starfish_browser_test.html");
    ASSERT_NE(TabModel::kNoTab, tab);
    EXPECT_TRUE(
        runUntil([&] { return !m_browser.tabs().tab(tab).isLoading; }, 5));
}

#if defined(__linux__) && defined(__x86_64__) && !defined(STARFISH_TIZEN)
TEST_F(ShellBrowserTest, DefaultUserAgentDescribesLinuxTarget)
{
    open("<body></body>");
    std::string userAgent = evaluate("navigator.userAgent");
    EXPECT_EQ(0u, userAgent.find("Mozilla/5.0 (X11; Linux x86_64; rv:"));
    EXPECT_NE(std::string::npos, userAgent.find(") Gecko/20100101 Firefox/"));
    EXPECT_NE(std::string::npos, userAgent.find(" Starfish/"));
    auto* container = m_browser.activeView()->container();
    EXPECT_EQ(userAgent, container->GetSettings().GetDefaultUserAgent());

    container->SetUserAgentString("ShellBrowserTest/1.0");
    EXPECT_EQ("ShellBrowserTest/1.0", evaluate("navigator.userAgent"));
    EXPECT_EQ(userAgent, container->GetSettings().GetDefaultUserAgent());

    container->SetUserAgentString("");
    EXPECT_EQ(userAgent, evaluate("navigator.userAgent"));
}
#endif

TEST_F(ShellBrowserTest, PageSettingsApplyToEveryTab)
{
    Browser::Options options;
    options.width = 400;
    options.height = 300;
    options.storageDir = "/tmp/starfish_storage/";
    options.hasUI = false;
    options.urls.push_back(page("<body></body>"));
    options.configurePageSettings = [](LWE::Settings& settings) {
        settings.SetUserAgentString("ShellBrowserTest/1.0");
    };
    ASSERT_TRUE(m_browser.init(options));
    waitForActiveTab();
    EXPECT_EQ("ShellBrowserTest/1.0", evaluate("navigator.userAgent"));

    newTab(page("<body></body>"));
    EXPECT_EQ("ShellBrowserTest/1.0", evaluate("navigator.userAgent"));
}

TEST_F(ShellBrowserTest, PageFollowsWindowSize)
{
    open("<body style='margin:0;background:%2300ff00'></body>");

    XResizeWindow(m_display, m_browser.window().nativeHandle(), 640, 480);
    XFlush(m_display);

    EXPECT_TRUE(runUntil([this] {
        return evaluate("innerWidth + 'x' + innerHeight") == "640x480";
    })) << evaluate("innerWidth + 'x' + innerHeight");
    EXPECT_EQ(640u, m_browser.window().width());
    // The grown part of the window shows the page too.
    EXPECT_TRUE(runUntil([this] {
        return windowPixel(0, 0) == 0x00ff00 &&
               windowPixel(639, 479) == 0x00ff00;
    }));
}

TEST_F(ShellBrowserTest, HiddenWindowStillRenders)
{
    Browser::Options options;
    options.width = 400;
    options.height = 300;
    options.isWindowVisible = false;
    options.hasUI = false;
    options.storageDir = "/tmp/starfish_storage/";
    options.urls.push_back(colorPage("00ff00"));
    ASSERT_TRUE(m_browser.init(options));
    waitForActiveTab();

    XWindowAttributes attributes;
    XGetWindowAttributes(m_display, m_browser.window().nativeHandle(),
                         &attributes);
    EXPECT_LT(attributes.x + attributes.width, 0);
    EXPECT_TRUE(attributes.override_redirect);
    EXPECT_EQ("400x300", evaluate("innerWidth + 'x' + innerHeight"));
}

TEST_F(ShellBrowserTest, DevicePixelRatioScalesPage)
{
    Browser::Options options;
    options.width = 400;
    options.height = 300;
    options.devicePixelRatio = 2;
    options.hasUI = false;
    options.storageDir = "/tmp/starfish_storage/";
    options.urls.push_back(
        page("<body style='margin:0;background:%2300ff00'>"
             "<div style='width:100px;height:100px;background:%23ff0000'>"
             "</div><script>var seen = '';"
             "onmousedown = function(e) {"
             "  seen = e.clientX + ',' + e.clientY; };"
             "</script></body>"));
    ASSERT_TRUE(m_browser.init(options));
    waitForActiveTab();

    // The window keeps its size in pixels; the page is half as large in
    // CSS pixels and drawn twice as big.
    EXPECT_EQ("200x150 2", evaluate("innerWidth + 'x' + innerHeight + ' ' + "
                                    "devicePixelRatio"));
    EXPECT_TRUE(runUntil([this] {
        return windowPixel(190, 190) == 0xff0000 &&
               windowPixel(210, 210) == 0x00ff00;
    }));

    sendButton(ButtonPress, Button1, 120, 80);
    sendButton(ButtonRelease, Button1, 120, 80);
    EXPECT_TRUE(runUntil([this] { return evaluate("seen") == "60,40"; }))
        << evaluate("seen");
}

TEST_F(ShellBrowserTest, TabKeepsItsFocusedElementInTheBackground)
{
    const char* form =
        "<body><input id='field'><script>"
        "field.focus();</script></body>";
    open(form);
    TabModel::TabId first = m_browser.tabs().activeTab();
    sendKey(KeyPress, XK_a);
    sendKey(KeyRelease, XK_a);
    ASSERT_TRUE(runUntil([this] { return evaluate("field.value") == "a"; }));

    TabModel::TabId second = newTab(page(form));
    sendKey(KeyPress, XK_x);
    sendKey(KeyRelease, XK_x);
    ASSERT_TRUE(runUntil([this] { return evaluate("field.value") == "x"; }));

    // Back in the first tab the caret is still in its field.
    m_browser.activateTab(first);
    sendKey(KeyPress, XK_b);
    sendKey(KeyRelease, XK_b);
    EXPECT_TRUE(runUntil([this] { return evaluate("field.value") == "ab"; }))
        << evaluate("field.value");
    EXPECT_EQ("x", evaluateIn(second, "field.value"));
}

TEST_F(ShellBrowserTest, CloseRequestEndsTheLoop)
{
    open("<body></body>");

    XEvent event = {};
    event.xclient.type = ClientMessage;
    event.xclient.message_type = XInternAtom(m_display, "WM_PROTOCOLS", False);
    event.xclient.format = 32;
    event.xclient.data.l[0] = XInternAtom(m_display, "WM_DELETE_WINDOW", False);
    send(event, NoEventMask);

    auto start = std::chrono::steady_clock::now();
    // Without the close request this would run for the full ten seconds.
    m_browser.run(10);
    EXPECT_LT(std::chrono::steady_clock::now() - start,
              std::chrono::seconds(5));
}

TEST_F(ShellBrowserTest, ShowsTheActiveTab)
{
    open("<body style='margin:0;background:%23ff0000'></body>");
    TabModel::TabId red = m_browser.tabs().activeTab();
    TabModel::TabId green = newTab(colorPage("00ff00"));
    TabModel::TabId blue = newTab(colorPage("0000ff"));

    EXPECT_EQ(blue, m_browser.tabs().activeTab());
    EXPECT_TRUE(showsColor(0x0000ff));

    EXPECT_TRUE(m_browser.activateTab(red));
    EXPECT_TRUE(showsColor(0xff0000));
    EXPECT_TRUE(m_browser.activateTab(green));
    EXPECT_TRUE(showsColor(0x00ff00));
    EXPECT_FALSE(m_browser.activateTab(blue + 100));

    // Closing the shown tab brings up its neighbour.
    EXPECT_TRUE(m_browser.closeTab(green));
    EXPECT_EQ(blue, m_browser.tabs().activeTab());
    EXPECT_TRUE(showsColor(0x0000ff));
    EXPECT_EQ(nullptr, m_browser.viewOf(green));
    EXPECT_FALSE(m_browser.closeTab(green));
}

TEST_F(ShellBrowserTest, KeyboardCommandsDriveTabs)
{
    open(
        "<body style='margin:0;background:%23ff0000'><script>"
        "var keys = '';"
        "onkeydown = function(e) { keys += e.key; };"
        "</script></body>");
    TabModel::TabId first = m_browser.tabs().activeTab();

    command(XK_t);
    ASSERT_TRUE(
        runUntil([this] { return m_browser.tabs().tabs().size() == 2; }));
    TabModel::TabId second = m_browser.tabs().activeTab();
    EXPECT_NE(first, second);
    waitForActiveTab();
    EXPECT_TRUE(showsColor(0xffffff));

    command(XK_Tab);
    EXPECT_TRUE(
        runUntil([&] { return m_browser.tabs().activeTab() == first; }));
    EXPECT_TRUE(showsColor(0xff0000));
    // Past the last tab comes the first, and the other way round.
    command(XK_ISO_Left_Tab, ControlMask | ShiftMask);
    EXPECT_TRUE(
        runUntil([&] { return m_browser.tabs().activeTab() == second; }));
    command(XK_Next);
    EXPECT_TRUE(
        runUntil([&] { return m_browser.tabs().activeTab() == first; }));
    command(XK_Prior);
    EXPECT_TRUE(
        runUntil([&] { return m_browser.tabs().activeTab() == second; }));

    command(XK_w);
    ASSERT_TRUE(
        runUntil([this] { return m_browser.tabs().tabs().size() == 1; }));
    EXPECT_EQ(first, m_browser.tabs().activeTab());
    EXPECT_TRUE(showsColor(0xff0000));

    // The page saw the Control key but none of the command keys.
    sendKey(KeyPress, XK_x);
    sendKey(KeyRelease, XK_x);
    EXPECT_TRUE(runUntil([this] { return evaluate("keys") == "x"; }))
        << evaluate("keys");
}

TEST_F(ShellBrowserTest, InputGoesToTheActiveTabOnly)
{
    const char* recorder =
        "<body style='margin:0'><script>"
        "var seen = '';"
        "onmousedown = function() { seen += 'click '; };"
        "onkeydown = function(e) { seen += e.key; };"
        "</script></body>";
    open(recorder);
    TabModel::TabId first = m_browser.tabs().activeTab();
    TabModel::TabId second = newTab(page(recorder));

    sendButton(ButtonPress, Button1, 200, 200);
    sendButton(ButtonRelease, Button1, 200, 200);
    sendKey(KeyPress, XK_a);
    sendKey(KeyRelease, XK_a);
    EXPECT_TRUE(runUntil([&] {
        return evaluateIn(second, "seen") == "click a";
    })) << evaluateIn(second, "seen");
    EXPECT_EQ("", evaluateIn(first, "seen"));

    m_browser.activateTab(first);
    sendKey(KeyPress, XK_b);
    sendKey(KeyRelease, XK_b);
    EXPECT_TRUE(runUntil([&] { return evaluateIn(first, "seen") == "b"; }))
        << evaluateIn(first, "seen");
    EXPECT_EQ("click a", evaluateIn(second, "seen"));
}

TEST_F(ShellBrowserTest, BackgroundTabStopsAnimating)
{
    open(
        "<body><script>"
        "var ticks = 0;"
        "(function tick() { ticks++; requestAnimationFrame(tick); })();"
        "</script></body>");
    TabModel::TabId animated = m_browser.tabs().activeTab();
    ASSERT_TRUE(runUntil(
        [&] { return std::stoi(evaluateIn(animated, "String(ticks)")) > 5; }));

    newTab(colorPage("00ff00"));
    // A frame already under way may still finish.
    runUntil([] { return false; }, 0.3);
    int ticksWhenHidden = std::stoi(evaluateIn(animated, "String(ticks)"));
    runUntil([] { return false; }, 0.5);
    EXPECT_EQ(ticksWhenHidden,
              std::stoi(evaluateIn(animated, "String(ticks)")));

    m_browser.activateTab(animated);
    EXPECT_TRUE(runUntil([&] {
        return std::stoi(evaluateIn(animated, "String(ticks)")) >
               ticksWhenHidden + 5;
    }));
}

TEST_F(ShellBrowserTest, BackgroundTabCatchesUpWithWindowSize)
{
    open("<body style='margin:0;background:%23ff0000'></body>");
    TabModel::TabId red = m_browser.tabs().activeTab();
    newTab(colorPage("00ff00"));

    XResizeWindow(m_display, m_browser.window().nativeHandle(), 640, 480);
    XFlush(m_display);
    ASSERT_TRUE(runUntil([this] {
        return evaluate("innerWidth + 'x' + innerHeight") == "640x480";
    }));

    m_browser.activateTab(red);
    EXPECT_TRUE(runUntil([this] {
        return evaluate("innerWidth + 'x' + innerHeight") == "640x480" &&
               windowPixel(0, 0) == 0xff0000 &&
               windowPixel(639, 479) == 0xff0000;
    })) << evaluate("innerWidth + 'x' + innerHeight");
}

TEST_F(ShellBrowserTest, TabsOpenAndCloseRepeatedly)
{
    open("<body style='margin:0;background:%23ff0000'></body>");
    TabModel::TabId first = m_browser.tabs().activeTab();

    for (int i = 0; i < 20; i++) {
        TabModel::TabId tab = m_browser.newTab(colorPage("00ff00"));
        ASSERT_NE(TabModel::kNoTab, tab);
        // Every other tab is closed before it has loaded or drawn.
        if (i % 2) {
            waitForActiveTab();
        }
        ASSERT_TRUE(m_browser.closeTab(tab));
    }

    EXPECT_EQ(first, m_browser.tabs().activeTab());
    EXPECT_EQ(1u, m_browser.tabs().tabs().size());
    EXPECT_TRUE(showsColor(0xff0000));
    // The surviving page still draws new frames.
    evaluate("document.body.style.background = '#0000ff'");
    EXPECT_TRUE(showsColor(0x0000ff));
}

// With software GL a view's texture is ordinary memory, about 3.7 MB at
// this size. A closed tab that keeps its texture shows up as resident
// memory that never comes back.
TEST_F(ShellBrowserTest, ClosedTabsReturnTheirTextures)
{
    auto residentMB = [] {
        long pages = 0, resident = 0;
        FILE* file = fopen("/proc/self/statm", "r");
        if (file) {
            if (fscanf(file, "%ld %ld", &pages, &resident) != 2) {
                resident = 0;
            }
            fclose(file);
        }
        return resident * sysconf(_SC_PAGESIZE) / (1024 * 1024);
    };

    open("<body></body>", 1280, 720);
    // One round first, so what the engine allocates once is not counted.
    for (int i = 0; i < 10; i++) {
        ASSERT_TRUE(m_browser.closeTab(newTab("about:blank")));
    }
    runUntil([] { return false; }, 2);
    long before = residentMB();

    for (int i = 0; i < 30; i++) {
        ASSERT_TRUE(m_browser.closeTab(newTab("about:blank")));
    }
    // 30 leaked textures are 110 MB. Freed memory may take a while to
    // leave the process, hence the wait.
    EXPECT_TRUE(runUntil([&] { return residentMB() - before < 50; }, 30))
        << "grew by " << residentMB() - before << " MB";
}

TEST_F(ShellBrowserTest, ClosingTheLastTabEndsTheLoop)
{
    open("<body></body>");

    command(XK_w);
    auto start = std::chrono::steady_clock::now();
    m_browser.run(10);
    EXPECT_LT(std::chrono::steady_clock::now() - start,
              std::chrono::seconds(5));
    EXPECT_TRUE(m_browser.tabs().tabs().empty());
}

// The same browser with its tab strip and toolbar, which sit in the top
// 76 pixels of the window.
class ShellBrowserUITest : public ShellBrowserTest {
protected:
    enum { kUIHeight = 76 };

    ShellBrowserUITest()
    {
        m_hasUI = true;
    }

    void openWithUI(const std::string& url)
    {
        Browser::Options options;
        options.width = 800;
        options.height = 400;
        options.storageDir = "/tmp/starfish_storage/";
        options.urls.push_back(url);
        ASSERT_TRUE(m_browser.init(options));
        ASSERT_TRUE(m_browser.uiView());
        waitForActiveTab();
        ASSERT_TRUE(waitForUI("tabCount()", "1"));
    }

    static std::string titledPage(const std::string& title,
                                  const std::string& color)
    {
        return page("<title>" + title +
                    "</title><body style='margin:0;background:%23" + color +
                    "'><script>var keys = '';"
                    "onkeydown = function(e) { keys += e.key; };"
                    "</script></body>");
    }

    std::string evaluateUI(const std::string& script)
    {
        // Helpers for the expressions the tests ask the UI page.
        const char* helpers =
            "function tabCount() {"
            "  return String(document.querySelectorAll('.tab').length); }"
            "function activeTitle() {"
            "  var e = document.querySelector('.tab.active .title');"
            "  return e ? e.textContent : ''; }"
            "function center(selector) {"
            "  var r = document.querySelector(selector)"
            "      .getBoundingClientRect();"
            "  return Math.round(r.left + r.width / 2) + ',' +"
            "      Math.round(r.top + r.height / 2); }";
        return m_browser.uiView()->container()->EvaluateJavaScript(
            std::string(helpers) + script);
    }

    bool waitForUI(const std::string& script, const std::string& expected)
    {
        return runUntil([&] { return evaluateUI(script) == expected; }, 5);
    }

    // A real click in the middle of an element of the UI page.
    void clickUI(const std::string& selector)
    {
        std::string position = evaluateUI("center(\"" + selector + "\")");
        size_t comma = position.find(',');
        ASSERT_NE(std::string::npos, comma) << position;
        int x = std::stoi(position.substr(0, comma));
        int y = std::stoi(position.substr(comma + 1));
        sendButton(ButtonPress, Button1, x, y);
        sendButton(ButtonRelease, Button1, x, y);
    }

    void press(KeySym keysym, unsigned state = 0)
    {
        sendKey(KeyPress, keysym, state);
        sendKey(KeyRelease, keysym, state);
    }

    const TabModel::Tab& activeTab()
    {
        return m_browser.tabs().tab(m_browser.tabs().activeTab());
    }
};

// Commands, pointer and key input, resizes and navigations in an arbitrary
// order and without waiting for one to finish before the next: nothing may
// bring the browser down or leave it unable to show a page.
TEST_F(ShellBrowserUITest, RandomInputKeepsTheBrowserWorking)
{
    openWithUI(titledPage("One", "ff0000"));
    // A fixed seed, so a failure can be run again.
    std::mt19937 random(1);
    auto pick = [&random](int n) { return static_cast<int>(random() % n); };
    const std::string pages[] = {
        titledPage("Plain", "00ff00"),
        page("<title>Text</title><body><input autofocus><textarea></textarea>"
             "<p>Some text to lay out and paint.</p><div style='height:3000px'>"
             "tall</div></body>"),
        page("<title>Anim</title><body><div id=d style='width:50px;height:50px;"
             "background:blue;position:absolute'></div><script>var x=0;"
             "function f(){x=(x+3)%25300;d.style.left=x+'px';"
             "requestAnimationFrame(f);}f();setInterval(function(){"
             "document.title='t'+x;},30);</script></body>"),
        "about:blank",
    };
    int width = 800, height = 400;
    for (int i = 0; i < 400; i++) {
        size_t tabs = m_browser.tabs().tabs().size();
        int action = pick(11);
        ASSERT_GT(tabs, 0u) << "after " << i << " actions";
        switch (action) {
        case 0:
            if (tabs < 8) {
                command(XK_t);
            }
            break;
        case 1:
            // Not down to the last tab, also if a click on a close button
            // is still on its way.
            if (tabs > 2) {
                command(XK_w);
            }
            break;
        case 2:
            command(XK_Tab);
            break;
        case 3:
            width = 300 + pick(700);
            height = 200 + pick(500);
            XResizeWindow(m_display, m_browser.window().nativeHandle(), width,
                          height);
            XFlush(m_display);
            break;
        case 4: {
            int x = pick(width), y = pick(height);
            if (y < kUIHeight && tabs <= 2) {
                break;
            }
            sendButton(ButtonPress, 1, x, y);
            sendButton(ButtonRelease, 1, x, y);
            break;
        }
        case 5:
            sendKey(KeyPress, XK_a);
            sendKey(KeyRelease, XK_a);
            break;
        case 6: {
            XEvent motion = {};
            motion.xmotion.type = MotionNotify;
            motion.xmotion.x = pick(width);
            motion.xmotion.y = pick(height);
            motion.xmotion.same_screen = True;
            send(motion, PointerMotionMask);
            break;
        }
        case 7: {
            int x = pick(width), y = kUIHeight + pick(100);
            unsigned button = 4 + pick(2);
            sendButton(ButtonPress, button, x, y);
            sendButton(ButtonRelease, button, x, y);
            break;
        }
        case 8:
            command(XK_l);
            break;
        case 9:
            if (m_browser.activeView()) {
                m_browser.activeView()->container()->LoadURL(pages[pick(4)]);
            }
            break;
        case 10:
            if (tabs < 8) {
                m_browser.newTab(pages[pick(4)]);
            }
            break;
        }
        m_browser.run(0.005 + pick(3) * 0.01);
    }

    XResizeWindow(m_display, m_browser.window().nativeHandle(), 800, 400);
    XFlush(m_display);
    newTab(titledPage("Last", "00ff00"));
    EXPECT_TRUE(
        runUntil([this] { return windowPixel(400, 300) == 0x00ff00; }, 10));
    EXPECT_TRUE(waitForUI("activeTitle()", "Last"));
}

TEST_F(ShellBrowserUITest, ShowsStripAbovePage)
{
    std::string url = titledPage("First", "00ff00");
    openWithUI(url);

    EXPECT_TRUE(waitForUI("activeTitle()", "First"));
    // The engine reports the URL percent-encoded.
    EXPECT_EQ(0, activeTab().url.find("data:text/html,"));
    EXPECT_EQ(activeTab().url, evaluateUI("address.value"));
    EXPECT_EQ("800x76", evaluateUI("innerWidth + 'x' + innerHeight"));
    EXPECT_EQ("800x324", evaluate("innerWidth + 'x' + innerHeight"));

    EXPECT_TRUE(runUntil([this] {
        // The strip's background, then the page from the strip's lower
        // edge to the bottom of the window.
        return windowPixel(790, 3) == 0xdee1e6 &&
               windowPixel(400, kUIHeight + 1) == 0x00ff00 &&
               windowPixel(400, 399) == 0x00ff00;
    }));
}

TEST_F(ShellBrowserUITest, PageSeesPositionsRelativeToItself)
{
    openWithUI(
        page("<body style='margin:0'><script>"
             "var seen = '';"
             "onmousedown = function(e) {"
             "  seen = e.clientX + ',' + e.clientY; };"
             "</script></body>"));

    sendButton(ButtonPress, Button1, 120, kUIHeight + 80);
    sendButton(ButtonRelease, Button1, 120, kUIHeight + 80);
    EXPECT_TRUE(runUntil([this] { return evaluate("seen") == "120,80"; }))
        << evaluate("seen");
}

TEST_F(ShellBrowserUITest, NewTabButtonOpensTabAndFocusesAddress)
{
    openWithUI(titledPage("First", "00ff00"));
    TabModel::TabId first = m_browser.tabs().activeTab();

    clickUI("#new-tab");
    ASSERT_TRUE(waitForUI("tabCount()", "2"));
    EXPECT_NE(first, m_browser.tabs().activeTab());
    EXPECT_TRUE(waitForUI("document.activeElement.id", "address"));
    EXPECT_EQ("", evaluateUI("address.value"));

    // Typing goes to the address bar, not to a page.
    press(XK_a);
    press(XK_b);
    EXPECT_TRUE(waitForUI("address.value", "ab"))
        << evaluateUI("address.value");
    EXPECT_EQ("", evaluateIn(first, "keys"));
}

TEST_F(ShellBrowserUITest, AddressBarNavigatesActiveTab)
{
    openWithUI(titledPage("First", "00ff00"));

    press(XK_l, ControlMask);
    ASSERT_TRUE(waitForUI("document.activeElement.id", "address"));
    std::string target = titledPage("Second", "0000ff");
    evaluateUI("address.value = \"" + target + "\"");
    press(XK_Return);

    EXPECT_TRUE(runUntil([&] { return activeTab().title == "Second"; }));
    EXPECT_TRUE(waitForUI("activeTitle()", "Second"));
    EXPECT_TRUE(waitForUI("address.value", activeTab().url));
    EXPECT_TRUE(runUntil([this] { return windowPixel(400, 300) == 0x0000ff; }));

    // The page has the keyboard again.
    press(XK_x);
    EXPECT_TRUE(runUntil([this] { return evaluate("keys") == "x"; }))
        << evaluate("keys");
}

TEST_F(ShellBrowserUITest, TypedHostNameGetsAScheme)
{
    openWithUI(titledPage("First", "00ff00"));

    press(XK_l, ControlMask);
    ASSERT_TRUE(waitForUI("document.activeElement.id", "address"));
    evaluateUI("address.value = 'host.invalid/path'");
    press(XK_Return);

    EXPECT_TRUE(runUntil([&] {
        return activeTab().url == "http://host.invalid/path";
    })) << activeTab().url;
}

// Only a scheme at the start counts; a URL inside the query does not make
// the text a URL, and neither does a port.
TEST_F(ShellBrowserUITest, TypedTextWithInnerURLGetsAScheme)
{
    openWithUI(titledPage("First", "00ff00"));

    press(XK_l, ControlMask);
    ASSERT_TRUE(waitForUI("document.activeElement.id", "address"));
    evaluateUI("address.value = 'host.invalid:8000/?next=http://a.invalid/'");
    press(XK_Return);

    EXPECT_TRUE(runUntil([&] {
        return activeTab().url ==
               "http://host.invalid:8000/?next=http://a.invalid/";
    })) << activeTab().url;
}

TEST_F(ShellBrowserUITest, TabStripSwitchesAndClosesTabs)
{
    openWithUI(titledPage("First", "ff0000"));
    TabModel::TabId first = m_browser.tabs().activeTab();
    TabModel::TabId second = newTab(titledPage("Second", "0000ff"));
    ASSERT_TRUE(waitForUI("tabCount()", "2"));
    ASSERT_TRUE(waitForUI("activeTitle()", "Second"));

    clickUI(".tab[data-tab='" + std::to_string(first) + "'] .title");
    EXPECT_TRUE(
        runUntil([&] { return m_browser.tabs().activeTab() == first; }));
    EXPECT_TRUE(waitForUI("activeTitle()", "First"));
    EXPECT_TRUE(runUntil([this] { return windowPixel(400, 300) == 0xff0000; }));

    clickUI(".tab[data-tab='" + std::to_string(first) + "'] .close");
    EXPECT_TRUE(runUntil([&] { return !m_browser.tabs().hasTab(first); }));
    EXPECT_EQ(second, m_browser.tabs().activeTab());
    EXPECT_TRUE(waitForUI("tabCount()", "1"));
    EXPECT_TRUE(waitForUI("activeTitle()", "Second"));
    EXPECT_TRUE(runUntil([this] { return windowPixel(400, 300) == 0x0000ff; }));
}

TEST_F(ShellBrowserUITest, BackAndForwardButtons)
{
    openWithUI(titledPage("First", "ff0000"));
    EXPECT_EQ("true", evaluateUI("String(back.disabled)"));

    m_browser.activeView()->container()->LoadURL(
        titledPage("Second", "0000ff"));
    ASSERT_TRUE(runUntil([&] { return activeTab().title == "Second"; }));
    ASSERT_TRUE(waitForUI("String(back.disabled)", "false"));
    EXPECT_EQ("true", evaluateUI("String(forward.disabled)"));

    clickUI("#back");
    EXPECT_TRUE(runUntil([&] { return activeTab().title == "First"; }))
        << activeTab().title;
    EXPECT_EQ("First", evaluate("document.title"));
    EXPECT_TRUE(runUntil([this] { return windowPixel(400, 300) == 0xff0000; }));
    EXPECT_TRUE(waitForUI("String(forward.disabled)", "false"));
    EXPECT_TRUE(waitForUI("String(back.disabled)", "true"));

    clickUI("#forward");
    EXPECT_TRUE(runUntil([&] { return activeTab().title == "Second"; }))
        << activeTab().title;
    EXPECT_TRUE(runUntil([this] { return windowPixel(400, 300) == 0x0000ff; }));
}

TEST_F(ShellBrowserUITest, ReloadButton)
{
    openWithUI(titledPage("First", "ff0000"));
    evaluate("document.title = 'Changed'; window.marker = 1");

    clickUI("#reload");
    EXPECT_TRUE(runUntil([this] {
        return evaluate("String(window.marker) + document.title") ==
               "undefinedFirst";
    })) << evaluate("String(window.marker) + document.title");
}

TEST_F(ShellBrowserUITest, StripFollowsWindowWidth)
{
    openWithUI(titledPage("First", "00ff00"));

    XResizeWindow(m_display, m_browser.window().nativeHandle(), 1000, 500);
    XFlush(m_display);
    EXPECT_TRUE(waitForUI("innerWidth + 'x' + innerHeight", "1000x76"));
    EXPECT_TRUE(runUntil([this] {
        return evaluate("innerWidth + 'x' + innerHeight") == "1000x424" &&
               windowPixel(990, 3) == 0xdee1e6 &&
               windowPixel(990, 490) == 0x00ff00;
    }));
}

TEST_F(ShellBrowserUITest, StripScalesWithDevicePixelRatio)
{
    Browser::Options options;
    options.width = 800;
    options.height = 400;
    options.devicePixelRatio = 2;
    options.storageDir = "/tmp/starfish_storage/";
    options.urls.push_back(titledPage("First", "00ff00"));
    ASSERT_TRUE(m_browser.init(options));
    waitForActiveTab();

    EXPECT_TRUE(waitForUI("innerWidth + 'x' + innerHeight", "400x76"));
    EXPECT_EQ("400x124", evaluate("innerWidth + 'x' + innerHeight"));
    EXPECT_TRUE(runUntil([this] {
        return windowPixel(790, 6) == 0xdee1e6 &&
               windowPixel(400, 2 * kUIHeight + 1) == 0x00ff00;
    }));
}

// Destroying the views runs the main loop, and with it a command that was
// still waiting for its turn.
TEST_F(ShellBrowserUITest, CommandQueuedWhenTheBrowserEnds)
{
    openWithUI(titledPage("First", "00ff00"));

    evaluateUI("shell.newTab('')");
    // Something queued for each view, so that destroying it has work to
    // finish.
    m_browser.activeView()->container()->DispatchKeyDownEvent(
        LWE::KeyValue::AKey);
    m_browser.uiView()->container()->DispatchKeyDownEvent(LWE::KeyValue::AKey);
    // The browser ends with the test.
}

// The strip is sent a tab's new state while the button is held on its
// close button; the click must still count.
TEST_F(ShellBrowserUITest, CloseButtonWorksWhileTheTabUpdates)
{
    openWithUI(titledPage("First", "00ff00"));
    TabModel::TabId second = newTab(titledPage("Second", "0000ff"));
    ASSERT_TRUE(waitForUI("tabCount()", "2"));

    std::string id = std::to_string(second);
    std::string position =
        evaluateUI("center(\".tab[data-tab='" + id + "'] .close\")");
    size_t comma = position.find(',');
    ASSERT_NE(std::string::npos, comma) << position;
    int x = std::stoi(position.substr(0, comma));
    int y = std::stoi(position.substr(comma + 1));

    sendButton(ButtonPress, 1, x, y);
    runUntil([] { return false; }, 0.2);
    evaluateUI("browserUI.tabUpdated({id:" + id +
               ",url:'u',title:'Renamed',isLoading:true,canGoBack:false,"
               "canGoForward:false})");
    ASSERT_TRUE(waitForUI("activeTitle()", "Renamed"));
    sendButton(ButtonRelease, 1, x, y);

    EXPECT_TRUE(waitForUI("tabCount()", "1"));
}

// Titles come from pages; whatever is in one reaches the strip as text.
TEST_F(ShellBrowserUITest, TitleWithScriptSyntaxIsShownAsText)
{
    openWithUI(titledPage("First", "00ff00"));
    // a"b\c'</script><b> and the line separator U+2028, which ends a line
    // in script source.
    newTab(
        page("<title>a%22b%5Cc'%3C/script%3E%3Cb%3E%E2%80%A8z</title>"
             "<body></body>"));
    EXPECT_TRUE(waitForUI("encodeURIComponent(activeTitle())",
                          "a%22b%5Cc'%3C%2Fscript%3E%3Cb%3E%E2%80%A8z"))
        << evaluateUI("encodeURIComponent(activeTitle())");
    EXPECT_EQ("2", evaluateUI("tabCount()"));
}

// A command of the strip waits for its turn on the main loop, which a
// closing tab runs: the second close happens inside the first.
TEST_F(ShellBrowserUITest, StripCommandArrivingWhileATabCloses)
{
    openWithUI(titledPage("First", "00ff00"));
    TabModel::TabId second = newTab(titledPage("Second", "0000ff"));
    TabModel::TabId third = newTab(titledPage("Third", "ff0000"));
    ASSERT_TRUE(waitForUI("tabCount()", "3"));

    evaluateUI("shell.closeTab('" + std::to_string(second) + "')");
    m_browser.viewOf(third)->container()->DispatchKeyDownEvent(
        LWE::KeyValue::AKey);
    ASSERT_TRUE(m_browser.closeTab(third));
    EXPECT_EQ(1u, m_browser.tabs().tabs().size());

    EXPECT_TRUE(waitForUI("tabCount()", "1"));
    EXPECT_TRUE(waitForUI("activeTitle()", "First"));
    EXPECT_TRUE(
        runUntil([this] { return windowPixel(400, 300) == 0x00ff00; }, 5));
}

// The input method is on for the view that has the keys, when that view
// has a text field focused; what other views report does not change it.
TEST_F(ShellBrowserUITest, InputMethodFollowsTheFocusedView)
{
    openWithUI(page("<title>Form</title><body><input id='i'></body>"));
    TabModel::TabId first = m_browser.tabs().activeTab();
    auto isActive = [this] { return m_browser.window().isInputMethodActive(); };
    auto isInactive = [this] {
        return !m_browser.window().isInputMethodActive();
    };

    EXPECT_TRUE(runUntil(isInactive, 5));
    evaluate("i.focus()");
    EXPECT_TRUE(runUntil(isActive, 5));

    // A tab without a text field takes the keys.
    TabModel::TabId second = newTab(titledPage("Second", "0000ff"));
    EXPECT_TRUE(runUntil(isInactive, 5));
    ASSERT_TRUE(m_browser.activateTab(first));
    EXPECT_TRUE(runUntil(isActive, 5));

    // A navigation in the background tab ends its text input, not ours.
    evaluateIn(second, "location.reload()");
    runUntil([] { return false; }, 1);
    EXPECT_TRUE(isActive());

    // The address field is a text field of the strip's view.
    command(XK_l);
    ASSERT_TRUE(waitForUI("document.activeElement.id", "address"));
    EXPECT_TRUE(runUntil(isActive, 5));
}

TEST_F(ShellBrowserUITest, CompositionEndsInTheViewThatLosesTheKeys)
{
    openWithUI(
        page("<title>Form</title><body><input id='i'><script>"
             "var ends = '';"
             "i.addEventListener('compositionend', function(e) {"
             "  ends += '[' + e.data + ']';"
             "});"
             "</script></body>"));
    evaluate("i.focus()");
    InputRouter& input = m_browser.inputRouter();
    input.textComposing("그");
    ASSERT_TRUE(runUntil([this] { return evaluate("i.value") == "그"; }));

    command(XK_l);
    ASSERT_TRUE(waitForUI("document.activeElement.id", "address"));
    EXPECT_TRUE(runUntil([this] { return evaluate("ends") == "[그]"; }))
        << evaluate("ends");
    EXPECT_EQ("그", evaluate("i.value"));

    // The views share the input method, which may still commit the text
    // that has stayed in the page. Other text is new input.
    input.textCommitted("그");
    input.textCommitted("가");
    EXPECT_TRUE(waitForUI("String(address.value.indexOf('가') >= 0)", "true"))
        << evaluateUI("address.value");
    EXPECT_EQ("false", evaluateUI("String(address.value.indexOf('그') >= 0)"));
    EXPECT_EQ("[그]", evaluate("ends"));
}

TEST_F(ShellBrowserUITest, StripDoesNotNavigateAway)
{
    openWithUI(titledPage("First", "00ff00"));

    evaluateUI("location.href = 'about:blank'");
    runUntil([] { return false; }, 0.5);
    EXPECT_EQ("1", evaluateUI("tabCount()"));
}

TEST_F(ShellBrowserUITest, PageCannotReachShellCommands)
{
    openWithUI(titledPage("First", "00ff00"));
    EXPECT_EQ("undefined", evaluate("typeof shell"));
    EXPECT_EQ("object", evaluateUI("typeof shell"));
}

// The console panel: a view along the bottom of the window that shows
// what the page of the active tab wrote to its console and runs script
// in that page.
class ShellBrowserConsoleTest : public ShellBrowserUITest {
protected:
    // A page that says `message` on its console while it loads and keeps
    // a few things for typed lines to use.
    static std::string loggingPage(const std::string& message)
    {
        return page(
            "<body style='margin:0;background:%2300ff00'><script>"
            "var seven = 7; var keys = '';"
            "onkeydown = function(e) { keys += e.key; };"
            "function speak() { console.log('said'); return 1; }"
            "console.log('" +
            message + "');</script></body>");
    }

    void openConsole()
    {
        press(XK_F12);
        ASSERT_TRUE(runUntil([this] {
            return m_browser.isConsoleOpen() && m_browser.consoleView() &&
                   m_browser.consoleView()->hasFrame() &&
                   evaluateConsole("typeof consoleUI") == "object";
        }));
    }

    std::string evaluateConsole(const std::string& script)
    {
        // Helpers for the expressions the tests ask the console page.
        // An entry is told as "kind:text"; tail(n) gives the last n.
        const char* helpers =
            "function tail(count) {"
            "  var all = document.querySelectorAll('.entry'), told = [];"
            "  for (var i = Math.max(0, all.length - count);"
            "       i < all.length; i++) {"
            "    told.push(all[i].className.slice(6) + ':' +"
            "              all[i].textContent); }"
            "  return told.join('|'); }"
            "function count() {"
            "  return String(document.querySelectorAll('.entry').length); }"
            "function center(selector) {"
            "  var r = document.querySelector(selector)"
            "      .getBoundingClientRect();"
            "  return Math.round(r.left + r.width / 2) + ',' +"
            "      Math.round(r.top + r.height / 2); }";
        return m_browser.consoleView()->container()->EvaluateJavaScript(
            std::string(helpers) + script);
    }

    bool waitForConsole(const std::string& script, const std::string& expected)
    {
        return runUntil([&] { return evaluateConsole(script) == expected; }, 5);
    }

    // A real click in the middle of an element of the console page.
    void clickConsole(const std::string& selector)
    {
        std::string position = evaluateConsole("center(\"" + selector + "\")");
        size_t comma = position.find(',');
        ASSERT_NE(std::string::npos, comma) << position;
        const View::Rect& rect = m_browser.consoleView()->rect();
        int x = rect.x + std::stoi(position.substr(0, comma));
        int y = rect.y + std::stoi(position.substr(comma + 1));
        sendButton(ButtonPress, Button1, x, y);
        sendButton(ButtonRelease, Button1, x, y);
    }

    // The line as the panel sends it, without typing it key by key.
    void runLine(const std::string& source)
    {
        evaluateConsole("shell.evaluate(\"" + source + "\")");
    }

    void type(const char* letters)
    {
        for (const char* letter = letters; *letter; letter++) {
            press(XK_a + (*letter - 'a'));
        }
    }
};

TEST_F(ShellBrowserConsoleTest, F12OpensAndClosesThePanel)
{
    openWithUI(loggingPage("hello"));
    EXPECT_FALSE(m_browser.isConsoleOpen());
    // No view is made for a panel nobody opened.
    EXPECT_EQ(nullptr, m_browser.consoleView());
    EXPECT_EQ(400u - kUIHeight, m_browser.activeView()->rect().height);

    openConsole();
    // The window is short, so the panel gets half of what the strip
    // leaves and the page the rest.
    unsigned half = (400 - kUIHeight) / 2;
    EXPECT_EQ(half, m_browser.consoleView()->rect().height);
    EXPECT_EQ(400 - static_cast<int>(half), m_browser.consoleView()->rect().y);
    EXPECT_EQ(400u - kUIHeight - half, m_browser.activeView()->rect().height);
    // The panel is white, the page above it still green.
    EXPECT_TRUE(runUntil([this] {
        return windowPixel(700, 300) == 0xffffff &&
               windowPixel(400, 100) == 0x00ff00;
    })) << std::hex
        << windowPixel(700, 300) << " " << windowPixel(400, 100);

    press(XK_F12);
    EXPECT_TRUE(runUntil([this] { return !m_browser.isConsoleOpen(); }));
    EXPECT_EQ(400u - kUIHeight, m_browser.activeView()->rect().height);
    EXPECT_TRUE(runUntil([this] { return windowPixel(700, 300) == 0x00ff00; }));
    // The page does not see the key that drives the panel.
    EXPECT_EQ("", evaluate("keys"));
}

TEST_F(ShellBrowserConsoleTest, ConsolePanelMatchesBuild)
{
    openWithUI(loggingPage("ready"));
    openConsole();
    ASSERT_TRUE(waitForConsole("tail(1)", "log:ready"));
#if defined(STARFISH_DEVTOOLS)
    ASSERT_TRUE(waitForConsole(
        "document.querySelector('[data-panel=console]')"
        "?.getAttribute('aria-selected')",
        "true"));
    type("draft");
    clickConsole("[data-panel=console]");
    EXPECT_TRUE(waitForConsole("document.activeElement.id", "input"));
    press(XK_F12);
    ASSERT_TRUE(runUntil([this] { return !m_browser.isConsoleOpen(); }));
    openConsole();
    EXPECT_TRUE(waitForConsole("document.activeElement.value", "draft"));
#else
    EXPECT_EQ("Console", evaluateConsole("document.getElementById('title')"
                                         ".textContent"));
    EXPECT_EQ("0", evaluateConsole("String(document.querySelectorAll("
                                   "'[role=tab]').length)"));
#endif
}

TEST_F(ShellBrowserConsoleTest, PanelFollowsWindowHeight)
{
    openWithUI(loggingPage("hello"));
    openConsole();

    XResizeWindow(m_display, m_browser.window().nativeHandle(), 800, 700);
    XFlush(m_display);
    // Tall enough now for the panel's full height.
    EXPECT_TRUE(runUntil([this] {
        return m_browser.consoleView()->rect().height == 240u &&
               m_browser.consoleView()->rect().y == 700 - 240 &&
               m_browser.activeView()->rect().height == 700u - kUIHeight - 240;
    }));
}

TEST_F(ShellBrowserConsoleTest, ShowsWhatThePageLogged)
{
    openWithUI(loggingPage("hello"));
    // Written before the panel was ever opened.
    openConsole();
    EXPECT_TRUE(waitForConsole("tail(1)", "log:hello"))
        << evaluateConsole("tail(5)");

    evaluate(
        "console.warn('careful', 2); console.error('broken');"
        "console.info('fyi')");
    EXPECT_TRUE(
        waitForConsole("tail(3)", "warning:careful 2|error:broken|info:fyi"))
        << evaluateConsole("tail(5)");
}

TEST_F(ShellBrowserConsoleTest, ShowsUncaughtExceptions)
{
    openWithUI(loggingPage("hello"));
    openConsole();

    evaluate("setTimeout(function() { missingFunction(); }, 0)");
    EXPECT_TRUE(runUntil([this] {
        return evaluateConsole("tail(1)").find(
                   "error:Uncaught ReferenceError: missingFunction is not "
                   "defined") == 0;
    })) << evaluateConsole("tail(2)");
}

TEST_F(ShellBrowserConsoleTest, LogRunsOnAcrossNavigations)
{
    openWithUI(loggingPage("hello"));
    openConsole();

    m_browser.activeView()->container()->LoadURL(loggingPage("again"));
    EXPECT_TRUE(waitForConsole("tail(2)", "log:hello|log:again"))
        << evaluateConsole("tail(3)");
}

TEST_F(ShellBrowserConsoleTest, RunsATypedLineInThePage)
{
    openWithUI(loggingPage("hello"));
    openConsole();
    // Opening the panel puts the caret in its input line.
    ASSERT_TRUE(
        waitForConsole("String(document.activeElement === input)", "true"));

    type("seven");
    ASSERT_TRUE(waitForConsole("input.value", "seven"));
    press(XK_Return);
    EXPECT_TRUE(waitForConsole("tail(2)", "input:> seven|result:< 7"))
        << evaluateConsole("tail(3)");
    EXPECT_EQ("", evaluateConsole("input.value"));
    // The keys went to the panel, not to the page.
    EXPECT_EQ("", evaluate("keys"));
}

TEST_F(ShellBrowserConsoleTest, ShowsAThrownLineAsAnException)
{
    openWithUI(loggingPage("hello"));
    openConsole();

    runLine("nope");
    EXPECT_TRUE(waitForConsole(
        "tail(2)",
        "input:> nope|exception:< Uncaught ReferenceError: nope is not "
        "defined"))
        << evaluateConsole("tail(3)");
    // A line that throws is answered in place; it is not also reported
    // as an exception nothing caught.
    runUntil([] { return false; }, 0.3);
    EXPECT_EQ(0u, evaluateConsole("tail(1)").find("exception:"));
}

TEST_F(ShellBrowserConsoleTest, DescribesObjectsOneLevelDeep)
{
    openWithUI(loggingPage("hello"));
    openConsole();

    runLine("({a: 1, b: [1, 2], c: {d: 1}, e: 'text'})");
    EXPECT_TRUE(
        waitForConsole("tail(1)",
                       "result:< {a: 1, b: Array(2), c: {\xe2\x80\xa6}, e: "
                       "\"text\"}"))
        << evaluateConsole("tail(2)");

    runLine("[1, 'two', null]");
    EXPECT_TRUE(waitForConsole("tail(1)", "result:< (3) [1, \"two\", null]"))
        << evaluateConsole("tail(2)");

    runLine("document.body");
    EXPECT_TRUE(waitForConsole("tail(1)", "result:< <body>"))
        << evaluateConsole("tail(2)");
}

TEST_F(ShellBrowserConsoleTest, DoesNotRunGettersToDescribeAValue)
{
    openWithUI(loggingPage("hello"));
    openConsole();

    evaluate(
        "var calls = 0;"
        "var object = { get a() { calls++; return 1; }, b: 2 };"
        "var list = [1, 2];"
        "Object.defineProperty(list, 0,"
        "    { get: function() { calls++; return 1; } });"
        // Not the list: this call turns the last value into a string.
        "0");
    runLine("object");
    EXPECT_TRUE(
        waitForConsole("tail(1)", "result:< {a: (\xe2\x80\xa6), b: 2}"))
        << evaluateConsole("tail(2)");
    runLine("list");
    EXPECT_TRUE(waitForConsole("tail(1)", "result:< (2) [(\xe2\x80\xa6), 2]"))
        << evaluateConsole("tail(2)");
    EXPECT_EQ("0", evaluate("String(calls)"));
}

TEST_F(ShellBrowserConsoleTest, LineStateStaysForTheNextLine)
{
    openWithUI(loggingPage("hello"));
    openConsole();

    runLine("var kept = seven + 1");
    runLine("kept");
    EXPECT_TRUE(waitForConsole("tail(1)", "result:< 8"))
        << evaluateConsole("tail(4)");
}

TEST_F(ShellBrowserConsoleTest, LogOfALineComesBeforeItsResult)
{
    openWithUI(loggingPage("hello"));
    openConsole();

    runLine("speak()");
    EXPECT_TRUE(
        waitForConsole("tail(3)", "input:> speak()|log:said|result:< 1"))
        << evaluateConsole("tail(4)");
}

TEST_F(ShellBrowserConsoleTest, RunsLinesWhereThePageMayNotUseEval)
{
    openWithUI(
        page("<meta http-equiv='Content-Security-Policy' "
             "content=\"script-src 'unsafe-inline'\">"
             "<script>var seven = 7; var blocked = 'no';"
             "try { eval('0'); } catch (e) { blocked = 'yes'; }"
             "</script>"));
    ASSERT_EQ("yes", evaluate("blocked"));
    openConsole();

    runLine("seven + 1");
    EXPECT_TRUE(waitForConsole("tail(2)", "input:> seven + 1|result:< 8"))
        << evaluateConsole("tail(3)");

    // What tells a line that threw is the kind of the message, not its
    // text.
    runLine("console.error('Uncaught fake'), 9");
    EXPECT_TRUE(waitForConsole(
        "tail(3)",
        "input:> console.error('Uncaught fake'), 9|error:Uncaught fake|"
        "result:< 9"))
        << evaluateConsole("tail(3)");

    // A line that throws is told once, as the exception nothing caught.
    runLine("nope");
    EXPECT_TRUE(runUntil([this] {
        return evaluateConsole("tail(2)").find(
                   "input:> nope|error:Uncaught ReferenceError: nope is not "
                   "defined") == 0;
    })) << evaluateConsole("tail(3)");
    runUntil([] { return false; }, 0.3);
    EXPECT_EQ(0u, evaluateConsole("tail(1)").find("error:"));
}

TEST_F(ShellBrowserConsoleTest, ClosingThePanelLeavesTheAddressBarItsKeys)
{
    openWithUI(loggingPage("hello"));
    openConsole();
    command(XK_l);
    ASSERT_TRUE(
        waitForUI("String(document.activeElement === address)", "true"));

    press(XK_F12);
    ASSERT_TRUE(runUntil([this] { return !m_browser.isConsoleOpen(); }));
    press(XK_a);
    EXPECT_TRUE(waitForUI("address.value.slice(-1)", "a"))
        << evaluateUI("address.value");
    EXPECT_EQ("", evaluate("keys"));
}

TEST_F(ShellBrowserConsoleTest, EachTabKeepsItsLog)
{
    openWithUI(loggingPage("one"));
    TabModel::TabId first = m_browser.tabs().activeTab();
    openConsole();
    ASSERT_TRUE(waitForConsole("tail(1)", "log:one"));

    TabModel::TabId second = newTab(loggingPage("two"));
    EXPECT_TRUE(waitForConsole("tail(1)", "log:two"))
        << evaluateConsole("tail(3)");
    EXPECT_EQ("1", evaluateConsole("count()"));

    // A tab in the background keeps logging to its own log.
    evaluateIn(first, "console.log('behind')");
    runUntil([] { return false; }, 0.3);
    EXPECT_EQ("log:two", evaluateConsole("tail(1)"));

    ASSERT_TRUE(m_browser.activateTab(first));
    EXPECT_TRUE(waitForConsole("tail(2)", "log:one|log:behind"))
        << evaluateConsole("tail(3)");

    // The log goes with its tab.
    ASSERT_TRUE(m_browser.closeTab(first));
    EXPECT_EQ(nullptr, m_browser.consoleLogOf(first));
    EXPECT_TRUE(waitForConsole("tail(1)", "log:two"));
    ASSERT_NE(nullptr, m_browser.consoleLogOf(second));
}

TEST_F(ShellBrowserConsoleTest, PanelDropsWhatTheLogDropped)
{
    openWithUI(loggingPage("hello"));
    openConsole();

    // Over the log's limit on text long before its limit on entries.
    for (int turn = 0; turn < 3; turn++) {
        evaluate(
            "for (var i = 0; i < 30; i++) { console.log('x'.repeat(7000)); }");
        evaluate("console.log('turn " +
                 std::to_string(turn) + "')");
        ASSERT_TRUE(waitForConsole("tail(1)",
                                   "log:turn " + std::to_string(turn)));
    }
    size_t held =
        m_browser.consoleLogOf(m_browser.tabs().activeTab())->entries().size();
    EXPECT_LT(held, 60u);
    EXPECT_EQ(std::to_string(held), evaluateConsole("count()"));
}

TEST_F(ShellBrowserConsoleTest, InputHistoryIsSharedByTabs)
{
    openWithUI(loggingPage("one"));
    openConsole();
    ASSERT_TRUE(
        waitForConsole("String(document.activeElement === input)", "true"));
    type("seven");
    press(XK_Return);
    ASSERT_TRUE(waitForConsole("tail(1)", "result:< 7"));
    type("keys");
    press(XK_Return);
    ASSERT_TRUE(waitForConsole("tail(1)", "result:< \"\""));

    newTab(loggingPage("two"));
    ASSERT_TRUE(waitForConsole("tail(1)", "log:two"));
    // The new tab's page has the keys; a click brings them back.
    clickConsole("#input");
    ASSERT_TRUE(
        waitForConsole("String(document.activeElement === input)", "true"));

    press(XK_Up);
    EXPECT_TRUE(waitForConsole("input.value", "keys"));
    press(XK_Up);
    EXPECT_TRUE(waitForConsole("input.value", "seven"));
    press(XK_Down);
    EXPECT_TRUE(waitForConsole("input.value", "keys"));
    // Past the newest line is the line being typed, which was empty.
    press(XK_Down);
    EXPECT_TRUE(waitForConsole("input.value", ""));

    // An old line runs in the tab that is active now.
    press(XK_Up);
    press(XK_Up);
    ASSERT_TRUE(waitForConsole("input.value", "seven"));
    press(XK_Return);
    EXPECT_TRUE(waitForConsole("tail(2)", "input:> seven|result:< 7"))
        << evaluateConsole("tail(3)");
}

TEST_F(ShellBrowserConsoleTest, ClearButtonEmptiesTheLogOfTheTab)
{
    openWithUI(loggingPage("one"));
    TabModel::TabId first = m_browser.tabs().activeTab();
    TabModel::TabId second = newTab(loggingPage("two"));
    openConsole();
    ASSERT_TRUE(waitForConsole("tail(1)", "log:two"));

    clickConsole("#clear");
    EXPECT_TRUE(waitForConsole("count()", "0"));
    EXPECT_TRUE(m_browser.consoleLogOf(second)->entries().empty());
    // The other tab's log is untouched.
    EXPECT_FALSE(m_browser.consoleLogOf(first)->entries().empty());

    evaluate("console.log('after')");
    EXPECT_TRUE(waitForConsole("tail(1)", "log:after"));
    EXPECT_EQ("1", evaluateConsole("count()"));
}

TEST_F(ShellBrowserConsoleTest, CloseButtonClosesThePanel)
{
    openWithUI(loggingPage("one"));
    openConsole();

    clickConsole("#close");
    EXPECT_TRUE(runUntil([this] { return !m_browser.isConsoleOpen(); }));
    // The keys are the page's again.
    press(XK_x);
    EXPECT_TRUE(runUntil([this] { return evaluate("keys") == "x"; }))
        << evaluate("keys");

    // Opened again, the panel shows what came meanwhile.
    evaluate("console.log('meanwhile')");
    openConsole();
    EXPECT_TRUE(waitForConsole("tail(1)", "log:meanwhile"))
        << evaluateConsole("tail(3)");
}

TEST_F(ShellBrowserConsoleTest, MessageWithMarkupIsShownAsText)
{
    openWithUI(loggingPage("hello"));
    openConsole();

    evaluate("console.log('<b id=\"made\">x</b>\\u2028\"\\\\')");
    EXPECT_TRUE(
        waitForConsole("tail(1)", "log:<b id=\"made\">x</b>\xe2\x80\xa8\"\\"))
        << evaluateConsole("tail(2)");
    EXPECT_EQ("null",
              evaluateConsole("String(document.getElementById('made'))"));
}

TEST_F(ShellBrowserConsoleTest, PageCannotReachConsoleCommands)
{
    openWithUI(loggingPage("hello"));
    openConsole();
    EXPECT_EQ("undefined", evaluate("typeof shell"));
    EXPECT_EQ("function", evaluateConsole("typeof shell.evaluate"));
    // The strip and the panel each get their own commands only.
    EXPECT_EQ("undefined", evaluateUI("typeof shell.evaluate"));
    EXPECT_EQ("undefined", evaluateConsole("typeof shell.newTab"));
}

TEST_F(ShellBrowserConsoleTest, PanelClosedWhileTheBrowserEnds)
{
    openWithUI(loggingPage("hello"));
    openConsole();
    // A line and a log still on their way when the browser goes.
    runLine("speak()");
    evaluate("console.log('late')");
}

TEST_F(ShellBrowserTest, NoConsolePanelWithoutUI)
{
    open(
        "<script>var downs = 0;"
        "onkeydown = function() { downs++; };</script>");

    sendKey(KeyPress, XK_F12);
    sendKey(KeyRelease, XK_F12);
    // The key is an ordinary key for the page.
    EXPECT_TRUE(runUntil([this] { return evaluate("downs") == "1"; }))
        << evaluate("downs");
    EXPECT_FALSE(m_browser.isConsoleOpen());
    EXPECT_FALSE(m_browser.setConsoleOpen(true));
    // And nothing is kept for a panel that cannot be shown.
    evaluate("console.log('unseen')");
    EXPECT_TRUE(m_browser.consoleLogOf(m_browser.tabs().activeTab())
                    ->entries()
                    .empty());
}

#if defined(SHELL_X86_64)
// Runs tests of this binary on an X server of its own that has no
// MIT-SHM, as remote X servers often do. Mesa's software EGL presents
// differently there, and kept a grown window at its old height. The EGL
// display is bound to the first X server the process used, so each test
// runs in a new process.
class ShellBrowserNoMitShmTest : public ::testing::Test {
protected:
    void SetUp() override
    {
        int fds[2];
        ASSERT_EQ(0, pipe(fds));
        // Prepared before fork(): the child of a threaded process may only
        // make async-signal-safe calls until it executes the program.
        std::string fd = std::to_string(fds[1]);
        m_server = fork();
        ASSERT_NE(-1, m_server);
        if (!m_server) {
            close(fds[0]);
            // Xvfb picks a free display and writes its number when ready.
            execlp("Xvfb", "Xvfb", "-displayfd", fd.c_str(), "-screen", "0",
                   "1280x800x24", "-nolisten", "tcp", "-extension", "MIT-SHM",
                   static_cast<char*>(nullptr));
            _exit(127);
        }
        close(fds[1]);
        std::string number;
        char c;
        while (read(fds[0], &c, 1) == 1 && c != '\n') {
            number += c;
        }
        close(fds[0]);
        if (!number.empty()) {
            m_displayName = ":" + number;
        }
    }

    void TearDown() override
    {
        if (m_server > 0) {
            kill(m_server, SIGTERM);
            waitpid(m_server, nullptr, 0);
        }
    }

    // Whether `test` passed in a new process shown on the server.
    bool passesOnServer(const std::string& test)
    {
        char path[] = "/tmp/starfish_no_mit_shm_XXXXXX";
        int log = mkstemp(path);
        if (log == -1) {
            ADD_FAILURE() << "cannot create a log file";
            return false;
        }
        std::string filter = "--gtest_filter=" + test;
        std::string display = "DISPLAY=" + m_displayName;
        std::vector<char*> environment;
        for (char** variable = environ; *variable; variable++) {
            if (strncmp(*variable, "DISPLAY=", 8)) {
                environment.push_back(*variable);
            }
        }
        environment.push_back(&display[0]);
        environment.push_back(nullptr);
        char* arguments[] = { const_cast<char*>("Starfish"),
                              const_cast<char*>("shell-test"), &filter[0],
                              nullptr };
        pid_t child = fork();
        if (child == -1) {
            close(log);
            unlink(path);
            ADD_FAILURE() << "cannot fork";
            return false;
        }
        if (!child) {
            dup2(log, STDOUT_FILENO);
            dup2(log, STDERR_FILENO);
            execve("/proc/self/exe", arguments, environment.data());
            _exit(127);
        }
        close(log);

        int status = 0;
        auto end = std::chrono::steady_clock::now() + std::chrono::minutes(2);
        while (!waitpid(child, &status, WNOHANG)) {
            if (std::chrono::steady_clock::now() >= end) {
                kill(child, SIGKILL);
                waitpid(child, &status, 0);
                break;
            }
            usleep(100 * 1000);
        }
        bool passed = WIFEXITED(status) && !WEXITSTATUS(status);
        if (!passed) {
            std::ifstream file(path);
            std::stringstream output;
            output << file.rdbuf();
            ADD_FAILURE() << test << " failed on " << m_displayName << ":\n"
                          << output.str();
        }
        unlink(path);
        return passed;
    }

    pid_t m_server = -1;
    std::string m_displayName;
};

TEST_F(ShellBrowserNoMitShmTest, GrownWindowShowsAllOfThePage)
{
    if (m_displayName.empty()) {
        GTEST_SKIP() << "Xvfb is not available";
    }
    EXPECT_TRUE(passesOnServer("ShellBrowserTest.PageFollowsWindowSize"));
    EXPECT_TRUE(passesOnServer("ShellBrowserUITest.StripFollowsWindowWidth"));
}
#endif

} // namespace StarfishShell

#endif
